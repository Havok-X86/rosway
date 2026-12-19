#!/usr/bin/env python3
"""Ikony eksploratora w stylu Files: tools/files/*.svg (z files-community/Files, MIT) -> assets/files/<nazwa>-{b,a,c}-{16,32}.png; b: warstwa podstawowa, a: akcent, c: znak na akcencie."""
import pathlib, re, gi
gi.require_version('Rsvg', '2.0'); from gi.repository import Rsvg
R = pathlib.Path(__file__).resolve().parent; O = R.parent / 'assets/files'; O.mkdir(exist_ok=True)
for f in (R / 'files').glob('*.svg'):
    s = f.read_text(); n = re.search(r'viewBox="0 0 (\d+)', s)[1]
    for l in 'bac':
        g = re.search(rf'<g id="{l}">(.*?)</g>', s)[1]
        if g:
            for z in (16, 32): Rsvg.Handle.new_from_data(f'<svg xmlns="http://www.w3.org/2000/svg" width="{z}" height="{z}" viewBox="0 0 {n} {n}">{g}</svg>'.encode()).get_pixbuf().savev(str(O / f'{f.stem}-{l}-{z}.png'), 'png', [], [])
