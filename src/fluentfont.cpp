#include "fluentfont.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSaveFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPixmap>
#include <QAbstractButton>
#include <QLabel>
#include <QFileInfo>
#include <QSettings>

namespace FluentFont {
namespace {

QString g_ui;
QString g_icons;
bool g_installed = false;

const QHash<QString, char32_t> &table()
{
    // Generated from FluentSystemIcons-Regular.json (20 px variants where available).
    static const QHash<QString, char32_t> t{
    {"sound", 0xEB42}, // ic_fluent_speaker_2_20_regular
    {"bell", 0xF114}, // ic_fluent_alert_20_regular
    {"bluetooth", 0xF1DE}, // ic_fluent_bluetooth_20_regular
    {"wifi", 0xF8AC}, // ic_fluent_wifi_1_20_regular
    {"ethernet", 0xF359}, // ic_fluent_desktop_20_regular: Windows 11 shows a wired link as a monitor, not a plug
    {"airplane", 0xF10F}, // ic_fluent_airplane_20_regular
    {"night", 0xF87D}, // ic_fluent_weather_moon_20_regular
    {"hotspot", 0xE962}, // ic_fluent_phone_link_setup_20_regular
    {"multitask", 0xEC99}, // ic_fluent_task_list_square_ltr_20_regular
    {"start", 0xF462}, // ic_fluent_grid_20_regular
    {"user", 0xF5BD}, // ic_fluent_person_20_regular
    {"scale", 0xF8C4}, // ic_fluent_zoom_in_20_regular
    {"search", 0xF68F}, // ic_fluent_search_20_regular
    {"captions", 0xE379}, // ic_fluent_closed_caption_20_regular
    {"display", 0xF359}, // ic_fluent_desktop_20_regular
    {"hdr", 0xE6EB}, // ic_fluent_hdr_20_regular
    {"video", 0xF84C}, // ic_fluent_video_20_regular
    {"focus", 0xF7B8}, // ic_fluent_target_arrow_20_regular
    {"clock", 0xF2DD}, // ic_fluent_clock_20_regular
    {"power", 0xF60E}, // ic_fluent_power_20_regular
    {"storage", 0xE6E3}, // ic_fluent_hard_drive_20_regular
    {"usb", 0xF83F}, // ic_fluent_usb_stick_20_regular
    {"check", 0xF298}, // ic_fluent_checkmark_circle_20_regular
    {"clipboard", 0xF2C9}, // ic_fluent_clipboard_20_regular
    {"info", 0xF4A3}, // ic_fluent_info_20_regular
    {"lock", 0xE78F}, // ic_fluent_lock_closed_20_regular
    {"vpn", 0xEAD0}, // ic_fluent_shield_lock_20_regular
    {"key", 0xF4B6}, // ic_fluent_key_20_regular
    {"keyboard", 0xF4B8}, // ic_fluent_keyboard_20_regular
    {"mouse", 0xE443}, // ic_fluent_cursor_20_regular
    {"printer", 0xF62A}, // ic_fluent_print_20_regular
    {"phone", 0xF5E0}, // ic_fluent_phone_20_regular
    {"camera", 0xF254}, // ic_fluent_camera_20_regular
    {"image", 0xF488}, // ic_fluent_image_20_regular
    {"palette", 0xE725}, // ic_fluent_image_multiple_20_regular
    {"contrast", 0xE452}, // ic_fluent_dark_theme_20_regular
    {"taskbar", 0xE8AC}, // ic_fluent_panel_bottom_20_regular
    {"apps", 0xF133}, // ic_fluent_apps_20_regular
    {"globe", 0xF45A}, // ic_fluent_globe_20_regular
    {"proxy", 0xF769}, // ic_fluent_server_20_regular
    {"mic", 0xE7F9}, // ic_fluent_mic_20_regular
    {"rotate", 0xF185}, // ic_fluent_arrow_rotate_clockwise_20_regular
    {"font", 0xF7E4}, // ic_fluent_text_font_20_regular
    {"game", 0xE68A}, // ic_fluent_games_20_regular
    {"location", 0xF4F8}, // ic_fluent_location_20_regular
    {"app", 0xE05C}, // ic_fluent_app_generic_20_regular
    {"volume_low", 0xEB3D}, // ic_fluent_speaker_1_20_regular
    {"volume", 0xEB42}, // ic_fluent_speaker_2_20_regular
    {"volume_mute", 0xEB4A}, // ic_fluent_speaker_mute_20_regular
    {"sound_mixer", 0xF587}, // ic_fluent_options_20_regular
    {"network", 0xF8AC}, // ic_fluent_wifi_1_20_regular
    {"accessibility", 0xF103}, // ic_fluent_accessibility_20_regular
    {"share", 0xF6AF}, // ic_fluent_share_20_regular
    {"cast", 0xF26C}, // ic_fluent_cast_20_regular
    {"project", 0xEABA}, // ic_fluent_share_screen_start_20_regular
    {"taskview", 0xEC99}, // ic_fluent_task_list_square_ltr_20_regular
    {"chevron_up", 0xF2B6}, // ic_fluent_chevron_up_20_regular
    {"battery", 0xE143}, // ic_fluent_battery_10_20_regular
    {"performance", 0xED9B}, // ic_fluent_top_speed_20_regular
    {"brightness", 0xE1F7}, // ic_fluent_brightness_high_20_regular
    {"cut", 0xF33A}, // ic_fluent_cut_20_regular
    {"copy", 0xF32B}, // ic_fluent_copy_20_regular
    {"paste", 0xF2D5}, // ic_fluent_clipboard_paste_20_regular
    {"rename", 0xF669}, // ic_fluent_rename_20_regular
    {"delete", 0xF34C}, // ic_fluent_delete_20_regular
    {"sort", 0xF18A}, // ic_fluent_arrow_sort_20_regular
    {"view", 0xF462}, // ic_fluent_grid_20_regular
    {"filter", 0xF406}, // ic_fluent_filter_20_regular
    {"more", 0xE824}, // ic_fluent_more_horizontal_20_regular
    {"new", 0xF10C}, // ic_fluent_add_circle_20_regular
    {"edit", 0xF3DD}, // ic_fluent_edit_20_regular
    {"settings", 0xF6A9}, // ic_fluent_settings_20_regular
    {"back", 0xF15B}, // ic_fluent_arrow_left_20_regular
    {"forward", 0xF181}, // ic_fluent_arrow_right_20_regular
    {"up", 0xF19B}, // ic_fluent_arrow_up_20_regular
    {"refresh", 0xF13D}, // ic_fluent_arrow_clockwise_20_regular
    {"details", 0xE8BD}, // ic_fluent_panel_right_20_regular
    {"folder", 0xF418}, // ic_fluent_folder_20_regular
    {"document", 0xF378}, // ic_fluent_document_20_regular
    {"home", 0xF480}, // ic_fluent_home_20_regular
    {"gallery", 0xE725}, // ic_fluent_image_multiple_20_regular
    {"desktop", 0xF359}, // ic_fluent_desktop_20_regular
    {"download", 0xF150}, // ic_fluent_arrow_download_20_regular
    {"music", 0xE854}, // ic_fluent_music_note_2_20_regular
    {"pc", 0xF359}, // ic_fluent_desktop_20_regular
    {"trash", 0xF34C}, // ic_fluent_delete_20_regular
    {"star", 0xF70F}, // ic_fluent_star_20_regular
    {"pin", 0xF601}, // ic_fluent_pin_20_regular
    {"close", 0xF369}, // ic_fluent_dismiss_20_regular
    {"add", 0xF109}, // ic_fluent_add_20_regular
    {"terminal", 0xEE6F}, // ic_fluent_window_console_20_regular
    {"undo", 0xF199}, // ic_fluent_arrow_undo_20_regular
    {"redo", 0xF16E}, // ic_fluent_arrow_redo_20_regular
    {"select_all", 0xEA86}, // ic_fluent_select_all_on_20_regular
    {"properties", 0xEE86}, // ic_fluent_wrench_20_regular
    {"open", 0xF582}, // ic_fluent_open_20_regular
    {"new_tab", 0xEBE5}, // ic_fluent_tab_add_20_regular
    {"signout", 0xEAFA}, // ic_fluent_sign_out_20_regular
    {"restart", 0xF13D}, // ic_fluent_arrow_clockwise_20_regular
    {"sleep", 0xF87D}, // ic_fluent_weather_moon_20_regular
    {"shield", 0xF6BE}, // ic_fluent_shield_20_regular
    {"brush", 0xF592}, // ic_fluent_paint_brush_20_regular
    {"calendar", 0xE24E}, // ic_fluent_calendar_ltr_20_regular
    {"notes", 0xF56B}, // ic_fluent_note_20_regular
    {"mail", 0xF506}, // ic_fluent_mail_20_regular
    {"task_manager", 0xE9DC}, // ic_fluent_pulse_20_regular
    {"run", 0xF605}, // ic_fluent_play_20_regular
    {"emoji", 0xF3E0}, // ic_fluent_emoji_20_regular
    {"zip", 0xF435}, // ic_fluent_folder_zip_20_regular
    {"link", 0xF4E4}, // ic_fluent_link_20_regular
    {"eye", 0xE5F2}, // ic_fluent_eye_20_regular
    {"dark", 0xE452}, // ic_fluent_dark_theme_20_regular
    {"checkbox", 0xF28D}, // ic_fluent_checkbox_checked_20_regular
    {"caret_up", 0xE2A7}, // ic_fluent_caret_up_12_regular
    {"caret_down", 0xF25F}, // ic_fluent_caret_down_12_regular
    {"chevron_down", 0xF2A3}, // ic_fluent_chevron_down_20_regular
    {"chevron_right", 0xF2B0}, // ic_fluent_chevron_right_20_regular
    {"chevron_left", 0xF2AA}, // ic_fluent_chevron_left_20_regular
    {"play", 0xF605}, // ic_fluent_play_20_regular
    {"pause", 0xF5A1}, // ic_fluent_pause_20_regular
    {"next", 0xF569}, // ic_fluent_next_20_regular
    {"previous", 0xF628}, // ic_fluent_previous_20_regular
    };
    return t;
}

QString loadFamily(const QString &path)
{
    const int id = QFontDatabase::addApplicationFont(path);
    if (id < 0)
        return {};
    const QStringList fams = QFontDatabase::applicationFontFamilies(id);
    return fams.isEmpty() ? QString() : fams.first();
}

} // namespace

void install()
{
    if (g_installed)
        return;
    g_installed = true;
    for (const char *f : {":/fonts/selawk.ttf", ":/fonts/selawksl.ttf", ":/fonts/selawkl.ttf",
                          ":/fonts/selawksb.ttf", ":/fonts/selawkb.ttf"}) {
        const QString fam = loadFamily(QString::fromLatin1(f));
        if (g_ui.isEmpty() && !fam.isEmpty())
            g_ui = fam;
    }
    g_icons = loadFamily(QStringLiteral(":/fonts/FluentSystemIcons-Regular.ttf"));

    if (!g_ui.isEmpty() && qobject_cast<QApplication *>(QCoreApplication::instance())) {
        const int pct = QSettings("Arento", "ArentoOS").value("accessibility/textPct", 100).toInt();
        QFont f(g_ui);
        f.setPointSizeF(10.0 * qBound(50, pct, 300) / 100.0);
        f.setHintingPreference(QFont::PreferVerticalHinting);
        f.setStyleStrategy(QFont::PreferAntialias);
        QApplication::setFont(f);
    }
}

QString uiFamily() { return g_ui; }
QString iconFamily() { return g_icons; }

char32_t codepoint(const QString &name)
{
    return table().value(name, 0);
}

bool hasGlyph(const QString &name)
{
    return !g_icons.isEmpty() && codepoint(name) != 0;
}

QString glyph(const QString &name)
{
    const char32_t cp = codepoint(name);
    return cp ? QString::fromUcs4(&cp, 1) : QString();
}

QFont iconFont(int pixelSize)
{
    QFont f(g_icons);
    f.setPixelSize(qMax(1, pixelSize));
    f.setStyleStrategy(QFont::NoFontMerging);
    return f;
}

QIcon icon(const QString &name, int size, const QColor &ink)
{
    if (!hasGlyph(name) || size <= 0)
        return {};
    const qreal dpr = qMax<qreal>(1.0, qApp ? qApp->devicePixelRatio() : 1.0);
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(ink);
    p.setFont(iconFont(size));
    p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, glyph(name));
    p.end();
    return QIcon(pm);
}

