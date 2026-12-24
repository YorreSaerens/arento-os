#!/usr/bin/env bash
set -euo pipefail

# Build a bootable Arento OS Live ISO (Debian 13 amd64 + Openbox + Wine + Arento OS)
if [ "$(id -u)" -ne 0 ]; then
    echo "Run as root: sudo ./iso/build-iso.sh"
    exit 1
fi

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
WORK_DIR="${REPO_DIR}/iso-work"
# shellcheck source=packaging/deps.sh
. "${REPO_DIR}/packaging/deps.sh"

# Everything copied into the image must be world-readable (a 700
# /etc/xdg/arento hid picom.conf and the Openbox rc.xml from the user session).
umask 022

echo "=== 1/4 Installing build tools (live-build, cmake, qt6) ==="
apt-get update
apt-get install -y live-build build-essential cmake pkg-config \
    qt6-base-dev qt6-base-private-dev qt6-tools-dev qt6-l10n-tools libx11-dev libwayland-dev libgl-dev

echo "=== 2/4 Building Arento OS binary ==="
cmake -S "${REPO_DIR}" -B "${REPO_DIR}/build-iso-bin" -DCMAKE_BUILD_TYPE=Release
cmake --build "${REPO_DIR}/build-iso-bin" -j"$(nproc)"

echo "=== 3/4 Configuring Debian live-build ==="
rm -rf "${WORK_DIR}"
mkdir -p "${WORK_DIR}"
cd "${WORK_DIR}"

lb config \
    --distribution trixie \
    --archive-areas "main contrib non-free non-free-firmware" \
    --architectures amd64 \
    --binary-images iso-hybrid \
    --debian-installer live \
    --iso-application "Arento OS" \
    --iso-volume "ARENTO_OS" \
    --bootappend-live "boot=live components quiet splash loglevel=3 rd.udev.log_priority=3 vt.global_cursor_default=0 locales=nl_NL.UTF-8 keyboard-layouts=be"

# Package list for the live ISO:
#  1. live system / installer / hardware support (ISO only)
#  2. Arento Depends + Recommends from packaging/deps.sh (same as the .deb)
#  3. a selection of the .deb Suggests that the live image ships by default
mkdir -p config/package-lists
cat <<'EOF' > config/package-lists/arento.list.chroot
xorg
lightdm
lightdm-gtk-greeter
plymouth
plymouth-themes
shim-signed
grub-efi-amd64-bin
grub2-common
grub-efi-amd64-signed
grub-pc-bin
efibootmgr
os-prober
btrfs-progs
xfsprogs
cryptsetup
calamares
calamares-settings-debian
firefox-esr
network-manager-openvpn
wireguard-tools
cups
cups-browsed
sane-utils
firmware-linux-free
systemd-resolved
espeak-ng
mesa-vulkan-drivers
adwaita-icon-theme
EOF
{
    arento_pkg_names "${ARENTO_DEPENDS[@]}"
    arento_pkg_names "${ARENTO_RECOMMENDS[@]}"
    # Suggests shipped on the live ISO
    printf '%s\n' wine winetricks mangohud vulkan-tools kdeconnect x11vnc freerdp3-x11 orca clamav
} >> config/package-lists/arento.list.chroot

# Include Arento binary, wallpaper, session and LightDM defaults
install -d -m 755 config/includes.chroot/usr/local/bin \
         config/includes.chroot/usr/local/share/arento \
         config/includes.chroot/usr/share/xsessions \
         config/includes.chroot/usr/share/wayland-sessions \
         config/includes.chroot/etc/xdg/arento/labwc \
         config/includes.chroot/etc/lightdm/lightdm.conf.d
install -m 755 "${REPO_DIR}/session/arento-wayland-session" config/includes.chroot/usr/local/bin/arento-wayland-session
install -m 755 "${REPO_DIR}/session/arento-game-session" config/includes.chroot/usr/local/bin/arento-game-session
install -m 644 "${REPO_DIR}/session/arento-wayland.desktop" config/includes.chroot/usr/share/wayland-sessions/arento-wayland.desktop
install -m 644 "${REPO_DIR}/session/arento-gaming.desktop" config/includes.chroot/usr/share/wayland-sessions/arento-gaming.desktop
install -m 644 "${REPO_DIR}/session/labwc-rc.xml" config/includes.chroot/etc/xdg/arento/labwc/rc.xml

