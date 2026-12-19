# RosWay

Pulpit w stylu ReactOS na Waylandzie: pasek zadań, menu Start, Eksplorator, Panel sterowania, Notatnik, Paint, Saper i inne. Działa na kompozytorze [labwc](https://github.com/labwc/labwc), napisany w C++ i Qt 6. Instaluje się jako dodatkowa sesja obok GNOME, KDE czy innego pulpitu. Interfejs jest po polsku albo po angielsku.

*RosWay is a ReactOS-style desktop for Wayland (labwc, C++, Qt 6). The interface is available in Polish and English: pick the language on the first page of the setup wizard, or later in Control Panel → Setup Wizard.*

To nie jest ReactOS ani Wine: programy Windows (.exe) nie działają. Projekt nie jest związany z zespołem ReactOS.

![Pulpit RosWay z otwartym Panelem sterowania](docs/ekran.png)

## Instalacja

### Paczka .deb (Debian 13 i Ubuntu 26.04, 64-bit)

Pobierz z [Releases](../../releases) plik dla swojego systemu i w katalogu, w którym leży, wpisz:

```bash
sudo apt install ./rosway_1.6_debian13_amd64.deb
```

```bash
sudo apt install ./rosway_1.6_ubuntu26.04_amd64.deb
```

Wyloguj się i na ekranie logowania wybierz sesję „RosWay”. Każda paczka pasuje tylko do swojego wydania, bo korzysta z prywatnego API tej wersji Qt. Jeśli po aktualizacji Qt apt chce usunąć RosWay, użyj kompilacji ze źródeł.

### Ze źródeł

Uruchom jako zwykły użytkownik (instalator sam zapyta o hasło sudo):

```bash
./instaluj.sh
```

Potem wyloguj się i na ekranie logowania wybierz sesję „RosWay”. Instalator pobiera pakiety z repozytoriów systemu i kompiluje program na miejscu, więc potrzebny jest internet i kilka minut.

| Dystrybucja | Wersja | Animacje okien | Stan |
|---|---|---|---|
| Ubuntu | 26.04 | tak | obsługiwane |
| Debian | 13 | nie | obsługiwane |
| Fedora | 43 lub nowsza | nie | eksperymentalne, niesprawdzone |
| Arch Linux | bieżący | nie | eksperymentalne, niesprawdzone |
| openSUSE | Tumbleweed | nie | eksperymentalne, niesprawdzone |

Wymagane jest Qt 6.8 lub nowsze, dlatego Ubuntu 24.04 i Linux Mint 22 nie są obsługiwane. Instalator sprawdza to, zanim cokolwiek zmieni. Systemy z obrazem tylko do odczytu (Fedora Silverblue, Kinoite) też nie są obsługiwane.

Opcje: `--sprawdz` (pokaż pakiety, niczego nie instaluj), `--tak` (bez pytań), `--bez-animacji`.

## Usuwanie

Paczka .deb: `sudo apt remove rosway`. Instalacja ze źródeł:

```bash
./odinstaluj.sh
```

## Pierwsze uruchomienie

Kreator w stylu instalatora ReactOS pyta o język okien, język programów, układ klawiatury, strefę czasową i zegar oraz motyw. Na ten czas pulpit, pasek zadań i okna znikają, a potem wracają. Kreator można otworzyć ponownie z Panelu sterowania.

## Pulpit

- **Pasek zadań** może być na dole, na górze, z lewej albo z prawej: prawy przycisk na pasku → Położenie paska, albo przeciągnięcie odblokowanego paska.
- **Alt+Tab** ma okno z ReactOS albo tryb **Flip 3D** jak w Windows 7, z żywymi podglądami okien ustawionymi w perspektywie (ostatni w stosie jest pulpit). Włącza się go w Ekran → Wygląd → Efekty. Wymaga labwc z łatką RosWay (paczka dla Ubuntu 26.04 albo `tools/build-labwc.sh`); bez niej zostaje zwykłe okno.
- **Panel sterowania** otwiera się w Eksploratorze.

Tak jak w ReactOS, stały rozmiar mają okna dialogowe, karty właściwości, Kalkulator, Saper, Tablica znaków i Regulacja głośności. Rozciągać i maksymalizować można Menedżera zadań, Eksplorator, Notatnik, Painta i podgląd obrazów.

## Aktualizacje

Panel sterowania → **Aktualizacje automatyczne** sprawdza nowe wersje RosWay na GitHubie i nowe pakiety w apt. Raz na dobę RosWay sprawdza je sam i pokazuje powiadomienie. Nic nie instaluje się bez zgody i hasła administratora, a pobrany plik musi zgadzać się z sumą SHA-256.

## Dyski i obrazy

- **Mój komputer** pokazuje podłączone dyski, także niezamontowane. Dwuklik montuje dysk i go otwiera, a przy zaszyfrowanym (LUKS) najpierw pyta o hasło. Odmontowanie i bezpieczne odłączenie są w menu pod prawym przyciskiem. Dyski wymienne montują się same po podłączeniu (można to wyłączyć w menu dysku), a hasło dysku można zapisać w bazie kluczy chronionej hasłem logowania. Kliknięcie pustego napędu CD wysuwa tackę. Obrazy snap, partycje `/boot` i EFI są ukryte.
- **Przeglądarka obrazów i faksów** (`shimgvw`) otwiera się po dwukliku na obrazie: następny i poprzedni z folderu, powiększanie (Ctrl+kółko), obracanie, pokaz slajdów (F11), drukowanie.

## Gdy coś nie działa

- Dzienniki sesji: `$XDG_RUNTIME_DIR/rosway.log` i `$XDG_RUNTIME_DIR/rosway-labwc.log`.
- Zablokowany ekran można odblokować z konsoli (Ctrl+Alt+F3): `pkill -USR1 -f '^rosway lock'`.

## Kod źródłowy

- `src/` – powłoka i programy (jeden plik wykonywalny `rosway`)
- `assets/` – motywy, ikony, kursory, dźwięki, czcionki i teksty okien z ReactOS oraz motywy paska zadań z RetroBar
- `data/` – konfiguracja labwc, sesja, PAM, skróty, łatka labwc (animacje okien, gradient tytułu, podglądy okien)
- `assets/lang/` i `assets/rc/en/` – wersja angielska; `tools/teksty.py brak` pokazuje teksty bez tłumaczenia
- `mcp/` – serwer MCP do zmian na żywo z Claude Code
- `tools/` – wyciąganie zasobów z ReactOS i RetroBar, budowanie labwc, pakowanie

Ręczna kompilacja: `cmake -S . -B build -G Ninja && cmake --build build`.

## Autorzy

- [Havok-X86](https://github.com/Havok-X86)
- Claude (Anthropic), współautor: kod napisany w [Claude Code](https://claude.com/claude-code)

## Autostart

Programy uruchamiane po zalogowaniu ustawia się w **Panel sterowania → Autostart**, w menu **Start → Programy → Autostart** albo prawym przyciskiem na programie w menu Start (**Uruchamiaj po zalogowaniu**). Można dodać zainstalowany program lub własne polecenie. Wpisy RosWay są w `~/.config/rosway/autostart` i nie działają w innych pulpitach. Wpisy zakładane przez same programy (`~/.config/autostart`) też są na liście; te, które istniały wcześniej, są na początku wyłączone.

## Styl LiberNT (domyślny)

**Ekran → Wygląd** ma motywy **W stylu LiberNT (ciemny)** i **(jasny)**: zaokrąglone okna, płaskie kontrolki i pasek zadań z ikonami programów, dwuwierszowym zegarem, dzwonkiem powiadomień i linią „pokaż pulpit”. Sam pasek można też włączyć przy innym motywie okien: **Pasek zadań → Właściwości → Motyw paska**. Pasek pokazuje rozmytą tapetę; okien pod nim nie widać. Nowe konta zaczynają z wersją ciemną; kto już używał RosWay, zachowuje swój motyw.

Ikona na pasku tytułowym: kliknięcie otwiera menu okna, dwuklik zamyka okno.

Kolory i wymiary pochodzą z motywów [LiberNT](https://github.com/LiberNT/LiberNT) (GPL-2.0-or-later, projekt wyglądu: Earzu Chan), a symbole z [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) (MIT, `assets/liber/LICENSE-Fluent`). RosWay nie jest związany z projektem LiberNT i nie używa jego logo.

## Ikony pulpitu

Prawy przycisk na pulpicie → **Widok** zmienia wielkość ikon (małe, średnie, duże) i je ukrywa; wielkość zmienia też Ctrl + kółko myszy. W **Ekran → Pulpit → Dostosuj pulpit** można dodatkowo ukryć osobno Mój komputer, Moje dokumenty i Kosz.

## Skróty `.desktop` z internetu

Plik `.desktop` może uruchomić dowolne polecenie. Skróty zainstalowanych programów działają od razu, a przy każdym innym RosWay pokazuje całe polecenie i pyta o zgodę.

## Eksplorator w stylu Files

**Panel sterowania → Eksplorator plików** (albo **Widok → Układ w stylu Files** w Eksploratorze) zamienia okno folderów z ReactOS na układ znany z [Files](https://github.com/files-community/Files): karty, przypięte foldery i dyski z boku, ścieżka z okruszków, pasek poleceń, miniatury, wyszukiwanie w podfolderach, okienko informacji i strona główna. Sam Files działa tylko w Windows (WinUI 3), więc RosWay odtwarza jego wygląd własnym kodem; ikony pochodzą z Files (MIT, `assets/files/LICENSE-Files`). Karty leżą w belce okna; jej kolory i przyciski pochodzą z motywu ramek. Przejścia między folderami i kartami są animowane w częstotliwości odświeżania ekranu; wyłącza je opcja animacji we Właściwościach ekranu. Skróty: Ctrl+T, Ctrl+W, Ctrl+Tab, Ctrl+L, Ctrl+F, Ctrl+H.

## Tapety wideo

W **Ekran → Pulpit → Przeglądaj** można wybrać film (MP4, WebM, MKV). Gra w pętli, bez dźwięku, i zatrzymuje się, gdy zasłania go okno. Potrzebne są pakiety `gstreamer1.0-plugins-good` i `gstreamer1.0-libav`.

**Animowane tapety…** (w tym samym oknie albo w Panelu sterowania) to przeglądarka tapet ze strony [motionbgs.com](https://motionbgs.com): wyszukiwanie, kategorie, podgląd i pobieranie w HD lub 4K. RosWay nie jest z nią powiązany, a prawa do tapet należą do ich autorów.

## Panel boczny

Wskaźnik w prawym górnym rogu ekranu pokazuje kwadrat, a kliknięcie kwadratu wysuwa panel na wzór paska funkcji z Windows 8. Na górze ma zakładki **Szybkie ustawienia** (sieć, Bluetooth, „Nie przeszkadzać”, ciemne programy, zrzut ekranu, blokada, zamykanie systemu, głośność i jasność, a niżej gadżety dodawane przyciskiem **Dodaj**: zegar, kalendarz, obciążenie komputera, notatka i Home Assistant) i **Powiadomienia** (10 ostatnich, do czasu wylogowania). Zamyka go Esc albo kliknięcie obok; wyłącza się go w **Pasek zadań → Właściwości → Motyw paska**.

Kafelek **Dodaj** włącza edycję szybkich ustawień: można dołożyć kolejne opcje (mikrofon, „Nie usypiaj”, uśpienie, mikser i inne), dowolny program albo urządzenie z Home Assistant, a zbędne kafelki usunąć.

Gdy coś gra w przeglądarce, Spotify, VLC albo innym programie z obsługą MPRIS, na dole panelu pojawia się odtwarzacz: okładka, tytuł, przewijanie, poprzedni i następny utwór, pauza, odtwarzanie losowe i powtarzanie. Kliknięcie tytułu pokazuje okno programu.

Gadżet **Home Assistant** steruje światłami, gniazdkami, roletami, ogrzewaniem i scenami oraz pokazuje czujniki. Potrzebuje adresu serwera i tokenu długoterminowego (profil → Zabezpieczenia); token trafia do pęku kluczy, a nie do pliku ustawień.

## Motyw Materia i ikony Papirus

**Ekran → Wygląd** ma motywy **Materia** i **Materia Dark** wzorowane na [materia-theme](https://github.com/nana-4/materia-theme) oraz wybór ikon: ReactOS albo [Papirus](https://github.com/PapirusDevelopmentTeam/papirus-icon-theme). Ikony systemowe Papirus są w zestawie; ikony pozostałych programów pochodzą z pakietu `papirus-icon-theme`, który RosWay proponuje zainstalować. Jeśli jest pakiet `materia-gtk-theme`, obejmują one też programy GTK.

## Licencje

RosWay zawiera zasoby [ReactOS](https://github.com/reactos/reactos) na licencji GPL (`LICENSE`, `assets/licenses/`) i motywy [RetroBar](https://github.com/dremin/RetroBar) na licencji Apache 2.0 (`assets/retrobar/LICENSE-RetroBar`). Czcionki mają własne licencje w `assets/licenses/fonts/`. Motyw Materia korzysta z kolorów i wymiarów [materia-theme](https://github.com/nana-4/materia-theme) (GPL-2.0), a ikony w `assets/papirus/` pochodzą z [Papirus](https://github.com/PapirusDevelopmentTeam/papirus-icon-theme) (GPL-3.0, `assets/papirus/LICENSE-Papirus`).
