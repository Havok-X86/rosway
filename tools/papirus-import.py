#!/usr/bin/env python3
"""Ikony Papirus (https://github.com/PapirusDevelopmentTeam/papirus-icon-theme, GPL-3.0) pod nazwami ikon ReactOS.
   tools/papirus-import.py <repozytorium papirus-icon-theme> [assets]
Zapisuje assets/papirus/<rozmiar>/<nazwa>.png. Ikony programów bierze zainstalowany motyw Papirus (pakiet papirus-icon-theme)."""
import sys, pathlib, gi
gi.require_version('GdkPixbuf', '2.0')
from gi.repository import GdkPixbuf
MAPA = {
 'calc': 'apps/accessories-calculator', 'charmap': 'apps/accessories-character-map', 'explorer100': 'devices/computer', 'msgina109': 'apps/preferences-desktop-keyboard',
 'msgina115': 'apps/system-lock-screen', 'mspaint': 'apps/kolourpaint', 'notepad': 'apps/accessories-text-editor', 'powercfg_ac': 'apps/preferences-system-power',
 'powercfg_acdc': 'apps/preferences-system-power', 'powercfg_dc': 'devices/battery', 'shell1': 'mimetypes/application-octet-stream', 'shell11': 'devices/drive-removable-media', 'shell12': 'devices/drive-optical',
 'shell137': 'apps/preferences-system', 'shell14': 'apps/internet-web-browser', 'shell146': 'places/folder-download', 'shell151': 'mimetypes/text-x-script', 'shell152': 'mimetypes/text-x-generic',
 'shell153': 'mimetypes/application-x-executable', 'shell154': 'mimetypes/application-x-sharedlib', 'shell156': 'mimetypes/font-x-generic', 'shell16': 'devices/computer', 'shell18': 'apps/preferences-system-network',
 'shell20': 'places/folder-applications', 'shell21': 'places/folder-documents', 'shell22': 'apps/preferences-system', 'shell224': 'mimetypes/video-x-generic',
 'shell225': 'mimetypes/audio-x-generic', 'shell226': 'mimetypes/image-x-generic', 'shell23': 'apps/catfish', 'shell235': 'places/user-home', 'shell24': 'apps/help-browser', 'shell25': 'apps/gmrun',
 'shell261': 'devices/printer', 'shell271': 'apps/system-software-install', 'shell276': 'apps/preferences-system-time', 'shell278': 'apps/preferences-desktop', 'shell28': 'apps/system-shutdown',
 'shell3': 'apps/utilities-terminal', 'shell32': 'places/user-trash', 'shell33': 'places/user-trash-full', 'shell35': 'apps/cs-display', 'shell4': 'places/folder', 'shell5': 'places/folder-open',
 'shell40': 'apps/cs-panel', 'shell45': 'apps/system-log-out', 'shell46': 'apps/system-file-manager', 'shell47': 'apps/system-software-update', 'shell48': 'apps/system-lock-screen',
 'shell7': 'devices/media-floppy', 'shell8': 'devices/drive-removable-media', 'shell9': 'devices/drive-harddisk', 'shell10': 'devices/drive-harddisk', 'shimgvw': 'apps/eog', 'sndvol32': 'apps/multimedia-volume-control', 'taskmgr': 'apps/utilities-system-monitor', 'window': 'apps/preferences-system-windows', 'winmine': 'apps/gnome-mines',
}
src = pathlib.Path(sys.argv[1]) / 'Papirus'; out = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else 'assets') / 'papirus'; brak = []   # 16 px: zmniejszone 32 px, bo małe foldery i urządzenia Papirusa są jednobarwne (niewidoczne na ciemnym tle)
PULPIT = ('shell1', 'shell4', 'shell16', 'shell32', 'shell33', 'shell152', 'shell225', 'shell226', 'shell235')   # także duże ikony pulpitu
for n, p in MAPA.items():
    for px in (16, 24, 32, 48) + ((96,) if n in PULPIT else ()):
        f = next((c for s in ((32, 48) if px == 16 and not p.startswith('apps/') else (px, 64, 48, 32) if px == 96 else (px, 48, 64, 32, 24, 22, 16)) if (c := src / f'{s}x{s}' / f'{p}.svg').exists()), None)
        if not f: brak.append(f'{n}: {p}'); break
        d = out / str(px); d.mkdir(parents=True, exist_ok=True)
        GdkPixbuf.Pixbuf.new_from_file_at_scale(str(f.resolve()), px, px, True).savev(str(d / f'{n}.png'), 'png', [], [])
print('zapisano', len(MAPA) - len(brak)); print('\n'.join(brak))
