#!/bin/bash
# Instalator RosWay: pulpit w stylu ReactOS na Waylandzie jako dodatkowa sesja obok istniejącego pulpitu.
# Debian 13+, Ubuntu 25.04+ i systemy na nich oparte; eksperymentalnie: Fedora, Arch Linux, openSUSE Tumbleweed.
#   ./instaluj.sh                 instalacja (uruchom jako zwykły użytkownik)
#   ./instaluj.sh --tak           bez pytań
#   ./instaluj.sh --bez-animacji  bez budowania labwc z animacjami okien
#   ./instaluj.sh --sprawdz       tylko pokaż, co zostanie zainstalowane
set -euo pipefail
export LC_ALL=C.UTF-8   # odczytujemy komunikaty menedżerów pakietów
cd "$(dirname "$(readlink -f "$0")")"
TAK= ANIM=1 SPRAWDZ=
for a in "$@"; do case "$a" in
  --tak|-y) TAK=1 ;; --bez-animacji) ANIM= ;; --sprawdz) SPRAWDZ=1 ;;
  -h|--help|--pomoc) sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
  *) echo "Nieznana opcja: $a (pomoc: $0 --pomoc)"; exit 2 ;; esac; done
blad() { echo "BŁĄD: $*" >&2; exit 1; }
krok() { printf '\n== %s\n' "$*"; }
[ "$(id -u)" != 0 ] || blad "uruchom jako zwykły użytkownik, bez sudo (instalator sam zapyta o hasło)."
command -v sudo >/dev/null || blad "brak programu sudo. Zainstaluj go i dodaj swoje konto do grupy sudo (Debian) albo wheel."
[ ! -e /run/ostree-booted ] || blad "system z obrazem tylko do odczytu (np. Fedora Silverblue, Kinoite) nie jest obsługiwany."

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
  DODATKOWE="qt6-wayland-private-dev qt6-wayland-dev-tools qt6-gtk-platformtheme qt6-image-formats-plugins qt6-translations-l10n"
  dostepne() { apt-cache policy "$@" | awk '/^[a-z0-9]/{p=$1; sub(/:$/,"",p)} /Candidate:/&&$2!="(none)"{print p}'; }
  odswiez() { sudo apt-get update -q; }
  instaluj() { sudo apt-get install -y -q --no-install-recommends "$@"; }
  wersja_qt() { apt-cache policy qt6-base-dev | awk '/Candidate/{print $2}'; } ;;
dnf)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xorg-x11-server-Xwayland swayidle wlopm udisks2 brightnessctl pipewire-utils wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    gcc-c++ cmake ninja-build pkgconf-pkg-config wayland-devel wayland-protocols-devel pam-devel libxkbcommon-devel
    qt6-qtbase-devel qt6-qtbase-private-devel qt6-qtbase-gui qt6-qtwayland qt6-qtwayland-devel layer-shell-qt-devel qt6-qtsvg"
  DODATKOWE="qt6-qtimageformats qt6-qttranslations"
  dostepne() { dnf -q repoquery --qf '%{name}\n' "$@"; }
  odswiez() { :; }
  instaluj() { sudo dnf install -y "$@"; }
  wersja_qt() { dnf -q repoquery --latest-limit=1 --qf '%{version}\n' qt6-qtbase-devel 2>/dev/null | tail -1; } ;;
pacman)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xorg-xwayland swayidle wlopm udisks2 brightnessctl pipewire wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    base-devel cmake ninja wayland wayland-protocols pam libxkbcommon qt6-base qt6-wayland layer-shell-qt qt6-svg gtk3"
  DODATKOWE="qt6-imageformats qt6-translations"
  dostepne() { pacman -Si "$@" 2>/dev/null | awk -F': *' '/^Name/{print $2}'; }
  odswiez() { :; }
  # Arch nie wspiera częściowych aktualizacji, więc nie odświeżamy samej listy pakietów
  instaluj() { sudo pacman -S --needed --noconfirm "$@" || blad "pacman nie pobrał pakietów. Najpierw zaktualizuj system: sudo pacman -Syu"; }
  wersja_qt() { pacman -Si qt6-base | awk -F': *' '/^Version/{print $2; exit}'; } ;;
