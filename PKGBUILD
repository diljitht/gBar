# Maintainer: diljitht <t dot diljith  at gmail dot com>
# Fork of gBar by scorpion-26, original: https://github.com/scorpion-26/gBar

_pkgname=gBar
pkgname=gbar-forked-git
pkgver=1.0.0.r7.e4c673b
pkgrel=1
# Architectures which are atleast confirmed to somewhat work.
arch=('x86_64' 'aarch64')
pkgdesc='Fast GTK status bar made for the Hyprland compositor'
url='https://github.com/diljitht/gBar'
source=("$_pkgname::git+$url")
license=('MIT')
provides=("gbar=$pkgver")
conflicts=('gbar-git')
depends=('cairo'
         'gdk-pixbuf2'
         'glib2'
         'gtk3'
         'gtk-layer-shell'
         'hypridle'
         'hyprland>=0.55'
         'hyprlock'
         'hyprsunset'
         'jq'
         'libdbusmenu-gtk3'
         'libsass'
         'pipewire'
         'rofi'
         'systemd'
         'wayland'
         'wireplumber')
optdepends=('pacman-contrib: checking for updates (Packages widget)'
            'yay: installing updates when clicking the Packages widget (UpdateCommand)'
            'kitty: default terminal for updates; any of alacritty, foot, wezterm, ghostty, konsole, gnome-terminal, xfce4-terminal, xterm works'
            'bash-completion: completion of gBar arguments in bash'
            'zsh: completion of gBar arguments in zsh')
makedepends=('git' 'meson' 'ninja' 'python-packaging' 'glib2-devel')
sha256sums=('SKIP')

pkgver() {
    cd "$_pkgname"
    # <version in meson.build>.r<commit count>.<short hash>
    _ver=$(sed -n "s/^ *version: '\\([0-9.]*\\)',.*/\\1/p" meson.build | head -n1)
    printf "%s.r%s.%s" "$_ver" "$(git rev-list --count HEAD)" "$(git rev-parse --short HEAD)"
}

build() {
    cd "$_pkgname"
    meson setup build -Dbuildtype=release -Dprefix=/usr
    meson compile -C build
}

package() {
    cd "$_pkgname"
    meson install -C build --destdir "$pkgdir"
    install -Dm644 LICENSE "$pkgdir"/usr/share/licenses/"$pkgname"/LICENSE
    # meson installs: /usr/share/gBar/config, /usr/share/gBar/themes/*, the
    # bash completion (/usr/share/bash-completion/completions/gBar) and the
    # zsh completion (/usr/share/zsh/site-functions/_gBar)
    install -Dm644 themes/LICENSE.dracula "$pkgdir"/usr/share/licenses/"$pkgname"/LICENSE.dracula
}
