/**
 * @file Workspaces.cpp
 * @brief Hyprland IPC client and workspace state parsing.
 */
#include "Workspaces.h"
#include "Wayland.h"
#include <unordered_map>
#include <poll.h>

namespace Workspaces
{
    namespace Hyprland
    {
        void Init()
        {
            if (!getenv("HYPRLAND_INSTANCE_SIGNATURE"))
            {
                LOG("Warning: HYPRLAND_INSTANCE_SIGNATURE is not set. gBar is made for Hyprland; workspaces are disabled!");
                // Not available
                RuntimeConfig::Get().hasWorkspaces = false;
            }
        }

        std::string GetSocketPath()
        {
            const char* instanceSignature = getenv("HYPRLAND_INSTANCE_SIGNATURE");
            const char* xdgRuntimeDir = getenv("XDG_RUNTIME_DIR");
            if (!instanceSignature || !xdgRuntimeDir)
            {
                return "";
            }

            // First try $XDG_RUNTIME_DIR/hypr/.../. This is the new dir.
            std::string socketPath = std::string(xdgRuntimeDir) + "/hypr/" + instanceSignature + "/.socket.sock";
            if (std::filesystem::exists(socketPath))
            {
                return socketPath;
            }

            // Next try /tmp/hypr/.../. This is removed as of https://github.com/hyprwm/Hyprland/pull/5788
            socketPath = "/tmp/hypr/" + std::string(instanceSignature) + "/.socket.sock";
            if (std::filesystem::exists(socketPath))
            {
                return socketPath;
            }
            return "";
        }

        std::string DispatchIPC(const std::string& arg)
        {
            std::string socketPath = GetSocketPath();
            if (socketPath == "")
            {
                LOG("Error: Couldn't find the Hyprland socket!");
                return "";
            }

            sockaddr_un addr = {};
            addr.sun_family = AF_UNIX;
            if (socketPath.size() >= sizeof(addr.sun_path))
            {
                LOG("Error: Hyprland socket path is too long.");
                return "";
            }
            memcpy(addr.sun_path, socketPath.c_str(), socketPath.size() + 1);

            int hyprSocket = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
            if (hyprSocket < 0)
            {
                LOG("Error: Couldn't create Hyprland socket.");
                return "";
            }
            struct SocketGuard
            {
                int fd;
                ~SocketGuard() { close(fd); }
            } socketGuard{hyprSocket};

            // Bound the entire exchange, including a peer that sends data slowly.
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
            auto waitFor = [&](short events)
            {
                while (true)
                {
                    auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();
                    if (remaining <= 0)
                    {
                        errno = ETIMEDOUT;
                        return false;
                    }
                    pollfd fd{hyprSocket, events, 0};
                    int ready = poll(&fd, 1, (int)remaining);
                    if (ready > 0)
                        return true; // Let the socket operation report errors or EOF.
                    if (ready == 0)
                        errno = ETIMEDOUT;
                    if (ready == 0 || errno != EINTR)
                        return false;
                }
            };

            int ret;
            while (true)
            {
                if (std::chrono::steady_clock::now() >= deadline)
                {
                    errno = ETIMEDOUT;
                    ret = -1;
                    break;
                }
                ret = connect(hyprSocket, reinterpret_cast<sockaddr*>(&addr), SUN_LEN(&addr));
                if (ret == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK))
                    break;
                // AF_UNIX reports a full listen backlog as EAGAIN, not EINPROGRESS.
                // No connection is pending yet; retry connect rather than polling SO_ERROR.
                if (errno != EINTR)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            if (ret < 0 && (errno == EINPROGRESS || errno == EALREADY) && waitFor(POLLOUT))
            {
                int error = 0;
                socklen_t size = sizeof(error);
                ret = getsockopt(hyprSocket, SOL_SOCKET, SO_ERROR, &error, &size);
                if (ret == 0 && error != 0)
                {
                    errno = error;
                    ret = -1;
                }
            }
            if (ret < 0)
            {
                LOG("Error: Couldn't connect to Hyprland socket.");
                return "";
            }

            size_t offset = 0;
            while (offset < arg.size())
            {
                ssize_t written = Utils::RetrySocketOp(
                    [&]() -> ssize_t
                    {
                        if (!waitFor(POLLOUT))
                            return -1;
                        return send(hyprSocket, arg.data() + offset, arg.size() - offset, MSG_NOSIGNAL);
                    },
                    5, "write");
                if (written <= 0)
                {
                    LOG("Error: Couldn't write to Hyprland socket.");
                    return "";
                }
                offset += (size_t)written;
            }
            char buf[2056];
            std::string res;

            while (true)
            {
                ssize_t bytesRead = Utils::RetrySocketOp(
                    [&]() -> ssize_t
                    {
                        if (!waitFor(POLLIN))
                            return -1;
                        return read(hyprSocket, buf, sizeof(buf));
                    },
                    5, "read");
                if (bytesRead == 0)
                {
                    break;
                }
                if (bytesRead < 0)
                {
                    LOG("Error: Couldn't read from Hyprland socket.");
                    return "";
                }
                res += std::string(buf, bytesRead);
            }
            return res;
        }

