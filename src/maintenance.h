#pragma once
#include <QDateTime>
#include <QObject>

class QTimer;

// Background upkeep of the shell session: the Opslaggevoel schedule from Settings and the
// automatic app updates from the Store. Looks once an hour whether something is due, so a
// computer that was off or offline catches up later.
class BackgroundMaintenance : public QObject
{
    Q_OBJECT
public:
    explicit BackgroundMaintenance(QObject *parent = nullptr);

    // days: length of the period; without a previous run it is due at once
    static bool isDue(const QDateTime &lastRun, const QDateTime &now, int days);
    // Output of `nmcli -t -g GENERAL.METERED device show`: "yes", "no (guessed)", ... per device
    static bool isMetered(const QString &nmcliOutput);

    void check();

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void checkStorageSense();
    void checkStoreUpdates();

    QTimer *m_timer = nullptr;
    bool m_cleaning = false;
    bool m_updating = false;
};
