/**
 * @file Log.cpp
 * @brief Log file handling.
 */
#include "Log.h"
#include "Common.h"

#include <cstdlib>
#include <fstream>
#include <mutex>
#include <set>

namespace Logging
{
    static std::ofstream logFile;
    static std::string logPath;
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
        if (logFile.is_open())
            logPath = path;
        else
            std::cerr << "gBar: error: Cannot open log file " << path << "\n";
    }

    void Log(const std::string& str)
    {
        std::lock_guard<std::mutex> lock(logMutex);
        if (logFile.is_open())
            logFile << str << '\n' << std::flush;
    }

    void Error(const std::string& str)
    {
        static std::set<std::string> printed;
        std::string line = "gBar: error: " + str + '\n';
        {
            std::lock_guard<std::mutex> lock(logMutex);
            if (logFile.is_open())
                logFile << "ERROR: " << str << '\n' << std::flush;
            // Repeating errors (e.g. from a timer) are printed once; the log file has every one
            if (!printed.insert(str).second)
                return;
            // The first error tells where the details are
            if (printed.size() == 1 && !logPath.empty())
                line += "gBar: details are in the log file " + logPath + '\n';
        }
        // One write, so messages from different threads don't interleave
        std::cerr << line << std::flush;
    }

    void Shutdown()
    {
        std::lock_guard<std::mutex> lock(logMutex);
        logFile.close();
    }
}
