/**
 * @file Wayland.h
 * @brief Wayland connection: monitors and the active window (wlr-foreign-toplevel).
 */
#pragma once
#include "Common.h"

struct wl_output;
namespace Wayland
{
    /// A monitor (wl_output) as announced by the compositor
    struct Monitor
    {
        std::string name;
        uint32_t wlName = 0;
        int32_t width = 0;
        int32_t height = 0;
        int32_t scale = 1; // TODO: Handle fractional scaling
        uint32_t rotation = 0;
        // The Gdk monitor index. This is only a hacky approximation, since there is no way to get the wl_output from a GdkMonitor
        uint32_t ID = 0;
    };

    /// A toplevel window (wlr-foreign-toplevel)
    struct Window
    {
        std::string title;
        bool activated = false;
    };

    /// Connects to the compositor and waits for the monitors to be announced.
    void Init();
    /// Dispatches pending Wayland events (monitor and window changes).
    void PollEvents();

    /// All known monitors
    const std::unordered_map<wl_output*, Monitor>& GetMonitors();

    /// The connector name of the monitor with GDK index `monitorID` (empty if unknown)
    std::string GtkMonitorIDToName(int32_t monitorID);
    /// The GDK index of the monitor with the connector name `name`, or -1
    int32_t NameToGtkMonitorID(const std::string& name);

    /// First monitor for which `pred(const Monitor&)` is true, or nullptr
    template<typename Predicate>
    inline const Monitor* FindMonitor(Predicate&& pred)
    {
        auto& mons = GetMonitors();
        auto it = std::find_if(mons.begin(), mons.end(),
                               [&](const std::pair<wl_output*, Monitor>& mon)
                               {
                                   return pred(mon.second);
                               });
        return it != mons.end() ? &it->second : nullptr;
    }

    /// The monitor with the connector name `name`, or nullptr
    inline const Monitor* FindMonitorByName(const std::string& name)
    {
        return FindMonitor(
            [&](const Monitor& mon)
            {
                return mon.name == name;
            });
    }

    /// The focused window, or nullptr
    const Window* GetActiveWindow();

    /// Disconnects from the compositor
    void Shutdown();
}
