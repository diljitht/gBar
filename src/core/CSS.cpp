/**
 * @file CSS.cpp
 * @brief Theme lookup; compiles SCSS themes with libsass and loads CSS themes.
 */
#include "CSS.h"
#include "Common.h"
#include "Paths.h"
#include "Config.h"

#include <string>
#include <array>
#include <fstream>

#ifdef WITH_LIBSASS
#include <sass.h>
#endif

namespace CSS
{
    static GtkCssProvider* sProvider;
    static std::string loadedPath;

#ifdef WITH_LIBSASS
    bool CompileAndLoadSCSS(const std::string& scssFile)
    {
        if (!std::ifstream(scssFile).is_open())
        {
            LOG("Warning: Couldn't open " << scssFile);
            return false;
        }

        LOG("Info: Compiling " << scssFile);
        Sass_File_Context* ctx = sass_make_file_context(scssFile.c_str());
        Sass_Context* ctxout = sass_file_context_get_context(ctx);
        sass_compile_file_context(ctx);
        if (sass_context_get_error_status(ctxout))
        {
            LOG_ERROR("Compiling SCSS: " << sass_context_get_error_message(ctxout));
            return false;
        }

        std::string data = sass_context_get_output_string(ctxout);
        GError* err = nullptr;
        gtk_css_provider_load_from_data(sProvider, data.c_str(), data.length(), &err);
        if (err != nullptr)
        {
            LOG_ERROR("Loading compiled SCSS: " << err->message);
            g_error_free(err);
            err = nullptr;
            return false;
        }

        sass_delete_file_context(ctx);
        return true;
    }
#endif

    bool LoadCSS(const std::string& cssFile)
    {
        if (!std::ifstream(cssFile).is_open())
        {
            LOG("Warning: Couldn't open " << cssFile);
            return false;
        }

        LOG("Info: Loading " << cssFile);
        GError* err = nullptr;
        gtk_css_provider_load_from_path(sProvider, cssFile.c_str(), &err);
        if (err != nullptr)
        {
            LOG_ERROR("Loading CSS: " << err->message);
            g_error_free(err);
            return false;
        }
        return true;
    }

    static bool LoadThemeFile(const std::string& path)
    {
#ifdef WITH_LIBSASS
        if (path.size() > 5 && path.compare(path.size() - 5, 5, ".scss") == 0)
        {
            if (CompileAndLoadSCSS(path))
                return true;
            LOG("Warning: Failed loading SCSS theme " << path);
            return false;
        }
#endif
        return LoadCSS(path);
    }

    void Load(const std::string& overrideConfigLocation)
    {
        sProvider = gtk_css_provider_new();

        bool useSCSS =
#ifdef WITH_LIBSASS
            !Config::Get().forceCSS;
#else
            false;
#endif

        // Try the configured theme first, then the bundled default theme.
        std::vector<std::string> themes = {Config::Get().theme};
        if (Config::Get().theme != "dracula")
            themes.push_back("dracula");

        for (const auto& theme : themes)
        {
            for (auto& path : Paths::ThemeCandidates(theme, overrideConfigLocation, useSCSS))
            {
                if (!std::ifstream(path).is_open())
                    continue;
                if (LoadThemeFile(path))
                {
                    loadedPath = path;
                    LOG("Theme \"" << theme << "\" loaded from " << path);
                    return;
                }
            }
            LOG("Warning: Theme \"" << theme << "\" not found or invalid.");
        }
        ASSERT(false, "No usable theme found! Expected a theme at ~/.local/share/gBar/themes/<name>.(s)css or /usr/share/gBar/themes/<name>.(s)css");
    }

    GtkCssProvider* GetProvider()
    {
        return sProvider;
    }

    const std::string& GetLoadedPath()
    {
        return loadedPath;
    }
}
