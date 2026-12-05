#pragma once
#include <QWidget>
#include <QVector>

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

private:
    QWidget *buildProcessesPage();
    QWidget *buildPerformancePage();
    QWidget *buildHistoryPage();
    QWidget *buildStartupPage();
    QWidget *buildUsersPage();
    QWidget *buildDetailsPage();
    QWidget *buildServicesPage();

    void refresh();
    void runNewTask();
    void endSelectedTask(QTableWidget *table);

    QLineEdit *m_search;
    QListWidget *m_nav;
    QStackedWidget *m_pages;

    QTableWidget *m_procTable = nullptr;
    QTableWidget *m_detailsTable = nullptr;
    QTableWidget *m_servicesTable = nullptr;

    QLabel *m_perfTitle = nullptr;
    QLabel *m_perfSub = nullptr;
    QLabel *m_perfStats = nullptr;
    QLabel *m_cpuMini = nullptr;
    QLabel *m_ramMini = nullptr;
    LiveGraphWidget *m_graph = nullptr;
    int m_perfMode = 0; // 0 = CPU, 1 = RAM

    QVector<double> m_cpuHist;
    QVector<double> m_ramHist;
    QTimer *m_timer;
    quint64 m_prevIdle = 0;
    quint64 m_prevTotal = 0;
};
