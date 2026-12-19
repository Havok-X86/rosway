#!/usr/bin/env python3
"""Import motywów paska zadań z RetroBar (https://github.com/dremin/RetroBar, Apache-2.0).

Motywy RetroBar to słowniki zasobów WPF (XAML). Pełne szablony kontrolek nie dają się
przenieść poza .NET, więc konwerter wyciąga nazwane zasoby (pędzle, gradienty, obrazki,
liczby, czcionki) z motywu, jego motywów nadrzędnych i bazowego System.xaml do
assets/retrobar/<motyw>/theme.json, a obrazki kopiuje obok. Pasek RosWay rysuje się
z tych kluczy (TaskbarBackground, TaskButtonBackground*, StartButtonImage, TrayBackground…).

Użycie: retrobar-import.py <katalog RetroBar/RetroBar> <katalog assets/retrobar>
"""
import json, os, re, shutil, sys
import xml.etree.ElementTree as ET

X = '{http://schemas.microsoft.com/winfx/2006/xaml}'

# kolory systemowe Windows (klasyczny motyw) dla {x:Static SystemColors.*}
SYS = {
    'Control': '#c0c0c0', 'ControlLight': '#dfdfdf', 'ControlLightLight': '#ffffff', 'ControlDark': '#808080',
    'ControlDarkDark': '#000000', 'ControlText': '#000000', 'Highlight': '#000080', 'HighlightText': '#ffffff',
    'Window': '#ffffff', 'WindowText': '#000000', 'GrayText': '#808080', 'Info': '#ffffe1', 'InfoText': '#000000',
    'ActiveCaption': '#000080', 'InactiveCaption': '#808080', 'Menu': '#c0c0c0', 'MenuText': '#000000',
    'HotTrack': '#000080', 'Desktop': '#008080', 'ActiveBorder': '#c0c0c0', 'InactiveBorder': '#c0c0c0',
}

def local(tag):
    return tag.split('}')[-1]

def color(v, res):
    """#rgb, #argb, #rrggbb, #aarrggbb, nazwa, odwołanie do zasobu albo koloru systemowego → '#aarrggbb'"""
    if v is None:
        return None
    v = v.strip()
    m = re.match(r'\{(?:Dynamic|Static)Resource\s+(?:\{x:Static\s+)?(?:SystemColors\.)?(\w+?)(?:Brush)?(?:Key)?\}?\}$', v)
    if m:
        k = m.group(1)
        if k in SYS:
            return '#ff' + SYS[k][1:]
        r = res.get(k) or res.get(k + 'Brush')
        if r and r.get('type') == 'solid':
            return r['color']
        if r and r.get('type') == 'color':
            return r['value']
        return None
    m = re.match(r'\{x:Static\s+SystemColors\.(\w+?)(?:Brush)?(?:Color)?(?:Key)?\}$', v)
    if m:
        return '#ff' + SYS.get(m.group(1), '#c0c0c0')[1:]
    if v.startswith('#'):
        h = v[1:]
        if len(h) == 3: h = 'f' + h
        if len(h) == 4: h = ''.join(c * 2 for c in h)
        if len(h) == 6: h = 'ff' + h
        return '#' + h.lower()
    named = {'transparent': '#00000000', 'white': '#ffffffff', 'black': '#ff000000'}
    return named.get(v.lower())

def point(v):
    try:
        x, y = (float(t) for t in v.split(','))
        return [x, y]
    except Exception:
        return None

def brush(el, res, base):
    t = local(el.tag)
    op = float(el.get('Opacity', '1'))
    if t == 'SolidColorBrush':
        c = color(el.get('Color'), res)
        if c is None:
            c = color((el.text or '').strip(), res)
        return c and {'type': 'solid', 'color': c, 'opacity': op}
    if t in ('LinearGradientBrush', 'RadialGradientBrush'):
        stops = []
        for s in el.iter():
            if local(s.tag) == 'GradientStop':
                c = color(s.get('Color'), res)
                if c:
                    stops.append([float(s.get('Offset', '0')), c])
        if not stops:
            return None
        b = {'type': 'linear' if t.startswith('Linear') else 'radial', 'stops': stops, 'opacity': op}
        if t.startswith('Linear'):
            b['start'] = point(el.get('StartPoint', '0,0')) or [0, 0]
            b['end'] = point(el.get('EndPoint', '1,1')) or [1, 1]
        return b
    if t == 'ImageBrush':
        src = el.get('ImageSource', '')
        return {'type': 'image', 'image': image(src, res, base), 'stretch': el.get('Stretch', 'Fill'),
                'tile': el.get('TileMode', 'None'), 'opacity': op}
    return None