        static std::vector<System::WorkspaceStatus> workspaceStati;
        static uint32_t maxUsedWorkspace = 0;

        struct SpecialWorkspace
        {
            std::string address;
            std::string name; // Without the "special:" prefix
        };
        // Hyprland special (scratchpad) workspaces
        static std::vector<SpecialWorkspace> specialWorkspaces;
        // The address of the special workspace currently shown on the polled monitor.
        static std::string activeSpecialWorkspaceAddress;

        void PollStatus(const std::string& monitor, uint32_t numWorkspaces)
        {
            if (RuntimeConfig::Get().hasWorkspaces == false)
            {
                LOG("Error: Polled workspace status, but Workspaces isn't open!");
                return;
            }
            workspaceStati.clear();
            workspaceStati.resize(numWorkspaces, System::WorkspaceStatus::Dead);
            maxUsedWorkspace = 0;
            specialWorkspaces.clear();
            activeSpecialWorkspaceAddress.clear();

            size_t parseIdx = 0;
            // First parse workspaces
            std::string workspaces = DispatchIPC("/workspaces");
            while (parseIdx < workspaces.size())
            {
                size_t lineEnd = workspaces.find('\n', parseIdx);
                if (lineEnd == std::string::npos)
                    lineEnd = workspaces.size();
                if (workspaces.compare(parseIdx, std::string("workspace ").size(), "workspace ") != 0)
                {
                    parseIdx = lineEnd < workspaces.size() ? lineEnd + 1 : lineEnd;
                    continue;
                }

                size_t begWSAddress = parseIdx + std::string("workspace ").size();
                // Older Hyprland versions used "workspace ID <id>". Newer
                // versions use "workspace <address>", where a special
                // workspace has an address such as "special:scratchpad".
                if (workspaces.compare(begWSAddress, 3, "ID ") == 0)
                    begWSAddress += 3;
                size_t endWSAddress = workspaces.find(' ', begWSAddress);
                if (endWSAddress == std::string::npos || endWSAddress > lineEnd)
                {
                    parseIdx = lineEnd < workspaces.size() ? lineEnd + 1 : lineEnd;
                    continue;
                }

                std::string wsAddress = workspaces.substr(begWSAddress, endWSAddress - begWSAddress);
                int32_t wsId = Utils::ParseNumberOr<int32_t>(wsAddress, -1);
                if (wsId >= 1 && wsId <= (int32_t)numWorkspaces)
                {
                    // WS is at least inactive
                    workspaceStati[wsId - 1] = System::WorkspaceStatus::Inactive;
                }
                // Older versions represented special workspaces using negative
                // ids; newer versions expose a named "special:" address.
                else if (wsId <= -1 || wsAddress.compare(0, 8, "special:") == 0)
                {
                    size_t begName = endWSAddress + 1;
                    size_t endName = workspaces.find(')', begName);
                    std::string wsName = endName == std::string::npos ? "" : workspaces.substr(begName + 1, endName - begName - 1);
                    if (wsName.compare(0, 8, "special:") == 0)
                    {
                        wsName = wsName.substr(8);
                    }
                    specialWorkspaces.push_back({wsAddress, wsName});
                }
                // Update maxUsedWorkspace
                if (wsId > 0 && (uint32_t)wsId > maxUsedWorkspace)
                    maxUsedWorkspace = wsId;
                parseIdx = lineEnd < workspaces.size() ? lineEnd + 1 : lineEnd;
            }

            // Parse active workspaces for monitor
            std::string monitors = DispatchIPC("/monitors");
            parseIdx = 0;
            while ((parseIdx = monitors.find("Monitor ", parseIdx)) != std::string::npos)
            {
                // Query monitor name
                // Format: Monitor <name> (ID <id>)
                size_t begMonNum = monitors.find(' ', parseIdx) + 1;
                size_t endMonNum = monitors.find(' ', begMonNum);
                std::string mon = monitors.substr(begMonNum, endMonNum - begMonNum);
                size_t nextMon = monitors.find("Monitor ", begMonNum);

                // Parse active workspace
                parseIdx = monitors.find("active workspace: ", parseIdx);
                ASSERT(parseIdx != std::string::npos, "Invalid IPC response!");
                size_t begWSNum = monitors.find('(', parseIdx) + 1;
                size_t endWSNum = monitors.find(')', begWSNum);
                std::string ws = monitors.substr(begWSNum, endWSNum - begWSNum);
                int32_t wsId = Utils::ParseNumberOr<int32_t>(ws, -1);

                // Check if focused
                parseIdx = monitors.find("focused: ", parseIdx);
                ASSERT(parseIdx != std::string::npos, "Invalid IPC response!");
                size_t begFocused = monitors.find(' ', parseIdx) + 1;
                size_t endFocused = monitors.find('\n', begFocused);
                bool focused = std::string_view(monitors).substr(begFocused, endFocused - begFocused) == "yes";

                if (wsId >= 1 && wsId <= (int32_t)numWorkspaces)
                {
                    if (mon == monitor)
                    {
                        if (focused)
                        {
                            workspaceStati[wsId - 1] = System::WorkspaceStatus::Active;
                        }
                        else
                        {
                            workspaceStati[wsId - 1] = System::WorkspaceStatus::Current;
                        }
                    }
                    else
                    {
                        workspaceStati[wsId - 1] = System::WorkspaceStatus::Visible;
                    }
                }
                // Update maxUsedWorkspace
                if (wsId > 0 && (uint32_t)wsId > maxUsedWorkspace)
                    maxUsedWorkspace = wsId;

                // Parse which special workspace is shown on this monitor (Hyprland scratchpad)
                // Formats: "special workspace: <id> (<name>)" (legacy) and
                // "special workspace: special:<name> (...)" (current).
                size_t specialParseIdx = monitors.find("special workspace: ", begMonNum);
                if (specialParseIdx != std::string::npos && (nextMon == std::string::npos || specialParseIdx < nextMon))
                {
                    size_t begSpecialAddress = specialParseIdx + std::string("special workspace: ").size();
                    size_t endSpecialAddress = monitors.find(' ', begSpecialAddress);
                    if (mon == monitor)
                    {
                        activeSpecialWorkspaceAddress = monitors.substr(begSpecialAddress, endSpecialAddress - begSpecialAddress);
                    }
                }
            }
        }

