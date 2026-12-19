#!/usr/bin/env python3
"""Wyciąga z drzewa źródeł ReactOS zasoby potrzebne powłoce Wayland.
Użycie: extract.py <źródła reactos> <katalog wyjściowy>"""
import sys, re, json, shutil, struct, io
from pathlib import Path
from PIL import Image, ImageDraw

src, out = Path(sys.argv[1]), Path(sys.argv[2])
APPS = src / 'base/applications'

# ---------------------------------------------------------------- pliki .rc
TOK = re.compile(r'''\s+|//[^\n]*|/\*.*?\*/|^[ \t]*\#[^\n]*$|(L?"(?:[^"\\]|\\.|"")*")|([A-Za-z_][\w.]*)|(-?0x[0-9A-Fa-f]+|-?\d+)L?|(.)''', re.S | re.M)
ESC = {'t': '\t', 'n': '\n', 'r': '', '0': '', '\\': '\\', '"': '"', 'a': '\a'}

def tokens(text):
    r = []
    for m in TOK.finditer(text):
        s, i, n, p = m.groups()
        if s is not None:
            s = s[s.index('"') + 1:-1].replace('""', '"')
            r.append(('s', re.sub(r'\\(.)', lambda k: ESC.get(k[1], k[1]), s)))
        elif i: r.append(('i', i))
        elif n: r.append(('n', int(n, 0)))
        elif p: r.append(('p', p))
    return r

SHORT = {'LTEXT': 'static', 'CTEXT': 'static', 'RTEXT': 'static', 'ICON': 'icon', 'GROUPBOX': 'group',
         'PUSHBUTTON': 'button', 'DEFPUSHBUTTON': 'button', 'AUTOCHECKBOX': 'check', 'CHECKBOX': 'check',
         'AUTORADIOBUTTON': 'radio', 'RADIOBUTTON': 'radio', 'EDITTEXT': 'edit', 'COMBOBOX': 'combo',
         'LISTBOX': 'list', 'CONTROL': 'control', 'SCROLLBAR': 'scroll', 'AUTO3STATE': 'check', 'STATE3': 'check'}
NOTITLE = {'EDITTEXT', 'COMBOBOX', 'LISTBOX', 'SCROLLBAR'}

