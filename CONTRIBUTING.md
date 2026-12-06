# Contributing to Arento OS

Thank you for your interest in contributing to **Arento OS**!

## Tech Stack
- **Language**: C++17
- **UI Framework**: Qt 6 (`Qt6::Widgets`, `Qt6::DBus`) + `X11::X11`
- **Base OS**: Debian 12 Linux (Openbox + `picom`, PipeWire, Flatpak, Wine/Proton)
- **Build System**: CMake 3.16+ & CTest

## Building Locally
```bash
sudo apt install -y build-essential cmake qt6-base-dev libx11-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

## Pull Request Guidelines
1. Keep all new code **100% original** and compatible with **GNU GPLv3**.
2. Compile cleanly with **0 warnings** under `-Wall -Wextra`.
3. Never block the Qt GUI thread with synchronous subprocesses — use `AsyncProc::run` (`src/asyncproc.h`).
4. Add unit tests in `tests/test_arento.cpp` for new logic and parsers.
5. Use **Arento** terminology in all user-facing UI strings (avoid third-party trademarks in UI copy).
6. Use the central design tokens in `src/theme.h` and set `setAccessibleName()` on interactive widgets for screen-reader support.