        System::WorkspaceStatus GetStatus(uint32_t workspaceId)
        {
            if (RuntimeConfig::Get().hasWorkspaces == false)
            {
                LOG("Error: Queried for workspace status, but Workspaces isn't open!");
                return System::WorkspaceStatus::Dead;
            }
            ASSERT(workspaceId > 0 && workspaceId <= workspaceStati.size(), "Invalid workspaceId, you need to poll the workspace first!");
            return workspaceStati[workspaceId - 1];
        }

        uint32_t GetMaxUsedWorkspace()
        {
            return maxUsedWorkspace;
        }

        size_t GetNumSpecialWorkspaces()
        {
            return specialWorkspaces.size();
        }

        System::WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index)
        {
            if (RuntimeConfig::Get().hasWorkspaces == false)
            {
                return System::WorkspaceStatus::Dead;
            }
            if (index >= specialWorkspaces.size())
            {
                return System::WorkspaceStatus::Dead;
            }
            return specialWorkspaces[index].address == activeSpecialWorkspaceAddress ? System::WorkspaceStatus::SpecialActive
                                                                                     : System::WorkspaceStatus::SpecialInactive;
        }

        std::string GetSpecialWorkspaceName(uint32_t index)
        {
            if (index >= specialWorkspaces.size())
            {
                return "";
            }
            return specialWorkspaces[index].name;
        }
    }

    void Init()
    {
        Hyprland::Init();
    }

    void PollStatus(const std::string& monitor, uint32_t numWorkspaces)
    {
        Hyprland::PollStatus(monitor, numWorkspaces);
    }

    System::WorkspaceStatus GetStatus(uint32_t workspaceId)
    {
        return Hyprland::GetStatus(workspaceId);
    }

    uint32_t GetMaxUsedWorkspace()
    {
        return Hyprland::GetMaxUsedWorkspace();
    }

    size_t GetNumSpecialWorkspaces()
    {
        return Hyprland::GetNumSpecialWorkspaces();
    }

    System::WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index)
    {
        return Hyprland::GetSpecialWorkspaceStatus(index);
    }

    std::string GetSpecialWorkspaceName(uint32_t index)
    {
        return Hyprland::GetSpecialWorkspaceName(index);
    }

    void Shutdown() {}

    /// Quotes `text` as a Lua string literal, so that names with quotes or backslashes can't break out of it.
    static std::string LuaQuote(const std::string& text)
    {
        std::string quoted = "\"";
        for (char c : text)
        {
            switch (c)
            {
            case '"': quoted += "\\\""; break;
            case '\\': quoted += "\\\\"; break;
            case '\n': quoted += "\\n"; break;
            case '\r': quoted += "\\r"; break;
            default: quoted += c; break;
            }
        }
        return quoted + "\"";
    }

    bool Dispatch(const std::string& newSyntax, const std::string& legacySyntax)
    {
        LOG("Hyprland dispatch: " << newSyntax);
        if (System::RunSync({"hyprctl", "dispatch", newSyntax}) == 0)
            return true;
        LOG("New dispatch syntax failed, falling back to: " << legacySyntax);
        return System::RunSync({"hyprctl", "dispatch", legacySyntax}) == 0;
    }

    void Goto(uint32_t workspace)
    {
        if (!RuntimeConfig::Get().hasWorkspaces)
        {
            LOG("Error: Called Go to workspace, but Workspaces isn't open!");
            return;
        }
        const std::string id = std::to_string(workspace);
        Dispatch("hl.dsp.focus({ workspace = " + id + " })", "workspace " + id);
    }

    void GotoNext(char direction)
    {
        if (direction != '+' && direction != '-')
            return;
        // e = all workspaces, m = workspaces of the current monitor
        const char scrollOp = Config::Get().workspaceScrollOnMonitor ? 'm' : 'e';
        // The Lua API only knows "relative to all workspaces" (e) plus the on_current_monitor flag
        std::string newSyntax = std::string("hl.dsp.focus({ workspace = \"e") + direction + "1\"";
        if (scrollOp == 'm')
            newSyntax += ", on_current_monitor = true";
        newSyntax += " })";
        Dispatch(newSyntax, std::string("workspace ") + scrollOp + direction + "1");
    }

    void ToggleSpecialWorkspace(uint32_t index)
    {
        if (!RuntimeConfig::Get().hasWorkspaces)
        {
            LOG("Error: Called toggle special workspace, but Workspaces isn't open!");
            return;
        }
        std::string name = GetSpecialWorkspaceName(index);
        if (name.empty())
        {
            LOG("Error: Toggle special workspace: Invalid index " << index);
            return;
        }
        Dispatch("hl.dsp.workspace.toggle_special(" + LuaQuote(name) + ")", "togglespecialworkspace " + name);
    }
}