install -m 755 "${REPO_DIR}/build-iso-bin/arento" config/includes.chroot/usr/local/bin/arento
install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" config/includes.chroot/usr/local/share/arento/wallpaper.jpg
# Blurred, darkened copy of the wallpaper for the LightDM greeter (Windows 11
# sign-in look). ImageMagick when it is available, otherwise a plain copy.
ARENTO_IM="$(command -v magick || command -v convert || true)"
if [ -z "${ARENTO_IM}" ] || ! "${ARENTO_IM}" "${REPO_DIR}/assets/wallpaper.jpg" -resize 25% -blur 0x10 -resize 400% \
        -fill black -colorize 30% -quality 90 config/includes.chroot/usr/local/share/arento/wallpaper-blur.jpg 2>/dev/null; then
    install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" config/includes.chroot/usr/local/share/arento/wallpaper-blur.jpg
fi
install -m 755 "${REPO_DIR}/session/arento-session" config/includes.chroot/usr/local/bin/arento-session
install -m 644 "${REPO_DIR}/session/arento.desktop" config/includes.chroot/usr/share/xsessions/arento.desktop
install -m 644 "${REPO_DIR}/assets/arento-logo.svg" config/includes.chroot/usr/local/share/arento/arento-logo.svg
install -m 644 "${REPO_DIR}/assets/default-user.svg" config/includes.chroot/usr/local/share/arento/default-user.svg
install -d -m 755 config/includes.chroot/etc/xdg/arento \
         config/includes.chroot/etc/xdg/arento/openbox \
         config/includes.chroot/usr/share/themes/Arento-Dark/openbox-3 \
         config/includes.chroot/usr/share/themes/Arento-Light/openbox-3
