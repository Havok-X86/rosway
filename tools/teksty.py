#!/usr/bin/env python3
"""Teksty interfejsu w src/*.cpp, *.h: tools/teksty.py lista | brak | zawin
lista: literały wyglądające na polski tekst; brak: te bez tłumaczenia w assets/lang/en.json; zawin: dopisuje TR(...) do literałów ze słownika
(bez poprzedzonych /*pl*/: stałe tłumaczone dopiero przy użyciu)."""
import re, sys, json, pathlib
R = pathlib.Path(__file__).resolve().parent.parent
TOK = re.compile(r'//[^\n]*|/\*.*?\*/|^[ \t]*#[^\n]*|\'(?:\\.|[^\'\\])\'|R"\((.*?)\)"|((?:"(?:\\.|[^"\\])*"\s*)+)', re.S | re.M)
def lits(t):
    for m in TOK.finditer(t):
        if m[2]:
            g = m[2].rstrip(); v = ''.join(json.loads('"' + re.sub(r"(?<!\\)\\'", "'", x) + '"') if not re.search(r'\\[x0-7]', x) else '' for x in re.findall(r'"((?:\\.|[^"\\])*)"', g)); yield m.start(), m.start() + len(g), g, v
if __name__ == '__main__':
    c = sys.argv[1]; fs = sorted([*R.glob('src/*.cpp'), *R.glob('src/*.h')]); D = R / 'assets/lang/en.json'; d = json.loads(D.read_text()) if D.exists() else {}
    if c == 'lista':
        seen = set()
        for f in fs:
            for a, b, g, v in lits(f.read_text()):
                if v not in seen and re.search(r'[A-Za-zżźćńółęąśŻŹĆĄŚĘŁÓŃ]{2}', v): seen.add(v); print(json.dumps(v, ensure_ascii=False), f.name)
    elif c == 'brak':   # polskie teksty bez tłumaczenia
        for f in fs:
            for a, b, g, v in lits(f.read_text()):
                if v not in d and re.search('[ąćęłńóśźżĄĆĘŁŃÓŚŹŻ]', v): print(f.name, json.dumps(v, ensure_ascii=False))
    elif c == 'zawin':
        n = 0
        for f in fs:
            t = f.read_text(); o = []; p = 0
            for a, b, g, v in lits(t):
                if v in d and not t[:a].endswith(('TR(', '/*pl*/')): o += [t[p:a], 'TR(', g, ')']; p = b; n += 1
            f.write_text(''.join(o) + t[p:])
        print('zawinięto', n)
