/**
 * @file Window.cpp
 * @brief Window creation, monitor hotplug handling and auto-hide.
 */
#include "Window.h"
#include "Common.h"
#include "CSS.h"
#include "Wayland.h"

#include <gtk/gtk.h>
#include <gtk-layer-shell.h>

Window::Window(int32_t monitor) : m_MonitorName(Wayland::GtkMonitorIDToName(monitor)) {}
Window::Window(const std::string& monitor) : m_MonitorName(monitor) {}

Window::~Window()
{
    CancelCollapse();
    if (m_App)
    {
        g_object_unref(m_App);
        m_App = nullptr;
    }
}

void Window::Init(const std::string& overrideConfigLocation)
{
    m_TargetMonitor = m_MonitorName;

    gtk_init(NULL, NULL);

    // Style
    CSS::Load(overrideConfigLocation);

    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(CSS::GetProvider()), GTK_STYLE_PROVIDER_PRIORITY_USER);

    GdkDisplay* defaultDisplay = gdk_display_get_default();
    ASSERT(defaultDisplay != nullptr, "Cannot get display!");
    if (!m_MonitorName.empty())
    {
        m_Monitor = gdk_display_get_monitor(defaultDisplay, Wayland::NameToGtkMonitorID(m_MonitorName));
        ASSERT(m_Monitor, "Cannot get monitor \"" << m_MonitorName << "\"!");
    }
    else
    {
        LOG("Window: Requested monitor not found. Falling back to current monitor!");
        m_Monitor = gdk_display_get_primary_monitor(defaultDisplay);
    }

    // Register monitor added/removed callbacks
    auto monAdded = [](GdkDisplay* display, GdkMonitor* mon, void* window)
    {
        static_cast<Window*>(window)->MonitorAdded(display, mon);
    };
    g_signal_connect(defaultDisplay, "monitor-added", G_CALLBACK(+monAdded), this);
    auto monRemoved = [](GdkDisplay* display, GdkMonitor* mon, void* window)
    {
        static_cast<Window*>(window)->MonitorRemoved(display, mon);
    };
    g_signal_connect(defaultDisplay, "monitor-removed", G_CALLBACK(+monRemoved), this);
}

void Window::Run()
{
    Create();
    while (!bShouldQuit)
    {
        gtk_main_iteration();
        if (bShouldQuit)
            break;
        if (bHandleMonitorChanges)
        {
            // Flush the event loop
            while (!bShouldQuit && gtk_events_pending())
            {
                if (!gtk_main_iteration())
                    break;
            }
            if (bShouldQuit)
                break;

            LOG("Window: Handling monitor changes");
            bHandleMonitorChanges = false;

            if (m_MonitorName == m_TargetMonitor)
            {
                // Don't care
                continue;
            }
            // Process Wayland
            Wayland::PollEvents();

            GdkDisplay* display = gdk_display_get_default();

            // HACK: Discrepancies are mostly caused by the HEADLESS monitor. Assume that Gdk ID 0 is headless
            bool bGotHeadless = (size_t)gdk_display_get_n_monitors(display) != Wayland::GetMonitors().size();
            if (bGotHeadless)
            {
                LOG("Window: Found discrepancy between GDK and Wayland!");
            }

            // Try to find our target monitor
            const Wayland::Monitor* targetMonitor = Wayland::FindMonitorByName(m_TargetMonitor);
            if (targetMonitor)
            {
                // Found target monitor, snap back.
                if (m_MainWidget)
                    Destroy();
                m_MonitorName = m_TargetMonitor;
                m_Monitor = gdk_display_get_monitor(display, bGotHeadless ? targetMonitor->ID + 1 : targetMonitor->ID);
                Create();
                continue;
            }

            // We haven't yet created, check if we can.
            if (m_MainWidget == nullptr)
            {
                // Find a non-headless monitor
                const Wayland::Monitor* replacementMonitor = Wayland::FindMonitor(
                    [&](const Wayland::Monitor& mon)
                    {
                        return mon.name.find("HEADLESS") == std::string::npos;
                    });
                if (!replacementMonitor)
                    continue;
                m_MonitorName = replacementMonitor->name;
                m_Monitor = gdk_display_get_monitor(display, bGotHeadless ? replacementMonitor->ID + 1 : replacementMonitor->ID);
                Create();
                continue;
            }
        }
    }
}

