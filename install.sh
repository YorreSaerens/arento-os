#!/usr/bin/env bash
set -euo pipefail

echo "=== Arento OS Installer (Debian / Ubuntu / Mint) ==="

sudo apt-get update
sudo apt-get install -y \
    build-essential cmake qt6-base-dev libqt6svg6 \
    openbox xfce4-terminal dbus-x11 wine

cmake -S . -B build
cmake --build build -j"$(nproc)"

sudo install -m 755 build/arento /usr/local/bin/arento
sudo mkdir -p /usr/local/share/arento
sudo install -m 644 assets/wallpaper.jpg /usr/local/share/arento/wallpaper.jpg
sudo install -m 755 session/arento-session /usr/local/bin/arento-session
sudo install -m 644 session/arento.desktop /usr/share/xsessions/arento.desktop
# Bestandsassociaties voor ingebouwde apps (Kladblok, Foto's, Paint, Mediaspeler)
for f in session/applications/*.desktop; do
    sudo install -D -m 644 "$f" "/usr/share/applications/$(basename "$f")"
done
sudo install -D -m 644 session/arento-mimeapps.list /etc/xdg/arento-mimeapps.list
command -v update-desktop-database >/dev/null 2>&1 && sudo update-desktop-database /usr/share/applications || true

# Configure Openbox window theme for external apps
mkdir -p "$HOME/.themes/Arento/openbox-3" "$HOME/.config/openbox"
cp session/themerc "$HOME/.themes/Arento/openbox-3/themerc"
if [ -f /etc/xdg/openbox/rc.xml ] && [ ! -f "$HOME/.config/openbox/rc.xml" ]; then
    cp /etc/xdg/openbox/rc.xml "$HOME/.config/openbox/rc.xml"
    sed -i 's|<name>Clearlooks</name>|<name>Arento</name>|' "$HOME/.config/openbox/rc.xml"
    sed -i 's|<titleLayout>.*</titleLayout>|<titleLayout>LIMC</titleLayout>|' "$HOME/.config/openbox/rc.xml"
fi

echo ""
echo "Klaar! Log uit en kies 'Arento OS' op je inlogscherm."
