#pragma once
#include <QWidget>
#include <QStringList>
#include <QPointer>
#include <QSet>
#include <functional>

class QLineEdit;
class QStackedWidget;
class QScrollArea;
class QPushButton;
class QLabel;
class QProgressBar;
class QProcess;
class QCheckBox;

struct StoreEntry {
    QString id;
    QString name;
    QString publisher;
    QString category;   // Internet, Hulpmiddelen, Media, Creatief, Kantoor, Ontwikkeling, Gaming
    QString license;    // MPL 2.0, GPLv3, Apache 2.0, MIT, AGPLv3, Proprietary
    QString shortDesc;
    QString longDesc;
    QString colorHex;
    QString monogram;
    QString bin;
    QString flatpakId;
    QString aptPkg;
    bool featured = false;
};

class StoreAppV2 : public QWidget
{
    Q_OBJECT
public:
    explicit StoreAppV2(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    static bool fuzzyMatch(const QString &query, const QString &candidate);

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void refreshInstalledCache(std::function<void()> then = {});
    void loadPermissionsAsync(const QString &flatpakId, const QList<QCheckBox *> &boxes);
    bool isInstalled(const StoreEntry &e) const;
    void launchEntry(const StoreEntry &e);
    void installEntry(const StoreEntry &e, QProgressBar *bar, QLabel *statusLbl, QPushButton *actionBtn);
    void uninstallEntry(const StoreEntry &e, QProgressBar *bar, QLabel *statusLbl, QPushButton *actionBtn);
    void enqueueInstall(const StoreEntry &e);
    void processQueueNext();
    void installLocalPackage();
    void loadRemoteDetailsAsync(const StoreEntry &e, QLabel *metaLbl, QLabel *relLbl, QWidget *shotsRow);

    void selectNav(int idx);
    void showHomePage();
    void showAppsPage(const QString &categoryFilter = QString());
    void showGamingPage();
    void showLibraryPage();
    void showSearchPage(const QString &query);
    void showDetailPage(const StoreEntry &entry);
    void setContentWidget(QWidget *w);

    QWidget *makeAppCard(const StoreEntry &e, QWidget *parent);
    void fetchMissingIcons();
    QMultiHash<QString, QPointer<QLabel>> m_waitingBadges;
    QLabel *makeAppIconBadge(const StoreEntry &e, int size, QWidget *parent);

    QList<StoreEntry> m_catalog;
    QSet<QString> m_installedFlatpaks;
    QLineEdit *m_search = nullptr;
    QList<QPushButton *> m_navBtns;
    QScrollArea *m_scroll = nullptr;
    QString m_activeCategory = "Alles";
    int m_activeNav = 0;
    QWidget *m_queueBanner = nullptr;
    QLabel *m_queueLbl = nullptr;
    QProgressBar *m_queueBar = nullptr;
    QList<StoreEntry> m_queue;
    bool m_queueRunning = false;
    QPointer<QProcess> m_queueProc;
    bool m_queuePaused = false;
    QPushButton *m_pauseBtn = nullptr;
    // For a child account: runs ok only when the app fits the age (Gezin en schermtijd)
    void checkAge(const StoreEntry &e, const std::function<void()> &ok);
    QSet<QString> m_ageOk;
    bool m_queueCancelled = false;
    QString m_liveSearchQuery; // last query searched live on Flathub
    QString m_runningId; // queue entry being installed right now
    // What the scroll area shows, so it can be rebuilt when the installed list arrives
    std::function<void()> m_reshow;
    QString m_detailId; // empty on list pages
    bool m_detailInstalled = false;
    bool m_dark = false;
};