class Rc:
    def __init__(self, text):
        self.t, self.i = tokens(text), 0
        self.menus, self.dialogs, self.strings = {}, {}, {}
        self.parse()
    def peek(self, k=0): return self.t[self.i + k] if self.i + k < len(self.t) else ('e', '')
    def next(self): self.i += 1; return self.t[self.i - 1]
    def begin(self, k=0): return self.peek(k) in (('i', 'BEGIN'), ('p', '{'))
    def end(self): return self.peek() in (('i', 'END'), ('p', '}'), ('e', ''))
    def comma(self):
        if self.peek() == ('p', ','): self.next(); return True
        return False
    def expr(self):
        """wyrażenie aż do przecinka lub początku kolejnej instrukcji; zwraca listę słów"""
        w, want = [], True
        while not self.end() and self.peek() != ('p', ','):
            k, v = self.peek()
            if k == 'p' and v in '|+-&~()': want = True; self.next(); w.append(v) if v in '+-' else None; continue
            if (k, v) == ('i', 'NOT'): self.next(); w.append('NOT'); want = True; continue
            if not want: break
            self.next(); w.append(v); want = False
        return w
    def val(self):
        w = self.expr(); r, sg = 0, 1
        if len(w) == 1: return w[0]
        for x in w:
            if x == '-': sg = -1
            elif x == '+': sg = 1
            elif isinstance(x, int): r += sg * x
            else: return x
        return r
    def args(self):
        a = []
        while self.comma(): a.append(self.expr())
        return a
    def parse(self):
        while self.i < len(self.t):
            k, v = self.peek(); k2, v2 = self.peek(1)
            if v == 'STRINGTABLE': self.next(); self.stringtable()
            elif k in 'in' and v2 in ('MENU', 'MENUEX') and k2 == 'i':
                self.i += 2
                while not self.begin() and self.peek()[0] != 'e': self.next()
                self.next(); self.menus[str(v)] = self.menu(v2 == 'MENUEX')
            elif k in 'in' and v2 in ('DIALOG', 'DIALOGEX') and k2 == 'i':
                self.i += 2; self.dialogs[str(v)] = self.dialog()
            else: self.next()
    def stringtable(self):
        while not self.begin():
            if self.peek()[0] == 'e': return
            self.next()
        self.next()
        while not self.end():
            key = self.next()[1]; self.comma(); s = ''
            while self.peek()[0] == 's': s += self.next()[1]
            self.strings[str(key)] = s
        self.next()
    def menu(self, ex):
        items = []
        while not self.end():
            kind = self.next()[1]
            if kind == 'MENUITEM' and self.peek() == ('i', 'SEPARATOR'):
                self.next(); items.append({'sep': True}); continue
            if kind not in ('MENUITEM', 'POPUP'): continue
            text = self.next()[1] if self.peek()[0] == 's' else ''
            a = self.args(); flat = [str(x) for y in a for x in y]
            if 'MFT_SEPARATOR' in flat: items.append({'sep': True}); continue
            it = {'text': text}
            if a and a[0] and kind == 'MENUITEM' or (ex and a and a[0]): it['id'] = str(a[0][0])
            if 'CHECKED' in flat: it['checked'] = True
            if 'GRAYED' in flat: it['grayed'] = True
            if kind == 'POPUP':
                if self.begin(): self.next(); it['items'] = self.menu(ex)
            items.append(it)
        self.next(); return items
    def dialog(self):
        d = {'ctl': []}
        while self.peek()[0] == 'i' and self.peek()[1] in ('DISCARDABLE', 'MOVEABLE', 'PURE', 'LOADONCALL'): self.next()
        r = [self.val()]
        while self.comma(): r.append(self.val())
        d['size'] = r[2:4]
        while not self.begin():
            k, v = self.next()
            if k == 'e': return d
            if v == 'CAPTION': d['caption'] = self.next()[1]
            elif v == 'MENU': d['menu'] = str(self.next()[1])
            elif v == 'FONT': d['font'] = self.next()[1]
        self.next()
        while not self.end():
            k, kind = self.next()
            if kind not in SHORT: continue
            c = {'cls': SHORT[kind]}
            if kind not in NOTITLE: c['text'] = str(self.next()[1]); self.comma()
            c['id'] = str(self.val()); self.comma()
            if kind == 'CONTROL':
                cls = str(self.next()[1]).lower(); self.comma(); st = [str(x) for x in self.expr()]; self.comma()
            else: st = []
            c['rect'] = [self.val() for _ in range(4) if (self.comma() or True)]
            st += [str(x) for y in self.args() for x in y]
            if kind == 'CONTROL':
                c['cls'] = {'static': 'static', 'edit': 'edit', 'combobox': 'combo', 'listbox': 'list',
                            'syslistview32': 'listview', 'systreeview32': 'tree', 'msctls_updown32': 'updown',
                            'systabcontrol32': 'tab', 'msctls_trackbar32': 'slider', 'msctls_progress32': 'progress'}.get(cls, cls)
                if cls == 'button':
                    s = ' '.join(st)
                    c['cls'] = 'radio' if 'RADIO' in s else 'check' if 'CHECK' in s or '3STATE' in s else 'group' if 'GROUP' in s else 'button'
            vis = [i for i, x in enumerate(st) if x == 'WS_VISIBLE']
            if vis and vis[-1] > 0 and st[vis[-1] - 1] == 'NOT': c['hidden'] = True
            if 'WS_DISABLED' in st: c['disabled'] = True
            if kind == 'DEFPUSHBUTTON': c['def'] = True
            if kind == 'CTEXT' or 'SS_CENTER' in st: c['align'] = 'c'
            if kind == 'RTEXT' or 'SS_RIGHT' in st: c['align'] = 'r'
            if 'ES_MULTILINE' in st: c['multi'] = True
            if 'CBS_DROPDOWNLIST' in st: c['fixed'] = True
            if any(x in st for x in ('WS_EX_CLIENTEDGE', 'SS_SUNKEN')): c['sunken'] = True
            if 'SS_ETCHEDHORZ' in st: c['cls'] = 'line'
            d['ctl'].append(c)
        self.next(); return d

