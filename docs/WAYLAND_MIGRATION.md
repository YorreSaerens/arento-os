# Arento OS — Wayland Compositor Migration Guide

Arento OS supports a **dual-session architecture**:
1. **Arento OS (X11)** — Default stable session (`Openbox` + `picom`), ideal for VirtualBox/VMware and legacy X11 setups.
2. **Arento OS (Wayland)** — Modern wlroots session (`labwc`), unlocking:
   - **Per-monitor fractional scaling** (`125%`, `150%`, `175%`) via `wlr-randr` (`src/displaybackend.cpp`).
   - **Variable Refresh Rate (VRR / Adaptive Sync)** enabled in `session/labwc-rc.xml`.
   - **libinput touchpad gestures** (tap-to-click, natural scrolling, multi-finger swipe).
   - **Fullscreen Game Bar & HDR readiness** via `gamescope` + `zwlr_layer_shell_v1`.

## Installing the Wayland Session on Debian 12 / 13
```bash
sudo apt install -y labwc qt6-wayland wlr-randr xwayland
sudo install -m 755 session/arento-wayland-session /usr/local/bin/arento-wayland-session
sudo install -m 644 session/arento-wayland.desktop /usr/share/wayland-sessions/arento-wayland.desktop
sudo install -Dm644 session/labwc-rc.xml /etc/xdg/arento/labwc/rc.xml
```
Select **Arento OS (Wayland)** from the GDM3 / LightDM session menu at login.