void Window::Create()
{
    LOG("Window: Create on monitor " << m_MonitorName);
    m_Window = GTK_WINDOW(gtk_window_new(GTK_WINDOW_TOPLEVEL));
    gtk_layer_init_for_window(m_Window);

    // Notify our main method, that we want to init
    OnWidget();

    ASSERT(m_MainWidget, "Main Widget not set!");

    switch (m_Layer)
    {
    case Layer::Top: gtk_layer_set_layer(m_Window, GTK_LAYER_SHELL_LAYER_TOP); break;
    case Layer::Overlay: gtk_layer_set_layer(m_Window, GTK_LAYER_SHELL_LAYER_OVERLAY); break;
    }

    gtk_layer_set_namespace(m_Window, m_LayerNamespace.c_str());

    if (m_Exclusive)
        gtk_layer_auto_exclusive_zone_enable(m_Window);

    gtk_layer_set_monitor(m_Window, m_Monitor);

    if (FLAG_CHECK(m_Anchor, Anchor::Left))
    {
        gtk_layer_set_anchor(m_Window, GTK_LAYER_SHELL_EDGE_LEFT, true);
    }
    if (FLAG_CHECK(m_Anchor, Anchor::Right))
    {
        gtk_layer_set_anchor(m_Window, GTK_LAYER_SHELL_EDGE_RIGHT, true);
    }
    if (FLAG_CHECK(m_Anchor, Anchor::Top))
    {
        gtk_layer_set_anchor(m_Window, GTK_LAYER_SHELL_EDGE_TOP, true);
    }
    if (FLAG_CHECK(m_Anchor, Anchor::Bottom))
    {
        gtk_layer_set_anchor(m_Window, GTK_LAYER_SHELL_EDGE_BOTTOM, true);
    }
    UpdateMargin();

    // Create widgets
    Widget::CreateAndAddWidget(m_MainWidget.get(), GTK_WIDGET(m_Window));

    if (m_AutoHide)
        SetupAutoHide();

    if (m_UserHidden && !m_AutoHide)
    {
        // Stay unmapped until the user shows the window (SetVisible shows all children).
        return;
    }

    gtk_widget_show_all(GTK_WIDGET(m_Window));
    if (m_AutoHide)
    {
        // show_all showed both the content and the trigger; settle on one of them
        m_Expanded = !m_Pinned;
        SetExpanded(m_Pinned);
    }
}

void Window::SetAutoHide(bool enabled, uint32_t delayMS, uint32_t triggerSize)
{
    m_AutoHide = enabled;
    m_AutoHideDelay = delayMS;
    m_AutoHideTriggerSize = triggerSize < 1 ? 1 : triggerSize;
}

