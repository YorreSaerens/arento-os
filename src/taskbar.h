#pragma once
#include <QWidget>
#include <QMap>
#include <QSet>

class QPushButton;
class QLabel;
class QTimer;
class QHBoxLayout;
class TaskbarAppButton;

class Taskbar : public QWidget
{
    Q_OBJECT
public:
    explicit Taskbar(QWidget *parent = nullptr);

    void addWindow(int id, const QString &appId, const QString &title);
    void removeWindow(int id);
    void setActiveWindow(int id);
    void updateWindowTitle(int id, const QString &title);
    void setLanguageLabel(const QString &label);

signals:
    void widgetsClicked();
    void startClicked();
    void searchClicked();
    void taskViewClicked();
    void pinnedAppClicked(const QString &appId);
    void chevronClicked();
    void langClicked();
    void quickSettingsClicked();
    void clockClicked();
    void showDesktopClicked();
    void windowClicked(int id);

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void updateClock();
    void layoutItems();
    void refreshAppIndicators();

    // Left: Widgets / Weather pill
    QPushButton *m_widgetsBtn;

    // Center: Start, Search, Task View, Pinned/Running App Icons
    QWidget *m_centerBox;
    QHBoxLayout *m_centerLayout;
    QPushButton *m_start;
    QPushButton *m_search;
    QPushButton *m_taskView;
    QMap<QString, TaskbarAppButton *> m_pinnedButtons;

    // Right: Chevron, Language, Unified Quick Settings pill, Unified Clock+Bell pill, Show Desktop sliver
    QWidget *m_trayBox;
    QPushButton *m_chevronBtn;
    QPushButton *m_langBtn;
    QPushButton *m_qsPill;
    QPushButton *m_clockPill;
    QLabel *m_clockLabel;
    QPushButton *m_showDesktopBtn;
    QTimer *m_timer;

    // Track open window IDs per appId
    QMap<int, QString> m_windowAppId;
    int m_activeId = -1;
};
