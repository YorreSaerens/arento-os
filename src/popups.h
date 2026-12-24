#pragma once
#include "snihost.h"
#include "sysbackends.h"
#include <QWidget>
#include <QIcon>
#include <QPair>
#include <QHash>
#include <functional>

class QStackedWidget;
class QLabel;
class QTimer;
class QLineEdit;
class QPushButton;
class QSlider;

// ----------------------------------------------------------------------------
// PopupHost: shell popups as real top-level X11 windows.
//
// Root cause of the "invisible popups" bug: the Desktop is a fullscreen
// _NET_WM_WINDOW_TYPE_DESKTOP window (StaysOnBottom). Dialogs/menus that had
// the Desktop as Qt parent became WM_TRANSIENT_FOR the desktop window and were
// modal (exec()). Openbox raises the *parent* of a modal transient instead of
// the dialog itself, so the dialog stayed at the very bottom of the stack,
// underneath the fullscreen desktop window (mapped, listed by Openbox, but never
// visible). Child-widget popups were drawn inside the desktop window, so they
// were always below every external app window.
//
// makeFloating() detaches the widget from the Desktop (no transient-for the
// desktop window), turns it into a frameless, always-on-top utility window and
// optionally auto-hides it when it loses activation or Escape is pressed.
// ----------------------------------------------------------------------------
namespace PopupHost {
struct Options {
    bool translucent = true;   // WA_TranslucentBackground (rounded Acrylic popups)
    bool autoHide = true;      // hide on WindowDeactivate / Escape
    bool keyboard = true;      // false for passive overlays: never takes keyboard focus
};
void makeFloating(QWidget *w, QObject *owner, const Options &opts);
void makeFloating(QWidget *w, QObject *owner);
// show + raise + activate (top-level aware)
void present(QWidget *w);
// Global position of the desktop's (0,0) for a floating widget; (0,0) for child widgets.
QPoint desktopOrigin(const QWidget *w);
// Wayland: move()/resize do not reposition a layer surface, so push the position as margins.
void syncPlacement(QWidget *w);
// true (once) when w was auto-hidden by deactivation in the last ~350 ms; used by
// toggle buttons so a click on the opener does not immediately re-open the popup.
bool consumeRecentAutoHide(QWidget *w);
}

// ----------------------------------------------------------------------------
// SystemVolume: real default-sink volume via pactl, wpctl as fallback.
// ----------------------------------------------------------------------------
namespace SystemVolume {
enum class Tool { None, Pactl, Wpctl };
Tool availableTool();
// Parses "pactl get-sink-volume" or "wpctl get-volume" output; returns -1 when unknown.
int parseVolumeOutput(const QString &out);
// Async query; callback gets percent (0..150) or -1 when unavailable.
void query(QObject *context, std::function<void(int percent)> onDone);
void set(int percent);
// Binds a slider to the real volume: disables it with a tooltip when no tool exists.
void bindSlider(QSlider *slider);
}

