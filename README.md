# gBar

A fork of [scorpion-26/gBar](https://github.com/scorpion-26/gBar). Thanks to scorpion-26 for the original project.

This README documents only changes from the original. For shared features, general build and usage instructions, configuration, styling, plugins, and troubleshooting, see the [original README](https://github.com/scorpion-26/gBar#readme). Apply the fork-specific dependency and path changes below when following those instructions.

## Output, logging and completion

- **Terminal output:** gBar only prints errors, as `gBar: error: <message>`, to stderr. Each message names what failed, so you can search for it in the docs or the code. Repeated errors are printed once.
- **Log file:** everything else (info, warnings, every error) goes to `$XDG_RUNTIME_DIR/gBar-<pid>.log`. The first error tells you the path.
- **Updates:** clicking the Packages widget runs `UpdateCommand` (default `yay -Syu`) in a terminal (`Terminal`, default: `$TERMINAL`, otherwise the first installed of kitty, alacritty, foot, wezterm, ghostty, konsole, gnome-terminal, xfce4-terminal, xterm). The window stays open until you press Enter.
- **Completion:** bash and zsh completion of options, widgets, commands, monitors (via `hyprctl`) and plugins is installed to `/usr/share/bash-completion/completions/gBar` and `/usr/share/zsh/site-functions/_gBar`.

## Documentation

* [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): source layout, start-up, configuration and themes, Hyprland integration, safety rules
* [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md): building, code style, static analysis (`scripts/check.sh`), adding options and widgets, plugins
* [data/config](data/config): every config option with its default and possible values (installed to `/usr/share/gBar/config`)
* [themes/](themes/): the bundled theme (installed to `/usr/share/gBar/themes`)

## Changes from upstream

Compared with upstream [`03bedc7`](https://github.com/scorpion-26/gBar/commit/03bedc7471add061fb15e0ca1c9d2f729b8c5d7b), checked on September 6, 2026. The implementation described here is this fork at [`e5d5af6`](https://github.com/diljitht/gBar/commit/e5d5af6).

### Hyprland-only

gBar is now made specifically for [Hyprland](https://hypr.land). The `ext-workspace` Wayland protocol backend, the `UseHyprlandIPC` option (now ignored) and the `WithHyprland`/`WithWorkspaces` Meson options are gone; workspaces always use Hyprland IPC. Required runtime dependencies: `hyprland`, `hypridle`, `hyprsunset`, `jq`, `rofi`, `hyprlock` (default lock command), `wireplumber`, `pipewire`, `gtk3`, `gtk-layer-shell`. `pacman-contrib` is optional (package updates).

### Configuration and themes

The first file found is used:

| | Order |
|---|---|
| Config | `--config DIR`/`config`, `~/.config/gBar/config`, `/usr/share/gBar/config` |
| Theme | `--config DIR`/`themes/<Theme>.(s)css`, `~/.local/share/gBar/themes/<Theme>.(s)css`, `/usr/share/gBar/themes/<Theme>.(s)css` |

`$XDG_CONFIG_HOME` and `$XDG_DATA_HOME` are honored. The theme is selected with `Theme: <name>` in the config (default `dracula`; SCSS is preferred over CSS unless `ForceCSS: true`). The previous `style.scss`/`style.css` lookup in the config directory is gone: move your file to `~/.local/share/gBar/themes/<name>.scss` and set `Theme: <name>`.

The package installs a fully commented default config with every option, its default and possible values to `/usr/share/gBar/config`, and the Dracula theme to `/usr/share/gBar/themes/dracula.(s)css`. To customize, copy them to the user locations. gBar reloads when any of these files is created or changed.

### Features and behavior

- **Auto-hide and visibility keybind:** `AutoHide: true` collapses the bar into a thin strip (`AutoHideTriggerSize`) at the screen edge, and reveals it when the pointer touches it; it hides `AutoHideDelay` ms after the pointer left. An auto-hiding bar floats above windows instead of reserving space. Independent of that, `gBar toggle` (also `gBar show`, `gBar hide`, each optionally followed by a monitor name) controls the running bar, e.g. `bind = SUPER, B, exec, gBar toggle` in `hyprland.conf`. Without auto-hide the bar is shown/hidden completely; with auto-hide the keybind pins it open or releases it again.
- **Night light (`NightLight` widget):** Click toggles night light through `hyprsunset`. Starts `hyprsunset` if it is not running, otherwise uses `hyprctl hyprsunset temperature`. `NightLightTemperature` (default 4000K); turning it off sets the neutral 6500K. The state is read back from hyprsunset, so changes made elsewhere show up.
- **Temporary hypridle disable (`Hypridle` widget):** Click stops `hypridle` (SIGTERM to your hypridle processes); click again starts it. The tooltip and icon show the state. If hypridle is a systemd user service with automatic restart, that restart must be off.
- **Silent power menu:** The power widget's logout, restart and shutdown buttons run `ExitCommand`, `RebootCommand` and `ShutdownCommand`, by default the bundled `gBar-session-end` helper, which closes all windows, waits for them (focusing a program that needs you, or listing several in rofi), force-quits anything still open after 60 s, then exits Hyprland, optionally running a command like `systemctl reboot` afterwards. Lock runs `LockCommand` (`pidof hyprlock || hyprlock`). All power commands are now run in the background and no longer block the bar.
- **Automatic hardware detection:** `NetworkAdapter`, `CPUThermalZone`, `DrmAmdCard`, `AmdGPUThermalZone` and `BatteryFolder` default to `auto`; set them only if detection picks the wrong device (a configured value that doesn't exist also falls back to detection). The network widget follows the default route (re-checked every 3 seconds, so it switches between Wi-Fi, Ethernet and VPN), and shows a connection-type icon (`NetworkWifiIcon`, `NetworkEthernetIcon`, `NetworkVpnIcon`, `NetworkDisconnectedIcon`) with `NetworkUpIcon`/`NetworkDownIcon` next to the speeds instead of the interface name; the name is in the tooltip. The CPU sensor is `k10temp`/`zenpower` (AMD), `coretemp` (Intel) or the ARM thermal zone, the GPU is the AMD card with the most VRAM, and the battery is the first system battery (peripherals are ignored). `MaxDownloadBytes`/`MaxUploadBytes` default to `auto`: the negotiated link speed for wired connections, otherwise the fastest speed seen recently (decaying over ~10 minutes, at least 1 MiB/s). The real ISP speed can't be read from the system, so set these if you want a fixed scale.
- **Bluetooth removed:** The `Bluetooth` widget, the `gBar bluetooth` popup, the `WithBlueZ` option and the related icon options are removed. A `Bluetooth` entry in a widget list is ignored with a warning.

- **Automatic reload:** gBar watches the config and theme files. Saving either file triggers a debounced process reload with the original command-line arguments, so configuration and style changes take effect without a manual restart.
- **Background transparency:** The bar background uses 85% opacity without dimming text or icons. Adjust `$bar-opacity` in your theme's `.scss` (`0` = transparent, `1` = opaque), or the alpha in the `.bar` RGBA color in `style.css`. This also affects audio fly-ins, which share the `.bar` class; tooltips and menus remain opaque. Existing custom themes need the same background rule to enable transparency.
- **Clock hover:** An optional animated additional date/time label appears on hover while the normal clock stays visible. `TimeFullOnHover` defaults to `false`; `DateTimeStyleFull` controls the additional label.
- **Hyprland scratchpads:** Special workspaces appear as named buttons in a separate group. Clicking toggles the scratchpad, and long names do not stretch regular workspace buttons. Requires `UseHyprlandIPC: true`.
- **Workspace commands:** Lua-style `hl.dsp` commands (Hyprland 0.55 or newer); the legacy dispatcher syntax is no longer supported.
- **Audio backend:** Direct PipeWire/SPA monitoring replaces `libpulse`; asynchronous `wpctl` commands replace `pamixer` for volume and mute changes.
- **GPU monitoring:** NVIDIA support and the `WithNvidia` Meson option are removed. AMD support is retained.
- **Tray styling:** Menu backgrounds, text, selection colors, and separators are adjusted, and a fixed tray-container offset is removed.
- **Popup locking:** Process-owned locks in `XDG_RUNTIME_DIR` replace `/tmp` sentinel files. Locks are released when the process exits, including after a crash. Audio and microphone popups share a lock.

Example configuration for the new clock-hover behavior:

```text
DateTimeStyle: %H:%M
TimeFullOnHover: true
DateTimeStyleFull: %a, %d/%m/%y
```

Scratchpad buttons display their actual Hyprland names. The `ws-special-active` and `ws-special-inactive` CSS classes are separate, but both use bold purple text in the shipped theme.

### Reliability fixes

- Package results are delivered on the GTK main loop with widget-lifetime checks; malformed output and failed commands do not terminate the bar.
- Tray callbacks check item lifetime and validate received pixmap data.
- Widget teardown cleans up timers and image references; scratchpad button references are reset when the bar is recreated.
- Hyprland IPC handles partial writes, closes sockets on errors, validates socket-path length, avoids SIGPIPE, and limits each exchange to two seconds.
- CPU sampling establishes an initial baseline and avoids double-counting guest time; disk/network failures and counter resets are handled more safely.
- Numeric configuration parsing validates complete values and ranges, supports CRLF files, and fixes inline-comment truncation.
- Popup shutdown handles SIGINT/SIGTERM through the main loop; monitor-change shutdown races and bottom-margin storage are corrected.

### Build and packaging changes

- Use this repository, `https://github.com/diljitht/gBar`, instead of the upstream clone URL.
- Replace `libpulse`/`pamixer` dependencies with `libpipewire-0.3`, `libspa-0.2`, and WirePlumber's `wpctl`. Audio control still launches an external command; it is not entirely native PipeWire control.
- An Arch [PKGBUILD](PKGBUILD) targeting this fork is included; install with `makepkg -si`. It pulls in the Hyprland tools and WirePlumber, and installs the default config and the Dracula theme to `/usr/share/gBar`. A manual `meson install` installs the same files below `<prefix>/share/gBar`, which gBar also searches.
- The upstream Nix flake, Home Manager module, and Nix CI integration are removed; no replacement Nix setup is shipped.
- The plugin example moves from `example/` to [examples/](examples/), and the package-update helper moves from `data/update.sh` to [scripts/update.sh](scripts/update.sh).
- The sources are grouped into `src/core`, `src/system` and `src/ui` (see [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)). The log file moved from `/tmp/gBar-<pid>.log` to `$XDG_RUNTIME_DIR/gBar-<pid>.log`.

### Fork-specific caveats

- The direct PipeWire backend does not yet fully handle default-device changes or device removal; monitoring/control can remain attached to an earlier device.
- Special-workspace names containing quotes or shell metacharacters are not safely escaped in toggle commands and should be avoided.
- Workspace polling still uses synchronous IPC: the timeout bounds UI stalls rather than eliminating them.
- Audio/microphone popups require an absolute, private, user-owned `XDG_RUNTIME_DIR`. Their `gBar__audio.lock` file intentionally remains on disk after exit. Do not delete it while a widget is running. Upstream advice to remove `/tmp/gBar__audio` does not apply to this fork.
