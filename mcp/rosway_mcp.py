#!/usr/bin/env python3
"""Serwer MCP RosWay: zmiany w działającym pulpicie na bieżąco.

Działa przez stdio, bez dodatkowych bibliotek (sama biblioteka standardowa Pythona).
Lokalnie:      claude mcp add rosway -- python3 /opt/rosway/share/mcp/rosway_mcp.py
Na innym komputerze przez SSH: claude mcp add rosway-zdalny -- ssh <komputer> python3 /opt/rosway/share/mcp/rosway_mcp.py

Narzędzia sterują sesją labwc tego samego użytkownika (zrzuty, klawisze, ustawienia, programy, dzienniki),
a „zbuduj” kompiluje źródła i podmienia RosWay bez instalacji i bez sudo: sesja ma na początku PATH
~/.local/share/rosway/dev/bin, a zasoby bierze z ~/.local/share/rosway/dev/assets, jeśli istnieją.
"""
import base64, configparser, glob, json, os, re, shutil, subprocess, sys, time

HOME = os.path.expanduser('~')
CONF = os.path.join(HOME, '.config/rosway/shell.conf')
DEV = os.path.join(HOME, '.local/share/rosway/dev')
BUILD = os.path.join(HOME, '.cache/rosway-dev-build')
PROGRAMS = ['explorer', 'notepad', 'calc', 'mspaint', 'shimgvw', 'winmine', 'taskmgr', 'control', 'charmap', 'winver', 'screenshot', 'sndvol32', 'wupdmgr', 'cmd', 'terminal']


def source_dir():
    for d in (os.environ.get('ROSWAY_SRC'), os.path.join(HOME, 'src/rosway'), os.path.join(HOME, '.local/share/rosway-src')):
        if d and os.path.isfile(os.path.join(d, 'CMakeLists.txt')):
            return os.path.realpath(d)
    return None


def labwc_pid():
    """labwc sesji RosWay: ten, którego potomkiem jest powłoka (a nie np. zagnieżdżony labwc do testów)"""
    r = subprocess.run(['pgrep', '-u', str(os.getuid()), '-x', 'labwc'], capture_output=True, text=True)
    pids = r.stdout.split()
    for shell in subprocess.run(['pgrep', '-u', str(os.getuid()), '-f', '^rosway shell'], capture_output=True, text=True).stdout.split():
        p = shell
        for _ in range(6):   # powłoka → sh (autostart) → labwc
            try:
                p = open(f'/proc/{p}/stat').read().rsplit(')', 1)[1].split()[1]
            except OSError:
                break
            if p in pids:
                return p
    return pids[0] if pids else None


def session_env():
    """środowisko sesji graficznej (serwer bywa uruchamiany przez ssh albo z innej sesji)"""
    env = dict(os.environ)
    run = f'/run/user/{os.getuid()}'
    env.setdefault('XDG_RUNTIME_DIR', run)
    pid = labwc_pid()
    if not pid:
        return None
    env['LABWC_PID'] = pid
    # WAYLAND_DISPLAY z procesu potomnego labwc (powłoka), inaczej najnowsze gniazdo
    wd = None
    for child in subprocess.run(['pgrep', '-P', pid], capture_output=True, text=True).stdout.split() + \
            subprocess.run(['pgrep', '-u', str(os.getuid()), '-f', '^rosway shell'], capture_output=True, text=True).stdout.split():
        try:
            e = open(f'/proc/{child}/environ', 'rb').read().split(b'\0')
            for kv in e:
                if kv.startswith(b'WAYLAND_DISPLAY='):
                    wd = kv.split(b'=', 1)[1].decode()
                    break
        except OSError:
            pass
        if wd:
            break
    if not wd:
        socks = sorted(glob.glob(run + '/wayland-[0-9]'), key=os.path.getmtime)
        wd = os.path.basename(socks[-1]) if socks else 'wayland-0'
    env.update(WAYLAND_DISPLAY=wd, DBUS_SESSION_BUS_ADDRESS=f'unix:path={run}/bus', LANG=env.get('LANG', 'pl_PL.UTF-8'))
    if os.path.isdir(DEV + '/bin'):
        env['PATH'] = DEV + '/bin:' + env.get('PATH', '')
    for p in ('/opt/rosway/bin',):
        if os.path.isdir(p) and p not in env.get('PATH', ''):
            env['PATH'] = p + ':' + env['PATH']
    return env


class Err(Exception):
    pass


def need_session():
    env = session_env()
    if not env:
        raise Err('Sesja RosWay nie działa (brak procesu labwc tego użytkownika). Zaloguj się do sesji RosWay.')
    return env


