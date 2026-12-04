/**
 * @file Detect.cpp
 * @brief Automatic hardware detection from sysfs/procfs.
 */
#include "Detect.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace fs = std::filesystem;

namespace Detect
{
    static std::string ReadLine(const fs::path& path)
    {
        std::ifstream file(path);
        std::string line;
        if (file)
            std::getline(file, line);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        return line;
    }

    static bool Exists(const fs::path& path)
    {
        std::error_code error;
        return fs::exists(path, error);
    }

    // Sorted directory entries, for deterministic results
    static std::vector<fs::path> List(const fs::path& dir)
    {
        std::vector<fs::path> entries;
        std::error_code error;
        for (auto& entry : fs::directory_iterator(dir, error))
            entries.push_back(entry.path());
        std::sort(entries.begin(), entries.end(),
                  [](const fs::path& a, const fs::path& b)
                  {
                      // Natural-ish order: shorter names first (hwmon2 before hwmon10)
                      std::string x = a.filename().string(), y = b.filename().string();
                      return x.size() != y.size() ? x.size() < y.size() : x < y;
                  });
        return entries;
    }

    static bool StartsWith(const std::string& s, const char* prefix)
    {
        return s.rfind(prefix, 0) == 0;
    }

    // ---- Network ----

    static NetType ClassifyInterface(const fs::path& iface)
    {
        const std::string name = iface.filename().string();
        if (Exists(iface / "wireless") || Exists(iface / "phy80211"))
            return NetType::Wifi;

        std::ifstream uevent(iface / "uevent");
        std::string line;
        while (std::getline(uevent, line))
        {
            if (line == "DEVTYPE=wireguard" || line == "DEVTYPE=wlan")
                return line == "DEVTYPE=wlan" ? NetType::Wifi : NetType::Vpn;
        }
        if (StartsWith(name, "tun") || StartsWith(name, "tap") || StartsWith(name, "wg") || StartsWith(name, "tailscale") ||
            StartsWith(name, "ppp") || StartsWith(name, "ipsec") || StartsWith(name, "proton") || StartsWith(name, "nordlynx"))
            return NetType::Vpn;

        // ARPHRD_ETHER
        if (ReadLine(iface / "type") == "1")
            return NetType::Ethernet;
        return NetType::Other;
    }

    // Bridges, containers, VMs...: Never the "real" connection
    static bool IsVirtualContainerInterface(const fs::path& iface)
    {
        const std::string name = iface.filename().string();
        return StartsWith(name, "veth") || StartsWith(name, "docker") || StartsWith(name, "br-") || StartsWith(name, "virbr") ||
               StartsWith(name, "vmnet") || StartsWith(name, "vboxnet") || StartsWith(name, "lxc") || StartsWith(name, "podman") ||
               StartsWith(name, "cni") || StartsWith(name, "flannel") || Exists(iface / "bridge");
    }

    static bool IsUp(const fs::path& iface)
    {
        std::string state = ReadLine(iface / "operstate");
        return state == "up" || (state == "unknown" && ReadLine(iface / "carrier") == "1");
    }

    NetworkInterface FindNetworkInterface(const std::string& preferred, const std::string& sysRoot, const std::string& procRoot)
    {
        const fs::path netDir = fs::path(sysRoot) / "class/net";
        auto make = [&](const std::string& name)
        {
            return NetworkInterface{name, ClassifyInterface(netDir / name)};
        };

        if (!preferred.empty() && Exists(netDir / preferred))
        {
            NetworkInterface iface = make(preferred);
            if (iface.type == NetType::None)
                iface.type = NetType::Other;
            return iface;
        }

        // Default routes, lowest metric first. /proc/net/route columns: Iface Destination Gateway Flags RefCnt Use Metric ...
        struct Route
        {
            std::string name;
            long metric = 0;
        };
        std::vector<Route> routes;
        std::ifstream routeFile(fs::path(procRoot) / "net/route");
        std::string line;
        std::getline(routeFile, line); // Header
        while (std::getline(routeFile, line))
        {
            // Iface Destination Gateway Flags RefCnt Use Metric ... (addresses and flags are hexadecimal)
            std::istringstream fields(line);
            std::string name;
            unsigned destination = 1, gateway = 0, flags = 0, refCnt = 0, use = 0;
            long metric = 0;
            fields >> name >> std::hex >> destination >> gateway >> flags >> std::dec >> refCnt >> use >> metric;
            // 0x1 = RTF_UP. A destination of 0.0.0.0 is the default route
            if (!fields.fail() && destination == 0 && (flags & 0x1) && Exists(netDir / name))
                routes.push_back({name, metric});
        }
        std::stable_sort(routes.begin(), routes.end(),
                         [](const Route& a, const Route& b)
                         {
                             return a.metric < b.metric;
                         });

        std::string vpn;
        for (auto& route : routes)
        {
            NetworkInterface iface = make(route.name);
            if (iface.type == NetType::Vpn)
            {
                if (vpn.empty())
                    vpn = route.name;
                continue;
            }
            if (!IsVirtualContainerInterface(netDir / route.name))
                return iface;
        }

        // No default route: the best physical interface that is up (Ethernet before Wi-Fi)
        std::string wifi;
        for (auto& path : List(netDir))
        {
            const std::string name = path.filename().string();
            if (name == "lo" || IsVirtualContainerInterface(path) || !IsUp(path))
                continue;
            NetType type = ClassifyInterface(path);
            if (type == NetType::Vpn && vpn.empty())
                vpn = name;
            if (type == NetType::Ethernet)
                return {name, type};
            if (type == NetType::Wifi && wifi.empty())
                wifi = name;
        }
        if (!wifi.empty())
            return make(wifi);
        if (!vpn.empty())
            return make(vpn);
        return {};
    }

