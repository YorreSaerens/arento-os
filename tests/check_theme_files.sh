#!/bin/sh
# Arento OS: sanity check for the external-apps theme (plan step 9).
# Validates that the GTK/Openbox/icon theme files exist, the themerc files carry
# the Windows 11 keys, and that install.sh, the .deb and the ISO ship them.
# Usage: tests/check_theme_files.sh [REPO_DIR]   (run by CTest: arento_theme_files)
set -u

REPO="${1:-$(cd "$(dirname "$0")/.." && pwd)}"
FAIL=0
fail() { echo "FAIL: $*" >&2; FAIL=1; }
need_file() { [ -s "$REPO/$1" ] || fail "missing or empty: $1"; }
need_text() { grep -qF -- "$2" "$REPO/$1" 2>/dev/null || fail "$1 lacks: $2"; }

# GTK 3/4 theme, both variants
for v in Light Dark; do
    need_file "theme/gtk/Arento-$v/index.theme"
    need_text "theme/gtk/Arento-$v/index.theme" "GtkTheme=Arento-$v"
    for g in 3.0 4.0; do
        css="theme/gtk/Arento-$v/gtk-$g/gtk.css"
        need_file "$css"
        for c in theme_bg_color theme_fg_color theme_base_color theme_selected_bg_color \
                 theme_selected_fg_color borders accent_bg_color; do
            need_text "$css" "@define-color $c "
        done
        for sel in headerbar button entry check radio switch scale progressbar scrollbar \
                   popover notebook tooltip "row:selected"; do
            need_text "$css" "$sel"
        done
        # every { must be closed
        o=$(tr -cd '{' < "$REPO/$css" | wc -c)
        c=$(tr -cd '}' < "$REPO/$css" | wc -c)
        [ "$o" -eq "$c" ] || fail "$css: unbalanced braces ($o vs $c)"
        grep -q '\$' "$REPO/$css" && fail "$css: unsubstituted template variable"
    done
done
need_text theme/gtk/Arento-Light/gtk-3.0/gtk.css "@define-color accent_bg_color #005fb8;"
need_text theme/gtk/Arento-Dark/gtk-3.0/gtk.css "@define-color accent_bg_color #60cdff;"

# Openbox title bars
for rc in session/themerc session/themerc-light; do
    need_file "$rc"
    for k in "border.width: 1" "padding.height: 8" "window.label.text.justify: left" \
             window.active.title.bg.color window.inactive.title.bg.color \
             window.active.label.text.color window.inactive.label.text.color \
             window.active.button.hover.bg.color \
             "window.active.button.close.hover.bg.color: #c42b1c" \
             "window.active.button.close.hover.image.color: #ffffff"; do
        need_text "$rc" "$k"
    done
done
need_text session/themerc-light "window.active.title.bg.color: #f3f3f3"
need_text session/themerc "window.active.title.bg.color: #202020"
need_text session/openbox-rc.xml "<titleLayout>NLIMC</titleLayout>"
for b in iconify max max_toggled close; do
    for s in "" _hover _pressed; do
        need_file "theme/openbox/$b$s.xbm"
        need_text "theme/openbox/$b$s.xbm" "_width 10"
    done
done

# Icons, settings, gsettings, picom
need_file theme/icons/Arento/index.theme
need_text theme/icons/Arento/index.theme "Inherits=Adwaita,hicolor"
for i in folder user-home folder-documents folder-download folder-pictures folder-music folder-videos; do
    need_file "theme/icons/Arento/places/scalable/$i.svg"
done
need_text session/gtk-settings.ini "gtk-theme-name=Arento-Light"
need_text session/gtk-settings.ini "gtk-decoration-layout=:minimize,maximize,close"
need_text session/gtk-settings.ini "gtk-cursor-theme-size=24"
need_text session/90_arento.gschema.override "[org.gnome.desktop.interface:Arento]"
need_text session/arento-session "QT_QPA_PLATFORMTHEME=gtk3"
need_text session/arento-session "QT_QPA_PLATFORMTHEME=qt5ct"
need_text packaging/deps.sh '"qt5ct"'
need_text packaging/deps.sh '"qt6ct"'
# qt5ct/qt6ct config: a monospace FixedFont next to the Selawik UI font
need_text src/desktop.cpp '"[Fonts]\n"'
need_text src/desktop.cpp 'general=\"Selawik,10,'
need_text src/desktop.cpp 'fixed=\"Monospace,10,'
need_text session/arento-session "/etc/xdg/arento:"
need_text session/picom.conf "corner-radius = 8;"
need_text session/picom.conf "class_g = 'Arento OS'"

# Packaging ships everything
for f in install.sh packaging/build-deb.sh iso/build-iso.sh; do
    for t in "theme/gtk/Arento-" "gtk-4.0/gtk.css" "theme/openbox/*.xbm" "theme/icons/Arento" \
             "session/gtk-settings.ini" "90_arento.gschema.override" "glib-compile-schemas"; do
        need_text "$f" "$t"
    done
done

if [ "$FAIL" -ne 0 ]; then
    echo "Arento theme file check FAILED" >&2
    exit 1
fi
echo "Arento theme file check passed"