class QuickSettingsPopup : public QWidget
{
    Q_OBJECT
public:
    explicit QuickSettingsPopup(QWidget *parent = nullptr);
    void resetToMain();
    // Win+P: straight to "Projecteren"
    void showProjectPage();
    void setDarkTheme(bool dark);
    QStringList visibleTileIds() const;
    void setTileHidden(const QString &id, bool hidden);
    bool moveTile(const QString &id, int delta);
    // Magnifier and live captions are owned by the desktop; it reports their state here
    void setOverlayState(bool magnifierOpen, bool captionsOpen);
    bool tileActive(const QString &id) const { return m_tileActive.value(id, false); }

signals:
    void openSettingsRequested();
    void liveCaptionsToggled(bool on);
    void magnifierToggled(bool on);
    void screenShareRequested();

protected:
    void paintEvent(QPaintEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *buildMainPage();
    QWidget *buildWifiSubpage();
    QWidget *buildBluetoothSubpage();
    QWidget *buildAccessibilitySubpage();
    QWidget *buildPowerSubpage();
    QWidget *buildSoundOutputSubpage();
    QWidget *buildVpnSubpage();
    QWidget *buildTileEditorSubpage();
    QWidget *buildProjectSubpage();
    void refreshProjectList();
    // Updates a tile (now and after rebuilds) without running its action
    void setTileState(const QString &id, bool active);
    // Reads the real radio / hotspot / energy saver state into tiles and subpage switches
    void syncSystemState();
    void syncSubpageSwitches();
    void toggleHotspot(bool on);
    void rebuildScrollableTiles();
    void refreshWifiList();
    void refreshBluetoothList();
    void refreshVpnList();
    void refreshSoundMixer();
    void refreshMediaControls();
    void showMediaInfo(const QString &title, const QString &artist);
    void fillBluetoothList(const QList<SysBackends::BluetoothDevice> &devs);
    void fillVpnList(const QString &nmcliOutput);
    void fillSinkList(QWidget *box, const QString &pactlOutput);
    void fillStreamList(QWidget *box, const QString &pactlOutput);
    void setNightLight(bool on);
    // Windows 11 tile pages: 3x2 tiles per page, page dots on the right
    void showTilePage(int index);
    // Tile page that contains widget (a tile or its ">" part), or -1
    int tilePageOf(const QWidget *widget) const;
    // Keyboard focus to the page dot of index (focusDot) or the first tile on that page
    void focusTilePage(int index, bool focusDot);
    void refreshBattery();
    // Main page height follows the media card; subpages may need more room
    void fitHeightToPage();

    QStackedWidget *m_stack;
    QStackedWidget *m_gridPages;
    QWidget *m_pageDotsBox = nullptr;
    QPushButton *m_batteryBtn = nullptr;
    QHash<QString, bool> m_tileActive; // toggle state per tile id, survives rebuilds
    QHash<QString, std::function<void(bool)>> m_tileApply; // repaints the current tile widget
    QHash<QString, QPushButton *> m_switches; // subpage toggle switches by id
    QWidget *m_projectListBox = nullptr;
    bool m_magnifierOpen = false;
    QStringList m_tileOrder;
    QStringList m_hiddenTiles;
    QWidget *m_wifiListBox = nullptr;
    QWidget *m_btListBox = nullptr;
    QWidget *m_vpnListBox = nullptr;
    QWidget *m_soundMixerBox = nullptr;
    QWidget *m_mediaCard = nullptr;
    QLabel *m_mediaTitle = nullptr;
    QLabel *m_mediaSub = nullptr;
    QString m_activeMediaService;
    int m_vpnGeneration = 0;
    QHash<QString, int> m_actionGen; // per tile, bumped by a click: older state queries are dropped
    int m_projectGen = 0; // only the latest screen query fills the projection list
    int m_mediaGeneration = 0; // drops D-Bus replies of a superseded refresh
    bool m_dark = false;
    // True while the tile pages are rebuilt: focus events from dying tiles are ignored
    bool m_rebuildingTiles = false;
};

class NotificationCalendarPopup : public QWidget
{
    Q_OBJECT
public:
    explicit NotificationCalendarPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    using NotificationButtons = QList<QPair<QString, QString>>; // action key, label
    void addNotification(const QString &appName, const QString &title, const QString &body, uint dbusId = 0,
                         const NotificationButtons &buttons = {}, const QIcon &icon = QIcon());
    // Takes a notification out of the list; the app or the user already closed it
    void removeNotification(uint dbusId);
    int unreadCount() const { return m_notifCount; }
    void addCalendarEvent(const QString &timeStr, const QString &title);
    QStringList todayEvents() const;
    static QString formatWorldClocks();

    // Windows 11 flyout height; shrinks to fit the work area above the taskbar.
    static constexpr int kNaturalHeight = 560;
    static constexpr int kFullCalendarMinHeight = 540; // below this the month view folds away
    void fitToHeight(int maxHeight);
    void setCalendarCollapsed(bool collapsed);
    bool calendarCollapsed() const;
    QWidget *notificationsCard() const { return m_notifCard; }

signals:
    void unreadCountChanged(int count);
    void notificationDismissed(uint dbusId);
    void notificationActivated(uint dbusId, const QString &appName);
    void notificationActionInvoked(uint dbusId, const QString &actionKey);
    void allNotificationsCleared();

private:
    void updateFocusLabel();
    void updateFocusButton();
    void rebuildNotifEmptyState();
    QWidget *notificationGroup(const QString &appName, const QIcon &icon);
    void dropNotificationItem(QWidget *item);
    void refreshAgendaAndClocks();
    static QString calCardStyle(bool dark);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QWidget *m_notifListBox = nullptr;
    QLabel *m_notifEmptyLbl = nullptr;
    QPushButton *m_clearAllBtn = nullptr;
    QPushButton *m_dndBtn = nullptr;
    int m_notifCount = 0;

