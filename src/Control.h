#pragma once
#include <functional>
#include <string>

// Minimal remote control of running bars, e.g. from a Hyprland keybind:
//     bind = SUPER, B, exec, gBar toggle
//
// Every bar listens on a datagram socket named $XDG_RUNTIME_DIR/gBar-bar-<monitor>.sock.
namespace Control
{
    // Sends `command` ("toggle", "show" or "hide") to the bar on `monitor`
    // (or to all bars if `monitor` is empty). Returns the number of bars that received it.
    int Send(const std::string& command, const std::string& monitor);

    // Starts listening for commands on the GLib main loop. Replaces any previous listener.
    void Listen(const std::string& monitor, std::function<void(const std::string&)> handler);
    void Stop();
}