def read(p):
    b = p.read_bytes()
    if b[:2] == b'\xff\xfe': return b.decode('utf-16')
    return b.decode('utf-8-sig', 'replace')

def module(name, d):
    pl, en = (Rc(read(d / 'lang' / f)) for f in ('pl-PL.rc', 'en-US.rc'))
    # puste lub brakujące polskie wpisy uzupełnia wersja angielska
    strings = {**en.strings, **{k: v for k, v in pl.strings.items() if v}}
    data = {'strings': strings, 'menus': {**en.menus, **pl.menus}, 'dialogs': {**en.dialogs, **pl.dialogs}}
    (out / 'rc/en').mkdir(parents=True, exist_ok=True)   # wersja angielska: oryginalne en-US z ReactOS
    (out / 'rc/en' / f'{name}.json').write_text(json.dumps({'strings': en.strings, 'menus': en.menus, 'dialogs': en.dialogs}, ensure_ascii=False, indent=1))
    (out / 'rc' / f'{name}.json').write_text(json.dumps(data, ensure_ascii=False, indent=1))
    print(f'  {name}: {len(strings)} tekstów, {len(data["menus"])} menu, {len(data["dialogs"])} okien')

print('Teksty, menu i okna:')
for n, d in {'explorer': 'base/shell/explorer', 'shell32': 'dll/win32/shell32', 'browseui': 'dll/win32/browseui',
             'calc': 'base/applications/calc', 'notepad': 'base/applications/notepad', 'mspaint': 'base/applications/mspaint',
             'taskmgr': 'base/applications/taskmgr', 'winmine': 'base/applications/games/winmine',
             'charmap': 'base/applications/charmap', 'desk': 'dll/cpl/desk', 'sndvol32': 'base/applications/sndvol32',
             'msgina': 'dll/win32/msgina', 'winlogon': 'base/system/winlogon', 'powercfg': 'dll/cpl/powercfg', 'shimgvw': 'dll/win32/shimgvw', 'syssetup': 'dll/win32/syssetup'}.items():
    module(n, src / d)

# ------------------------------------------------------------------- ikony
def frames(p):
    """wszystkie obrazy z pliku .ico; dla każdego rozmiaru ten o największej głębi"""
    b = p.read_bytes(); n = struct.unpack_from('<H', b, 4)[0]; best = {}
    for i in range(n):
        w, h, _, _, _, bpp, sz, off = struct.unpack_from('<BBBBHHII', b, 6 + 16 * i)
        w = w or 256; data = b[off:off + sz]
        if data[:4] != b'\x89PNG': bpp = struct.unpack_from('<H', data, 14)[0]
        else: bpp = 32
        if w not in best or bpp > best[w][0]:
            one = b'\0\0\1\0\1\0' + struct.pack('<BBBBHHII', w % 256, (h or 256) % 256, 0, 0, 1, bpp, sz, 22) + data
            best[w] = (bpp, one)
    top = max(v[0] for v in best.values())
    r = {}
    for w, (bpp, one) in best.items():
        if bpp < top and bpp < 24: continue
        try: r[w] = Image.open(io.BytesIO(one)).convert('RGBA')
        except Exception: pass
    return r

def icon(p, name):
    fr = frames(p)
    for size in (16, 24, 32, 48):
        src_w = min((w for w in fr if w >= size), default=max(fr))
        im = fr[src_w]
        if im.width != size: im = im.resize((size, size), Image.LANCZOS)
        d = out / 'icons' / f'{size}'; d.mkdir(parents=True, exist_ok=True); im.save(d / f'{name}.png')

