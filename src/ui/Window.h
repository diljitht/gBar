/**
 * @file Window.h
 * @brief A gtk-layer-shell window with monitor tracking and auto-hide. Part of the plugin API.
 */
#pragma once
#include <gtk/gtk.h>
#include "Widget.h"
#include "Common.h"

/// Screen edges a window is attached to (combine with |)
enum class Anchor
{
    Top = BIT(0),
    Bottom = BIT(1),
    Left = BIT(2),
    Right = BIT(3)
};
DEFINE_ENUM_FLAGS(Anchor);

/// The layer-shell layer: Top is below fullscreen windows, Overlay above everything
enum class Layer
{
    Top,
    Overlay
};

/**
 * A layer-shell window on one monitor. It follows monitor hotplug events (the content is recreated
 * through OnWidget when the target monitor comes back) and supports auto-hide.
 */
class Window
{
public:
    Window() = default;
    explicit Window(int32_t monitor);
    explicit Window(const std::string& monitor);
    Window(Window&& window) noexcept = default;
    Window& operator=(Window&& other) noexcept = default;
    ~Window();

    /// Initializes GTK, loads the theme and the monitor. Call once, before Run.
    void Init(const std::string& overrideConfigLocation);
    /// Creates the widgets (OnWidget) and runs the main loop until Close is called.
    void Run();

    /// Destroys the window and ends Run.
    void Close();

    void SetAnchor(Anchor anchor) { m_Anchor = anchor; }
    void SetMargin(Anchor anchor, int32_t margin);
    void SetExclusive(bool exclusive) { m_Exclusive = exclusive; }
    void SetLayer(Layer layer) { m_Layer = layer; }
    void SetLayerNamespace(const std::string& layerNamespace) { m_LayerNamespace = layerNamespace; }

    void SetMainWidget(std::unique_ptr<Widget>&& mainWidget);

    /// Auto-hide: The content collapses into a thin strip at the screen edge (triggerSize pixels),
    /// and expands while the pointer is on it. After the pointer left, it collapses after delayMS.
    /// Should be set while creating the widget (OnWidget). Exclusive auto-hide windows reserve the current size of the surface, so windows resize when the bar expands or collapses.
    void SetAutoHide(bool enabled, uint32_t delayMS, uint32_t triggerSize);

    /// Visibility requested by the user (e.g. via keybind):
    ///  - Normal windows are shown or hidden completely.
    ///  - Auto-hide windows are pinned open (true) or return to auto-hide behaviour (false).
    void SetVisible(bool visible);
    void ToggleVisible() { SetVisible(!IsVisible()); }
    bool IsVisible() const;

    /// Size of the monitor in logical pixels (taking rotation and scale into account)
    int GetWidth() const;
    int GetHeight() const;

    /// The connector name of the current monitor, e.g. "DP-1"
    const std::string& GetName() const { return m_MonitorName; }

    /// Callback when the widget should be (re)created: set the main widget and anchors in it
    std::function<void()> OnWidget;

private:
    void Create();
    void Destroy();

    void UpdateMargin();

    void LoadCSS(GtkCssProvider* provider);

    void SetupAutoHide();
    void SetExpanded(bool expanded);
    void ScheduleCollapse();
    void CancelCollapse();
    bool IsPointerInside() const;

    void MonitorAdded(GdkDisplay* display, GdkMonitor* monitor);
    void MonitorRemoved(GdkDisplay* display, GdkMonitor* monitor);

    GtkWindow* m_Window = nullptr;
    GtkApplication* m_App = nullptr;

    std::unique_ptr<Widget> m_MainWidget;

    Anchor m_Anchor = Anchor::Top;
    std::array<std::pair<Anchor, int32_t>, 4> m_Margin;
    bool m_Exclusive = true;
    Layer m_Layer = Layer::Top;
    std::string m_LayerNamespace = "gbar";

    // The monitor we are currently on.
    std::string m_MonitorName;

    // The monitor we want to be on.
    std::string m_TargetMonitor;

    GdkMonitor* m_Monitor = nullptr;

    // Auto-hide
    bool m_AutoHide = false;
    uint32_t m_AutoHideDelay = 500;
    uint32_t m_AutoHideTriggerSize = 2;
    bool m_Pinned = false;   // Auto-hide windows: user wants the content to stay visible
    bool m_Expanded = false; // Auto-hide windows: the content is currently shown
    guint m_CollapseSource = 0;
    GtkWidget* m_AutoHideContent = nullptr;
    GtkWidget* m_AutoHideTrigger = nullptr;

    // Non auto-hide windows: the user hid the window
    bool m_UserHidden = false;

    bool bShouldQuit = false;
    bool bHandleMonitorChanges = false;
};
