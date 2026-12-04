/**
 * @file Config.h
 * @brief The configuration (config file options and their defaults) and runtime feature flags.
 */
#pragma once
#include <string>
#include <vector>
#include <cstdint>
#include <unordered_map>
#include <map>

/// A byte rate that is either explicit or determined automatically ("auto" in the config file)
struct AutoBytes
{
    uint32_t value = 0;
    bool isAuto = true;
};

/**
 * All options of the config file, with their defaults. data/config documents every option, its
 * possible values and default; keep both in sync when adding one.
 *
 * Options are loaded once by Load() (before the bar is created) and are read-only afterwards.
 */
class Config
{
public:
    std::vector<std::string> widgetsLeft = {"Workspaces"};
    std::vector<std::string> widgetsCenter = {"Time"};
    std::vector<std::string> widgetsRight = {"Tray", "Packages", "Audio", "Network", "Disk", "VRAM", "GPU", "RAM", "CPU", "Battery", "Power"};

    // The following hardware options are detected automatically when empty (or "auto"), see Detect.h.
    // An explicit value always wins, but falls back to detection if it doesn't exist.
    std::string cpuThermalZone = "";    // File with the CPU temperature
    std::string amdGpuThermalZone = ""; // Path of the GPU temperature file relative to /sys/class/drm/<DrmAmdCard>
    std::string networkAdapter = "";    // Network interface; follows the default route when empty
    std::string drmAmdCard = "";        // The card to poll in AMDGPU.
    std::string theme = "dracula";      // Theme name, looked up in <data dirs>/gBar/themes/<theme>.(s)css
    std::string suspendCommand = "systemctl suspend";
    std::string lockCommand = "pidof hyprlock || hyprlock";
    // Logout/restart/shutdown go through hyprshutdown, which gracefully closes all clients first.
    std::string exitCommand = "hyprshutdown -t \"Logging out...\"";
    std::string rebootCommand = "hyprshutdown -t \"Restarting...\" --post-cmd \"systemctl reboot\"";
    std::string shutdownCommand = "hyprshutdown -t \"Shutting down...\" --post-cmd \"systemctl poweroff\"";
    std::string hyprsunsetCommand = "hyprsunset"; // Started if the night light is enabled and no hyprsunset is running
    std::string hypridleCommand = "hypridle";     // Started when the hypridle widget re-enables idle handling
    std::string batteryFolder = "";               // Detected automatically when empty. Otherwise e.g. /sys/class/power_supply/BAT0
    std::map<uint32_t, std::string> workspaceSymbols;
    std::string defaultWorkspaceSymbol = "";
    std::string dateTimeStyle = "%a %D - %H:%M:%S %Z";     // A sane default
    std::string dateTimeStyleFull = "%a %D - %H:%M:%S %Z"; // Shown on hover when timeFullOnHover is set
    std::string dateTimeLocale = "";                       // use system locale
    std::string diskPartition = "/";                       // should be expectable on every linux system

    // Icons
    // Symbols in front of the sensor values (hover text and tooltips)
    std::string cpuIcon = "󰻠";
    std::string ramIcon = "󰍛";
    std::string gpuIcon = "󰢮";
    std::string vramIcon = "󰍹";
    std::string diskIcon = "󰋊";
    std::string batteryIcon = "󰁹";
    std::string shutdownIcon = " ";
    std::string rebootIcon = "󰑐";
    std::string sleepIcon = "󰏤";
    std::string lockIcon = "";
    std::string exitIcon = "󰗼";
    std::string speakerMutedIcon = "󰝟";
    std::string speakerHighIcon = "󰕾";
    std::string micMutedIcon = "󰍭";
    std::string micHighIcon = "󰍬";
    std::string packageOutOfDateIcon = "󰏔 ";
    std::string networkWifiIcon = "󰖩";
    std::string networkEthernetIcon = "󰈀";
    std::string networkVpnIcon = "󰖂";
    std::string networkOtherIcon = "󰛳";
    std::string networkDisconnectedIcon = "󰖪";
    std::string networkUpIcon = "↑";
    std::string networkDownIcon = "↓";
    std::string nightLightOnIcon = "󰖔";
    std::string nightLightOffIcon = "󰖨";
    std::string hypridleEnabledIcon = "󰅶";
    std::string hypridleDisabledIcon = "󰅶";
    // WS is handled by workspaceSymbols
    // TODO: Deprecate workspaceSymbols in favor of e.g. workspaceIcon-x

