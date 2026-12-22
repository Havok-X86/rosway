#!/bin/bash
# AtomDE installer: a ReactOS-style Wayland desktop as an additional session next to your existing desktop.
# Supported system: Ubuntu 26.04.
#   ./instaluj.sh                  install (run as a regular user)
#   ./instaluj.sh --yes            no questions
#   ./instaluj.sh --no-animations  do not build labwc with window animations
#   ./instaluj.sh --check          only show what would be installed
set -euo pipefail
export LC_ALL=C.UTF-8   # odczytujemy komunikaty apt
cd "$(dirname "$(readlink -f "$0")")"
TAK= ANIM=1 SPRAWDZ=
for a in "$@"; do case "$a" in
  --yes|--tak|-y) TAK=1 ;; --no-animations|--bez-animacji) ANIM= ;; --check|--sprawdz) SPRAWDZ=1 ;;
  -h|--help|--pomoc) sed -n '2,7p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
  *) echo "Unknown option: $a (see $0 --help)"; exit 2 ;; esac; done
blad() { echo "ERROR: $*" >&2; exit 1; }
krok() { printf '\n== %s\n' "$*"; }
[ "$(id -u)" != 0 ] || blad "run this as a regular user, without sudo (the installer asks for the password itself)."
command -v sudo >/dev/null || blad "sudo is missing. Install it and add your account to the sudo group."

# ---- system: program używa prywatnego API Qt, a animacje okien łatki na labwc 0.9.3, więc wspierane jest jedno wydanie
ID= VERSION_ID= PRETTY_NAME=; . /etc/os-release
[ "$ID $VERSION_ID" = "ubuntu 26.04" ] || blad "AtomDE supports only Ubuntu 26.04. This system is ${PRETTY_NAME:-unknown}. Nothing was changed."
PAKIETY="labwc swaybg grim wtype wlr-randr foot xwayland swayidle wlopm udisks2 brightnessctl pipewire-bin wireplumber
  xdg-user-dirs xdg-utils xdg-desktop-portal-gtk xdg-desktop-portal-wlr fontconfig dbus-user-session
  build-essential cmake ninja-build pkg-config libwayland-dev libwayland-bin wayland-protocols libpam0g-dev libxkbcommon-dev
  qt6-base-dev qt6-base-private-dev qt6-wayland qt6-wayland-dev layer-shell-qt liblayershellqtinterface-dev qt6-svg-dev
  qt6-wayland-private-dev"
# bez nich AtomDE działa, ale uboższy (motywy, tłumaczenia Qt, programy internetowe)
DODATKOWE="papirus-icon-theme libvulkan1 mesa-vulkan-drivers qt6-gtk-platformtheme qt6-image-formats-plugins qt6-translations-l10n qt6-webengine-dev gstreamer1.0-plugins-good gstreamer1.0-libav gstreamer1.0-plugins-ugly"
dostepne() { apt-cache policy "$@" | awk '/^[a-z0-9]/{p=$1; sub(/:$/,"",p)} /Candidate:/&&$2!="(none)"{print p}'; }

echo "System: ${PRETTY_NAME:-$ID}"
[ -n "$SPRAWDZ" ] || { krok "Administrator rights"; sudo true; sudo apt-get update -q; }
SA=" $(dostepne $PAKIETY $DODATKOWE | tr '\n' ' ') " || true
jest() { case "$SA" in *" $1 "*) return 0 ;; esac; return 1; }
BRAK=; for p in $PAKIETY; do jest "$p" || BRAK="$BRAK $p"; done
[ -z "$BRAK" ] || blad "these packages are not in the system repositories:$BRAK. Enable the universe repository and try again."
for p in $DODATKOWE; do ! jest "$p" || PAKIETY="$PAKIETY $p"; done
echo "Packages from the system repositories:"; echo $PAKIETY | fold -s -w 100 | sed 's/^/  /'
echo "AtomDE goes to /opt/rosway and /usr/share/rosway. Your current desktop is not changed."
[ -z "$SPRAWDZ" ] || exit 0
[ -n "$TAK" ] || { read -r -p "Install? [Y/n] " o; case "$o" in n*|N*) echo "Cancelled."; exit 0 ;; esac; }

krok "Packages"
sudo apt-get install -y -q --no-install-recommends $PAKIETY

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
# programy AtomDE są w menu i w PATH tylko w sesji AtomDE (ustawia to rosway-session)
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
sudo install -m 644 data/pam/rosway-lock /etc/pam.d/rosway-lock   # hasło na ekranie blokady
sh tools/add-lock-keys.sh "${XDG_CONFIG_HOME:-$HOME/.config}/rosway/labwc/rc.xml" || true

# animacje okien: łatka pasuje do labwc 0.9.3
if [ -n "$ANIM" ]; then
  V=$(/usr/bin/labwc --version | awk '{print $2; exit}')
  if [ "${V%%[-+]*}" = 0.9.3 ]; then
    krok "labwc with window animations"; sh tools/build-labwc.sh || echo "Window animations skipped (the stock labwc stays)."
  else
    sudo rm -f /opt/rosway/bin/labwc; echo "labwc $V: no window animations (the patch is only for 0.9.3)."
  fi
fi

krok "Done"
echo "Log out and choose the AtomDE session on the login screen (GDM: gear icon, SDDM and LightDM: session list)."
echo "To remove it: ./odinstaluj.sh"
