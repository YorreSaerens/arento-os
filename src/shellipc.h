#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

// Kleine D-Bus-interface (org.arento.Shell) waarmee `arento --app=<id> <bestand>`
// (bv. via xdg-open / .desktop-bestanden) een bestand opent in de al draaiende
// shell, in plaats van een tweede shell-proces te starten.
class ShellIpc : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.arento.Shell")

public:
    static constexpr const char *kService = "org.arento.Shell";
    static constexpr const char *kPath = "/org/arento/Shell";
    static constexpr const char *kInterface = "org.arento.Shell";

    explicit ShellIpc(QObject *parent = nullptr);
    bool registerService();

    // Ingebouwde apps die bestanden via de commandoregel/D-Bus accepteren.
    static bool isFileApp(const QString &appId);
    // Zet file://-URI's en relatieve paden om naar absolute lokale paden.
    // Andere URI-schema's (bv. http:// voor de mediaspeler) blijven ongewijzigd.
    static QStringList normalizeFileArgs(const QStringList &args, const QString &cwd);
    // Stuurt het verzoek naar een draaiende shell. false = geen shell bereikbaar.
    // Blocks up to 5 s: only for a process that has no window yet (command line start-up).
    static bool forwardToRunningShell(const QString &appId, const QStringList &files);
    // Same for a running GUI: the answer arrives later through done(accepted) (on context's
    // thread, not at all when context is gone). A timeout counts as accepted, see above.
    static void forwardToRunningShellAsync(const QString &appId, const QStringList &files, QObject *context,
                                           std::function<void(bool accepted)> done);
    // Instellingen in een eigen proces: wijziging doorgeven aan de shell
    // (thema, achtergrond, taakbalk, vergrendelen, ...). Never blocks the GUI: done(accepted)
    // is called when the shell has answered (false = unknown key, no shell or refused). done
    // needs a context; without done the call is fire-and-forget (the order of calls is kept).
    static void sendSetting(const QString &key, const QStringList &values = {}, QObject *context = nullptr,
                            std::function<void(bool accepted)> done = {});
    static bool isKnownSetting(const QString &key);
    // Melding uit een app-proces: org.freedesktop.Notifications (de shell toont een
    // toast en zet ze in het meldingencentrum). Wacht niet op antwoord.
    static bool notify(const QString &appName, const QString &summary, const QString &body);
    // org.arento.Shell.SnipFinished on the session bus: a screen capture asked for by a
    // Knipprogramma process ended (captured, or cancelled/failed with an error text).
    static bool broadcastSnipFinished(bool captured, const QString &error);
    // Called while handling settingRequested: ApplySetting then answers false to the caller.
    void refuseSetting() { m_refused = true; }

public slots:
    bool OpenApp(const QString &app, const QStringList &files);
    bool ApplySetting(const QString &key, const QStringList &values);

signals:
    void openAppRequested(const QString &app, const QStringList &files);
    void settingRequested(const QString &key, const QStringList &values);

private:
    bool m_refused = false;
};

// Volgt org.arento.Settings.ThemeChanged op de sessiebus, zodat apps in een
// eigen proces meteen licht/donker wisselen wanneer de shell dat doet.
class ThemeFollower : public QObject
{
    Q_OBJECT
public:
    explicit ThemeFollower(QObject *parent = nullptr);
    bool isConnected() const { return m_connected; }

signals:
    void darkThemeChanged(bool dark);

private slots:
    void onThemeChanged(bool dark);

private:
    bool m_connected = false;
};

// Follows org.arento.Shell.SnipFinished, so a Knipprogramma in its own process knows when
// the capture it asked the shell for has ended.
class SnipFollower : public QObject
{
    Q_OBJECT
public:
    explicit SnipFollower(QObject *parent = nullptr);
    bool isConnected() const { return m_connected; }

signals:
    void snipFinished(bool captured, const QString &error);

private slots:
    void onSnipFinished(bool captured, const QString &error);

private:
    bool m_connected = false;
};
