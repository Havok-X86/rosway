#!/bin/bash
# Buduje paczkę .deb dla Ubuntu 26.04, na którym trzeba to uruchomić (program używa prywatnego API Qt, więc paczka pasuje tylko do tego wydania).
#   tools/zbuduj-deb.sh <katalog wyjściowy> [plik labwc z animacjami]
# Wymaga pakietów do kompilacji (te same co instaluj.sh), dpkg-dev i fakeroot. Nie potrzebuje roota.
set -euo pipefail; cd "$(dirname "$(readlink -f "$0")")/.."
export LC_ALL=C.UTF-8; umask 022
W=$(readlink -f "${1:?podaj katalog wyjściowy}"); LABWC=${2:-}
WERSJA=$(sed -n 's/^project(rosway VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt); . /etc/os-release; [ "$ID $VERSION_ID" = "ubuntu 26.04" ] || { echo "ERROR: only Ubuntu 26.04 is supported." >&2; exit 1; }; ARCH=$(dpkg --print-architecture)
T=$(mktemp -d); trap 'rm -rf "${T:?}"' EXIT; R="$T/debian/rosway"; mkdir -p "$R/DEBIAN"
cmake -S . -B "$T/b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/rosway >/dev/null
J=$(awk '/^MemAvailable/{print int($2/1500000)}' /proc/meminfo); N=$(nproc); [ "$J" -lt "$N" ] || J=$N; [ "$J" -ge 1 ] || J=1
cmake --build "$T/b" -j "$J"; DESTDIR="$R" cmake --install "$T/b" --strip >/dev/null
mkdir -p "$R"/usr/share/{rosway,themes,icons,wayland-sessions,xdg-desktop-portal,fonts/truetype/rosway,doc/rosway} "$R"/opt/rosway/share/{applications,labwc,mcp} "$R/etc/pam.d"
cp -rT assets "$R/usr/share/rosway"; rm -r "$R/usr/share/rosway/labwc-themes" "$R/usr/share/rosway/cursors"
cp -r assets/labwc-themes/* "$R/usr/share/themes/"; cp -a assets/cursors/* "$R/usr/share/icons/"
cp assets/fonts/*.ttf "$R/usr/share/fonts/truetype/rosway/"; cp data/foot.ini "$R/usr/share/rosway/"
A="$R/opt/rosway/share/applications"; cp data/applications/*.desktop "$A/"
for a in foot footclient foot-server; do printf '[Desktop Entry]\nType=Application\nName=foot\nExec=foot\nNoDisplay=true\n' > "$A/$a.desktop"; done
printf '#!/bin/sh\nT="Command Prompt"; grep -q "^language=pl$" "${XDG_CONFIG_HOME:-$HOME/.config}/rosway/shell.conf" 2>/dev/null && T="Wiersz poleceń"\nexec foot -c /usr/share/rosway/foot.ini -T "$T" -a cmd "$@"\n' > "$R/opt/rosway/bin/cmd"
printf '#!/bin/sh\nexec rosway screenshot --full "$@"\n' > "$R/opt/rosway/bin/zrzut-ekranu"
cp data/labwc/{rc.xml,menu.xml,menu.pl.xml,environment,autostart} "$R/opt/rosway/share/labwc/"
install -m 755 data/session/rosway-session "$R/opt/rosway/bin/"; chmod 755 "$R"/opt/rosway/bin/{cmd,zrzut-ekranu}
install -m 644 data/session/rosway.desktop "$R/usr/share/wayland-sessions/"
install -m 644 data/session/rosway-portals.conf "$R/usr/share/xdg-desktop-portal/"
install -m 755 mcp/rosway_mcp.py "$R/opt/rosway/share/mcp/"; install -m 644 data/pam/rosway-lock "$R/etc/pam.d/"
[ -z "$LABWC" ] || install -m 755 -s "$LABWC" "$R/opt/rosway/bin/labwc"
{ echo "Atom Desktop Environment, AtomDE (formerly Firesktop, FireDesktop and RosWay). Code: GPL-2+ (/usr/share/common-licenses/GPL-2). ReactOS assets: GPL; taskbar themes: RetroBar, Apache-2.0; fonts: /usr/share/rosway/licenses/fonts."; [ -z "$LABWC" ] || echo "labwc (GPL-2) with data/labwc-patches/rosway-animations.patch from the AtomDE sources; upstream: https://github.com/labwc/labwc"; } > "$R/usr/share/doc/rosway/copyright"
echo /etc/pam.d/rosway-lock > "$R/DEBIAN/conffiles"
cat > "$R/DEBIAN/postinst" <<'P'
#!/bin/sh
set -e
if [ "$1" = configure ]; then
  # układ klawiatury taki jak w systemie
  UK=$(sed -n 's/^XKBLAYOUT="\{0,1\}\([a-z,]*\).*/\1/p' /etc/default/keyboard 2>/dev/null || true)
  [ -z "$UK" ] || sed -i "s/^XKB_DEFAULT_LAYOUT=.*/XKB_DEFAULT_LAYOUT=$UK/" /opt/rosway/share/labwc/environment
  fc-cache -f 2>/dev/null || true
fi
P
chmod 755 "$R/DEBIAN/postinst"
printf 'Source: rosway\n\nPackage: rosway\nArchitecture: any\n' > "$T/debian/control"
BIN="$R/opt/rosway/bin/rosway"; [ -z "$LABWC" ] || BIN="$BIN $R/opt/rosway/bin/labwc"
ZAL=$(cd "$T" && dpkg-shlibdeps -O $BIN | sed -n 's/^shlibs:Depends=//p')
QTW=$(apt-cache depends qt6-wayland >/dev/null 2>&1 && echo ", qt6-wayland" || true)
cat > "$R/DEBIAN/control" <<C
Package: rosway
Version: $WERSJA~$ID$VERSION_ID
Architecture: $ARCH
Section: x11
Priority: optional
Maintainer: AtomDE <noreply@users.noreply.github.com>
Installed-Size: $(du -sk "$R" | cut -f1)
Depends: $ZAL$QTW, labwc, swaybg, grim, wtype, wlr-randr, foot, xwayland, swayidle, wlopm, udisks2, brightnessctl, pipewire-bin, wireplumber, xdg-user-dirs, xdg-utils, xdg-desktop-portal-gtk, fontconfig, dbus-user-session
Recommends: gnome-keyring, libvulkan1, mesa-vulkan-drivers, papirus-icon-theme, gstreamer1.0-plugins-good, gstreamer1.0-libav, gstreamer1.0-plugins-ugly, xdg-desktop-portal-wlr, qt6-image-formats-plugins, qt6-translations-l10n, qt6-gtk-platformtheme, qt6-svg-plugins, libqt6webenginewidgets6, cups, cups-client, cups-bsd
Suggests: materia-gtk-theme, fonts-roboto
Description: Atom Desktop Environment: a ReactOS-style desktop for Wayland
 Taskbar, Start menu, Explorer, Control Panel and ReactOS-style programs on the
 labwc compositor. Installs as an additional "AtomDE" session next to your
 existing desktop. It does not run Windows programs.
C
find "$R" -type d -exec chmod 755 {} +; F="$W/rosway_${WERSJA}_$ID${VERSION_ID}_$ARCH.deb"
fakeroot dpkg-deb -Zxz --build "$R" "$F"; ls -lh "$F"
