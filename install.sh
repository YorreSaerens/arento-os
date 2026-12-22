#!/usr/bin/env bash
set -euo pipefail

# Arento OS source installer (Debian / Ubuntu / Mint).
# Runtime package lists live in packaging/deps.sh (shared with the .deb and ISO).

echo "=== Arento OS Installer (Debian / Ubuntu / Mint) ==="

REPO_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "${REPO_DIR}"
# shellcheck source=packaging/deps.sh
. "${REPO_DIR}/packaging/deps.sh"

# Root-owned files must be readable by the user session, whatever the caller's umask.
umask 022

sudo apt-get update

# Build dependencies
sudo apt-get install -y \
    build-essential cmake pkg-config qt6-base-dev qt6-base-private-dev libx11-dev libwayland-dev libgl-dev
sudo apt-get install -y qt6-tools-dev qt6-l10n-tools || true

# Pick the first alternative of "a | b" that exists in the configured archives.
resolve_pkg() {
    local alt
    local -a alts
    IFS='|' read -r -a alts <<< "$1"
    for alt in "${alts[@]}"; do
        alt="${alt// /}"
        if apt-cache show "$alt" >/dev/null 2>&1; then
            printf '%s\n' "$alt"
            return 0
        fi
    done
    return 1
}

# Essential runtime dependencies (session must start): fail if unavailable.
DEPS=()
for item in "${ARENTO_DEPENDS[@]}"; do
    if pkg="$(resolve_pkg "$item")"; then
        DEPS+=("$pkg")
    else
        echo "FOUT: vereist pakket niet gevonden: ${item}" >&2
        exit 1
    fi
done
sudo apt-get install -y "${DEPS[@]}"

# Recommended runtime tools (features degrade gracefully without them):
# best effort, one by one, so a missing package on Ubuntu/Mint does not abort.
for item in "${ARENTO_RECOMMENDS[@]}"; do
    if pkg="$(resolve_pkg "$item")"; then
        sudo apt-get install -y "$pkg" || echo "Waarschuwing: kon ${pkg} niet installeren (overgeslagen)."
    else
        echo "Opmerking: ${item} niet beschikbaar in deze distributie (overgeslagen)."
    fi
done
echo "Optionele extra's (niet automatisch geïnstalleerd): $(arento_control_field "${ARENTO_SUGGESTS[@]}")"

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"

sudo install -d -m 755 /usr/local/bin /usr/local/share/arento /usr/share/xsessions /usr/share/wayland-sessions \
    /etc/xdg/arento /etc/xdg/arento/openbox /etc/xdg/arento/labwc \
    /usr/share/themes/Arento-Dark/openbox-3 /usr/share/themes/Arento-Light/openbox-3 \
    /usr/share/polkit-1/actions /usr/lib/systemd/user
