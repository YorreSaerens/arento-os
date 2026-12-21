#pragma once
#include <QWidget>
#include <QVector>
#include <QHash>
#include <QSet>
#include <QColor>
#include <QStringList>
#include <QPair>
#include <QElapsedTimer>
#include <QPointer>
#include <memory>
#include "appusage.h"

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QLabel;
class QLineEdit;
class QTimer;
class QToolButton;
class QAction;
class QPushButton;
class QButtonGroup;
class QShowEvent;
class LiveGraphWidget;
class QThread;

// Windows 11 (24H2) Taakbeheer: collapsible navigation rail, search box in the
// title bar, per-page command bar, grouped Processen tree with heat-map cells
// and a Prestaties page with a resource list and one large graph.
class TaskManager : public QWidget
{
    Q_OBJECT
public:
    explicit TaskManager(QWidget *parent = nullptr);
    ~TaskManager() override;
    void setDarkTheme(bool dark);

    struct CoreTicks { quint64 idle = 0; quint64 total = 0; };
    static QVector<CoreTicks> parsePerCoreCpu(const QString &procStat);
    static QString readGpuTelemetry();

    // Heat-map cell shading like Windows: pale yellow when idle, deeper orange as usage rises.
    static QColor heatColor(double percent, bool dark);
    // Resource column header: the total percentage above the column name ("12%\nCPU").
    static QString columnHeader(const QString &name, double percent);
    // Services status column from systemd's active and sub state ("active"/"exited" -> "Actief").
    static QString serviceStatusLabel(const QString &activeState, const QString &subState);
    // Startup impact column. Arento does not start XDG autostart entries itself, so there is no
    // measurement to show: "Geen" for a disabled entry, otherwise "Niet gemeten" (as Windows words it).
    static QString startupImpactLabel(bool disabled);

    // Introspection (tests / accessibility)
    QStringList navLabels() const;            // rail items, "Instellingen" last
    QStringList commandLabels() const;        // Processen command bar
    QStringList processGroupLabels() const;   // Processen group headers
    int sampleCount() const { return m_sampleCount; } // process scans shown so far

protected:
    void showEvent(QShowEvent *event) override;
    bool event(QEvent *event) override;

private:
    QWidget *buildTitleStrip();
    void reclaimTitleStrip();
    QWidget *buildNavRail();
    QWidget *buildPageHeader(QWidget *page, const QString &title, const QList<QWidget *> &commands);
    QToolButton *makeCommand(QWidget *parent, const QString &glyph, const QString &text);

    QWidget *buildProcessesPage();
    QWidget *buildPerformancePage();
    QWidget *buildHistoryPage();
    QWidget *buildStartupPage();
    QWidget *buildUsersPage();
    QWidget *buildDetailsPage();
    QWidget *buildServicesPage();
    QWidget *buildSettingsPage();

    void selectPage(int index);
    void setNavCollapsed(bool collapsed);
    void applyNavTexts();
    void retintIcons();
    void setPerfMode(int mode);
    void setStats(const QList<QPair<QString, QString>> &stats);
    void applyUpdateSpeed(int speed);

    void refresh();
    void refreshServices();
    void showServices(int exitCode, const QString &output);
    void refreshStartup();
    void runNewTask();
    void endSelectedTask(QTableWidget *table);
    void endSelectedProcess();
    void toggleEfficiencyMode(int pid, quint64 startTime);
    void showDetailsMenu(const QPoint &pos);
    void chooseAffinity(int pid, quint64 startTime, const QString &name);
    void setProcessPriority(int pid, quint64 startTime, int niceValue);
    const QTreeWidgetItem *selectedProcessItem() const;
    void updateCommandState();
    void trackExpansion(QTreeWidgetItem *item, bool expanded);
    void setAllExpanded(bool expanded);
    void controlService(const QString &action);
    void toggleStartupItem();
    void updateHistory();
    void showHistory();
    void saveHistory();

    QWidget *m_titleStrip = nullptr;
    QLabel *m_titleIcon = nullptr;
    QLabel *m_titleText = nullptr;
    bool m_inTitleBar = false;
    QLineEdit *m_search;
    QAction *m_searchAction = nullptr;

