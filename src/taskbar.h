#pragma once
#include <QWidget>
#include <QColor>
#include <QHash>
#include <QMap>
#include <QList>
#include <QPointer>
#include "appindex.h"
#include "x11tracker.h"
#include "snihost.h"

class QPushButton;
class QLabel;
class QTimer;
class QHBoxLayout;
class TaskbarAppButton;
class QDateTime;
class QMenu;

// Icon the taskbar shows for an app window (built-in app id, else WM_CLASS lookup).
QIcon taskbarIconForWindow(const QString &mappedAppId, const QString &wmClass, const QString &title);

class Taskbar : public QWidget
{
    Q_OBJECT
public:
    enum class MultiMonitorMode {
        AllScreens = 0,
        OnlyThisScreen = 1
    };

    enum class ProgressState {
        Normal = 0, // Green
        Paused = 1, // Yellow / Amber
        Error  = 2  // Red
    };

    explicit Taskbar(QWidget *parent = nullptr);

    void addWindow(int id, const QString &appId, const QString &title);
    void removeWindow(int id);
    void setActiveWindow(int id);
    void updateWindowTitle(int id, const QString &title);
    void updateWindowGeometry(int id, const QRect &globalRect);
    void setExternalWindows(const QList<ExternalWindow> &windows, unsigned long activeXid);
    void setScreenGeometry(const QRect &screenRect);
    void setMultiMonitorMode(MultiMonitorMode mode);
    MultiMonitorMode multiMonitorMode() const { return m_multiMonitorMode; }
    void setSecondaryMonitor(bool secondary);
    bool isSecondaryMonitor() const { return m_secondaryMonitor; }
    static QList<ExternalWindow> filterWindowsForScreen(const QList<ExternalWindow> &all,
                                                        const QRect &screenRect,
                                                        bool onlyThisScreen);
    void refreshBatteryIcon();
    // Win+B and Win+T: walk through the taskbar with the arrow keys
    void focusTray();
    void focusNextApp();
    void setLanguageLabel(const QString &label);
    void setDarkTheme(bool dark);
    void setCentered(bool centered);
    void setItemsVisible(bool showSearch, bool showTaskView, bool showWidgets);
    void setNotificationCount(int count);
    void setAppProgress(const QString &appId, int percent, ProgressState state = ProgressState::Normal);
    void setAppBadgeCount(const QString &appId, int count, const QColor &badgeColor = QColor("#dc2626"));
    void setCombineMode(int mode); // 0 = Always combine (icons), 1 = Never combine (wide title pills)
    int combineMode() const { return m_combineMode; }
    // Combine mode 2: labels as long as every button fits next to the others
    static bool labelsFit(int buttonCount, int availableWidth) { return buttonCount * kLabelButtonWidth <= availableWidth; }
    // Windows of one app share a button: first window of every group -> all its windows
    static QList<QList<unsigned long>> groupWindows(const QList<ExternalWindow> &windows, bool combine);
    static constexpr int kLabelButtonWidth = 161;
    bool reorderPinnedApp(const QString &fromAppId, const QString &toAppId);
    QStringList pinnedOrder() const { return m_pinnedOrder; }
    // Saved pins, in taskbar order: built-in app ids and installed apps (AppIndex::pinIdForApp)
    static QStringList pinnedApps();
    void setAppPinned(const QString &appId, bool pinned);
    // Shows the saved pins (another taskbar changed them)
    void reloadPinnedApps();
    void setExternalTrayItems(const QList<SniTrayItem> &items);
    void setTrayItemOverflow(const QString &service, bool inOverflow);
    bool isTrayItemOverflow(const QString &service) const;
    // Tray items hidden behind the ^ chevron
    QList<SniTrayItem> overflowTrayItems() const;
    // Re-reads taskbar/showBadges and taskbar/showDesktopCorner
    void applyBehaviourSettings();
    void setMicCallActive(bool active, const QString &appName = QString());
    bool isMicMuted() const { return m_micMuted; }
    void toggleMicMute();
    void setShowSeconds(bool show);
    void setCompactMode(bool compact);
    void setAutoHide(bool autoHide);
    bool showSeconds() const { return m_showSeconds; }
    bool compactMode() const { return m_compact; }
    bool autoHide() const { return m_autoHide; }
    QRect iconRectForApp(const QString &appId) const;
    QRect startButtonGlobalRect() const;
    // Win+1..9: click the n-th app button (pinned or running), left to right. False if there is none.
    bool activateAppButton(int index);
    int appButtonCount() const;
    // True when a taskbar button (pinned or dynamic) exists for this built-in app id
    bool hasButtonForApp(const QString &appId) const;
    // Right edge of the app row stays left of the tray (layout check, used by tests)
    bool appRowClearOfTray() const;
    static QString clockText(const QDateTime &now, bool showSeconds, bool showDate = true);
    // Neutral Windows 11 taskbar surface colour (light #eeeeee / dark #1c1c1c)
    static QColor surfaceColor(bool dark);

signals:
    void keyboardLeft(); // Esc after Win+B or Win+T
    void widgetsClicked();
    void startClicked();
    void startContextMenuRequested(); // right-click Start = Win+X menu
    void searchClicked();
    void taskViewClicked();
    void pinnedAppClicked(const QString &appId);
    void pinnedAppsChanged();
    void chevronClicked();
    void langClicked();
    void quickSettingsClicked();
    void clockClicked();
    void showDesktopClicked();
    void windowClicked(int id);
    void closeWindowRequested(int id);
    void externalWindowClicked(unsigned long xid);
    void closeExternalWindowRequested(unsigned long xid);
    void endExternalTaskRequested(unsigned long xid);
    void appHovered(const QString &appId, const QPoint &globalTopCenter);
    void appHoverLeft();
    void jumpActionRequested(const QString &appId, const QString &actionKey);
    void fileDroppedOnApp(const QString &appId, const QString &filePath);
    void dragHoverRaiseRequested(const QString &appId);
    void launchNewInstanceRequested(const QString &appId, bool asAdmin);
    void volumeWheelDelta(int deltaPercent);
    void privacyRevoked(const QString &resource, const QString &appName);
    void sniItemActivated(const QString &service, const QString &path, int x, int y);
    void sniItemContextMenu(const QString &service, const QString &path, int x, int y);
    void taskManagerRequested();
    void taskbarSettingsRequested();
    void layoutHeightChanged();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;

private slots:
    void onUnityLauncherUpdate(const QString &appUri, const QVariantMap &props);

private:
    void updateClock();
    void updateBatteryTooltip();
    void fetchLiveWeather();
    void layoutItems();
    void refreshAppIndicators();
    void updateLabels(); // recomputes m_showLabels and applies it to all buttons
    void showOverflowMenu();
    void showPrivacyFlyout(const QString &resource, const QString &appName, QWidget *anchor);
    void rebuildSniTray();
    void ensureInternalAppButton(const QString &appId, const QString &title);
    int pickWindowForApp(const QString &appId) const;
    TaskbarAppButton *createPinnedButton(const QString &appId);
    TaskbarAppButton *createWindowButton(const ExternalWindow &window);
    // Pinned (or built-in) app this window belongs to, else empty
    QString pinIdForWindow(const ExternalWindow &window) const;
    // Adds "Aan taakbalk vastmaken" / "Losmaken van taakbalk" and shows the menu
    void execAppMenu(QMenu &menu, const QPoint &globalPos, const QString &appId, bool endsWithClose);

