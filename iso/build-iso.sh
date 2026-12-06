#!/usr/bin/env bash
set -euo pipefail

# Build a bootable Arento OS Live ISO (Debian 12 amd64 + Openbox + Wine + Arento OS)
if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo ./iso/build-iso.sh"
    exit 1
fi

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK_DIR="${REPO_DIR}/iso-work"

echo "=== 1/4 Installing build tools (live-build, cmake, qt6) ==="
apt-get update
apt-get install -y live-build build-essential cmake qt6-base-dev libqt6svg6 libx11-dev

echo "=== 2/4 Building Arento OS binary ==="
cmake -S "${REPO_DIR}" -B "${REPO_DIR}/build-iso-bin"
cmake --build "${REPO_DIR}/build-iso-bin" -j"$(nproc)"

echo "=== 3/4 Configuring Debian live-build ==="
rm -rf "${WORK_DIR}"
mkdir -p "${WORK_DIR}"
cd "${WORK_DIR}"

lb config \
    --distribution bookworm \
    --architectures amd64 \
    --binary-images iso-hybrid \
    --debian-installer live \
    --iso-application "Arento OS" \
    --iso-volume "ARENTO_OS" \
    --bootappend-live "boot=live components quiet splash locales=nl_NL.UTF-8 keyboard-layouts=be"

# Package list for the live ISO
mkdir -p config/package-lists
cat <<'EOF' > config/package-lists/arento.list.chroot
xorg
lightdm
openbox
picom
plymouth
plymouth-themes
calamares
calamares-settings-debian
xfce4-terminal
firefox-esr
dbus-x11
network-manager
bluez
pipewire
pipewire-audio
wireplumber
pulseaudio-utils
cups
cups-browsed
sane-utils
brightnessctl
firmware-linux-free
timeshift
rsync
fwupd
x11-xserver-utils
flatpak
kdeconnect
wine
gamemode
mangohud
winetricks
mesa-vulkan-drivers
vulkan-tools
curl
unzip
zip
libqt6widgets6
libqt6dbus6
libqt6svg6
adwaita-icon-theme
EOF

# Include Arento binary, wallpaper, session, and LightDM auto-login
mkdir -p config/includes.chroot/usr/local/bin \
         config/includes.chroot/usr/local/share/arento \
         config/includes.chroot/usr/share/xsessions \
         config/includes.chroot/etc/lightdm/lightdm.conf.d

install -m 755 "${REPO_DIR}/build-iso-bin/arento" config/includes.chroot/usr/local/bin/arento
install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" config/includes.chroot/usr/local/share/arento/wallpaper.jpg
install -m 755 "${REPO_DIR}/session/arento-session" config/includes.chroot/usr/local/bin/arento-session
install -m 644 "${REPO_DIR}/session/arento.desktop" config/includes.chroot/usr/share/xsessions/arento.desktop
mkdir -p config/includes.chroot/etc/xdg/arento \
         config/includes.chroot/usr/share/themes/Arento-Dark/openbox-3 \
         config/includes.chroot/usr/share/themes/Arento-Light/openbox-3
install -m 644 "${REPO_DIR}/session/picom.conf" config/includes.chroot/etc/xdg/arento/picom.conf
install -m 644 "${REPO_DIR}/session/themerc" config/includes.chroot/usr/share/themes/Arento-Dark/openbox-3/themerc
install -m 644 "${REPO_DIR}/session/themerc-light" config/includes.chroot/usr/share/themes/Arento-Light/openbox-3/themerc

cat <<'EOF' > config/includes.chroot/etc/lightdm/lightdm.conf.d/50-arento.conf
[Seat:*]
autologin-user=user
autologin-user-timeout=0
user-session=arento
EOF

echo "=== 4/4 Building bootable ISO (this takes 10-20 minutes) ==="
lb build

ISO_OUT="${REPO_DIR}/arento-os-amd64.iso"
mv live-image-amd64.hybrid.iso "${ISO_OUT}"
echo ""
echo "Done! Bootable ISO ready at: ${ISO_OUT}"
