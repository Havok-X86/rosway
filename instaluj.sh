#!/bin/bash
# FireDesktop installer: a ReactOS-style Wayland desktop as an additional session next to your existing desktop.
# Debian 13+, Ubuntu 25.04+ and derivatives; experimental: Fedora, Arch Linux, openSUSE Tumbleweed.
#   ./instaluj.sh                  install (run as a regular user)
#   ./instaluj.sh --yes            no questions
#   ./instaluj.sh --no-animations  do not build labwc with window animations
#   ./instaluj.sh --check          only show what would be installed
set -euo pipefail
export LC_ALL=C.UTF-8   # odczytujemy komunikaty menedżerów pakietów
cd "$(dirname "$(readlink -f "$0")")"
TAK= ANIM=1 SPRAWDZ=
for a in "$@"; do case "$a" in
  --yes|--tak|-y) TAK=1 ;; --no-animations|--bez-animacji) ANIM= ;; --check|--sprawdz) SPRAWDZ=1 ;;
  -h|--help|--pomoc) sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
  *) echo "Unknown option: $a (see $0 --help)"; exit 2 ;; esac; done
blad() { echo "ERROR: $*" >&2; exit 1; }
krok() { printf '\n== %s\n' "$*"; }
[ "$(id -u)" != 0 ] || blad "run this as a regular user, without sudo (the installer asks for the password itself)."
command -v sudo >/dev/null || blad "sudo is missing. Install it and add your account to the sudo (Debian) or wheel group."
[ ! -e /run/ostree-booted ] || blad "read-only image systems (such as Fedora Silverblue or Kinoite) are not supported."

# ---- dystrybucja
ID= ID_LIKE= PRETTY_NAME= VERSION_ID=; . /etc/os-release
RODZINA=
for d in $ID $ID_LIKE; do case "$d" in
  ubuntu|debian) RODZINA=apt ;; fedora) RODZINA=dnf ;; arch) RODZINA=pacman ;;
  opensuse*|suse) RODZINA=zypper ;; esac; [ -z "$RODZINA" ] || break; done
case "$RODZINA" in
apt)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xwayland swayidle wlopm udisks2 brightnessctl pipewire-bin wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig dbus-user-session
    build-essential cmake ninja-build pkg-config libwayland-dev libwayland-bin wayland-protocols libpam0g-dev libxkbcommon-dev
    qt6-base-dev qt6-base-private-dev qt6-wayland qt6-wayland-dev layer-shell-qt liblayershellqtinterface-dev qt6-svg-dev"
  # nazwy, których nie ma w każdej wersji Debiana i Ubuntu
  DODATKOWE="papirus-icon-theme libvulkan1 mesa-vulkan-drivers qt6-wayland-private-dev qt6-wayland-dev-tools qt6-gtk-platformtheme qt6-image-formats-plugins qt6-translations-l10n qt6-webengine-dev"
  dostepne() { apt-cache policy "$@" | awk '/^[a-z0-9]/{p=$1; sub(/:$/,"",p)} /Candidate:/&&$2!="(none)"{print p}'; }
  odswiez() { sudo apt-get update -q; }
  instaluj() { sudo apt-get install -y -q --no-install-recommends "$@"; }
  wersja_qt() { apt-cache policy qt6-base-dev | awk '/Candidate/{print $2}'; } ;;
dnf)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xorg-x11-server-Xwayland swayidle wlopm udisks2 brightnessctl pipewire-utils wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    gcc-c++ cmake ninja-build pkgconf-pkg-config wayland-devel wayland-protocols-devel pam-devel libxkbcommon-devel
    qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtbase-gui qt6-qtwayland qt6-qtwayland-devel layer-shell-qt-devel qt6-qtsvg"
  DODATKOWE="papirus-icon-theme vulkan-loader mesa-vulkan-drivers qt6-qtimageformats qt6-qttranslations qt6-qtwebengine-devel"
  dostepne() { dnf -q repoquery --qf '%{name}\n' "$@"; }
  odswiez() { :; }
  instaluj() { sudo dnf install -y "$@"; }
  wersja_qt() { dnf -q repoquery --latest-limit=1 --qf '%{version}\n' qt6-qtbase-devel 2>/dev/null | tail -1; } ;;
