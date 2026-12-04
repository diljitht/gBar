#pragma once
#include <functional>
#include <string>
#include <vector>
#include <cstdint>
#include "Detect.h"

namespace System
{
    // From 0-1, all cores. The first sample returns zero.
    double GetCPUUsage();
    // Tctl
    double GetCPUTemp();

    bool IsBatteryCharging();
    double GetBatteryPercentage();

    struct RAMInfo
    {
        double totalGiB;
        double freeGiB;
    };
    RAMInfo GetRAMInfo();

#ifdef WITH_AMD
    struct GPUInfo
    {
        double utilisation;
        double coreTemp;
    };
    GPUInfo GetGPUInfo();

    struct VRAMInfo
    {
        double totalGiB;
        double usedGiB;
    };
    VRAMInfo GetVRAMInfo();
#endif

    struct DiskInfo
    {
        std::string partition;
        double totalGiB;
        double usedGiB;
    };
    DiskInfo GetDiskInfo();


    struct AudioInfo
    {
        double sinkVolume;
        bool sinkMuted;

        double sourceVolume;
        bool sourceMuted;
    };
    AudioInfo GetAudioInfo();
    void SetVolumeSink(double volume);
    void SetVolumeSource(double volume);
    void SetMutedSink(bool muted);
    void SetMutedSource(bool muted);

    enum class WorkspaceStatus
    {
        Dead,
        Inactive,
        Visible,
        Current,
        Active,
        SpecialActive,
        SpecialInactive
    };
    void PollWorkspaces(const std::string& monitor, uint32_t numWorkspaces);
    WorkspaceStatus GetWorkspaceStatus(uint32_t workspace);
    uint32_t GetMaxUsedWorkspace();
    void GotoWorkspace(uint32_t workspace);
    // direction: + or -
    void GotoNextWorkspace(char direction);
    std::string GetWorkspaceSymbol(int index);

    // Hyprland special (scratchpad) workspaces. Unsupported elsewhere.
    size_t GetNumSpecialWorkspaces();
    WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index);
    std::string GetSpecialWorkspaceName(uint32_t index);
    void ToggleSpecialWorkspace(uint32_t index);

    struct NetworkInfo
    {
        std::string name;                         // Interface carrying the connection, empty when disconnected
        Detect::NetType type = Detect::NetType::None;
        double maxUploadBps = 0;                  // Full scale of the upload indicator
        double maxDownloadBps = 0;
    };
    // The active interface is detected automatically (see NetworkAdapter), and follows changes.
    NetworkInfo GetNetworkInfo();

    // Bytes per second upload. dx is time since last call. Will always return 0 on first run
    double GetNetworkBpsUpload(double dt);
    // Bytes per second download. dx is time since last call. Will always return 0 on first run
    double GetNetworkBpsDownload(double dt);

    // One check at a time; the latest handler wins, including while delivery is queued.
    // Delivered on the GTK main loop. The caller must guard the lifetime of captured widgets.
    void GetOutdatedPackagesAsync(std::function<void(uint32_t)>&& returnVal);

    // Get the current time. If format is empty, the configured DateTimeStyle is used.
    std::string GetTime(const std::string& format = "");

    std::string GetActiveWindowTitle();

    // Power actions. Shutdown, Reboot and ExitWM go through hyprshutdown by default
    // (see ShutdownCommand, RebootCommand and ExitCommand). None of them block the bar.
    void Shutdown();
    void Reboot();
    void ExitWM();
    void Lock();
    void Suspend();

    // Runs a shell command in the background without waiting for it.
    void RunDetached(const std::string& command);

    // Night light via hyprsunset. Neither function blocks.
    // Enabled means hyprsunset is running with a temperature below neutral (6500K).
    bool IsNightLightEnabled();            // Cached; refreshed asynchronously by RefreshNightLight
    void RefreshNightLight();
    void SetNightLight(bool enabled);

    // Idle handling via hypridle. "Enabled" means the hypridle process is running.
    bool IsHypridleEnabled();
    void SetHypridle(bool enabled);

    void Init(const std::string& overrideConfigLocation);
    void FreeResources();
}