install -m 644 "${REPO_DIR}/session/picom.conf" config/includes.chroot/etc/xdg/arento/picom.conf
install -m 644 "${REPO_DIR}/session/openbox-rc.xml" config/includes.chroot/etc/xdg/arento/openbox/rc.xml
# File associations for the built-in apps (Kladblok, Foto's, Paint, Mediaspeler)
install -d -m 755 config/includes.chroot/usr/share/applications
for f in "${REPO_DIR}"/session/applications/*.desktop; do
    install -m 644 "$f" "config/includes.chroot/usr/share/applications/$(basename "$f")"
done
install -m 644 "${REPO_DIR}/session/arento-mimeapps.list" config/includes.chroot/etc/xdg/arento-mimeapps.list
install -m 644 "${REPO_DIR}/session/themerc" config/includes.chroot/usr/share/themes/Arento-Dark/openbox-3/themerc
install -m 644 "${REPO_DIR}/session/themerc-light" config/includes.chroot/usr/share/themes/Arento-Light/openbox-3/themerc
# Windows 11 look for external apps: GTK 3/4 theme, Openbox caption glyphs,
# Arento icon theme, GTK settings defaults and GSettings overrides.
for v in Light Dark; do
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/index.theme" "config/includes.chroot/usr/share/themes/Arento-${v}/index.theme"
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/gtk-3.0/gtk.css" "config/includes.chroot/usr/share/themes/Arento-${v}/gtk-3.0/gtk.css"
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/gtk-4.0/gtk.css" "config/includes.chroot/usr/share/themes/Arento-${v}/gtk-4.0/gtk.css"
    install -m 644 "${REPO_DIR}"/theme/openbox/*.xbm "config/includes.chroot/usr/share/themes/Arento-${v}/openbox-3/"
done
install -D -m 644 "${REPO_DIR}/theme/icons/Arento/index.theme" "config/includes.chroot/usr/share/icons/Arento/index.theme"
for d in places mimetypes; do
    install -d -m 755 "config/includes.chroot/usr/share/icons/Arento/${d}/scalable"
    install -m 644 "${REPO_DIR}/theme/icons/Arento/${d}/scalable/"*.svg "config/includes.chroot/usr/share/icons/Arento/${d}/scalable/"
done
install -D -m 644 "${REPO_DIR}/session/gtk-settings.ini" "config/includes.chroot/etc/xdg/arento/gtk-3.0/settings.ini"
install -D -m 644 "${REPO_DIR}/session/gtk-settings.ini" "config/includes.chroot/etc/xdg/arento/gtk-4.0/settings.ini"
install -D -m 644 "${REPO_DIR}/session/90_arento.gschema.override" \
    "config/includes.chroot/usr/share/glib-2.0/schemas/90_arento.gschema.override"
install -d -m 755 config/includes.chroot/usr/share/polkit-1/actions \
         config/includes.chroot/usr/lib/systemd/user \
         config/includes.chroot/usr/share/lightdm/lightdm-gtk-greeter.conf.d
install -m 644 "${REPO_DIR}/packaging/org.arento.policy" config/includes.chroot/usr/share/polkit-1/actions/org.arento.policy
install -m 644 "${REPO_DIR}/session/arento-shell.service" config/includes.chroot/usr/lib/systemd/user/arento-shell.service
install -m 644 "${REPO_DIR}/session/lightdm-gtk-greeter.conf" config/includes.chroot/usr/share/lightdm/lightdm-gtk-greeter.conf.d/50-arento.conf
# Arento-Dark for the greeter, only when the Arento GTK theme is shipped as well
# (otherwise 50-arento.conf keeps the built-in Adwaita-dark).
if [ -s "${REPO_DIR}/theme/gtk/Arento-Dark/gtk-3.0/gtk.css" ]; then
    printf '[greeter]\ntheme-name=Arento-Dark\n' > "config/includes.chroot/usr/share/lightdm/lightdm-gtk-greeter.conf.d/51-arento-theme.conf"
    chmod 644 "config/includes.chroot/usr/share/lightdm/lightdm-gtk-greeter.conf.d/51-arento-theme.conf"
fi
# Windows 11 typography system-wide (also for the LightDM greeter): Selawik (SIL OFL 1.1).
# The arento binary embeds FluentSystemIcons-Regular.ttf (MIT) as a Qt resource; both
# licence texts (LICENSE-Selawik-OFL.txt, LICENSE-FluentSystemIcons-MIT.txt) ship below.
install -d -m 755 config/includes.chroot/usr/share/fonts/truetype/arento \
         config/includes.chroot/etc/fonts/conf.d \
         config/includes.chroot/usr/share/doc/arento-os/fonts
for f in selawk selawksl selawkl selawksb selawkb; do
    install -m 644 "${REPO_DIR}/assets/fonts/${f}.ttf" "config/includes.chroot/usr/share/fonts/truetype/arento/${f}.ttf"
done
install -m 644 "${REPO_DIR}/session/60-arento-selawik.conf" config/includes.chroot/etc/fonts/conf.d/60-arento-selawik.conf
install -m 644 "${REPO_DIR}"/assets/fonts/LICENSE-*.txt config/includes.chroot/usr/share/doc/arento-os/fonts/

# Include Plymouth splash, GRUB2 theme, and Calamares Arento branding
install -d -m 755 config/includes.chroot/usr/local/share/arento/boot/plymouth \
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
install -m 644 "${REPO_DIR}/iso/calamares/modules/users.conf" config/includes.chroot/etc/calamares/modules/users.conf
install -m 644 "${REPO_DIR}/iso/calamares/modules/displaymanager.conf" config/includes.chroot/etc/calamares/modules/displaymanager.conf
install -m 644 "${REPO_DIR}/iso/calamares/modules/services-systemd.conf" config/includes.chroot/etc/calamares/modules/services-systemd.conf
install -m 644 "${REPO_DIR}/iso/calamares/branding/arento/branding.desc" config/includes.chroot/etc/calamares/branding/arento/branding.desc
install -m 644 "${REPO_DIR}/iso/calamares/branding/arento/show.qml" config/includes.chroot/etc/calamares/branding/arento/show.qml
install -m 644 "${REPO_DIR}/assets/arento-logo.svg" config/includes.chroot/etc/calamares/branding/arento/arento-logo.svg

cat <<'EOF' > config/hooks/normal/0100-arento-boot.hook.chroot
#!/bin/sh
set -e
/usr/local/share/arento/boot/install-boot-theme.sh || true
EOF
chmod +x config/hooks/normal/0100-arento-boot.hook.chroot

# Compile the Arento GSettings override (session/90_arento.gschema.override)
cat <<'EOF' > config/hooks/normal/0110-arento-gschemas.hook.chroot
#!/bin/sh
set -e
if command -v glib-compile-schemas >/dev/null 2>&1; then
    glib-compile-schemas /usr/share/glib-2.0/schemas || true
fi
EOF
chmod +x config/hooks/normal/0110-arento-gschemas.hook.chroot

# Trigger OOBE wizard automatically on first boot of freshly installed systems
install -d -m 755 config/includes.chroot/etc/skel/.config/Arento
cat <<'EOF' > config/includes.chroot/etc/skel/.config/Arento/ArentoOS.conf
[oobe]
completed=false
EOF

# Firewall on from the first start: everything out, nothing in (the ufw defaults). Only on the ISO:
# switching it on in an existing installation could cut off a remote connection. The KDE Connect
# ports stay open for the phone link, on the local network only.
cat <<'EOF' > config/hooks/normal/0120-arento-firewall.hook.chroot
#!/bin/sh
set -e
command -v ufw >/dev/null 2>&1 || exit 0
for net in 10.0.0.0/8 172.16.0.0/12 192.168.0.0/16; do
    for proto in tcp udp; do
        ufw allow proto "$proto" from "$net" to any port 1714:1764 >/dev/null || true
    done
done
# `ufw enable` needs a running kernel firewall, which a build has not: start it at boot instead
sed -i 's/^ENABLED=.*/ENABLED=yes/' /etc/ufw/ufw.conf
systemctl enable ufw.service
EOF
chmod +x config/hooks/normal/0120-arento-firewall.hook.chroot

