/**
 * @file Log.h
 * @brief Logging and assertion macros.
 *
 * LOG() writes to the log file ($XDG_RUNTIME_DIR/gBar-<pid>.log) only, so the terminal stays quiet.
 * LOG_ERROR() additionally prints "gBar: error: <message>" to stderr, with a pointer to the log file.
 * Both can be used like a statement (`if (x) LOG("...");`) and from any thread. Without a log file
 * (no private XDG_RUNTIME_DIR) LOG() output is dropped, errors still reach stderr.
 */
#pragma once
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>

namespace Logging
{
    /// Opens the log file. Without a private runtime directory only stdout is used.
    void Init();

    /// Appends a line to the log file. Thread safe.
    void Log(const std::string& str);

    /// Prints "gBar: error: <str>" to stderr and appends it to the log file. Thread safe.
    /// The first call also tells where the log file is.
    void Error(const std::string& str);

    /// Closes the log file.
    void Shutdown();
}

/// Logs a stream expression to the log file, e.g. `LOG("Value: " << value);`
#define LOG(x)                              \
    do                                      \
    {                                       \
        std::stringstream gbarLogStream_;   \
        gbarLogStream_ << x;                \
        Logging::Log(gbarLogStream_.str()); \
    } while (0)

/// Reports an error: stderr (and the log file). Say what failed and, if possible, what to do about it.
#define LOG_ERROR(x)                          \
    do                                        \
    {                                         \
        std::stringstream gbarLogStream_;     \
        gbarLogStream_ << x;                  \
        Logging::Error(gbarLogStream_.str()); \
    } while (0)

/// Reports `log` as an error and exits when `x` is false. Meant for unrecoverable startup errors.
#define ASSERT(x, log)                                                               \
    do                                                                               \
    {                                                                                \
        if (!(x))                                                                    \
        {                                                                            \
            LOG_ERROR(log << " (gBar cannot continue and exits)");                   \
            std::_Exit(-1); /* no static destructors: running threads would abort */ \
        }                                                                            \
    } while (0)