pacman)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xorg-xwayland swayidle wlopm udisks2 brightnessctl pipewire wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    base-devel cmake ninja wayland wayland-protocols pam libxkbcommon qt6-base qt6-wayland layer-shell-qt qt6-svg gtk3"
  DODATKOWE="papirus-icon-theme vulkan-icd-loader qt6-imageformats qt6-translations qt6-webengine"
  dostepne() { pacman -Si "$@" 2>/dev/null | awk -F': *' '/^Name/{print $2}'; }
  odswiez() { :; }
  # Arch nie wspiera częściowych aktualizacji, więc nie odświeżamy samej listy pakietów
  instaluj() { sudo pacman -S --needed --noconfirm "$@" || blad "pacman could not get the packages. Update your system first: sudo pacman -Syu"; }
  wersja_qt() { pacman -Si qt6-base | awk -F': *' '/^Version/{print $2; exit}'; } ;;
zypper)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xwayland swayidle wlopm udisks2 brightnessctl pipewire-tools wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    gcc-c++ cmake ninja pkgconf-pkg-config wayland-devel wayland-protocols-devel pam-devel libxkbcommon-devel
    qt6-base-devel qt6-base-private-devel qt6-wayland qt6-waylandclient-devel qt6-waylandclient-private-devel layer-shell-qt6-devel qt6-svg-devel"
  DODATKOWE="papirus-icon-theme libvulkan1 libvulkan_intel libvulkan_radeon qt6-wayland-devel qt6-wayland-private-devel qt6-platformtheme-gtk3 qt6-imageformats qt6-translations qt6-webenginewidgets-devel"
  dostepne() { zypper -n -q search -x "$@" | awk -F'|' 'NF>3{gsub(/ /,"",$2); print $2}'; }
  odswiez() { sudo zypper -n refresh; }
  instaluj() { sudo zypper -n install --no-recommends "$@"; }
  wersja_qt() { zypper -n -q info qt6-base-devel 2>/dev/null | awk -F': *' '/^Version/{print $2; exit}'; } ;;
*) blad "unsupported distribution: ${PRETTY_NAME:-unknown}. Supported: Ubuntu, Debian, Fedora, Arch Linux, openSUSE Tumbleweed." ;;
esac

echo "System: ${PRETTY_NAME:-$ID}"
[ -n "$SPRAWDZ" ] || { krok "Administrator rights"; sudo true; odswiez; }
# FireDesktop potrzebuje Qt 6.8 i labwc; sprawdzamy to, zanim cokolwiek zmienimy w systemie
QT=$(wersja_qt || true); QT=${QT#*:}; QT=${QT%%[-+~]*}
case "$QT" in [0-9]*.[0-9]*) ;; *) blad "Qt 6 was not found in the system repositories. Enable the full repositories (Ubuntu: universe) and try again." ;; esac
[ "$(printf '6.8\n%s\n' "$QT" | sort -V | head -1)" = 6.8 ] || blad "this system has Qt $QT, but FireDesktop needs at least 6.8 (Ubuntu 25.04, Debian 13, current Fedora, Arch, Tumbleweed)."
SA=" $(dostepne $PAKIETY $DODATKOWE | tr '\n' ' ') " || true
jest() { case "$SA" in *" $1 "*) return 0 ;; esac; return 1; }
BRAK=; for p in $PAKIETY; do jest "$p" || BRAK="$BRAK $p"; done
[ -z "$BRAK" ] || blad "these packages are not in the system repositories:$BRAK"
for p in $DODATKOWE; do ! jest "$p" || PAKIETY="$PAKIETY $p"; done
echo "Qt: $QT"; echo "Packages from the system repositories:"; echo $PAKIETY | fold -s -w 100 | sed 's/^/  /'
echo "FireDesktop goes to /opt/rosway and /usr/share/rosway. Your current desktop is not changed."
[ -z "$SPRAWDZ" ] || exit 0
case "$RODZINA" in apt) ;; *) echo "NOTE: support for this distribution is experimental and has not been tested yet. Only Debian and Ubuntu are fully supported for now." ;; esac
[ -n "$TAK" ] || { read -r -p "Install? [Y/n] " o; case "$o" in n*|N*) echo "Cancelled."; exit 0 ;; esac; }

krok "Packages"
instaluj $PAKIETY

krok "Building"
B="${XDG_CACHE_HOME:-$HOME/.cache}/rosway-build"
cmake --fresh -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/rosway >/dev/null
# ok. 1,5 GB pamięci na jeden proces kompilatora, żeby słabszy komputer się nie zawiesił
J=$(awk '/^MemAvailable/{print int($2/1500000)}' /proc/meminfo); N=$(nproc); [ "$J" -lt "$N" ] || J=$N; [ "$J" -ge 1 ] || J=1
cmake --build "$B" -j "$J"

