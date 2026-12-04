/**
 * @file AudioFlyin.h
 * @brief The volume fly-in popup (gBar audio / gBar mic).
 */
#pragma once
#include "Widget.h"
#include "Window.h"

namespace AudioFlyin
{
    /// Which volume the fly-in controls
    enum class Type
    {
        Speaker,
        Microphone
    };
    /// Builds the fly-in (a slider that closes itself after a few seconds) in `window`.
    void Create(Window& window, const std::string& monitor, Type type);
}
