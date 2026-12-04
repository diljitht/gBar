# Architecture

gBar is a GTK 3 status bar for [Hyprland](https://hypr.land), drawn with gtk-layer-shell. This page explains how the
source is organised and how the pieces fit together.

## Layout

```
gBar/
├── src/
│   ├── gBar.cpp        Entry point, command line, widget locks, live reload
│   ├── core/           No knowledge of GTK widgets or the system
│   │   ├── Config.*    Config options + defaults, config file parser
│   │   ├── Paths.*     Standard locations of config files and themes
│   │   ├── CSS.*       Theme loading (SCSS via libsass, or CSS)
│   │   ├── Control.*   Remote control of running bars (`gBar toggle`)
│   │   ├── Log.*       LOG()/ASSERT() macros and the log file
│   │   └── Common.h    Helpers shared by everything, plugin API macros
│   ├── system/         Everything that reads or changes system state
│   │   ├── System.*    The API the widgets use: sensors, network, audio, power, night light, hypridle
│   │   ├── Detect.*    Automatic hardware detection (network, CPU, GPU, battery) from sysfs/procfs
│   │   ├── Workspaces.*Hyprland IPC (workspaces) and hyprctl dispatching
│   │   ├── Wayland.*   Wayland registry: monitors and the active window
│   │   ├── PipeWire.h  Audio volume monitoring (PipeWire) and control (wpctl)
│   │   └── AMDGPU.h    AMD GPU sensors via sysfs
│   └── ui/             GTK
│       ├── Window.*    Layer-shell window, monitor hotplug, auto-hide
│       ├── Widget.*    C++ wrappers around GTK widgets
│       ├── Bar.*       The bar and all of its widgets
│       ├── AudioFlyin.* Volume fly-in popup
│       ├── SNI.*       System tray (StatusNotifierItem)
│       └── Plugin.*    Loading of external widget plugins
├── data/config         Default config, installed to /usr/share/gBar/config
├── themes/             Bundled themes, installed to /usr/share/gBar/themes
├── protocols/          Wayland and D-Bus protocol descriptions (code is generated at build time)
├── examples/           A minimal plugin
├── scripts/            Helper scripts (update check, static analysis)
└── docs/               This documentation
```

Files include each other by name (`#include "Config.h"`); meson adds `src/core`, `src/system` and `src/ui` to the
include path. Dependencies point one way: `ui` → `system` → `core`.

## Processes

One gBar process per widget and monitor: `gBar bar DP-1` is the bar, `gBar audio` the volume fly-in. The first
widget of a kind holds a lock (`$XDG_RUNTIME_DIR/gBar__audio.lock`), so repeated key presses don't stack fly-ins.

`gBar toggle|show|hide` is not a widget: it sends a command to the running bars and exits. Every bar listens on
a datagram socket `$XDG_RUNTIME_DIR/gBar-bar-<monitor>.sock` (`core/Control`).

## Start-up

1. `gBar.cpp` parses the command line and handles control commands.
2. `System::Init` loads the config (`Config::Load`, locations in `core/Paths.h`) and connects to Wayland,
   Hyprland, PipeWire and the tray; hardware that is not configured is detected (`Detect`).
3. `Window::Init` loads the theme (`CSS::Load`) and the monitor, `Window::Run` calls the `OnWidget` callback,
   which builds the widget tree (`Bar::Create`) and runs the GTK main loop.
4. gBar watches the config and theme files (including the locations that would take priority over the loaded
   ones) and re-executes itself when one changes.

## Configuration and themes

* **Config:** the first of `--config DIR/config`, `~/.config/gBar/config`, `/usr/share/gBar/config` is read
  completely; options that are not set keep their built-in default (`Config.h`).
  `data/config` documents every option; add new options there, in `Config.h` and in `Config.cpp`.
* **Theme:** `Theme: <name>` selects `themes/<name>.scss|css` from `~/.local/share/gBar/themes` or
  `/usr/share/gBar/themes`. SCSS is preferred; `themes/dracula.css` is generated from `themes/dracula.scss`
  (`sass --no-source-map themes/dracula.scss themes/dracula.css`).

## Widgets

`Bar.cpp` creates the widgets named in `WidgetsLeft/Center/Right` (`ChooseWidgetToDraw`). A widget is a function that
adds GTK widgets (through the wrappers in `ui/Widget.h`) to its parent and registers a timer for updates. Timer
callbacks read from `System::` and never block: slow work (package checks, hyprsunset queries) runs on a worker
thread and is delivered on the GTK main loop, with a lifetime check on the widget.

## Hyprland integration

| Feature | Mechanism |
|---|---|
| Workspaces, scratchpads | Hyprland IPC socket (`Workspaces.cpp`); switching with `hyprctl dispatch` (no shell; Lua syntax, Hyprland >= 0.55) |
| Window title | wlr-foreign-toplevel protocol |
| Logout, restart, shutdown | `hyprctl dispatch "hl.dsp.exit()"`, `systemctl` (configurable commands) |
| Lock | `hyprlock` (configurable) |
| Night light | `hyprsunset` + `hyprctl hyprsunset` |
| Idle handling toggle | start/stop `hypridle` |

## Safety rules

* Commands built from data we don't control (workspace names, interface names, ...) are run with
  `System::RunSync` (argv, no shell). Only commands from the user's own config go through `/bin/sh`.
* Files under `/sys` and `/proc` are parsed with `Utils::ParseNumber`, never `atoi`.
* Runtime files (locks, sockets, logs) live in `$XDG_RUNTIME_DIR`, never at a fixed name in `/tmp`.
* `LOG()`, `LOG_ERROR()` and `ASSERT()` are single statements and thread safe. Only errors reach the terminal; the rest is in the log file.
