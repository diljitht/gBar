/**
 * @file Common.h
 * @brief Shared helpers: enum flag operators, string/number utilities and async helpers.
 *
 * This header is part of the public plugin API (see DEFINE_PLUGIN at the end of the file).
 */
#pragma once
#include <atomic>
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <thread>
#include <unistd.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <filesystem>
#include <map>
#include <mutex>

#include "Log.h"

/// Marks a parameter or variable as intentionally unused
#define UNUSED [[maybe_unused]]

// Flag helper macros
/// Bit `x` as an int mask
#define BIT(x) (1 << (x))

template<typename Enum, typename std::enable_if_t<std::is_enum_v<Enum>, bool> = true>
using EnumType = std::underlying_type_t<Enum>;

// Based on https://stackoverflow.com/questions/1448396/how-to-use-enums-as-flags-in-c
// (Answer https://stackoverflow.com/a/23152590): Licensed under CC BY-SA 3.0
// The macro argument is a type, which can't be parenthesized
// NOLINTBEGIN(bugprone-macro-parentheses)
#define DEFINE_ENUM_FLAGS(T)                                                              \
    inline constexpr T operator~(T a)                                                     \
    {                                                                                     \
        return static_cast<T>(~static_cast<EnumType<T>>(a));                              \
    }                                                                                     \
    inline constexpr T operator|(T a, T b)                                                \
    {                                                                                     \
        return static_cast<T>(static_cast<EnumType<T>>(a) | static_cast<EnumType<T>>(b)); \
    }                                                                                     \
    inline constexpr T operator&(T a, T b)                                                \
    {                                                                                     \
        return static_cast<T>(static_cast<EnumType<T>>(a) & static_cast<EnumType<T>>(b)); \
    }                                                                                     \
    inline constexpr T operator^(T a, T b)                                                \
    {                                                                                     \
        return static_cast<T>(static_cast<EnumType<T>>(a) ^ static_cast<EnumType<T>>(b)); \
    }                                                                                     \
    inline T& operator|=(T& a, T b)                                                       \
    {                                                                                     \
        return a = a | b;                                                                 \
    }                                                                                     \
    inline T& operator&=(T& a, T b)                                                       \
    {                                                                                     \
        return a = a & b;                                                                 \
    }                                                                                     \
    inline T& operator^=(T& a, T b)                                                       \
    {                                                                                     \
        return a = a ^ b;                                                                 \
    }

// NOLINTEND(bugprone-macro-parentheses)

/// True if all bits of `check` are set in `val` (enum flags defined with DEFINE_ENUM_FLAGS)
#define FLAG_CHECK(val, check) (static_cast<int>((val) & (check)) == static_cast<int>(check))

namespace Utils
{
    /// True for std::map and std::unordered_map (used by the config parser)
    template<typename T>
    constexpr bool IsMapLike = false;

    template<typename Key, typename Value>
    constexpr bool IsMapLike<std::map<Key, Value>> = true;
    template<typename Key, typename Value>
    constexpr bool IsMapLike<std::unordered_map<Key, Value>> = true;

