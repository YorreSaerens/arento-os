#pragma once
#include <QWidget>
#include <QVector>
#include <QHash>

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QLabel;
class QLineEdit;
class QTimer;
class LiveGraphWidget;

class TaskManager : public QWidget
{
    Q_OBJECT
public:
    explicit TaskManager(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct CoreTicks { quint64 idle = 0; quint64 total = 0; };
    static QVector<CoreTicks> parsePerCoreCpu(const QString &procStat);
    static QString readGpuTelemetry();

private:
    QWidget *buildProcessesPage();
    QWidget *buildPerformancePage();
    QWidget *buildHistoryPage();
    QWidget *buildStartupPage();
    QWidget *buildUsersPage();
    QWidget *buildDetailsPage();
    QWidget *buildServicesPage();

    void refresh();
    void refreshServices();
    void refreshStartup();
    void runNewTask();
    void endSelectedTask(QTableWidget *table);
    void controlService(const QString &action);
    void toggleStartupItem();

    QLineEdit *m_search;
    QListWidget *m_nav;
    QStackedWidget *m_pages;

    QTableWidget *m_procTable = nullptr;
    QTableWidget *m_detailsTable = nullptr;
    QTableWidget *m_servicesTable = nullptr;
    QTableWidget *m_startupTable = nullptr;

    QLabel *m_perfTitle = nullptr;
    QLabel *m_perfSub = nullptr;
    QLabel *m_perfStats = nullptr;
    QLabel *m_cpuMini = nullptr;
    QLabel *m_ramMini = nullptr;
    QLabel *m_diskMini = nullptr;
    QLabel *m_netMini = nullptr;
    LiveGraphWidget *m_graph = nullptr;
    LiveGraphWidget *m_cpuSpark = nullptr;
    LiveGraphWidget *m_ramSpark = nullptr;
    LiveGraphWidget *m_diskSpark = nullptr;
    LiveGraphWidget *m_netSpark = nullptr;
    int m_perfMode = 0; // 0=CPU, 1=RAM, 2=Disk, 3=Network
    bool m_dark = false;

    QVector<double> m_cpuHist;
    QVector<double> m_ramHist;
    QVector<double> m_diskHist;
    QVector<double> m_netHist;
    QTimer *m_timer;
    quint64 m_prevIdle = 0;
    quint64 m_prevTotal = 0;
    quint64 m_prevDiskSectors = 0;
    quint64 m_prevNetBytes = 0;
    QHash<int, quint64> m_prevProcTicks;
    QVector<CoreTicks> m_prevCoreTicks;
    QString m_cpuModel;
};
