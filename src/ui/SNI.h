/**
 * @file SNI.h
 * @brief System tray (StatusNotifierItem) widget.
 */
#pragma once
#ifdef WITH_SNI
class Widget;
namespace SNI
{
    /// Registers the StatusNotifierWatcher on the session bus (if EnableSNI is set).
    void Init();
    /// Adds the tray icons to `parent`; they are created and removed as applications register.
    void WidgetSNI(Widget& parent);
    /// Unregisters from the session bus.
    void Shutdown();
}
#endif
