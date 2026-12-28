#!/bin/bash
# Starts the installed Arento session on a virtual screen and photographs its windows.
# For CI: run as an ordinary user, inside dbus-run-session. Usage: screenshots.sh OUTPUT_DIR
set -u
OUT="${1:?output directory}"
mkdir -p "$OUT" "$HOME/.config/Arento" "$HOME/Documenten" "$HOME/Afbeeldingen" "$HOME/Downloads"
export DISPLAY=:99 LANG=nl_BE.UTF-8 XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-$(mktemp -d)}"
printf 'Boodschappen\nMelk en brood\n' > "$HOME/Documenten/Notitie.txt"
cp /usr/local/share/arento/wallpaper.jpg "$HOME/Afbeeldingen/Foto.jpg"
for color in tomato seagreen goldenrod; do
    convert -size 640x480 "gradient:$color-black" "$HOME/Afbeeldingen/$color.jpg"
done
DESK="$(xdg-user-dir DESKTOP 2>/dev/null || true)"
[ -n "$DESK" ] && [ "$DESK" != "$HOME" ] || DESK="$HOME/Desktop"
mkdir -p "$DESK"
echo "Een brief" > "$DESK/Brief.txt"
mkdir -p "$DESK/Vakantie" "$HOME/Documenten/Werk"

Xvfb "$DISPLAY" -screen 0 1600x900x24 >/dev/null 2>&1 &
XVFB=$!
sleep 2

shot() { import -window root "$OUT/$1.png" 2>/dev/null || echo "no picture: $1"; }
app() { # name, app, extra arguments
    local name="$1" id="$2"
    shift 2
    /usr/local/bin/arento "--app=$id" "$@" > "$OUT/log-$name.txt" 2>&1 &
    local pid=$!
    sleep 4
    kill -0 "$pid" 2>/dev/null || echo "stopped too early: $name"
    shot "$name"
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    sleep 0.5
}
inside() { # name, app, then xdotool arguments that act in the window
    local name="$1" id="$2"
    shift 2
    /usr/local/bin/arento "--app=$id" > "$OUT/log-$name.txt" 2>&1 &
    local pid=$!
    sleep 4
    xdotool "$@"
    sleep 2
    shot "$name"
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    sleep 0.5
}
keys() { # name, key combination
    xdotool key "$2"
    sleep 2
    shot "$1"
    xdotool key Escape
    sleep 1
}

