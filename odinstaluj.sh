#!/bin/bash
# Usuwa RosWay. Pakiety systemowe zostają, bo mogą ich używać inne programy.
#   ./odinstaluj.sh               usuwa program, zostawia ustawienia w ~/.config/rosway
#   ./odinstaluj.sh --ustawienia  usuwa także ustawienia bieżącego użytkownika
set -euo pipefail
[ "$(id -u)" != 0 ] || { echo "Uruchom jako zwykły użytkownik."; exit 1; }
[ "${XDG_SESSION_DESKTOP:-}" != rosway ] || { echo "Najpierw wyloguj się z RosWay i zaloguj do innego pulpitu."; exit 1; }
! dpkg -s rosway >/dev/null 2>&1 || { echo "RosWay jest zainstalowany z paczki. Usuń go poleceniem: sudo apt remove rosway"; exit 1; }
read -r -p "Usunąć RosWay z tego komputera? [t/N] " o; case "$o" in t*|T*) ;; *) echo "Przerwano."; exit 0 ;; esac
sudo rm -rf /opt/rosway /usr/share/rosway /usr/share/icons/ReactOS /usr/local/share/fonts/rosway
sudo rm -rf /usr/share/themes/ReactOS-Klasyczny-0 /usr/share/themes/ReactOS-Klasyczny-1 /usr/share/themes/ReactOS-Klasyczny-10 /usr/share/themes/ReactOS-Klasyczny-11 /usr/share/themes/ReactOS-Klasyczny-12 /usr/share/themes/ReactOS-Klasyczny-13 /usr/share/themes/ReactOS-Klasyczny-14 /usr/share/themes/ReactOS-Klasyczny-15 /usr/share/themes/ReactOS-Klasyczny-16 /usr/share/themes/ReactOS-Klasyczny-17 /usr/share/themes/ReactOS-Klasyczny-18 /usr/share/themes/ReactOS-Klasyczny-19 /usr/share/themes/ReactOS-Klasyczny-2 /usr/share/themes/ReactOS-Klasyczny-20 /usr/share/themes/ReactOS-Klasyczny-21 /usr/share/themes/ReactOS-Klasyczny-22 /usr/share/themes/ReactOS-Klasyczny-3 /usr/share/themes/ReactOS-Klasyczny-4 /usr/share/themes/ReactOS-Klasyczny-5 /usr/share/themes/ReactOS-Klasyczny-6 /usr/share/themes/ReactOS-Klasyczny-7 /usr/share/themes/ReactOS-Klasyczny-8 /usr/share/themes/ReactOS-Klasyczny-9 /usr/share/themes/ReactOS-Lautus /usr/share/themes/ReactOS-Lunar /usr/share/themes/ReactOS-Mizu 
sudo rm -f /usr/share/wayland-sessions/rosway.desktop /usr/share/xdg-desktop-portal/rosway-portals.conf /etc/pam.d/rosway-lock
sudo fc-cache -f
if [ "${1:-}" = --ustawienia ]; then rm -rf "$HOME/.config/rosway" "$HOME/.cache/rosway-build" "$HOME/.cache/rosway-labwc"; fi
echo "RosWay został usunięty."
