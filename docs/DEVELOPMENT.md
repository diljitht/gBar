# Development

## Build

```sh
meson setup build -Dprefix=/usr
meson compile -C build
build/gBar bar <monitor>            # needs LD_LIBRARY_PATH=build if gBar was built as a shared library
```

Options (`meson_options.txt`): `WithLibSass` (SCSS themes), `WithSNI` (tray), `WithAMD` (AMD GPU sensors).
Run-time dependencies are listed in the [README](../README.md) and the [PKGBUILD](../PKGBUILD).

Try a config or theme without touching your own: `gBar --config DIR bar <monitor>` reads `DIR/config` and
`DIR/themes/<Theme>.scss|css` first.

## Code style

* Formatting is enforced by `clang-format` with the repository's `.clang-format` (`clang-format -i` on the changed files).
* Public functions and classes get a `///` (or `/** */`) comment that says what they do, not how. Every file starts
  with an `@file`/`@brief` comment.
* Prefer C++ casts (`static_cast`, GTK's `GTK_WIDGET()` style macros) over C casts.
* `LOG("...")` writes to the log file only. `LOG_ERROR("...")` also prints `gBar: error: ...` to stderr: use it for failures the user can act on, and say what failed and why. Warnings and progress are `LOG`. `ASSERT` is only for unrecoverable start-up errors.

## Static analysis

```sh
scripts/check.sh build      # clang-format, cppcheck, clang-tidy (.clang-tidy), shellcheck
```

The script needs `compile_commands.json`, which meson writes to the build directory.
`clang-tidy` checks that are switched off in `.clang-tidy` are noise for GTK/GLib callback code
(`concurrency-mt-unsafe` for `getenv`, `misc-const-correctness`, ...).

## Adding a config option

1. Add the member (with its default) to `src/core/Config.h`.
2. Parse it in `Config::Load` (`src/core/Config.cpp`).
3. Document it in `data/config` with its default and possible values.
4. Mention user-visible behaviour in the README.

## Adding a widget

1. Write `WidgetXyz(Widget& parent, Side side)` in `src/ui/Bar.cpp`, register it in `ChooseWidgetToDraw`.
2. Put system access into `src/system/System.*` (non-blocking), style classes into `themes/dracula.scss`
   (and regenerate `dracula.css`).
3. Add the name to the widget list in `data/config` and to the README.

## Plugins

See `examples/main.cpp`: a plugin implements `void Create(Window&, const std::string& monitor)` and exports it with
`DEFINE_PLUGIN`. It is loaded by `gBar <plugin-name>` from `~/.local/lib/gBar`, `/usr/local/lib/gBar` or `/usr/lib/gBar`.
