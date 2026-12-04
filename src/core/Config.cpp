/**
 * @file Config.cpp
 * @brief Config file lookup and parsing.
 */
#include "Config.h"
#include "Common.h"
#include "Paths.h"

#include <fstream>
#include <charconv>
#include <cmath>

static Config config;
static std::string loadedConfigPath;

const Config& Config::Get()
{
    return config;
}

const std::string& Config::GetLoadedPath()
{
    return loadedConfigPath;
}

template<typename T>
bool ApplyProperty(T& propertyToSet, const std::string_view& value)
{
    T parsed{};
    auto numeric = value;
    if (!numeric.empty() && numeric.front() == '+')
        numeric.remove_prefix(1);
    if (!numeric.empty() && !(value.front() == '+' && numeric.front() == '-'))
    {
        auto result = std::from_chars(numeric.data(), numeric.data() + numeric.size(), parsed);
        if (result.ec == std::errc{} && result.ptr == numeric.data() + numeric.size())
        {
            propertyToSet = parsed;
            return true;
        }
    }
    LOG_ERROR("Invalid numeric property: " << value);
    return false;
}

template<>
bool ApplyProperty<std::string>(std::string& propertyToSet, const std::string_view& value)
{
    propertyToSet = value;

    // Escape characters. This is a very hacky way to this, I know.
    // TODO: Do something more efficient
    Utils::Replace(propertyToSet, "\\n", "\n");
    Utils::Replace(propertyToSet, "\\\\", "\\");
    Utils::Replace(propertyToSet, "\\t", "\t");
    Utils::Replace(propertyToSet, "\\s", " ");
    return true;
}

template<>
bool ApplyProperty<double>(double& propertyToSet, const std::string_view& value)
{
    double parsed{};
    auto numeric = value;
    if (!numeric.empty() && numeric.front() == '+')
        numeric.remove_prefix(1);
    if (!numeric.empty() && !(value.front() == '+' && numeric.front() == '-'))
    {
        auto result = std::from_chars(numeric.data(), numeric.data() + numeric.size(), parsed);
        if (result.ec == std::errc{} && result.ptr == numeric.data() + numeric.size() && std::isfinite(parsed))
        {
            propertyToSet = parsed;
            return true;
        }
    }
    LOG_ERROR("Invalid numeric property: " << value);
    return false;
}

template<>
bool ApplyProperty<AutoBytes>(AutoBytes& propertyToSet, const std::string_view& value)
{
    if (value == "auto")
    {
        propertyToSet = AutoBytes{};
        return true;
    }
    uint32_t parsed = 0;
    if (!ApplyProperty(parsed, value))
        return false;
    propertyToSet = AutoBytes{parsed, false};
    return true;
}

template<>
bool ApplyProperty<char>(char& propertyToSet, const std::string_view& value)
{
    if (value.size() != 1)
    {
        LOG_ERROR("Invalid size for char property: " << value);
        return false;
    }
    propertyToSet = value[0];
    return true;
}

template<>
bool ApplyProperty<bool>(bool& propertyToSet, const std::string_view& value)
{
    // Why, C++?
    if (value == "true")
    {
        propertyToSet = true;
    }
    else if (value == "false")
    {
        propertyToSet = false;
    }
    else
    {
        LOG_ERROR("Invalid value for bool property: " << value);
        return false;
    }
    return true;
}

// Why does C++ not have partial template specialization?
template<typename First, typename Second>
bool ApplyProperty(std::pair<First, Second>& propertyToSet, const std::string_view& value)
{
    // TODO: Ignore escaped delimiter (e.g. \, is the same as ,)
    const char delim = ',';
    const char* whitespace = " \t";
    size_t delimPos = value.find(delim);
    if (delimPos == std::string::npos)
    {
        return false;
    }
    std::string_view before = value.substr(0, delimPos);
    std::string_view after = value.substr(delimPos + 1);

    // Strip whitespaces for before
    size_t beginBefore = before.find_first_not_of(whitespace);
    size_t endBefore = before.find_last_not_of(whitespace);
    size_t beginAfter = after.find_first_not_of(whitespace);
    if (beginBefore == std::string_view::npos || beginAfter == std::string_view::npos)
        return false;
    before = before.substr(beginBefore, endBefore - beginBefore + 1);

    // Strip whitespace for after
    after = after.substr(beginAfter, after.find_last_not_of(whitespace) - beginAfter + 1);

    auto parsed = propertyToSet;
    if (!ApplyProperty(parsed.first, before) || !ApplyProperty(parsed.second, after))
        return false;
    propertyToSet = std::move(parsed);
    return true;
}

