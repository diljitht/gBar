/**
 * @file Log.h
 * @brief Logging and assertion macros.
 *
 * LOG(); prints to stdout and to the log file ($XDG_RUNTIME_DIR/gBar-<pid>.log). It can be used
 * like a statement (`if (x) LOG("...");`) and from any thread.
 */
#pragma once
#include <iostream>
#include <sstream>
#include <string>

namespace Logging
{
    /// Opens the log file. Without a private runtime directory only stdout is used.
    void Init();

    /// Appends a line to the log file. Thread safe.
    void Log(const std::string& str);

    /// Closes the log file.
    void Shutdown();
}

/// Logs a stream expression, e.g. `LOG("Value: " << value);`
#ifdef USE_LOGFILE
#define LOG(x)                                     \
    do                                             \
    {                                              \
        std::stringstream gbarLogStream_;          \
        gbarLogStream_ << x;                       \
        std::cout << gbarLogStream_.str() << '\n'; \
        Logging::Log(gbarLogStream_.str());        \
    } while (0)
#else
#define LOG(x)                  \
    do                          \
    {                           \
        std::cout << x << '\n'; \
    } while (0)
#endif

/// Logs `log` and exits when `x` is false. Meant for unrecoverable startup errors.
#define ASSERT(x, log)                                      \
    do                                                      \
    {                                                       \
        if (!(x))                                           \
        {                                                   \
            LOG(log << "\n[Exiting due to assert failed]"); \
            std::exit(-1);                                  \
        }                                                   \
    } while (0)
