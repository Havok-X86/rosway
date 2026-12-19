#!/usr/bin/env python3
"""Ramki okien labwc i symbole paska dla stylu LiberNT: assets/labwc-themes/ReactOS-Earzu-{0,1}, assets/liber/*.png.
tools/liber/{earzu,libernt}-*.svg: przyciski okien z media/themes/KDE/aurorae (GPL-2.0-or-later), rw_*.svg: własne, reszta: Fluent UI System Icons (MIT)."""
import pathlib, re, gi
gi.require_version('Rsvg', '2.0'); from gi.repository import Rsvg
R = pathlib.Path(__file__).resolve().parent; A = R.parent / 'assets'
def render(svg, w, h, box, out):
    svg = re.sub(r'<svg [^>]*>', f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{box[0]} {box[1]} {box[2]} {box[3]}">', svg, count=1)
    Rsvg.Handle.new_from_data(svg.encode()).get_pixbuf().savev(str(out), 'png', [], [])
SCH = [dict(src='earzu', act='#f4f8fe', ina='#f4f8fe', brd='#c9d0da', menu='#eef5fe', txt='#171819', sel='#e1e8f1', mbrd='#d3dae4', prim='#0071e0', lab='#171819', ilab='#818488'),
       dict(src='libernt', act='#202020', ina='#202020', brd='#3d3d3d', menu='#1e1e20', txt='#ffffff', sel='#2b2b2d', mbrd='#3d3d3f', prim='#4cc2ff', lab='#ffffff', ilab='#9a9a9a')]
for i, s in enumerate(SCH):
    t = A / f'labwc-themes/ReactOS-Earzu-{i}/labwc'; t.mkdir(parents=True, exist_ok=True)
    (t / 'themerc').write_text(f"""border.width: 1
window.titlebar.padding.height: 6
window.titlebar.padding.width: 6
window.button.width: 40
window.button.height: 28
window.button.spacing: 2
window.button.hover.bg.corner-radius: 4
window.label.text.justify: left
menu.items.bg.color: {s['menu']}
menu.items.text.color: {s['txt']}
menu.items.active.bg.color: {s['sel']}
menu.items.active.text.color: {s['txt']}
menu.border.width: 1
menu.border.color: {s['mbrd']}
osd.bg.color: {s['menu']}
osd.border.color: {s['mbrd']}
osd.border.width: 1
osd.label.text.color: {s['txt']}
snapping.overlay.region.bg.color: {s['prim']}40
snapping.overlay.edge.bg.color: {s['prim']}40
window.active.title.bg.color: {s['act']}
window.active.border.color: {s['brd']}
window.active.label.text.color: {s['lab']}
window.inactive.title.bg.color: {s['ina']}
window.inactive.border.color: {s['brd']}
window.inactive.label.text.color: {s['ilab']}
""")
    for src, k in (('close', 'close'), ('minimize', 'iconify'), ('maximize', 'max'), ('restore', 'max_toggled')):
        svg = (R / 'liber' / f"{s['src']}-{src}.svg").read_text()
        for el, name in (('active', f'{k}-active'), ('inactive', f'{k}-inactive'), ('hover', f'{k}_hover-active'), ('hover-inactive', f'{k}_hover-inactive')):
            m = re.search(rf'<g id="{el}-center"><rect x="([\d.]+)" y="([\d.]+)" width="40" height="28"', svg); render(svg, 40, 28, (float(m[1]), float(m[2]), 40, 28), t / f'{name}.png')
O = A / 'liber'; O.mkdir(exist_ok=True)
for f in (R / 'liber').glob('*.svg'):
    if f.name.startswith(('earzu-', 'libernt-')): continue
    svg = f.read_text(); n = float(re.search(r'viewBox="0 0 ([\d.]+)', svg)[1]); svg = re.sub(r'fill="(?!none)[^"]*"', 'fill="#ffffff"', svg)
    for z in (16, 32): render(svg, z, z, (0, 0, n, n), O / f"{re.sub('_(16|20)$', '', f.stem)}-{z}.png")
