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
    --archive-areas "main contrib non-free non-free-firmware" \
    --architectures amd64 \
    --binary-images iso-hybrid \
    --debian-installer live \
    --bootloaders "syslinux,grub-efi" \
    --iso-application "Arento OS" \
    --iso-volume "ARENTO_OS" \
    --bootappend-live "boot=live components quiet splash loglevel=3 rd.udev.log_priority=3 vt.global_cursor_default=0 locales=nl_NL.UTF-8 keyboard-layouts=be"

# Package list for the live ISO
mkdir -p config/package-lists
cat <<'EOF' > config/package-lists/arento.list.chroot
xorg
lightdm
openbox
picom
plymouth
plymouth-themes
shim-signed
grub-efi-amd64-signed
grub-pc-bin
efibootmgr
os-prober
btrfs-progs
cryptsetup
calamares
calamares-settings-debian
xfce4-terminal
firefox-esr
dbus-x11
network-manager
network-manager-openvpn
wireguard-tools
qrencode
freerdp2-x11
x11vnc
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
xdotool
wmctrl
systemd-resolved
orca
at-spi2-core
espeak-ng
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
mkdir -p config/includes.chroot/usr/share/polkit-1/actions \
         config/includes.chroot/usr/lib/systemd/user \
         config/includes.chroot/etc/lightdm
install -m 644 "${REPO_DIR}/packaging/org.arento.policy" config/includes.chroot/usr/share/polkit-1/actions/org.arento.policy
install -m 644 "${REPO_DIR}/session/arento-shell.service" config/includes.chroot/usr/lib/systemd/user/arento-shell.service
install -m 644 "${REPO_DIR}/session/lightdm-gtk-greeter.conf" config/includes.chroot/etc/lightdm/lightdm-gtk-greeter.conf

# Include Plymouth splash, GRUB2 theme, and Calamares Arento branding
mkdir -p config/includes.chroot/usr/local/share/arento/boot/plymouth \
         config/includes.chroot/usr/local/share/arento/boot/grub \
         config/includes.chroot/etc/calamares/branding/arento \
         config/includes.chroot/etc/calamares/modules \
         config/hooks/normal
install -m 755 "${REPO_DIR}/iso/install-boot-theme.sh" config/includes.chroot/usr/local/share/arento/boot/install-boot-theme.sh
install -m 644 "${REPO_DIR}/iso/plymouth/arento.plymouth" config/includes.chroot/usr/local/share/arento/boot/plymouth/arento.plymouth
install -m 644 "${REPO_DIR}/iso/plymouth/arento.script" config/includes.chroot/usr/local/share/arento/boot/plymouth/arento.script
install -m 644 "${REPO_DIR}/iso/grub/theme.txt" config/includes.chroot/usr/local/share/arento/boot/grub/theme.txt
install -m 644 "${REPO_DIR}/iso/calamares/settings.conf" config/includes.chroot/etc/calamares/settings.conf
install -m 644 "${REPO_DIR}/iso/calamares/modules/partition.conf" config/includes.chroot/etc/calamares/modules/partition.conf
install -m 644 "${REPO_DIR}/iso/calamares/branding/arento/branding.desc" config/includes.chroot/etc/calamares/branding/arento/branding.desc
install -m 644 "${REPO_DIR}/iso/calamares/branding/arento/show.qml" config/includes.chroot/etc/calamares/branding/arento/show.qml
install -m 644 "${REPO_DIR}/assets/arento-logo.svg" config/includes.chroot/etc/calamares/branding/arento/arento-logo.svg

cat <<'EOF' > config/hooks/normal/0100-arento-boot.hook.chroot
#!/bin/sh
set -e
/usr/local/share/arento/boot/install-boot-theme.sh || true
EOF
chmod +x config/hooks/normal/0100-arento-boot.hook.chroot

# Trigger OOBE wizard automatically on first boot of freshly installed systems
mkdir -p config/includes.chroot/etc/skel/.config/Arento
cat <<'EOF' > config/includes.chroot/etc/skel/.config/Arento/ArentoOS.conf
[oobe]
completed=false
EOF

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
