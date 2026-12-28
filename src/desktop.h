#pragma once
#include <functional>
#include <QDateTime>
#include <QWidget>
#include <QHash>
#include <QMap>
#include <QPixmap>
#include <QList>
#include <QStringList>
#include <QPoint>
#include <QRect>
#include <QSet>
#include <QPointer>
#include <QElapsedTimer>
#include "x11tracker.h"
#include "winparity.h"
#include "newfile.h"
#include "powertoys.h"
#include "windowsnap.h"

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
class WaylandToplevels;
class LockScreen;
class SnapPreviewOverlay;
class SnapBarOverlay;
class SnapAssistOverlay;
class ExternalSnapFlyout;
class ToastStack;
class SnapDividerHandle;
class DesktopSwitchHud;
class TaskViewOverlay;
class WindowThumbCard;
struct SwitchItem;
class GestureEngine;
class QPropertyAnimation;
class ScreenShareBorderOverlay;
class DbusNotificationServer;
class GameBarOverlay;
class OsdPopup;
class MagnifierOverlay;
class VoiceTypingBar;
class OnScreenKeyboard;
class LiveCaptionsBar;
class SnippingToolApp;
class SnipOverlay;
class GlobalHotkeyManager;
class SniHost;
class SettingsDaemon;
class IdleWatcher;
class QToolButton;
class QLabel;
class QTimer;
class QScreen;

