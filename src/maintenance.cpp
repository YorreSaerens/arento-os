#include "maintenance.h"
#include "asyncproc.h"
#include "asynctask.h"
#include "settingspro.h"
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>

BackgroundMaintenance::BackgroundMaintenance(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, &BackgroundMaintenance::check);
    m_timer->start(60 * 60 * 1000);
    QTimer::singleShot(5 * 60 * 1000, this, &BackgroundMaintenance::check); // not during sign-in
}

bool BackgroundMaintenance::isDue(const QDateTime &lastRun, const QDateTime &now, int days)
{
    if (days <= 0)
        return false;
    // A last run in the future means that the clock was wrong: do not wait for it
    return !lastRun.isValid() || lastRun > now || lastRun.addDays(days) <= now;
}

bool BackgroundMaintenance::isMetered(const QString &nmcliOutput)
{
    for (const QString &line : nmcliOutput.split('\n', Qt::SkipEmptyParts)) {
        if (line.trimmed().startsWith(QLatin1String("yes")))
            return true;
    }
    return false;
}

void BackgroundMaintenance::check()
{
    checkStorageSense();
    checkStoreUpdates();
}

void BackgroundMaintenance::checkStorageSense()
{
    const SettingsPro::StorageSenseConfig cfg = SettingsPro::loadStorageSenseConfig();
    const QDateTime last = QSettings("Arento", "ArentoOS").value("storage/lastRun").toDateTime();
    if (m_cleaning || !isDue(last, QDateTime::currentDateTime(), SettingsPro::storageScheduleDays(cfg.schedule)))
        return;
    m_cleaning = true;
    AsyncTask::run(this, [cfg] { return SettingsPro::runStorageSenseCleanup(cfg, false); },
                   [this](const SettingsPro::StorageSenseResult &r) {
        m_cleaning = false;
        QSettings("Arento", "ArentoOS").setValue("storage/lastRun", QDateTime::currentDateTime());
        if (r.trashDeleted > 0 || r.downloadsTrashed > 0)
            emit toastRequested("Opslaggevoel",
                QString("%1 item(s) uit de Prullenbak verwijderd, %2 download(s) naar de Prullenbak verplaatst.")
                    .arg(r.trashDeleted).arg(r.downloadsTrashed));
    });
}

void BackgroundMaintenance::checkStoreUpdates()
{
    const QSettings cfg("Arento", "ArentoOS");
    const QDate pausedUntil = cfg.value("update/pausedUntil").toDate();
    if (m_updating || !cfg.value("store/autoUpdate", true).toBool()
        || (pausedUntil.isValid() && pausedUntil > QDate::currentDate())
        || !isDue(cfg.value("store/lastAutoUpdate").toDateTime(), QDateTime::currentDateTime(), 1)
        || QStandardPaths::findExecutable("flatpak").isEmpty())
        return;
    m_updating = true;
    AsyncProc::run("nmcli", {"-t", "-g", "GENERAL.METERED", "device", "show"}, this,
                   [this](int, const QString &out, const QString &) {
        if (isMetered(out)) {
            m_updating = false; // tried again in an hour
            return;
        }
        AsyncProc::run("flatpak", {"update", "-y", "--user", "--noninteractive"}, this,
                       [this](int code, const QString &, const QString &) {
            m_updating = false;
            if (code == 0) // after a failure (offline) it is tried again in an hour
                QSettings("Arento", "ArentoOS").setValue("store/lastAutoUpdate", QDateTime::currentDateTime());
        });
    }, 10000);
}
