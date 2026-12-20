#!/usr/bin/env python3
"""Banery z nazwą projektu zwykłym tekstem (zamiast logo ReactOS): assets/bmp/{msginareactos,shellreactos,startmenu,syssetup_header}.png.
Czcionka URW Gothic Book (pakiet fonts-urw-base35), krojem zbliżona do napisu ReactOS; w obrazkach jest tylko wyrysowany tekst."""
import math, pathlib
from PIL import Image, ImageDraw, ImageFont
B = pathlib.Path(__file__).resolve().parent.parent / 'assets/bmp'; N = 'FireDesktop'; F = '/usr/share/fonts/opentype/urw-base35/URWGothic-Book.otf'
def text(w, h, size, color, K=4):
    im = Image.new('RGBA', (w * K, h * K), color + (0,)); ImageDraw.Draw(im).text((w * K / 2, h * K / 2), N, font=ImageFont.truetype(F, size * K), fill=color + (255,), anchor='mm'); return im.resize((w, h), Image.LANCZOS)
W, H = 826, 144; a, b = (186, 202, 215), (247, 250, 252); im = Image.new('RGB', (W, H)); px = im.load()   # jasny środek jak w oryginalnym banerze
for y in range(H):
    for x in range(W):
        k = math.exp(-(((x - W / 2) / (W * .34)) ** 2 + ((y - H / 2) / (H * .5)) ** 2)); px[x, y] = tuple(round(p + (q - p) * k) for p, q in zip(a, b))
t = text(W, H, 78, (52, 74, 94)); im.paste(t, (0, 0), t)
for n in ('msginareactos', 'shellreactos'): im.save(B / f'{n}.png')
w, h = 21, 233; c0, c1 = (138, 178, 219), (91, 128, 177); im = Image.new('RGB', (w, h))
for y in range(h): im.paste(tuple(round(p + (q - p) * y / (h - 1)) for p, q in zip(c0, c1)), (0, y, w, y + 1))
t = text(110, w, 17, (255, 255, 255)).rotate(90, expand=True); im.paste(t, (0, h - 112), t); im.save(B / 'startmenu.png')
im = Image.new('RGB', (104, 49), 'white'); t = text(104, 49, 17, (52, 74, 94)); im.paste(t, (0, 0), t); im.save(B / 'syssetup_header.png')
