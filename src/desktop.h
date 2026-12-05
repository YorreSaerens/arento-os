#pragma once
#include <QWidget>
#include <QMap>
#include <QPixmap>
#include <QList>

class Taskbar;
class StartMenu;
class WinWindow;
class QuickSettingsPopup;
class NotificationCalendarPopup;
class SearchPopup;
class KeyboardPopup;
class TrayOverflowPopup;
class WidgetsPopup;
class X11WindowTracker;
class QToolButton;

class Desktop : public QWidget
{
    Q_OBJECT
public:
    explicit Desktop(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void toggleStartMenu();
    void toggleSearchPopup();
    void toggleWidgets();
    void toggleChevronPopup();
    void toggleLangPopup();
    void toggleQuickSettings();
    void toggleCalendar();
    void showTaskView();
    void toggleShowDesktop();
    void hidePopups();
    void placeChildren();
    void createDesktopIcons();
    void createTrayPopups();
    void openExplorerAt(const QString &path = QString());
    void openSettings();
    void openNotepad();
    void openCalculator();
    void openTaskManager();
    void launchPinnedApp(const QString &appId);
    void openWindow(const QString &appId, const QString &title, QWidget *content, const QSize &initialSize);
    void activateWindow(int id);
    void minimizeWindow(int id);
    void closeWindow(int id);
    void onTaskbarWindowClicked(int id);
    void raiseOverlays();
    void setBackgroundColor(const QString &hexColor);
    void setWallpaper(const QString &imagePath);

    Taskbar *m_taskbar;
    StartMenu *m_startMenu;
    SearchPopup *m_searchPopup = nullptr;
    WidgetsPopup *m_widgetsPanel = nullptr;
    TrayOverflowPopup *m_chevronPopup = nullptr;
    KeyboardPopup *m_langPopup = nullptr;
    QuickSettingsPopup *m_quickSettings = nullptr;
    NotificationCalendarPopup *m_calendarPopup = nullptr;
    X11WindowTracker *m_x11 = nullptr;
    QWidget *m_iconArea;
    QList<QToolButton *> m_desktopIcons;
    QMap<int, WinWindow *> m_windows;
    int m_nextWindowId = 1;
    int m_activeWindowId = -1;
    QString m_bgColor = "#0b5cad";
    QPixmap m_wallpaper;
};