    // Left: Widgets / Weather pill
    QPushButton *m_widgetsBtn;
    QLabel *m_weatherText = nullptr;

    // Center: Start, Search, Task View, Pinned/Running App Icons, Overflow (...)
    QWidget *m_centerBox;
    QHBoxLayout *m_centerLayout;
    QPushButton *m_start;
    QPushButton *m_search;
    QPushButton *m_taskView;
    QPushButton *m_overflowBtn = nullptr;
    QMap<QString, TaskbarAppButton *> m_pinnedButtons;
    QStringList m_pinnedOrder;
    QHash<QString, DesktopAppEntry> m_pinnedEntries; // pinned installed apps
    QList<TaskbarAppButton *> m_overflowedButtons;

    // Right: Chevron, Language, Unified Quick Settings pill, Unified Clock+Bell pill, Show Desktop sliver
    QWidget *m_trayBox;
    QWidget *m_sniBox = nullptr;
    QPushButton *m_micMuteBtn = nullptr;
    QPushButton *m_micDot = nullptr;
    QPushButton *m_camDot = nullptr;
    QPushButton *m_locDot = nullptr;
    QString m_activeMicApp;
    QString m_activeCamApp;
    QString m_activeLocApp;
    bool m_micMuted = false;
    QList<SniTrayItem> m_allSniItems;
    QStringList m_overflowSniServices;
    int m_combineMode = 0; // 0: always combine, 1: never, 2: when the taskbar is full
    bool m_showLabels = false;
    QPushButton *m_chevronBtn;
    QPushButton *m_langBtn;
    QPushButton *m_qsPill;
    QLabel *m_netIcon = nullptr;
    QLabel *m_volIcon = nullptr;
    QLabel *m_batIcon = nullptr;
    void focusRow(const QList<QPushButton *> &row, int index);
    QList<QPointer<QPushButton>> m_keyRow;
    int m_batLevel = -1; // -1: no battery
    bool m_batCharging = false;
    QPushButton *m_clockPill;
    QLabel *m_batPercent = nullptr;
    QLabel *m_clockLabel;
    QLabel *m_bellIcon = nullptr;
    QLabel *m_notifBadge = nullptr;
    QPushButton *m_showDesktopBtn;
    QTimer *m_timer;

    // Track open internal & external windows
    QMap<int, QString> m_windowAppId;
    QMap<int, QRect> m_windowRects;
    QMap<int, QString> m_windowTitles;
    QMap<QString, TaskbarAppButton *> m_internalAppButtons; // built-in apps that are open but not pinned
    QStringList m_internalAppOrder;
    int m_activeId = -1;
    QList<ExternalWindow> m_allExternalWindows;
    QList<ExternalWindow> m_externalWindows;
    unsigned long m_activeExternalXid = 0;
    QMap<unsigned long, TaskbarAppButton *> m_dynamicExtButtons;     // by the first window of the group
    QMap<unsigned long, QList<unsigned long>> m_extGroups;           // same keys: all windows of the group
    QRect m_screenRect;
    MultiMonitorMode m_multiMonitorMode = MultiMonitorMode::AllScreens;
    bool m_secondaryMonitor = false;
    bool m_centered = true;
    bool m_dark = false;
    bool m_showSeconds = false;
    bool m_compact = false;
    bool m_autoHide = false;
    bool m_hovered = false;
};