class PersonalSchedule;
class Desktop : public QWidget
{
    Q_OBJECT
public:
    explicit Desktop(QWidget *parent = nullptr);
    ~Desktop() override;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dragMoveEvent(QDragMoveEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    bool handleIconKey(QKeyEvent *e); // arrows, letters, F2, Delete and Ctrl+C on the icons
    void selectDesktopIcon(int index);
    // Free places of the icons (off: "Automatisch schikken")
    void loadIconPlaces();
    void saveIconPlaces() const;
    void startIconDrag(QToolButton *icon, const QPoint &hotSpot);
    void moveDraggedIcons(const QPoint &dropAt);
    // Copies or moves into a folder, then shows the desktop again
    void transferFiles(const QStringList &paths, const QString &dir, bool move);
    void pasteDesktopFiles();
    // Picture on the other screens
    void syncBackdrops();
    void showDesktopFileMenu(const QStringList &paths, const QPoint &at);
    void renameDesktopFile(const QString &path);
    void trashDesktopFiles(const QStringList &paths);
    void copyDesktopFiles(const QStringList &paths, bool cut = false);
    QStringList selectedDesktopPaths() const;
    void toggleStartMenu();
    void toggleSearchPopup();
    void toggleWidgets();
    void toggleChevronPopup();
    void toggleLangPopup();
    void toggleQuickSettings();
    void toggleCalendar();
    void showTaskView();
    void closeTaskView();
    QRect taskViewArea() const;
    void refreshTaskViewItems();
    void showSwitchCardMenu(const QString &key, const QPoint &globalPos);
    void updateLiveCapturePolicy();
    QList<SwitchItem> buildSwitchItems(const QStringList &keys, const QSize &thumbMax) const;
    QPixmap switchThumb(const QString &key, const QSize &thumbMax) const;
    void activateSwitchKey(const QString &key);
    // false: the built-in app refused to close (e.g. unsaved changes, Annuleren)
    bool closeSwitchKey(const QString &key);
    void buildAltTabOverlay();
    void switchVirtualDesktop(int desktopIndex);
    void rebuildVirtualDesktopBar();
    void setWallpaperForDesktop(int desktopIndex, const QString &imagePath);
    void moveWindowToDesktop(int winId, int targetDesktop);
    void toggleWindowOnAllDesktops(int winId);
    void mergeWindowAsTab(int winId);
    void openScreenCastPicker();
    void saveCurrentMonitorLayout();
    void restoreMonitorLayoutForCurrentTopology();
    void showAltTabOverlay();
    // Unified Alt+Tab switcher (built-in + external X11 windows, MRU order, commit on Alt release)
    void stepAltTab(int direction);
    void commitAltTab();
    void cancelAltTab();
    void updateAltTabSelection();
    QStringList buildSwitchList() const;
    void touchFocusHistory(const QString &key);
    void closeActiveWindow();
    bool desktopHasFocus() const;
    void promptDesktopName(const QString &title, const QString &initial,
                           const std::function<void(const QString &)> &done,
                           const QString &label = QStringLiteral("Naam:"));
    void newDesktopFolder();
    void newDesktopFile(const NewFile::Kind &kind);
    void newDesktopShortcut();
    void fillClassicDesktopMenu(class QMenu *menu);
    void showWinXMenu();
    void runWinXAction(const QString &action);
    void showShutdownDialog();
    void showSecurityScreen();
    void performPowerAction(const QString &action);
    void minimizeAllWindows();
    void restoreMinimizedAll();
    void minimizeOtherWindows();
    // The external window that has the keyboard, 0 when it is one of ours
    unsigned long activeExternalWindow() const;
    QRect screenWorkArea(QScreen *screen) const; // without the taskbar, global coordinates
    // Win+arrow and Win+Shift+Left/Right on the window that has the keyboard
    void snapActiveWindow(WindowSnap::Direction direction);
    void moveActiveWindowToScreen(int step);
    void addVirtualDesktop();
    void closeCurrentVirtualDesktop();
    void bringBuiltinWindowToFront(int id);
    void applyTaskbarStrut();
    void showAppPreview(const QString &appId, const QPoint &globalTopCenter);
    void hideAppPreview();
    void beginAeroPeek(int targetWinId);
    void endAeroPeek();
    void toggleShowDesktop();
    void hidePopups();
    void placeChildren();
    void rebuildDesktopIcons();
    // Columns from top to bottom over the whole work area; what does not fit is behind "Nog N items"
    void layoutDesktopIcons();
    void createTrayPopups();
    void openExplorerAt(const QString &path = QString());
    void openSettings();
    void openSettingsPage(const QString &page);
    void openNotepad();
    void openCalculator();
    void openTaskManager();
    void openArentoStore();
    void openPhotoViewer(const QString &path = QString());
    void openPaint();
    void openClock();
    void openStickyNotes();
    void openSoundRecorder();
    void openDiskManager();
    void openCamera();
    void openDriverManager();
    void openSecurityCenter();
    void openEventViewer();
    void openDeviceManager();
    void openAiAssistant();
    void openMediaPlayer(const QString &path = QString());
    void openAppWithFiles(const QString &appId, const QStringList &files);
    void openServicesManager();
    void openRdpClient();
    void openPhoneLink();
    void openFeedbackHub();
    void openTipsApp();
    void openWeatherApp();
    void openContactsApp();
    void openMapsApp();
    void openCrashReporter();
    void openMailApp();
    // false: the shell refuses the action (a capture in another mode is still running)
    bool runSystemAction(const QString &act);
    void openTerminal(const QString &dir = QString());
    void openSnippingTool(const QPixmap &initialSnip = QPixmap(), const QString &snipFile = QString());
    void openOobeWizard();
    QPointer<QWidget> m_setupWizard;
    void lockScreen();
    void openRunDialog();
    void openAboutDialog(); // winver
    void showClipboardHistory();
    void showEmojiPicker();
    void openColorPicker();
    void toggleAlwaysOnTop();
    // false: a capture in the other mode is running, so this request gets no knipsel
    bool takeScreenshot();
    bool takeFullScreenshot();
    // Win+PrtScn: the whole screen to Schermafbeeldingen and the clipboard
    void saveScreenshot();
    // Alt+PrtScn: the active window to the clipboard
    void copyActiveWindowScreenshot();
    // Path of the PNG in Schermafbeeldingen, empty when saving failed
    static QString saveSnip(const QPixmap &snip, const QString &folder = QString()); // default: Schermafbeeldingen
    // Win+P
    void showProjectMenu();
    // Win+Space
    void nextKeyboardLayout();
    void connectWirelessDisplay();
    void restartGraphics();
    // Win+Ctrl+Enter
    void toggleScreenReader();
    // Win+Shift+T: select a region and put the text in it on the clipboard
    void extractTextFromScreen();
    // Copies, saves and opens a captured knipsel in the Knipprogramma
    void deliverSnip(const QPixmap &snip);
    // Ends a capture started by takeScreenshot()/takeFullScreenshot(): the requesting
    // Knipprogramma (in the shell or in its own process) shows itself again; an error is reported
    void finishSnipFlow(bool captured, const QString &error = QString());
    // A requester gave up waiting: closes the selection and ignores the running capture
    void cancelSnipFlow();
    void showToast(const QString &title, const QString &message);
    // dbusId 0: a message of Arento itself, without buttons
    void showNotificationToast(const QString &title, const QString &message, uint dbusId);
    void activateNotification(uint dbusId, const QString &appName);
    QList<QToolButton *> selectedDesktopIcons() const;
    void launchPinnedApp(const QString &appId);
    void openWindow(const QString &appId, const QString &title, QWidget *content, const QSize &initialSize);
    void activateWindow(int id);
    QRect taskbarIconRect(const QString &appId) const;
    void minimizeWindow(int id);
    // false: the app refused to close and the window stays
    bool closeWindow(int id);
    void forgetVirtualDesktopState(int winId);
    void onTaskbarWindowClicked(int id);
    void raiseOverlays();
    void applyGlobalTheme(bool dark);
    void syncExternalThemes(bool dark);
    void animatePopupShow(QWidget *popup);
    void onWindowSnapped(int id, int zoneInt);
    void onExternalWindowSnapped(unsigned long xid, int zoneInt);
    void pollExternalMaximizeHover();
    void applySnapSplitRatio(double ratio);
    // Shows the handle that fits m_snapPair: a child of the desktop for two Arento windows,
    // a floating one when an external window is part of the pair
    void attachSnapDivider(const QRect &workArea);
    void detachSnapDivider();
    void updateFloatingSnapDivider();
    void onWindowDragMoved(int id, const QPoint &desktopPos);
    void onWindowDragFinished(int id, const QPoint &desktopPos, bool *handled);
    void onAeroShake(int id);
    void setBackgroundColor(const QString &hexColor);
    void setWallpaper(const QString &imagePath);
    void syncMonitorTaskbars();
    void applyMultiMonitorSettings(bool showOnAll, bool onlyThisScreen);
    void applyMicaMode(int mode);
    void applySettingFromApp(const QString &key, const QStringList &values);
    void connectSecondaryTaskbarSignals(Taskbar *tb);

    Taskbar *m_taskbar;
    QMap<QScreen *, Taskbar *> m_secondaryTaskbars;
    bool m_showTaskbarAllMonitors = true;
    bool m_taskbarOnlyThisScreen = false;
    int m_micaMode = 0;
    StartMenu *m_startMenu;
    SearchPopup *m_searchPopup = nullptr;
    WidgetsPopup *m_widgetsPanel = nullptr;
    TrayOverflowPopup *m_chevronPopup = nullptr;
    KeyboardPopup *m_langPopup = nullptr;
    QuickSettingsPopup *m_quickSettings = nullptr;
    NotificationCalendarPopup *m_calendarPopup = nullptr;
    X11WindowTracker *m_x11 = nullptr;
    WaylandToplevels *m_wayWindows = nullptr; // windows of other apps in the Wayland session
    QWidget *m_iconArea;
    QList<QToolButton *> m_desktopIcons;
    QToolButton *m_moreDesktopIcons = nullptr;
    QMap<QString, QPointF> m_iconPlaces; // icon key -> place in cells
    WinParity::IconGrid m_iconGrid;
    QString m_draggedIcon; // key of the icon under the pointer during a drag
    QPoint m_dragHotSpot;
    QMap<QScreen *, QWidget *> m_backdrops;
    int m_desktopItemCount = 0; // also the items without a button of their own
    struct ExternalSnap {
        WinWindow::SnapZone zone = WinWindow::SnapNone;
        bool maximized = false;
        QRect rect;          // where the last shortcut put it
        QRect normal;        // free position to go back to
        QElapsedTimer since; // the tracker needs up to half a second to see the new position
    };
    // State of an external window: just after a shortcut what that did, else read from its position
    ExternalSnap externalSnap(unsigned long xid) const;
    ExternalSnap externalSnapAt(unsigned long xid, const QRect &frame) const;
    void snapExternalTo(unsigned long xid, ExternalSnap state, const QRect &area, WinWindow::SnapZone zone);
    // A program's window that is moved with the mouse, from pressing the button to letting go
    struct ExternalDrag {
        bool buttonDown = false;
        QList<ExternalWindow> before; // where the windows were when the button went down
        unsigned long xid = 0;        // 0 until one of them turns out to move along
        ExternalSnap state;
    } m_extDrag;
    QTimer *m_extDragTimer = nullptr;
    void followExternalDrag();
    void toggleSnapPicker();
    void syncWindowManagerDesktops();
    QPixmap desktopPreview(int index);
    QHash<unsigned long, ExternalSnap> m_extSnaps;
    QMap<int, WinWindow *> m_windows;
    QMap<int, QString> m_windowAppIds;
    QMap<int, int> m_windowDesktop;
    QSet<int> m_stickyAllDesktops;
    QMap<int, QString> m_desktopWallpapers;
    QMap<int, QPoint> m_swipeOriginPos;
    QMap<int, QPointer<QPropertyAnimation>> m_vdeskAnims;
    QMap<int, QPoint> m_vdeskTargetPos;
    QSet<int> m_vdeskMinimized;
    bool m_showDesktopActive = false;
    QSet<int> m_showDesktopHidden;
    bool m_switchingDesktopWallpaper = false;
    int m_currentDesktop = 0;
    int m_desktopCount = 1;
    QString m_lastTopologySig;
    GestureEngine *m_gestures = nullptr;
    ScreenShareBorderOverlay *m_shareOverlay = nullptr;
    QWidget *m_vdeskBar = nullptr;
    QWidget *m_altTabOverlay = nullptr;
    int m_altTabIdx = 0;
    QStringList m_altTabKeys;               // "i:<winId>" or "x:<xid>"
    QList<WindowThumbCard *> m_altTabCards;
    int m_altTabTicks = 0;
    TaskViewOverlay *m_taskView = nullptr;
    QSet<QString> m_pendingCloseKeys;  // closed from Task View, hidden until confirmed
    bool m_closingFromSwitcher = false;
    class QScrollArea *m_altTabScroll = nullptr;
    class ShutdownDialog *m_shutdownDialog = nullptr;
    class SecurityScreen *m_securityScreen = nullptr;
    QList<int> m_winMInternal;              // Win+M: what to bring back on Win+Shift+M
    QList<unsigned long> m_winMExternal;
    QTimer *m_altTabPoll = nullptr;
    QStringList m_focusHistory;             // MRU, most recent first
    QString m_lastStrutKey;
    QWidget *m_previewPopup = nullptr;
    QTimer *m_previewHideTimer = nullptr;
    QTimer *m_previewLiveTimer = nullptr;
    bool m_aeroPeekActive = false;
    LockScreen *m_lockScreen = nullptr;
    IdleWatcher *m_idle = nullptr;
    SnapPreviewOverlay *m_snapPreview = nullptr;
    SnapBarOverlay *m_snapBar = nullptr;
    SnapBarOverlay *m_snapPicker = nullptr;      // Win+Z
    unsigned long m_snapPickerXid = 0;
    unsigned long m_beforeTaskbarXid = 0; // gets the keyboard back after Win+B or Win+T
    SnapPreviewOverlay *m_extSnapPreview = nullptr; // above the windows of programs
    SnapAssistOverlay *m_snapAssist = nullptr;
    ExternalSnapFlyout *m_extSnapFlyout = nullptr;
    SnapDividerHandle *m_snapDivider = nullptr;
    SnapDividerHandle *m_floatingSnapDivider = nullptr; // X11 only, above external app windows
    QTimer *m_extHoverTimer = nullptr;
    unsigned long m_extHoverCandidateXid = 0;
    int m_extHoverTicks = 0;
    struct ActiveSnapPair {
        int leftWinId = -1;
        int rightWinId = -1;
        unsigned long leftExtXid = 0;
        unsigned long rightExtXid = 0;
        double ratio = 0.5;
    } m_snapPair;
    DesktopSwitchHud *m_desktopHud = nullptr;
    DbusNotificationServer *m_dbusNotify = nullptr;
    GameBarOverlay *m_gameBar = nullptr;
    OsdPopup *m_osd = nullptr;
    MagnifierOverlay *m_magnifier = nullptr;
    VoiceTypingBar *m_voiceTyping = nullptr;
    // Snap Assist goes on until every place of the layout has a window
    void startSnapAssist(WinWindow::SnapZone zone, int winId, unsigned long xid);
    void offerNextSnapZone();
    QList<WinWindow::SnapZone> m_assistZones;
    unsigned long m_assistOwnerXid = 0;
    QSet<int> m_assistUsed;
    QSet<unsigned long> m_assistUsedExt;
    void peekDesktop(); // Win + comma, as long as the Windows key is down
    OnScreenKeyboard *m_osk = nullptr;
    LiveCaptionsBar *m_captions = nullptr;
    GlobalHotkeyManager *m_globalHotkeys = nullptr;
    SniHost *m_sniHost = nullptr;
    SettingsDaemon *m_settingsDaemon = nullptr;
    int m_osdVol = 75;
    int m_osdBright = 80;
    QMap<int, int> m_snapGroups; // winId -> partnerWinId
    QMap<unsigned long, unsigned long> m_extSnapGroups; // external X11 xid -> partnerXid
    unsigned long m_lastSnappedExtXid = 0;
    QList<int> m_aeroShakenIds;
    int m_nextWindowId = 1;
    int m_activeWindowId = -1;
    bool m_dark = false;
    bool m_syncingTheme = false;
    QString m_bgColor = "#0b5cad";
    QPixmap m_wallpaper;
    QString m_wallpaperFit;
    PersonalSchedule *m_schedule = nullptr;
    QString m_typedName; // letters typed to find an icon
    QElapsedTimer m_typedAt;
    QPixmap m_defaultWallpaper;

    // Rubber-band desktop selection
    bool m_selecting = false;
    QPoint m_selOrigin;
    QRect m_selRect;

    // Clipboard history v2 (text + images + pinning) & Always-on-Top windows
    QList<ClipboardEntry> m_clipHistory;
    qint64 m_clipClearedAt = QDateTime::currentMSecsSinceEpoch();
    void trimClipboardHistory();
    void applyClipboardClear();
    QSet<int> m_pinnedOnTop;
    ToastStack *m_toasts = nullptr;
    // Knipprogramma windows in the shell that are hidden while their capture runs
    QList<QPointer<SnippingToolApp>> m_snipRequesters;
    // One capture at a time: a request in the same mode joins it and one in the other mode
    // (region / full screen) is refused; m_snipFlowId tells a
    // cancelled capture's late callbacks apart from the next one
    bool m_snipFlowActive = false;
    bool m_snipFlowFull = false;
    bool m_snipForText = false; // the running region capture is for extractTextFromScreen()
    quint64 m_snipFlowId = 0;
    // A colour picker / screencast picker request is waiting for its screen capture
    bool m_colorCapturePending = false;
    bool m_screenCastPending = false;
    QPointer<SnipOverlay> m_snipOverlay;
    // A screen (default: the primary one) as a pixmap, empty with an error text when that is not possible
    void captureScreen(const std::function<void(const QPixmap &, const QString &)> &done, QScreen *screen = nullptr);
};
