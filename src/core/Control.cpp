/**
 * @file Control.cpp
 * @brief Datagram-socket based remote control of running bars.
 */
#include "Control.h"
#include "Common.h"

#include <glib-unix.h>
#include <glib.h>

#include <cerrno>
#include <cstring>
#include <filesystem>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace Control
{
    static constexpr const char* prefix = "gBar-bar-";
    static constexpr const char* suffix = ".sock";

    static int listenFd = -1;
    static guint listenSource = 0;
    static std::string listenPath;
    static std::function<void(const std::string&)> listenHandler;

    static std::string RuntimeDir()
    {
        const char* dir = std::getenv("XDG_RUNTIME_DIR");
        return dir && dir[0] == '/' ? dir : "";
    }

    static bool MakeAddress(const std::string& path, sockaddr_un& address)
    {
        address = {};
        address.sun_family = AF_UNIX;
        if (path.size() >= sizeof(address.sun_path))
            return false;
        std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
        return true;
    }

    static std::string SocketPath(const std::string& monitor)
    {
        return RuntimeDir() + "/" + prefix + monitor + suffix;
    }

    int Send(const std::string& command, const std::string& monitor)
    {
        std::string dir = RuntimeDir();
        if (dir.empty())
        {
            LOG_ERROR("A valid XDG_RUNTIME_DIR is required to control a running bar.");
            return 0;
        }

        std::vector<std::string> targets;
        if (!monitor.empty())
        {
            targets.push_back(SocketPath(monitor));
        }
        else
        {
            std::error_code error;
            for (auto& entry : std::filesystem::directory_iterator(dir, error))
            {
                std::string name = entry.path().filename().string();
                size_t prefixLen = std::strlen(prefix);
                size_t suffixLen = std::strlen(suffix);
                if (name.size() > prefixLen + suffixLen && name.compare(0, prefixLen, prefix) == 0 &&
                    name.compare(name.size() - suffixLen, suffixLen, suffix) == 0)
                    targets.push_back(entry.path().string());
            }
        }

        int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
        if (fd < 0)
        {
            LOG_ERROR("Cannot create control socket: " << std::strerror(errno));
            return 0;
        }

        int delivered = 0;
        for (const auto& path : targets)
        {
            sockaddr_un address;
            if (!MakeAddress(path, address))
                continue;
            if (sendto(fd, command.data(), command.size(), MSG_NOSIGNAL, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) >= 0)
            {
                delivered++;
            }
            else if (errno == ECONNREFUSED)
            {
                // Leftover of a bar that no longer runs
                unlink(path.c_str());
            }
        }
        close(fd);
        return delivered;
    }

    void Stop()
    {
        if (listenSource)
        {
            g_source_remove(listenSource);
            listenSource = 0;
        }
        if (listenFd >= 0)
        {
            close(listenFd);
            listenFd = -1;
        }
        if (!listenPath.empty())
        {
            unlink(listenPath.c_str());
            listenPath.clear();
        }
        listenHandler = nullptr;
    }

    void Listen(const std::string& monitor, std::function<void(const std::string&)> handler)
    {
        Stop();
        std::string dir = RuntimeDir();
        if (dir.empty() || monitor.empty())
        {
            LOG_ERROR("Remote control disabled: need XDG_RUNTIME_DIR and a monitor name.");
            return;
        }

        sockaddr_un address;
        std::string path = SocketPath(monitor);
        if (!MakeAddress(path, address))
        {
            LOG_ERROR("Remote control disabled: socket path too long.");
            return;
        }

        int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (fd < 0)
        {
            LOG_ERROR("Cannot create control socket: " << std::strerror(errno));
            return;
        }
        // Replace a socket left over by a previous instance (e.g. before a reload)
        unlink(path.c_str());
        if (bind(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0)
        {
            LOG_ERROR("Cannot bind control socket " << path << ": " << std::strerror(errno));
            close(fd);
            return;
        }
        chmod(path.c_str(), 0600);

        listenFd = fd;
        listenPath = path;
        listenHandler = std::move(handler);
        listenSource = g_unix_fd_add(
            fd, G_IO_IN,
            +[](gint fd, GIOCondition, gpointer) -> gboolean
            {
                char buffer[64];
                ssize_t size;
                while ((size = recv(fd, buffer, sizeof(buffer) - 1, MSG_DONTWAIT)) > 0)
                {
                    std::string command(buffer, size);
                    LOG("Control command: " << command);
                    if (listenHandler)
                        listenHandler(command);
                }
                return G_SOURCE_CONTINUE;
            },
            nullptr);
        LOG("Listening for commands on " << path);
    }
}
