project('gBar',
    ['c', 'cpp'],
    version: '1.0.0',
    license: 'MIT',
    meson_version: '>=0.53.0',
    default_options: ['cpp_std=c++17',
                      'warning_level=3',
                      'default_library=static',
                      'buildtype=release'],
)

# Wayland protocols
wayland_client = dependency('wayland-client')
wayland_scanner = find_program('wayland-scanner')

wlr_foreign_toplevel_src = custom_target('generate-wlr-foreign-toplevel-src',
                                  input: ['protocols/wlr-foreign-toplevel-management-unstable-v1.xml'],
                                  output: ['wlr-foreign-toplevel-management-unstable-v1.c'],
                                  command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

wlr_foreign_toplevel_header = custom_target('generate-wlr-foreign-toplevel-header',
                                  input: ['protocols/wlr-foreign-toplevel-management-unstable-v1.xml'],
                                  output: ['wlr-foreign-toplevel-management-unstable-v1.h'],
                                  command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
gtk = dependency('gtk+-3.0')
gtk_layer_shell = dependency('gtk-layer-shell-0')

pipewire = dependency('libpipewire-0.3')
spa = dependency('libspa-0.2')


# Sources are grouped by layer; files include each other by name, so every folder is an include directory.
#   src/core    Logging, configuration, file locations, CSS themes, remote control
#   src/system  Hyprland, Wayland, PipeWire, hardware detection and everything that reads system state
#   src/ui      GTK windows, widgets, the bar and its widgets, the system tray, plugins
inc = include_directories('src/core', 'src/system', 'src/ui')

# Public headers (installed to <prefix>/include/gBar, for plugins)
headers = [
  'src/core/Common.h',
  'src/core/Log.h',
  'src/core/Config.h',
  'src/core/CSS.h',
  'src/core/Paths.h',
  'src/core/Control.h',
  'src/system/System.h',
  'src/system/Detect.h',
  'src/system/PipeWire.h',
  'src/system/Wayland.h',
  'src/system/Workspaces.h',
  'src/ui/Widget.h',
  'src/ui/Window.h',
]

sources = [
    wlr_foreign_toplevel_src,
    wlr_foreign_toplevel_header,
    # core
    'src/core/Config.cpp',
    'src/core/Control.cpp',
    'src/core/CSS.cpp',
    'src/core/Log.cpp',
    'src/core/Paths.cpp',
    # system
    'src/system/Detect.cpp',
    'src/system/System.cpp',
    'src/system/Wayland.cpp',
    'src/system/Workspaces.cpp',
    # ui
    'src/ui/AudioFlyin.cpp',
    'src/ui/Bar.cpp',
    'src/ui/Plugin.cpp',
    'src/ui/SNI.cpp',
    'src/ui/Widget.cpp',
    'src/ui/Window.cpp',
]

dependencies = [gtk, gtk_layer_shell, pipewire, spa, wayland_client]

if get_option('WithLibSass')
  add_global_arguments('-DWITH_LIBSASS', language: 'cpp')
  dependencies += dependency('libsass')
endif
if get_option('WithAMD')
  add_global_arguments('-DWITH_AMD', language: 'cpp')
  headers += 'src/system/AMDGPU.h'
endif
if get_option('WithSNI')
  add_global_arguments('-DWITH_SNI', language: 'cpp')

  # DBus protocols
  dbus_gen = find_program('gdbus-codegen')
  sni_item_src = custom_target('generate-sni-item-src',
                               input: ['protocols/sni-item.xml'],
                               output: ['sni-item.c'],
                               command: [dbus_gen, '--c-namespace', 'sni', '--body', '--output', '@OUTPUT@', '@INPUT@'])

  sni_item_header = custom_target('generate-sni-item-header',
                               input: ['protocols/sni-item.xml'],
                               output: ['sni-item.h'],
                               command: [dbus_gen, '--c-namespace', 'sni', '--header', '--output', '@OUTPUT@', '@INPUT@'])

  sni_watcher_src = custom_target('generate-sni-watcher-src',
                               input: ['protocols/sni-watcher.xml'],
                               output: ['sni-watcher.c'],
                               command: [dbus_gen, '--c-namespace', 'sni', '--body', '--output', '@OUTPUT@', '@INPUT@'])

  sni_watcher_header = custom_target('generate-sni-watcher-header',
                               input: ['protocols/sni-watcher.xml'],
                               output: ['sni-watcher.h'],
                               command: [dbus_gen, '--c-namespace', 'sni', '--header', '--output', '@OUTPUT@', '@INPUT@'])
  libdbusmenu = dependency('dbusmenu-gtk3-0.4')

  sources += sni_item_src
  sources += sni_item_header
  sources += sni_watcher_src
  sources += sni_watcher_header
  
  dependencies += libdbusmenu
endif

add_global_arguments('-DUSE_LOGFILE', language: 'cpp')
add_global_arguments('-DGBAR_DATADIR="' + get_option('prefix') / get_option('datadir') + '"', language: 'cpp')

libgBar = library('gBar',
  sources,
  include_directories: inc,
  dependencies: dependencies,
  install: true)

pkg = import('pkgconfig')
pkg.generate(libgBar)

executable(
  'gBar',
  ['src/gBar.cpp'],
  include_directories: inc,
  dependencies: [gtk],
  link_with: libgBar,
  install_rpath: '$ORIGIN/',
  install: true
)

install_headers(
  headers,
  subdir: 'gBar'
)

# Default configuration (/usr/share/gBar/config) and bundled themes (/usr/share/gBar/themes)
install_data(
  'data/config',
  install_dir: get_option('datadir') / 'gBar'
)

install_data(
  ['themes/dracula.scss',
   'themes/dracula.css'],
  install_dir: get_option('datadir') / 'gBar' / 'themes'
)

# Silent logout/reboot/shutdown helper
install_data('data/gBar-session-end', install_dir: get_option('bindir'), install_mode: 'rwxr-xr-x')

# Shell completions
install_data('data/completions/gBar.bash',
  install_dir: get_option('datadir') / 'bash-completion' / 'completions',
  rename: 'gBar')
install_data('data/completions/_gBar',
  install_dir: get_option('datadir') / 'zsh' / 'site-functions')
