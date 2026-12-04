/**
 * @file System.cpp
 * @brief Implementation of the System API.
 */
#include "System.h"
#include "Common.h"
#include "AMDGPU.h"
#include "PipeWire.h"
#include "Workspaces.h"
#include "Config.h"
#include "SNI.h"
#include "Wayland.h"
#include "Detect.h"

#include <cstdlib>
#include <fstream>
#include <mutex>
#include <string>
#include <sstream>
#include <iomanip>
#include <thread>
#include <charconv>
#include <cmath>
#include <memory>

#include <gio/gio.h>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <dlfcn.h>
#include <filesystem>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

namespace System
{
    struct CPUTimestamp
    {
        size_t total = 0;
        size_t idle = 0;
    };

    double GetCPUUsage()
    {
        static CPUTimestamp prevCPUTime;
        static bool haveSample = false;
        std::ifstream procstat("/proc/stat");

        std::string line;
        while (std::getline(procstat, line))
        {
            // The "cpu " line (with a space) is the aggregate; skip "cpu0", "cpu1", ...
            if (line.rfind("cpu ", 0) != 0)
                continue;

            // Format: cpu user nice system idle iowait irq softirq steal guest guest_nice
            std::istringstream lineStr(line.substr(4));
            size_t user, nice, system, idle, iowait, irq, softirq, steal;
            if (!(lineStr >> user >> nice >> system >> idle >> iowait >> irq >> softirq >> steal))
                continue;

            // Guest time is already included in user/nice. I/O wait is not CPU work.
            CPUTimestamp current{user + nice + system + idle + iowait + irq + softirq + steal, idle + iowait};
            CPUTimestamp previous = prevCPUTime;
            prevCPUTime = current;
            bool firstSample = !haveSample;
            haveSample = true;
            if (firstSample || current.total <= previous.total || current.idle < previous.idle)
                return 0;
            size_t diffTotal = current.total - previous.total;
            size_t diffIdle = current.idle - previous.idle;
            return diffIdle <= diffTotal ? 1.0 - (double)diffIdle / diffTotal : 0;
        }

        haveSample = false;
        return 0;
    }

    // Resolved lazily: the configured file if it is readable, otherwise detected
    static const std::string& CPUTempFile()
    {
        static std::string path = []
        {
            const std::string& configured = Config::Get().cpuThermalZone;
            if (!configured.empty())
            {
                if (std::ifstream(configured).is_open())
                    return configured;
                LOG("Warning: CPUThermalZone \"" << configured << "\" cannot be read, trying to detect it.");
            }
            std::string detected = Detect::FindCpuTempFile();
            LOG("CPU temperature sensor: " << (detected.empty() ? "<not found, set CPUThermalZone>" : detected));
            return detected;
        }();
        return path;
    }

    // Same for the battery
    static const std::string& BatteryFolder()
    {
        static std::string path = []
        {
            const std::string& configured = Config::Get().batteryFolder;
            if (!configured.empty())
            {
                if (std::filesystem::exists(configured))
                    return configured;
                LOG("Warning: BatteryFolder \"" << configured << "\" doesn't exist, trying to detect it.");
            }
            std::string detected = Detect::FindBatteryFolder();
            if (!detected.empty())
                LOG("Battery: " << detected);
            return detected;
        }();
        return path;
    }

    double GetCPUTemp()
    {
        if (CPUTempFile().empty())
            return 0.f;
        std::ifstream tempFile(CPUTempFile());
        if (!tempFile.is_open())
        {
            return 0.f;
        }
        std::string tempStr;
        std::getline(tempFile, tempStr);
        // Millidegrees Celsius
        return Utils::ParseNumberOr<int64_t>(tempStr, 0) / 1000.0;
    }

    bool IsBatteryCharging()
    {
        std::ifstream batteryStatus(BatteryFolder() + "/status");
        if (batteryStatus.is_open())
        {
            std::string status;
            std::getline(batteryStatus, status);
            if (status == "Charging" || status == "Full")
            {
                return true;
            }
            else
            {
                return false;
            }
        }
        return false;
    }

