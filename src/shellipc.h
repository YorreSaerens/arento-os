#pragma once
#include <QObject>
#include <QString>
#include <QStringList>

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
    static bool forwardToRunningShell(const QString &appId, const QStringList &files);

public slots:
    bool OpenApp(const QString &app, const QStringList &files);

signals:
    void openAppRequested(const QString &app, const QStringList &files);
};
