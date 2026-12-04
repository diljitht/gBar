/**
 * @file Plugin.cpp
 * @brief Plugin loading.
 */
#include "Plugin.h"
#include "Common.h"
#include "Window.h"
#include "Log.h"

#include <array>
#include <cstdint>
#include <dlfcn.h>

namespace Plugin
{
    void LoadWidgetFromPlugin(const std::string& pluginName, Window& window, const std::string& monitor)
    {
        // Plugins are code that runs with our privileges: only load them from the usual library directories.
        std::vector<std::string> paths;
        const char* home = std::getenv("HOME");
        if (home && home[0] == '/')
            paths.push_back(std::string(home) + "/.local/lib/gBar");
        paths.push_back("/usr/local/lib/gBar");
        paths.push_back("/usr/lib/gBar");

        // A plugin name is a name, not a path
        ASSERT(!pluginName.empty() && pluginName.find('/') == std::string::npos,
               "Error: Invalid plugin name \"" << pluginName << "\"!\nNote: Did you mean to run \"gBar bar <monitor>\" instead?");

        void* library = nullptr;
        for (const auto& path : paths)
        {
            std::string file = path;
            file += "/lib";
            file += pluginName;
            file += ".so";
            library = dlopen(file.c_str(), RTLD_NOW);
            if (library)
                break;
        }
        ASSERT(library, "Error: Cannot find plugin \"" << pluginName
                                                       << "\"!\n"
                                                          "Note: Did you mean to run \"gBar bar <monitor>\" instead?");

        using GetVersionFn = int32_t (*)();
        using InvokeCreateFn = void (*)(void*, void*);
        // dlsym returns void*; converting it to a function pointer is what POSIX prescribes
        auto getVersion = reinterpret_cast<GetVersionFn>(dlsym(library, "Plugin_GetVersion"));
        ASSERT(getVersion, "DL is not a valid gBar plugin!");
        ASSERT(getVersion() == DL_VERSION, "Mismatching version, please recompile your plugin!");

        auto invokeCreate = reinterpret_cast<InvokeCreateFn>(dlsym(library, "Plugin_InvokeCreateFun"));
        ASSERT(invokeCreate, "DL is not a valid gBar plugin!");

        invokeCreate(&window, const_cast<std::string*>(&monitor));
    }
}