    uint64_t NetworkLinkSpeed(const NetworkInterface& iface, const std::string& sysRoot)
    {
        if (iface.type != NetType::Ethernet)
            return 0;
        // In Mbit/s, -1 if unknown
        std::string speed = ReadLine(fs::path(sysRoot) / "class/net" / iface.name / "speed");
        long mbit = speed.empty() ? -1 : strtol(speed.c_str(), nullptr, 10);
        return mbit > 0 ? (uint64_t)mbit * 1000 * 1000 / 8 : 0;
    }

    // ---- CPU ----

    // Returns the temperature input of `hwmon`, preferring a label out of `labels`.
    static std::string PickTemp(const fs::path& hwmon, const std::vector<std::string>& labels)
    {
        std::string fallback;
        for (auto& path : List(hwmon))
        {
            const std::string file = path.filename().string();
            if (!StartsWith(file, "temp") || file.size() < 11 || file.compare(file.size() - 6, 6, "_input") != 0)
                continue;
            std::string label = ReadLine(hwmon / (file.substr(0, file.size() - 6) + "_label"));
            if (std::find(labels.begin(), labels.end(), label) != labels.end())
                return path.string();
            if (fallback.empty())
                fallback = path.string();
        }
        return fallback;
    }

    std::string FindCpuTempFile(const std::string& sysRoot)
    {
        // Drivers in order of preference. First entry: hwmon name, then the labels of the package sensor.
        struct Driver
        {
            const char* name = "";
            std::vector<std::string> labels;
        };
        const std::vector<Driver> drivers = {
            {"k10temp",     {"Tctl", "Tdie"}}, // AMD
            {"zenpower",    {"Tctl", "Tdie"}},
            {"coretemp",    {"Package id 0"}}, // Intel
            {"cpu_thermal", {}              }, // ARM (Raspberry Pi, ...)
            {"cpu-thermal", {}              },
            {"k8temp",      {}              },
        };

        const auto hwmons = List(fs::path(sysRoot) / "class/hwmon");
        for (const auto& driver : drivers)
        {
            for (const auto& hwmon : hwmons)
            {
                if (ReadLine(hwmon / "name") != driver.name)
                    continue;
                std::string file = PickTemp(hwmon, driver.labels);
                if (!file.empty())
                    return file;
            }
        }

        // Generic thermal zones
        const char* zoneTypes[] = {"x86_pkg_temp", "cpu-thermal", "cpu_thermal", "soc_thermal", "acpitz"};
        const auto zones = List(fs::path(sysRoot) / "class/thermal");
        for (const char* type : zoneTypes)
        {
            for (auto& zone : zones)
            {
                if (StartsWith(zone.filename().string(), "thermal_zone") && ReadLine(zone / "type") == type && Exists(zone / "temp"))
                    return (zone / "temp").string();
            }
        }
        return "";
    }

    // ---- GPU ----

    static uint64_t AmdVram(const fs::path& card)
    {
        std::string total = ReadLine(card / "device/mem_info_vram_total");
        return total.empty() ? 0 : strtoull(total.c_str(), nullptr, 10);
    }

    static bool IsAmdCard(const fs::path& card)
    {
        // 0x1002 = AMD. gpu_busy_percent is needed by the GPU widget
        return ReadLine(card / "device/vendor") == "0x1002" && Exists(card / "device/gpu_busy_percent");
    }

    std::optional<AmdGpu> FindAmdGpu(const std::string& preferredCard, const std::string& sysRoot)
    {
        const fs::path drm = fs::path(sysRoot) / "class/drm";
        fs::path best;
        if (!preferredCard.empty() && IsAmdCard(drm / preferredCard))
        {
            best = drm / preferredCard;
        }
        else
        {
            uint64_t bestVram = 0;
            for (auto& path : List(drm))
            {
                const std::string name = path.filename().string();
                // card0, card1, ... (not card0-DP-1 connectors)
                if (!StartsWith(name, "card") || name.find('-') != std::string::npos || !IsAmdCard(path))
                    continue;
                uint64_t vram = AmdVram(path);
                if (best.empty() || vram > bestVram)
                {
                    best = path;
                    bestVram = vram;
                }
            }
        }
        if (best.empty())
            return std::nullopt;

        AmdGpu gpu;
        gpu.cardPath = best.string();
        for (const auto& hwmon : List(best / "device/hwmon"))
        {
            std::string file = PickTemp(hwmon, {"edge"});
            if (!file.empty())
            {
                gpu.tempFile = file;
                break;
            }
        }
        return gpu;
    }

    // ---- Battery ----

    std::string FindBatteryFolder(const std::string& sysRoot)
    {
        for (auto& supply : List(fs::path(sysRoot) / "class/power_supply"))
        {
            // Skip mains adapters, UPSes and peripherals (wireless mice, ...; scope "Device")
            if (ReadLine(supply / "type") == "Battery" && ReadLine(supply / "scope") != "Device")
                return supply.string();
        }
        return "";
    }
}
