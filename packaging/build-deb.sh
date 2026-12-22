#!/usr/bin/env bash
set -euo pipefail

# Builds a Debian .deb package for Arento OS OTA distribution via APT.
#
# Usage: packaging/build-deb.sh [VERSION] [ARCH]
#   VERSION  optional; default is derived (in this order) from
#            CMakeLists.txt `project(... VERSION x.y.z)`, `git describe --tags`
#            (v0.20.1-3-gabc123 -> 0.20.1+3.gabc123), or 0.0.0.
#   ARCH     default amd64
#
# Writes arento-os_<VERSION>_<ARCH>.deb into the repository root and prints the
# file name on the last line as "DEB=<path>" for CI.

umask 022

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
# shellcheck source=packaging/deps.sh
. "${REPO_DIR}/packaging/deps.sh"

derive_version() {
    local v=""
    v="$(sed -nE 's/^[[:space:]]*project[[:space:]]*\([^)]*VERSION[[:space:]]+([0-9][0-9A-Za-z.~+-]*).*/\1/Ip' \
        "${REPO_DIR}/CMakeLists.txt" | head -n1 || true)"
    if [ -z "$v" ] && command -v git >/dev/null 2>&1; then
        v="$(git -C "${REPO_DIR}" describe --tags --match 'v[0-9]*' 2>/dev/null || true)"
        v="${v#v}"
        # 0.20.1-3-gabc1234 -> 0.20.1+3.gabc1234 (sorts after 0.20.1 in dpkg)
        v="$(printf '%s' "$v" | sed -E 's/-([0-9]+)-g([0-9a-f]+)$/+\1.g\2/')"
    fi
    printf '%s' "${v:-0.0.0}"
}

VERSION="${1:-$(derive_version)}"
VERSION="${VERSION#v}"
ARCH="${2:-amd64}"
TMP_WORK="$(mktemp -d)"
trap 'rm -rf "${TMP_WORK}"' EXIT
BUILD_DIR="${BUILD_DIR:-${TMP_WORK}/build}"
PKG_ROOT="${TMP_WORK}/arento-os_${VERSION}_${ARCH}"
OUT_DEB="${REPO_DIR}/arento-os_${VERSION}_${ARCH}.deb"

if ! printf '%s' "$VERSION" | grep -Eq '^[0-9][A-Za-z0-9.+~-]*$'; then
    echo "Invalid Debian version: '${VERSION}'" >&2
    exit 1
fi
echo "Arento OS package version: ${VERSION} (${ARCH})"

echo "=== 1/3 Building Arento OS release binary ==="
cmake -S "${REPO_DIR}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc)"

echo "=== 2/3 Staging .deb package tree ==="
rm -rf "${PKG_ROOT}"
# install -d -m 755: every directory must be world-readable/traversable
# (a 700 /etc/xdg/arento made picom.conf invisible to the user session).
install -d -m 755 "${PKG_ROOT}/DEBIAN" \
         "${PKG_ROOT}/usr/local/bin" \
         "${PKG_ROOT}/usr/local/share/arento/boot/plymouth" \
         "${PKG_ROOT}/usr/local/share/arento/boot/grub" \
         "${PKG_ROOT}/usr/share/xsessions" \
         "${PKG_ROOT}/usr/share/wayland-sessions" \
         "${PKG_ROOT}/etc/xdg/arento/openbox" \
         "${PKG_ROOT}/etc/xdg/arento/labwc" \
         "${PKG_ROOT}/usr/share/polkit-1/actions" \
         "${PKG_ROOT}/usr/lib/systemd/user" \
         "${PKG_ROOT}/usr/share/lightdm/lightdm-gtk-greeter.conf.d" \
         "${PKG_ROOT}/usr/share/themes/Arento-Dark/openbox-3" \
         "${PKG_ROOT}/usr/share/themes/Arento-Light/openbox-3" \
         "${PKG_ROOT}/usr/share/fonts/truetype/arento" \
         "${PKG_ROOT}/etc/fonts/conf.d" \
         "${PKG_ROOT}/usr/share/doc/arento-os/fonts"