    /// Parses a complete decimal number. Returns false (and leaves `out` untouched) on
    /// garbage, trailing characters, overflow or an empty string. Surrounding whitespace is ignored.
    template<typename Number>
    inline bool ParseNumber(const std::string& text, Number& out)
    {
        size_t begin = text.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos)
            return false;
        size_t end = text.find_last_not_of(" \t\r\n") + 1;
        Number parsed{};
        auto result = std::from_chars(text.data() + begin, text.data() + end, parsed);
        if (result.ec != std::errc{} || result.ptr != text.data() + end)
            return false;
        out = parsed;
        return true;
    }

    /// Like ParseNumber, but returns `fallback` if the text isn't a number.
    template<typename Number>
    inline Number ParseNumberOr(const std::string& text, Number fallback)
    {
        ParseNumber(text, fallback);
        return fallback;
    }

    /// Formats `x` with a printf format that takes exactly one double (e.g. "%0.1f").
    inline std::string ToStringPrecision(double x, const char* fmt)
    {
        char buf[128];
        static_cast<void>(snprintf(buf, sizeof(buf), fmt, x));
        return buf;
    }

    /// Formats a byte count with a binary unit. `fmt` must take a double and a string, e.g. "%0.1f%s".
    inline std::string StorageUnitDynamic(double bytes, const char* fmt)
    {
        constexpr double KiB = 1024;
        constexpr double MiB = 1024 * KiB;
        constexpr double GiB = 1024 * MiB;
        char buf[128];
        if (bytes >= GiB)
        {
            static_cast<void>(snprintf(buf, sizeof(buf), fmt, bytes * (1 / GiB), "GiB"));
            return buf;
        }
        if (bytes >= MiB)
        {
            static_cast<void>(snprintf(buf, sizeof(buf), fmt, bytes * (1 / MiB), "MiB"));
            return buf;
        }
        if (bytes >= KiB)
        {
            static_cast<void>(snprintf(buf, sizeof(buf), fmt, bytes * (1 / KiB), "KiB"));
            return buf;
        }

        static_cast<void>(snprintf(buf, sizeof(buf), fmt, bytes, "B"));
        return buf;
    }

    /// Calls `func` (a socket read/write returning -1 on error) up to `retries` times, retrying on EINTR/EAGAIN.
    /// errno is preserved on failure.
    template<typename Func>
    ssize_t RetrySocketOp(Func func, size_t retries, const char* socketOp)
    {
        ssize_t ret;
        size_t tries = 0;
        do
        {
            ret = func();
            if (ret < 0)
            {
                const int error = errno;
                LOG("RetrySocketOp: " << socketOp << " failed with errno " << error);
                if (++tries >= retries || (error != EINTR && error != EAGAIN && error != EWOULDBLOCK))
                {
                    errno = error;
                    return ret;
                }
                if (error != EINTR)
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
            else
            {
                return ret;
            }
        } while (tries < retries);
        return ret;
    }

    /// Splits `str` at `delim`, dropping empty elements.
    inline std::vector<std::string> Split(const std::string& str, char delim)
    {
        std::stringstream strstr(str);
        std::string curElem;
        std::vector<std::string> result;
        while (std::getline(strstr, curElem, delim))
        {
            if (!curElem.empty())
            {
                result.emplace_back(curElem);
            }
        }
        return result;
    }

    /// Recursively finds the first file in `directory` whose name contains `name`. Empty if none.
    inline std::string FindFileWithName(const std::string& directory, const std::string& name)
    {
        if (!std::filesystem::exists(directory))
        {
            return "";
        }
        for (auto& path : std::filesystem::recursive_directory_iterator(directory))
        {
            if (path.is_directory())
                continue;
            if (path.path().filename().string().find(name) != std::string::npos)
            {
                return path.path().string();
            }
        }
        return "";
    }

    /// Replaces all occurrences of `string` in `str`. The replacement is not searched again.
    inline void Replace(std::string& str, const std::string& string, const std::string& replacement)
    {
        if (string.empty())
            return;
        size_t curPos = str.find(string);
        while (curPos != std::string::npos)
        {
            str.replace(curPos, string.length(), replacement);
            curPos += replacement.length();
            curPos = str.find(string, curPos);
        }
    }
}

/// State for ExecuteAsyncAtomically. Declare it `static` next to the call.
template<typename Data>
struct AsyncAtomicContext
{
    std::atomic<bool> running = false;
    std::mutex queueLock;
    std::optional<Data> queue;
};

/// Executes the callback function asynchronously (on a worker thread), but only one at a time.
/// Multiple requests at once are stored in a FIFO of size 1: only the newest one is run.
/// The context must outlive the worker thread, i.e. be static.
template<typename Data, typename Callback>
inline void ExecuteAsyncAtomically(AsyncAtomicContext<Data>& context, const Callback& callback, const Data& data)
{
    // Update the queue
    std::lock_guard<std::mutex> lock(context.queueLock);
    context.queue = data;

    if (!context.running)
    {
        // Launch the thread
        context.running = true;
        std::thread(
            [&, callback]()
            {
                while (true)
                {
                    std::unique_lock<std::mutex> lock(context.queueLock);
                    if (!context.queue.has_value())
                    {
                        context.running = false;
                        break;
                    }
                    Data data = std::move(*context.queue);
                    context.queue = {};
                    lock.unlock();

                    // Execute
                    callback(std::move(data));
                }
            })
            .detach();
    }
}

// ---- Plugin API ----
// A plugin is a shared library lib<name>.so in ~/.local/lib/gBar, /usr/local/lib/gBar or /usr/lib/gBar.
// It is started with `gBar <name> [monitor]`. See examples/main.cpp.
#include "Window.h"
#define DL_VERSION 1

/// Exports the entry points gBar looks for. `fun` has the signature void(Window&, const std::string& monitor).
#define DEFINE_PLUGIN(fun)                                                             \
    extern "C" int32_t Plugin_GetVersion()                                             \
    {                                                                                  \
        return DL_VERSION;                                                             \
    }                                                                                  \
    extern "C" void Plugin_InvokeCreateFun(void* window, void* monitor)                \
    {                                                                                  \
        fun(*static_cast<Window*>(window), *static_cast<const std::string*>(monitor)); \
    }