template<typename T>
bool ApplyProperty(std::vector<T>& propertyToSet, const std::string_view& value)
{
    propertyToSet.clear();
    // Delete []
    size_t beginBracket = value.find('[');
    size_t endBracket = value.find(']');
    if (beginBracket == std::string::npos || endBracket == std::string::npos)
    {
        LOG_ERROR("Missing [ or ] for vector property!");
        return false;
    }
    std::string_view elems = value.substr(beginBracket, endBracket - beginBracket + 1);
    size_t beginString = 0;
    while (true)
    {
        // Find first not whitespace
        beginString = elems.find_first_not_of("[ \t", beginString);
        size_t endString = elems.find_first_of(",]", beginString);
        if (beginString == std::string::npos || endString == std::string::npos)
            break;

        // Append to property
        std::string_view elem = elems.substr(beginString, endString - beginString);
        // Trim trailing whitespace; "[]" (an empty list) yields no element
        elem = elem.substr(0, elem.find_last_not_of(" \t") + 1);
        if (!elem.empty())
            propertyToSet.push_back(std::string(elem));
        beginString = ++endString;
    }
    return true;
}

template<typename T, std::enable_if_t<!Utils::IsMapLike<T>, bool> = true>
bool AddConfigVar(const std::string& propertyName, T& propertyToSet, std::string_view line, bool& setConfig)
{
    const char* whitespace = " \t";
    if (setConfig)
    {
        // Don't bother, already found something else
        return false;
    }

    // Strip empty space at the beginning
    size_t firstChar = line.find_last_not_of(whitespace);
    if (firstChar == std::string::npos)
    {
        // Line is empty, don't need to check anymore
        setConfig = true;
        return false;
    }
    line = line.substr(line.find_first_not_of(whitespace));

    // Check if line starts with [propertyName]:
    if (line.find(propertyName + ":") != 0)
    {
        return false;
    }
    size_t colon = line.find(':');

    // Now get the value part
    std::string_view value = line.substr(colon + 1);
    size_t beginValue = value.find_first_not_of(whitespace);
    size_t endValue = value.find_last_not_of(whitespace);
    if (beginValue == std::string::npos || endValue == std::string::npos)
    {
        value = "";
    }
    else
    {
        value = value.substr(beginValue, endValue - beginValue + 1);
    }

    // Set value
    bool valid = ApplyProperty(propertyToSet, value);
    if (valid)
    {
        LOG("Set value for " << propertyName << ": " << value);
    }
    else
    {
        LOG_ERROR("Invalid value for " << propertyName << ": " << value);
    }

    setConfig = true;
    return valid;
}

// Specialization for std::[unordered_]map
template<typename MapLike, std::enable_if_t<Utils::IsMapLike<MapLike>, bool> = true>
void AddConfigVar(const std::string& propertyName, MapLike& propertyToSet, std::string_view line, bool& setConfig)
{
    std::pair<typename MapLike::key_type, typename MapLike::mapped_type> buf{};
    if (AddConfigVar(propertyName, buf, line, setConfig))
    {
        // This was found
        propertyToSet[buf.first] = buf.second;
    }
}