# Tells the boot test (iso/qemu-boot-test.sh) over the serial port that the desktop runs.
# Does nothing on an installed system or without a serial port.
install -D -m 755 "${REPO_DIR}/iso/arento-boot-report" config/includes.chroot/usr/local/libexec/arento-boot-report
install -D -m 644 "${REPO_DIR}/iso/arento-boot-report.service" config/includes.chroot/etc/systemd/system/arento-boot-report.service
install -d -m 755 config/includes.chroot/etc/systemd/system/graphical.target.wants
ln -sfn ../arento-boot-report.service config/includes.chroot/etc/systemd/system/graphical.target.wants/arento-boot-report.service

# Default session only. NO autologin here: includes.chroot ends up in the
# squashfs that Calamares copies to the installed system, so an autologin line
# here would log every installed machine in without a password. Autologin on
# the installed system is opt-in via the Calamares users page (users.conf,
# doAutologin: false).
cat <<'EOF' > config/includes.chroot/etc/lightdm/lightdm.conf.d/50-arento.conf
[Seat:*]
user-session=arento
greeter-session=lightdm-gtk-greeter
EOF

# Live session only: live-config runs /lib/live/config/* when booting the live
# medium (boot=live). This writes the autologin drop-in into the live overlay,
# which is never copied to the installed system. On an installed system the
# script is inert (live-config does not run without boot=live).
install -d -m 755 config/includes.chroot/lib/live/config
cat <<'EOF' > config/includes.chroot/lib/live/config/1170-arento-live-autologin
#!/bin/sh
# Arento OS: autologin the live user into the Arento session (live ISO only).
grep -qw "boot=live" /proc/cmdline 2>/dev/null || exit 0
LIVE_USER="user"
for arg in $(cat /proc/cmdline); do
    case "$arg" in
        live-config.username=*|username=*) LIVE_USER="${arg#*=}" ;;
    esac
done
mkdir -p /etc/lightdm/lightdm.conf.d
cat > /etc/lightdm/lightdm.conf.d/60-arento-live-autologin.conf <<CONF
[Seat:*]
autologin-user=${LIVE_USER}
autologin-user-timeout=0
autologin-session=arento
CONF
EOF
chmod 755 config/includes.chroot/lib/live/config/1170-arento-live-autologin

echo "=== 4/4 Building bootable ISO (this takes 10-20 minutes) ==="
lb build

ISO_OUT="${REPO_DIR}/arento-os-amd64.iso"
mv live-image-amd64.hybrid.iso "${ISO_OUT}"
echo ""
echo "Done! Bootable ISO ready at: ${ISO_OUT}"
