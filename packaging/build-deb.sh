#!/usr/bin/env bash
set -euo pipefail

# Builds a Debian .deb package for Arento OS OTA distribution via APT
VERSION="${1:-24.2.0}"
ARCH="${2:-amd64}"
REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-/tmp/arento-deb-build}"
PKG_ROOT="/tmp/arento-os_${VERSION}_${ARCH}"
OUT_DEB="${REPO_DIR}/arento-os_${VERSION}_${ARCH}.deb"

echo "=== 1/3 Building Arento OS release binary ==="
cmake -S "${REPO_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "=== 2/3 Staging .deb package tree ==="
rm -rf "${PKG_ROOT}"
mkdir -p "${PKG_ROOT}/DEBIAN" \
         "${PKG_ROOT}/usr/local/bin" \
         "${PKG_ROOT}/usr/local/share/arento/boot/plymouth" \
         "${PKG_ROOT}/usr/local/share/arento/boot/grub" \
         "${PKG_ROOT}/usr/share/xsessions" \
         "${PKG_ROOT}/etc/xdg/arento" \
         "${PKG_ROOT}/usr/share/polkit-1/actions" \
         "${PKG_ROOT}/usr/lib/systemd/user" \
         "${PKG_ROOT}/etc/lightdm" \
         "${PKG_ROOT}/usr/share/themes/Arento-Dark/openbox-3" \
         "${PKG_ROOT}/usr/share/themes/Arento-Light/openbox-3"

install -m 755 "${BUILD_DIR}/arento" "${PKG_ROOT}/usr/local/bin/arento"
install -m 755 "${REPO_DIR}/session/arento-session" "${PKG_ROOT}/usr/local/bin/arento-session"
install -m 644 "${REPO_DIR}/session/arento.desktop" "${PKG_ROOT}/usr/share/xsessions/arento.desktop"
install -m 644 "${REPO_DIR}/session/picom.conf" "${PKG_ROOT}/etc/xdg/arento/picom.conf"
install -m 644 "${REPO_DIR}/session/themerc" "${PKG_ROOT}/usr/share/themes/Arento-Dark/openbox-3/themerc"
install -m 644 "${REPO_DIR}/session/themerc-light" "${PKG_ROOT}/usr/share/themes/Arento-Light/openbox-3/themerc"
install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" "${PKG_ROOT}/usr/local/share/arento/wallpaper.jpg"
install -m 644 "${REPO_DIR}/assets/arento-logo.svg" "${PKG_ROOT}/usr/local/share/arento/arento-logo.svg"
install -m 755 "${REPO_DIR}/iso/install-boot-theme.sh" "${PKG_ROOT}/usr/local/share/arento/boot/install-boot-theme.sh"
install -m 644 "${REPO_DIR}/iso/plymouth/arento.plymouth" "${PKG_ROOT}/usr/local/share/arento/boot/plymouth/arento.plymouth"
install -m 644 "${REPO_DIR}/iso/plymouth/arento.script" "${PKG_ROOT}/usr/local/share/arento/boot/plymouth/arento.script"
install -m 644 "${REPO_DIR}/iso/grub/theme.txt" "${PKG_ROOT}/usr/local/share/arento/boot/grub/theme.txt"
install -m 644 "${REPO_DIR}/packaging/org.arento.policy" "${PKG_ROOT}/usr/share/polkit-1/actions/org.arento.policy"
install -m 644 "${REPO_DIR}/session/arento-shell.service" "${PKG_ROOT}/usr/lib/systemd/user/arento-shell.service"
install -m 644 "${REPO_DIR}/session/lightdm-gtk-greeter.conf" "${PKG_ROOT}/etc/lightdm/lightdm-gtk-greeter.conf"
# Bestandsassociaties: .desktop-entries voor ingebouwde apps (xdg-open) + standaard mimeapps.list
for f in "${REPO_DIR}"/session/applications/*.desktop; do
    install -D -m 644 "$f" "${PKG_ROOT}/usr/share/applications/$(basename "$f")"
done
install -D -m 644 "${REPO_DIR}/session/arento-mimeapps.list" "${PKG_ROOT}/etc/xdg/arento-mimeapps.list"

cat <<EOF > "${PKG_ROOT}/DEBIAN/control"
Package: arento-os
Version: ${VERSION}
Section: x11
Priority: optional
Architecture: ${ARCH}
Maintainer: Yorre Saerens <yorre@arento-os.org>
Depends: libqt6widgets6, libqt6dbus6, libqt6svg6, libqt6printsupport6, libx11-6, openbox, picom, xdotool, wmctrl
Recommends: flatpak, wine, timeshift, fwupd, pipewire, network-manage
Homepage: https://github.com/YorreSaerens/arento-os
Description: Arento OS Desktop Environment (Windows 11-inspired open-source shell)
 Free and open-source (GPLv3) C++17 / Qt6 desktop shell for Debian Linux
 featuring Acrylic blur, Snap Layouts, tabbed File Explorer, Arento Store,
 Game Bar, Security Center, Recovery Center, PowerToys and crash watchdog.
EOF

cat <<'EOF' > "${PKG_ROOT}/DEBIAN/postinst"
#!/bin/sh
set -e
if [ -x /usr/local/share/arento/boot/install-boot-theme.sh ]; then
    /usr/local/share/arento/boot/install-boot-theme.sh || true
fi
exit 0
EOF
chmod 755 "${PKG_ROOT}/DEBIAN" "${PKG_ROOT}/DEBIAN/postinst"

echo "=== 3/3 Building .deb package ==="
dpkg-deb --build --root-owner-group "${PKG_ROOT}" "${OUT_DEB}"
ls -lh "${OUT_DEB}"
echo "Done! Package ready at: ${OUT_DEB}"
