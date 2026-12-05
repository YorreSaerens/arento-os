# Arento OS

**Drop the €300 license.** A free, open-source, familiar desktop environment built from scratch in **C++17 / Qt6** on top of **Linux**, with built-in Wine support for running `.exe` applications.

![Arento OS Desktop & Quick Settings](docs/desktop-quicksettings.png)

## Features (v0.1-alpha)

- **Modern Desktop & Taskbar**: Centered taskbar with Weather/Widgets pill on the left, Start button, dedicated Search bar, Task View, pinned icon-only apps with active indicator pills, and a complete system tray on the right (hidden icons `^`, keyboard layout switcher, unified Wi-Fi/Volume/Battery pill, Clock + Notifications, and Show Desktop).
- **Start Menu & Dedicated Search**: 6-column pinned apps grid, recent files, category view, companion mobile-device panel, power menu, and live app search.
- **Quick Settings (with Subpages)**: Page 1 & Page 2 toggle tiles (Wi-Fi, Bluetooth, Airplane Mode, Night Light, Mobile Hotspot, Accessibility, Live Captions, Nearby Share, Cast, Project, Power Saver) plus interactive subpages and a Sound Output selector.
- **Notifications & Calendar**: Stacked Notification Center + Calendar flyout with a working **Focus Timer**.
- **Built-in Window Manager & Apps**: Custom frameless window frames (drag, resize, minimize, maximize), **File Explorer** (with golden folder icons and Wine `.exe` / `.msi` launch support), **Settings** (Home dashboard, System info, Personalization with custom wallpapers, Display & Sound), **Notepad**, and **Calculator**.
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

## Roadmap

- [x] Desktop, taskbar, Start Menu, Search, Widgets, Quick Settings, Notifications & Calendar + Focus Timer
- [x] Custom window frames, File Explorer (with Wine `.exe` support), Settings, Notepad, Calculator
- [x] Standalone lightweight X11 session (`openbox` + `arento`)
- [ ] Live hardware backends for Wi-Fi (`nmcli`), Bluetooth (`bluetoothctl`), and Night Light
- [ ] External X11 windows (Firefox, Terminal, Wine apps) integrated on the taskbar via EWMH (`_NET_CLIENT_LIST`)
- [ ] Light / Dark mode switcher in Settings
- [ ] Bootable live ISO builder (`live-build`)

## Disclaimer & License

Arento OS is an independent, free and open-source Linux desktop project licensed under the [GNU General Public License v3.0](LICENSE) — © 2026 Yorre Saerens. All derivative works must remain free and open source. This project contains no code, assets, or trademarks from Microsoft and is not affiliated with Microsoft Corporation.