def image(src, res, base):
    m = re.match(r'\{(?:Dynamic|Static)Resource\s+(\w+)\}$', src or '')
    if m:
        r = res.get(m.group(1))
        return r.get('file') if r else None
    if not src:
        return None
    return os.path.normpath(os.path.join(base, src.replace('pack://application:,,,/', '../').replace('/', os.sep)))

def load(path, res, files):
    root = ET.parse(path).getroot()
    base = os.path.dirname(path)
    # najpierw słowniki nadrzędne (MergedDictionaries)
    for el in root.iter():
        if local(el.tag) == 'ResourceDictionary' and el is not root and el.get('Source'):
            load(os.path.join(base, el.get('Source')), res, files)
    for el in list(root):
        key = el.get(X + 'Key')
        if not key:
            continue
        t = local(el.tag)
        if t.endswith('Brush'):
            b = brush(el, res, base)
            if b:
                res[key] = b
        elif t == 'BitmapImage':
            f = image(el.get('UriSource'), res, base)
            if f and os.path.exists(f):
                res[key] = {'type': 'bitmap', 'file': f}
        elif t in ('Double', 'Int32'):
            try:
                res[key] = {'type': 'number', 'value': float(el.text)}
            except Exception:
                pass
        elif t == 'FontFamily':
            res[key] = {'type': 'font', 'value': (el.text or '').strip()}
        elif t == 'Color':
            c = color((el.text or '').strip(), res)
            if c:
                res[key] = {'type': 'color', 'value': c}
        elif t in ('Thickness', 'CornerRadius'):
            res[key] = {'type': t.lower(), 'value': [float(v) for v in re.split(r'[ ,]+', (el.text or '0').strip()) if v]}
        elif t == 'Style':
            # podstawowe właściwości stylu (bez wyzwalaczy): "Taskbar.Background" itd.
            for st in el:
                if local(st.tag) != 'Setter' or st.get('Property') not in ('Background', 'Foreground', 'BorderBrush', 'BorderThickness', 'Height', 'MinHeight', 'Padding'):
                    continue
                prop, v = st.get('Property'), st.get('Value')
                if prop in ('BorderThickness', 'Padding', 'Height', 'MinHeight'):
                    try:
                        res[key + '.' + prop] = {'type': 'thickness', 'value': [float(x) for x in re.split(r'[ ,]+', v.strip()) if x]}
                    except Exception:
                        pass
                    continue
                b = None
                if v is not None:
                    m = re.match(r'\{(?:Dynamic|Static)Resource\s+(\w+)\}$', v.strip())
                    b = dict(res[m.group(1)]) if m and m.group(1) in res else None
                    if b is None and not m:
                        c = color(v, res)
                        b = c and {'type': 'solid', 'color': c, 'opacity': 1.0}
                else:
                    for sv in st:
                        for be in sv:
                            b = b or brush(be, res, base)
                if b:
                    res[key + '.' + prop] = b
        elif t == 'Boolean':
            res[key] = {'type': 'bool', 'value': (el.text or '').strip().lower() == 'true'}

def slug(name):
    return re.sub(r'[^a-z0-9]+', '-', name.lower()).strip('-')

def main(src, out):
    themes = os.path.join(src, 'Themes')
    os.makedirs(out, exist_ok=True)
    index = []
    for f in sorted(os.listdir(themes)):
        if not f.endswith('.xaml') or f.startswith('System'):
            continue        # System*.xaml to bazy, nie osobne motywy
        name = f[:-5]
        res, files = {}, {}
        load(os.path.join(themes, 'System.xaml'), res, files)
        load(os.path.join(themes, f), res, files)
        d = os.path.join(out, slug(name))
        os.makedirs(d, exist_ok=True)
        for k, v in list(res.items()):
            fn = v.get('file') if v.get('type') == 'bitmap' else v.get('image') if v.get('type') == 'image' else None
            if fn and os.path.exists(fn):
                shutil.copy(fn, os.path.join(d, os.path.basename(fn)))
                v['file' if v['type'] == 'bitmap' else 'image'] = os.path.basename(fn)
            elif v.get('type') in ('bitmap', 'image'):
                del res[k]
        with open(os.path.join(d, 'theme.json'), 'w') as o:
            json.dump({'name': name, 'resources': res}, o, indent=1, sort_keys=True)
        index.append({'name': name, 'dir': slug(name)})
    with open(os.path.join(out, 'index.json'), 'w') as o:
        json.dump(index, o, indent=1, ensure_ascii=False)
    shutil.copy(os.path.join(src, '..', 'LICENSE'), os.path.join(out, 'LICENSE-RetroBar'))
    print(len(index), 'motywów')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