zypper)
  PAKIETY="labwc swaybg grim wtype wlr-randr foot xwayland swayidle wlopm udisks2 brightnessctl pipewire-tools wireplumber
    xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig
    gcc-c++ cmake ninja pkgconf-pkg-config wayland-devel wayland-protocols-devel pam-devel libxkbcommon-devel
    qt6-base-devel qt6-base-private-devel qt6-wayland qt6-waylandclient-devel qt6-waylandclient-private-devel layer-shell-qt6-devel qt6-svg-devel"
  DODATKOWE="qt6-wayland-devel qt6-wayland-private-devel qt6-platformtheme-gtk3 qt6-imageformats qt6-translations"
  dostepne() { zypper -n -q search -x "$@" | awk -F'|' 'NF>3{gsub(/ /,"",$2); print $2}'; }
  odswiez() { sudo zypper -n refresh; }
  instaluj() { sudo zypper -n install --no-recommends "$@"; }
  wersja_qt() { zypper -n -q info qt6-base-devel 2>/dev/null | awk -F': *' '/^Version/{print $2; exit}'; } ;;
*) blad "nieobsługiwana dystrybucja: ${PRETTY_NAME:-nieznana}. Obsługiwane: Ubuntu, Debian, Fedora, Arch Linux, openSUSE Tumbleweed." ;;
esac

echo "System: ${PRETTY_NAME:-$ID}"
[ -n "$SPRAWDZ" ] || { krok "Uprawnienia administratora"; sudo true; odswiez; }
# RosWay potrzebuje Qt 6.8 i labwc; sprawdzamy to, zanim cokolwiek zmienimy w systemie
QT=$(wersja_qt || true); QT=${QT#*:}; QT=${QT%%[-+~]*}
case "$QT" in [0-9]*.[0-9]*) ;; *) blad "nie znalazłem Qt 6 w repozytoriach systemu. Włącz pełne repozytoria (Ubuntu: universe) i spróbuj ponownie." ;; esac
[ "$(printf '6.8\n%s\n' "$QT" | sort -V | head -1)" = 6.8 ] || blad "ten system ma Qt $QT, a RosWay wymaga co najmniej 6.8 (Ubuntu 25.04, Debian 13, aktualna Fedora, Arch, Tumbleweed)."
SA=" $(dostepne $PAKIETY $DODATKOWE | tr '\n' ' ') " || true
jest() { case "$SA" in *" $1 "*) return 0 ;; esac; return 1; }
BRAK=; for p in $PAKIETY; do jest "$p" || BRAK="$BRAK $p"; done
[ -z "$BRAK" ] || blad "tych pakietów nie ma w repozytoriach systemu:$BRAK"
for p in $DODATKOWE; do ! jest "$p" || PAKIETY="$PAKIETY $p"; done
echo "Qt: $QT"; echo "Pakiety z repozytoriów systemu:"; echo $PAKIETY | fold -s -w 100 | sed 's/^/  /'
echo "RosWay trafi do /opt/rosway i /usr/share/rosway. Twój obecny pulpit zostaje bez zmian."
[ -z "$SPRAWDZ" ] || exit 0
case "$RODZINA" in apt) ;; *) echo "UWAGA: wersja dla tej dystrybucji jest eksperymentalna, jeszcze nie sprawdzona. Na razie w pełni obsługiwane są Debian i Ubuntu." ;; esac
[ -n "$TAK" ] || { read -r -p "Zainstalować? [T/n] " o; case "$o" in n*|N*) echo "Przerwano."; exit 0 ;; esac; }

krok "Pakiety"
instaluj $PAKIETY

krok "Kompilacja"
B="${XDG_CACHE_HOME:-$HOME/.cache}/rosway-build"
cmake --fresh -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/opt/rosway >/dev/null
# ok. 1,5 GB pamięci na jeden proces kompilatora, żeby słabszy komputer się nie zawiesił
J=$(awk '/^MemAvailable/{print int($2/1500000)}' /proc/meminfo); N=$(nproc); [ "$J" -lt "$N" ] || J=$N; [ "$J" -ge 1 ] || J=1
cmake --build "$B" -j "$J"