def run(cmd, env=None, timeout=30, check=True):
    r = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode:
        raise Err(f'{cmd[0]}: kod {r.returncode}\n{(r.stderr or r.stdout).strip()[-2000:]}')
    return r


def text(s):
    return [{'type': 'text', 'text': s}]


# ------------------------------------------------------------------ narzędzia
def t_stan(a):
    env = session_env()
    src = source_dir()
    lines = [f'Sesja RosWay: {"działa (labwc " + env["LABWC_PID"] + ", " + env["WAYLAND_DISPLAY"] + ")" if env else "nie działa"}',
             f'Źródła: {src or "nie znaleziono (ustaw ROSWAY_SRC)"}',
             f'Wersja rozwojowa: {"aktywna (" + DEV + ")" if os.path.exists(DEV + "/bin/rosway") else "brak, działa wersja zainstalowana"}',
             f'Powłoka: {"działa" if subprocess.run(["pgrep", "-u", str(os.getuid()), "-f", "^rosway shell"], capture_output=True).returncode == 0 else "nie działa"}']
    if env:
        r = run(['wlr-randr'], env, check=False)
        lines += ['Ekrany:'] + ['  ' + l.strip() for l in r.stdout.splitlines() if (l and not l.startswith(' ')) or 'current' in l or 'Scale' in l]
    return text('\n'.join(lines))


def t_zrzut(a):
    env = need_session()
    scale = float(a.get('skala', 0.6))
    cmd = ['grim', '-t', 'png', '-l', '6', '-s', str(scale)]   # JPEG bywa wyłączony w grim
    if a.get('ekran'):
        cmd += ['-o', a['ekran']]
    r = subprocess.run(cmd + ['-'], env=env, capture_output=True, timeout=20)
    if r.returncode:
        raise Err('grim: ' + r.stderr.decode(errors='replace').strip())
    return [{'type': 'image', 'data': base64.b64encode(r.stdout).decode(), 'mimeType': 'image/png'}]


def read_conf():
    c = configparser.RawConfigParser(strict=False)
    c.optionxform = str
    if os.path.exists(CONF):
        c.read(CONF, encoding='utf-8')
    return c


def t_ustawienia(a):
    c = read_conf()
    key = a.get('klucz')
    out = []
    for sec in c.sections():
        for k, v in c.items(sec):
            name = k if sec == 'General' else f'{sec}/{k}'
            if not key or name == key or name.startswith(key + '/'):
                out.append(f'{name} = {v}')
    return text('\n'.join(out) if out else f'Brak ustawień{" dla " + key if key else ""} ({CONF}).')


def t_ustaw(a):
    key, val = a['klucz'], str(a['wartosc'])
    sec, k = (key.split('/', 1) if '/' in key else ('General', key))
    c = read_conf()
    if not c.has_section(sec):
        c.add_section(sec)
    old = c.get(sec, k, fallback=None)
    c.set(sec, k, val)
    os.makedirs(os.path.dirname(CONF), exist_ok=True)
    tmp = CONF + '.mcp'
    with open(tmp, 'w', encoding='utf-8') as f:
        c.write(f, space_around_delimiters=False)
    os.replace(tmp, CONF)   # powłoka obserwuje katalog ustawień i sama stosuje zmiany
    return text(f'{key}: {old!r} → {val!r}. Powłoka zastosuje zmianę w ciągu sekundy (motyw, programy GTK/Qt, zasilanie, tapeta po przeładowaniu).')


def t_uruchom(a):
    env = need_session()
    subprocess.Popen(['setsid', 'sh', '-c', a['polecenie']], env=env, stdin=subprocess.DEVNULL,
                     stdout=open(os.path.join(env['XDG_RUNTIME_DIR'], 'rosway-mcp-app.log'), 'a'), stderr=subprocess.STDOUT, start_new_session=True)
    time.sleep(float(a.get('czekaj', 1.0)))
    return text(f'Uruchomiono: {a["polecenie"]}')


MODS = {'ctrl': 'ctrl', 'control': 'ctrl', 'alt': 'alt', 'shift': 'shift', 'super': 'logo', 'win': 'logo', 'logo': 'logo', 'altgr': 'altgr'}
KEYS = {'enter': 'Return', 'esc': 'Escape', 'tab': 'Tab', 'space': 'space', 'backspace': 'BackSpace', 'del': 'Delete', 'delete': 'Delete',
        'up': 'Up', 'down': 'Down', 'left': 'Left', 'right': 'Right', 'home': 'Home', 'end': 'End', 'print': 'Print', 'f4': 'F4'}


