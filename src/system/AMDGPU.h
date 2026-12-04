/**
 * @file AMDGPU.h
 * @brief AMD GPU utilization, temperature and VRAM via sysfs (/sys/class/drm).
 */
#include "Common.h"
#include "Config.h"
#include "Detect.h"

#include <fstream>

#ifdef WITH_AMD
namespace AMDGPU
{
    static const char* drmCardPrefix = "/sys/class/drm/";
    // Resolved in Init: from the config or detected automatically
    static std::string cardPath; // e.g. /sys/class/drm/card1
    static std::string tempFile;
    static const char* utilizationFile = "/device/gpu_busy_percent";
    static const char* vramTotalFile = "/device/mem_info_vram_total";
    static const char* vramUsedFile = "/device/mem_info_vram_used";

    inline void Init()
    {
        // An explicitly configured card wins if it works, otherwise detect it
        std::string configured = Config::Get().drmAmdCard;
        if (!configured.empty() && !std::ifstream(drmCardPrefix + configured + utilizationFile).is_open())
            LOG("Warning: DrmAmdCard \"" << configured << "\" is not an AMD GPU, trying to detect it.");

        auto gpu = Detect::FindAmdGpu(configured);
        if (!gpu)
        {
            LOG("AMD GPU not found, disabling AMD GPU");
            RuntimeConfig::Get().hasAMD = false;
            return;
        }
        cardPath = gpu->cardPath;
        tempFile = gpu->tempFile;

        const std::string& zone = Config::Get().amdGpuThermalZone;
        if (!zone.empty())
        {
            if (std::ifstream(cardPath + zone).is_open())
                tempFile = cardPath + zone;
            else
                LOG("Warning: AmdGPUThermalZone \"" << zone << "\" not found, using " << (tempFile.empty() ? "no sensor" : tempFile));
        }
        LOG("AMD GPU: " << cardPath << ", temperature: " << (tempFile.empty() ? "<none>" : tempFile));
    }

    inline uint32_t GetUtilization()
    {
        if (!RuntimeConfig::Get().hasAMD)
        {
            LOG("Error: Called AMD GetUtilization, but AMD GPU wasn't found!");
            return {};
        }

        std::ifstream file(cardPath + utilizationFile);
        std::string line;
        std::getline(file, line);
        return Utils::ParseNumberOr<uint32_t>(line, 0);
    }

    inline uint32_t GetTemperature()
    {
        if (!RuntimeConfig::Get().hasAMD)
        {
            LOG("Error: Called AMD GetTemperature, but AMD GPU wasn't found!");
            return {};
        }

        std::ifstream file(tempFile);

        std::string line;
        std::getline(file, line);
        return Utils::ParseNumberOr<uint32_t>(line, 0) / 1000;
    }

    struct VRAM
    {
        uint64_t totalB;
        uint64_t usedB;
    };

    inline VRAM GetVRAM()
    {
        if (!RuntimeConfig::Get().hasAMD)
        {
            LOG("Error: Called AMD GetVRAM, but AMD GPU wasn't found!");
            return {};
        }
        VRAM mem{};

        std::ifstream file(cardPath + vramTotalFile);
        std::string line;
        std::getline(file, line);
        mem.totalB = Utils::ParseNumberOr<uint64_t>(line, 0);

        file = std::ifstream(cardPath + vramUsedFile);
        std::getline(file, line);
        mem.usedB = Utils::ParseNumberOr<uint64_t>(line, 0);

        return mem;
    }
}
#endif
