#pragma once
#include "explorerextras.h"
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTime>
#include <functional>

class QWidget;
class QTimer;
class QFileSystemWatcher;

// Pages of Instellingen for maintenance and administration, the counterparts of Windows tools
// such as Taakplanner, Schijfopruiming and Bestandsgeschiedenis.
namespace SystemTools {

QWidget *toolsPage(const std::function<void(const QString &title, QWidget *page)> &open); // list of the pages below
QWidget *cleanupPage();
QWidget *troubleshootPage();
QWidget *taskSchedulerPage();
QWidget *optionalPartsPage();
QWidget *configEditorPage();
QWidget *optionalUpdatesPage();
QWidget *restorePointsPage();
QWidget *usbDevicesPage();
QWidget *privacyLogPage();

QWidget *updatePauseCard(QWidget *parent);
QWidget *fileHistoryCard(QWidget *parent);
QWidget *transferCard(QWidget *parent);       // settings to another computer
QWidget *advancedStartCard(QWidget *parent);  // firmware settings
QWidget *batteryCards(QWidget *parent);       // health and automatic saving
QWidget *virusCards(QWidget *parent);         // scan of downloads and on a schedule
QWidget *cameraBlockCard(QWidget *parent);

// --- logic without widgets ---
struct RestorePoint {
    QString name; // "2026-12-01_10-00-01"
    QString comment;
};
QList<RestorePoint> parseTimeshiftList(const QString &output);

struct ScheduledTask {
    QString id;      // a-z, 0-9 and "-"
    QString name;
    QString command;
    QString repeat;  // "daily", "login", or a weekday "Mon".."Sun"
    QTime time;
};
QString taskId(const QString &name);
QString taskTimerUnit(const ScheduledTask &task);
QString taskServiceUnit(const ScheduledTask &task);
ScheduledTask parseTaskTimer(const QString &id, const QString &unit); // the command is in a file of its own

// Packages of "apt list --upgradable"
struct PendingUpdate {
    QString package;
    QString version;
    QString oldVersion;
};
QList<PendingUpdate> parseUpgradable(const QString &output);

// Settings that make sense on another computer: no PIN, paths of this pc or window positions
bool isPortableSetting(const QString &key);

// --- Bestandsgeschiedenis: <drive>/Arento Bestandsgeschiedenis/{huidig,versies/<time>} ---
QString historyFolder();   // of the chosen drive; empty when it is off or not connected
QStringList historySources(); // Documenten, Afbeeldingen, ... inside the home folder
// rsync arguments: what changed or disappeared moves to the version folder
QStringList historyRsyncArgs(const QString &source, const QString &root, const QString &stamp);
QList<ExplorerExtras::FileVersion> historyVersions(const QString &path, const QString &root); // reads the disk
// Version folders that are older than this many days (0 = keep everything)
QStringList expiredVersions(const QStringList &folders, const QDateTime &now, int days);

} // namespace SystemTools

// Background work for the pages above: file history, virus scans of new downloads and on a schedule
class SystemGuard : public QObject
{
    Q_OBJECT
public:
    explicit SystemGuard(QObject *parent = nullptr);
    void check();
    static bool isFinishedDownload(const QString &fileName); // not ".part" and such

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void checkHistory();
    void backUpNext();
    void checkScan();
    void checkDownloads();
    void scan(const QString &path, bool folder);

    QTimer *m_timer = nullptr;
    QTimer *m_downloadTimer = nullptr;
    QFileSystemWatcher *m_watcher = nullptr;
    QStringList m_historyQueue;
    QString m_historyRoot;
    QString m_historyStamp;
    bool m_historyFailed = false;
    bool m_scanning = false;
    QDateTime m_watchingSince;
    QHash<QString, QDateTime> m_scanned; // path and time of the file that was scanned
};