for theme in licht donker; do
    dark=false
    [ "$theme" = donker ] && dark=true
    # A coloured folder on a place of its own
    printf '[explorer]\nfolderLooks="{\\"%s\\":\\"#0078d4\\"}"\nshowLibraries=true\n' "$DESK/Vakantie" > "$HOME/.config/Arento/ArentoOS.conf"
    printf '[desktop]\niconPlaces="{\\"Vakantie\\":[3,2]}"\n[startmenu]\nlaunches="{\\"calculator\\":5,\\"notepad\\":4}"\n' >> "$HOME/.config/Arento/ArentoOS.conf"
    printf '[theme]\ndark=%s\n[taskbar]\nbatteryPercent=true\n[calendar]\nweekNumbers=true\n' "$dark" >> "$HOME/.config/Arento/ArentoOS.conf"
    /usr/local/bin/arento-session > "$OUT/log-sessie-$theme.txt" 2>&1 &
    SESSION=$!
    sleep 10
    kill -0 "$SESSION" 2>/dev/null || { echo "the session did not start"; cat "$OUT/log-sessie-$theme.txt"; exit 1; }
    shot "$theme-01-bureaublad"
    keys "$theme-02-start" Super_L
    keys "$theme-02-zoeken" super+s
    # Alle apps: names, letters, categories, grid
    xdotool key Super_L; sleep 2; xdotool mousemove 1048 206 click 1; sleep 1; shot "$theme-02-alle-apps"
    xdotool mousemove 560 240 click 1; sleep 1; shot "$theme-02-letters"
    xdotool key Escape; sleep 1; xdotool key Escape; sleep 1; xdotool key Super_L; sleep 2; xdotool mousemove 1048 206 click 1; sleep 1
    xdotool mousemove 950 206 click 1; sleep 1; xdotool mousemove 950 206 click 1; sleep 1; shot "$theme-02-raster"
    xdotool key Escape; sleep 1; xdotool key Escape; sleep 1
    # Drag an icon to a free place and name it there
    xdotool mousemove 67 675 mousedown 1; sleep 0.3; xdotool mousemove 90 660; sleep 0.3; xdotool mousemove 400 560; sleep 0.3; xdotool mousemove 600 460; sleep 0.5; xdotool mouseup 1; sleep 2
    shot "$theme-06-verplaatst"
    xdotool key F2; sleep 1; shot "$theme-06-naam-wijzigen"; xdotool key Escape; sleep 1
    keys "$theme-03-snelle-instellingen" super+a
    keys "$theme-04-meldingen" super+n
    keys "$theme-05-widgets" super+w
    xdotool mousemove 800 300 click 3; sleep 2; shot "$theme-06-snelmenu"; xdotool key Escape; sleep 1
    xdotool mousemove 627 467 click 3; sleep 2; shot "$theme-07-bestandsmenu"; xdotool key Escape; sleep 1
    app "$theme-10-verkenner" explorer
    app "$theme-11-verkenner-afbeeldingen" explorer "--dir=$HOME/Afbeeldingen"
    app "$theme-12-bibliotheek" explorer "--dir=bibliotheek://Afbeeldingen"
    app "$theme-12-bibliotheken" explorer "--dir=bibliotheek://"
    app "$theme-12-gekleurde-map" explorer "--dir=$DESK"
    app "$theme-20-instellingen" settings
    for page in display sound network personalization taskbar accounts accessibility about; do
        app "$theme-21-instellingen-$page" settings "--dir=$page"
    done
    app "$theme-30-kladblok" notepad --standalone -- "$HOME/Documenten/Notitie.txt"
    app "$theme-30-fotos" photos --standalone -- "$HOME/Afbeeldingen/Foto.jpg"
    app "$theme-30-paint" paint --standalone -- "$HOME/Afbeeldingen/Foto.jpg"
    app "$theme-40-mediaplayer" mediaplayer --standalone
    for id in store security recovery clock calculator terminal taskmgr weather sticky recorder mail contacts disks devicemanager drivers snip tips; do
        app "$theme-40-$id" "$id"
    done
    inside "$theme-50-taakbeheer-details" taskmgr mousemove 360 395 click 1
    inside "$theme-50-bureaubladpictogrammen" settings mousemove 404 456 click 1 sleep 2 mousemove 900 696 click 1
    inside "$theme-50-eigenschappen" explorer key alt+Return
    inside "$theme-50-klok-timer" clock mousemove 472 279 click 1
    inside "$theme-50-klok-alarm" clock mousemove 472 318 click 1 sleep 1 mousemove 1160 650
    inside "$theme-50-rekenmachine-bits" calculator mousemove 631 212 click 1 sleep 1 key --delay 150 Down Down Down Down Return
    inside "$theme-50-rekenmachine-datum" calculator mousemove 631 212 click 1 sleep 1 key --delay 150 Down Down Down Down Down Return
    inside "$theme-50-terminal-zoeken" terminal key --delay 80 l s Return ctrl+shift+f l Return
    inside "$theme-50-terminal-opdrachten" terminal key --delay 80 ctrl+shift+p
    inside "$theme-50-rekenmachine-grafiek" calculator mousemove 631 212 click 1 sleep 1 key --delay 150 Down Down Down Return
    xdotool key --clearmodifiers super+shift+s; sleep 3; shot "$theme-50-knipselbalk"
    xdotool mousemove 500 300 mousedown 1 mousemove 900 600; sleep 1; xdotool mouseup 1; sleep 4; shot "$theme-50-knipsel"
    pkill -f -- '--app=snip' ; sleep 1
    [ -s "$HOME/.local/share/arento/crash.log" ] && { echo "the shell crashed:"; cat "$HOME/.local/share/arento/crash.log"; }
    pkill -x -TERM arento; sleep 2
    pkill -x openbox; pkill -x picom
    kill "$SESSION" 2>/dev/null; wait "$SESSION" 2>/dev/null
done
kill "$XVFB"
find "$OUT" -name 'log-*.txt' -size 0 -delete
ls "$OUT" | wc -l