void Window::SetupAutoHide()
{
    GtkWidget* window = GTK_WIDGET(m_Window);
    GtkWidget* content = gtk_bin_get_child(GTK_BIN(window));
    if (!content)
        return;

    // Window -> Box -> [content | trigger]. Only one of them is visible at a time.
    bool horizontalBar = FLAG_CHECK(m_Anchor, Anchor::Left) && FLAG_CHECK(m_Anchor, Anchor::Right);
    GtkWidget* wrapper = gtk_box_new(horizontalBar ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget* trigger = gtk_drawing_area_new();
    if (horizontalBar)
        gtk_widget_set_size_request(trigger, -1, m_AutoHideTriggerSize);
    else
        gtk_widget_set_size_request(trigger, m_AutoHideTriggerSize, -1);

    g_object_ref(content);
    gtk_container_remove(GTK_CONTAINER(window), content);
    gtk_box_pack_start(GTK_BOX(wrapper), content, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(wrapper), trigger, TRUE, TRUE, 0);
    g_object_unref(content);
    gtk_container_add(GTK_CONTAINER(window), wrapper);

    m_AutoHideContent = content;
    m_AutoHideTrigger = trigger;
    m_Expanded = false;

    gtk_widget_add_events(window, GDK_ENTER_NOTIFY_MASK | GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(window, "enter-notify-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventCrossing*, gpointer data) -> gboolean
                                {
                                    Window* self = static_cast<Window*>(data);
                                    self->CancelCollapse();
                                    self->SetExpanded(true);
                                    return FALSE;
                                }),
                     this);
    g_signal_connect(window, "leave-notify-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventCrossing* event, gpointer data) -> gboolean
                                {
                                    // Moving onto one of our own child widgets is not leaving
                                    if (event->detail != GDK_NOTIFY_INFERIOR)
                                        static_cast<Window*>(data)->ScheduleCollapse();
                                    return FALSE;
                                }),
                     this);
}

void Window::SetExpanded(bool expanded)
{
    if (!m_AutoHide || !m_Window || !m_AutoHideContent)
        return;
    if (expanded == m_Expanded)
        return;
    m_Expanded = expanded;
    if (expanded)
    {
        gtk_widget_hide(m_AutoHideTrigger);
        gtk_widget_show(m_AutoHideContent);
    }
    else
    {
        gtk_widget_hide(m_AutoHideContent);
        gtk_widget_show(m_AutoHideTrigger);
        // Let the surface shrink to the trigger strip
        gtk_window_resize(m_Window, 1, 1);
    }
}

bool Window::IsPointerInside() const
{
    if (!m_Window)
        return false;
    GdkWindow* gdkWindow = gtk_widget_get_window(GTK_WIDGET(m_Window));
    GdkSeat* seat = gdk_display_get_default_seat(gdk_display_get_default());
    GdkDevice* pointer = seat ? gdk_seat_get_pointer(seat) : nullptr;
    if (!gdkWindow || !pointer)
        return false;
    int x = 0, y = 0;
    // Returns the window below the pointer, if it belongs to our window
    return gdk_window_get_device_position(gdkWindow, pointer, &x, &y, nullptr) != nullptr && x >= 0 && y >= 0 &&
           x < gdk_window_get_width(gdkWindow) && y < gdk_window_get_height(gdkWindow);
}

void Window::ScheduleCollapse()
{
    if (!m_AutoHide || m_Pinned || !m_Expanded)
        return;
    CancelCollapse();
    m_CollapseSource = g_timeout_add(
        m_AutoHideDelay,
        +[](gpointer data) -> gboolean
        {
            Window* self = static_cast<Window*>(data);
            self->m_CollapseSource = 0;
            // Leave events can be spurious (e.g. when a menu closes)
            if (!self->m_Pinned && !self->IsPointerInside())
                self->SetExpanded(false);
            return G_SOURCE_REMOVE;
        },
        this);
}

void Window::CancelCollapse()
{
    if (m_CollapseSource)
    {
        g_source_remove(m_CollapseSource);
        m_CollapseSource = 0;
    }
}

void Window::SetVisible(bool visible)
{
    if (m_AutoHide)
    {
        m_Pinned = visible;
        CancelCollapse();
        if (visible)
            SetExpanded(true);
        else if (!IsPointerInside())
            SetExpanded(false);
        else
            ScheduleCollapse();
        return;
    }

    m_UserHidden = !visible;
    if (!m_Window)
        return;
    if (visible)
        gtk_widget_show_all(GTK_WIDGET(m_Window));
    else
        gtk_widget_hide(GTK_WIDGET(m_Window));
}

bool Window::IsVisible() const
{
    return m_AutoHide ? m_Pinned : !m_UserHidden;
}

