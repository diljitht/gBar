#pragma once
#include <gtk/gtk.h>
#include "Widget.h"
#include "Common.h"

enum class Anchor
{
    Top = BIT(0),
    Bottom = BIT(1),
    Left = BIT(2),
    Right = BIT(3)
};
DEFINE_ENUM_FLAGS(Anchor);

enum class Layer
{
    Top,
    Overlay
};

class Window
{
public:
    Window() = default;
    Window(int32_t monitor);
    Window(const std::string& monitor);
    Window(Window&& window) noexcept = default;
    Window& operator=(Window&& other) noexcept = default;
    ~Window();

    void Init(const std::string& overrideConfigLocation);
    void Run();

    void Close();

    void SetAnchor(Anchor anchor) { m_Anchor = anchor; }
    void SetMargin(Anchor anchor, int32_t margin);
    void SetExclusive(bool exclusive) { m_Exclusive = exclusive; }
    void SetLayer(Layer layer) { m_Layer = layer; }
    void SetLayerNamespace(const std::string& layerNamespace) { m_LayerNamespace = layerNamespace; }

    void SetMainWidget(std::unique_ptr<Widget>&& mainWidget);

    // Auto-hide: The content collapses into a thin strip at the screen edge (triggerSize pixels),
    // and expands while the pointer is on it. After the pointer left, it collapses after delayMS.
    // Should be set while creating the widget (OnWidget). Auto-hide windows should not be exclusive.
    void SetAutoHide(bool enabled, uint32_t delayMS, uint32_t triggerSize);

    // Visibility requested by the user (e.g. via keybind):
    //  - Normal windows are shown or hidden completely.
    //  - Auto-hide windows are pinned open (true) or return to auto-hide behaviour (false).
    void SetVisible(bool visible);
    void ToggleVisible() { SetVisible(!IsVisible()); }
    bool IsVisible() const;

    int GetWidth() const;
    int GetHeight() const;

    // Returns the connector name of the currnet monitor
    std::string GetName() const { return m_MonitorName; }

    // Callback when the widget should be recreated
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

    Anchor m_Anchor;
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