    double GetBatteryPercentage()
    {
        std::ifstream fullChargeFile(BatteryFolder() + "/charge_full");
        std::ifstream currentChargeFile(BatteryFolder() + "/charge_now");
        if (fullChargeFile.is_open() && currentChargeFile.is_open())
        {
            std::string fullChargeStr;
            std::string currentChargeStr;
            std::getline(fullChargeFile, fullChargeStr);
            std::getline(currentChargeFile, currentChargeStr);
            int64_t fullCharge = Utils::ParseNumberOr<int64_t>(fullChargeStr, 0);
            int64_t currentCharge = Utils::ParseNumberOr<int64_t>(currentChargeStr, 0);
            if (fullCharge > 0)
                return std::clamp((double)currentCharge / (double)fullCharge, 0.0, 1.0);
        }

        // Try capacity
        std::ifstream capacityFile(BatteryFolder() + "/capacity");
        if (capacityFile.is_open())
        {
            std::string capacityStr;
            std::getline(capacityFile, capacityStr);
            return std::clamp(Utils::ParseNumberOr<int64_t>(capacityStr, 0) / 100.0, 0.0, 1.0);
        }

        // TODO: This is the wrong place to do this, since we don't know whether it is actually disabled.
        // A RuntimeConfig would be better, but it works for now.
        LOG("Warning: Couldn't open battery charge files, disabling the battery widget.");
        return -1;
    }

    RAMInfo GetRAMInfo()
    {
        RAMInfo out{};
        std::ifstream procstat("/proc/meminfo");
        ASSERT(procstat.is_open(), "Cannot open /proc/meminfo");

        std::string curLine;
        while (std::getline(procstat, curLine))
        {
            if (curLine.find("MemTotal: ") != std::string::npos)
            {
                // Found total
                std::string_view withoutMemTotal = std::string_view(curLine).substr(10);
                size_t begNum = withoutMemTotal.find_first_not_of(' ');
                std::string_view totalKiBStr = withoutMemTotal.substr(begNum, withoutMemTotal.find_last_of(' ') - begNum);
                uint32_t totalKiB = std::stoi(std::string(totalKiBStr));
                out.totalGiB = (double)totalKiB / (1024 * 1024);
            }
            else if (curLine.find("MemAvailable: ") != std::string::npos)
            {
                // Found available
                std::string_view withoutMemAvail = std::string_view(curLine).substr(14);
                size_t begNum = withoutMemAvail.find_first_not_of(' ');
                std::string_view availKiBStr = withoutMemAvail.substr(begNum, withoutMemAvail.find_last_of(' ') - begNum);
                uint32_t availKiB = std::stoi(std::string(availKiBStr));
                out.freeGiB = (double)availKiB / (1024 * 1024);
            }
        }
        return out;
    }

#ifdef WITH_AMD
    GPUInfo GetGPUInfo()
    {
#ifdef WITH_AMD
        if (RuntimeConfig::Get().hasAMD)
        {
            uint32_t util = AMDGPU::GetUtilization();
            GPUInfo out;
            out.utilisation = util;
            out.coreTemp = AMDGPU::GetTemperature();
            return out;
        }
#endif
        return {};
    }

    VRAMInfo GetVRAMInfo()
    {
#ifdef WITH_AMD
        if (RuntimeConfig::Get().hasAMD)
        {
            AMDGPU::VRAM vram = AMDGPU::GetVRAM();
            VRAMInfo out;
            out.totalGiB = (double)vram.totalB / (1024 * 1024 * 1024);
            out.usedGiB = (double)vram.usedB / (1024 * 1024 * 1024);
            return out;
        }
#endif
        return {};
    }
#endif

    DiskInfo GetDiskInfo()
    {
        struct statvfs stat{};
        std::string partition = Config::Get().diskPartition;
        int err = statvfs(partition.c_str(), &stat);
        DiskInfo out{};
        out.partition = partition;
        if (err != 0)
            return out;
        out.totalGiB = (double)stat.f_blocks * stat.f_frsize / (1024 * 1024 * 1024);
        if (stat.f_bfree <= stat.f_blocks)
            out.usedGiB = (double)(stat.f_blocks - stat.f_bfree) * stat.f_frsize / (1024 * 1024 * 1024);
        return out;
    }

