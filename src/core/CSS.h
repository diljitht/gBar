/**
 * @file CSS.h
 * @brief Loading of the GTK style sheet (theme).
 */
#pragma once
#include <gtk/gtk.h>
#include <string>

namespace CSS
{
    /**
     * Finds and loads the theme selected by the `Theme` option (falling back to the bundled "dracula"), see Paths.h
     * for the search order. SCSS themes are compiled with libsass. Exits if no theme can be loaded.
     */
    void Load(const std::string& overrideConfigLocation);
    /// The provider that holds the loaded theme.
    GtkCssProvider* GetProvider();
    /// The theme file that was loaded (watched for live reload).
    const std::string& GetLoadedPath();
}
