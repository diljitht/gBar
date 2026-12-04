#pragma once
#include <string>
#include <vector>

// Standard file locations used by gBar.
//
//   Configuration (first existing file wins):
//     <--config DIR>/config
//     $XDG_CONFIG_HOME/gBar/config   (default: ~/.config/gBar/config)
//     /usr/share/gBar/config         (installed by the package)
//
//   Themes (first existing file wins, SCSS is preferred over CSS in the same directory):
//     <--config DIR>/themes/<theme>.(s)css
//     $XDG_DATA_HOME/gBar/themes/<theme>.(s)css   (default: ~/.local/share/gBar/themes)
//     /usr/share/gBar/themes/<theme>.(s)css       (installed by the package)
namespace Paths
{
    // Directories that hold the files installed by the package, most specific first.
    // Always contains <prefix>/share/gBar and /usr/share/gBar.
    std::vector<std::string> SystemDataDirs();

    // All possible config file locations, highest priority first.
    std::vector<std::string> ConfigCandidates(const std::string& overrideDir);

    // All possible theme file locations, highest priority first.
    // `theme` is either a theme name or a path to a .scss/.css file.
    std::vector<std::string> ThemeCandidates(const std::string& theme, const std::string& overrideDir, bool includeSCSS);

    // Returns the first candidate that can be opened for reading, or an empty string.
    std::string FirstReadable(const std::vector<std::string>& candidates);
}