void Window::Destroy()
{
    LOG("Window: Destroy");
    CancelCollapse();
    m_AutoHideContent = nullptr;
    m_AutoHideTrigger = nullptr;
    m_MainWidget = nullptr;
    GtkWindow* window = m_Window;
    m_Window = nullptr;
    if (window)
        gtk_widget_destroy(GTK_WIDGET(window));
}

void Window::Close()
{
    bShouldQuit = true;
    Destroy();
}

void Window::UpdateMargin()
{
    for (auto [anchor, margin] : m_Margin)
    {
        if (FLAG_CHECK(anchor, Anchor::Left))
        {
            gtk_layer_set_margin(m_Window, GTK_LAYER_SHELL_EDGE_LEFT, margin);
        }
        if (FLAG_CHECK(anchor, Anchor::Right))
        {
            gtk_layer_set_margin(m_Window, GTK_LAYER_SHELL_EDGE_RIGHT, margin);
        }
        if (FLAG_CHECK(anchor, Anchor::Top))
        {
            gtk_layer_set_margin(m_Window, GTK_LAYER_SHELL_EDGE_TOP, margin);
        }
        if (FLAG_CHECK(anchor, Anchor::Bottom))
        {
            gtk_layer_set_margin(m_Window, GTK_LAYER_SHELL_EDGE_BOTTOM, margin);
        }
    }
}

void Window::SetMainWidget(std::unique_ptr<Widget>&& mainWidget)
{
    m_MainWidget = std::move(mainWidget);
}

void Window::SetMargin(Anchor anchor, int32_t margin)
{
    if (FLAG_CHECK(anchor, Anchor::Left))
    {
        m_Margin[0] = {Anchor::Left, margin};
    }
    if (FLAG_CHECK(anchor, Anchor::Right))
    {
        m_Margin[1] = {Anchor::Right, margin};
    }
    if (FLAG_CHECK(anchor, Anchor::Top))
    {
        m_Margin[2] = {Anchor::Top, margin};
    }
    if (FLAG_CHECK(anchor, Anchor::Bottom))
    {
        m_Margin[3] = {Anchor::Bottom, margin};
    }

    if (m_Window)
    {
        UpdateMargin();
    }
}

int Window::GetWidth() const
{
    // gdk_monitor_get_geometry is really unreliable for some reason.
    // Use our wayland backend instead

    /*GdkRectangle rect{};
    gdk_monitor_get_geometry(m_Monitor, &rect);
    return rect.width;*/

    const Wayland::Monitor* mon = Wayland::FindMonitorByName(m_MonitorName);
    ASSERT(mon, "Window: Couldn't find monitor");

    int viewedWidth = mon->width;

    // A 90/270 rotation should use the height for the viewed width
    switch (mon->rotation)
    {
    case 90:
    case 270: viewedWidth = mon->height; break;
    }
    return viewedWidth / mon->scale;
}

int Window::GetHeight() const
{
    /*GdkRectangle rect{};
    gdk_monitor_get_geometry(m_Monitor, &rect);
    return rect.height;*/

    const Wayland::Monitor* mon = Wayland::FindMonitorByName(m_MonitorName);
    ASSERT(mon, "Window: Couldn't find monitor");

    int viewedHeight = mon->height;

    // A 90/270 rotation should use the width for the viewed height
    switch (mon->rotation)
    {
    case 90:
    case 270: viewedHeight = mon->width; break;
    }
    return viewedHeight / mon->scale;
}

void Window::MonitorAdded(GdkDisplay*, GdkMonitor*)
{
    bHandleMonitorChanges = true;
}

void Window::MonitorRemoved(GdkDisplay*, GdkMonitor* mon)
{
    bHandleMonitorChanges = true;
    // Immediately react
    if (mon == m_Monitor)
    {
        LOG("Window: Current monitor removed!");
        m_Monitor = nullptr;
        m_MonitorName = "";
        Destroy();
    }
}
