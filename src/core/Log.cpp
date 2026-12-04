/**
 * @file Log.cpp
 * @brief Log file handling.
 */
#include "Log.h"
#include "Common.h"

#include <cstdlib>
#include <fstream>
#include <mutex>

namespace Logging
{
    static std::ofstream logFile;
    static std::mutex logMutex; // LOG(); is called from worker threads, too

    void Init()
    {
        // The runtime directory is private to the user. A fixed name in /tmp could be
        // pre-created by someone else as a symlink, so there is no fallback to it.
        const char* runtimeDir = std::getenv("XDG_RUNTIME_DIR");
        if (!runtimeDir || runtimeDir[0] != '/')
            return;

        std::string path = std::string(runtimeDir) + "/gBar-" + std::to_string(getpid()) + ".log";
        std::lock_guard<std::mutex> lock(logMutex);
        logFile.open(path);
        if (!logFile.is_open())
            std::cout << "Cannot open logfile (" << path << ")\n";
    }

    void Log(const std::string& str)
    {
        std::lock_guard<std::mutex> lock(logMutex);
        if (logFile.is_open())
            logFile << str << '\n' << std::flush;
    }

    void Shutdown()
    {
        std::lock_guard<std::mutex> lock(logMutex);
        logFile.close();
    }
}
