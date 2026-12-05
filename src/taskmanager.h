#pragma once
#include <QWidget>

class QTableWidget;
class QLabel;
class QProgressBar;
class QTimer;

class TaskManager : public QWidget
{
    Q_OBJECT
public:
    explicit TaskManager(QWidget *parent = nullptr);

private:
    void refresh();
    void endSelectedTask();

    QLabel *m_cpuLbl;
    QProgressBar *m_cpuBar;
    QLabel *m_ramLbl;
    QProgressBar *m_ramBar;
    QTableWidget *m_table;
    QTimer *m_timer;
    quint64 m_prevIdle = 0;
    quint64 m_prevTotal = 0;
};