    // Script that returns how many packages are out-of-date. The script should only print a number!
    // See scripts/update.sh for a human-readable version
    std::string checkPackagesCommand =
        "p=\"$(checkupdates)\"; e=$?; if [ $e -eq 127 ] ; then exit 127; fi; if [ $e -eq 2 ] ; then echo \"0\" && exit 0; fi; echo \"$p\" | wc -l";

    bool forceCSS = false;        // Whether to disable loading SCSS directly.
    bool centerWidgets = true;    // Force the center widgets to be in the center.
    bool timeFullOnHover = false; // Show dateTimeStyleFull when hovering the time widget
    bool audioRevealer = false;
    bool audioInput = false;
    bool audioNumbers = false;         // Affects both audio sliders
    bool manualFlyinAnimation = false; // Do the flyin animation via margin updating
    bool networkWidget = true;
    bool workspaceScrollOnMonitor = true; // Scroll through workspaces on monitor instead of all
    bool workspaceScrollInvert = false;   // Up = +1, instead of Up = -1
    bool workspaceHideUnused = false;     // Only display necessary workspaces (i.e. trailing empty workspaces)
    bool enableSNI = true;                // Enable tray icon
    bool sensorTooltips = false;          // Use tooltips instead of sliders for the sensors
    bool iconsAlwaysUp = false;           // Force icons to always point upwards in sidebar mode
    bool autoHide = false;                // Hide the bar until the pointer touches the screen edge

    // Controls for color progression of the network widget
    uint32_t minUploadBytes = 0; // Bottom limit of the network widgets upload. Everything below it is considered "under"
    AutoBytes maxUploadBytes; // Top limit of the network widgets upload. Everything above it is considered "over". Auto: link speed or fastest seen
    uint32_t minDownloadBytes = 0; // Bottom limit of the network widgets download. Everything above it is considered "under"
    AutoBytes
        maxDownloadBytes; // Top limit of the network widgets download. Everything above it is considered "over". Auto: link speed or fastest seen

    uint32_t audioScrollSpeed = 5; // 5% each scroll
    // Command that installs the updates; run in a terminal when the Packages widget is clicked.
    std::string updateCommand = "yay -Syu";
    // Terminal emulator for UpdateCommand. "auto" uses $TERMINAL, then the first known terminal that is installed.
    std::string terminal = "auto";
    uint32_t checkUpdateInterval = 5 * 60; // Interval to run the "checkPackagesCommand". In seconds
    uint32_t centerSpace = 300;            // How much space should be reserved for the center widgets.
    uint32_t maxTitleLength = 30;          // Maximum chars of the title widget. Longer titles will be shortened
    uint32_t numWorkspaces = 9;            // How many workspaces to display
    uint32_t sensorSize = 24;              // The size of the circular sensors
    uint32_t networkIconSize = 24;         // The size of the two network arrows
    uint32_t batteryWarnThreshold = 20;    // Threshold for color change when on battery
    uint32_t autoHideDelay = 500;          // Milliseconds until the bar hides again after the pointer left it
    uint32_t autoHideTriggerSize = 2;      // Thickness in pixels of the screen-edge strip that reveals the bar
    uint32_t nightLightTemperature = 4000; // Color temperature in Kelvin when the night light is on

    char location = 'T'; // The Location of the bar. Can be L,R,T,B

    // SNIIconSize: ["Title String"], ["Size"]
    std::unordered_map<std::string, uint32_t> sniIconSizes;
    std::unordered_map<std::string, int32_t> sniPaddingTop;
    std::unordered_map<std::string, std::string> sniIconNames;
    std::unordered_map<std::string, bool> sniDisabled;

    // Only affects outputs (i.e.: speakers, not microphones). This remaps the range of the volume; In percent
    double audioMinVolume = 0.f;   // Map the minimum volume to this value
    double audioMaxVolume = 100.f; // Map the maximum volume to this value

    // Searches the standard locations (see Paths.h) and loads the first config file found.
    // Falls back to the built-in defaults if there is none.
    static void Load(const std::string& overrideConfigLocation);
    /// The loaded configuration (defaults if there is no config file).
    static const Config& Get();
    /// The config file that was loaded, or empty. gBar reloads when it changes.
    static const std::string& GetLoadedPath();
};

/// Features that depend on files or services of the running system and can turn out to be unavailable at runtime.
/// Set (to false) by the module that detects the problem.
class RuntimeConfig
{
public:
#ifdef WITH_AMD
    bool hasAMD = true;
#else
    bool hasAMD = false;
#endif

    bool hasWorkspaces = true; // Cleared at runtime when not running under Hyprland

#ifdef WITH_SNI
    bool hasSNI = true;
#else
    bool hasSNI = false;
#endif

    bool hasNet = true;

    bool hasPackagesScript = true;

    static RuntimeConfig& Get();
};
