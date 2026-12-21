# Arento OS

**Arento OS** is a fast, privacy-first, open-source desktop shell and operating system experience built in **C++17 / Qt6** on **Debian 12/13 (Trixie) Linux**, licensed under **GNU GPLv3**.

- **Zero telemetry, zero ads, 100% local control**
- **Native Wayland (`zwlr_layer_shell_v1` / `LayerShellQt6`) & X11** with real GPU shader Mica/Acrylic, Snap Layouts, Snap Assist, Virtual Desktops, 10-bit HDR, and Direct Scanout
- **Deep File Explorer** with tabs, split-view (`Ctrl+Shift+D`), collapsible Group-By, GVFS/Keyring (`smb://`, `sftp://`, `mtp://`, `davs://`), 7z/TAR compression, tags, and Treemap disk analyzer
- **Comprehensive System Settings & 25+ Built-in Pro Apps** (Terminal, Mail/Calendar, Maps, Weather, Photos Pro, Video Editor, Paint Pro, Notepad Pro, Snipping Tool Pro, Calculator Pro, Clock Pro, Task Manager Pro, Disk Manager Pro, and Arento AI with local Ollama)
- **Gaming & Hardware Ready**: Gamescope overlay, GE-Proton downloader, Controller Hub, NVIDIA MOK signing wizard, Hybrid GPU offload, `fwupd` firmware updates, and Touchpad/Stylus support
- **Accessible & Global**: 12 languages with live `QEvent::LanguageChange`, RTL mirroring, WCAG 2.1 AA / EN 301 549 alignment, AT-SPI, Braille, and Voice Access

## Quick Build (Debian 12 / 13 / Ubuntu)
```bash
sudo apt install build-essential cmake pkg-config qt6-base-dev qt6-base-private-dev libx11-dev libwayland-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

## Documentation & Links
- [Dutch README](README.md) | [User Guide & Shortcuts](docs/USER_GUIDE.md) | [Plugin SDK](docs/PLUGIN_SDK.md)
- [Security Policy](SECURITY.md) | [Accessibility Statement (EN 301 549 / WCAG 2.1 AA)](ACCESSIBILITY_STATEMENT.md) | [Third-Party Notices](NOTICE)
- [Governance, Release Cycle & Launch Kit](docs/GOVERNANCE_AND_LAUNCH.md)
