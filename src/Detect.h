#pragma once
#include <cstdint>
#include <optional>
#include <string>

// Automatic detection of hardware paths, so that users don't have to configure them.
// All functions take the sysfs/procfs roots as parameters to make them testable.
namespace Detect
{
    enum class NetType
    {
        None, // No usable connection
        Ethernet,
        Wifi,
        Vpn,
        Other
    };

    struct NetworkInterface
    {
        std::string name;
        NetType type = NetType::None;
    };

    // Determines the interface that carries the internet connection:
    //  1. `preferred` (the NetworkAdapter config option), if it exists
    //  2. The interface of the default route with the lowest metric (VPNs only if there is nothing else)
    //  3. The first physical interface that is up
    NetworkInterface FindNetworkInterface(const std::string& preferred, const std::string& sysRoot = "/sys",
                                          const std::string& procRoot = "/proc");

    // Negotiated link speed in bytes per second. 0 if unknown (e.g. Wi-Fi, which has no stable rate).
    uint64_t NetworkLinkSpeed(const NetworkInterface& iface, const std::string& sysRoot = "/sys");

    // Path of the file with the CPU package temperature (millidegrees Celsius), or "".
    std::string FindCpuTempFile(const std::string& sysRoot = "/sys");

    struct AmdGpu
    {
        std::string cardPath;  // e.g. /sys/class/drm/card1
        std::string tempFile;  // hwmon temperature input, may be empty
    };
    // `preferredCard` (e.g. "card0") is used if it is an AMD GPU, otherwise the AMD GPU with most VRAM.
    std::optional<AmdGpu> FindAmdGpu(const std::string& preferredCard, const std::string& sysRoot = "/sys");

    // Folder of the system battery below /sys/class/power_supply (ignores peripherals), or "".
    std::string FindBatteryFolder(const std::string& sysRoot = "/sys");
}
