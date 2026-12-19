#!/usr/bin/env python3
"""Ramki okien labwc dla motywu Materia (kolory z materia-theme, GPL-2.0): assets/labwc-themes/ReactOS-Materia-{0,1}."""
import pathlib, sys
from PIL import Image, ImageDraw
out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else 'assets') / 'labwc-themes'; K = 8; N = 26
SCH = [dict(act='#424242', ina='#303030', menu='#ffffff', txt='#202020', sel='#ebebeb', brd='#dcdcdc', prim='#1967d2', lab='#ffffff', ilab='#b0b0b0'),
       dict(act='#272727', ina='#1e1e1e', menu='#2e2e2e', txt='#e0e0e0', sel='#3f3f3f', brd='#4f4f4f', prim='#8ab4f8', lab='#e0e0e0', ilab='#9a9a9a')]
def btn(kind, hover, active):
    im = Image.new('RGBA', (N * K, N * K)); d = ImageDraw.Draw(im); c = (255, 255, 255, 255 if active else 150); P = lambda *a: [x * K for x in a]
    if hover: d.ellipse(P(1, 1, 25, 25), fill=(255, 255, 255, 36))
    w = int(1.7 * K)
    if kind == 'close': d.line(P(8.5, 8.5, 17.5, 17.5), fill=c, width=w); d.line(P(17.5, 8.5, 8.5, 17.5), fill=c, width=w)
    if kind == 'iconify': d.rectangle(P(8, 16, 18, 17.7), fill=c)
    if kind == 'max': d.rectangle(P(8, 8, 18, 18), outline=c, width=w)
    if kind == 'max_toggled': d.rectangle(P(8, 10.5, 15.5, 18), outline=c, width=w); d.line(P(10.5, 8.8, 17.2, 8.8, 17.2, 15.5), fill=c, width=w)
    return im.resize((N, N), Image.LANCZOS)
for i, s in enumerate(SCH):
    t = out / f'ReactOS-Materia-{i}' / 'labwc'; t.mkdir(parents=True, exist_ok=True)
    (t / 'themerc').write_text(f"""border.width: 1
window.titlebar.padding.height: 3
window.titlebar.padding.width: 5
window.button.width: {N}
window.button.height: {N}
window.button.spacing: 2
window.button.hover.bg.corner-radius: 13
window.label.text.justify: center
menu.items.bg.color: {s['menu']}
menu.items.text.color: {s['txt']}
menu.items.active.bg.color: {s['sel']}
menu.items.active.text.color: {s['txt']}
menu.border.width: 1
menu.border.color: {s['brd']}
osd.bg.color: {s['menu']}
osd.border.color: {s['brd']}
osd.border.width: 1
osd.label.text.color: {s['txt']}
snapping.overlay.region.bg.color: {s['prim']}40
snapping.overlay.edge.bg.color: {s['prim']}40
window.active.title.bg.color: {s['act']}
window.active.border.color: {s['act']}
window.active.label.text.color: {s['lab']}
window.inactive.title.bg.color: {s['ina']}
window.inactive.border.color: {s['ina']}
window.inactive.label.text.color: {s['ilab']}
""")
    for k in ('close', 'iconify', 'max', 'max_toggled'):
        for h in (False, True):
            for a in (True, False): btn(k, h, a).save(t / f"{k}{'_hover' if h else ''}-{'active' if a else 'inactive'}.png")