n = 0
for p in (src / 'dll/win32/shell32/res/icons').glob('*.ico'): icon(p, f'shell{p.stem}'); n += 1
for p in (src / 'base/shell/explorer/res/ico').glob('*.ico'): icon(p, f'explorer{p.stem}'); n += 1
icon(src / 'dll/win32/msgina/resources/109.ico', 'msgina109'); n += 1   # klawiatura z okna powitalnego
icon(src / 'dll/win32/msgina/resources/115.ico', 'msgina115'); n += 1   # kłódka: komputer zablokowany
for i in range(1, 6): icon(src / f'dll/win32/syssetup/resources/{i}.ico', f'syssetup_{i}'); n += 1   # kreator
icon(src / 'dll/win32/shimgvw/res/main.ico', 'shimgvw'); n += 1
for f in ('left', 'right'): icon(APPS / f'sndvol32/resources/speaker_{f}.ico', f'sndvol32_{f}'); n += 1   # balans w mikserze
for f in ('ac', 'dc', 'acdc', 'screen'): icon(src / f'dll/cpl/powercfg/resources/{f}.ico', f'powercfg_{f}'); n += 1   # Opcje zasilania
for name, p in {'calc': 'calc/res/calc', 'notepad': 'notepad/res/notepad', 'mspaint': 'mspaint/img/paint', 'taskmgr': 'taskmgr/res/taskmgr',
                'winmine': 'games/winmine/rc/winemine', 'charmap': 'charmap/res/charmap', 'sndvol32': 'sndvol32/resources/sndvol32',
                'solitaire': 'games/solitaire/solitaire', 'wordpad': 'wordpad/res/wordpad', 'window': 'taskmgr/res/window'}.items():
    icon(APPS / f'{p}.ico', name); n += 1
print(f'Ikony: {n}')

# ---------------------------------------------------------------- mapy bitowe
def keyed(p, dst, key=(255, 0, 255)):
    im = Image.open(p).convert('RGBA')
    if key: im.putdata([(0, 0, 0, 0) if px[:3] == key else px for px in im.getdata()])
    dst.parent.mkdir(parents=True, exist_ok=True); im.save(dst)

B = out / 'bmp'
for f in ('faces', 'leds', 'mines'): keyed(APPS / f'games/winmine/rc/{f}.bmp', B / f'{f}.png', None)
keyed(APPS / 'mspaint/img/iconbar.bmp', B / 'iconbar.png')
keyed(src / 'base/shell/explorer/res/bmp/158.bmp', B / 'startmenu.png', None)
keyed(src / 'base/shell/explorer/res/bmp/143.bmp', B / 'start.png')
im = Image.open(B / 'start.png')     # czarne tło wokół znaku usuwamy od krawędzi, wnętrze zostaje
for x in range(im.width):
    for y in range(im.height):
        if (x in (0, im.width - 1) or y in (0, im.height - 1)) and im.getpixel((x, y)) == (0, 0, 0, 255): ImageDraw.floodfill(im, (x, y), (0, 0, 0, 0))
im.save(B / 'start.png')
keyed(src / 'dll/cpl/desk/resources/monitor.bmp', B / 'monitor.png')
for p in sorted((src / 'dll/win32/shell32/res/bitmaps').glob('*.bmp')): keyed(p, B / f'shell{p.stem}.png')
for f in ('header', 'watermark', 'thmclassic', 'thmlautus', 'thmlunar', 'thmmizu'): keyed(src / f'dll/win32/syssetup/resources/{f}.bmp', B / f'syssetup_{f}.png', None)
for p in (src / 'dll/win32/shimgvw/res').glob('*.bmp'): keyed(p, B / f'shimgvw_{p.stem}.png', (255, 255, 255))   # przeglądarka obrazów
for p in (src / 'base/shell/explorer/res/bmp').glob('1[45]*.bmp'): keyed(p, B / f'explorer{p.stem}.png', None)
for f in ('reactos', 'line'): keyed(src / f'dll/win32/msgina/resources/{f}.bmp', B / f'msgina{f}.png', None)   # ekran logowania

