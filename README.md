# Arento OS

**Drop the €300 license.** A free, open-source, familiar desktop environment built from scratch in **C++17 / Qt6** on top of **Linux**, with built-in Wine support for running `.exe` applications.

![Arento OS Desktop & Quick Settings](docs/desktop-quicksettings.png)

## Features (v0.2-alpha)

- **Modern Desktop & Taskbar**: Centered taskbar with Weather/Widgets pill on the left, Start button, dedicated Search bar, Task View, pinned icon-only apps with active indicator pills, **live X11/EWMH external window tracking** (Firefox, Terminal, Wine `.exe` apps appear on the taskbar), and a complete system tray on the right (hidden icons `^`, keyboard layout switcher, unified Wi-Fi/Volume/Battery pill, Clock + Notifications, and Show Desktop).
- **Start Menu & Dedicated Search**: 6-column pinned apps grid, recent files, category view, companion mobile-device panel, power menu, and live app search.
- **Quick Settings (Real Hardware Backends)**: Page 1 & Page 2 toggle tiles with live **Wi-Fi** (`nmcli` scan & connect), **Bluetooth** (`bluetoothctl`), **Night Light** (`xrandr` warm gamma), **Airplane Mode**, Accessibility, Live Captions, Nearby Share, Cast, Project, Power Saver, and Sound Output selector.
- **Notifications & Calendar**: Stacked Notification Center + Calendar flyout with a working **Focus Timer**.
- **Built-in Window Manager & Apps**: Custom frameless window frames (drag, resize, minimize, maximize), **File Explorer** (with golden folder icons and Wine `.exe` / `.msi` launch support), **Settings** (Home dashboard, System info, Light/Dark theme switch, custom wallpapers, Display & Sound), **Task Manager** (`Ctrl+Shift+Esc` — live CPU, RAM, process list & End Task), **Notepad**, and **Calculator**.
- **Bootable ISO Builder**: Build your own bootable `arento-os-amd64.iso` with `sudo ./iso/build-iso.sh`.
- **100% Original Assets**: Custom-drawn Fluent vector icons and original HD 3D bloom wallpaper — zero proprietary system files.

### Screenshots

| Start Menu | File Explorer |
|---|---|
| ![Start Menu](docs/startmenu.png) | ![File Explorer](docs/explorer.png) |

## Quick Install (Debian / Ubuntu / Linux Mint)

```bash
git clone https://github.com/YorreSaerens/arento-os.git
cd arento-os
chmod +x install.sh
./install.sh
```

Then log out and select **Arento OS** on your login screen.

## Manual Build

```bash
sudo apt install build-essential cmake qt6-base-dev libqt6svg6 openbox xfce4-terminal dbus-x11 wine
cmake -S . -B build
cmake --build build -j
./build/arento
```

## Build a Bootable Live ISO

On Debian or Ubuntu, you can build a bootable `arento-os-amd64.iso` (ready for VirtualBox or a USB stick):

```bash
chmod +x iso/build-iso.sh
sudo ./iso/build-iso.sh
```

## Roadmap

- [x] Desktop, taskbar, Start Menu, Search, Widgets, Quick Settings, Notifications & Calendar + Focus Timer
- [x] Custom window frames, File Explorer (with Wine `.exe` support), Settings, Task Manager, Notepad, Calculator
- [x] Standalone lightweight X11 session (`openbox` + `arento`)
- [x] Live hardware backends for Wi-Fi (`nmcli`), Bluetooth (`bluetoothctl`), and Night Light (`xrandr`)
- [x] External X11 windows (Firefox, Terminal, Wine apps) integrated on the taskbar via EWMH (`_NET_CLIENT_LIST`)
- [x] Light / Dark taskbar theme switcher in Settings
- [x] Bootable live ISO builder (`iso/build-iso.sh`)
- [ ] Full dark-mode propagation across all popups & apps
- [ ] Pre-built GitHub Releases `.iso` downloads

## Disclaimer & License

Arento OS is an independent, free and open-source Linux desktop project licensed under the [GNU General Public License v3.0](LICENSE) — © 2026 Yorre Saerens. All derivative works must remain free and open source. This project contains no code, assets, or trademarks from Microsoft and is not affiliated with Microsoft Corporation.