QString fontconfigRule()
{
    return QStringLiteral(
        "<?xml version=\"1.0\"?>\n"
        "<!DOCTYPE fontconfig SYSTEM \"fonts.dtd\">\n"
        "<!-- Arento OS: Windows 11 typography (Selawik, metric-compatible with Segoe UI) -->\n"
        "<fontconfig>\n"
        "  <alias binding=\"same\"><family>Segoe UI</family><prefer><family>Selawik</family></prefer></alias>\n"
        "  <alias binding=\"same\"><family>Segoe UI Variable</family><prefer><family>Selawik</family></prefer></alias>\n"
        "  <alias><family>system-ui</family><prefer><family>Selawik</family></prefer></alias>\n"
        "  <alias><family>sans-serif</family><prefer><family>Selawik</family></prefer></alias>\n"
        "</fontconfig>\n");
}

namespace {
// fontconfig's default user paths follow the XDG base directories
// ($XDG_DATA_HOME/fonts, $XDG_CONFIG_HOME/fontconfig), with the usual fallbacks.
QString xdgDir(const char *var, const QString &fallback)
{
    const QString v = qEnvironmentVariable(var);
    return (!v.isEmpty() && QDir::isAbsolutePath(v)) ? QDir::cleanPath(v) : QDir::homePath() + fallback;
}
QString userDataHome() { return xdgDir("XDG_DATA_HOME", QStringLiteral("/.local/share")); }
QString userConfigHome() { return xdgDir("XDG_CONFIG_HOME", QStringLiteral("/.config")); }

// Writes data to path only when the content differs. Returns true if written.
bool writeIfChanged(const QString &path, const QByteArray &data)
{
    QFile cur(path);
    if (cur.open(QIODevice::ReadOnly) && cur.readAll() == data)
        return false;
    cur.close();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly))
        return false;
    out.write(data);
    return out.commit();
}
} // namespace

