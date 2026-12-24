# shellcheck shell=bash
# Arento OS - single source of truth for runtime package dependencies.
#
# Sourced by packaging/build-deb.sh (DEBIAN/control), install.sh (apt-get) and
# iso/build-iso.sh (live-build package list). Keep the three in sync by only
# editing this file.
#
# Syntax: one entry per array element. Alternatives use Debian control syntax
# ("a | b"); package lists (install.sh, ISO) take the first alternative that
# exists in the archive.
#
# ARENTO_DEPENDS    - needed to start the session and for basic use
#                     (window manager, compositor, Qt runtime, volume, window
#                     switching, polkit prompts).
# ARENTO_RECOMMENDS - runtime tools the shell calls via QProcess for regular
#                     features (network, bluetooth, media keys, brightness,
#                     OCR, firewall, backups, archives...). Installed by default
#                     by apt, but the shell degrades gracefully without them.
# ARENTO_SUGGESTS   - heavy or niche optional integrations.

# shellcheck disable=SC2034  # arrays are consumed by the scripts that source this file
ARENTO_DEPENDS=(
    # Qt6 runtime (CMake links Qt6::Widgets Qt6::DBus Qt6::OpenGL Qt6::PrintSupport Qt6::Network; SVG icons
    # are loaded through the qsvg image/icon plugins)
    "libqt6core6"
    "libqt6gui6"
    "libqt6widgets6"
    "libqt6dbus6"
    "libqt6opengl6"
    "libqt6printsupport6"
    "libqt6network6"
    "libqt6svg6"
    # Yes/No, file window and text field menus in the language of the user
    "qt6-translations-l10n"
    "qt6-qpa-plugins"
    "libx11-6"
    # XScreenSaver extension (idle detection for auto-lock / screen timeout, loaded at runtime)
    "libxss1"
    "libgl1"
    # Session: window manager + compositor
    "openbox"
    "picom"
    "dbus-x11"
    "python3"
    # Window management helpers (taskbar, snap, task view)
    "xdotool"
    "wmctrl"
    # xrandr, xset, xrdb, xmodmap (displays, screen blanking, DPI)
    "x11-xserver-utils"
    # setxkbmap (keyboard layouts)
    "x11-xkb-utils"
    # pactl / paplay (volume flyout, media keys; works with PipeWire too)
    "pulseaudio-utils"
    # xdg-open / xdg-mime
    "xdg-utils"
    # pkexec (Settings, updates, firewall, ...)
    "pkexec | policykit-1"
)

# shellcheck disable=SC2034
ARENTO_RECOMMENDS=(
    # idle-time fallback when libXss is missing
    "xprintidle"
    "network-manager"
    # ss (network use per process in Taakbeheer)
    "iproute2"
    "pipewire"
    "pipewire-pulse"
    "wireplumber"
    "alsa-utils"
    "bluez"
    "udisks2"
    "upower"
    "power-profiles-daemon"
    "brightnessctl"
    # xinput (touchpad settings)
    "xinput"
    "playerctl"
    "mesa-utils"
    "libnotify-bin"
    "libsecret-tools"
    "xfce4-terminal | x-terminal-emulator"
    "curl"
    "zip"
    "unzip"
    "p7zip-full"
    "unar | unrar-free"
    "rsync"
    "ffmpeg"
    "poppler-utils"
    "tesseract-ocr"
    "qrencode"
    "cups-client"
    "flatpak"
    "fwupd"
    "timeshift"
    "ufw"
    # Emoji in the emoji panel, messages and file names
    "fonts-noto-color-emoji"
    # Video and music in Mediaspeler
    "mpv | vlc"
    # "Arento OS (Wayland)" on the sign-in screen: compositor, Qt plugin, X11 apps, displays
    "labwc"
    "qt6-wayland"
    "xwayland"
    "wlr-randr"
    "gamemode"
    "at-spi2-core"
    # External apps in the Windows 11 look (Arento GTK theme): Adwaita fallback
    # icons/cursor, gsettings + glib-compile-schemas, gtk3 platform theme for Qt apps;
    # qt5ct + qt6ct give Qt 5 apps the light/dark palette (see session/arento-session)
    "adwaita-icon-theme"
    "libglib2.0-bin"
    "qt6-gtk-platformtheme"
    "qt5-gtk-platformtheme"
    "qt5ct"
    "qt6ct"
)

# shellcheck disable=SC2034
ARENTO_SUGGESTS=(
    "wine"
    "winetricks"
    "mangohud"
    "vulkan-tools"
    "kdeconnect"
    "clamav"
    "x11vnc"
    "freerdp2-x11 | freerdp3-x11"
    "remmina"
    "fprintd"
    "pamu2fcfg"
    "thunderbird"
    "firefox-esr | firefox"
    "libimage-exiftool-perl"
    "orca"
    "ibus | fcitx5"
    "argyll"
    "xcalib"
    "mokutil"
    # Sensors (rotation, light), Thunderbolt approval and pen settings
    "iio-sensor-proxy"
    "bolt"
    "xserver-xorg-input-wacom"
    # Password-locked folder and company VPNs
    "gocryptfs"
    "network-manager-strongswan"
    "network-manager-l2tp"
    # Controller dead zone and RAW photos
    "joystick"
    "libraw-bin"
)

# Join an array into a Debian control field value: "a, b | c, d".
arento_control_field() {
    local out="" item
    for item in "$@"; do
        out="${out:+${out}, }${item}"
    done
    printf '%s' "$out"
}

# Print plain package names (first alternative) one per line, for apt/live-build.
arento_pkg_names() {
    local item
    for item in "$@"; do
        printf '%s\n' "${item%% |*}"
    done
}