install -m 755 "${BUILD_DIR}/arento" "${PKG_ROOT}/usr/local/bin/arento"
if [ -d "${BUILD_DIR}/translations" ]; then
    install -d -m 755 "${PKG_ROOT}/usr/local/share/arento/translations"
    for qm in "${BUILD_DIR}/translations"/*.qm; do
        [ -f "$qm" ] && install -m 644 "$qm" "${PKG_ROOT}/usr/local/share/arento/translations/$(basename "$qm")"
    done
fi
install -m 755 "${REPO_DIR}/session/arento-session" "${PKG_ROOT}/usr/local/bin/arento-session"
install -m 755 "${REPO_DIR}/session/arento-wayland-session" "${PKG_ROOT}/usr/local/bin/arento-wayland-session"
install -m 755 "${REPO_DIR}/session/arento-game-session" "${PKG_ROOT}/usr/local/bin/arento-game-session"
install -m 644 "${REPO_DIR}/session/arento.desktop" "${PKG_ROOT}/usr/share/xsessions/arento.desktop"
install -m 644 "${REPO_DIR}/session/arento-wayland.desktop" "${PKG_ROOT}/usr/share/wayland-sessions/arento-wayland.desktop"
install -m 644 "${REPO_DIR}/session/arento-gaming.desktop" "${PKG_ROOT}/usr/share/wayland-sessions/arento-gaming.desktop"
install -m 644 "${REPO_DIR}/session/picom.conf" "${PKG_ROOT}/etc/xdg/arento/picom.conf"
install -m 644 "${REPO_DIR}/session/openbox-rc.xml" "${PKG_ROOT}/etc/xdg/arento/openbox/rc.xml"
install -m 644 "${REPO_DIR}/session/labwc-rc.xml" "${PKG_ROOT}/etc/xdg/arento/labwc/rc.xml"
install -m 644 "${REPO_DIR}/session/themerc" "${PKG_ROOT}/usr/share/themes/Arento-Dark/openbox-3/themerc"
install -m 644 "${REPO_DIR}/session/themerc-light" "${PKG_ROOT}/usr/share/themes/Arento-Light/openbox-3/themerc"
# Windows 11 look for external apps: GTK 3/4 theme, Openbox caption glyphs,
# Arento icon theme, GTK settings defaults and GSettings overrides.
for v in Light Dark; do
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/index.theme" "${PKG_ROOT}/usr/share/themes/Arento-${v}/index.theme"
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/gtk-3.0/gtk.css" "${PKG_ROOT}/usr/share/themes/Arento-${v}/gtk-3.0/gtk.css"
    install -D -m 644 "${REPO_DIR}/theme/gtk/Arento-${v}/gtk-4.0/gtk.css" "${PKG_ROOT}/usr/share/themes/Arento-${v}/gtk-4.0/gtk.css"
    install -m 644 "${REPO_DIR}"/theme/openbox/*.xbm "${PKG_ROOT}/usr/share/themes/Arento-${v}/openbox-3/"
done
install -D -m 644 "${REPO_DIR}/theme/icons/Arento/index.theme" "${PKG_ROOT}/usr/share/icons/Arento/index.theme"
for d in places mimetypes; do
    install -d -m 755 "${PKG_ROOT}/usr/share/icons/Arento/${d}/scalable"
    install -m 644 "${REPO_DIR}/theme/icons/Arento/${d}/scalable/"*.svg "${PKG_ROOT}/usr/share/icons/Arento/${d}/scalable/"
done
install -D -m 644 "${REPO_DIR}/session/gtk-settings.ini" "${PKG_ROOT}/etc/xdg/arento/gtk-3.0/settings.ini"
install -D -m 644 "${REPO_DIR}/session/gtk-settings.ini" "${PKG_ROOT}/etc/xdg/arento/gtk-4.0/settings.ini"
install -D -m 644 "${REPO_DIR}/session/90_arento.gschema.override" \
    "${PKG_ROOT}/usr/share/glib-2.0/schemas/90_arento.gschema.override"
install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" "${PKG_ROOT}/usr/local/share/arento/wallpaper.jpg"
# Blurred, darkened copy of the wallpaper for the LightDM greeter (Windows 11
# sign-in look). ImageMagick when it is available, otherwise a plain copy.
ARENTO_IM="$(command -v magick || command -v convert || true)"
if [ -z "${ARENTO_IM}" ] || ! "${ARENTO_IM}" "${REPO_DIR}/assets/wallpaper.jpg" -resize 25% -blur 0x10 -resize 400% \
        -fill black -colorize 30% -quality 90 "${PKG_ROOT}/usr/local/share/arento/wallpaper-blur.jpg" 2>/dev/null; then
    install -m 644 "${REPO_DIR}/assets/wallpaper.jpg" "${PKG_ROOT}/usr/local/share/arento/wallpaper-blur.jpg"
fi
install -m 644 "${REPO_DIR}/assets/arento-logo.svg" "${PKG_ROOT}/usr/local/share/arento/arento-logo.svg"
install -m 644 "${REPO_DIR}/assets/default-user.svg" "${PKG_ROOT}/usr/local/share/arento/default-user.svg"
# Windows 11 typography: Selawik (SIL OFL 1.1), system-wide for GTK/Qt/greeter
for f in selawk selawksl selawkl selawksb selawkb; do
    install -m 644 "${REPO_DIR}/assets/fonts/${f}.ttf" "${PKG_ROOT}/usr/share/fonts/truetype/arento/${f}.ttf"
done
install -m 644 "${REPO_DIR}/session/60-arento-selawik.conf" "${PKG_ROOT}/etc/fonts/conf.d/60-arento-selawik.conf"
install -m 644 "${REPO_DIR}"/assets/fonts/LICENSE-*.txt "${PKG_ROOT}/usr/share/doc/arento-os/fonts/"
install -m 755 "${REPO_DIR}/iso/install-boot-theme.sh" "${PKG_ROOT}/usr/local/share/arento/boot/install-boot-theme.sh"
install -m 644 "${REPO_DIR}/iso/plymouth/arento.plymouth" "${PKG_ROOT}/usr/local/share/arento/boot/plymouth/arento.plymouth"
install -m 644 "${REPO_DIR}/iso/plymouth/arento.script" "${PKG_ROOT}/usr/local/share/arento/boot/plymouth/arento.script"
install -m 644 "${REPO_DIR}/iso/grub/theme.txt" "${PKG_ROOT}/usr/local/share/arento/boot/grub/theme.txt"
install -m 644 "${REPO_DIR}/packaging/org.arento.policy" "${PKG_ROOT}/usr/share/polkit-1/actions/org.arento.policy"
install -m 644 "${REPO_DIR}/session/arento-shell.service" "${PKG_ROOT}/usr/lib/systemd/user/arento-shell.service"
# Greeter drop-in instead of /etc/lightdm/lightdm-gtk-greeter.conf, which is
# owned by the lightdm-gtk-greeter package (dpkg file conflict).
install -m 644 "${REPO_DIR}/session/lightdm-gtk-greeter.conf" \
    "${PKG_ROOT}/usr/share/lightdm/lightdm-gtk-greeter.conf.d/50-arento.conf"
# Arento-Dark for the greeter, only when the Arento GTK theme is shipped as well
# (otherwise 50-arento.conf keeps the built-in Adwaita-dark).
if [ -s "${REPO_DIR}/theme/gtk/Arento-Dark/gtk-3.0/gtk.css" ]; then
    printf '[greeter]\ntheme-name=Arento-Dark\n' > "${PKG_ROOT}/usr/share/lightdm/lightdm-gtk-greeter.conf.d/51-arento-theme.conf"
    chmod 644 "${PKG_ROOT}/usr/share/lightdm/lightdm-gtk-greeter.conf.d/51-arento-theme.conf"
fi

# Shared-library dependencies of the binary, as computed by dpkg-shlibdeps
# (merged with the static list from packaging/deps.sh).
SHLIBS=""
if command -v dpkg-shlibdeps >/dev/null 2>&1; then
    SHLIB_TMP="$(mktemp -d)"
    mkdir -p "${SHLIB_TMP}/debian"
    printf 'Source: arento-os\n\nPackage: arento-os\nArchitecture: any\n' > "${SHLIB_TMP}/debian/control"
    if (cd "${SHLIB_TMP}" && dpkg-shlibdeps -O "${PKG_ROOT}/usr/local/bin/arento" 2>/dev/null) > "${SHLIB_TMP}/out"; then
        SHLIBS="$(sed -n 's/^shlibs:Depends=//p' "${SHLIB_TMP}/out")"
    fi
    rm -rf "${SHLIB_TMP}"
fi
DEPENDS="$(arento_control_field "${ARENTO_DEPENDS[@]}")"
[ -n "${SHLIBS}" ] && DEPENDS="${SHLIBS}, ${DEPENDS}"
RECOMMENDS="$(arento_control_field "${ARENTO_RECOMMENDS[@]}")"
SUGGESTS="$(arento_control_field "${ARENTO_SUGGESTS[@]}")"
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
Depends: ${DEPENDS}
Recommends: ${RECOMMENDS}
Suggests: ${SUGGESTS}
Homepage: https://github.com/YorreSaerens/arento-os
Description: Arento OS Desktop Environment (Windows 11-inspired open-source shell)
 Free and open-source (GPLv3) C++17 / Qt6 desktop shell for Debian Linux
 featuring Acrylic blur, Snap Layouts, tabbed File Explorer, Arento Store,
 Game Bar, Security Center, Recovery Center, PowerToys and crash watchdog.
EOF

cat <<'EOF' > "${PKG_ROOT}/DEBIAN/conffiles"
/etc/xdg/arento/picom.conf
/etc/xdg/arento/openbox/rc.xml
/etc/xdg/arento/labwc/rc.xml
/etc/xdg/arento/gtk-3.0/settings.ini
/etc/xdg/arento/gtk-4.0/settings.ini
/etc/xdg/arento-mimeapps.list
/etc/fonts/conf.d/60-arento-selawik.conf
EOF
chmod 644 "${PKG_ROOT}/DEBIAN/control" "${PKG_ROOT}/DEBIAN/conffiles"

cat <<'EOF' > "${PKG_ROOT}/DEBIAN/postinst"
#!/bin/sh
set -e
# Repair permissions from older installs (a 700 /etc/xdg/arento hid picom.conf
# and the Openbox rc.xml from the user session).
chmod 755 /etc/xdg/arento /etc/xdg/arento/openbox 2>/dev/null || true
chmod 644 /etc/xdg/arento/picom.conf /etc/xdg/arento/openbox/rc.xml 2>/dev/null || true
if [ -x /usr/local/share/arento/boot/install-boot-theme.sh ]; then
    /usr/local/share/arento/boot/install-boot-theme.sh || true
fi
# Activate /usr/share/glib-2.0/schemas/90_arento.gschema.override and refresh desktop/font/icon caches
if command -v glib-compile-schemas >/dev/null 2>&1; then
    glib-compile-schemas /usr/share/glib-2.0/schemas || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database /usr/share/applications || true
fi
if command -v fc-cache >/dev/null 2>&1; then
    fc-cache -f || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1 && [ -d /usr/share/icons/Arento ]; then
    gtk-update-icon-cache -f -t /usr/share/icons/Arento || true
fi
exit 0
EOF
cat <<'EOF' > "${PKG_ROOT}/DEBIAN/postrm"
#!/bin/sh
set -e
if [ "$1" = "remove" ] || [ "$1" = "purge" ]; then
    rm -f /etc/grub.d/01_arento_shift
    if [ -f /etc/default/grub ] && grep -q '/boot/grub/themes/arento/theme.txt' /etc/default/grub; then
        sed -i '/\/boot\/grub\/themes\/arento\/theme\.txt/d' /etc/default/grub || true
        if command -v update-grub >/dev/null 2>&1; then
            update-grub || true
        fi
    fi
    if command -v plymouth-set-default-theme >/dev/null 2>&1; then
        if [ "$(plymouth-set-default-theme 2>/dev/null || true)" = "arento" ]; then
            plymouth-set-default-theme -R --reset || true
        fi
    fi
fi
# Drop the removed Arento GSettings override from the compiled schema cache and refresh caches.
if command -v glib-compile-schemas >/dev/null 2>&1 && [ -d /usr/share/glib-2.0/schemas ]; then
    glib-compile-schemas /usr/share/glib-2.0/schemas || true
fi
if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database /usr/share/applications || true
fi
if command -v fc-cache >/dev/null 2>&1; then
    fc-cache -f || true
fi
exit 0
EOF
chmod 755 "${PKG_ROOT}/DEBIAN" "${PKG_ROOT}/DEBIAN/postinst" "${PKG_ROOT}/DEBIAN/postrm"

echo "=== 3/3 Building .deb package ==="
if [ -n "${SOURCE_DATE_EPOCH:-}" ]; then
    find "${PKG_ROOT}" -exec touch -h -d "@${SOURCE_DATE_EPOCH}" {} +
fi
dpkg-deb --build --root-owner-group "${PKG_ROOT}" "${OUT_DEB}"
ls -lh "${OUT_DEB}"
echo "Done! Package ready at: ${OUT_DEB}"
echo "DEB=${OUT_DEB}"