def t_klawisze(a):
    env = need_session()
    done = []
    for combo in a.get('kombinacje', []):
        parts = combo.lower().split('+')
        mods, key = [MODS[p] for p in parts[:-1] if p in MODS], parts[-1]
        key = KEYS.get(key, key if len(key) == 1 else key.capitalize())
        cmd = ['wtype']
        for m in mods:
            cmd += ['-M', m]
        cmd += ['-k', key]
        for m in reversed(mods):
            cmd += ['-m', m]
        run(cmd, env)
        done.append(combo)
        time.sleep(0.15)
    if a.get('tekst'):
        run(['wtype', a['tekst']], env)
        done.append(f'tekst ({len(a["tekst"])} znaków)')
    return text('Wysłano: ' + ', '.join(done) if done else 'Nic do wysłania.')


def t_dziennik(a):
    run_dir = f'/run/user/{os.getuid()}'
    files = {'rosway': [run_dir + '/rosway.log'], 'labwc': [run_dir + '/rosway-labwc.log', run_dir + '/labwc.log'],
             'programy': [run_dir + '/rosway-mcp-app.log'], 'budowanie': [BUILD + '/ostatnie.log']}
    which = a.get('ktory', 'rosway')
    n = int(a.get('linie', 60))
    for f in files.get(which, []):
        if os.path.exists(f):
            lines = open(f, errors='replace').read().splitlines()[-n:]
            return text(f'== {f}\n' + '\n'.join(lines))
    return text(f'Brak dziennika „{which}”. Dostępne: {", ".join(files)}.')


def restart_shell(env):
    subprocess.run(['pkill', '-u', str(os.getuid()), '-f', '^rosway shell'])
    for _ in range(40):   # pętla w autostart labwc uruchamia powłokę ponownie
        time.sleep(0.25)
        if subprocess.run(['pgrep', '-u', str(os.getuid()), '-f', '^rosway shell'], capture_output=True).returncode == 0:
            return True
    return False


def t_przeladuj(a):
    env = need_session()
    co = a.get('co', 'powloka')
    msg = []
    if co in ('labwc', 'wszystko'):
        run(['labwc', '--reconfigure'], env)
        msg.append('labwc wczytał konfigurację')
    if co in ('powloka', 'wszystko'):
        msg.append('powłoka uruchomiona ponownie' if restart_shell(env) else 'powłoka NIE wystartowała (zobacz dziennik rosway)')
    return text(', '.join(msg) + '.')


