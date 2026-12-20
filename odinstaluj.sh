#!/bin/bash
# Removes FireDesktop. System packages stay, because other programs may use them.
#   ./odinstaluj.sh             removes the program, keeps the settings in ~/.config/rosway
#   ./odinstaluj.sh --settings  also removes the current user's settings
set -euo pipefail
[ "$(id -u)" != 0 ] || { echo "Run this as a regular user."; exit 1; }
[ "${XDG_SESSION_DESKTOP:-}" != rosway ] || { echo "Log out of FireDesktop and log in to another desktop first."; exit 1; }
! dpkg -s rosway >/dev/null 2>&1 || { echo "FireDesktop was installed from a package. Remove it with: sudo apt remove rosway"; exit 1; }
read -r -p "Remove FireDesktop from this computer? [y/N] " o; case "$o" in y*|Y*) ;; *) echo "Cancelled."; exit 0 ;; esac
sudo rm -rf /opt/rosway /usr/share/rosway /usr/share/icons/ReactOS /usr/local/share/fonts/rosway
sudo rm -rf /usr/share/themes/ReactOS-*
sudo rm -f /usr/share/wayland-sessions/rosway.desktop /usr/share/xdg-desktop-portal/rosway-portals.conf /etc/pam.d/rosway-lock
sudo fc-cache -f
if [ "${1:-}" = --settings ] || [ "${1:-}" = --ustawienia ]; then rm -rf "$HOME/.config/rosway" "$HOME/.cache/rosway-build" "$HOME/.cache/rosway-labwc"; fi
echo "FireDesktop has been removed."
