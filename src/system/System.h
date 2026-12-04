/**
 * @file System.h
 * @brief Access to system state and actions: sensors, network, audio, workspaces, power actions, night light and hypridle.
 *
 * Everything the widgets display or trigger goes through this namespace. Functions are meant to be called
 * from the GTK main thread unless noted otherwise.
 */
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <cstdint>
#include "Detect.h"

namespace System
{
    // ---- CPU, memory, disk, battery ----

    /// CPU usage of all cores from 0 to 1, since the last call. The first call returns 0.
    double GetCPUUsage();

    /// CPU package temperature in degrees Celsius, or 0 if no sensor was found (see CPUThermalZone).
    double GetCPUTemp();

    /// True while the battery charges or is full.
    bool IsBatteryCharging();

    /// Battery charge from 0 to 1, or -1 if there is no battery (see BatteryFolder).
    double GetBatteryPercentage();

    struct RAMInfo
    {
        double totalGiB = 0;
        double freeGiB = 0; ///< Memory available to applications, including reclaimable caches
    };
    RAMInfo GetRAMInfo();

    struct DiskInfo
    {
        std::string partition;
        double totalGiB = 0;
        double usedGiB = 0;
    };
    /// Usage of the partition configured with DiskPartition.
    DiskInfo GetDiskInfo();

#ifdef WITH_AMD
    // ---- AMD GPU (detected automatically, see DrmAmdCard) ----

    struct GPUInfo
    {
        double utilisation = 0; ///< Percent
        double coreTemp = 0;    ///< Degrees Celsius
    };
    GPUInfo GetGPUInfo();

    struct VRAMInfo
    {
        double totalGiB = 0;
        double usedGiB = 0;
    };
    VRAMInfo GetVRAMInfo();
#endif

    // ---- Audio (PipeWire) ----

    struct AudioInfo
    {
        double sinkVolume = 0; ///< Speaker volume from 0 to 1 (can exceed 1)
        bool sinkMuted = false;

        double sourceVolume = 0; ///< Microphone volume
        bool sourceMuted = false;
    };
    AudioInfo GetAudioInfo();
    void SetVolumeSink(double volume);
    void SetVolumeSource(double volume);
    void SetMutedSink(bool muted);
    void SetMutedSource(bool muted);

    // ---- Workspaces (Hyprland) ----

    enum class WorkspaceStatus
    {
        Dead,           ///< Doesn't exist (yet)
        Inactive,       ///< Exists on some monitor, has windows
        Visible,        ///< Shown on another monitor
        Current,        ///< Shown on this monitor
        Active,         ///< Shown on the focused monitor
        SpecialActive,  ///< Special workspace (scratchpad) that is shown
        SpecialInactive ///< Special workspace (scratchpad) that is hidden
    };

    /// Refreshes the workspace state from Hyprland. Call before the GetWorkspace... functions.
    void PollWorkspaces(const std::string& monitor, uint32_t numWorkspaces);
    WorkspaceStatus GetWorkspaceStatus(uint32_t workspace);
    /// Highest workspace ID that has a window (for WorkspaceHideUnused).
    uint32_t GetMaxUsedWorkspace();
    void GotoWorkspace(uint32_t workspace);
    /// @param direction '+' for the next, '-' for the previous workspace
    void GotoNextWorkspace(char direction);
    /// The icon for workspace `index` (WorkspaceSymbol / DefaultWorkspaceSymbol).
    std::string GetWorkspaceSymbol(int index);

    /// Hyprland special (scratchpad) workspaces.
    size_t GetNumSpecialWorkspaces();
    WorkspaceStatus GetSpecialWorkspaceStatus(uint32_t index);
    std::string GetSpecialWorkspaceName(uint32_t index);
    void ToggleSpecialWorkspace(uint32_t index);

    // ---- Network ----

    struct NetworkInfo
    {
        std::string name; ///< Interface carrying the connection, empty when disconnected
        Detect::NetType type = Detect::NetType::None;
        double maxUploadBps = 0; ///< Full scale of the upload indicator, in bytes per second
        double maxDownloadBps = 0;
    };
    /// The active interface and the indicator scales. The interface is detected automatically
    /// (see NetworkAdapter) and follows changes such as switching from Wi-Fi to Ethernet.
    NetworkInfo GetNetworkInfo();

    /// Upload speed in bytes per second of the active interface. `dt` is the time in seconds since the
    /// last call. Returns 0 on the first call and after the interface changed.
    double GetNetworkBpsUpload(double dt);
    /// Download speed in bytes per second, see GetNetworkBpsUpload.
    double GetNetworkBpsDownload(double dt);

    // ---- Packages ----

    /// Runs UpdateCommand in a terminal window (see Terminal). The window stays open until Enter is pressed.
    void RunUpdateInTerminal();
    /// Runs CheckPackagesCommand in the background and reports the number of out-of-date packages.
    /// One check at a time; the latest handler wins, including while delivery is queued.
    /// Delivered on the GTK main loop. The caller must guard the lifetime of captured widgets.
    void GetOutdatedPackagesAsync(std::function<void(uint32_t)>&& returnVal);

    // ---- Time and window title ----

    /// The current time. If `format` (strftime) is empty, the configured DateTimeStyle is used.
    std::string GetTime(const std::string& format = "");

    /// Title of the focused window.
    std::string GetActiveWindowTitle();

    // ---- Power actions ----

    // Shutdown, Reboot and ExitWM go through hyprctl/systemctl by default
    // (see ShutdownCommand, RebootCommand and ExitCommand). None of them block the bar.
    void Shutdown();
    void Reboot();
    void ExitWM();
    void Lock();
    void Suspend();

    // ---- Running programs ----

    /// Runs a shell command (from the config) in the background without waiting for it.
    void RunDetached(const std::string& command);

    /// Runs a program with arguments, WITHOUT a shell, and waits for it. Returns its exit status, or -1 on failure.
    /// Use this whenever an argument contains data that isn't fully controlled by us.
    int RunSync(const std::vector<std::string>& argv);

    // ---- Night light (hyprsunset) ----

    /// Enabled means hyprsunset is running with a temperature below neutral (6500K). Returns the cached
    /// state, which RefreshNightLight updates asynchronously. Never blocks.
    bool IsNightLightEnabled();
    /// Queries hyprsunset on a worker thread and updates the cached state.
    void RefreshNightLight();
    /// Turns the night light on (NightLightTemperature) or off (neutral), starting hyprsunset if needed. Never blocks.
    void SetNightLight(bool enabled);

    // ---- Idle handling (hypridle) ----

    /// True while a hypridle process of the current user runs.
    bool IsHypridleEnabled();
    /// Starts hypridle, or stops it (SIGTERM) to temporarily disable idle handling.
    void SetHypridle(bool enabled);

    // ---- Lifecycle ----

    /// Loads the config and connects to Wayland, PipeWire, the tray and detects hardware. Call once at startup.
    void Init(const std::string& overrideConfigLocation);
    /// Releases everything acquired by Init.
    void FreeResources();
}
