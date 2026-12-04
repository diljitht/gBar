# Maintainer: diljitht <t dot diljith  at gmail dot com>
# Fork of gBar by scorpion-26, original: https://github.com/scorpion-26/gBar

_pkgname=gBar
pkgname=gbar-forked-git
pkgver=r257.b1e2c2e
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
         'hyprland'
         'hyprlock'
         'hyprshutdown'
         'hyprsunset'
         'libdbusmenu-gtk3'
         'libsass'
         'pipewire'
         'systemd'
         'wayland'
         'wireplumber')
optdepends=('pacman-contrib: Arch update checking (Packages widget)')
makedepends=('git' 'meson' 'ninja' 'python-packaging' 'glib2-devel')
sha256sums=('SKIP')

pkgver() {
    cd "$_pkgname"
    printf "r%s.%s" "$(git rev-list --count HEAD)" "$(git rev-parse --short HEAD)"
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
    # meson installs the default config to /usr/share/gBar/config and the
    # bundled themes to /usr/share/gBar/themes/
    install -Dm644 themes/LICENSE.dracula "$pkgdir"/usr/share/licenses/"$pkgname"/LICENSE.dracula
}