krok "Instalacja"
sudo cmake --install "$B" >/dev/null
sudo mkdir -p /usr/share/{rosway,themes,icons,wayland-sessions,xdg-desktop-portal} /usr/local/share/fonts/rosway /opt/rosway/share/{applications,labwc,mcp}
sudo cp -rT assets /usr/share/rosway; sudo rm -rf /usr/share/rosway/labwc-themes /usr/share/rosway/cursors
sudo cp -r assets/labwc-themes/* /usr/share/themes/
sudo rm -rf /usr/share/icons/ReactOS; sudo cp -a assets/cursors/ReactOS /usr/share/icons/ReactOS; sudo chown -R root:root /usr/share/icons/ReactOS
sudo cp assets/fonts/*.ttf /usr/local/share/fonts/rosway/; sudo fc-cache -f
sudo cp data/foot.ini /usr/share/rosway/foot.ini
# programy RosWay są w menu i w PATH tylko w sesji RosWay (ustawia to rosway-session)
A=/opt/rosway/share/applications; sudo cp data/applications/*.desktop $A/
for a in foot footclient foot-server; do printf '[Desktop Entry]\nType=Application\nName=foot\nExec=foot\nNoDisplay=true\n' | sudo tee $A/$a.desktop >/dev/null; done
printf '#!/bin/sh\nexec foot -c /usr/share/rosway/foot.ini -a cmd "$@"\n' | sudo tee /opt/rosway/bin/cmd >/dev/null
printf '#!/bin/sh\nexec rosway screenshot --full "$@"\n' | sudo tee /opt/rosway/bin/zrzut-ekranu >/dev/null
sudo cp data/labwc/{rc.xml,menu.xml,environment,autostart} /opt/rosway/share/labwc/
# układ klawiatury taki jak w systemie
UK=$(localectl status 2>/dev/null | awk -F': *' '/X11 Layout/{print $2; exit}' || true)
[ -n "$UK" ] || UK=$(sed -n 's/^XKBLAYOUT="\{0,1\}\([a-z,]*\).*/\1/p' /etc/default/keyboard 2>/dev/null || true)
case "$UK" in ''|*[!a-z,]*) UK=pl ;; esac
sudo sed -i "s/^XKB_DEFAULT_LAYOUT=.*/XKB_DEFAULT_LAYOUT=$UK/" /opt/rosway/share/labwc/environment
sudo install -m 755 data/session/rosway-session /opt/rosway/bin/rosway-session; sudo chmod 755 /opt/rosway/bin/{cmd,zrzut-ekranu}
sudo install -m 644 data/session/rosway.desktop /usr/share/wayland-sessions/rosway.desktop
sudo install -m 644 data/session/rosway-portals.conf /usr/share/xdg-desktop-portal/rosway-portals.conf
sudo install -m 755 mcp/rosway_mcp.py /opt/rosway/share/mcp/rosway_mcp.py
# hasło na ekranie blokady: wspólny stos PAM nazywa się różnie (Debian, Ubuntu, openSUSE: common-auth; Fedora, Arch: system-auth)
STOS=
for s in common-auth system-auth; do [ -z "$STOS" ] && { [ -e /etc/pam.d/$s ] || [ -e /usr/lib/pam.d/$s ]; } && STOS=$s; done || true
[ -n "$STOS" ] || blad "nie znalazłem stosu PAM common-auth ani system-auth, więc ekranu blokady nie dałoby się odblokować."
sed "s/common-auth/$STOS/" data/pam/rosway-lock | sudo tee /etc/pam.d/rosway-lock >/dev/null; sudo chmod 644 /etc/pam.d/rosway-lock
sh tools/add-lock-keys.sh "${XDG_CONFIG_HOME:-$HOME/.config}/rosway/labwc/rc.xml" || true

# animacje okien: łatka pasuje do labwc 0.9.3 (Ubuntu 26.04); gdzie indziej działa zwykły labwc
if [ -n "$ANIM" ]; then
  V=$(/usr/bin/labwc --version | awk '{print $2; exit}')
  if [ "$RODZINA" = apt ] && [ "${V%%[-+]*}" = 0.9.3 ]; then
    krok "labwc z animacjami okien"; sh tools/build-labwc.sh || echo "Animacje okien pominięte (zostaje zwykły labwc)."
  else
    sudo rm -f /opt/rosway/bin/labwc; echo "labwc $V: bez animacji okien (łatka jest tylko dla 0.9.3)."
  fi
fi

krok "Gotowe"
echo "Wyloguj się i na ekranie logowania wybierz sesję „RosWay” (GDM: ikona koła zębatego, SDDM i LightDM: lista sesji)."
echo "Usunięcie: ./odinstaluj.sh"
