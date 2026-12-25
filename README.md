# Atom Desktop Environment (AtomDE)

A ReactOS-style desktop for Wayland: taskbar, Start menu, Explorer, Control Panel, Notepad, Paint, Minesweeper and more. It runs on the [labwc](https://github.com/labwc/labwc) compositor, is written in C++ and Qt 6, and installs as an additional session next to GNOME, KDE or any other desktop.

![AtomDE with the Start menu and Explorer open](docs/desktop.jpg)

This is neither ReactOS nor Wine: Windows programs (.exe) do not run. The project is not affiliated with the ReactOS team.

**This project was vibe coded**: the code was written by Claude (Anthropic) in [Claude Code](https://claude.com/claude-code), following ideas, directions and testing by [Havok-X86](https://github.com/Havok-X86).

*Formerly RosWay, FireDesktop and Firesktop. The package, the `rosway` command and the settings folders keep the old name so that updates continue to work.*

| | |
|---|---|
| ![Windows 10-style Start menu with tiles](docs/start-menu.jpg) | ![Search in the Windows 10-style Start menu](docs/start-search.jpg) |
| ![Control Panel in the Windows 11 layout](docs/control-panel.jpg) | ![Side panel with quick settings and gadgets](docs/side-panel.jpg) |
| ![The Classic theme with Control Panel and Calculator](docs/classic.jpg) | ![Theme page of the setup wizard](docs/setup-wizard.jpg) |
| ![Choosing the style of Explorer, Control Panel and the Start menu](docs/styles.jpg) | ![Screen Recorder](docs/screen-recorder.jpg) |
| ![Open with: choosing a program for a file type](docs/open-with.jpg) | ![Overview of three virtual desktops](docs/virtual-desktops.jpg) |
| ![Live previews of windows above the taskbar](docs/taskbar-preview.jpg) | ![Calendar opened from the taskbar clock](docs/calendar.jpg) |

## Installation

AtomDE supports **Ubuntu 26.04** (64-bit) only.

### .deb package

Download the `ubuntu26.04` file from [Releases](../../releases), then run this in the folder you saved it to:

```bash
sudo apt install ./rosway_2.2.0.1_ubuntu26.04_amd64.deb
```

Log out and choose the **AtomDE** session on the login screen. The package fits only this Ubuntu release, because it uses the private API of its Qt version. If apt wants to remove AtomDE after a Qt update, build it from source instead.

### From source

Run this as a regular user (the installer asks for the sudo password itself):

```bash
./instaluj.sh
```

Then log out and choose the **AtomDE** session on the login screen. The installer gets packages from the Ubuntu repositories and compiles the program on your computer, so it needs an internet connection and a few minutes.

Other systems are not supported: older Ubuntu releases and Linux Mint have a Qt that is too old. The installer checks the system before it changes anything.

Options: `--check` (show the packages, install nothing), `--yes` (no questions), `--no-animations`.

### Removing

The .deb package: `sudo apt remove rosway`. An installation from source:

```bash
./odinstaluj.sh
```

## First start

A wizard styled after the ReactOS installer asks for the interface language, the language of programs, the keyboard layout, the time zone and clock, and the theme. The interface is available in English (the default) and Polish. You can open the wizard again from Control Panel.

New accounts start with the dark LiberNT-style theme and Papirus icons. If you already used an earlier version, your language, theme and icons stay as they were.

## Desktop

- The **taskbar** can be at the bottom, top, left or right: right-click it to choose the position, or drag it when it is unlocked.
- **Virtual desktops** with an overview like Mission Control in macOS: **Win+Tab**, or a click on the button that appears when the pointer touches the top left corner of the screen, shows all desktops and live previews of the windows. Drag a window onto another desktop, add desktops with **+** and close them with **×**. **Win+Ctrl+Left/Right** switches desktops. A program that goes full screen gets its own desktop: the desktop freezes, fades to black and comes back with the program in place. When the program leaves full screen, it fades back to the desktop it came from (single monitor only; can be turned off in Control Panel → Personalization). Live previews need the patched labwc; without it the overview shows icons.
- **Alt+Tab** shows the ReactOS switcher or **Flip 3D** as in Windows 7, with live window previews in perspective. Turn it on in Display → Appearance → Effects. It needs the patched labwc (included in the Ubuntu 26.04 package, or built by `tools/build-labwc.sh`).
- **Desktop icons**: right-click the desktop → **View** to change their size or hide them. Ctrl + mouse wheel also changes the size.
- **Title bar icon**: a click opens the window menu, a double-click closes the window.
- **Taskbar buttons** can be dragged into any order, pinned and running programs alike. The order of pinned programs is remembered.
- **Taskbar previews**: rest the pointer on a taskbar button to see live pictures of its windows, as in Windows 10. Click a picture to switch to that window, or close the window with **×**. Turn it off in Control Panel. The pictures need the patched labwc.
- **Clock and calendar**: click the clock on the taskbar for a Windows 10-style calendar. Scroll through the months, click the month name to pick a month or year, and click the date to return to today.
- **Default styles**: a new account starts with the Earzu Dark theme, the Files-style Explorer, the Windows 11-style Control Panel, the Windows 10-style Start menu and the Windows Terminal-style terminal. The ReactOS versions are one click away in Control Panel → **Choose a style**. Updating keeps the styles of an existing account.
- **Start menu styles**: Control Panel → **Choose a style** switches between the ReactOS menu and a Windows 10-style one with an app list, letter jump, search, and tiles you can drag, resize and group. Tiles are stored in `~/.local/share/rosway/start10.json`.
- **Startup programs** are managed in Control Panel → **Startup**, or by right-clicking a program in the Start menu. Entries made by other programs (`~/.config/autostart`) are listed too; those that existed before are off at first.

## Themes and icons

**Display → Appearance** offers:

- **LiberNT style**, dark and light: rounded windows, flat controls and a taskbar with program icons. Colors and sizes come from the [LiberNT](https://github.com/LiberNT/LiberNT) themes.
- **Classic** with its color schemes, and the ReactOS themes **Lautus**, **Lunar** and **Mizu**.
- **Materia** and **Materia Dark**, modelled on [materia-theme](https://github.com/nana-4/materia-theme).
- Icons: [Papirus](https://github.com/PapirusDevelopmentTeam/papirus-icon-theme) or ReactOS. Icons of other programs come from the `papirus-icon-theme` package.

## Explorer and Control Panel styles

**Control Panel → Choose a style** sets the look of each one separately:

- **Explorer**: the ReactOS window, or a layout modelled on [Files](https://github.com/files-community/Files) with tabs, pinned folders, a breadcrumb path, thumbnails, search and a home page. 3D models (STL, 3MF, OBJ, PLY, OFF) get thumbnails, and the info pane shows a preview you can rotate and zoom. Rest the pointer on a model or picture and it grows to 4 × 4 tiles; models slowly turn. **Extract here** unpacks ZIP, 7z, RAR, TAR, ISO and similar archives with one click, never overwrites existing files and leaves nothing behind if you cancel. Shortcuts: Ctrl+T, Ctrl+W, Ctrl+Tab, Ctrl+L, Ctrl+F, Ctrl+H.
- **Open with**: right-click a file in Explorer or on the desktop to open it in another program, as in Windows 10. **Choose another app** lists suitable programs, then all installed ones, and lets you pick any program from the disk. **Always use this app** makes it the default for that file type, also for other programs (saved in `~/.config/mimeapps.list`). The default is shown in the file's Properties and can be changed there.
- **Terminal**: an alternative to Command Prompt modelled on [Windows Terminal](https://github.com/microsoft/terminal): tabs in the title bar, split panes, its color schemes and shortcuts, search, clickable links and a settings page. Choose it in Control Panel → **Choose a style**. Shortcuts: Ctrl+Shift+T, Ctrl+Shift+W, Ctrl+Shift+F, Alt+Shift+Plus, Alt+Shift+Minus, Ctrl+comma.
- **Control Panel**: a folder of icons as in ReactOS, or a window modelled on Windows 11 Settings with categories, search and switches.

## Side panel

Move the pointer to the top right corner of the screen and click the square that appears below it. The corner itself still belongs to the window, so a click there closes a maximized one. The panel has:

- **Quick settings**: network, Bluetooth, do not disturb, dark apps, screenshot, screen recording, lock, shutdown, volume and brightness. **Add** lets you add or remove tiles, including programs and Home Assistant devices.
- **Options for each tile**: right-click a tile to open its options across the whole panel: Wi-Fi networks and VPN, volume of each program and device selection, Bluetooth devices, power timeouts, timed do not disturb and more.
- **Programs in the panel**: a pinned program can run in its own window or inside the side panel (right-click its tile). The panel is then 30% wider (drag its left edge to change the width, remembered for each program), the program fills its whole height and stays above other windows. The handle on the left edge hides it, returns to the tiles, moves the program to its own window or closes it.
- **Drag a window into the panel**: while you drag a window, a square appears in the top right corner of the screen. Drop the window there to dock it in the panel. This lasts until you move it back to its own window or close it. Windows that cannot be resized do not fit the panel, so they get a red **×** near the corner instead. GTK programs show a warning that they may not look their best there. Windows that draw their own title bar (GTK programs, Firefox) and the red × need the patched labwc.
- **Easy mode** (Control Panel, Personalization or Taskbar): a left click on a tile opens its options and a right click switches it.
- **Volume indicator**: the volume keys on the keyboard show a small bar in the top right corner of the screen for a moment, an idea from the Nintendo Switch.
- **System icons on the taskbar** (network, Bluetooth, battery, brightness, volume, notifications) open their page in this panel. If the side panel is turned off, they show their own menus.
- **Gadgets**: clock, calendar, computer load, note and **Home Assistant** (lights, sockets, blinds, heating, scenes and sensors). Home Assistant needs the server address and a long-lived access token; the token is stored in the keyring, not in the settings file.
- **Notifications**: the last 10, kept until you log out.
- A **media player** that appears only while something is playing in a program with MPRIS support.

## Video wallpapers

**Display → Desktop → Browse** accepts videos (MP4, WebM, MKV). They loop without sound and pause when a window covers them. This needs the `gstreamer1.0-plugins-good` and `gstreamer1.0-libav` packages.

**Animated Wallpapers** browses and downloads wallpapers from [motionbgs.com](https://motionbgs.com). AtomDE is not affiliated with that site, and the wallpapers belong to their authors.

Animated wallpapers and effects (animations, Flip 3D) need a graphics card with Vulkan support. Without it, their buttons are greyed out and a balloon explains why. `rosway vulkan-test` checks the support.

## Drives and pictures

- **My Computer** shows connected drives, including unmounted ones. A double-click mounts and opens a drive, and asks for the password if it is encrypted (LUKS). Removable drives mount by themselves; you can turn this off in the drive's menu.
- **Screen Recorder** saves the entire screen or a selected area to an MP4 file, with computer sound, the microphone or both. Start and stop it with the **Record screen** tile in the side panel or the red icon next to the clock; right-click the tile for options.
- **Night light** warms the screen colors: a tile in the side panel, with a schedule by hours or sunset in Display Properties. It needs a compositor and monitor output with gamma control.
- **Printers** (CUPS): Control Panel → **Printers and Faxes** has the queue, default printer, test page and a wizard that finds printers on the network. Notepad, Paint and the picture viewer print directly.
- **Web apps**: **Microsoft 365** (Word, Excel, Outlook, Teams…) and **iCloud** (Pages, Photos, Notes, Mail, Drive…) with **Apple Music** run in windows of their own on a built-in Chromium engine (Qt WebEngine), independent of the browsers you use, and stay signed in. Choose them in Control Panel.
- **Picture and Fax Viewer** opens pictures: next and previous, zoom (Ctrl + mouse wheel), rotation, slide show (F11) and printing.

## Updates and safety

- Control Panel → **Mouse** turns on natural scrolling for the mouse and the touchpad. The Windows 11 layout has the same switch under Bluetooth & devices.
- Control Panel → **Automatic Updates** checks for new AtomDE versions on GitHub and new apt, Snap and Flatpak packages, which you can select and install there. Nothing is installed without your consent and the administrator password, and a downloaded file must match its SHA-256 checksum.
- A `.desktop` file can run any command. Shortcuts of installed programs start right away; for any other one, AtomDE shows the full command and asks first.

## Troubleshooting

- Session logs: `$XDG_RUNTIME_DIR/rosway.log` and `$XDG_RUNTIME_DIR/rosway-labwc.log`.
- A locked screen can be unlocked from a console (Ctrl+Alt+F3): `pkill -USR1 -f '^rosway lock'`.

## Source code

- `src/` – the shell and programs (a single executable, `rosway`)
- `assets/` – themes, icons, cursors, sounds, fonts and window texts from ReactOS, and taskbar themes from RetroBar
- `assets/lang/`, `assets/rc/en/` – the English version; texts in the code are in Polish and serve as translation keys
- `data/` – labwc configuration, session, PAM, shortcuts and the labwc patch
- `mcp/` – an MCP server for live changes from Claude Code
- `tools/` – asset extraction, building labwc, packaging

Manual build: `cmake -S . -B build -G Ninja && cmake --build build`.

## Authors

- [Havok-X86](https://github.com/Havok-X86)
- Claude (Anthropic), co-author: the program was vibe coded in [Claude Code](https://claude.com/claude-code)

## Licenses

- [ReactOS](https://github.com/reactos/reactos) assets: GPL (`LICENSE`, `assets/licenses/`)
- [RetroBar](https://github.com/dremin/RetroBar) taskbar themes: Apache 2.0 (`assets/retrobar/LICENSE-RetroBar`)
- [LiberNT](https://github.com/LiberNT/LiberNT) colors and sizes: GPL-2.0-or-later, design by Earzu Chan. AtomDE is not affiliated with LiberNT and does not use its logo.
- [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons): MIT (`assets/liber/LICENSE-Fluent`)
- [Windows Terminal](https://github.com/microsoft/terminal) color schemes: MIT (`assets/licenses/COPYING.WindowsTerminal`)
- [Files](https://github.com/files-community/Files) icons: MIT (`assets/files/LICENSE-Files`)
- [materia-theme](https://github.com/nana-4/materia-theme) colors and sizes: GPL-2.0
- [Papirus](https://github.com/PapirusDevelopmentTeam/papirus-icon-theme) icons: GPL-3.0 (`assets/papirus/LICENSE-Papirus`)
- Fonts and wallpapers have their own licenses in `assets/licenses/fonts/` and `assets/wallpaper/README.txt`