sudo install -m 755 build/arento /usr/local/bin/arento
if [ -d build/translations ]; then
    sudo install -d -m 755 /usr/local/share/arento/translations
    for qm in build/translations/*.qm; do
        [ -f "$qm" ] && sudo install -m 644 "$qm" "/usr/local/share/arento/translations/$(basename "$qm")"
    done
fi
sudo install -m 755 session/arento-session /usr/local/bin/arento-session
sudo install -m 755 session/arento-wayland-session /usr/local/bin/arento-wayland-session
sudo install -m 755 session/arento-game-session /usr/local/bin/arento-game-session
sudo install -m 644 session/arento.desktop /usr/share/xsessions/arento.desktop
sudo install -m 644 session/arento-wayland.desktop /usr/share/wayland-sessions/arento-wayland.desktop
sudo install -m 644 session/arento-gaming.desktop /usr/share/wayland-sessions/arento-gaming.desktop
sudo install -m 644 assets/wallpaper.jpg /usr/local/share/arento/wallpaper.jpg
# Blurred, darkened copy of the wallpaper for the LightDM greeter (Windows 11
# sign-in look). ImageMagick when it is available, otherwise a plain copy.
ARENTO_IM="$(command -v magick || command -v convert || true)"
if [ -z "${ARENTO_IM}" ] || ! sudo "${ARENTO_IM}" assets/wallpaper.jpg -resize 25% -blur 0x10 -resize 400% \
        -fill black -colorize 30% -quality 90 /usr/local/share/arento/wallpaper-blur.jpg 2>/dev/null; then
    sudo install -m 644 assets/wallpaper.jpg /usr/local/share/arento/wallpaper-blur.jpg
fi
sudo install -m 644 assets/arento-logo.svg /usr/local/share/arento/arento-logo.svg
sudo install -m 644 assets/default-user.svg /usr/local/share/arento/default-user.svg
sudo install -d -m 755 /usr/share/fonts/truetype/arento /etc/fonts/conf.d /usr/share/lightdm/lightdm-gtk-greeter.conf.d
for f in selawk selawksl selawkl selawksb selawkb; do
    sudo install -m 644 "assets/fonts/${f}.ttf" "/usr/share/fonts/truetype/arento/${f}.ttf"
done
sudo install -m 644 session/60-arento-selawik.conf /etc/fonts/conf.d/60-arento-selawik.conf
sudo install -m 644 session/lightdm-gtk-greeter.conf /usr/share/lightdm/lightdm-gtk-greeter.conf.d/50-arento.conf
command -v fc-cache >/dev/null 2>&1 && sudo fc-cache -f || true
sudo install -m 644 session/picom.conf /etc/xdg/arento/picom.conf
sudo install -m 644 session/openbox-rc.xml /etc/xdg/arento/openbox/rc.xml
sudo install -m 644 session/labwc-rc.xml /etc/xdg/arento/labwc/rc.xml
sudo install -m 644 session/themerc /usr/share/themes/Arento-Dark/openbox-3/themerc
sudo install -m 644 session/themerc-light /usr/share/themes/Arento-Light/openbox-3/themerc
# Windows 11 look for external apps: GTK 3/4 theme, Openbox caption glyphs,
# Arento icon theme, GTK settings defaults and GSettings overrides.
for v in Light Dark; do
    sudo install -D -m 644 "theme/gtk/Arento-${v}/index.theme" "/usr/share/themes/Arento-${v}/index.theme"
    sudo install -D -m 644 "theme/gtk/Arento-${v}/gtk-3.0/gtk.css" "/usr/share/themes/Arento-${v}/gtk-3.0/gtk.css"
    sudo install -D -m 644 "theme/gtk/Arento-${v}/gtk-4.0/gtk.css" "/usr/share/themes/Arento-${v}/gtk-4.0/gtk.css"
    sudo install -m 644 theme/openbox/*.xbm "/usr/share/themes/Arento-${v}/openbox-3/"
done
sudo install -D -m 644 "theme/icons/Arento/index.theme" "/usr/share/icons/Arento/index.theme"
for d in places mimetypes; do
    sudo install -d -m 755 "/usr/share/icons/Arento/${d}/scalable"
    sudo install -m 644 "theme/icons/Arento/${d}/scalable/"*.svg "/usr/share/icons/Arento/${d}/scalable/"
done
sudo install -D -m 644 "session/gtk-settings.ini" "/etc/xdg/arento/gtk-3.0/settings.ini"
sudo install -D -m 644 "session/gtk-settings.ini" "/etc/xdg/arento/gtk-4.0/settings.ini"
sudo install -D -m 644 "session/90_arento.gschema.override" \
    "/usr/share/glib-2.0/schemas/90_arento.gschema.override"
command -v glib-compile-schemas >/dev/null 2>&1 && sudo glib-compile-schemas /usr/share/glib-2.0/schemas || true
sudo install -m 644 packaging/org.arento.policy /usr/share/polkit-1/actions/org.arento.policy
sudo install -m 644 session/arento-shell.service /usr/lib/systemd/user/arento-shell.service
# Bestandsassociaties voor ingebouwde apps (Kladblok, Foto's, Paint, Mediaspeler)
for f in session/applications/*.desktop; do
    sudo install -D -m 644 "$f" "/usr/share/applications/$(basename "$f")"
done
sudo install -D -m 644 session/arento-mimeapps.list /etc/xdg/arento-mimeapps.list
command -v update-desktop-database >/dev/null 2>&1 && sudo update-desktop-database /usr/share/applications || true

# Openbox: arento-session copies /etc/xdg/arento/openbox/rc.xml to
# ~/.config/openbox/rc.xml on the next login (a stock Openbox rc.xml, which
# binds Win+E to kfmclient, is backed up to rc.xml.pre-arento and replaced).

echo ""
echo "Klaar! Log uit en kies 'Arento OS' op je inlogscherm."