krok "Installing"
sudo cmake --install "$B" >/dev/null
sudo mkdir -p /usr/share/{rosway,themes,icons,wayland-sessions,xdg-desktop-portal} /usr/local/share/fonts/rosway /opt/rosway/share/{applications,labwc,mcp}
sudo cp -rT assets /usr/share/rosway; sudo rm -rf /usr/share/rosway/labwc-themes /usr/share/rosway/cursors
sudo cp -r assets/labwc-themes/* /usr/share/themes/
sudo rm -rf /usr/share/icons/ReactOS; sudo cp -a assets/cursors/ReactOS /usr/share/icons/ReactOS; sudo chown -R root:root /usr/share/icons/ReactOS
sudo cp assets/fonts/*.ttf /usr/local/share/fonts/rosway/; sudo fc-cache -f
sudo cp data/foot.ini /usr/share/rosway/foot.ini
# programy FireDesktop są w menu i w PATH tylko w sesji FireDesktop (ustawia to rosway-session)
A=/opt/rosway/share/applications; sudo cp data/applications/*.desktop $A/
for a in foot footclient foot-server; do printf '[Desktop Entry]\nType=Application\nName=foot\nExec=foot\nNoDisplay=true\n' | sudo tee $A/$a.desktop >/dev/null; done
printf '#!/bin/sh\nT="Command Prompt"; grep -q "^language=pl$" "${XDG_CONFIG_HOME:-$HOME/.config}/rosway/shell.conf" 2>/dev/null && T="Wiersz poleceń"\nexec foot -c /usr/share/rosway/foot.ini -T "$T" -a cmd "$@"\n' | sudo tee /opt/rosway/bin/cmd >/dev/null
printf '#!/bin/sh\nexec rosway screenshot --full "$@"\n' | sudo tee /opt/rosway/bin/zrzut-ekranu >/dev/null
sudo cp data/labwc/{rc.xml,menu.xml,menu.pl.xml,environment,autostart} /opt/rosway/share/labwc/
# układ klawiatury taki jak w systemie
UK=$(localectl status 2>/dev/null | awk -F': *' '/X11 Layout/{print $2; exit}' || true)
[ -n "$UK" ] || UK=$(sed -n 's/^XKBLAYOUT="\{0,1\}\([a-z,]*\).*/\1/p' /etc/default/keyboard 2>/dev/null || true)
case "$UK" in ''|*[!a-z,]*) UK=us ;; esac
sudo sed -i "s/^XKB_DEFAULT_LAYOUT=.*/XKB_DEFAULT_LAYOUT=$UK/" /opt/rosway/share/labwc/environment
sudo install -m 755 data/session/rosway-session /opt/rosway/bin/rosway-session; sudo chmod 755 /opt/rosway/bin/{cmd,zrzut-ekranu}
sudo install -m 644 data/session/rosway.desktop /usr/share/wayland-sessions/rosway.desktop
sudo install -m 644 data/session/rosway-portals.conf /usr/share/xdg-desktop-portal/rosway-portals.conf
sudo install -m 755 mcp/rosway_mcp.py /opt/rosway/share/mcp/rosway_mcp.py
# hasło na ekranie blokady: wspólny stos PAM nazywa się różnie (Debian, Ubuntu, openSUSE: common-auth; Fedora, Arch: system-auth)
STOS=
for s in common-auth system-auth; do [ -z "$STOS" ] && { [ -e /etc/pam.d/$s ] || [ -e /usr/lib/pam.d/$s ]; } && STOS=$s; done || true
[ -n "$STOS" ] || blad "no common-auth or system-auth PAM stack was found, so the lock screen could not be unlocked."
sed "s/common-auth/$STOS/" data/pam/rosway-lock | sudo tee /etc/pam.d/rosway-lock >/dev/null; sudo chmod 644 /etc/pam.d/rosway-lock
sh tools/add-lock-keys.sh "${XDG_CONFIG_HOME:-$HOME/.config}/rosway/labwc/rc.xml" || true

# animacje okien: łatka pasuje do labwc 0.9.3 (Ubuntu 26.04); gdzie indziej działa zwykły labwc
if [ -n "$ANIM" ]; then
  V=$(/usr/bin/labwc --version | awk '{print $2; exit}')
  if [ "$RODZINA" = apt ] && [ "${V%%[-+]*}" = 0.9.3 ]; then
    krok "labwc with window animations"; sh tools/build-labwc.sh || echo "Window animations skipped (the stock labwc stays)."
  else
    sudo rm -f /opt/rosway/bin/labwc; echo "labwc $V: no window animations (the patch is only for 0.9.3)."
  fi
fi

krok "Done"
echo "Log out and choose the FireDesktop session on the login screen (GDM: gear icon, SDDM and LightDM: session list)."
echo "To remove it: ./odinstaluj.sh"
