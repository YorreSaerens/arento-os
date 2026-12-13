#include "settingsdaemon.h"
#include "accessibility.h"
#include <QDBusConnection>
#include <QRegularExpression>
#include <QSettings>

SettingsDaemon::SettingsDaemon(QObject *parent)
    : QObject(parent)
{
    QSettings s("Arento", "ArentoOS");
    m_dark = s.value("theme/dark", false).toBool();
    m_accent = s.value("ui/accent", s.value("theme/accent", "#0067c0")).toString();
    m_centered = s.value("taskbar/centered", true).toBool();
    m_language = s.value("locale/language", "Nederlands (België)").toString();
}

bool SettingsDaemon::registerService()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return false;
    return bus.registerService("org.arento.Settings")
        && bus.registerObject("/org/arento/Settings", this,
               QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties | QDBusConnection::ExportAllSignals);
}

void SettingsDaemon::SetDarkTheme(bool dark)
{
    if (m_dark == dark) return;
    m_dark = dark;
    QSettings s("Arento", "ArentoOS");
    s.setValue("theme/dark", dark);
    s.setValue("ui/darkMode", dark);
    emit ThemeChanged(dark);
}

void SettingsDaemon::SetAccentColor(const QString &hex)
{
    static const QRegularExpression hexRe(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    if (!hexRe.match(hex).hasMatch() || m_accent == hex) return;
    m_accent = hex;
    QSettings s("Arento", "ArentoOS");
    s.setValue("ui/accent", hex);
    s.setValue("theme/accent", hex);
    emit AccentChanged(hex);
}

void SettingsDaemon::SetTaskbarCentered(bool centered)
{
    if (m_centered == centered) return;
    m_centered = centered;
    QSettings("Arento", "ArentoOS").setValue("taskbar/centered", centered);
    emit TaskbarAlignmentChanged(centered);
}

void SettingsDaemon::SetLanguage(const QString &lang)
{
    if (lang.isEmpty() || m_language == lang) return;
    m_language = lang;
    Accessibility::setSystemLanguage(lang);
    emit LanguageChanged(lang);
}
