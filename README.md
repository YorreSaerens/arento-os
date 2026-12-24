<div align="center">

<img src="assets/arento-logo.svg?v=2" alt="Arento OS Logo" width="96" height="96" />

# Arento OS

**A free, open-source, Windows 11-inspired desktop environment built from scratch in C++17 & Qt6 on Debian Linux.**  
*Zero ads · Zero telemetry · No forced cloud account · Built-in Wine, Flatpak, Game Bar, PowerToys & Crash Watchdog.*

[![Build & Test](https://github.com/YorreSaerens/arento-os/actions/workflows/build.yml/badge.svg)](https://github.com/YorreSaerens/arento-os/actions/workflows/build.yml)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-blue.svg)](LICENSE)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)](CMakeLists.txt)
[![Qt6](https://img.shields.io/badge/Qt-6%20Widgets%20%2B%20DBus-41CD52?logo=qt&logoColor=white)](CMakeLists.txt)
[![Platform](https://img.shields.io/badge/Linux-Debian%2012%20(X11)-A81D33?logo=debian&logoColor=white)](iso/build-iso.sh)

<br/>

![Arento OS Desktop with Acrylic Blur & Start Menu](docs/acrylic-start.png?v=2)

</div>

---

## ✨ Why Arento OS?

Many people want to leave behind expensive licenses, forced Microsoft accounts, ads in the Start Menu, and background telemetry — without giving up the clean, familiar desktop workflow they already love.

**Arento OS** is an independent, **100% open-source (GPLv3)** desktop shell written natively in **C++17 / Qt6** on top of **Debian 13 Linux**, with original custom-drawn Fluent vector icons, real Acrylic/Mica translucency, and deep native Linux hardware integration.

---

## 🤝 Looking for contributors

Arento OS is built by one developer — and it does not have to stay that way.
**We are actively looking for contributors.**

You do not need operating-system experience to help. Arento is a working
Windows 11-inspired desktop shell on Debian Linux, written in C++17 and Qt6,
so you can build it today and fix or improve something visible tomorrow.

Help is especially welcome with:

- **C++17 / Qt6 development** — shell, File Explorer, Settings and built-in apps
- **Testing** — trying the ISO or `.deb` in a VM and reporting what breaks
- **Documentation & translation** — guides, screenshots and language files
- **Accessibility** — keyboard navigation, screen-reader labels and contrast
- **Design feedback** — comparing flows with what desktop users expect

New here? Start with an issue labelled
[`good first issue`](https://github.com/YorreSaerens/arento-os/issues?q=is%3Aopen+label%3A%22good+first+issue%22),
then read [CONTRIBUTING.md](CONTRIBUTING.md) for build instructions and
pull-request guidelines.

Questions before your first pull request are welcome — open an issue or join
the community chat: **[Discord](https://discord.gg/MRHa6bsayJ)**.

---

## 📸 Visual Tour (Live VM Screenshots)

| Tabbed File Explorer & Live Preview (`Alt+P`) | Arento Store v3 (Flathub + Screenshots + Permissions) |
| :---: | :---: |
| ![File Explorer Preview](docs/explorer-preview.png?v=2) | ![Arento Store v3](docs/store-v3-detail.png?v=2) |

| Arento Game Bar (`Win+G`) & Wine `.exe` Compat | Settings & Wi-Fi Hotspot QR Code |
| :---: | :---: |
| ![Arento Game Bar](docs/gamebar.png?v=2) | ![Hotspot QR](docs/network-hotspot-qr.png?v=2) |

| Arento Security Center & UAC Dialog | Arento Update (APT + Flatpak + LVFS Firmware) |
| :---: | :---: |
| ![Security & UAC](docs/security-uac.png?v=2) | ![Arento Update](docs/arento-update.png?v=2) |

| First-Boot 6-Step OOBE Wizard | Built-in Accessibility (Magnifier, Touch OSK, Captions) |
| :---: | :---: |
| ![OOBE v2](docs/oobe-v2.png?v=2) | ![Accessibility Tools](docs/accessibility-tools.png?v=2) |

| PowerToys Color Picker (`Win+Shift+C`) | Clipboard History v2 (`Win+V`) & Emoji/Kaomoji (`Win+.`) |
| :---: | :---: |
| ![Color Picker](docs/powertoys-colorpicker.png?v=2) | ![Emoji Picker v2](docs/emoji-picker-v2.png?v=2) |

---

## 🚀 Feature Highlights

### 1. Window Manager, Compositor & Fluent Visuals
- **Real Acrylic / Mica Frosted Glass** (`src/acrylic.cpp`) with 3-pass Gaussian blur + subtle noise grain across Taskbar, Start Menu, Quick Settings, Search, Widgets, Snap Overlays, Game Bar, and OSD.
- **60fps Window Animations**, **Top-of-Screen 5-Layout Snap Bar**, **Snap Assist**, **Snap Groups**, **Aero Shake**, **Virtual Desktops**, and **Multi-Monitor** support (`src/snapoverlays.cpp`, `src/winwindow.cpp`).
- **System-wide Light/Dark Theme Sync** across GTK3, GTK4, `xdg-desktop-portal` (Firefox, Chrome, Electron, ONLYOFFICE, GIMP), Qt5/Qt6 (`qt5ct`/`qt6ct`), and Openbox.

### 2. Tabbed File Explorer (Windows 11 Parity)
- **Tabs** (`Ctrl+T` / `Ctrl+W` / middle-click), **Live Preview & Details Pane (`Alt+P`)** (images, text/code, PDF), **Photo Timeline Gallery (`gallery://`)**, and **Network & Cloud (`network://` — SMB/SFTP/Nextcloud)**.
- **Chunked Copy/Move Progress Dialog** with live MB/s sparkline, Pause/Cancel, Conflict resolution, **`Ctrl+Z` Undo**, `.7z`/`.rar` extraction, **`.iso` mounting**, USB **Safe Eject**, and **Content Search**.

### 3. Taskbar, Start Menu, Universal Search & Native Notifications
- **Taskbar** with live X11/EWMH external window tracking, **Jump Lists**, **Drag & Drop**, unread **Notification Badges**, **Per-App Volume Mixer (`pactl`)**, and **MPRIS2 Media Controls**.
- **Native D-Bus `org.freedesktop.Notifications` server** (`Qt6::DBus`) + Notification Center & Focus Timer.
- **Universal Search** with **Inline Calculator**, **Unit/Currency Converter**, files & apps, plus Acrylic **Live Widgets** (CPU/RAM telemetry & persistent To-Do list).

### 4. Built-in Out-of-the-Box Apps
- **Snipping Tool v2 (`Win+Shift+S`)** with region capture, pen/highlighter editor, MP4 screen recording & `tesseract` OCR.
- **Tabbed Notepad v2** (Markdown preview, Find/Replace, session restore), **Multi-Mode Calculator v2** (Standard / Scientific / Programmer HEX-DEC-OCT-BIN / Units), **Task Manager (`Ctrl+Shift+Esc`)**, **Photos**, **Paint**, **Clock**, **Sticky Notes**, **Sound Recorder**, **Disk Manager**, **Camera**, and **Arento Terminal**.

### 5. Arento Store v3 & Gaming (`.exe` / `.msi`)
- **Arento Store v3**: Live Flathub catalog with official 128×128 icons, screenshots carousel, version/size metadata, Flatseal-style **Sandbox Permissions**, download queue, auto-updates, and local **`.deb` / `.AppImage` / `.exe` / `.msi`** installer.
- **Arento Game Bar (`Win+G`)**: Live CPU/RAM/Controller HUD, GameMode, MangoHud FPS toggle, 60fps MP4 capture, and **isolated Wine/DXVK/VKD3D-Proton `.exe` prefixes**.

### 6. Hardware, Security, Recovery, Networking & Accessibility
- **Driver Manager** (`lspci -nnk` GPU/Wi-Fi/Audio + PipeWire/CUPS/SANE bundles), **Frosted Acrylic Volume/Brightness OSD**, and **80% Laptop Battery Charge Limit**.
- **Arento Security Center** (UFW Firewall via **Windows 11-style UAC dialog**, ClamAV scanner, AppArmor/Flatpak Sandbox, LUKS2/TPM 2.0 detection, and live **Taskbar Mic/Camera Privacy Dots**).
- **Arento Update & Recovery** (APT/Kernel + Flatpak + LVFS Firmware `fwupd`, automatic **Timeshift/Btrfs Snapshots**, `rsync` USB/NAS File History Backup, and Factory Reset).
- **Network, VPN & Remote Desktop**: Wi-Fi scanner, **Hotspot with live QR code**, Metered Connections, **Cloudflare/Quad9 DNS-over-TLS**, **WireGuard (`.conf`) & OpenVPN (`.ovpn`)** client + Quick Settings tile, and **RDP/VNC/RustDesk** remote access.
- **Accessibility & i18n**: Live **Magnifier (`Win` + `+`/`-`)**, **Touch On-Screen Keyboard (`Win+Ctrl+O`)**, **Live Captions (`Win+Ctrl+L`)**, **Color Blindness Filters**, **High Contrast Themes**, Orca screen reader, **Emoji/Kaomoji/Symbols Picker v2 (`Win+.`)**, and display language switcher.
- **Built-in PowerToys**: **Color Picker (`Win+Shift+C`)**, **Always on Top (`Win+Ctrl+T`)**, **Image Resizer**, **PowerRename**, and **Clipboard History v2 (`Win+V` — Text + Images + Pinning + Plain-Text Paste `Ctrl+Shift+V`)**.

### 7. Boot Experience, Installer, OTA Packaging & Watchdog
- **Silent Plymouth Boot Splash** + **Dark GRUB2 Theme** + **Calamares Installer** (Dual-Boot, Btrfs, LUKS2, **UEFI Secure Boot**) + **6-Step OOBE Wizard**.
- **Crash-Recovery Watchdog** (`session/arento-session`) restarts the shell in **< 1 second** without closing open user applications.
- **OTA `.deb` & APT Repository scripts** (`packaging/build-deb.sh`, `packaging/publish-apt-repo.sh`) + automated **CTest headless UI regression suite** in GitHub Actions.

---

## 🗺️ Roadmap

Arento OS is under active development. The current focus is stability and
making the project easier for new contributors to join.

### Now
- Stabilise the shell, lock screen, File Explorer and built-in apps
- Fix known split-view and screenshot issues
- Add labelled `good first issue` tasks and contributor documentation
- Keep CI green with headless UI and core tests

### Next
- Improve Wayland/X11 parity across shell components
- Polish the installer, first-boot experience and update flow
- Expand accessibility and translation coverage
- Publish regular test builds for VM feedback

### Later
- Grow a small contributor community around the project
- Broaden hardware and gaming compatibility testing
- Prepare a public beta once installation and recovery are dependable

Want to influence the direction? Open an issue with your use case — concrete
reports from real desktops and virtual machines are especially valuable.

---

## ⌨️ Keyboard Shortcuts

| Shortcut | Action | Shortcut | Action |
| :--- | :--- | :--- | :--- |
| `Win` | Open Start Menu | `Win + G` | Arento Game Bar HUD |
| `Win + E` | File Explorer | `Win + Shift + S` | Snipping Tool v2 (Region + OCR) |
| `Win + I` | Settings | `Win + Shift + C` | PowerToys Color Picker (HEX/RGB/HSL) |
| `Win + V` | Clipboard History v2 | `Ctrl + Shift + V` | Paste as Plain Text |
| `Win + .` | Emoji, Kaomoji & Symbols v2 | `Win + Ctrl + T` | Always on Top (Pin Window) |
| `Win + L` | Lock Screen | `Win + +` / `Win + -` | Screen Magnifier Zoom In / Out |
| `Win + Left / Right / Up` | Snap Window / Maximize | `Win + Ctrl + O` | Touch On-Screen Keyboard |
| `Ctrl + Win + Left / Right` | Switch Virtual Desktops | `Ctrl + Shift + Esc` | Task Manager |

---

## 🛠️ Quick Install & Build (Debian 13 / Ubuntu 24.04)

### Build & Run Locally
```bash
sudo apt update
sudo apt install -y build-essential cmake qt6-base-dev libqt6svg6 libx11-dev \
    openbox picom xdotool wmctrl flatpak wine

git clone https://github.com/YorreSaerens/arento-os.git
cd arento-os
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

# Run automated headless UI & core tests
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure

# Launch Arento OS
./build/arento
```

### Build an OTA `.deb` Package
```bash
chmod +x packaging/build-deb.sh
./packaging/build-deb.sh 0.21.0 amd64
sudo apt install ./arento-os_0.21.0_amd64.deb
```

### Build a Bootable UEFI Secure Boot Live ISO
```bash
chmod +x iso/build-iso.sh
sudo ./iso/build-iso.sh
# Outputs: arento-os-amd64.iso (ready for USB / VirtualBox / dual-boot)
```

---

## 📄 License, Documentation & Launch Checklist

- **Documentation**: [English README](README.en.md) · [User Guide](docs/USER_GUIDE.md) · [Plugin SDK](docs/PLUGIN_SDK.md) · [Launch Checklist (NL)](LAUNCH_CHECKLIST.md) · [Security Policy](SECURITY.md) · [Accessibility (WCAG 2.1 AA)](ACCESSIBILITY_STATEMENT.md)
- **Contributing**: [How to contribute](CONTRIBUTING.md) · [Good first issues](https://github.com/YorreSaerens/arento-os/issues?q=is%3Aopen+label%3A%22good+first+issue%22) · [Discord](https://discord.gg/MRHa6bsayJ) · [Code of Conduct](CODE_OF_CONDUCT.md)

**Arento OS** is an independent, free and open-source project licensed under the **[GNU General Public License v3.0](LICENSE)** — © 2026 **Yorre Saerens**.  
All derivative works must remain free and open source. This project contains **zero proprietary code, icons, wallpapers, or trademarks** from Microsoft and is not affiliated with Microsoft Corporation.
