/**
 * @file Plugin.h
 * @brief Loading of external widget plugins (shared libraries).
 */
#pragma once
#include <string>
#include "Window.h"

namespace Plugin
{
    /**
     * Loads lib<pluginName>.so from ~/.local/lib/gBar, /usr/local/lib/gBar or /usr/lib/gBar and
     * lets it create its widget in `window`. Exits with an error message if the plugin can't be loaded.
     */
    void LoadWidgetFromPlugin(const std::string& pluginName, Window& window, const std::string& monitor);
}