    QWidget *m_rail = nullptr;
    QToolButton *m_hamburger = nullptr;
    QListWidget *m_nav;
    QListWidget *m_navFooter = nullptr;
    QStackedWidget *m_pages;
    bool m_navCollapsed = false;
    bool m_servicesLoaded = false;
    bool m_servicesLoading = false;
    bool m_servicesRequeryPending = false; // a refresh was asked while a query was running

    QTreeWidget *m_procTree = nullptr;
    QTableWidget *m_detailsTable = nullptr;
    QTableWidget *m_servicesTable = nullptr;
    QTableWidget *m_startupTable = nullptr;
    QTableWidget *m_historyTable = nullptr;
    QLabel *m_historyNote = nullptr;

    QList<QToolButton *> m_procCommands;
    QToolButton *m_endBtn = nullptr;
    QToolButton *m_ecoBtn = nullptr;
    QAction *m_groupAction = nullptr;
    QSet<QString> m_collapsedGroups;
    QSet<QString> m_expandedRows;
    QString m_selectedKey;

    QLabel *m_perfTitle = nullptr;
    QLabel *m_perfSub = nullptr;
    QLabel *m_graphTopLeft = nullptr;
    QLabel *m_graphSpan = nullptr;
    QLabel *m_perfFoot = nullptr;
    QVector<QLabel *> m_statKeys;
    QVector<QLabel *> m_statVals;
    QButtonGroup *m_perfButtons = nullptr;
    QLabel *m_cpuMini = nullptr;
    QLabel *m_ramMini = nullptr;
    QLabel *m_diskMini = nullptr;
    QLabel *m_netMini = nullptr;
    QLabel *m_gpuMini = nullptr;
    LiveGraphWidget *m_graph = nullptr;
    LiveGraphWidget *m_cpuSpark = nullptr;
    LiveGraphWidget *m_ramSpark = nullptr;
    LiveGraphWidget *m_diskSpark = nullptr;
    LiveGraphWidget *m_netSpark = nullptr;
    LiveGraphWidget *m_gpuSpark = nullptr;
    int m_perfMode = 0; // 0=CPU, 1=RAM, 2=Disk, 3=Network, 4=GPU
    bool m_dark = false;
    QColor m_accent = QColor("#0067c0");

    QVector<double> m_cpuHist;
    QVector<double> m_ramHist;
    QVector<double> m_diskHist;
    QVector<double> m_netHist;
    QVector<double> m_gpuHist;
    QTimer *m_timer;
    int m_intervalMs = 1500;
    QElapsedTimer m_sampleClock;
    QElapsedTimer m_monoClock;      // time stamps of the graph samples
    QVector<qint64> m_sampleTimes;
    quint64 m_prevIdle = 0;
    quint64 m_prevTotal = 0;
    quint64 m_prevDiskSectors = 0;
    quint64 m_prevDiskIoMs = 0;
    QString m_diskDev;  // whole disk holding the root file system, empty when unknown
    QString m_diskType; // "SSD", "HDD" or empty
    quint64 m_prevNetRx = 0;
    quint64 m_prevNetTx = 0;
    QHash<int, quint64> m_prevProcTicks;
    QHash<int, quint64> m_prevProcIo;
    AppUsage::SocketTable m_prevSockets;
    bool m_socketsValid = false; // m_prevSockets holds a real measurement
    AppUsage::History m_history;
    QElapsedTimer m_historySaved;
    QVector<CoreTicks> m_prevCoreTicks;
    QString m_cpuModel;
    int m_cpuCores = 0;
    double m_cpuBaseGhz = 0.0;
    QString m_cpuVirt;
    bool m_isVm = false;
    QString m_netIface;
    bool m_netWireless = false;

    // /proc is scanned on a worker thread (the first time directly, so the window opens filled).
    // Typing in the search box only filters the last sample.
    struct Sample;
    void applySample(const std::shared_ptr<Sample> &sample);
    void showProcesses();
    std::shared_ptr<Sample> m_sample;
    QPointer<QThread> m_scanThread;
    bool m_scanPending = false; // refresh() was asked while a scan was running
    int m_sampleCount = 0;
};