    QWidget *m_calCard = nullptr;
    QWidget *m_notifCard = nullptr;
    QPushButton *m_calCollapseBtn = nullptr;
    bool m_calAutoCollapsed = false;
    bool m_darkTheme = false;
    class FluentCalendar *m_calendar = nullptr;
    QLabel *m_agendaListLbl = nullptr;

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
    void openPathRequested(const QString &path);
    void systemActionRequested(const QString &actionId);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void updateResults(const QString &query);

    QLineEdit *m_input;
    QWidget *m_instantCard = nullptr;
    QLabel *m_instantTitle = nullptr;
    QLabel *m_instantValue = nullptr;
    QPushButton *m_instantCopy = nullptr;
    QString m_lastAnswer;
    QWidget *m_fileResultsBox = nullptr;
    QWidget *m_previewPane = nullptr;
    QLabel *m_prevTitle = nullptr;
    QLabel *m_prevMeta = nullptr;
    QPushButton *m_prevOpenBtn = nullptr;
    QPushButton *m_prevLocBtn = nullptr;
    QString m_prevPath;
    QPushButton *m_webBtn = nullptr;
    QList<QPushButton *> m_appBtns;
    QHash<QString, bool> m_radioOn;
    bool m_dark = false;
};

class KeyboardPopup : public QWidget
{
    Q_OBJECT
public:
    explicit KeyboardPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    // Win+Space: switches to the next layout and returns its name (empty when that failed)
    QString activateNext();

signals:
    void layoutSelected(const QString &shortLabel, const QString &xkbCode);
    void openSettingsRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void setActiveIndex(int idx);
    void syncActiveLayout();
    QList<QPushButton *> m_items;
    int m_active = 0;
};

class TrayOverflowPopup : public QWidget
{
    Q_OBJECT
public:
    explicit TrayOverflowPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    // The tray icons hidden from the taskbar
    void setItems(const QList<SniTrayItem> &items);

protected:
    void paintEvent(QPaintEvent *e) override;

signals:
    void itemActivated(const QString &service, const QString &objectPath, int x, int y);
    void itemContextMenuRequested(const QString &service, const QString &objectPath, int x, int y);
    void itemRestoreRequested(const QString &service);
};

class WidgetsPopup : public QWidget
{
    Q_OBJECT
public:
    enum class WidgetSize { Small = 0, Medium = 1, Large = 2 };

    explicit WidgetsPopup(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    // Customizable board API (add/remove/reorder, S/M/L size, RSS feed)
    QStringList activeWidgetIds() const { return m_widgetOrder; }
    // Saved order without widgets that no longer exist; "stocks" lives on as "media"
    static QStringList knownWidgets(const QStringList &saved);
    void setWidgetEnabled(const QString &id, bool enabled);
    void setWidgetSize(const QString &id, WidgetSize sz);
    WidgetSize widgetSize(const QString &id) const;
    bool moveWidget(const QString &id, int delta);
    void setRssFeedUrl(const QString &url);
    QString rssFeedUrl() const { return m_rssUrl; }

signals:
    void openSettingsRequested();

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void refreshSystemStats();
    void fetchWeather();
    void applyWeatherLabels();
    QString cpuSparkline() const;
    void rebuildBoard();
    QWidget *buildWidgetCard(const QString &id, QWidget *parent);

    QWidget *m_boardGridHost = nullptr;
    QStringList m_widgetOrder;
    QMap<QString, int> m_widgetSizes;
    QString m_rssUrl;
    QLabel *m_cpuLbl = nullptr;
    QLabel *m_ramLbl = nullptr;
    QLabel *m_graphLbl = nullptr;
    QLabel *m_weatherNowLbl = nullptr;
    QLabel *m_weatherFcLbl = nullptr;
    QString m_weatherNow;
    QString m_weatherFc;
    QList<int> m_cpuHistory;
    qint64 m_prevIdle = 0;
    qint64 m_prevTotal = 0;
    int m_pomoSeconds = 25 * 60;
    bool m_pomoRunning = false;
    QTimer *m_pomoTimer = nullptr;
    QLabel *m_pomoLbl = nullptr;
    bool m_dark = false;
};
