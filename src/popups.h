#pragma once
#include <QWidget>

class QStackedWidget;
class QLabel;
class QTimer;
class QLineEdit;
class QPushButton;

class QuickSettingsPopup : public QWidget
{
    Q_OBJECT
public:
    explicit QuickSettingsPopup(QWidget *parent = nullptr);
    void resetToMain();
    void setDarkTheme(bool dark);

signals:
    void openSettingsRequested();

private:
    QWidget *buildMainPage();
    QWidget *buildWifiSubpage();
    QWidget *buildBluetoothSubpage();
    QWidget *buildAccessibilitySubpage();
    QWidget *buildPowerSubpage();
    QWidget *buildSoundOutputSubpage();
    void refreshWifiList();
    void refreshBluetoothList();
    void setNightLight(bool on);

    QStackedWidget *m_stack;
    QStackedWidget *m_gridPages;
    QWidget *m_wifiListBox = nullptr;
    QWidget *m_btListBox = nullptr;
    QPushButton *m_dot1 = nullptr;
    QPushButton *m_dot2 = nullptr;
};

class NotificationCalendarPopup : public QWidget
{
    Q_OBJECT
public:
    explicit NotificationCalendarPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void updateFocusLabel();

    QLabel *m_focusLabel;
    QPushButton *m_focusBtn;
    QTimer *m_focusTimer;
    int m_focusMinutes = 30;
    int m_focusSecondsLeft = 0;
    bool m_focusRunning = false;
};

class SearchPopup : public QWidget
{
    Q_OBJECT
public:
    explicit SearchPopup(QWidget *parent = nullptr);
    void focusInput();
    void setDarkTheme(bool dark);

signals:
    void openAppRequested(const QString &appId);

private:
    QLineEdit *m_input;
};

class KeyboardPopup : public QWidget
{
    Q_OBJECT
public:
    explicit KeyboardPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void layoutSelected(const QString &shortLabel, const QString &xkbCode);
    void openSettingsRequested();

private:
    void setActiveIndex(int idx);
    QList<QPushButton *> m_items;
    int m_active = 0;
};

class TrayOverflowPopup : public QWidget
{
    Q_OBJECT
public:
    explicit TrayOverflowPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void openAppRequested(const QString &appId);
};

class WidgetsPopup : public QWidget
{
    Q_OBJECT
public:
    explicit WidgetsPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void openSettingsRequested();
};