void Config::Load(const std::string& overrideConfigLocation)
{
    loadedConfigPath = Paths::FirstReadable(Paths::ConfigCandidates(overrideConfigLocation));
    if (loadedConfigPath.empty())
    {
        LOG("No config file found, using built-in defaults.");
        return;
    }
    LOG("Info: Loading config " << loadedConfigPath);
    std::ifstream file(loadedConfigPath);
    if (!file.is_open())
    {
        LOG_ERROR("Failed opening config " << loadedConfigPath);
        return;
    }
    std::string line;
    while (std::getline(file, line))
    {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        std::string_view lineView = {line};
        // Strip comments
        size_t comment = line.find_first_of('#');
        if (comment == 0)
        {
            continue;
        }
        if (comment != std::string_view::npos)
        {
            lineView = lineView.substr(0, comment);
        }

        bool foundProperty = false;
        AddConfigVar("WidgetsLeft", config.widgetsLeft, lineView, foundProperty);
        AddConfigVar("WidgetsCenter", config.widgetsCenter, lineView, foundProperty);
        AddConfigVar("WidgetsRight", config.widgetsRight, lineView, foundProperty);

        AddConfigVar("CPUThermalZone", config.cpuThermalZone, lineView, foundProperty);
        AddConfigVar("AmdGPUThermalZone", config.amdGpuThermalZone, lineView, foundProperty);
        AddConfigVar("NetworkAdapter", config.networkAdapter, lineView, foundProperty);
        AddConfigVar("DrmAmdCard", config.drmAmdCard, lineView, foundProperty);
        AddConfigVar("Theme", config.theme, lineView, foundProperty);
        AddConfigVar("RebootCommand", config.rebootCommand, lineView, foundProperty);
        AddConfigVar("ShutdownCommand", config.shutdownCommand, lineView, foundProperty);
        AddConfigVar("HyprsunsetCommand", config.hyprsunsetCommand, lineView, foundProperty);
        AddConfigVar("HypridleCommand", config.hypridleCommand, lineView, foundProperty);
        AddConfigVar("SuspendCommand", config.suspendCommand, lineView, foundProperty);
        AddConfigVar("LockCommand", config.lockCommand, lineView, foundProperty);
        AddConfigVar("ExitCommand", config.exitCommand, lineView, foundProperty);
        AddConfigVar("BatteryFolder", config.batteryFolder, lineView, foundProperty);
        AddConfigVar("DefaultWorkspaceSymbol", config.defaultWorkspaceSymbol, lineView, foundProperty);
        AddConfigVar("DateTimeStyle", config.dateTimeStyle, lineView, foundProperty);
        AddConfigVar("DateTimeStyleFull", config.dateTimeStyleFull, lineView, foundProperty);
        AddConfigVar("DateTimeLocale", config.dateTimeLocale, lineView, foundProperty);
        AddConfigVar("CheckPackagesCommand", config.checkPackagesCommand, lineView, foundProperty);
        AddConfigVar("UpdateCommand", config.updateCommand, lineView, foundProperty);
        AddConfigVar("Terminal", config.terminal, lineView, foundProperty);
        AddConfigVar("DiskPartition", config.diskPartition, lineView, foundProperty);

        AddConfigVar("CPUIcon", config.cpuIcon, lineView, foundProperty);
        AddConfigVar("RAMIcon", config.ramIcon, lineView, foundProperty);
        AddConfigVar("GPUIcon", config.gpuIcon, lineView, foundProperty);
        AddConfigVar("VRAMIcon", config.vramIcon, lineView, foundProperty);
        AddConfigVar("DiskIcon", config.diskIcon, lineView, foundProperty);
        AddConfigVar("BatteryIcon", config.batteryIcon, lineView, foundProperty);
        AddConfigVar("ShutdownIcon", config.shutdownIcon, lineView, foundProperty);
        AddConfigVar("RebootIcon", config.rebootIcon, lineView, foundProperty);
        AddConfigVar("SleepIcon", config.sleepIcon, lineView, foundProperty);
        AddConfigVar("LockIcon", config.lockIcon, lineView, foundProperty);
        AddConfigVar("ExitIcon", config.exitIcon, lineView, foundProperty);
        AddConfigVar("SpeakerMutedIcon", config.speakerMutedIcon, lineView, foundProperty);
        AddConfigVar("SpeakerHighIcon", config.speakerHighIcon, lineView, foundProperty);
        AddConfigVar("MicMutedIcon", config.micMutedIcon, lineView, foundProperty);
        AddConfigVar("MicHighIcon", config.micHighIcon, lineView, foundProperty);
        AddConfigVar("PackageOutOfDateIcon", config.packageOutOfDateIcon, lineView, foundProperty);
        AddConfigVar("NetworkWifiIcon", config.networkWifiIcon, lineView, foundProperty);
        AddConfigVar("NetworkEthernetIcon", config.networkEthernetIcon, lineView, foundProperty);
        AddConfigVar("NetworkVpnIcon", config.networkVpnIcon, lineView, foundProperty);
        AddConfigVar("NetworkOtherIcon", config.networkOtherIcon, lineView, foundProperty);
        AddConfigVar("NetworkDisconnectedIcon", config.networkDisconnectedIcon, lineView, foundProperty);
        AddConfigVar("NetworkUpIcon", config.networkUpIcon, lineView, foundProperty);
        AddConfigVar("NetworkDownIcon", config.networkDownIcon, lineView, foundProperty);
        AddConfigVar("NightLightOnIcon", config.nightLightOnIcon, lineView, foundProperty);
        AddConfigVar("NightLightOffIcon", config.nightLightOffIcon, lineView, foundProperty);
        AddConfigVar("HypridleEnabledIcon", config.hypridleEnabledIcon, lineView, foundProperty);
        AddConfigVar("HypridleDisabledIcon", config.hypridleDisabledIcon, lineView, foundProperty);

        AddConfigVar("ForceCSS", config.forceCSS, lineView, foundProperty);
        AddConfigVar("CenterWidgets", config.centerWidgets, lineView, foundProperty);
        AddConfigVar("TimeFullOnHover", config.timeFullOnHover, lineView, foundProperty);
        AddConfigVar("AudioInput", config.audioInput, lineView, foundProperty);
        AddConfigVar("AudioRevealer", config.audioRevealer, lineView, foundProperty);
        AddConfigVar("AudioNumbers", config.audioNumbers, lineView, foundProperty);
        AddConfigVar("ManualFlyinAnimation", config.manualFlyinAnimation, lineView, foundProperty);
        AddConfigVar("NetworkWidget", config.networkWidget, lineView, foundProperty);
        AddConfigVar("WorkspaceScrollOnMonitor", config.workspaceScrollOnMonitor, lineView, foundProperty);
        AddConfigVar("WorkspaceScrollInvert", config.workspaceScrollInvert, lineView, foundProperty);
        AddConfigVar("WorkspaceHideUnused", config.workspaceHideUnused, lineView, foundProperty);
        // Removed: Hyprland IPC is the only workspace backend. Accepted for old configs.
        bool ignoredIPC = true;
        bool hasFoundIPC = foundProperty;
        AddConfigVar("UseHyprlandIPC", ignoredIPC, lineView, foundProperty);
        if (foundProperty && !hasFoundIPC)
            LOG("Note: \"UseHyprlandIPC\" is obsolete and ignored; gBar always uses Hyprland IPC.");
        AddConfigVar("EnableSNI", config.enableSNI, lineView, foundProperty);
        AddConfigVar("SensorTooltips", config.sensorTooltips, lineView, foundProperty);
        AddConfigVar("IconsAlwaysUp", config.iconsAlwaysUp, lineView, foundProperty);
        AddConfigVar("AutoHide", config.autoHide, lineView, foundProperty);

        AddConfigVar("MinUploadBytes", config.minUploadBytes, lineView, foundProperty);
        AddConfigVar("MaxUploadBytes", config.maxUploadBytes, lineView, foundProperty);
        AddConfigVar("MinDownloadBytes", config.minDownloadBytes, lineView, foundProperty);
        AddConfigVar("MaxDownloadBytes", config.maxDownloadBytes, lineView, foundProperty);

        AddConfigVar("CheckUpdateInterval", config.checkUpdateInterval, lineView, foundProperty);
        AddConfigVar("CenterSpace", config.centerSpace, lineView, foundProperty);
        AddConfigVar("MaxTitleLength", config.maxTitleLength, lineView, foundProperty);
        AddConfigVar("NumWorkspaces", config.numWorkspaces, lineView, foundProperty);
        AddConfigVar("AudioScrollSpeed", config.audioScrollSpeed, lineView, foundProperty);
        AddConfigVar("SensorSize", config.sensorSize, lineView, foundProperty);
        AddConfigVar("NetworkIconSize", config.networkIconSize, lineView, foundProperty);
        AddConfigVar("BatteryWarnThreshold", config.batteryWarnThreshold, lineView, foundProperty);
        AddConfigVar("AutoHideDelay", config.autoHideDelay, lineView, foundProperty);
        AddConfigVar("AutoHideTriggerSize", config.autoHideTriggerSize, lineView, foundProperty);
        AddConfigVar("NightLightTemperature", config.nightLightTemperature, lineView, foundProperty);

        AddConfigVar("AudioMinVolume", config.audioMinVolume, lineView, foundProperty);
        AddConfigVar("AudioMaxVolume", config.audioMaxVolume, lineView, foundProperty);

        AddConfigVar("Location", config.location, lineView, foundProperty);

        AddConfigVar("SNIIconSize", config.sniIconSizes, lineView, foundProperty);
        AddConfigVar("SNIPaddingTop", config.sniPaddingTop, lineView, foundProperty);
        AddConfigVar("SNIIconName", config.sniIconNames, lineView, foundProperty);
        AddConfigVar("SNIDisabled", config.sniDisabled, lineView, foundProperty);
        AddConfigVar("WorkspaceSymbol", config.workspaceSymbols, lineView, foundProperty);

        if (foundProperty == false)
        {
            LOG("Warning: unknown config var: " << lineView);
            continue;
        }
    }

    // "auto" is the same as an empty value for the detected hardware options
    for (std::string* option : {&config.cpuThermalZone, &config.amdGpuThermalZone, &config.networkAdapter, &config.drmAmdCard, &config.batteryFolder})
    {
        if (*option == "auto")
            option->clear();
    }
}

RuntimeConfig& RuntimeConfig::Get()
{
    static RuntimeConfig config;
    return config;
}