void exportForSystem()
{
    if (g_ui.isEmpty())
        return;
    const QString fontDir = userDataHome() + QStringLiteral("/fonts/arento");
    bool changed = false;
    for (const char *f : {"selawk.ttf", "selawksl.ttf", "selawkl.ttf", "selawksb.ttf", "selawkb.ttf"}) {
        QFile src(QStringLiteral(":/fonts/") + QLatin1String(f));
        if (src.open(QIODevice::ReadOnly))
            changed |= writeIfChanged(fontDir + QLatin1Char('/') + QLatin1String(f), src.readAll());
    }
    changed |= writeIfChanged(userConfigHome() + QStringLiteral("/fontconfig/conf.d/60-arento-selawik.conf"),
                              fontconfigRule().toUtf8());
    if (changed)
        QProcess::startDetached(QStringLiteral("fc-cache"), {QStringLiteral("-f"), fontDir});
}

bool tag(QWidget *w, const QString &name, int size)
{
    if (!w || !hasGlyph(name))
        return false;
    w->setProperty("fluentIcon", name);
    w->setProperty("fluentIconSize", size);
    if (auto *b = qobject_cast<QAbstractButton *>(w))
        b->setIconSize(QSize(size, size));
    return true;
}

void retint(QWidget *root, bool dark)
{
    if (!root)
        return;
    const QColor ink = dark ? QColor("#f3f3f3") : QColor("#1a1a1a");
    QList<QWidget *> widgets = root->findChildren<QWidget *>();
    widgets.prepend(root);
    for (QWidget *w : widgets) {
        const QString name = w->property("fluentIcon").toString();
        if (name.isEmpty())
            continue;
        const int size = qMax(1, w->property("fluentIconSize").toInt());
        const QIcon ic = icon(name, size, ink);
        if (auto *b = qobject_cast<QAbstractButton *>(w))
            b->setIcon(ic);
        else if (auto *l = qobject_cast<QLabel *>(w))
            l->setPixmap(ic.pixmap(size, size));
    }
}

} // namespace FluentFont
