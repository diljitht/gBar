/**
 * @file Bar.h
 * @brief The main status bar.
 */
#pragma once
#include "Widget.h"
#include "Window.h"

namespace Bar
{
    /**
     * Builds the bar (left, center and right widget groups from the WidgetsLeft/Center/Right options)
     * and hands it to `window`, with the anchors, auto-hide and exclusivity from the config.
     * @param monitorName connector name of the monitor, e.g. "DP-1"
     */
    void Create(Window& window, const std::string& monitorName);
}