def t_zbuduj(a):
    src = source_dir()
    if not src:
        raise Err('Nie znaleziono źródeł RosWay (ustaw ROSWAY_SRC albo użyj ~/src/rosway).')
    os.makedirs(BUILD, exist_ok=True)
    log = open(BUILD + '/ostatnie.log', 'w')
    if not os.path.exists(BUILD + '/build.ninja'):
        r = subprocess.run(['cmake', '-S', src, '-B', BUILD, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-DQT_NO_PRIVATE_MODULE_WARNING=ON'],
                           stdout=log, stderr=subprocess.STDOUT, timeout=300)
        if r.returncode:
            raise Err('cmake nie skonfigurował projektu:\n' + open(BUILD + '/ostatnie.log').read()[-3000:])
    r = subprocess.run(['ninja', '-C', BUILD, '-k', '0'], capture_output=True, text=True, timeout=1800)
    log.write(r.stdout + r.stderr)
    log.close()
    if r.returncode:
        errs = [l for l in (r.stdout + r.stderr).splitlines() if re.search(r'error|undefined reference|FAILED', l)]
        raise Err('Błędy kompilacji (wersja działająca bez zmian):\n' + '\n'.join(errs[:40]))
    if not a.get('podmien', True):
        return text('Zbudowano, bez podmiany.')
    os.makedirs(DEV + '/bin', exist_ok=True)
    tmp = DEV + '/bin/rosway.new'
    shutil.copy2(BUILD + '/rosway', tmp)
    os.replace(tmp, DEV + '/bin/rosway')
    if os.path.exists(BUILD + '/rosway-web'):   # okna programów internetowych (Qt WebEngine), jeśli silnik był przy budowaniu
        shutil.copy2(BUILD + '/rosway-web', tmp); os.replace(tmp, DEV + '/bin/rosway-web')
    for p in PROGRAMS:
        l = DEV + '/bin/' + p
        if not os.path.islink(l):
            os.symlink('rosway', l)
    msg = ['Zbudowano i podmieniono RosWay w ' + DEV + '/bin.']
    if os.path.isdir(src + '/assets'):
        subprocess.run(['rsync', '-a', '--delete', src + '/assets/', DEV + '/assets/'] if shutil.which('rsync') else
                       ['cp', '-a', '-T', src + '/assets', DEV + '/assets'], check=False)
        msg.append('Zasoby skopiowane.')
    env = session_env()
    if env and a.get('przeladuj', True):
        msg.append('Powłoka uruchomiona ponownie.' if restart_shell(env) else 'Powłoka NIE wystartowała: sprawdź dziennik rosway albo użyj przywroc_instalacje.')
    elif not env:
        msg.append('Sesja RosWay nie działa: nowa wersja wejdzie przy następnym logowaniu.')
    return text(' '.join(msg))


def t_przywroc(a):
    if not os.path.exists(DEV):
        return text('Wersja rozwojowa nie była aktywna; nic do przywrócenia.')
    shutil.rmtree(DEV, ignore_errors=True)
    env = session_env()
    ok = restart_shell(env) if env else None
    return text('Usunięto wersję rozwojową; działa wersja zainstalowana.' + ('' if ok is None else ' Powłoka uruchomiona ponownie.' if ok else ' Powłoka NIE wystartowała.'))


def allowed(path):
    p = os.path.realpath(os.path.expanduser(path))
    roots = [r for r in (source_dir(), os.path.join(HOME, '.config/rosway'), os.path.join(HOME, '.config/labwc')) if r]
    for r in roots:
        if p == r or p.startswith(r + '/'):
            return p
    raise Err(f'Dostęp tylko w: {", ".join(roots)}')


def resolve(path):
    if not os.path.isabs(os.path.expanduser(path)) and source_dir():
        path = os.path.join(source_dir(), path)
    return allowed(path)


def t_pliki(a):
    d = resolve(a.get('katalog', '.'))
    out = []
    for name in sorted(os.listdir(d)):
        full = os.path.join(d, name)
        out.append(name + ('/' if os.path.isdir(full) else f'  ({os.path.getsize(full)} B)'))
    return text(f'{d}:\n' + '\n'.join(out[:500]))


def t_czytaj(a):
    p = resolve(a['sciezka'])
    s = open(p, encoding='utf-8', errors='replace').read()
    return text(s if len(s) < 200000 else s[:200000] + '\n… (obcięto)')


def t_zapisz(a):
    p = resolve(a['sciezka'])
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = p + '.mcp-tmp'
    with open(tmp, 'w', encoding='utf-8') as f:
        f.write(a['tresc'])
    if os.path.exists(p):
        shutil.copymode(p, tmp)
    os.replace(tmp, p)
    return text(f'Zapisano {p} ({len(a["tresc"].encode())} B).')


def t_zamien(a):
    p = resolve(a['sciezka'])
    s = open(p, encoding='utf-8').read()
    n = s.count(a['stary'])
    if n != 1:
        raise Err(f'Tekst do zamiany występuje {n} razy (musi dokładnie raz).')
    return t_zapisz({'sciezka': p, 'tresc': s.replace(a['stary'], a['nowy'])})


S = lambda **kw: {'type': 'object', 'properties': kw, 'required': [k for k, v in kw.items() if v.pop('_req', False)]}
STR = lambda d, req=False: {'type': 'string', 'description': d, '_req': req}
TOOLS = {
    'stan': (t_stan, 'Stan sesji RosWay: czy działa, ekrany, źródła, czy aktywna jest wersja rozwojowa.', S()),
    'zrzut_ekranu': (t_zrzut, 'Zrzut ekranu działającej sesji RosWay (PNG).',
                     S(skala={'type': 'number', 'description': 'Skala obrazu, domyślnie 0.6'}, ekran=STR('Nazwa wyjścia, np. eDP-1 (domyślnie wszystkie)'))),
    'ustawienia': (t_ustawienia, 'Odczyt ustawień RosWay (~/.config/rosway/shell.conf), np. theme, scheme, wallpaper, apps/dark, power/..., display/...',
                   S(klucz=STR('Klucz albo sekcja, np. power; puste = wszystko'))),
    'ustaw': (t_ustaw, 'Zmiana ustawienia RosWay; powłoka stosuje ją od razu. Przykłady: theme=Classic, scheme=3, apps/dark=true, power/0/monAC=10, wallpaper=/ścieżka.png',
              S(klucz=STR('np. apps/dark', True), wartosc=STR('nowa wartość', True))),
    'uruchom': (t_uruchom, 'Uruchamia polecenie w sesji graficznej RosWay, np. "control desk", "explorer", "firefox".',
                S(polecenie=STR('polecenie powłoki', True), czekaj={'type': 'number', 'description': 'sekundy oczekiwania po starcie (domyślnie 1)'})),
    'klawisze': (t_klawisze, 'Wysyła klawisze/tekst do aktywnego okna (wtype). Kombinacje jak "ctrl+s", "super+l", "alt+f4", "enter".',
                 S(kombinacje={'type': 'array', 'items': {'type': 'string'}}, tekst=STR('tekst do wpisania'))),
    'dziennik': (t_dziennik, 'Ostatnie linie dziennika: rosway, labwc, programy albo budowanie.',
                 S(ktory=STR('rosway | labwc | programy | budowanie'), linie={'type': 'integer'})),
    'przeladuj': (t_przeladuj, 'Przeładowanie: "powloka" (restart rosway shell), "labwc" (labwc --reconfigure) albo "wszystko".', S(co=STR('powloka | labwc | wszystko'))),
    'zbuduj': (t_zbuduj, 'Kompiluje źródła RosWay i podmienia działającą wersję bez instalacji i bez sudo (~/.local/share/rosway/dev), potem restartuje powłokę. Przy błędach kompilacji nic nie podmienia.',
               S(podmien={'type': 'boolean'}, przeladuj={'type': 'boolean'})),
    'przywroc_instalacje': (t_przywroc, 'Usuwa wersję rozwojową i wraca do zainstalowanego RosWay.', S()),
    'pliki': (t_pliki, 'Lista plików w źródłach RosWay (ścieżki względne od katalogu źródeł) lub w ~/.config/rosway, ~/.config/labwc.', S(katalog=STR('katalog, domyślnie .'))),
    'czytaj_plik': (t_czytaj, 'Czyta plik ze źródeł RosWay albo jego konfiguracji.', S(sciezka=STR('np. src/shell.cpp', True))),
    'zapisz_plik': (t_zapisz, 'Zapisuje cały plik w źródłach RosWay albo jego konfiguracji.', S(sciezka=STR('ścieżka', True), tresc=STR('nowa treść', True))),
    'zamien_w_pliku': (t_zamien, 'Zamienia jedno wystąpienie tekstu w pliku źródeł/konfiguracji RosWay.',
                       S(sciezka=STR('ścieżka', True), stary=STR('dokładny tekst', True), nowy=STR('nowy tekst', True))),
}


# ------------------------------------------------------------------ JSON-RPC (MCP przez stdio)
def handle(msg):
    m, mid, p = msg.get('method'), msg.get('id'), msg.get('params') or {}
    if m == 'initialize':
        return {'protocolVersion': p.get('protocolVersion', '2025-06-18'), 'capabilities': {'tools': {}},
                'serverInfo': {'name': 'rosway', 'version': '1.0'},
                'instructions': 'Sterowanie pulpitem RosWay (ReactOS na Wayland/labwc) na żywo. Zacznij od narzędzia stan; zmiany kodu: zamien_w_pliku/zapisz_plik, potem zbuduj i zrzut_ekranu.'}
    if m == 'tools/list':
        return {'tools': [{'name': n, 'description': d, 'inputSchema': s} for n, (_, d, s) in TOOLS.items()]}
    if m == 'tools/call':
        name, args = p.get('name'), p.get('arguments') or {}
        if name not in TOOLS:
            return {'content': text(f'Nieznane narzędzie: {name}'), 'isError': True}
        try:
            return {'content': TOOLS[name][0](args)}
        except Err as e:
            return {'content': text(str(e)), 'isError': True}
        except OSError as e:
            return {'content': text(f'{e.strerror}: {e.filename}'), 'isError': True}
        except Exception as e:   # noqa: BLE001 – błąd narzędzia wraca do klienta, serwer działa dalej
            return {'content': text(f'{type(e).__name__}: {e}'), 'isError': True}
    if m == 'ping':
        return {}
    if mid is not None:
        raise KeyError(m)
    return None


def main():
    for line in sys.stdin:
        if not line.strip():
            continue
        try:
            msg = json.loads(line)
        except ValueError:
            continue
        if 'id' not in msg:   # powiadomienia (notifications/initialized itd.)
            continue
        try:
            res = {'jsonrpc': '2.0', 'id': msg['id'], 'result': handle(msg)}
        except KeyError as e:
            res = {'jsonrpc': '2.0', 'id': msg['id'], 'error': {'code': -32601, 'message': f'Nieznana metoda: {e}'}}
        sys.stdout.write(json.dumps(res, ensure_ascii=False) + '\n')
        sys.stdout.flush()


if __name__ == '__main__':
    main()
