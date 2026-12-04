/**
 * @file Paths.cpp
 * @brief Standard locations of the config file and themes.
 */
#include "Paths.h"

#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <fstream>
#include <sstream>

#ifndef GBAR_DATADIR
#define GBAR_DATADIR "/usr/share"
#endif

namespace Paths
{
    static std::string EnvOrEmpty(const char* name)
    {
        const char* value = std::getenv(name);
        return value ? value : "";
    }

    static void AddUnique(std::vector<std::string>& list, const std::string& path)
    {
        if (!path.empty() && std::find(list.begin(), list.end(), path) == list.end())
            list.push_back(path);
    }

    static std::string UserConfigDir()
    {
        std::string configHome = EnvOrEmpty("XDG_CONFIG_HOME");
        if (!configHome.empty() && configHome[0] == '/')
            return configHome + "/gBar";
        std::string home = EnvOrEmpty("HOME");
        return home.empty() ? "" : home + "/.config/gBar";
    }

    static std::string UserDataDir()
    {
        std::string dataHome = EnvOrEmpty("XDG_DATA_HOME");
        if (!dataHome.empty() && dataHome[0] == '/')
            return dataHome + "/gBar";
        std::string home = EnvOrEmpty("HOME");
        return home.empty() ? "" : home + "/.local/share/gBar";
    }

    std::vector<std::string> SystemDataDirs()
    {
        std::vector<std::string> dirs;
        AddUnique(dirs, std::string(GBAR_DATADIR) + "/gBar");

        std::string dataDirs = EnvOrEmpty("XDG_DATA_DIRS");
        if (!dataDirs.empty())
        {
            std::stringstream ss(dataDirs);
            std::string dir;
            while (std::getline(ss, dir, ':'))
            {
                if (!dir.empty() && dir[0] == '/')
                    AddUnique(dirs, dir + "/gBar");
            }
        }
        AddUnique(dirs, "/usr/local/share/gBar");
        AddUnique(dirs, "/usr/share/gBar");
        return dirs;
    }

    std::vector<std::string> ConfigCandidates(const std::string& overrideDir)
    {
        std::vector<std::string> candidates;
        if (!overrideDir.empty())
            AddUnique(candidates, overrideDir + "/config");
        std::string userDir = UserConfigDir();
        if (!userDir.empty())
            AddUnique(candidates, userDir + "/config");
        for (const auto& dir : SystemDataDirs())
            AddUnique(candidates, dir + "/config");
        return candidates;
    }

    std::vector<std::string> ThemeCandidates(const std::string& theme, const std::string& overrideDir, bool includeSCSS)
    {
        std::vector<std::string> candidates;
        if (theme.empty())
            return candidates;

        auto addTheme = [&](const std::string& themeDir)
        {
            if (includeSCSS)
                AddUnique(candidates, themeDir + "/" + theme + ".scss");
            AddUnique(candidates, themeDir + "/" + theme + ".css");
        };

        // An explicit path to a theme file
        if (theme.find('/') != std::string::npos)
        {
            bool isScss = theme.size() > 5 && theme.compare(theme.size() - 5, 5, ".scss") == 0;
            bool isCss = theme.size() > 4 && theme.compare(theme.size() - 4, 4, ".css") == 0;
            if ((isScss && includeSCSS) || isCss)
                candidates.push_back(theme);
            return candidates;
        }

        if (!overrideDir.empty())
            addTheme(overrideDir + "/themes");
        std::string userDir = UserDataDir();
        if (!userDir.empty())
            addTheme(userDir + "/themes");
        for (const auto& dir : SystemDataDirs())
            addTheme(dir + "/themes");
        return candidates;
    }

    std::string FirstReadable(const std::vector<std::string>& candidates)
    {
        for (auto& path : candidates)
        {
            if (std::ifstream(path).is_open())
                return path;
        }
        return "";
    }
}