# ------------------------------------------------------------------- motywy
def theme(name, ms, ini, bmpdir):
    d = out / 'themes' / name; d.mkdir(parents=True, exist_ok=True)
    text = re.sub(r'(?m)^\s*;.*$', '', read(ini)).replace('\r', '')
    (d / 'theme.ini').write_text(text)
    sec, cur = {}, None
    for l in text.splitlines():
        l = l.strip()
        if l.startswith('['): cur = sec.setdefault(l.strip('[]').lower(), {})
        elif '=' in l and cur is not None: k, v = l.split('=', 1); cur.setdefault(k.strip().lower(), v.strip())
    keys = {}
    for s in sec.values():
        if s.get('transparent', '').lower() == 'true' or 'transparentcolor' in s:
            c = tuple(map(int, s['transparentcolor'].split()[:3])) if 'transparentcolor' in s else (255, 0, 255)
            for k, v in s.items():
                if k.startswith('imagefile'): keys[v.replace('\\', '_').upper()] = c
    files = {p.name.upper(): p for p in bmpdir.glob('*') if p.suffix.lower() == '.bmp'}
    for nm, p in files.items():
        try: im = Image.open(p)
        except Exception: continue
        alpha = False
        b = p.read_bytes()
        if struct.unpack_from('<H', b, 28)[0] == 32:
            o = struct.unpack_from('<I', b, 10)[0]; w, h = im.size
            raw = Image.frombytes('RGBA', (w, abs(h)), b[o:o + 4 * w * h], 'raw', 'BGRA', 0, -1 if struct.unpack_from('<i', b, 22)[0] > 0 else 1)
            lo, hi = raw.getchannel('A').getextrema()
            if hi: # kanał alfa z premultiplikacją
                im = Image.merge('RGBa', raw.split()).convert('RGBA'); alpha = True
        im = im.convert('RGBA')
        if not alpha:
            ks = {(255, 0, 255), keys.get(nm, (255, 0, 255))}
            im.putdata([(0, 0, 0, 0) if px[:3] in ks else px for px in im.getdata()])
        im.save(d / (nm[:-4] + '.png'))
    labwc(name, d, sec)

