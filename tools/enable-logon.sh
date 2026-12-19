#!/bin/bash
# Włącza ekran logowania RosWay (greetd + labwc + okna z msgina ReactOS) zamiast automatycznego logowania.
# Użycie: sudo tools/enable-logon.sh [użytkownik]   (RosWay musi być już zainstalowany)
set -e; [ "$(id -u)" = 0 ] || { echo "Uruchom przez sudo."; exit 1; }
U=${1:-${SUDO_USER:-ros}}; H=$(getent passwd "$U" | cut -d: -f6); D="$(dirname "$(readlink -f "$0")")/.."
command -v greetd >/dev/null || DEBIAN_FRONTEND=noninteractive apt-get install -y -q greetd
# gnome-keyring: baza haseł „login” odblokowywana hasłem z ekranu logowania (jak w GDM); "-": brak modułu nie jest błędem
DEBIAN_FRONTEND=noninteractive apt-get install -y -q --no-install-recommends gnome-keyring libpam-gnome-keyring >/dev/null
if [ -f /etc/pam.d/greetd ] && ! grep -q pam_gnome_keyring /etc/pam.d/greetd; then
  printf '%s\n' '-auth     optional pam_gnome_keyring.so' '-session  optional pam_gnome_keyring.so auto_start' >> /etc/pam.d/greetd
fi
G=$(awk -F'"' '/^ *user *=/{print $2; exit}' /etc/greetd/config.toml 2>/dev/null); id "$G" >/dev/null 2>&1 || G=_greetd
# konfiguracja labwc ekranu logowania, z motywem okien użytkownika
L=/usr/share/rosway/logon; install -d $L; install -m 644 "$D"/data/logon/{rc.xml,menu.xml,environment} $L/
if [ -f "$H/.config/labwc/rc.xml" ]; then
  python3 - "$H/.config/labwc/rc.xml" $L/rc.xml <<'P'
import re, sys
u = open(sys.argv[1]).read(); l = open(sys.argv[2]).read()
m = re.search(r'<theme>.*?</theme>', u, re.S)
if m:
    t = re.sub(r'<titlebar>.*?</titlebar>', '<titlebar><layout>icon:close</layout><showTitle>yes</showTitle></titlebar>', m.group(0), flags=re.S)
    open(sys.argv[2], 'w').write(re.sub(r'<theme>.*?</theme>', lambda _: t, l, flags=re.S))
P
fi
# styl okien (motyw i schemat kolorów) jak u użytkownika
install -d -o "$G" -g "$G" /var/lib/rosway-logon /var/lib/rosway-logon/.config /var/lib/rosway-logon/.config/rosway
C=/var/lib/rosway-logon/.config/rosway/shell.conf; touch $C; chown "$G": $C
if [ -f "$H/.config/rosway/shell.conf" ]; then
  python3 - "$H/.config/rosway/shell.conf" $C <<'P'
import configparser, sys
u = configparser.ConfigParser(interpolation=None); u.optionxform = str; u.read(sys.argv[1])
g = configparser.ConfigParser(interpolation=None); g.optionxform = str; g.read(sys.argv[2])
if not g.has_section('General'): g.add_section('General')
for k in ('theme', 'scheme'):
    if u.has_option('General', k): g.set('General', k, u.get('General', k))
with open(sys.argv[2], 'w') as f: g.write(f, space_around_delimiters=False)
P
fi
usermod -aG video "$G"   # klawisze jasności na ekranie logowania
install -m 755 "$D"/data/logon/rosway-session /usr/local/bin/rosway-session
cat > /etc/greetd/config.toml <<E
# Ekran logowania RosWay
[terminal]
vt = 7

[default_session]
command = "env HOME=/var/lib/rosway-logon XDG_CURRENT_DESKTOP=labwc:wlroots labwc -C $L -S 'rosway logon'"
user = "$G"
E
rm -f /etc/systemd/system/getty@tty1.service.d/autologin.conf
systemctl daemon-reload; systemctl enable greetd; systemctl set-default graphical.target
echo "Gotowe: ekran logowania pojawi się przy następnym uruchomieniu (albo: sudo systemctl restart greetd)."
