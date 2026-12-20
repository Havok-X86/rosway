#!/bin/sh
# RosWay: labwc z animacjami okien w stylu Windows 7 (data/labwc-patches/rosway-animations.patch).
# Budowany z tej samej wersji co systemowy labwc i instalowany do /opt/rosway/bin/labwc;
# sesja RosWay ma /opt/rosway/bin w PATH przed systemem, inne sesje (GNOME) używają systemowego.
# Gdy łatka nie pasuje do wersji labwc, nic nie jest instalowane i zostaje zwykły labwc (bez animacji).
# Wyłączenie animacji bez odinstalowania: LABWC_ANIMATIONS=0 w ~/.config/rosway/labwc/environment.
set -e; cd "$(dirname "$(readlink -f "$0")")/.."
P="$PWD/data/labwc-patches/rosway-animations.patch"
V=$(dpkg-query -W -f='${Version}' labwc 2>/dev/null | sed 's/-[^-]*$//')
[ -n "$V" ] || { echo "labwc is not installed"; exit 1; }
W=$(labwc --version >/dev/null 2>&1; dpkg-query -W -f='${Package}\n' 'libwlroots-0.*' 2>/dev/null | grep -v -- -dev | sort -V | tail -1)
echo "== labwc $V with animations ($W)"
sudo apt-get install -y -q --no-install-recommends git meson "$W-dev" libsfdo-dev libxcb-ewmh-dev libxcb-icccm4-dev \
  libxml2-dev libcairo2-dev libpango1.0-dev librsvg2-dev libinput-dev libpng-dev libdrm-dev libpixman-1-dev libxkbcommon-dev \
  libwayland-dev wayland-protocols libxcb1-dev >/dev/null
S="${XDG_CACHE_HOME:-$HOME/.cache}/rosway-labwc"
rm -rf "$S"; git clone -q --depth 1 --branch "$V" https://github.com/labwc/labwc.git "$S/src"
cd "$S/src"
git apply --check "$P" || { echo "The patch does not fit labwc $V: the stock labwc stays"; exit 1; }
git apply "$P"
meson setup ../build --buildtype=release -Dxwayland=enabled -Dnls=disabled --wrap-mode=nofallback >/dev/null
ninja -C ../build >/dev/null
sudo install -m755 ../build/labwc /opt/rosway/bin/labwc
echo "Installed /opt/rosway/bin/labwc (animations start at the next FireDesktop login)"