def labwc(name, d, sec):
    """dekoracje okien labwc wygenerowane z klas Window.* motywu"""
    t = out / 'labwc-themes' / f'ReactOS-{name}' / 'labwc'; t.mkdir(parents=True, exist_ok=True)
    def img(cls, key='imagefile'):
        s = sec.get(cls, {}); v = s.get(key) or s.get('imagefile1') or s.get('imagefile')
        if not v: return None, 1
        p = d / (v.replace('\\', '_').upper().rsplit('.', 1)[0] + '.png')
        return (Image.open(p).convert('RGBA') if p.exists() else None), int(s.get('imagecount', 1))
    def part(cls, i, key='imagefile'):
        im, n = img(cls, key)
        if im is None: return None
        h = im.height // n; return im.crop((0, h * i, im.width, h * (i + 1)))
    hx = lambda c: '#%02x%02x%02x' % tuple(c[:3])
    def rgb(s, default): return hx(tuple(map(int, s.split()[:3]))) if s else default
    cap = [part('window.caption', i) for i in (0, 1)]
    fr = [part('window.frameleft', i) for i in (0, 1)]
    title = [hx(c.getpixel((c.width // 2, c.height // 2))) for c in cap]
    border = [hx(c.getpixel((0, c.height // 2))) for c in fr]
    sm = sec.get('sysmetrics', {}); H = 26
    tc = [rgb(sec.get(f'window.caption({s})', {}).get('textcolor') or sm.get(k), d0) for s, k, d0 in
          (('active', 'captiontext', '#000000'), ('inactive', 'inactivecaptiontext', '#808080'))]
    lines = [f'border.width: 1', 'window.titlebar.padding.height: 0', 'window.titlebar.padding.width: 1', f'window.button.width: {H}', f'window.button.height: {H}',
             'window.button.spacing: 0', 'window.button.hover.bg.corner-radius: 0', 'window.label.text.justify: left',
             'menu.items.bg.color: #ffffff', 'menu.items.text.color: #000000', 'menu.items.active.bg.color: #dcdcdc',
             'menu.items.active.text.color: #000000', 'menu.border.width: 1', 'menu.border.color: #a2a2a2',
             'osd.bg.color: #ffffff', 'osd.border.color: #0066d6', 'osd.border.width: 1', 'osd.label.text.color: #000000',
             'snapping.overlay.region.bg.color: #0066d640', 'snapping.overlay.edge.bg.color: #0066d640']
    for i, s in enumerate(('active', 'inactive')):
        lines += [f'window.{s}.title.bg.color: {title[i]}', f'window.{s}.border.color: {border[i]}', f'window.{s}.label.text.color: {tc[i]}']
    (t / 'themerc').write_text('\n'.join(lines) + '\n')
    for cls, fn in (('close', 'close'), ('min', 'iconify'), ('max', 'max'), ('restore', 'max_toggled')):
        c = f'window.{cls}button'
        for a, off in (('active', 0), ('inactive', 4)):
            for hover in (0, 1):
                n = img(c, 'imagefile1')[1]; im = part(c, min(off + hover, n - 1), 'imagefile1')
                if im is None: continue
                cell = Image.new('RGBA', (H, H), im.getpixel((1, 1)) if im.width < H or hover else (0, 0, 0, 0))
                cell.alpha_composite(im.crop((0, 0, min(im.width, H), min(im.height, H))) if im.width <= H else im.crop(((im.width - H) // 2, 0, (im.width - H) // 2 + H, im.height)),
                                     (max(0, (H - im.width) // 2), (H - im.height) // 2))
                cell.save(t / f'{fn}{"_hover" if hover else ""}-{a}.png')

T = src / 'media/themes'
for name, ms, ini, bmps in (('Mizu', 'Mizu/mizu.msstyles', 'textfiles/NormalNormal.INI', 'bitmaps'),
                            ('Lautus', 'Lautus/lautus.msstyles', 'textfiles/NormalNormal.INI', 'bitmaps'),
                            ('Lunar', 'Lunar/lunar.msstyles', 'textfiles/NormalReactOS.INI', 'bitmaps')):
    theme(name, T / ms, T / ms / ini, T / ms / bmps); print('Motyw:', name)

# --------------------------------------------- styl klasyczny (schematy z rejestru)
def classic():
    text = read(src / 'boot/bootdata/hivedef.inf'); names = {}; sch = {}
    for sec in ('Strings', 'Strings.0415'):     # angielskie, a jeśli są – polskie
        if m := re.search(r'(?ms)^\[' + re.escape(sec) + r'\](.*?)(?=^\[|\Z)', text): names.update(re.findall(r'(?m)^DESKTOP_SCHEME_(\d+)\s*=\s*"([^"]*)"', m[1]))
    for n, i, v in re.findall(r'New Schemes\\(\d+)\\Sizes\\0","Color #(\d+)",0x00010001,0x([0-9a-fA-F]+)', text):
        v = int(v, 16); sch.setdefault(int(n), {})[int(i)] = '#%02x%02x%02x' % (v & 255, v >> 8 & 255, v >> 16 & 255)   # COLORREF = BGR
    data = [{'name': names.get(str(n), str(n)), 'colors': [c[i] for i in range(31)]} for n, c in sorted(sch.items())]
    (out / 'classic.json').write_text(json.dumps(data, ensure_ascii=False, indent=1))
    for n, s in enumerate(data): classic_frame(n, s['colors'])
    return len(data)

def classic_frame(n, c):
    t = out / 'labwc-themes' / f'ReactOS-Klasyczny-{n}' / 'labwc'; t.mkdir(parents=True, exist_ok=True)
    (t / 'themerc').write_text('\n'.join([
        'border.width: 3', 'window.titlebar.padding.height: 0', 'window.titlebar.padding.width: 1', 'window.button.width: 18', 'window.button.height: 18', 'window.button.spacing: 0',
        'window.button.hover.bg.corner-radius: 0', 'window.label.text.justify: left',
        f'menu.items.bg.color: {c[4]}', f'menu.items.text.color: {c[7]}', f'menu.items.active.bg.color: {c[13]}', f'menu.items.active.text.color: {c[14]}', 'menu.border.width: 1', f'menu.border.color: {c[21]}',
        f'osd.bg.color: {c[15]}', f'osd.border.color: {c[21]}', 'osd.border.width: 1', f'osd.label.text.color: {c[18]}', f'snapping.overlay.region.bg.color: {c[13]}40', f'snapping.overlay.edge.bg.color: {c[13]}40',
        f'window.active.title.bg.color: {c[2]}', 'window.active.title.bg: Gradient Horizontal', f'window.active.title.bg.colorTo: {c[27]}', f'window.active.border.color: {c[10]}', f'window.active.label.text.color: {c[9]}',
        f'window.inactive.title.bg.color: {c[3]}', 'window.inactive.title.bg: Gradient Horizontal', f'window.inactive.title.bg.colorTo: {c[28]}', f'window.inactive.border.color: {c[11]}', f'window.inactive.label.text.color: {c[19]}']) + '\n')
    for fn in ('iconify', 'max', 'max_toggled', 'close'):
        im = Image.new('RGBA', (18, 18), (0, 0, 0, 0)); d = ImageDraw.Draw(im); x, y, X, Y = 1, 2, 16, 15
        d.rectangle((x, y, X, Y), c[15]); d.line((x, Y, x, y, X, y), c[20]); d.line((x, Y, X, Y, X, y), c[21]); d.line((x + 1, Y - 1, X - 1, Y - 1, X - 1, y + 1), c[16]); k = c[18]
        if fn == 'iconify': d.rectangle((5, 11, 10, 12), k)
        elif fn == 'max': d.rectangle((4, 4, 12, 12), None, k); d.line((4, 5, 12, 5), k)
        elif fn == 'max_toggled':
            d.rectangle((6, 4, 11, 9), None, k); d.line((6, 5, 11, 5), k); d.rectangle((4, 7, 9, 12), c[15], k); d.line((4, 8, 9, 8), k)
        else:
            for i in range(7): d.line((5 + i, 5 + i, 6 + i, 5 + i), k); d.line((11 - i, 5 + i, 12 - i, 5 + i), k)
        for a in ('active', 'inactive'):
            for h in ('', '_hover'): im.save(t / f'{fn}{h}-{a}.png')
print('Schematy stylu klasycznego:', classic())

# ------------------------------------------- tapety, czcionki, dźwięki, licencje
for sub, files in {'wallpaper': [*(src / 'modules/wallpapers').glob('*.[jp][pn]g'), src / 'modules/wallpapers/README.txt'],
                   'fonts': [src / 'media/fonts' / f for f in ('tahoma.ttf', 'tahomabd.ttf', 'SourceSansPro-Regular.ttf', 'SourceSansPro-Bold.ttf', 'lucon.ttf', 'Marlett.ttf', 'micross.ttf')],
                   'sounds': [src / 'media/sounds' / f for f in ('ReactOS_Startup.wav', 'ReactOS_Notify.wav', 'ReactOS_Recycle.wav', 'ReactOS_Critical_Stop.wav')],
                   'sounds/winmine': (APPS / 'games/winmine/rc').glob('*.wav'),
                   'licenses': src.glob('COPYING*')}.items():
    (out / sub).mkdir(parents=True, exist_ok=True)
    for f in files: shutil.copy(f, out / sub / f.name)
shutil.copytree(src / 'media/fonts/doc', out / 'licenses/fonts', dirs_exist_ok=True)
shutil.copy(src / 'dll/win32/shell32/res/icons/Icon_Licence', out / 'licenses/Icon_Licence') if (src / 'dll/win32/shell32/res/icons/Icon_Licence').is_file() else None

# ------------------------------------------------------------ kursory (Xcursor)
# win32ss/user/user32/resources/ocr_*.cur -> motyw „ReactOS” dla Wayland/X11
CURSORS = {
    'normal': 'left_ptr default arrow top_left_arrow context-menu copy alias dnd-copy dnd-link dnd-ask zoom-in zoom-out',
    'ibeam': 'xterm text ibeam vertical-text',
    'wait': 'watch wait',
    'appstarting': 'left_ptr_watch progress half-busy 08e8e1c95fe2fc01f976f1e063a24ccd 3ecb610c1bf2410f44200f48c40d3599',
    'cross': 'crosshair cross tcross cell color-picker',
    'hand': 'hand2 hand1 pointer pointing_hand grab grabbing openhand closedhand e29285e634086352946a0e7090d73106 9d800788f1b08800ae810202380a0822',
    'help': 'question_arrow help whats_this left_ptr_help 5c6cd98b3f3ebcb1f9c7f1c204630408 d9ce0ab605698f320427677b458ad60b',
    'no': 'not-allowed crossed_circle forbidden no-drop circle dnd-none 03b6e0fcb3499374a867c041f52298f0',
    'sizeall': 'fleur move all-scroll size_all dnd-move',
    'sizens': 'sb_v_double_arrow ns-resize row-resize size_ver v_double_arrow n-resize s-resize top_side bottom_side 00008160000006810000408080010102',
    'sizewe': 'sb_h_double_arrow ew-resize col-resize size_hor h_double_arrow e-resize w-resize left_side right_side 028006030e0e7ebffc7f7070c0600140',
    'sizenwse': 'nwse-resize size_fdiag bd_double_arrow nw-resize se-resize top_left_corner bottom_right_corner c7088f0f3e6c8088236ef8e1e3e70000',
    'sizenesw': 'nesw-resize size_bdiag fd_double_arrow ne-resize sw-resize top_right_corner bottom_left_corner fcf1c3c7cd4491d801f1e1c78f100000',
    'up': 'up-arrow center_ptr sb_up_arrow',
    'pen': 'pencil draft',
}

def cur_image(p):
    """obraz RGBA i punkt aktywny z pliku .cur (format ICO z hotspotem w polach planes/bpp)"""
    b = p.read_bytes(); n = struct.unpack_from('<H', b, 4)[0]; best = None
    for i in range(n):
        w, h, cc, _, hx, hy, sz, off = struct.unpack_from('<BBBBHHII', b, 6 + 16 * i)
        data = b[off:off + sz]; bpp = 32 if data[:4] == b'\x89PNG' else struct.unpack_from('<H', data, 14)[0]
        if best is None or (w or 256, bpp) > best[0]: best = ((w or 256, bpp), w, h, hx, hy, sz, data)
    _, w, h, hx, hy, sz, data = best
    one = b'\0\0\1\0\1\0' + struct.pack('<BBBBHHII', w, h, 0, 0, 1, 32, sz, 22) + data
    return Image.open(io.BytesIO(one)).convert('RGBA'), hx, hy

def xcursor(images, dst):
    """images: [(nominal, Image RGBA, xhot, yhot)] -> plik Xcursor"""
    chunks = []
    for nom, im, hx, hy in images:
        px = bytearray()
        for r, g, bl, a in im.getdata():   # ARGB, mnożone przez alfę
            px += struct.pack('<I', (a << 24) | ((r * a // 255) << 16) | ((g * a // 255) << 8) | (bl * a // 255))
        chunks.append((nom, struct.pack('<9I', 36, 0xfffd0002, nom, 1, im.width, im.height, hx, hy, 0) + bytes(px)))
    head = struct.pack('<4sIII', b'Xcur', 16, 0x10000, len(chunks)); pos = 16 + 12 * len(chunks); toc = b''; body = b''
    for nom, c in chunks: toc += struct.pack('<III', 0xfffd0002, nom, pos + len(body)); body += c
    dst.write_bytes(head + toc + body)

C = out / 'cursors/ReactOS'; shutil.rmtree(C, ignore_errors=True); (C / 'cursors').mkdir(parents=True)
(C / 'index.theme').write_text('[Icon Theme]\nName=ReactOS\nComment=Kursory z ReactOS (win32ss/user/user32)\nInherits=Adwaita\n')
for name, aliases in CURSORS.items():
    im, hx, hy = cur_image(src / f'win32ss/user/user32/resources/ocr_{name}.cur')
    # rozmiar 24 (domyślny) pokazuje oryginał 32×32 piksel w piksel, jak w ReactOS; większe dla ekranów HiDPI
    imgs = [(24, im, hx, hy)] + [(int(24 * k), im.resize((int(im.width * k), int(im.height * k)), Image.NEAREST), int(hx * k), int(hy * k)) for k in (1.5, 2)]
    first, *rest = aliases.split()
    xcursor(imgs, C / 'cursors' / first)
    for a in rest: (C / 'cursors' / a).symlink_to(first)
print(f'Kursory: {len(CURSORS)}')