    AudioInfo GetAudioInfo()
    {
        return PipeWireAudio::GetInfo();
    }
    void SetVolumeSink(double volume)
    {
        PipeWireAudio::SetVolumeSink(volume);
    }
    void SetVolumeSource(double volume)
    {
        PipeWireAudio::SetVolumeSource(volume);
    }

    void SetMutedSink(bool muted)
    {
        PipeWireAudio::SetMutedSink(muted);
    }
    void SetMutedSource(bool muted)
    {
        PipeWireAudio::SetMutedSource(muted);
    }

    void PollWorkspaces(const std::string& monitor, uint32_t numWorkspaces)
    {
        Workspaces::PollStatus(monitor, numWorkspaces);
    }
    WorkspaceStatus GetWorkspaceStatus(uint32_t workspace)
    {
        return Workspaces::GetStatus(workspace);
    }
    uint32_t GetMaxUsedWorkspace()
    {
        return Workspaces::GetMaxUsedWorkspace();
    }
    void GotoWorkspace(uint32_t workspace)
    {
        return Workspaces::Goto(workspace);
    }
    void GotoNextWorkspace(char direction)
    {
        return Workspaces::GotoNext(direction);
    }
    std::string GetWorkspaceSymbol(int index)
    {
        if (index < 0 || index > (int)Config::Get().numWorkspaces)
        {
            LOG("Workspace Symbol Index Out Of Bounds: " + std::to_string(index));
            return "";
        }

        // workspaceSymbols is from [1-n], wsidx is from [0-n[
        auto it = Config::Get().workspaceSymbols.find(index + 1);
        if (it == Config::Get().workspaceSymbols.end())
        {
            return Config::Get().defaultWorkspaceSymbol + " ";
        }

        return it->second + " ";
    }
    size_t GetNumSpecialWorkspaces()
    {
        return Workspaces::GetNumSpecialWorkspaces();
    }
    WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index)
    {
        return Workspaces::GetSpecialWorkspaceStatus(index);
    }
    std::string GetSpecialWorkspaceName(uint32_t index)
    {
        return Workspaces::GetSpecialWorkspaceName(index);
    }
    void ToggleSpecialWorkspace(uint32_t index)
    {
        return Workspaces::ToggleSpecialWorkspace(index);
    }

    // ---- Network ----

    static Detect::NetworkInterface currentNetwork;
    static std::chrono::steady_clock::time_point lastNetworkCheck;
    static bool networkChecked = false;
    static uint64_t networkGeneration = 0; // Changes with the interface, to reset the byte counters

    void CheckNetwork()
    {
        // Only disable the widget when there is no network hardware at all. A missing connection is shown by the widget.
        bool hasHardware = false;
        std::error_code error;
        for (auto& entry : std::filesystem::directory_iterator("/sys/class/net", error))
        {
            if (entry.path().filename() != "lo")
                hasHardware = true;
        }
        if (!hasHardware)
        {
            LOG("No network interface found! Disabling Network widget.");
            RuntimeConfig::Get().hasNet = false;
        }
        const std::string& configured = Config::Get().networkAdapter;
        if (!configured.empty() && !std::filesystem::exists("/sys/class/net/" + configured))
            LOG("Warning: NetworkAdapter \"" << configured << "\" doesn't exist, detecting the active interface instead.");
    }

    // The interface carrying the connection. Re-evaluated regularly, since it changes (Wi-Fi <-> Ethernet, VPN).
    static const Detect::NetworkInterface& CurrentNetwork()
    {
        auto now = std::chrono::steady_clock::now();
        if (!networkChecked || now - lastNetworkCheck > std::chrono::seconds(3))
        {
            networkChecked = true;
            lastNetworkCheck = now;
            Detect::NetworkInterface found = Detect::FindNetworkInterface(Config::Get().networkAdapter);
            if (found.name != currentNetwork.name)
            {
                LOG("Network interface: " << (found.name.empty() ? "<none>" : found.name));
                networkGeneration++;
            }
            currentNetwork = std::move(found);
        }
        return currentNetwork;
    }

    static double peakUpload = 0;
    static double peakDownload = 0;

    double GetNetworkBpsCommon(double dt, uint64_t& prevBytes, uint64_t& prevGeneration, const char* statistic)
    {
        const Detect::NetworkInterface& network = CurrentNetwork();
        if (prevGeneration != networkGeneration)
        {
            prevGeneration = networkGeneration;
            prevBytes = UINT64_MAX;
        }
        if (!RuntimeConfig::Get().hasNet || network.name.empty())
        {
            prevBytes = UINT64_MAX;
            return 0.f;
        }
        std::ifstream bytes("/sys/class/net/" + network.name + "/statistics/" + statistic);
        std::string bytesStr;
        if (!(bytes >> bytesStr))
        {
            prevBytes = UINT64_MAX;
            return 0.f;
        }
        uint64_t curBytes = 0;
        auto parsed = std::from_chars(bytesStr.data(), bytesStr.data() + bytesStr.size(), curBytes);
        if (parsed.ec != std::errc{} || parsed.ptr != bytesStr.data() + bytesStr.size())
        {
            prevBytes = UINT64_MAX;
            return 0.f;
        }

        if (prevBytes == UINT64_MAX || curBytes < prevBytes || !std::isfinite(dt) || dt <= 0)
        {
            prevBytes = curBytes;
            return 0;
        }
        else
        {
            uint64_t diffBytes = curBytes - prevBytes;
            prevBytes = curBytes;
            // Is double precision a problem here?
            return diffBytes / dt;
        }
    }

    // The fastest speed seen decays slowly (time constant: 10 minutes), so that a single burst doesn't flatten the widget forever.
    static void UpdatePeak(double& peak, double bps, double dt)
    {
        if (std::isfinite(dt) && dt > 0)
            peak *= std::exp(-dt / 600.0);
        peak = std::max(peak, bps);
    }

    double GetNetworkBpsUpload(double dt)
    {
        // Better safe than sorry. Isn't 32bit max only a few GB?
        static uint64_t prevUploadBytes = UINT64_MAX;
        static uint64_t generation = 0;
        // Apparently /sys/class/net/.../statistics/[t/r]x_bytes is valid for all net devices under Linux
        // https://www.kernel.org/doc/Documentation/ABI/testing/sysfs-class-net-statistics
        double bps = GetNetworkBpsCommon(dt, prevUploadBytes, generation, "tx_bytes");
        UpdatePeak(peakUpload, bps, dt);
        return bps;
    }

    double GetNetworkBpsDownload(double dt)
    {
        static uint64_t prevDownloadBytes = UINT64_MAX;
        static uint64_t generation = 0;
        double bps = GetNetworkBpsCommon(dt, prevDownloadBytes, generation, "rx_bytes");
        UpdatePeak(peakDownload, bps, dt);
        return bps;
    }

    NetworkInfo GetNetworkInfo()
    {
        const Detect::NetworkInterface& network = CurrentNetwork();
        NetworkInfo info;
        info.name = network.name;
        info.type = network.type;

        // The real internet speed is not known to the system (it needs a speed test). Use, in this order:
        // the configured value, the negotiated link speed (wired), or the fastest speed observed recently.
        constexpr double floorBps = 1024 * 1024;
        double linkSpeed = (double)Detect::NetworkLinkSpeed(network);
        auto limit = [&](const AutoBytes& configured, double peak)
        {
            if (!configured.isAuto)
                return (double)configured.value;
            return std::max(linkSpeed > 0 ? linkSpeed : floorBps, peak);
        };
        info.maxUploadBps = limit(Config::Get().maxUploadBytes, peakUpload);
        info.maxDownloadBps = limit(Config::Get().maxDownloadBytes, peakDownload);
        return info;
    }

    void GetOutdatedPackagesAsync(std::function<void(uint32_t)>&& returnVal)
    {
        static bool currentlyRunning = false;
        static std::function<void(uint32_t)> handlerFunction;
        static std::mutex configMutex;

        {
            std::scoped_lock<std::mutex> lock(configMutex);
            if (!RuntimeConfig::Get().hasPackagesScript)
            {
                return; // Don't bother
            }
            handlerFunction = std::move(returnVal);
            if (currentlyRunning)
            {
                // Thread is running, only update handler
                return;
            }

            currentlyRunning = true;
        }

        std::thread(
            []()
            {
                struct CallbackData
                {
                    uint32_t count = 0;
                    bool valid = false;
                };
                auto data = std::make_unique<CallbackData>();
                try
                {
                    auto closePipe = [](FILE* pipe)
                    {
                        pclose(pipe);
                    };
                    std::unique_ptr<FILE, decltype(closePipe)> pipe(popen(Config::Get().checkPackagesCommand.c_str(), "r"), closePipe);
                    if (pipe)
                    {
                        std::string output;
                        char buf[2056];
                        while (fgets(buf, sizeof(buf), pipe.get()) != nullptr)
                            output.append(buf);
                        bool readOK = feof(pipe.get()) && !ferror(pipe.get());
                        int status = pclose(pipe.release());
                        if (readOK && status != -1 && WIFEXITED(status) && WEXITSTATUS(status) == 0)
                        {
                            // Accept the first whitespace-delimited count, not a numeric prefix.
                            std::istringstream stream(output);
                            std::string token;
                            if (stream >> token)
                            {
                                auto parsed = std::from_chars(token.data(), token.data() + token.size(), data->count);
                                data->valid = parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size();
                            }
                        }
                    }
                }
                catch (const std::exception& error)
                {
                    LOG("GetOutdatedPackages: " << error.what());
                }

                // Keep the check pending until dispatch, so a newer caller replaces the handler.
                g_idle_add_full(
                    G_PRIORITY_DEFAULT_IDLE,
                    +[](gpointer userData) -> gboolean
                    {
                        auto* data = static_cast<CallbackData*>(userData);
                        std::function<void(uint32_t)> handler;
                        {
                            std::scoped_lock<std::mutex> lock(configMutex);
                            handler = std::move(handlerFunction);
                            currentlyRunning = false;
                            if (!data->valid)
                            {
                                LOG_ERROR("GetOutdatedPackages: Command failed or returned an invalid count. Disabling package widget!");
                                RuntimeConfig::Get().hasPackagesScript = false;
                            }
                        }
                        if (data->valid && handler)
                            handler(data->count);
                        return G_SOURCE_REMOVE;
                    },
                    data.release(),
                    +[](gpointer userData)
                    {
                        delete static_cast<CallbackData*>(userData);
                    });
            })
            .detach();
    }

    std::string GetTime(const std::string& format)
    {
        time_t stdTime = time(NULL);
        tm* localTime = localtime(&stdTime);
        std::stringstream str;
        str.imbue(std::locale(Config::Get().dateTimeLocale.c_str()));
        str << std::put_time(localTime, format == "" ? Config::Get().dateTimeStyle.c_str() : format.c_str());
        return str.str();
    }

    std::string GetActiveWindowTitle()
    {
        Wayland::PollEvents();
        const Wayland::Window* activeWindow = Wayland::GetActiveWindow();
        if (!activeWindow)
            return "No Active Window"; // TODO Customize!!

        return activeWindow->title;
    }

    void RunDetached(const std::string& command)
    {
        if (command.empty())
            return;
        LOG("Running: " << command);
        const char* argv[] = {"/bin/sh", "-c", command.c_str(), nullptr};
        GError* error = nullptr;
        // GLib reaps the child for us.
        if (!g_spawn_async(nullptr, const_cast<char**>(argv), nullptr, G_SPAWN_STDOUT_TO_DEV_NULL, nullptr, nullptr, nullptr, &error))
        {
            LOG_ERROR("Failed to run \"" << command << "\": " << (error ? error->message : "unknown error"));
            if (error)
                g_error_free(error);
        }
    }

    void RunUpdateInTerminal()
    {
        const std::string& command = Config::Get().updateCommand;
        if (command.empty())
        {
            LOG_ERROR("UpdateCommand is empty; set it in the config (e.g. UpdateCommand: yay -Syu).");
            return;
        }

        // Which terminal: configured, $TERMINAL, or the first installed known one
        std::string terminal = Config::Get().terminal;
        if (terminal.empty() || terminal == "auto")
        {
            terminal.clear();
            const char* env = std::getenv("TERMINAL");
            if (env && env[0])
                terminal = env;
            for (const char* candidate : {"kitty", "alacritty", "foot", "wezterm", "ghostty", "konsole", "gnome-terminal", "xfce4-terminal", "xterm"})
            {
                if (!terminal.empty())
                    break;
                gchar* found = g_find_program_in_path(candidate);
                if (found)
                    terminal = candidate;
                g_free(found);
            }
        }
        if (terminal.empty())
        {
            LOG_ERROR("No terminal emulator found to run the update. Install one or set Terminal in the config.");
            return;
        }

        gint termArgc = 0;
        gchar** termArgv = nullptr;
        GError* error = nullptr;
        if (!g_shell_parse_argv(terminal.c_str(), &termArgc, &termArgv, &error))
        {
            LOG_ERROR("Invalid Terminal \"" << terminal << "\": " << (error ? error->message : "unknown error"));
            if (error)
                g_error_free(error);
            return;
        }
        std::vector<std::string> argv(termArgv, termArgv + termArgc);
        g_strfreev(termArgv);
        if (argv.empty())
            return;

        // How terminals take the command to run
        const std::string name = std::filesystem::path(argv[0]).filename().string();
        if (name == "gnome-terminal")
            argv.push_back("--");
        else if (name == "wezterm")
        {
            argv.push_back("start");
            argv.push_back("--");
        }
        else
            argv.push_back("-e");
        argv.push_back("/bin/sh");
        argv.push_back("-c");
        // Keep the window open so that the output can be read and passwords can be typed
        argv.push_back(command + "; printf '\\nPress Enter to close...'; read -r _");

        std::vector<char*> args;
        args.reserve(argv.size() + 1);
        for (auto& arg : argv)
            args.push_back(arg.data());
        args.push_back(nullptr);
        LOG("Running update in terminal: " << terminal << " -> " << command);
        error = nullptr;
        if (!g_spawn_async(nullptr, args.data(), nullptr,
                           static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr,
                           nullptr, &error))
        {
            LOG_ERROR("Failed to start terminal \"" << argv[0] << "\": " << (error ? error->message : "unknown error"));
            if (error)
                g_error_free(error);
        }
    }

    int RunSync(const std::vector<std::string>& argv)
    {
        if (argv.empty())
            return -1;
        std::vector<char*> args;
        args.reserve(argv.size() + 1);
        for (const auto& arg : argv)
            args.push_back(const_cast<char*>(arg.c_str()));
        args.push_back(nullptr);

        gint status = 0;
        GError* error = nullptr;
        if (!g_spawn_sync(nullptr, args.data(), nullptr,
                          static_cast<GSpawnFlags>(G_SPAWN_SEARCH_PATH | G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL), nullptr, nullptr,
                          nullptr, nullptr, &status, &error))
        {
            LOG_ERROR("Failed to run " << argv[0] << ": " << (error ? error->message : "unknown error"));
            if (error)
                g_error_free(error);
            return -1;
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    }

    void Shutdown()
    {
        RunDetached(Config::Get().shutdownCommand);
    }

    void Reboot()
    {
        RunDetached(Config::Get().rebootCommand);
    }

    void ExitWM()
    {
        RunDetached(Config::Get().exitCommand);
    }

    void Lock()
    {
        RunDetached(Config::Get().lockCommand);
    }

    void Suspend()
    {
        RunDetached(Config::Get().suspendCommand);
    }

    // Returns the executable name (as shown in /proc/<pid>/comm) of a command line.
    static std::string ProcessNameOfCommand(const std::string& command)
    {
        size_t begin = command.find_first_not_of(" \t");
        if (begin == std::string::npos)
            return "";
        size_t end = command.find_first_of(" \t", begin);
        std::string executable = command.substr(begin, end == std::string::npos ? std::string::npos : end - begin);
        size_t slash = executable.find_last_of('/');
        if (slash != std::string::npos)
            executable = executable.substr(slash + 1);
        // The kernel truncates comm to 15 characters
        return executable.substr(0, 15);
    }

    // Finds the processes of the current user, whose executable name is exactly `name`.
    static std::vector<pid_t> FindProcesses(const std::string& name)
    {
        std::vector<pid_t> pids;
        if (name.empty())
            return pids;
        std::error_code error;
        for (auto& entry : std::filesystem::directory_iterator("/proc", error))
        {
            const std::string pidString = entry.path().filename().string();
            if (pidString.empty() || !std::all_of(pidString.begin(), pidString.end(),
                                                  [](char c)
                                                  {
                                                      return c >= '0' && c <= '9';
                                                  }))
                continue;
            std::ifstream comm(entry.path() / "comm");
            std::string commName;
            if (!std::getline(comm, commName) || commName != name)
                continue;
            struct stat info = {};
            if (stat(entry.path().c_str(), &info) != 0 || info.st_uid != geteuid())
                continue;
            pids.push_back((pid_t)std::stol(pidString));
        }
        return pids;
    }

    // Starts a long-lived daemon, that must outlive gBar (e.g. across a reload).
    static void StartDaemon(const std::string& command)
    {
        RunDetached("exec setsid -f " + command + " >/dev/null 2>&1");
    }

    // Night light
    static std::atomic<bool> nightLightEnabled{false};
    static constexpr int neutralTemperature = 6500;

    static bool QueryNightLight()
    {
        if (FindProcesses(ProcessNameOfCommand(Config::Get().hyprsunsetCommand)).empty())
            return false;
        std::unique_ptr<FILE, decltype(&pclose)> pipe(popen("hyprctl hyprsunset temperature 2>/dev/null", "r"), pclose);
        if (!pipe)
            return false;
        char buffer[64] = {};
        if (!fgets(buffer, sizeof(buffer), pipe.get()))
            return false;
        char* end = nullptr;
        long temperature = strtol(buffer, &end, 10);
        return end != buffer && temperature > 0 && temperature < neutralTemperature;
    }

    bool IsNightLightEnabled()
    {
        return nightLightEnabled;
    }

    void RefreshNightLight()
    {
        static AsyncAtomicContext<bool> context;
        ExecuteAsyncAtomically(
            context,
            [](bool)
            {
                nightLightEnabled = QueryNightLight();
            },
            true);
    }

    void SetNightLight(bool enabled)
    {
        // Optimistic update, the next refresh corrects it, if the command failed.
        nightLightEnabled = enabled;
        static AsyncAtomicContext<bool> context;
        ExecuteAsyncAtomically(
            context,
            [](bool enable)
            {
                const std::string temperature = std::to_string(enable ? Config::Get().nightLightTemperature : neutralTemperature);
                bool running = !FindProcesses(ProcessNameOfCommand(Config::Get().hyprsunsetCommand)).empty();
                if (!running && !enable)
                    return;
                int status;
                if (running)
                    status = RunSync({"hyprctl", "hyprsunset", "temperature", temperature});
                else
                    status = RunSync(
                        {"/bin/sh", "-c", "exec setsid -f " + Config::Get().hyprsunsetCommand + " -t " + temperature + " >/dev/null 2>&1"});
                if (status != 0)
                    LOG_ERROR("Night light: Failed to set the temperature to " << temperature << "K");
                nightLightEnabled = QueryNightLight();
            },
            enabled);
    }

    // Idle handling
    bool IsHypridleEnabled()
    {
        // Cheap enough to do on the main thread (a few hundred small reads from /proc)
        return !FindProcesses(ProcessNameOfCommand(Config::Get().hypridleCommand)).empty();
    }

    void SetHypridle(bool enabled)
    {
        const std::string name = ProcessNameOfCommand(Config::Get().hypridleCommand);
        if (enabled)
        {
            if (FindProcesses(name).empty())
                StartDaemon(Config::Get().hypridleCommand);
        }
        else
        {
            for (pid_t pid : FindProcesses(name))
                kill(pid, SIGTERM);
        }
    }

    void Init(const std::string& overrideConfigLocation)
    {
        Logging::Init();

        Config::Load(overrideConfigLocation);

        Wayland::Init();

#ifdef WITH_AMD
        AMDGPU::Init();
#endif

        Workspaces::Init();

        PipeWireAudio::Init();

#ifdef WITH_SNI
        SNI::Init();
#endif

        CheckNetwork();
    }
    void FreeResources()
    {
        PipeWireAudio::Shutdown();

        Workspaces::Shutdown();

#ifdef WITH_SNI
        SNI::Shutdown();
#endif

        Wayland::Shutdown();

        Logging::Shutdown();
    }
}
