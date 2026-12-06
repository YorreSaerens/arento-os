#pragma once
#include <QObject>
#include <QString>

// Central Arento Settings Daemon over Session D-Bus (org.arento.Settings).
// Synchronizes Dark/Light theme, accent color, taskbar alignment, and display language
// across all Arento OS processes (shell, standalone explorer/settings/store, and CLI).
class SettingsDaemon : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.arento.Settings")
    Q_PROPERTY(bool DarkTheme READ darkTheme WRITE SetDarkTheme)
    Q_PROPERTY(QString AccentColor READ accentColor WRITE SetAccentColor)
    Q_PROPERTY(bool TaskbarCentered READ taskbarCentered WRITE SetTaskbarCentered)
    Q_PROPERTY(QString Language READ language WRITE SetLanguage)

public:
    explicit SettingsDaemon(QObject *parent = nullptr);
    bool registerService();

    bool darkTheme() const { return m_dark; }
    QString accentColor() const { return m_accent; }
    bool taskbarCentered() const { return m_centered; }
    QString language() const { return m_language; }

public slots:
    void SetDarkTheme(bool dark);
    void SetAccentColor(const QString &hex);
    void SetTaskbarCentered(bool centered);
    void SetLanguage(const QString &lang);

signals:
    void ThemeChanged(bool dark);
    void AccentChanged(const QString &hex);
    void TaskbarAlignmentChanged(bool centered);
    void LanguageChanged(const QString &lang);

private:
    bool m_dark = false;
    QString m_accent = "#0067c0";
    bool m_centered = true;
    QString m_language = "Nederlands (België)";
};
