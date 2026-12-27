#include "desktop.h"
#include "apptools.h"
#include "waylandtoplevels.h"
#include "uxoobe.h"
#include "a11yi18n.h"
#include "appindex.h"
#include "autostart.h"
#include "winparity.h"
#include "hardwarepro.h"
#include "sysbackends.h"
#include "useraccount.h"
#include <QFrame>
#include <QImageReader>
#include <QSysInfo>
#include <memory>
#include "fluentfont.h"
#include "appprocess.h"
#include "taskbar.h"
#include "startmenu.h"
#include "winwindow.h"
#include "explorer.h"
#include "settings.h"
#include "popups.h"
#include "icons.h"
#include "x11tracker.h"
#include "appconnect.h"
#include "taskmanager.h"
#include "apps.h"
#include "store.h"
#include "acrylic.h"
#include "snapoverlays.h"
#include "dbusnotify.h"
#include "settingsextra.h"
#include "winapps.h"
#include "sysapps.h"
#include "aiassistant.h"
#include "builtinapps.h"
#include "proapps.h"
#include "mailbox.h"
#include "theme.h"
#include "gaming.h"
#include "hardware.h"
#include "security.h"
#include "accessibility.h"
#include "globalhotkeys.h"
#include "snihost.h"
#include "settingsdaemon.h"
#include "shellipc.h"
#include "asyncproc.h"
#include "maintenance.h"
#include "systemtools.h"
#include "assist.h"
#include "shellextras.h"
#include "devicesettings.h"
#include "settingspro.h"
#include "a11yi18n.h"
#include "idlelock.h"
#include "displaybackend.h"
#include "fluentchrome.h"
#include "gestures.h"
#include "screencast.h"
#include "folderlook.h"
#include "fileops.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGraphicsOpacityEffect>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QPropertyAnimation>
#include <QSaveFile>
#include <QTemporaryDir>
#include <algorithm>
#include <memory>
#include <QRegularExpression>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QLocale>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QApplication>
#include "taskview.h"
#include "toaststack.h"
#include "powermenus.h"
#include "contextmenu.h"
#include <QComboBox>
#include <QGuiApplication>
#include <QScreen>
#include <QClipboard>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QMenu>
#include <QPointer>
#include <QCursor>
#include <QDialog>
#include <QListWidget>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDesktopServices>
#include <QUrl>
#include <QStandardPaths>
#include <QInputDialog>
#include <QPushButton>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QDateTime>
#include <QFileDialog>
#include <QTextStream>
#include <QTimer>
#include <QStyle>
#include <functional>

#ifndef ARENTO_VERSION
#define ARENTO_VERSION "0.0.0-dev"
#endif

namespace {
void launchDefaultBrowser()
{
    if (!QStandardPaths::findExecutable("zen-browser").isEmpty()) {
        QProcess::startDetached("zen-browser", {});
        return;
    }
    AsyncProc::run("flatpak", {"info", "app.zen_browser.zen"}, qApp, [](int code, const QString &, const QString &) {
        if (code == 0)
            QProcess::startDetached("flatpak", {"run", "app.zen_browser.zen"});
        else
            QProcess::startDetached("xdg-open", {"https://www.google.com"});
    }, 1200);
}

class DesktopIconButton : public QToolButton
{
public:
    explicit DesktopIconButton(const QString &text, const QIcon &icon, QWidget *parent = nullptr)
        : QToolButton(parent)
    {
        setText(text);
        setIcon(icon);
        setIconSize(QSize(48, 48));
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setFixedSize(102, 94);
        setFocusPolicy(Qt::NoFocus);
        setStyleSheet(
            "QToolButton { color: white; background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 6px 4px; font-size: 12px; }"
            "QToolButton:hover { background: rgba(255, 255, 255, 34); border: 1px solid rgba(255, 255, 255, 55); }"
            "QToolButton:pressed { background: rgba(76, 194, 255, 70); border: 1px solid rgba(76, 194, 255, 150); }");
    }

    std::function<void()> onActivate;
    std::function<void(const QPoint &)> onDrag;
    QString path; // file or folder in ~/Desktop, empty for a system icon
    QString key;  // "sys:trash" or the file name

    bool isSelected() const { return m_selected; }
    void setSelected(bool on)
    {
        if (m_selected == on)
            return;
        m_selected = on;
        update();
    }

protected:
    void paintEvent(QPaintEvent *e) override
    {
        if (m_selected) {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QColor(153, 209, 255, 190));
            p.setBrush(QColor(0, 120, 215, 90));
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 6, 6);
        }
        QToolButton::paintEvent(e);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton) {
            const bool add = e->modifiers() & Qt::ControlModifier;
            if (add) {
                setSelected(!m_selected);
            } else if (!m_selected) { // pressing one of several selected icons can start a drag of all
                for (auto *other : parentWidget()->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly)) {
                    if (auto *icon = dynamic_cast<DesktopIconButton *>(other))
                        icon->setSelected(icon == this);
                }
            }
        }
        m_pressedAt = e->pos();
        m_dragged = false;
        QToolButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if ((e->buttons() & Qt::LeftButton) && !m_dragged && onDrag
            && (e->pos() - m_pressedAt).manhattanLength() >= QApplication::startDragDistance()) {
            m_dragged = true;
            setDown(false);
            const auto drag = onDrag; // the drop can rebuild the icons, this one included
            drag(m_pressedAt);
            return;
        }
        QToolButton::mouseMoveEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && !m_dragged && !(e->modifiers() & Qt::ControlModifier)) {
            for (auto *other : parentWidget()->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly)) {
                if (auto *icon = dynamic_cast<DesktopIconButton *>(other))
                    icon->setSelected(icon == this);
            }
        }
        QToolButton::mouseReleaseEvent(e);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && onActivate)
            onActivate();
        QToolButton::mouseDoubleClickEvent(e);
    }

private:
    bool m_selected = false;
    bool m_dragged = false;
    QPoint m_pressedAt;
};

// Name field below an icon; Enter and a click elsewhere keep the name, Escape does not
class IconNameEdit : public QLineEdit
{
public:
    using QLineEdit::QLineEdit;
    std::function<void(const QString &)> onDone;
    void finish(bool keep)
    {
        if (m_finished)
            return;
        m_finished = true;
        hide();
        deleteLater();
        if (keep && onDone)
            onDone(text());
    }

protected:
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Escape || e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
            e->accept();
            finish(e->key() != Qt::Key_Escape);
            return;
        }
        QLineEdit::keyPressEvent(e);
        e->accept(); // F2, Delete and the arrows belong to the name now, not to the icons
    }
    void focusOutEvent(QFocusEvent *e) override
    {
        QLineEdit::focusOutEvent(e);
        if (e->reason() != Qt::PopupFocusReason)
            finish(true);
    }

private:
    bool m_finished = false;
};

const QString kIconDragFormat = QStringLiteral("application/x-arento-desktop-icons");

// "span": one picture over all screens together, of which this screen shows its own part
void paintScreenWallpaper(QPainter &p, const QPixmap &picture, const QRect &screen, const QString &fit, const QColor &back)
{
    const QScreen *primary = QGuiApplication::primaryScreen();
    if (fit != QLatin1String("span") || !primary) {
        WinParity::paintWallpaper(p, picture, screen.size(), fit, back);
        return;
    }
    const QRect all = primary->virtualGeometry();
    p.save();
    p.translate(all.topLeft() - screen.topLeft());
    WinParity::paintWallpaper(p, picture, all.size(), QStringLiteral("fill"), back);
    p.restore();
}

// Background of a screen other than the primary one
class ScreenBackdrop : public QWidget
{
public:
    QPixmap picture;
    QString fit;
    QColor back;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (picture.isNull())
            p.fillRect(rect(), back);
        else
            paintScreenWallpaper(p, picture, geometry(), fit, back);
    }
};
} // namespace

static QIcon notificationIcon(const ActiveNotification &n)
{
    // Only an existing absolute path is a file, everything else an icon name
    QString file = n.icon;
    if (file.startsWith("file://"))
        file = QUrl(file).toLocalFile();
    const QIcon icon = QDir::isAbsolutePath(file) ? QIcon(file) : QIcon::fromTheme(file);
    return icon.isNull() ? QIcon::fromTheme(n.desktopEntry) : icon;
}

Desktop::Desktop(QWidget *parent)
    : QWidget(parent)
    , m_taskbar(new Taskbar(this))
    , m_startMenu(new StartMenu(this))
    , m_iconArea(new QWidget(this))
{
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_AcceptTouchEvents, true);
    setAcceptDrops(true);
    loadIconPlaces();
    m_startMenu->hide();

    QSettings cfg("Arento", "ArentoOS");
    m_dark = cfg.value("theme/dark", false).toBool();
    m_showTaskbarAllMonitors = cfg.value("taskbar/showOnAllMonitors", true).toBool();
    m_taskbarOnlyThisScreen = (cfg.value("taskbar/monitorWindowFilter", 0).toInt() == 1);
    m_micaMode = cfg.value("theme/micaMode", 0).toInt();
    m_taskbar->setDarkTheme(m_dark);
    m_taskbar->setCentered(cfg.value("taskbar/centered", true).toBool());
    m_taskbar->setItemsVisible(
        cfg.value("taskbar/showSearch", true).toBool(),
        cfg.value("taskbar/showTaskView", true).toBool(),
        cfg.value("taskbar/showWidgets", true).toBool());
    m_taskbar->setMultiMonitorMode(m_taskbarOnlyThisScreen
                                       ? Taskbar::MultiMonitorMode::OnlyThisScreen
                                       : Taskbar::MultiMonitorMode::AllScreens);
    if (auto *ps = QGuiApplication::primaryScreen())
        m_taskbar->setScreenGeometry(ps->geometry());
    if (DisplayBackend::isWayland() || DisplayBackend::isX11()) {
        // Wayland: a zwlr_layer_shell_v1 Panel surface with exclusive zone.
        // X11: its own _NET_WM_WINDOW_TYPE_DOCK window with a strut. As a child of the
        // DESKTOP-type window (always at the bottom of the stack) every app window that
        // was dragged over it covered it; a dock stays above normal windows like in Windows.
        m_taskbar->setParent(nullptr);
        DisplayBackend::LayerSurfaceConfig tbCfg;
        tbCfg.role = DisplayBackend::LayerRole::Panel;
        tbCfg.anchors = DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
        tbCfg.exclusiveZone = m_taskbar->autoHide() ? 0 : m_taskbar->height();
        tbCfg.scope = QStringLiteral("arento-taskbar-primary");
        tbCfg.screen = QGuiApplication::primaryScreen();
        DisplayBackend::configureLayerSurface(m_taskbar, tbCfg);
        m_taskbar->show();
    }
    const QString savedKb = cfg.value("input/keyboard").toString();
    if (!savedKb.isEmpty())
        QProcess::startDetached("setxkbmap", {savedKb});

    m_bgColor = cfg.value("desktop/color", "#0b5cad").toString();
    const QString savedWp = cfg.value("desktop/wallpaper").toString();
    if (!savedWp.isEmpty() && QFile::exists(savedWp)) {
        m_wallpaper.load(savedWp);
    } else if (!cfg.contains("desktop/color")) {
        const QString appDir = QCoreApplication::applicationDirPath();
        for (const QString &def : {QString("/usr/local/share/arento/wallpaper.jpg"),
                                   QString("/usr/local/share/windrop/wallpaper.jpg"),
                                   appDir + "/../assets/wallpaper.jpg",
                                   appDir + "/assets/wallpaper.jpg"}) {
            if (QFile::exists(def) && m_wallpaper.load(def))
                break;
        }
    }
    m_defaultWallpaper = m_wallpaper;

    m_iconArea->setAttribute(Qt::WA_TranslucentBackground);
    rebuildDesktopIcons();
    createTrayPopups();
    SysBackends::restoreNightLight();

    m_toasts = new ToastStack(this);
    m_toasts->area = [this] { return QRect(0, 0, width(), height() - (m_taskbar ? m_taskbar->height() : 0)); };
    connect(m_toasts, &ToastStack::activated, this, &Desktop::activateNotification);
    connect(m_toasts, &ToastStack::actionInvoked, this, [this](uint id, const QString &key) {
        if (m_dbusNotify)
            m_dbusNotify->invokeAction(id, key);
    });
    connect(m_toasts, &ToastStack::dismissed, this, [this](uint id) {
        if (m_calendarPopup)
            m_calendarPopup->removeNotification(id);
        if (m_dbusNotify)
            m_dbusNotify->dismissNotification(id);
    });

    // Track clipboard history v2 (Win+V — Text & Images/Screenshots)
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [] {
        if (!QSettings("Arento", "ArentoOS").value("clipboard/shareWithPhone", false).toBool())
            return;
        const QMimeData *data = QApplication::clipboard()->mimeData();
        // Password managers mark what they copy
        if (!data || !data->hasText() || data->data("x-kde-passwordManagerHint") == "secret")
            return;
        QProcess::startDetached("sh", {"-c", "kdeconnect-cli -a --id-only | while read -r id; do kdeconnect-cli -d \"$id\" --send-clipboard; done"});
    });
    connect(QApplication::clipboard(), &QClipboard::dataChanged, this, [this] {
        applyClipboardClear();
        if (!QSettings("Arento", "ArentoOS").value("clipboard/historyEnabled", true).toBool())
            return; // Instellingen > Systeem > Klembord: geschiedenis uitgeschakeld
        const auto *cb = QApplication::clipboard();
        const QPixmap pm = cb->pixmap();
        if (!pm.isNull()) {
            ClipboardEntry entry;
            entry.isImage = true;
            entry.image = pm;
            m_clipHistory.prepend(entry);
            trimClipboardHistory();
            return;
        }
        const QString txt = cb->text().trimmed();
        if (!txt.isEmpty()) {
            ClipboardEntry entry;
            for (int i = m_clipHistory.size() - 1; i >= 0; --i) {
                if (!m_clipHistory[i].isImage && m_clipHistory[i].text == txt && !m_clipHistory[i].pinned) {
                    // Same text copied again keeps its identity: an open history dialog still refers to it
                    entry.id = m_clipHistory[i].id;
                    m_clipHistory.removeAt(i);
                }
            }
            entry.isImage = false;
            entry.text = txt;
            m_clipHistory.prepend(entry);
            trimClipboardHistory();
        }
    });

    connect(m_taskbar, &Taskbar::widgetsClicked, this, &Desktop::toggleWidgets);
    connect(m_taskbar, &Taskbar::keyboardLeft, this, [this] {
        if (m_x11 && m_x11->isTrackedWindow(m_beforeTaskbarXid))
            m_x11->activateWindow(m_beforeTaskbarXid);
    });
    connect(m_taskbar, &Taskbar::startClicked, this, &Desktop::toggleStartMenu);
    connect(m_taskbar, &Taskbar::startContextMenuRequested, this, &Desktop::showWinXMenu);
    connect(m_taskbar, &Taskbar::searchClicked, this, &Desktop::toggleSearchPopup);
    connect(m_taskbar, &Taskbar::taskViewClicked, this, &Desktop::showTaskView);
    connect(m_taskbar, &Taskbar::pinnedAppClicked, this, &Desktop::launchPinnedApp);
    connect(m_taskbar, &Taskbar::pinnedAppsChanged, this, [this] {
        for (auto *tb : m_secondaryTaskbars) tb->reloadPinnedApps();
    });
    connect(m_taskbar, &Taskbar::chevronClicked, this, &Desktop::toggleChevronPopup);
    connect(m_taskbar, &Taskbar::langClicked, this, &Desktop::toggleLangPopup);
    connect(m_taskbar, &Taskbar::quickSettingsClicked, this, &Desktop::toggleQuickSettings);
    connect(m_taskbar, &Taskbar::clockClicked, this, &Desktop::toggleCalendar);
    connect(m_taskbar, &Taskbar::showDesktopClicked, this, &Desktop::toggleShowDesktop);
    connect(m_taskbar, &Taskbar::windowClicked, this, &Desktop::onTaskbarWindowClicked);
    connect(m_taskbar, &Taskbar::closeWindowRequested, this, &Desktop::closeWindow);
    connect(m_taskbar, &Taskbar::appHovered, this, &Desktop::showAppPreview);
    connect(m_taskbar, &Taskbar::appHoverLeft, this, [this] {
        if (m_previewHideTimer) m_previewHideTimer->start();
    });
    connect(m_taskbar, &Taskbar::jumpActionRequested, this, [this](const QString &appId, const QString &actionKey) {
        if (appId == "explorer") {
            if (actionKey == "home") openExplorerAt(QDir::homePath());
            else if (actionKey == "downloads") openExplorerAt(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
            else if (actionKey == "documents") openExplorerAt(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
            else if (actionKey == "desktop") openExplorerAt(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
            else if (actionKey == "thispc") openExplorerAt("thispc://");
        } else if (appId == "browser") {
            if (actionKey == "private") {
                AsyncProc::run("flatpak", {"info", "app.zen_browser.zen"}, this,
                               [](int code, const QString &, const QString &) {
                    if (code == 0)
                        QProcess::startDetached("flatpak", {"run", "app.zen_browser.zen", "--private-window"});
                    else
                        QProcess::startDetached("firefox", {"--private-window"});
                }, 600);
            } else {
                launchPinnedApp("browser");
            }
        } else if (appId == "settings") {
            openSettingsPage(actionKey);
        }
    });
    connect(m_taskbar, &Taskbar::fileDroppedOnApp, this, [this](const QString &appId, const QString &filePath) {
        const QFileInfo fi(filePath);
        if (appId == "explorer") {
            openExplorerAt(fi.isDir() ? filePath : fi.absolutePath());
        } else if (appId == "browser") {
            QProcess::startDetached("xdg-open", {filePath});
        } else if (appId == "terminal") {
            QProcess::startDetached("x-terminal-emulator", {"--working-directory", fi.isDir() ? filePath : fi.absolutePath()});
        }
    });
    connect(m_taskbar, &Taskbar::dragHoverRaiseRequested, this, [this](const QString &appId) {
        for (auto it = m_windowAppIds.cbegin(); it != m_windowAppIds.cend(); ++it) {
            if (it.value() == appId && m_windows.contains(it.key())) {
                activateWindow(it.key());
                return;
            }
        }
    });
    connect(m_taskbar, &Taskbar::launchNewInstanceRequested, this, [this](const QString &appId, bool asAdmin) {
        if (asAdmin && AppIndex::isInstalledAppId(appId)) {
            showToast("Als beheerder uitvoeren", "Dit kan alleen met de apps van Arento OS zelf.");
            return;
        }
        if (asAdmin) {
            QProcess::startDetached("pkexec", {"/usr/local/bin/arento", "--app=" + appId});
            showToast("Als beheerder uitvoeren", QString("%1 wordt gestart met beheerdersrechten.").arg(appId));
            return;
        }
        launchPinnedApp(appId);
    });
    connect(m_taskbar, &Taskbar::volumeWheelDelta, this, [this](int delta) {
        m_osdVol = qBound(0, m_osdVol + delta, 100);
        if (m_osd) m_osd->showLevel("\U0001F50A", "Volume", m_osdVol, size());
    });
    connect(m_taskbar, &Taskbar::privacyRevoked, this, [this](const QString &resource, const QString &appName) {
        showToast("Privacy", QString("%1-toegang ingetrokken voor %2.").arg(resource, appName));
    });

    m_previewHideTimer = new QTimer(this);
    m_previewHideTimer->setSingleShot(true);
    m_previewHideTimer->setInterval(260);
    connect(m_previewHideTimer, &QTimer::timeout, this, &Desktop::hideAppPreview);

    applyGlobalTheme(m_dark);

    if (DisplayBackend::isWayland()) {
        m_wayWindows = new WaylandToplevels(this);
        connect(m_wayWindows, &WaylandToplevels::changed, this, &Desktop::refreshTaskViewItems, Qt::QueuedConnection);
    }
    m_x11 = new X11WindowTracker(this);
    connect(m_x11, &X11WindowTracker::windowsChanged, this, [this](const QList<ExternalWindow> &wins, unsigned long activeXid) {
        for (auto it = m_extSnaps.begin(); it != m_extSnaps.end();)
            it = m_x11->isTrackedWindow(it.key()) ? std::next(it) : m_extSnaps.erase(it);
        // Keep the Alt+Tab MRU list in sync with external activations and closed windows
        for (int i = m_focusHistory.size() - 1; i >= 0; --i) {
            if (!m_focusHistory[i].startsWith("x:")) continue;
            const unsigned long hx = m_focusHistory[i].mid(2).toULong();
            if (!m_x11->isTrackedWindow(hx)) m_focusHistory.removeAt(i);
        }
        for (const auto &ew : wins) {
            if (ew.xid == activeXid && !ew.minimized) { touchFocusHistory(QString("x:%1").arg(activeXid)); break; }
        }
        m_taskbar->setExternalWindows(wins, activeXid);
        for (auto *tb : m_secondaryTaskbars)
            tb->setExternalWindows(wins, activeXid);
    });
    // After a restart of the shell the window manager still has the desktops and their windows
    m_desktopCount = qMax(m_desktopCount, m_x11->desktopCount());
    m_currentDesktop = qBound(0, m_x11->currentDesktop(), m_desktopCount - 1);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *) { syncMonitorTaskbars(); });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *) { syncMonitorTaskbars(); });
    syncMonitorTaskbars();
    connect(m_taskbar, &Taskbar::externalWindowClicked, this, [this](unsigned long xid) {
        if (!m_x11) return;
        if (m_extSnapGroups.contains(xid))
            m_x11->toggleWindow(m_extSnapGroups.value(xid));
        m_x11->toggleWindow(xid);
    });
    connect(m_taskbar, &Taskbar::endExternalTaskRequested, this, [this](unsigned long xid) {
        if (m_x11) m_x11->killWindow(xid);
    });
    connect(m_taskbar, &Taskbar::closeExternalWindowRequested, this, [this](unsigned long xid) {
        if (m_x11) m_x11->closeWindow(xid);
    });

    connect(m_startMenu, &StartMenu::shutdownRequested, qApp, &QApplication::quit);
    connect(m_startMenu, &StartMenu::openAppRequested, this, &Desktop::launchPinnedApp);
    connect(m_startMenu, &StartMenu::taskbarPinRequested, m_taskbar, &Taskbar::setAppPinned);
    connect(m_startMenu, &StartMenu::openPathRequested, this, &Desktop::openExplorerAt);
    connect(m_startMenu, &StartMenu::systemActionRequested, this, &Desktop::runSystemAction);

    m_lockScreen = new LockScreen(this);
    m_lockScreen->hide();
    connect(m_lockScreen, &LockScreen::unlocked, this, [this] {
        if (m_idle)
            m_idle->setLocked(false);
        showToast("Welkom terug", "Arento OS is ontgrendeld.");
    });
    // Idle lock / screen timeout, org.freedesktop.ScreenSaver and logind
    // (lock before suspend, loginctl lock-session/unlock-session).
    m_idle = new IdleWatcher(this);
    connect(m_idle, &IdleWatcher::lockRequested, this, &Desktop::lockScreen);
    auto *saver = new ScreenSaverWindow(this);
    connect(m_idle, &IdleWatcher::idleTick, saver, [this, saver](qint64 idle, bool inhibited) { saver->update(idle, inhibited, m_idle->isLocked()); });
    connect(m_idle, &IdleWatcher::unlockRequested, m_lockScreen, &LockScreen::unlockFromSession);
    // The shell was restarted (crash, kill, watchdog) while the session was
    // locked: lock again before anything else can be used.
    if (LockScreen::lockStatePending())
        QTimer::singleShot(0, this, &Desktop::lockScreen);

    // Snap Layouts Top Bar, Preview, Snap Assist & Virtual Desktop HUD
    m_snapPreview = new SnapPreviewOverlay(this);
    m_snapBar = new SnapBarOverlay(this);
    // Win+Z has a bar of its own: it takes the keyboard, the one for dragging must not
    m_snapPicker = new SnapBarOverlay(this);
    // Created with that attribute, its window would refuse all input, keys included
    m_snapPicker->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    if (DisplayBackend::isX11()) {
        m_extSnapPreview = new SnapPreviewOverlay(this);
        PopupHost::makeFloating(m_extSnapPreview, this, PopupHost::Options{true, false, false});
    }
    connect(m_snapPicker, &SnapBarOverlay::zoneClicked, this, [this](WinWindow::SnapZone zone) {
        if (m_snapPickerXid != 0)
            onExternalWindowSnapped(m_snapPickerXid, int(zone));
        else if (auto *win = m_windows.value(m_activeWindowId, nullptr))
            win->snapTo(zone);
    });
    m_snapAssist = new SnapAssistOverlay(this);
    connect(m_snapBar, &SnapBarOverlay::zoneClicked, this, [this](WinWindow::SnapZone zone) {
        if (m_windows.contains(m_activeWindowId)) {
            m_windows[m_activeWindowId]->snapTo(zone);
        } else if (m_x11 && m_x11->activeWindowXid() != 0) {
            onExternalWindowSnapped(m_x11->activeWindowXid(), int(zone));
        }
    });
    m_desktopHud = new DesktopSwitchHud(this);
    m_gameBar = new GameBarOverlay(this);
    m_osd = new OsdPopup(this);
    m_osd->setDarkTheme(m_dark);
    if (DisplayBackend::isX11() || DisplayBackend::isWayland()) {
        PopupHost::makeFloating(m_gameBar, this, PopupHost::Options{true, false});
        // Passive overlays never take the keyboard; Snap Assist is driven with it
        for (QWidget *ov : {static_cast<QWidget *>(m_osd),
                            static_cast<QWidget *>(m_desktopHud), static_cast<QWidget *>(m_snapBar)}) {
            if (ov) PopupHost::makeFloating(ov, this, PopupHost::Options{true, true, false});
        }
        if (m_snapAssist)
            PopupHost::makeFloating(m_snapAssist, this, PopupHost::Options{false, true});
        PopupHost::makeFloating(m_snapPicker, this, PopupHost::Options{true, true, true});
    }
    m_magnifier = new MagnifierOverlay(this);
    m_osk = new OnScreenKeyboard(this);
    m_captions = new LiveCaptionsBar(this);
    m_voiceTyping = new VoiceTypingBar(this);
    connect(m_voiceTyping, &VoiceTypingBar::toastRequested, this, &Desktop::showToast);
    if (DisplayBackend::isX11())
        Accessibility::applyKeyControls();
    ShellExtras::applyInputSettings(DisplayBackend::isX11());
    connect(m_gameBar, &GameBarOverlay::screenshotRequested, this, &Desktop::takeScreenshot);
    connect(m_gameBar, &GameBarOverlay::toastRequested, this, &Desktop::showToast);
    connect(m_gameBar, &GameBarOverlay::openStoreGamingRequested, this, &Desktop::openArentoStore);
    m_snapBar->setDarkTheme(m_dark);
    m_snapPicker->setDarkTheme(m_dark);
    m_snapAssist->setDarkTheme(m_dark);
    m_desktopHud->setDarkTheme(m_dark);

    m_extSnapFlyout = new ExternalSnapFlyout(this);
    m_extSnapFlyout->setDarkTheme(m_dark);
    connect(m_extSnapFlyout, &ExternalSnapFlyout::zoneSelected, this, [this](unsigned long xid, WinWindow::SnapZone zone) {
        onExternalWindowSnapped(xid, static_cast<int>(zone));
    });

    m_snapDivider = new SnapDividerHandle(this);
    m_snapDivider->setDarkTheme(m_dark);
    connect(m_snapDivider, &SnapDividerHandle::splitRatioChanged, this, &Desktop::applySnapSplitRatio);
    if (DisplayBackend::isX11()) {
        // Snapped external apps are above the desktop window, so their handle has to float.
        // Wayland has no window tracker, hence no external snap pairs.
        m_floatingSnapDivider = new SnapDividerHandle(this);
        m_floatingSnapDivider->setDarkTheme(m_dark);
        PopupHost::makeFloating(m_floatingSnapDivider, this,
                                PopupHost::Options{m_x11->compositorActive(), false, false});
        connect(m_floatingSnapDivider, &SnapDividerHandle::splitRatioChanged,
                this, &Desktop::applySnapSplitRatio);
    }

    m_extHoverTimer = new QTimer(this);
    m_extHoverTimer->setInterval(180);
    connect(m_extHoverTimer, &QTimer::timeout, this, &Desktop::pollExternalMaximizeHover);
    connect(m_extHoverTimer, &QTimer::timeout, this, &Desktop::updateFloatingSnapDivider);
    m_extDragTimer = new QTimer(this);
    m_extDragTimer->setInterval(30);
    connect(m_extDragTimer, &QTimer::timeout, this, &Desktop::followExternalDrag);
    connect(m_extHoverTimer, &QTimer::timeout, this, [this] {
        if (!m_extDrag.buttonDown)
            followExternalDrag();
    });
    m_extHoverTimer->start();

    // Touchpad & Touchscreen Gesture Engine (4-finger 1:1 desktop swipe, 3-finger & edge swipes)
    m_gestures = new GestureEngine(this);
    connect(m_gestures, &GestureEngine::desktopSwipeOffsetChanged, this, [this](qreal offsetPx) {
        if (qAbs(offsetPx) < 0.5) {
            for (auto it = m_swipeOriginPos.cbegin(); it != m_swipeOriginPos.cend(); ++it) {
                if (auto *w = m_windows.value(it.key(), nullptr))
                    w->move(it.value());
            }
            m_swipeOriginPos.clear();
            return;
        }
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            if (!it.value()->isVisible() || m_stickyAllDesktops.contains(it.key())) continue;
            if (!m_swipeOriginPos.contains(it.key()))
                m_swipeOriginPos.insert(it.key(), it.value()->pos());
            const QPoint base = m_swipeOriginPos.value(it.key());
            it.value()->move(base.x() + qRound(offsetPx), base.y());
        }
    });
    connect(m_gestures, &GestureEngine::desktopSwipeCommitted, this, [this](int dir) {
        if (dir != 0)
            switchVirtualDesktop(m_currentDesktop + dir);
    });
    connect(m_gestures, &GestureEngine::threeFingerActionTriggered, this, [this](GestureEngine::ThreeFingerAction act) {
        switch (act) {
        case GestureEngine::ThreeFingerAction::TaskView:    showTaskView(); break;
        case GestureEngine::ThreeFingerAction::ShowDesktop: toggleShowDesktop(); break;
        case GestureEngine::ThreeFingerAction::AltTabNext:
        case GestureEngine::ThreeFingerAction::AltTabPrev:  showAltTabOverlay(); break;
        default: break;
        }
    });
    connect(m_gestures, &GestureEngine::edgeSwipeTriggered, this, [this](GestureEngine::EdgeSwipeAction edge) {
        if (edge == GestureEngine::EdgeSwipeAction::OpenNotificationCenter) toggleCalendar();
        else if (edge == GestureEngine::EdgeSwipeAction::OpenWidgets) toggleWidgets();
        else if (edge == GestureEngine::EdgeSwipeAction::RevealTaskbar) {
            if (m_taskbar->autoHide()) m_taskbar->setFixedHeight(m_taskbar->compactMode() ? 40 : 48);
            placeChildren();
            m_taskbar->show();
            m_taskbar->raise();
        }
    });

    // Compositor ScreenCast portal & red-border privacy overlay
    m_shareOverlay = new ScreenShareBorderOverlay(this);
    ScreenCastPortal::ensurePortalWlrConfigured();
    connect(m_shareOverlay, &ScreenShareBorderOverlay::stopRequested, this, [this] {
        showToast("Schermdeling", "Schermdeling is gestopt.");
    });

    connect(m_snapAssist, &SnapAssistOverlay::candidateChosen, this, [this](int winId, WinWindow::SnapZone zone) {
        auto *w = m_windows.value(winId, nullptr);
        if (!w) return;
        w->snapTo(zone, false);
        w->show();
        w->raise();
        const QRect workArea(0, 0, width(), height() - m_taskbar->height());
        if (m_activeWindowId != -1 && m_activeWindowId != winId && m_windows.contains(m_activeWindowId)) {
            m_snapGroups.insert(m_activeWindowId, winId);
            m_snapGroups.insert(winId, m_activeWindowId);
            const bool chosenIsRight = (zone == WinWindow::SnapRight || zone == WinWindow::SnapRightOneThird);
            const bool chosenIsLeft  = (zone == WinWindow::SnapLeft  || zone == WinWindow::SnapLeftTwoThirds);
            if (chosenIsRight || chosenIsLeft) {
                m_snapPair = {};
                m_snapPair.leftWinId  = chosenIsLeft ? winId : m_activeWindowId;
                m_snapPair.rightWinId = chosenIsRight ? winId : m_activeWindowId;
                m_snapPair.ratio = (zone == WinWindow::SnapRightOneThird) ? 0.6667
                                 : (zone == WinWindow::SnapLeftTwoThirds) ? 0.6667 : 0.5;
                attachSnapDivider(workArea);
            }
        } else if (m_lastSnappedExtXid != 0) {
            const bool chosenIsRight = (zone == WinWindow::SnapRight || zone == WinWindow::SnapRightOneThird);
            const bool chosenIsLeft  = (zone == WinWindow::SnapLeft  || zone == WinWindow::SnapLeftTwoThirds);
            if (chosenIsRight || chosenIsLeft) {
                m_snapPair = {};
                if (chosenIsLeft) { m_snapPair.leftWinId = winId; m_snapPair.rightExtXid = m_lastSnappedExtXid; }
                else { m_snapPair.leftExtXid = m_lastSnappedExtXid; m_snapPair.rightWinId = winId; }
                m_snapPair.ratio = (zone == WinWindow::SnapRightOneThird || zone == WinWindow::SnapLeftTwoThirds) ? 0.6667 : 0.5;
                attachSnapDivider(workArea);
            }
        }
        activateWindow(winId);
        m_assistUsed.insert(winId);
        QTimer::singleShot(0, this, &Desktop::offerNextSnapZone);
    });
    connect(m_snapAssist, &SnapAssistOverlay::externalCandidateChosen, this, [this](unsigned long xid, WinWindow::SnapZone zone) {
        if (!m_x11 || xid == 0) return;
        const QRect workArea(0, 0, width(), height() - m_taskbar->height());
        const double initRatio = (zone == WinWindow::SnapRightOneThird || zone == WinWindow::SnapLeftTwoThirds) ? 0.6667 : 0.5;
        const auto split = SnapDividerHandle::computeSplitRects(workArea, initRatio);
        const bool chosenIsRight = (zone == WinWindow::SnapRight || zone == WinWindow::SnapRightOneThird);
        const bool chosenIsLeft  = (zone == WinWindow::SnapLeft  || zone == WinWindow::SnapLeftTwoThirds);
        if (chosenIsLeft || chosenIsRight) {
            m_x11->snapWindow(xid, (chosenIsLeft ? split.first : split.second).translated(mapToGlobal(QPoint(0, 0))));
            m_snapPair = {};
            if (m_lastSnappedExtXid != 0 && m_lastSnappedExtXid != xid) {
                m_extSnapGroups.insert(xid, m_lastSnappedExtXid);
                m_extSnapGroups.insert(m_lastSnappedExtXid, xid);
                m_snapPair.leftExtXid  = chosenIsLeft ? xid : m_lastSnappedExtXid;
                m_snapPair.rightExtXid = chosenIsRight ? xid : m_lastSnappedExtXid;
            } else if (m_activeWindowId != -1 && m_windows.contains(m_activeWindowId)) {
                if (chosenIsLeft) { m_snapPair.leftExtXid = xid; m_snapPair.rightWinId = m_activeWindowId; }
                else { m_snapPair.leftWinId = m_activeWindowId; m_snapPair.rightExtXid = xid; }
            }
            m_snapPair.ratio = initRatio;
            attachSnapDivider(workArea);
        } else {
            m_x11->snapWindow(xid, WindowSnap::zoneRect(workArea, zone).translated(mapToGlobal(QPoint(0, 0))));
        }
        m_assistUsedExt.insert(xid);
        QTimer::singleShot(0, this, &Desktop::offerNextSnapZone);
    });

    m_dbusNotify = new DbusNotificationServer(this);
    m_dbusNotify->registerService();
    connect(m_dbusNotify, &DbusNotificationServer::notificationPresented, this,
            [this](uint id, const QString &app, const QString &summary, const QString &body, int) {
        const ActiveNotification n = m_dbusNotify->notification(id);
        if (m_calendarPopup) {
            m_calendarPopup->addNotification(app, summary, body, id, DbusNotificationServer::buttons(n), notificationIcon(n));
        }
        showNotificationToast(summary, body.isEmpty() ? app : body, id);
    });
    connect(m_dbusNotify, &DbusNotificationServer::NotificationClosed, this, [this](uint id, uint reason) {
        if (reason != 1 && m_calendarPopup) // 1: only its time on screen is over
            m_calendarPopup->removeNotification(id);
        if (m_toasts && reason != 1)
            m_toasts->remove(id);
    });
    if (m_calendarPopup) {
        connect(m_calendarPopup, &NotificationCalendarPopup::notificationDismissed,
                m_dbusNotify, &DbusNotificationServer::dismissNotification);
        connect(m_calendarPopup, &NotificationCalendarPopup::notificationActivated, this, &Desktop::activateNotification);
        connect(m_calendarPopup, &NotificationCalendarPopup::notificationActionInvoked,
                m_dbusNotify, &DbusNotificationServer::invokeAction);
        connect(m_calendarPopup, &NotificationCalendarPopup::allNotificationsCleared,
                m_dbusNotify, &DbusNotificationServer::clearAll);
    }

    // Phase 1 Architecture: SNI System Tray Host, Central Settings D-Bus Daemon & Real X11 Global Hotkeys
    m_sniHost = new SniHost(this);
    m_sniHost->registerService();
    connect(m_sniHost, &SniHost::itemsChanged, this, [this] {
        m_taskbar->setExternalTrayItems(m_sniHost->items());
    });
    connect(m_taskbar, &Taskbar::sniItemActivated, m_sniHost, &SniHost::activateItem);
    connect(m_taskbar, &Taskbar::sniItemContextMenu, m_sniHost, &SniHost::contextMenuItem);
    connect(m_taskbar, &Taskbar::taskManagerRequested, this, &Desktop::openTaskManager);
    connect(m_taskbar, &Taskbar::taskbarSettingsRequested, this, &Desktop::openSettings);
    connect(m_taskbar, &Taskbar::layoutHeightChanged, this, &Desktop::placeChildren);

    m_settingsDaemon = new SettingsDaemon(this);
    // Touchpad choices made in Settings apply to every new session (only once saved)
    if (QSettings("Arento", "ArentoOS").contains("touchpad/tapToClick"))
        HardwarePro::applyTouchpadConfig(HardwarePro::loadTouchpadConfig());
    m_settingsDaemon->registerService();
    connect(m_settingsDaemon, &SettingsDaemon::ThemeChanged, this, &Desktop::applyGlobalTheme);
    connect(m_settingsDaemon, &SettingsDaemon::TaskbarAlignmentChanged, m_taskbar, &Taskbar::setCentered);

    // org.arento.Shell: `arento --app=notepad|photos|paint|mediaplayer <bestand>` (xdg-open)
    // stuurt het verzoek door naar deze draaiende shell.
    auto *shellIpc = new ShellIpc(this);
    shellIpc->registerService();
    connect(shellIpc, &ShellIpc::openAppRequested, this, &Desktop::openAppWithFiles);
    connect(shellIpc, &ShellIpc::settingRequested, this, [this, shellIpc](const QString &key, const QStringList &values) {
        if (key == QLatin1String("systemAction")) {
            if (!runSystemAction(values.value(0)))
                shellIpc->refuseSetting();
            return;
        }
        if (key == QLatin1String("pinStart")) {
            if (QFileInfo(values.value(0)).isAbsolute() && QFileInfo::exists(values.value(0)))
                m_startMenu->pinPath(values.value(0));
            else
                shellIpc->refuseSetting();
            return;
        }
        if (key == QLatin1String("shortcut")) { // the Wayland compositor passes the keys on, see labwc-rc.xml
            const QKeySequence keys = QKeySequence::fromString(values.value(0), QKeySequence::PortableText);
            if (keys.count() != 1 || (m_lockScreen && m_lockScreen->isEngaged())) {
                shellIpc->refuseSetting();
                return;
            }
            if (values.value(0) == QLatin1String("Meta+F24")) { // the Windows key alone
                toggleStartMenu();
                return;
            }
            QKeyEvent ev(QEvent::KeyPress, keys[0].key(), keys[0].keyboardModifiers());
            keyPressEvent(&ev);
            return;
        }
        applySettingFromApp(key, values);
    });

    m_globalHotkeys = new GlobalHotkeyManager(this);
    m_globalHotkeys->registerDefaults();
    m_globalHotkeys->registerWindowSwitchKeys();
    connect(m_globalHotkeys, &GlobalHotkeyManager::hotkeyTriggered, this, [this](int act) {
        // No shortcuts (screenshot, run, game bar, ...) while the screen is locked.
        if (m_lockScreen && m_lockScreen->isEngaged())
            return;
        switch (act) {
        case GlobalHotkeyManager::ActStart:        toggleStartMenu(); break;
        case GlobalHotkeyManager::ActExplorer:     openExplorerAt(); break;
        case GlobalHotkeyManager::ActSettings:     openSettings(); break;
        case GlobalHotkeyManager::ActLock:         lockScreen(); break;
        case GlobalHotkeyManager::ActRun:          openRunDialog(); break;
        case GlobalHotkeyManager::ActClipboard:    showClipboardHistory(); break;
        case GlobalHotkeyManager::ActEmoji:        showEmojiPicker(); break;
        case GlobalHotkeyManager::ActGameBar:
            if (m_gameBar) {
                m_gameBar->toggleVisible(size());
                if (m_gameBar->isVisible()) PopupHost::present(m_gameBar);
            }
            break;
        case GlobalHotkeyManager::ActQuickSettings: toggleQuickSettings(); break;
        case GlobalHotkeyManager::ActNotifications: toggleCalendar(); break;
        case GlobalHotkeyManager::ActWidgets:       toggleWidgets(); break;
        case GlobalHotkeyManager::ActSnip:         takeScreenshot(); break;
        case GlobalHotkeyManager::ActColorPicker:  openColorPicker(); break;
        case GlobalHotkeyManager::ActAlwaysOnTop:  toggleAlwaysOnTop(); break;
        case GlobalHotkeyManager::ActMagnifierIn:  if (m_magnifier) m_magnifier->zoomIn(); break;
        case GlobalHotkeyManager::ActMagnifierOut: if (m_magnifier) m_magnifier->zoomOut(); break;
        case GlobalHotkeyManager::ActOsk:          if (m_osk) m_osk->toggleOpen(size()); break;
        case GlobalHotkeyManager::ActCaptions:     if (m_captions) m_captions->toggleOpen(size()); break;
        case GlobalHotkeyManager::ActVolUp:
            m_osdVol = qMin(100, m_osdVol + 5);
            QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", "+5%"});
            if (m_osd) m_osd->showLevel("\U0001F50A", "Volume", m_osdVol, size());
            break;
        case GlobalHotkeyManager::ActVolDown:
            m_osdVol = qMax(0, m_osdVol - 5);
            QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", "-5%"});
            if (m_osd) m_osd->showLevel("\U0001F509", "Volume", m_osdVol, size());
            break;
        case GlobalHotkeyManager::ActVolMute:
            QProcess::startDetached("pactl", {"set-sink-mute", "@DEFAULT_SINK@", "toggle"});
            if (m_osd) m_osd->showState("\U0001F507", "Geluid gedempt / hervat", size());
            break;
        case GlobalHotkeyManager::ActBrightUp:
            m_osdBright = qMin(100, m_osdBright + 10);
            QProcess::startDetached("brightnessctl", {"set", "+10%"});
            if (m_osd) m_osd->showLevel("\u2600", "Helderheid", m_osdBright, size());
            break;
        case GlobalHotkeyManager::ActBrightDown:
            m_osdBright = qMax(10, m_osdBright - 10);
            QProcess::startDetached("brightnessctl", {"set", "10%-"});
            if (m_osd) m_osd->showLevel("\u2600", "Helderheid", m_osdBright, size());
            break;
        case GlobalHotkeyManager::ActSnapLayouts:
            toggleSnapPicker();
            break;
        case GlobalHotkeyManager::ActSnapLeft:     snapActiveWindow(WindowSnap::Direction::Left); break;
        case GlobalHotkeyManager::ActSnapRight:    snapActiveWindow(WindowSnap::Direction::Right); break;
        case GlobalHotkeyManager::ActSnapUp:       snapActiveWindow(WindowSnap::Direction::Up); break;
        case GlobalHotkeyManager::ActPrintScreen:  takeScreenshot(); break;
        case GlobalHotkeyManager::ActPrintWindow:  copyActiveWindowScreenshot(); break;
        case GlobalHotkeyManager::ActTaskView:
            showTaskView();
            break;
        case GlobalHotkeyManager::ActAltTab:      stepAltTab(+1); break;
        case GlobalHotkeyManager::ActAltShiftTab: stepAltTab(-1); break;
        case GlobalHotkeyManager::ActAltF4:       closeActiveWindow(); break;
        case GlobalHotkeyManager::ActWinX:        showWinXMenu(); break;
        case GlobalHotkeyManager::ActSecurity:    showSecurityScreen(); break;
        case GlobalHotkeyManager::ActTaskManager: openTaskManager(); break;
        default: break;
        }
    });

    // While Super is held the keyboard is grabbed by the hotkey manager; replay other Win+<key> combos here
    connect(m_globalHotkeys, &GlobalHotkeyManager::superComboPressed, this, [this](int key, int mods) {
        // No Win+<key> shell shortcuts while the screen is locked.
        if (m_lockScreen && m_lockScreen->isEngaged())
            return;
        QKeyEvent ev(QEvent::KeyPress, key, Qt::KeyboardModifiers(mods));
        keyPressEvent(&ev);
    });

    // React dynamically to multi-monitor hotplug & resolution changes
    qApp->installEventFilter(this);
    auto updateScreenBounds = [this] {
        if (auto *scr = QGuiApplication::primaryScreen()) {
            setGeometry(scr->geometry());
            Acrylic::updateBackdrop(m_wallpaper, QColor(m_bgColor), size());
            placeChildren();
            update();
        }
    };
    auto primaryGeomConn = std::make_shared<QMetaObject::Connection>();
    auto bindPrimaryGeom = [this, updateScreenBounds, primaryGeomConn](QScreen *scr) {
        if (*primaryGeomConn)
            QObject::disconnect(*primaryGeomConn);
        if (scr) {
            *primaryGeomConn = connect(scr, &QScreen::geometryChanged, this,
                                       [updateScreenBounds](const QRect &) { updateScreenBounds(); });
        }
    };
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this, updateScreenBounds](QScreen *) {
        updateScreenBounds();
        syncMonitorTaskbars();
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this, updateScreenBounds](QScreen *) {
        updateScreenBounds();
        syncMonitorTaskbars();
    });
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, [this, updateScreenBounds, bindPrimaryGeom](QScreen *scr) {
        bindPrimaryGeom(scr);
        updateScreenBounds();
        syncMonitorTaskbars();
    });
    bindPrimaryGeom(QGuiApplication::primaryScreen());

    // Reserve the taskbar area in the WM work area once the native Desktop window exists
    QTimer::singleShot(0, this, &Desktop::applyTaskbarStrut);
    // Opslaggevoel schedule and automatic Store updates
    auto *maintenance = new BackgroundMaintenance(this);
    connect(maintenance, &BackgroundMaintenance::toastRequested, this, &Desktop::showToast);
    connect(new SystemGuard(this), &SystemGuard::toastRequested, this, &Desktop::showToast);
    connect(new DeviceWatcher(this), &DeviceWatcher::toastRequested, this, &Desktop::showToast);
    connect(new AccessWatcher(this), &AccessWatcher::toastRequested, this, &Desktop::showToast);
    auto *schedule = new PersonalSchedule(this);
    m_schedule = schedule;
    m_wallpaperFit = QSettings("Arento", "ArentoOS").value("desktop/wallpaperFit").toString();
    connect(schedule, &PersonalSchedule::wallpaperWanted, this, &Desktop::setWallpaper);
    connect(schedule, &PersonalSchedule::lockWanted, this, &Desktop::lockScreen);
    connect(schedule, &PersonalSchedule::darkThemeWanted, this, [this](bool dark) {
        QSettings("Arento", "ArentoOS").setValue("theme/dark", dark);
        applyGlobalTheme(dark);
    });
    // The mono-audio sink lives in the audio server only: re-create it after sign-in
    SettingsApp::restoreMonoAudio();

    // Auto-launch First-Boot OOBE Wizard on freshly installed ISO systems
    if (!QSettings("Arento", "ArentoOS").value("oobe/completed", true).toBool()) {
        QTimer::singleShot(500, this, &Desktop::openOobeWizard);
    }

    // Opstart-apps, once the taskbar and tray are there to receive them
    QTimer::singleShot(3000, this, [this] {
        QFile cmdline("/proc/cmdline");
        if (cmdline.open(QIODevice::ReadOnly) && cmdline.readAll().contains("arento.safemode=1"))
            showToast("Veilige modus", "Apps die vanzelf starten zijn nu uit. Start de pc opnieuw op om terug te gaan.");
        else
            Autostart::startForSession();
    });
}

Desktop::~Desktop()
{
    // The slide animations belong to the windows, which outlive our members: their destroyed
    // handler must not reach the maps any more
    for (auto *w : std::as_const(m_windows)) {
        if (!w) continue;
        const auto anims = w->findChildren<QPropertyAnimation *>();
        for (auto *anim : anims)
            anim->disconnect(this);
    }
    for (Taskbar *tb : m_secondaryTaskbars) {
        if (tb && !tb->parent())
            delete tb;
    }
    m_secondaryTaskbars.clear();
    qDeleteAll(m_backdrops);
    m_backdrops.clear();
    if (m_taskbar && !m_taskbar->parent()) {
        delete m_taskbar;
        m_taskbar = nullptr;
    }
}

void Desktop::rebuildDesktopIcons()
{
    for (auto *b : m_desktopIcons)
        b->deleteLater();
    m_desktopIcons.clear();

    if (m_moreDesktopIcons)
        m_moreDesktopIcons->deleteLater();
    m_moreDesktopIcons = nullptr;

    QSettings deskCfg("Arento", "ArentoOS");
    const int iconPx = DesktopView::iconSize(deskCfg.value("desktop/iconSizeKey", "medium").toString());
    m_iconArea->setVisible(deskCfg.value("desktop/showIcons", true).toBool());
    auto makeIcon = [&](const QString &label, const QIcon &icon, std::function<void()> action) {
        auto *btn = new DesktopIconButton(label, icon, m_iconArea);
        btn->setIconSize(QSize(iconPx, iconPx));
        btn->setFixedSize(iconPx + 54, iconPx + 46);
        btn->onActivate = std::move(action);
        btn->hide(); // layoutDesktopIcons() shows what fits
        return btn;
    };
    auto addIcon = [&](const QString &key, const QString &label, const QIcon &icon, std::function<void()> action) {
        auto *btn = makeIcon(label, icon, std::move(action));
        btn->key = key;
        btn->onDrag = [this, btn](const QPoint &hotSpot) { startIconDrag(btn, hotSpot); };
        m_desktopIcons << btn;
    };
    // Shown or hidden, and with an own picture, by "Bureaubladpictogrammen" in Settings
    auto addSystemIcon = [&](const QString &id, const QString &label, const QIcon &icon, std::function<void()> action) {
        if (!deskCfg.value("desktop/icon_" + id, id != QLatin1String("network")).toBool())
            return;
        const QPixmap own(deskCfg.value("desktop/iconFile_" + id).toString());
        addIcon("sys:" + id, label, own.isNull() ? icon : QIcon(own.scaled(iconPx, iconPx, Qt::KeepAspectRatio, Qt::SmoothTransformation)),
                std::move(action));
    };

    addSystemIcon("thispc", "Deze pc", WinIcons::thisPc(iconPx), [this] { openExplorerAt("thispc://"); });
    addSystemIcon("trash", "Prullenbak", WinIcons::trash(iconPx), [this] {
        const QString trashDir = QDir::homePath() + "/.local/share/Trash/files";
        QDir().mkpath(trashDir);
        openExplorerAt(trashDir);
    });
    addSystemIcon("explorer", "Verkenner", WinIcons::explorer(iconPx), [this] { openExplorerAt(QDir::homePath()); });
    addSystemIcon("network", "Netwerk", WinIcons::network(iconPx, QColor("#ffffff")), [this] { openExplorerAt("network://"); });
    addSystemIcon("browser", "Browser", WinIcons::browser(iconPx), [] { launchDefaultBrowser(); });
    addSystemIcon("settings", "Instellingen", WinIcons::settings(iconPx), [this] { openSettings(); });
    addSystemIcon("store", "Arento Store", WinIcons::store(iconPx), [this] { openArentoStore(); });

    // Also display real files & folders from ~/Desktop (~/Bureaublad)
    const QString deskPath = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    QDir deskDir(deskPath);
    FolderLook::reload();
    if (deskDir.exists()) {
        const auto entries = deskDir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                                   DesktopView::sortFlags(deskCfg.value("desktop/sortKey", "name").toString()));
        m_desktopItemCount = int(m_desktopIcons.size() + entries.size());
        int shown = 0;
        for (const QFileInfo &fi : entries) {
            if (shown >= 300) break; // more than fits on any screen
            const QString p = fi.absoluteFilePath();
            const QIcon own = fi.isDir() ? FolderLook::icon(p, iconPx) : QIcon();
            const QIcon ic = !own.isNull() ? own : fi.isDir() ? WinIcons::folder(iconPx) : WinIcons::fileDoc(iconPx);
            const auto open = [this, p, isDir = fi.isDir()] {
                if (isDir) {
                    openExplorerAt(p);
                } else if (p.endsWith(".exe", Qt::CaseInsensitive)) {
                    QProcess::startDetached("wine", {p});
                } else {
                    QDesktopServices::openUrl(QUrl::fromLocalFile(p));
                }
            };
            addIcon(fi.fileName(), fi.fileName(), ic, open);
            static_cast<DesktopIconButton *>(m_desktopIcons.last())->path = p;
            const QLocale loc;
            QStringList about{fi.fileName().toHtmlEscaped(), fi.isDir() ? QStringLiteral("Type: Map") : "Type: " + (fi.suffix().isEmpty() ? QStringLiteral("Bestand") : fi.suffix().toUpper().toHtmlEscaped() + "-bestand")};
            if (!fi.isDir())
                about << "Grootte: " + loc.formattedDataSize(fi.size());
            about << "Gewijzigd: " + loc.toString(fi.lastModified(), QLocale::ShortFormat);
            m_desktopIcons.last()->setToolTip("<p style='white-space:pre'>" + about.join("<br>") + "</p>");
            ++shown;
        }
    } else {
        m_desktopItemCount = int(m_desktopIcons.size());
    }
    m_moreDesktopIcons = makeIcon(QString(), WinIcons::folder(iconPx), [this, deskPath] { openExplorerAt(deskPath); });
    layoutDesktopIcons();
}

QList<QToolButton *> Desktop::selectedDesktopIcons() const
{
    QList<QToolButton *> out;
    for (QToolButton *btn : m_desktopIcons) {
        if (!btn->isHidden() && static_cast<DesktopIconButton *>(btn)->isSelected())
            out << btn;
    }
    return out;
}

void Desktop::layoutDesktopIcons()
{
    if (!m_moreDesktopIcons)
        return;
    constexpr int kLeft = 16, kTop = 18, kBottom = 16, kGap = 10;
    const QSize cell = m_moreDesktopIcons->size();
    const int rows = qMax(1, (m_iconArea->height() - kTop - kBottom + kGap) / (cell.height() + kGap));
    const int columns = qMax(1, (m_iconArea->width() - 2 * kLeft + kGap) / (cell.width() + kGap));
    const int capacity = rows * columns;
    const bool allFit = m_desktopItemCount <= capacity && m_desktopItemCount == m_desktopIcons.size();
    const int shown = allFit ? int(m_desktopIcons.size()) : qMin(int(m_desktopIcons.size()), capacity - 1);
    m_iconGrid = {QPoint(kLeft, kTop), cell + QSize(kGap, kGap), rows, columns};
    const QSettings cfg("Arento", "ArentoOS");
    if (allFit && !m_iconPlaces.isEmpty() && !cfg.value("desktop/autoArrange", false).toBool()) {
        QStringList keys;
        for (QToolButton *btn : std::as_const(m_desktopIcons))
            keys << static_cast<DesktopIconButton *>(btn)->key;
        const QList<QPoint> places = WinParity::placeIcons(keys, m_iconPlaces, m_iconGrid, cfg.value("desktop/alignToGrid", true).toBool());
        for (int i = 0; i < m_desktopIcons.size(); ++i) {
            m_desktopIcons.at(i)->move(places.at(i));
            m_desktopIcons.at(i)->show();
        }
        m_moreDesktopIcons->hide();
        return;
    }
    auto place = [&](QToolButton *btn, int slot) {
        btn->move(kLeft + (slot / rows) * (cell.width() + kGap), kTop + (slot % rows) * (cell.height() + kGap));
        btn->show();
    };
    for (int i = 0; i < m_desktopIcons.size(); ++i) {
        if (i < shown)
            place(m_desktopIcons.at(i), i);
        else
            m_desktopIcons.at(i)->hide();
    }
    if (allFit) {
        m_moreDesktopIcons->hide();
    } else {
        m_moreDesktopIcons->setText(QStringLiteral("Nog %1 items").arg(m_desktopItemCount - shown));
        m_moreDesktopIcons->setToolTip(QStringLiteral("De map Bureaublad openen"));
        place(m_moreDesktopIcons, shown);
    }
}

void Desktop::createTrayPopups()
{
    m_searchPopup = new SearchPopup(this);
    m_searchPopup->hide();
    connect(m_searchPopup, &SearchPopup::openAppRequested, this, &Desktop::launchPinnedApp);
    connect(m_searchPopup, &SearchPopup::systemActionRequested, this, &Desktop::runSystemAction);

    m_widgetsPanel = new WidgetsPopup(this);
    m_widgetsPanel->hide();
    connect(m_widgetsPanel, &WidgetsPopup::openSettingsRequested, this, [this] {
        hidePopups();
        openSettings();
    });

    m_chevronPopup = new TrayOverflowPopup(this);
    m_chevronPopup->hide();
    connect(m_chevronPopup, &TrayOverflowPopup::itemActivated, this,
            [this](const QString &svc, const QString &path, int x, int y) { m_sniHost->activateItem(svc, path, x, y); });
    connect(m_chevronPopup, &TrayOverflowPopup::itemContextMenuRequested, this,
            [this](const QString &svc, const QString &path, int x, int y) { m_sniHost->contextMenuItem(svc, path, x, y); });
    connect(m_chevronPopup, &TrayOverflowPopup::itemRestoreRequested, this, [this](const QString &svc) {
        hidePopups();
        m_taskbar->setTrayItemOverflow(svc, false);
    });

    m_langPopup = new KeyboardPopup(this);
    m_taskbar->setLanguageLabel(SysBackends::keyboardLayoutLabel(SysBackends::activeKeyboardLayout()));
    m_langPopup->hide();
    connect(m_langPopup, &KeyboardPopup::layoutSelected, this, [this](const QString &lbl, const QString &) {
        m_taskbar->setLanguageLabel(lbl);
    });
    connect(m_langPopup, &KeyboardPopup::openSettingsRequested, this, [this] {
        hidePopups();
        openSettings();
    });

    m_quickSettings = new QuickSettingsPopup(this);
    m_quickSettings->hide();
    connect(m_quickSettings, &QuickSettingsPopup::openSettingsRequested, this, [this] {
        hidePopups();
        openSettings();
    });
    connect(m_quickSettings, &QuickSettingsPopup::liveCaptionsToggled, this, [this](bool on) {
        if (m_captions && m_captions->isVisible() != on) m_captions->toggleOpen(size());
    });
    connect(m_quickSettings, &QuickSettingsPopup::magnifierToggled, this, [this](bool on) {
        if (m_magnifier && m_magnifier->isVisible() != on) m_magnifier->toggleOpen();
    });
    connect(m_quickSettings, &QuickSettingsPopup::screenShareRequested, this, [this] {
        hidePopups();
        openScreenCastPicker();
    });

    m_calendarPopup = new NotificationCalendarPopup(this);
    m_calendarPopup->hide();
    connect(m_calendarPopup, &NotificationCalendarPopup::unreadCountChanged, m_taskbar, &Taskbar::setNotificationCount);
    if (m_searchPopup)
        connect(m_searchPopup, &SearchPopup::openPathRequested, this, &Desktop::openExplorerAt);

    // Real top-level always-on-top windows (above external apps on both X11 and Wayland,
    // never transient for the DESKTOP-type / LayerBackground window). See PopupHost in popups.h.
    if (DisplayBackend::isX11() || DisplayBackend::isWayland()) {
        // Start too: with Verkenner/Instellingen/... in their own process it would otherwise
        // open underneath every app window.
        for (QWidget *p : {static_cast<QWidget *>(m_startMenu),
                           static_cast<QWidget *>(m_searchPopup), static_cast<QWidget *>(m_widgetsPanel),
                           static_cast<QWidget *>(m_chevronPopup), static_cast<QWidget *>(m_langPopup),
                           static_cast<QWidget *>(m_quickSettings), static_cast<QWidget *>(m_calendarPopup)})
            PopupHost::makeFloating(p, this);
    }
}

void Desktop::applyGlobalTheme(bool dark)
{
    if (m_syncingTheme)
        return;
    m_dark = dark;
    FluentChrome::setDarkTheme(dark);
    m_taskbar->setDarkTheme(dark);
    for (auto *tb : m_secondaryTaskbars)
        tb->setDarkTheme(dark);
    if (m_startMenu) m_startMenu->setDarkTheme(dark);
    if (m_searchPopup) m_searchPopup->setDarkTheme(dark);
    if (m_widgetsPanel) m_widgetsPanel->setDarkTheme(dark);
    if (m_chevronPopup) m_chevronPopup->setDarkTheme(dark);
    if (m_langPopup) m_langPopup->setDarkTheme(dark);
    if (m_quickSettings) m_quickSettings->setDarkTheme(dark);
    if (m_calendarPopup) m_calendarPopup->setDarkTheme(dark);
    if (m_snapBar) m_snapBar->setDarkTheme(dark);
    if (m_snapPicker) m_snapPicker->setDarkTheme(dark);
    if (m_snapAssist) m_snapAssist->setDarkTheme(dark);
    if (m_extSnapFlyout) m_extSnapFlyout->setDarkTheme(dark);
    if (m_snapDivider) m_snapDivider->setDarkTheme(dark);
    if (m_floatingSnapDivider) m_floatingSnapDivider->setDarkTheme(dark);
    if (m_desktopHud) m_desktopHud->setDarkTheme(dark);
    if (m_osd) m_osd->setDarkTheme(dark);
    syncExternalThemes(dark);
    if (m_toasts) m_toasts->setDarkTheme(dark);
    for (auto *win : m_windows) {
        win->setDarkTheme(dark);
        if (auto *ex = qobject_cast<Explorer *>(win->contentWidget()))
            ex->setDarkTheme(dark);
        else if (auto *tm = qobject_cast<TaskManager *>(win->contentWidget()))
            tm->setDarkTheme(dark);
        else if (auto *sa = qobject_cast<SettingsApp *>(win->contentWidget()))
            sa->setDarkTheme(dark);
        else if (auto *pv = qobject_cast<PhotoViewer *>(win->contentWidget()))
            pv->setDarkTheme(dark);
        else if (auto *pa = qobject_cast<PaintApp *>(win->contentWidget()))
            pa->setDarkTheme(dark);
        else if (auto *ca = qobject_cast<ClockApp *>(win->contentWidget()))
            ca->setDarkTheme(dark);
        else if (auto *st = qobject_cast<StoreAppV2 *>(win->contentWidget()))
            st->setDarkTheme(dark);
        else if (auto *np = qobject_cast<NotepadAppV2 *>(win->contentWidget()))
            np->setDarkTheme(dark);
        else if (auto *cc = qobject_cast<CalculatorAppV2 *>(win->contentWidget()))
            cc->setDarkTheme(dark);
        else if (auto *sn = qobject_cast<SnippingToolApp *>(win->contentWidget()))
            sn->setDarkTheme(dark);
        else if (auto *stN = qobject_cast<StickyNotesApp *>(win->contentWidget()))
            stN->setDarkTheme(dark);
        else if (auto *sr = qobject_cast<SoundRecorderApp *>(win->contentWidget()))
            sr->setDarkTheme(dark);
        else if (auto *dm = qobject_cast<DiskManagerApp *>(win->contentWidget()))
            dm->setDarkTheme(dark);
        else if (auto *cam = qobject_cast<CameraApp *>(win->contentWidget()))
            cam->setDarkTheme(dark);
        else if (auto *trm = qobject_cast<ArentoTerminalApp *>(win->contentWidget()))
            trm->setDarkTheme(dark);
        else if (auto *drv = qobject_cast<DriverManagerApp *>(win->contentWidget()))
            drv->setDarkTheme(dark);
        else if (auto *sec = qobject_cast<SecurityCenterApp *>(win->contentWidget()))
            sec->setDarkTheme(dark);
        else if (auto *ev = qobject_cast<EventViewerApp *>(win->contentWidget()))
            ev->setDarkTheme(dark);
        else if (auto *devm = qobject_cast<DeviceManagerApp *>(win->contentWidget()))
            devm->setDarkTheme(dark);
        else if (auto *ai = qobject_cast<ArentoAiApp *>(win->contentWidget()))
            ai->setDarkTheme(dark);
        else if (auto *mp = qobject_cast<MediaPlayerApp *>(win->contentWidget()))
            mp->setDarkTheme(dark);
        else if (auto *sv = qobject_cast<ServicesApp *>(win->contentWidget()))
            sv->setDarkTheme(dark);
        else if (auto *rd = qobject_cast<RdpClientApp *>(win->contentWidget()))
            rd->setDarkTheme(dark);
        else if (auto *pl = qobject_cast<PhoneLinkApp *>(win->contentWidget()))
            pl->setDarkTheme(dark);
        else if (auto *fb = qobject_cast<FeedbackHubApp *>(win->contentWidget()))
            fb->setDarkTheme(dark);
        else if (auto *tp = qobject_cast<TipsApp *>(win->contentWidget()))
            tp->setDarkTheme(dark);
        else if (auto *wt = qobject_cast<WeatherApp *>(win->contentWidget()))
            wt->setDarkTheme(dark);
        else if (auto *ct = qobject_cast<ContactsApp *>(win->contentWidget()))
            ct->setDarkTheme(dark);
        else if (auto *mp2 = qobject_cast<MapsApp *>(win->contentWidget()))
            mp2->setDarkTheme(dark);
        else if (auto *cr = qobject_cast<CrashReporterApp *>(win->contentWidget()))
            cr->setDarkTheme(dark);
        else if (auto *ml = qobject_cast<MailApp *>(win->contentWidget()))
            ml->setDarkTheme(dark);
    }
    ArentoTheme::applyAppTheme(qApp, dark);
    // Tell apps in their own process (org.arento.Settings.ThemeChanged on the session bus)
    if (m_settingsDaemon && m_settingsDaemon->darkTheme() != dark) {
        m_syncingTheme = true;
        m_settingsDaemon->SetDarkTheme(dark);
        m_syncingTheme = false;
    }
}

void Desktop::applySettingFromApp(const QString &key, const QStringList &values)
{
    auto flag = [&values](int i) { return values.value(i) == QLatin1String("1"); };
    if (key == "theme") {
        applyGlobalTheme(flag(0));
    } else if (key == "wallpaper") {
        if (!values.value(0).isEmpty()) setWallpaper(values.value(0));
    } else if (key == "backgroundColor") {
        if (QColor::isValidColorName(values.value(0))) setBackgroundColor(values.value(0));
    } else if (key == "taskbarAlignment") {
        m_taskbar->setCentered(flag(0));
        for (auto *tb : m_secondaryTaskbars) tb->setCentered(flag(0));
    } else if (key == "taskbarItems") {
        m_taskbar->setItemsVisible(flag(0), flag(1), flag(2));
        for (auto *tb : m_secondaryTaskbars) tb->setItemsVisible(flag(0), flag(1), false);
    } else if (key == "taskbarCombine") {
        const int mode = values.value(0).toInt();
        m_taskbar->setCombineMode(mode);
        for (auto *tb : m_secondaryTaskbars) tb->setCombineMode(mode);
    } else if (key == "taskbarMultiMonitor") {
        applyMultiMonitorSettings(flag(0), flag(1));
    } else if (key == "proxyApply") {
        // Settings ran in its own process: give this shell (parent of new apps) the same proxy environment
        SysBackends::applySystemProxy(QSettings("Arento", "ArentoOS").value("network/proxy").toString());
    } else if (key == "taskbarBehaviour") {
        m_taskbar->applyBehaviourSettings();
        for (auto *tb : m_secondaryTaskbars) tb->applyBehaviourSettings();
    } else if (key == "mica") {
        applyMicaMode(values.value(0).toInt());
    } else if (key == "lock") {
        lockScreen();
    } else if (key == "trayIcon") {
        const QString name = values.value(0);
        if (name != QLatin1String("trayNetIcon") && name != QLatin1String("trayVolIcon"))
            return;
        QList<QWidget *> bars{m_taskbar};
        for (auto *tb : m_secondaryTaskbars) bars << tb;
        for (QWidget *bar : bars) {
            for (QWidget *icon : bar->findChildren<QWidget *>(name))
                icon->setVisible(flag(1));
        }
    } else if (key == "desktopIcons") {
        rebuildDesktopIcons();
        syncBackdrops();
    } else if (key == "systemAction") {
        runSystemAction(values.value(0));
    } else if (key == "textScale") {
        bool ok = false;
        const int pct = values.value(0).toInt(&ok);
        if (!ok || pct < 50 || pct > 300)
            return;
        QFont f = QApplication::font();
        f.setPointSizeF(10.0 * pct / 100.0);
        QApplication::setFont(f);
    }
}

void Desktop::openExplorerAt(const QString &path)
{
    if (AppProcess::launch("explorer", {}, path))
        return;
    auto *ex = new Explorer(path);
    ex->setDarkTheme(m_dark);
    connect(ex, &Explorer::openImageRequested, this, &Desktop::openPhotoViewer);
    connect(ex, &Explorer::detachTabRequested, this, [this](const QString &p) { openExplorerAt(p); });
    openWindow("explorer", "Verkenner", ex, QSize(1040, 640));
}

void Desktop::openSettings()
{
    openSettingsPage(QString());
}

void Desktop::openSettingsPage(const QString &page)
{
    if (AppProcess::launch("settings", {}, page))
        return;
    auto *s = new SettingsApp;
    if (!page.isEmpty())
        s->openPage(page);
    s->setDarkTheme(m_dark);
    connect(s, &SettingsApp::backgroundColorChanged, this, &Desktop::setBackgroundColor);
    connect(s, &SettingsApp::wallpaperChanged, this, &Desktop::setWallpaper);
    connect(s, &SettingsApp::themeChanged, this, &Desktop::applyGlobalTheme);
    connect(s, &SettingsApp::taskbarAlignmentChanged, this, [this](bool centered) {
        m_taskbar->setCentered(centered);
        for (auto *tb : m_secondaryTaskbars) tb->setCentered(centered);
    });
    connect(s, &SettingsApp::taskbarItemsChanged, this, [this](bool shSearch, bool shTv, bool shWid) {
        m_taskbar->setItemsVisible(shSearch, shTv, shWid);
        for (auto *tb : m_secondaryTaskbars) tb->setItemsVisible(shSearch, shTv, false);
    });
    connect(s, &SettingsApp::taskbarCombineModeChanged, this, [this](int mode) {
        m_taskbar->setCombineMode(mode);
        for (auto *tb : m_secondaryTaskbars) tb->setCombineMode(mode);
    });
    connect(s, &SettingsApp::taskbarMultiMonitorChanged, this, &Desktop::applyMultiMonitorSettings);
    connect(s, &SettingsApp::micaMaterialChanged, this, &Desktop::applyMicaMode);
    connect(s, &SettingsApp::lockRequested, this, &Desktop::lockScreen);
    openWindow("settings", "Instellingen", s, QSize(1040, 660));
    if (auto *win = m_windows.value(m_nextWindowId - 1, nullptr))
        win->setTitleBarContent(s->takeHeaderBar());
}

void Desktop::openTaskManager()
{
    if (AppProcess::launch("taskmgr"))
        return;
    auto *tm = new TaskManager;
    tm->setDarkTheme(m_dark);
    openWindow("taskmgr", "Taakbeheer", tm, QSize(1000, 640));
}

void Desktop::openArentoStore()
{
    if (AppProcess::launch("store"))
        return;
    auto *st = new StoreAppV2;
    st->setDarkTheme(m_dark);
    connect(st, &StoreAppV2::toastRequested, this, &Desktop::showToast);
    openWindow("store", "Arento Store", st, QSize(1040, 680));
}

void Desktop::openPhotoViewer(const QString &path)
{
    if (AppProcess::launch("photos", path.isEmpty() ? QStringList() : QStringList{path}))
        return;
    auto *pv = new PhotoViewer(path);
    pv->setDarkTheme(m_dark);
    connect(pv, &PhotoViewer::wallpaperSelected, this, [this](const QString &wp) {
        setWallpaper(wp);
        showToast("Foto's", "Bureaubladachtergrond bijgewerkt.");
    });
    connect(pv, &PhotoViewer::openWithRequested, this, [this](const QString &appId, const QStringList &files) {
        openAppWithFiles(appId, files);
    });
    openWindow("photos", "Foto's", pv, QSize(1120, 660));
}

void Desktop::openPaint()
{
    if (AppProcess::launch("paint"))
        return;
    auto *pa = new PaintApp;
    pa->setDarkTheme(m_dark);
    openWindow("paint", "Paint", pa, QSize(980, 640));
}

void Desktop::openClock()
{
    if (AppProcess::launch("clock"))
        return;
    auto *ca = new ClockApp;
    ca->setDarkTheme(m_dark);
    connect(ca, &ClockApp::notificationRequested, this, &Desktop::showToast);
    openWindow("clock", "Klok", ca, QSize(780, 500));
}

void Desktop::openOobeWizard()
{
    if (m_setupWizard) {
        m_setupWizard->raise();
        m_setupWizard->activateWindow();
        return;
    }
    auto *wiz = new UxOobe::SetupWizard;
    m_setupWizard = wiz;
    wiz->setAttribute(Qt::WA_DeleteOnClose);
    wiz->setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    connect(wiz, &UxOobe::SetupWizard::themeSelected, this, &Desktop::applyGlobalTheme);
    connect(wiz, &UxOobe::SetupWizard::alignmentSelected, m_taskbar, &Taskbar::setCentered);
    connect(this, &QObject::destroyed, wiz, &QObject::deleteLater);
    connect(wiz, &UxOobe::SetupWizard::finishedWizard, this, [this, wiz] {
        wiz->close();
        showToast("Welkom", "Je computer is klaar voor gebruik");
    });
    wiz->showFullScreen();
    wiz->activateWindow();
}

// The picture chosen for the lock screen, empty when it follows the desktop
static QPixmap ownLockWallpaper(const QSize &screenSize)
{
    const QString path = QSettings("Arento", "ArentoOS").value("lockscreen/wallpaper").toString();
    if (path.isEmpty())
        return QPixmap();
    QImageReader reader(path);
    reader.setAutoTransform(true);
    // Decoding at screen size keeps locking quick with a photo of many megapixels
    const QSize full = reader.size();
    const QSize fit = full.scaled(screenSize, Qt::KeepAspectRatioByExpanding);
    if (full.isValid() && fit.width() < full.width())
        reader.setScaledSize(fit);
    return QPixmap::fromImage(reader.read());
}

void Desktop::lockScreen()
{
    if (!m_lockScreen) return;
    hidePopups();
    if (m_toasts)
        m_toasts->clear();
    // The security screen (Ctrl+Alt+Del) and the shutdown dialog hold a keyboard grab:
    // close them first, otherwise the password cannot be typed on the lock screen.
    if (m_securityScreen && m_securityScreen->isVisible())
        m_securityScreen->dismiss();
    if (m_shutdownDialog && m_shutdownDialog->isVisible())
        m_shutdownDialog->reject();
    // An open selection holds the keyboard above the lock screen, and a capture still running
    // would open one after locking
    cancelSnipFlow();
    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    const QPixmap ownWallpaper = ownLockWallpaper(scr ? scr->size() * scr->devicePixelRatio() : size());
    m_lockScreen->setWallpaper(ownWallpaper.isNull() ? m_wallpaper : ownWallpaper, m_bgColor);
    m_lockScreen->setNotifications(m_dbusNotify ? m_dbusNotify->activeApps() : QStringList());
    m_lockScreen->engage(scr ? scr->virtualGeometry() : geometry());
    if (m_idle)
        m_idle->setLocked(true);
}

void Desktop::openRunDialog()
{
    // Parentless top-level dialog: under Openbox a modal dialog transient for
    // _NET_WM_WINDOW_TYPE_DESKTOP is stacked behind the desktop window.
    FluentRunDialog dlg(m_dark, nullptr);
    dlg.setWindowFlag(Qt::WindowStaysOnTopHint, true);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString cmd = dlg.command();
    if (cmd.isEmpty())
        return;
    if (dlg.runAsAdmin()) {
        QProcess::startDetached("pkexec", {"/bin/sh", "-c", cmd});
        return;
    }
    if (cmd == "explorer" || cmd == "verkenner") openExplorerAt();
    else if (cmd == "winver") openAboutDialog();
    else if (cmd == "taskmgr" || cmd == "taakbeheer") openTaskManager();
    else if (cmd == "eventvwr" || cmd == "logboeken") openEventViewer();
    else if (cmd == "devmgmt" || cmd == "devmgmt.msc" || cmd == "apparaatbeheer") openDeviceManager();
    else if (cmd == "ai" || cmd == "copilot") openAiAssistant();
    else if (cmd == "wmplayer" || cmd == "mediaplayer" || cmd == "media") openMediaPlayer();
    else if (cmd == "services" || cmd == "services.msc") openServicesManager();
    else if (cmd == "mstsc" || cmd == "rdp") openRdpClient();
    else if (cmd == "phonelink" || cmd == "telefoon") openPhoneLink();
    else if (cmd == "feedback") openFeedbackHub();
    else if (cmd == "tips") openTipsApp();
    else if (cmd == "weer" || cmd == "weather") openWeatherApp();
    else if (cmd == "contacten" || cmd == "contacts") openContactsApp();
    else if (cmd == "kaarten" || cmd == "maps") openMapsApp();
    else if (cmd == "crashes" || cmd == "coredump") openCrashReporter();
    else if (cmd == "mail" || cmd == "outlook") openMailApp();
    else if (cmd == "notepad" || cmd == "kladblok") openNotepad();
    else if (cmd == "calc" || cmd == "rekenmachine") openCalculator();
    else if (cmd == "settings" || cmd == "instellingen") openSettings();
    else if (cmd == "paint" || cmd == "mspaint") openPaint();
    else if (cmd == "photos" || cmd == "fotos") openPhotoViewer();
    else if (cmd == "clock" || cmd == "klok") openClock();
    else if (cmd == "store") openArentoStore();
    else if (cmd == "oobe") openOobeWizard();
    else if (cmd == "magnifier" || cmd == "vergrootglas") { if (m_magnifier) m_magnifier->toggleOpen(); }
    else if (cmd == "osk" || cmd == "toetsenbord") { if (m_osk) m_osk->toggleOpen(size()); }
    else if (cmd == "captions" || cmd == "ondertiteling") { if (m_captions) m_captions->toggleOpen(size()); }
    else if (cmd == "emoji") showEmojiPicker();
    else if (cmd == "screencast" || cmd == "scherm delen") openScreenCastPicker();
    else if (cmd == "colorpicker" || cmd == "kleurkiezer") openColorPicker();
    else if (cmd == "clipboard" || cmd == "klembord") showClipboardHistory();
    else if (cmd == "lock") lockScreen();
    else if (QDir(cmd).exists()) openExplorerAt(cmd);
    else QProcess::startDetached("/bin/sh", {"-c", cmd});
}

namespace {
// Win+V / Win+. panels: non-modal, parentless, always-on-top (a modal dialog that is
// transient for the DESKTOP-type window stays below it under Openbox).
QRect floatingPanelRect(const QSize &sz, int taskbarH)
{
    QScreen *scr = QGuiApplication::screenAt(QCursor::pos());
    if (!scr) scr = QGuiApplication::primaryScreen();
    const QRect g = scr ? scr->geometry() : QRect(0, 0, 1280, 800);
    return QRect(g.x() + (g.width() - sz.width()) / 2,
                 g.y() + g.height() - taskbarH - sz.height() - 12, sz.width(), sz.height());
}
} // namespace

void Desktop::trimClipboardHistory()
{
    const int most = qBound(5, QSettings("Arento", "ArentoOS").value("clipboard/maxItems", 25).toInt(), 100);
    for (int i = int(m_clipHistory.size()) - 1; i >= 0 && m_clipHistory.size() > most; --i) {
        if (!m_clipHistory.at(i).pinned)
            m_clipHistory.removeAt(i);
    }
}

// Wissen in Instellingen, which may run as a program of its own
void Desktop::applyClipboardClear()
{
    const qint64 cleared = QSettings("Arento", "ArentoOS").value("clipboard/clearedAt", 0).toLongLong();
    if (cleared <= m_clipClearedAt)
        return;
    m_clipClearedAt = cleared;
    m_clipHistory.erase(std::remove_if(m_clipHistory.begin(), m_clipHistory.end(),
                                       [](const ClipboardEntry &entry) { return !entry.pinned; }), m_clipHistory.end());
}

void Desktop::showClipboardHistory()
{
    applyClipboardClear();
    if (!QSettings("Arento", "ArentoOS").value("clipboard/historyEnabled", true).toBool()) {
        showToast("Klembord", "Klembordgeschiedenis is uitgeschakeld. Schakel deze in via Instellingen > Systeem > Klembord.");
        return;
    }
    static QPointer<ClipboardHistoryDialog> s_dlg;
    if (s_dlg) { s_dlg->reject(); return; }
    auto *dlg = new ClipboardHistoryDialog(m_clipHistory, m_dark, nullptr);
    PopupHost::makeFloating(dlg, this, PopupHost::Options{false, true});
    connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
    connect(dlg, &ClipboardHistoryDialog::entryChosen, this, [this](const QString &msg) {
        showToast("Klembord", msg);
    });
    s_dlg = dlg;
    dlg->setGeometry(floatingPanelRect(dlg->size(), m_taskbar->height()));
    PopupHost::present(dlg);
}

void Desktop::openColorPicker()
{
    static QPointer<ColorPickerDialog> s_dlg;
    if (s_dlg) {
        s_dlg->raise();
        s_dlg->activateWindow();
        return;
    }
    // s_dlg is only set once the (asynchronous) capture returns: guard the request itself
    if (m_colorCapturePending)
        return;
    m_colorCapturePending = true;
    captureScreen([this](const QPixmap &pm, const QString &err) {
        m_colorCapturePending = false;
        // The screen may have been locked while the capture ran
        if (s_dlg || (m_lockScreen && m_lockScreen->isEngaged())) return;
        // Without a capture the palette still works: report the error and open it anyway
        if (pm.isNull() && !err.isEmpty())
            showToast("Kleurkiezer", err);
        auto *dlg = new ColorPickerDialog(pm.toImage(), m_dark, nullptr);
        dlg->setWindowFlag(Qt::WindowStaysOnTopHint, true);
        dlg->setAttribute(Qt::WA_DeleteOnClose, true);
        s_dlg = dlg;
        connect(dlg, &QDialog::accepted, this, [this, dlg] {
            if (!dlg->pickedHex().isEmpty())
                showToast("Kleurkiezer", QString("%1 gekopieerd naar klembord.").arg(dlg->pickedHex()));
        });
        dlg->ensurePolished(); // the title bar and round corners come before the window
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    });
}

void Desktop::toggleAlwaysOnTop()
{
    if (m_windows.contains(m_activeWindowId)) {
        if (m_pinnedOnTop.contains(m_activeWindowId)) {
            m_pinnedOnTop.remove(m_activeWindowId);
            showToast("Altijd op voorgrond", "Venster losgemaakt van voorgrond.");
        } else {
            m_pinnedOnTop.insert(m_activeWindowId);
            m_windows[m_activeWindowId]->raise();
            showToast("Altijd op voorgrond", "Venster vastgepind op voorgrond (Win+Ctrl+T).");
        }
        raiseOverlays();
    } else if (m_x11 && m_x11->activeWindowXid() != 0) {
        PowerToys::toggleX11AlwaysOnTop(m_x11->activeWindowXid());
        showToast("Altijd op voorgrond", "Externe app omgeschakeld op voorgrond (Win+Ctrl+T).");
    }
}

void Desktop::showEmojiPicker()
{
    static QPointer<EmojiPickerDialog> s_dlg;
    if (s_dlg) { s_dlg->reject(); return; }
    auto *dlg = new EmojiPickerDialog(m_dark, nullptr);
    PopupHost::makeFloating(dlg, this, PopupHost::Options{false, true});
    connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
    connect(dlg, &QDialog::accepted, this, [this, dlg] {
        if (!dlg->selectedText().isEmpty())
            showToast("Gekopieerd", QString("%1 staat op je klembord (Ctrl+V om te plakken).").arg(dlg->selectedText()));
    });
    s_dlg = dlg;
    dlg->setGeometry(floatingPanelRect(dlg->size(), m_taskbar->height()));
    PopupHost::present(dlg);
}

void Desktop::captureScreen(const std::function<void(const QPixmap &, const QString &)> &done, QScreen *screen)
{
    QScreen *scr = screen ? screen : QGuiApplication::primaryScreen();
    if (!scr) {
        done(QPixmap(), QStringLiteral("Er is geen scherm gevonden om vast te leggen."));
        return;
    }
    if (!DisplayBackend::isWayland()) {
        const QPixmap pm = scr->grabWindow(0);
        done(pm, pm.isNull() ? QStringLiteral("Het scherm kon niet worden vastgelegd.") : QString());
        return;
    }
    // Wayland: a root-window grab returns an empty pixmap. grim captures through the
    // compositor's screencopy protocol (wlroots, like the ScreenCast portal we configure).
    const QString grim = QStandardPaths::findExecutable(QStringLiteral("grim"));
    if (grim.isEmpty()) {
        done(QPixmap(), QStringLiteral("Schermopname is in deze Wayland-sessie niet mogelijk: installeer grim."));
        return;
    }
    const QRect g = scr->geometry();
    // grim writes the PNG with the umask's mode (often 0644): the capture goes into a private
    // directory (0700) that lives until the callback and is removed with the file afterwards
    auto tmpDir = std::make_shared<QTemporaryDir>(
        QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath(QStringLiteral("arento-snip-XXXXXX")));
    if (!tmpDir->isValid()) {
        done(QPixmap(), QStringLiteral("Het scherm kon niet worden vastgelegd."));
        return;
    }
    const QString file = tmpDir->filePath(QStringLiteral("snip.png"));
    const QString region = QStringLiteral("%1,%2 %3x%4").arg(g.x()).arg(g.y()).arg(g.width()).arg(g.height());
    AsyncProc::run(grim, {QStringLiteral("-g"), region, QStringLiteral("-t"), QStringLiteral("png"), file}, this,
                   [done, file, tmpDir](int exitCode, const QString &, const QString &) {
                       QPixmap pm;
                       if (exitCode == 0)
                           pm.load(file);
                       tmpDir->remove();
                       done(pm, pm.isNull() ? QStringLiteral("Het scherm kon niet worden vastgelegd.") : QString());
                   }, 10000); // a grim that hangs must not leave a capture request pending forever
}

bool Desktop::takeScreenshot()
{
    if (m_lockScreen && m_lockScreen->isEngaged())
        return false; // e.g. a delayed knipsel: nothing is captured on a locked screen
    // A second request while a region capture runs joins it: its Knipprogramma is hidden already
    // and comes back through the same finishSnipFlow(). During a full-screen capture it is refused.
    if (m_snipFlowActive)
        return !m_snipFlowFull;
    m_snipFlowActive = true;
    m_snipFlowFull = false;
    const quint64 flow = ++m_snipFlowId;
    hidePopups();
    QTimer::singleShot(140, this, [this, flow] {
        if (flow != m_snipFlowId)
            return; // cancelled meanwhile
        captureScreen([this, flow](const QPixmap &pm, const QString &error) {
            if (flow != m_snipFlowId)
                return;
            if (pm.isNull()) {
                finishSnipFlow(false, error);
                return;
            }
            auto *ov = new SnipOverlay(pm, this);
            m_snipOverlay = ov;
            QScreen *scr = QGuiApplication::primaryScreen();
            bool overlayLayer = false;
            if (DisplayBackend::isWayland() && scr) {
                // The desktop is the background layer below every window: the selection gets
                // an overlay layer surface of its own that takes the keyboard (Esc / Enter)
                DisplayBackend::LayerSurfaceConfig cfg;
                cfg.role = DisplayBackend::LayerRole::Overlay;
                cfg.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorBottom
                            | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
                cfg.exclusiveZone = -1;
                cfg.keyboard = DisplayBackend::KeyboardInteractivity::Exclusive;
                cfg.scope = QStringLiteral("arento-snip");
                cfg.screen = scr;
                ov->resize(scr->geometry().size());
                overlayLayer = DisplayBackend::configureLayerSurface(ov, cfg);
                if (!overlayLayer)
                    ov->setWindowFlags(Qt::Widget); // no layer shell: back to a child of the desktop
            }
            if (DisplayBackend::isX11() && scr) {
                // Fullscreen top-level so it covers external (focused) apps too.
                PopupHost::makeFloating(ov, this, PopupHost::Options{false, false});
                ov->setGeometry(scr->geometry());
                PopupHost::present(ov);
            } else if (overlayLayer) {
                ov->show();
                ov->activateWindow();
            } else {
                ov->setGeometry(rect());
                ov->show();
                ov->raise();
            }
            ov->setFocus();
            connect(ov, &SnipOverlay::cancelled, this, [this, ov] {
                ov->deleteLater();
                finishSnipFlow(false);
            });
            connect(ov, &SnipOverlay::regionCaptured, this, [this, ov](const QPixmap &cropped) {
                ov->deleteLater();
                if (!m_snipForText) {
                    deliverSnip(cropped);
                    return;
                }
                finishSnipFlow(false); // no knipsel for a Knipprogramma that joined this capture
                SnippingToolApp::recognizeText(cropped.toImage(), this, [this](bool ok, const QString &text) {
                    if (!ok) {
                        showToast("Tekst-extractor", "Tekstherkenning is mislukt of duurde te lang.");
                    } else if (text.isEmpty()) {
                        showToast("Tekst-extractor", "Geen tekst herkend in deze selectie.");
                    } else {
                        QApplication::clipboard()->setText(text);
                        showToast("Tekst-extractor", "De tekst staat op het klembord.");
                    }
                });
            });
        });
    });
    return true;
}

void Desktop::extractTextFromScreen()
{
    if (m_snipFlowActive || (m_lockScreen && m_lockScreen->isEngaged()))
        return;
    if (QStandardPaths::findExecutable("tesseract").isEmpty()) {
        showToast("Tekst-extractor", "Installeer 'tesseract-ocr' om tekst op het scherm te herkennen.");
        return;
    }
    m_snipForText = takeScreenshot();
}

bool Desktop::takeFullScreenshot()
{
    if (m_lockScreen && m_lockScreen->isEngaged())
        return false; // e.g. a delayed knipsel: nothing is captured on a locked screen
    // Knipprogramma "Volledig scherm": capture the whole primary screen without a selection
    if (m_snipFlowActive)
        return m_snipFlowFull; // joins a running full-screen capture, like takeScreenshot()
    m_snipFlowActive = true;
    m_snipFlowFull = true;
    const quint64 flow = ++m_snipFlowId;
    hidePopups();
    QTimer::singleShot(140, this, [this, flow] {
        if (flow != m_snipFlowId)
            return;
        captureScreen([this, flow](const QPixmap &pm, const QString &error) {
            if (flow != m_snipFlowId)
                return;
            if (pm.isNull())
                finishSnipFlow(false, error);
            else
                deliverSnip(pm);
        });
    });
    return true;
}

void Desktop::finishSnipFlow(bool captured, const QString &error)
{
    m_snipFlowActive = false;
    m_snipForText = false;
    m_snipOverlay.clear();
    const QList<QPointer<SnippingToolApp>> requesters = m_snipRequesters;
    m_snipRequesters.clear();
    for (const QPointer<SnippingToolApp> &sn : requesters) {
        if (sn)
            sn->snipRequestFinished(captured, error);
    }
    // A Knipprogramma in its own process hid itself as well and waits for this signal
    ShellIpc::broadcastSnipFinished(captured, error);
    if (!error.isEmpty())
        showToast(QStringLiteral("Knipprogramma"), error);
}

void Desktop::cancelSnipFlow()
{
    if (!m_snipFlowActive)
        return;
    ++m_snipFlowId; // a capture or selection still running is ignored from now on
    if (SnipOverlay *ov = m_snipOverlay.data()) {
        ov->hide();
        ov->deleteLater();
    }
    finishSnipFlow(false);
}

void Desktop::deliverSnip(const QPixmap &snip)
{
    QApplication::clipboard()->setPixmap(snip);
    const bool keep = QSettings("Arento", "ArentoOS").value("snip/autoSave", true).toBool();
    // Without saving: a temporary file, only to hand the knipsel to the Knipprogramma
    const QString temporary = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/knipsels";
    AppTools::removeOldFiles(temporary);
    const QString file = saveSnip(snip, keep ? QString() : temporary);
    finishSnipFlow(true);
    // Only hand the file to the Knipprogramma process when it exists; otherwise the
    // in-shell window opens with the knipsel itself.
    openSnippingTool(snip, file);
    showToast("Knipprogramma", !file.isEmpty() ? "Knipsel gekopieerd & geopend om te annoteren."
                                               : "Knipsel gekopieerd en geopend; opslaan in Schermafbeeldingen is mislukt.");
}

QString Desktop::saveSnip(const QPixmap &snip, const QString &folder)
{
    const QString dir = !folder.isEmpty() ? folder : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/Schermafbeeldingen";
    QDir().mkpath(dir);
    // A path of its own per knipsel (two captures within one second do not overwrite each
    // other), written through QSaveFile: the path is only handed on once the PNG is complete
    const QString file = SnippingToolApp::uniqueSnipPath(dir, QDateTime::currentDateTime());
    return SnippingToolApp::saveSnipPng(snip, file) ? file : QString();
}

void Desktop::saveScreenshot()
{
    if (m_snipFlowActive || (m_lockScreen && m_lockScreen->isEngaged()))
        return;
    captureScreen([this](const QPixmap &pm, const QString &error) {
        if (m_lockScreen && m_lockScreen->isEngaged())
            return; // locked while the capture ran
        if (pm.isNull()) {
            showToast("Schermafbeelding", error);
            return;
        }
        QApplication::clipboard()->setPixmap(pm);
        showToast("Schermafbeelding", !saveSnip(pm).isEmpty()
                      ? "Opgeslagen in Afbeeldingen \u203A Schermafbeeldingen."
                      : "Gekopieerd naar het klembord; opslaan in Schermafbeeldingen is mislukt.");
    });
}

void Desktop::copyActiveWindowScreenshot()
{
    if (m_snipFlowActive || (m_lockScreen && m_lockScreen->isEngaged()))
        return;
    QRect window;
    if (const unsigned long xid = activeExternalWindow())
        window = m_x11->frameGeometry(xid);
    else if (const WinWindow *win = m_windows.value(m_activeWindowId, nullptr); win && win->isVisible())
        window = QRect(win->mapToGlobal(QPoint(0, 0)), win->size());
    QScreen *scr = QGuiApplication::screenAt(window.center());
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    if (!scr)
        return;
    const QRect screenRect = scr->geometry();
    // No window: the whole screen, like Windows
    const QRect part = window.isValid() ? window.intersected(screenRect) : screenRect;
    captureScreen([this, part, screenRect](const QPixmap &pm, const QString &error) {
        if (m_lockScreen && m_lockScreen->isEngaged())
            return;
        if (pm.isNull() || part.isEmpty()) {
            showToast("Schermafbeelding", error.isEmpty() ? QStringLiteral("Het venster staat buiten het scherm.") : error);
            return;
        }
        const qreal scale = qreal(pm.width()) / screenRect.width();
        const QRect r = part.translated(-screenRect.topLeft());
        QApplication::clipboard()->setPixmap(pm.copy(QRect(qRound(r.x() * scale), qRound(r.y() * scale),
                                                           qRound(r.width() * scale), qRound(r.height() * scale))));
        showToast("Schermafbeelding", "Het actieve venster staat op het klembord.");
    }, scr);
}

void Desktop::showProjectMenu()
{
    const bool wasOpen = m_quickSettings->isVisible();
    toggleQuickSettings();
    if (!wasOpen && m_quickSettings->isVisible())
        m_quickSettings->showProjectPage();
}

// Win+K
void Desktop::connectWirelessDisplay()
{
    if (!QStandardPaths::findExecutable("gnome-network-displays").isEmpty()) {
        QProcess::startDetached("gnome-network-displays", {});
        return;
    }
    AsyncProc::run("flatpak", {"info", "org.gnome.NetworkDisplays"}, this, [this](int code, const QString &, const QString &) {
        if (code == 0)
            QProcess::startDetached("flatpak", {"run", "org.gnome.NetworkDisplays"});
        else
            showToast("Draadloos beeldscherm", "Hiervoor is de gratis app Netwerkschermen nodig. Zoek in de Arento Store naar 'Network Displays'.");
    }, 4000);
}

// Win+Ctrl+Shift+B: a frozen or garbled picture is usually the compositor
void Desktop::restartGraphics()
{
    if (!DisplayBackend::isWayland())
        QProcess::startDetached("pkill", {"-USR1", "-x", "picom"}); // starts all its effects again
    QApplication::beep();
    for (QWidget *w : QApplication::topLevelWidgets())
        w->update();
}

void Desktop::nextKeyboardLayout()
{
    const QString name = m_langPopup->activateNext();
    if (!name.isEmpty() && m_osd)
        m_osd->showState("\u2328", name, size());
}

void Desktop::toggleScreenReader()
{
    if (!Accessibility::screenReaderAvailable()) {
        showToast("Verteller", "Verteller heeft het pakket 'orca' nodig.");
        return;
    }
    const bool on = !Accessibility::screenReaderEnabled();
    Accessibility::setScreenReader(on);
    showToast("Verteller", on ? "Verteller staat aan." : "Verteller staat uit.");
}

void Desktop::openSnippingTool(const QPixmap &initialSnip, const QString &snipFile)
{
    // The process gets the knipsel as the file that was just saved in Schermafbeeldingen
    if ((initialSnip.isNull() || !snipFile.isEmpty())
        && AppProcess::launch("snip", snipFile.isEmpty() ? QStringList() : QStringList{snipFile}))
        return;
    auto *sn = new SnippingToolApp(initialSnip);
    sn->setDarkTheme(m_dark);
    connect(sn, &SnippingToolApp::newSnipRequested, this, [this, sn](bool fullScreen) {
        // The window hid itself for the grab; finishSnipFlow() shows it again
        if (fullScreen ? takeFullScreenshot() : takeScreenshot())
            m_snipRequesters.append(QPointer<SnippingToolApp>(sn));
        else
            sn->snipRequestFinished(false, QStringLiteral("De schermopname kan nu niet worden gemaakt. Probeer het opnieuw."));
    });
    connect(sn, &SnippingToolApp::snipRequestCancelled, this, &Desktop::cancelSnipFlow);
    connect(sn, &SnippingToolApp::toastRequested, this, &Desktop::showToast);
    openWindow("snip", "Knipprogramma", sn, QSize(860, 580));
}

void Desktop::showToast(const QString &title, const QString &message)
{
    showNotificationToast(title, message, 0);
}

void Desktop::activateNotification(uint dbusId, const QString &appName)
{
    hidePopups();
    if (m_toasts)
        m_toasts->remove(dbusId);
    const ActiveNotification n = m_dbusNotify ? m_dbusNotify->notification(dbusId) : ActiveNotification();
    for (int i = 0; i + 1 < n.actions.size(); i += 2) {
        if (n.actions.at(i) == QLatin1String("default")) {
            m_dbusNotify->invokeAction(dbusId, n.actions.at(i)); // the app opens what it is about
            return;
        }
    }
    if (m_calendarPopup)
        m_calendarPopup->removeNotification(dbusId);
    if (m_dbusNotify)
        m_dbusNotify->dismissNotification(dbusId);
    // Without such an action: bring the app itself to the front, or start it
    DesktopAppEntry entry;
    for (const DesktopAppEntry &app : AppIndex::allApps()) {
        const QString base = QFileInfo(app.desktopFile).completeBaseName();
        if ((!n.desktopEntry.isEmpty() && base.compare(n.desktopEntry, Qt::CaseInsensitive) == 0)
            || app.name.compare(appName, Qt::CaseInsensitive) == 0) {
            entry = app;
            break;
        }
    }
    if (entry.desktopFile.isEmpty())
        return;
    if (m_x11) {
        for (const ExternalWindow &w : m_x11->windows()) {
            if (AppIndex::matchesWmClass(entry, w.wmClass)) {
                m_x11->activateWindow(w.xid);
                return;
            }
        }
    }
    AppIndex::launchApp(entry);
}

void Desktop::showNotificationToast(const QString &title, const QString &message, uint dbusId)
{
    if (!m_toasts) return;
    // Notification contents must never appear on top of the lock screen
    if (m_lockScreen && m_lockScreen->isEngaged()) {
        if (m_dbusNotify)
            m_lockScreen->setNotifications(m_dbusNotify->activeApps());
        return;
    }
    // Quiet during a film, game or presentation: the notification is kept in the list
    if (dbusId > 0 && m_idle
        && SettingsPro::shouldAutoEnableDnd(SettingsPro::loadDndAutoRules(), {m_shareOverlay && m_shareOverlay->isVisible(), false, m_idle->activeWindowFullscreen(), false}))
        return;
    QSettings cfg("Arento", "ArentoOS");
    if (!cfg.value("notifications/enabled", true).toBool() || cfg.value("notifications/dnd", false).toBool()
        || DbusNotificationServer::isDndScheduleActive())
        return;
    if (A11yI18n::isVisualSoundFlashEnabled())
        Assist::flashScreen();
    ToastInfo info;
    info.id = dbusId;
    info.title = title;
    info.body = message;
    if (dbusId > 0 && m_dbusNotify) {
        const ActiveNotification n = m_dbusNotify->notification(dbusId);
        info.app = n.appName;
        info.icon = notificationIcon(n);
        info.buttons = DbusNotificationServer::buttons(n);
        if (info.body == info.app)
            info.body.clear(); // the name is already at the top
    }
    m_toasts->add(info);
}

void Desktop::openNotepad()
{
    if (AppProcess::launch("notepad"))
        return;
    auto *np = new NotepadAppV2;
    np->setDarkTheme(m_dark);
    openWindow("notepad", "Kladblok", np, QSize(840, 560));
}

void Desktop::openCalculator()
{
    if (AppProcess::launch("calculator"))
        return;
    auto *cc = new CalculatorAppV2;
    cc->setDarkTheme(m_dark);
    openWindow("calculator", "Rekenmachine", cc, QSize(390, 540));
}

void Desktop::openStickyNotes()
{
    if (AppProcess::launch("sticky"))
        return;
    auto *sn = new StickyNotesApp;
    sn->setDarkTheme(m_dark);
    openWindow("sticky", "Plaknotities", sn, QSize(440, 540));
}

void Desktop::openSoundRecorder()
{
    if (AppProcess::launch("recorder"))
        return;
    auto *sr = new SoundRecorderApp;
    sr->setDarkTheme(m_dark);
    openWindow("recorder", "Geluidsrecorder", sr, QSize(560, 440));
}

void Desktop::openDiskManager()
{
    if (AppProcess::launch("disks"))
        return;
    auto *dm = new DiskManagerApp;
    dm->setDarkTheme(m_dark);
    openWindow("disks", "Schijfbeheer", dm, QSize(780, 520));
}

void Desktop::openCamera()
{
    if (AppProcess::launch("camera"))
        return;
    auto *cam = new CameraApp;
    cam->setDarkTheme(m_dark);
    openWindow("camera", "Camera", cam, QSize(640, 480));
}

void Desktop::openDriverManager()
{
    if (AppProcess::launch("drivers"))
        return;
    auto *drv = new DriverManagerApp;
    drv->setDarkTheme(m_dark);
    openWindow("drivers", "Stuurprogrammabeheer", drv, QSize(800, 560));
}

void Desktop::openSecurityCenter()
{
    if (AppProcess::launch("security"))
        return;
    auto *sec = new SecurityCenterApp;
    sec->setDarkTheme(m_dark);
    openWindow("security", "Arento Beveiliging", sec, QSize(860, 580));
}

void Desktop::openAboutDialog()
{
    auto *about = new QWidget;
    about->setObjectName("aboutArento");
    auto *vl = new QVBoxLayout(about);
    vl->setContentsMargins(28, 22, 28, 18);
    vl->setSpacing(6);
    auto line = [about, vl](const QString &text, const QString &style = QString()) {
        auto *l = new QLabel(text, about);
        l->setWordWrap(true);
        l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        l->setStyleSheet(style);
        vl->addWidget(l);
    };
    line(QStringLiteral("Arento OS"), QStringLiteral("font-size: 26px; font-weight: 600;"));
    auto *rule = new QFrame(about);
    rule->setFrameShape(QFrame::HLine);
    vl->addWidget(rule);
    line(QStringLiteral("Versie " ARENTO_VERSION));
    line(QStringLiteral("Basis: %1").arg(QSysInfo::prettyProductName()));
    line(QStringLiteral("Kernel %1").arg(QSysInfo::kernelVersion()));
    vl->addSpacing(14);
    line(QStringLiteral("Vrije software onder de GNU General Public License v3."));
    line(QStringLiteral("Dit product is in licentie gegeven aan: %1").arg(UserAccount::displayName()));
    vl->addStretch();
    auto *ok = new QPushButton(QStringLiteral("OK"), about);
    ok->setFixedSize(100, 30);
    ok->setDefault(true);
    vl->addWidget(ok, 0, Qt::AlignRight);
    connect(ok, &QPushButton::clicked, about, [about] {
        for (QWidget *p = about->parentWidget(); p; p = p->parentWidget()) {
            if (auto *win = qobject_cast<WinWindow *>(p)) {
                if (!win->closeHostTab(about)) // merged with another app: only this tab goes
                    emit win->closeRequested(win->id());
                return;
            }
        }
    });
    openWindow("winver", "Info over Arento OS", about, QSize(460, 360));
}

void Desktop::openEventViewer()
{
    if (AppProcess::launch("eventviewer"))
        return;
    auto *ev = new EventViewerApp;
    ev->setDarkTheme(m_dark);
    openWindow("eventviewer", "Logboeken", ev, QSize(880, 560));
}

void Desktop::openDeviceManager()
{
    if (AppProcess::launch("devicemanager"))
        return;
    auto *dm = new DeviceManagerApp;
    dm->setDarkTheme(m_dark);
    openWindow("devicemanager", "Apparaatbeheer", dm, QSize(780, 540));
}

void Desktop::openAiAssistant()
{
    if (AppProcess::launch("ai"))
        return;
    auto *ai = new ArentoAiApp;
    ai->setDarkTheme(m_dark);
    connect(ai, &ArentoAiApp::systemActionRequested, this, &Desktop::runSystemAction);
    openWindow("ai", "Arento AI", ai, QSize(560, 520));
}

void Desktop::openMediaPlayer(const QString &path)
{
    if (AppProcess::launch("mediaplayer", path.isEmpty() ? QStringList() : QStringList{path}))
        return;
    auto *mp = new MediaPlayerApp(path);
    mp->setDarkTheme(m_dark);
    openWindow("mediaplayer", "Mediaspeler", mp, QSize(860, 540));
}

void Desktop::openAppWithFiles(const QString &appId, const QStringList &files)
{
    // Kladblok, Paint en Mediaspeler openen het bestand in een eigen proces.
    if (AppProcess::launch(appId, files))
        return;
    if (appId == "notepad") {
        auto *np = new NotepadAppV2;
        np->setDarkTheme(m_dark);
        for (const QString &f : files)
            np->openFile(f);
        openWindow("notepad", "Kladblok", np, QSize(840, 560));
    } else if (appId == "photos") {
        openPhotoViewer(files.value(0));
    } else if (appId == "paint") {
        auto *pa = new PaintApp;
        pa->setDarkTheme(m_dark);
        if (!files.isEmpty() && !pa->openImage(files.first())) {
            delete pa; // never shown: no empty document for a file that did not open
            showToast("Paint", "Paint kan de afbeelding niet openen.");
            return;
        }
        openWindow("paint", "Paint", pa, QSize(980, 640));
    } else if (appId == "mediaplayer") {
        auto *mp = new MediaPlayerApp(files.value(0));
        mp->setDarkTheme(m_dark);
        for (int i = 1; i < files.size(); ++i)
            mp->openMediaFile(files.at(i));
        openWindow("mediaplayer", "Mediaspeler", mp, QSize(860, 540));
    }
}

void Desktop::openServicesManager()
{
    if (AppProcess::launch("services"))
        return;
    auto *sv = new ServicesApp;
    sv->setDarkTheme(m_dark);
    openWindow("services", "Services", sv, QSize(880, 560));
}

void Desktop::openRdpClient()
{
    if (AppProcess::launch("rdp"))
        return;
    auto *rd = new RdpClientApp;
    rd->setDarkTheme(m_dark);
    openWindow("rdp", "Verbinding met extern bureaublad", rd, QSize(720, 460));
}

void Desktop::openPhoneLink()
{
    if (AppProcess::launch("phonelink"))
        return;
    auto *pl = new PhoneLinkApp;
    pl->setDarkTheme(m_dark);
    openWindow("phonelink", "Telefoonkoppeling", pl, QSize(680, 440));
}

void Desktop::openFeedbackHub()
{
    if (AppProcess::launch("feedback"))
        return;
    auto *fb = new FeedbackHubApp;
    fb->setDarkTheme(m_dark);
    openWindow("feedback", "Feedback-hub", fb, QSize(660, 500));
}

void Desktop::openTipsApp()
{
    if (AppProcess::launch("tips"))
        return;
    auto *tp = new TipsApp;
    tp->setDarkTheme(m_dark);
    connect(tp, &TipsApp::actionRequested, this, &Desktop::runSystemAction);
    openWindow("tips", "Aan de slag — Tips", tp, QSize(780, 520));
}

void Desktop::openWeatherApp()
{
    if (AppProcess::launch("weather"))
        return;
    auto *wt = new WeatherApp;
    wt->setDarkTheme(m_dark);
    openWindow("weather", "Weer", wt, QSize(620, 480));
}

void Desktop::openContactsApp()
{
    if (AppProcess::launch("contacts"))
        return;
    auto *ct = new ContactsApp;
    ct->setDarkTheme(m_dark);
    openWindow("contacts", "Contacten", ct, QSize(680, 460));
}

void Desktop::openMapsApp()
{
    if (AppProcess::launch("maps"))
        return;
    auto *mp = new MapsApp;
    mp->setDarkTheme(m_dark);
    openWindow("maps", "Kaarten", mp, QSize(680, 480));
}

void Desktop::openCrashReporter()
{
    if (AppProcess::launch("crashes"))
        return;
    auto *cr = new CrashReporterApp;
    cr->setDarkTheme(m_dark);
    openWindow("crashes", "Crash-rapportage", cr, QSize(740, 480));
}

void Desktop::openMailApp()
{
    if (AppProcess::launch("mail"))
        return;
    auto *ml = new MailApp;
    ml->setDarkTheme(m_dark);
    openWindow("mail", "Mail & Agenda", ml, QSize(680, 480));
}

bool Desktop::runSystemAction(const QString &act)
{
    if (act == "snip")
        return takeScreenshot();
    if (act == "snip_full")
        return takeFullScreenshot();
    if (act == "dark_on")            applyGlobalTheme(true);
    else if (act == "dark_off")      applyGlobalTheme(false);
    else if (act == "snaplayouts") {
        {
            toggleSnapPicker();
        }
    }
    else if (act == "lock")          lockScreen();
    // Modal: run after returning, so a D-Bus caller of ApplySetting gets its answer at once
    else if (act == "colorpicker")   QTimer::singleShot(0, this, &Desktop::openColorPicker);
    else if (act == "magnifier")     { if (m_magnifier) m_magnifier->toggleOpen(); }
    else if (act == "osk")           { if (m_osk) m_osk->toggleOpen(size()); }
    else if (act == "snip_cancel")   cancelSnipFlow();
    else if (act == "security")      openSecurityCenter();
    else if (act == "drivers")       openDriverManager();
    else if (act == "taskmgr")       openTaskManager();
    else if (act == "winver")        openAboutDialog();
    else if (act == "eventviewer")   openEventViewer();
    else if (act == "devicemanager") openDeviceManager();
    else if (act == "ai")            openAiAssistant();
    else if (act == "mediaplayer")   openMediaPlayer();
    else if (act == "services")      openServicesManager();
    else if (act == "rdp")           openRdpClient();
    else if (act == "phonelink")     openPhoneLink();
    else if (act == "feedback")      openFeedbackHub();
    else if (act == "tips")          openTipsApp();
    else if (act == "weather")       openWeatherApp();
    else if (act == "contacts")      openContactsApp();
    else if (act == "maps")          openMapsApp();
    else if (act == "crashes")       openCrashReporter();
    else if (act == "mail")          openMailApp();
    else if (act == "oobe")          openOobeWizard();
    return true;
}

void Desktop::openTerminal(const QString &dir)
{
    if (AppProcess::launch("terminal", {}, dir))
        return;
    auto *trm = new ArentoTerminalApp(dir);
    trm->setDarkTheme(m_dark);
    openWindow("terminal", "Arento Terminal", trm, QSize(840, 520));
}

void Desktop::launchPinnedApp(const QString &appId)
{
    hidePopups();
    if (appId.startsWith(QLatin1String("path:"))) {
        const QFileInfo target(appId.mid(5));
        if (!target.exists())
            showToast(target.fileName(), "Dit bestand of deze map bestaat niet meer.");
        else if (target.isDir())
            openExplorerAt(target.filePath());
        else
            QProcess::startDetached("xdg-open", {target.filePath()});
        return;
    }
    if (AppIndex::isInstalledAppId(appId)) {
        const DesktopAppEntry app = AppIndex::appForPinId(appId);
        if (app.desktopFile.isEmpty())
            showToast(AppIndex::nameForPinId(appId), "Deze app is niet meer ge\u00EFnstalleerd.");
        else
            AppIndex::launchApp(app);
        return;
    }
    if (appId == "explorer")
        openExplorerAt();
    else if (appId == "thispc")
        openExplorerAt("thispc://");
    else if (appId == "trash") {
        const QString trashDir = QDir::homePath() + "/.local/share/Trash/files";
        QDir().mkpath(trashDir);
        openExplorerAt(trashDir);
    } else if (appId == "settings")
        openSettings();
    else if (appId == "notepad")
        openNotepad();
    else if (appId == "calculator")
        openCalculator();
    else if (appId == "taskmgr")
        openTaskManager();
    else if (appId == "store")
        openArentoStore();
    else if (appId == "onlyoffice") {
        AsyncProc::run("flatpak", {"info", "org.onlyoffice.desktopeditors"}, this,
                       [this](int code, const QString &, const QString &) {
            if (code == 0)
                QProcess::startDetached("flatpak", {"run", "org.onlyoffice.desktopeditors"});
            else
                openArentoStore();
        }, 1000);
    } else if (appId == "photos")
        openPhotoViewer();
    else if (appId == "paint")
        openPaint();
    else if (appId == "clock")
        openClock();
    else if (appId == "sticky")
        openStickyNotes();
    else if (appId == "recorder")
        openSoundRecorder();
    else if (appId == "disks")
        openDiskManager();
    else if (appId == "camera")
        openCamera();
    else if (appId == "drivers")
        openDriverManager();
    else if (appId == "security")
        openSecurityCenter();
    else if (appId == "winver")
        openAboutDialog();
    else if (appId == "eventviewer")
        openEventViewer();
    else if (appId == "devicemanager")
        openDeviceManager();
    else if (appId == "ai")
        openAiAssistant();
    else if (appId == "mediaplayer")
        openMediaPlayer();
    else if (appId == "services")
        openServicesManager();
    else if (appId == "rdp")
        openRdpClient();
    else if (appId == "phonelink")
        openPhoneLink();
    else if (appId == "feedback")
        openFeedbackHub();
    else if (appId == "tips")
        openTipsApp();
    else if (appId == "weather")
        openWeatherApp();
    else if (appId == "contacts")
        openContactsApp();
    else if (appId == "maps")
        openMapsApp();
    else if (appId == "crashes")
        openCrashReporter();
    else if (appId == "mail")
        openMailApp();
    else if (appId == "oobe")
        openOobeWizard();
    else if (appId == "lock")
        lockScreen();
    else if (appId == "snip")
        openSnippingTool();
    else if (appId == "browser")
        launchDefaultBrowser();
    else if (appId == "terminal")
        openTerminal();
}

void Desktop::setBackgroundColor(const QString &hexColor)
{
    m_bgColor = hexColor;
    m_wallpaper = QPixmap();
    // A color choice also replaces the default picture, so a desktop switch keeps the color
    m_defaultWallpaper = QPixmap();
    Acrylic::updateBackdrop(m_wallpaper, QColor(m_bgColor), size());
    update();
    syncBackdrops();
    m_taskbar->update();
    for (auto *tb : m_secondaryTaskbars) tb->update();
    for (auto *win : m_windows) win->update();
}

void Desktop::setWallpaper(const QString &imagePath)
{
    QPixmap pm(imagePath);
    if (!pm.isNull()) {
        m_wallpaper = pm;
        m_wallpaperFit = QSettings("Arento", "ArentoOS").value("desktop/wallpaperFit").toString();
        if (!m_switchingDesktopWallpaper)
            m_defaultWallpaper = pm;
        syncBackdrops();
        Acrylic::updateBackdrop(m_wallpaper, QColor(m_bgColor), size());
        update();
        m_taskbar->update();
        for (auto *tb : m_secondaryTaskbars) tb->update();
        for (auto *win : m_windows) win->update();
    }
}

void Desktop::connectSecondaryTaskbarSignals(Taskbar *tb)
{
    connect(tb, &Taskbar::startClicked, this, &Desktop::toggleStartMenu);
    connect(tb, &Taskbar::startContextMenuRequested, this, &Desktop::showWinXMenu);
    connect(tb, &Taskbar::searchClicked, this, &Desktop::toggleSearchPopup);
    connect(tb, &Taskbar::taskViewClicked, this, &Desktop::showTaskView);
    connect(tb, &Taskbar::pinnedAppClicked, this, &Desktop::launchPinnedApp);
    connect(tb, &Taskbar::pinnedAppsChanged, this, [this, tb] {
        m_taskbar->reloadPinnedApps();
        for (auto *other : m_secondaryTaskbars) {
            if (other != tb) other->reloadPinnedApps();
        }
    });
    connect(tb, &Taskbar::clockClicked, this, &Desktop::toggleCalendar);
    connect(tb, &Taskbar::showDesktopClicked, this, &Desktop::toggleShowDesktop);
    connect(tb, &Taskbar::windowClicked, this, &Desktop::onTaskbarWindowClicked);
    connect(tb, &Taskbar::closeWindowRequested, this, &Desktop::closeWindow);
    connect(tb, &Taskbar::taskManagerRequested, this, &Desktop::openTaskManager);
    connect(tb, &Taskbar::taskbarSettingsRequested, this, &Desktop::openSettings);
    connect(tb, &Taskbar::externalWindowClicked, this, [this](unsigned long xid) {
        if (!m_x11) return;
        if (m_extSnapGroups.contains(xid))
            m_x11->toggleWindow(m_extSnapGroups.value(xid));
        m_x11->toggleWindow(xid);
    });
    connect(tb, &Taskbar::endExternalTaskRequested, this, [this](unsigned long xid) {
        if (m_x11) m_x11->killWindow(xid);
    });
    connect(tb, &Taskbar::closeExternalWindowRequested, this, [this](unsigned long xid) {
        if (m_x11) m_x11->closeWindow(xid);
    });
}

void Desktop::syncBackdrops()
{
    if (!DisplayBackend::isWayland() && !DisplayBackend::isX11())
        return;
    QScreen *primary = QGuiApplication::primaryScreen();
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (auto it = m_backdrops.begin(); it != m_backdrops.end();) {
        if (!screens.contains(it.key()) || it.key() == primary) {
            it.value()->hide();
            it.value()->deleteLater();
            it = m_backdrops.erase(it);
        } else {
            ++it;
        }
    }
    const QSettings cfg("Arento", "ArentoOS");
    for (QScreen *screen : screens) {
        if (screen == primary)
            continue;
        auto *backdrop = static_cast<ScreenBackdrop *>(m_backdrops.value(screen));
        const bool created = !backdrop;
        if (created) {
            backdrop = new ScreenBackdrop;
            backdrop->setWindowTitle("Bureaublad");
            m_backdrops.insert(screen, backdrop);
            DisplayBackend::LayerSurfaceConfig layer;
            layer.role = DisplayBackend::LayerRole::Background;
            layer.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
            layer.exclusiveZone = -1;
            layer.scope = QStringLiteral("arento-backdrop");
            layer.screen = screen;
            DisplayBackend::configureLayerSurface(backdrop, layer);
            connect(screen, &QScreen::geometryChanged, backdrop, [this](const QRect &) { syncBackdrops(); });
        }
        const QPixmap own(cfg.value("desktop/screenWallpaper_" + screen->name()).toString());
        backdrop->picture = own.isNull() || m_wallpaperFit == QLatin1String("span") ? m_wallpaper : own;
        backdrop->fit = m_wallpaperFit;
        backdrop->back = QColor(m_bgColor);
        backdrop->setGeometry(screen->geometry());
        if (created)
            backdrop->show();
        backdrop->update();
    }
}

void Desktop::syncMonitorTaskbars()
{
    syncBackdrops();
    QScreen *primary = QGuiApplication::primaryScreen();
    if (primary)
        m_taskbar->setScreenGeometry(primary->geometry());

    const QList<QScreen *> screens = QGuiApplication::screens();
    // Remove taskbars for disconnected screens or if disabled
    for (auto it = m_secondaryTaskbars.begin(); it != m_secondaryTaskbars.end(); ) {
        if (!m_showTaskbarAllMonitors || !screens.contains(it.key()) || it.key() == primary) {
            it.value()->hide();
            it.value()->deleteLater();
            it = m_secondaryTaskbars.erase(it);
        } else {
            ++it;
        }
    }

    if (!m_showTaskbarAllMonitors) {
        restoreMonitorLayoutForCurrentTopology();
        return;
    }

    const auto mmMode = m_taskbarOnlyThisScreen
                            ? Taskbar::MultiMonitorMode::OnlyThisScreen
                            : Taskbar::MultiMonitorMode::AllScreens;
    const QSettings cfg("Arento", "ArentoOS");
    const bool centered = cfg.value("taskbar/centered", true).toBool();

    for (QScreen *scr : screens) {
        if (!scr || scr == primary)
            continue;
        Taskbar *tb = m_secondaryTaskbars.value(scr, nullptr);
        const QRect sg = scr->geometry();
        if (!tb) {
            tb = new Taskbar(nullptr);
            tb->setSecondaryMonitor(true);
            tb->setDarkTheme(m_dark);
            tb->setCentered(centered);
            tb->setCompactMode(m_taskbar->compactMode());
            tb->setAutoHide(m_taskbar->autoHide());
            tb->setShowSeconds(m_taskbar->showSeconds());
            tb->setMultiMonitorMode(mmMode);
            tb->setScreenGeometry(sg);
            tb->setGeometry(sg.x(), sg.y() + sg.height() - tb->height(), sg.width(), tb->height());

            DisplayBackend::LayerSurfaceConfig lcfg;
            lcfg.role = DisplayBackend::LayerRole::Panel;
            lcfg.anchors = DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
            lcfg.exclusiveZone = tb->autoHide() ? 0 : tb->height();
            lcfg.scope = QStringLiteral("arento-taskbar-secondary");
            lcfg.screen = scr;
            DisplayBackend::configureLayerSurface(tb, lcfg);

            // Sync currently open windows
            for (auto wit = m_windows.cbegin(); wit != m_windows.cend(); ++wit) {
                tb->addWindow(wit.key(), m_windowAppIds.value(wit.key()), wit.value()->title());
                tb->updateWindowGeometry(wit.key(), QRect(wit.value()->mapToGlobal(QPoint(0, 0)), wit.value()->size()));
            }
            tb->setActiveWindow(m_activeWindowId);
            if (m_x11)
                tb->setExternalWindows(m_x11->windows(), m_x11->activeWindowXid());

            connectSecondaryTaskbarSignals(tb);
            connect(scr, &QScreen::geometryChanged, tb, [this](const QRect &) { syncMonitorTaskbars(); });
            tb->show();
            m_secondaryTaskbars.insert(scr, tb);
        } else {
            tb->setMultiMonitorMode(mmMode);
            tb->setScreenGeometry(sg);
            tb->setGeometry(sg.x(), sg.y() + sg.height() - tb->height(), sg.width(), tb->height());
            DisplayBackend::updateExclusiveZone(tb, tb->autoHide() ? 0 : tb->height());
        }
    }
    restoreMonitorLayoutForCurrentTopology();
}

void Desktop::saveCurrentMonitorLayout()
{
    QList<QRect> geoms;
    for (QScreen *s : QGuiApplication::screens()) {
        if (s) geoms << s->geometry();
    }
    const QString sig = DisplayBackend::monitorTopologySignature(geoms);
    if (sig.isEmpty()) return;
    QMap<QString, QRect> rects;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        rects.insert(QString("%1_%2").arg(m_windowAppIds.value(it.key())).arg(it.key()), it.value()->geometry());
    }
    DisplayBackend::saveWindowLayoutForTopology(sig, rects);
}

void Desktop::restoreMonitorLayoutForCurrentTopology()
{
    QList<QRect> geoms;
    for (QScreen *s : QGuiApplication::screens()) {
        if (s) geoms << s->geometry();
    }
    const QString sig = DisplayBackend::monitorTopologySignature(geoms);
    if (sig.isEmpty()) return;
    if (!m_lastTopologySig.isEmpty() && m_lastTopologySig != sig) {
        // Save previous topology before switching, then restore saved rects for the new topology
        QMap<QString, QRect> prevRects;
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it)
            prevRects.insert(QString("%1_%2").arg(m_windowAppIds.value(it.key())).arg(it.key()), it.value()->geometry());
        DisplayBackend::saveWindowLayoutForTopology(m_lastTopologySig, prevRects);

        const auto saved = DisplayBackend::loadWindowLayoutForTopology(sig);
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            const QString key = QString("%1_%2").arg(m_windowAppIds.value(it.key())).arg(it.key());
            if (saved.contains(key))
                it.value()->setGeometry(saved.value(key));
        }
    }
    m_lastTopologySig = sig;
}

void Desktop::applyMultiMonitorSettings(bool showOnAll, bool onlyThisScreen)
{
    m_showTaskbarAllMonitors = showOnAll;
    m_taskbarOnlyThisScreen = onlyThisScreen;
    const auto mode = onlyThisScreen ? Taskbar::MultiMonitorMode::OnlyThisScreen
                                     : Taskbar::MultiMonitorMode::AllScreens;
    m_taskbar->setMultiMonitorMode(mode);
    syncMonitorTaskbars();
    showToast("Taakbalk", onlyThisScreen
                              ? "Per-monitor filter: alleen vensters op dat scherm."
                              : "Per-monitor filter: alle vensters op alle schermen.");
}

void Desktop::applyMicaMode(int mode)
{
    m_micaMode = mode;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        const QString appId = m_windowAppIds.value(it.key());
        Acrylic::Material mat = Acrylic::Material::Mica;
        if (mode == 2) mat = Acrylic::Material::Solid;
        else if (mode == 1 || appId == "explorer" || appId == "settings") mat = Acrylic::Material::MicaAlt;
        it.value()->setMaterial(mat);
    }
}

void Desktop::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!m_wallpaper.isNull()) {
        paintScreenWallpaper(p, m_wallpaper, QRect(mapToGlobal(QPoint(0, 0)), size()), m_wallpaperFit, QColor(m_bgColor));
    } else {
        const QColor base(m_bgColor);
        QRadialGradient bg(width() * 0.5, height() * 0.45, qMax(width(), height()) * 0.85);
        bg.setColorAt(0.0, base.lighter(135));
        bg.setColorAt(0.45, base.darker(140));
        bg.setColorAt(1.0, base.darker(290));
        p.fillRect(rect(), bg);
    }

    if (m_selecting && !m_selRect.isNull()) {
        p.setPen(QPen(QColor(0, 120, 215, 220), 1));
        p.setBrush(QColor(0, 120, 215, 65));
        p.drawRect(m_selRect);
    }
}

void Desktop::placeChildren()
{
    const int h = m_taskbar->height();
    const QRect workArea(0, 0, width(), height() - h);
    m_iconArea->setGeometry(workArea);
    layoutDesktopIcons();
    if (m_taskbar->isWindow()) {
        const QRect pg = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry() : geometry();
        m_taskbar->setGeometry(pg.x(), pg.y() + pg.height() - h, pg.width(), h);
        DisplayBackend::updateExclusiveZone(m_taskbar, m_taskbar->autoHide() ? 0 : h);
    } else {
        m_taskbar->setGeometry(0, height() - h, width(), h);
    }
    // Popups may be top-level windows (PopupHost): translate desktop-local to global coords.
    auto placePopup = [this](QWidget *p, const QPoint &local) {
        if (p) p->move(p->isWindow() ? mapToGlobal(local) : local);
    };
    placePopup(m_startMenu, QPoint((width() - m_startMenu->width()) / 2,
                                   height() - h - m_startMenu->height() - 10));
    if (m_searchPopup)
        placePopup(m_searchPopup, QPoint((width() - m_searchPopup->width()) / 2,
                                         height() - h - m_searchPopup->height() - 10));
    if (m_widgetsPanel)
        placePopup(m_widgetsPanel, QPoint(12, height() - h - m_widgetsPanel->height() - 10));
    if (m_chevronPopup)
        placePopup(m_chevronPopup, QPoint(width() - 340, height() - h - m_chevronPopup->height() - 10));
    if (m_langPopup)
        placePopup(m_langPopup, QPoint(width() - 310, height() - h - m_langPopup->height() - 10));
    if (m_quickSettings)
        placePopup(m_quickSettings, QPoint(width() - m_quickSettings->width() - 12,
                                           height() - h - m_quickSettings->height() - 10));
    if (m_taskView && m_taskView->isVisible())
        m_taskView->setGeometry(taskViewArea());
    if (m_calendarPopup) {
        m_calendarPopup->fitToHeight(height() - h - 20); // never taller than the work area
        placePopup(m_calendarPopup, QPoint(width() - m_calendarPopup->width() - 12,
                                           height() - h - m_calendarPopup->height() - 10));
    }
    for (auto *win : m_windows)
        win->updateWorkArea(workArea);
    applyTaskbarStrut();
    raiseOverlays();
}

void Desktop::applyTaskbarStrut()
{
    // Only when the taskbar is a child of this full-screen Desktop window (no X11/Wayland top-level,
    // e.g. offscreen): then the strut goes on the Desktop top-level itself. A top-level taskbar
    // carries its own strut (DisplayBackend::updateExclusiveZone in placeChildren()).
    if (!DisplayBackend::isX11() || m_taskbar->isWindow() || !windowHandle() || !isVisible())
        return;
    const int zone = m_taskbar->autoHide() ? 0 : m_taskbar->height();
    const QString key = QString("%1:%2:%3x%4").arg(winId()).arg(zone).arg(width()).arg(height());
    if (key == m_lastStrutKey)
        return;
    if (DisplayBackend::setX11Strut(this, DisplayBackend::AnchorBottom | DisplayBackend::AnchorLeft
                                              | DisplayBackend::AnchorRight, zone))
        m_lastStrutKey = key;
}

void Desktop::raiseOverlays()
{
    for (int pinId : m_pinnedOnTop) {
        if (auto *pw = m_windows.value(pinId, nullptr)) {
            if (pw->isVisible()) pw->raise();
        }
    }
    m_taskbar->raise();
    if (m_startMenu->isVisible())
        m_startMenu->raise();
    if (m_searchPopup && m_searchPopup->isVisible())
        m_searchPopup->raise();
    if (m_widgetsPanel && m_widgetsPanel->isVisible())
        m_widgetsPanel->raise();
    if (m_chevronPopup && m_chevronPopup->isVisible())
        m_chevronPopup->raise();
    if (m_langPopup && m_langPopup->isVisible())
        m_langPopup->raise();
    if (m_quickSettings && m_quickSettings->isVisible())
        m_quickSettings->raise();
    if (m_calendarPopup && m_calendarPopup->isVisible())
        m_calendarPopup->raise();
    if (m_toasts) {
        for (ToastCard *card : m_toasts->cards())
            card->raise();
    }
    if (m_vdeskBar && m_vdeskBar->isVisible() && m_vdeskBar->parentWidget() == this)
        m_vdeskBar->raise();
    if (m_taskView && m_taskView->isVisible())
        m_taskView->raise();
    if (m_altTabOverlay && m_altTabOverlay->isVisible())
        m_altTabOverlay->raise();
    if (m_previewPopup && m_previewPopup->isVisible())
        m_previewPopup->raise();
    if (m_snapPreview && m_snapPreview->isVisible())
        m_snapPreview->raise();
    if (m_snapBar && m_snapBar->isVisible())
        m_snapBar->raise();
    if (m_snapAssist && m_snapAssist->isVisible())
        m_snapAssist->raise();
    if (m_snapDivider && m_snapDivider->isVisible())
        m_snapDivider->raise();
    if (m_desktopHud && m_desktopHud->isVisible())
        m_desktopHud->raise();
    if (m_gameBar && m_gameBar->isVisible())
        m_gameBar->raise();
    if (m_osd && m_osd->isVisible())
        m_osd->raise();
    if (m_lockScreen && m_lockScreen->isEngaged()) {
        if (QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen())
            m_lockScreen->setGeometry(scr->virtualGeometry());
        m_lockScreen->raise();
    }
}

void Desktop::hidePopups()
{
    m_startMenu->hide();
    if (m_searchPopup) m_searchPopup->hide();
    if (m_widgetsPanel) m_widgetsPanel->hide();
    if (m_chevronPopup) m_chevronPopup->hide();
    if (m_langPopup) m_langPopup->hide();
    if (m_quickSettings) m_quickSettings->hide();
    if (m_calendarPopup) m_calendarPopup->hide();
    closeTaskView();
    if (m_vdeskBar) m_vdeskBar->hide();
    if (m_altTabOverlay && m_altTabOverlay->isVisible()) cancelAltTab();
    if (m_snapAssist) m_snapAssist->hide();
    hideAppPreview();
    Acrylic::invalidateLiveRegion();
}

void Desktop::openWindow(const QString &appId, const QString &title, QWidget *content, const QSize &initialSize)
{
    const int id = m_nextWindowId++;
    auto *win = new WinWindow(id, title, content, this);
    win->setProperty("arentoAppId", appId); // read by Taakbeheer to list built-in apps
    win->setDarkTheme(m_dark);
    Acrylic::Material mat = Acrylic::Material::Mica;
    if (m_micaMode == 2) mat = Acrylic::Material::Solid;
    else if (m_micaMode == 1 || appId == "explorer" || appId == "settings") mat = Acrylic::Material::MicaAlt;
    win->setMaterial(mat);
    const QRect workArea(0, 0, width(), height() - m_taskbar->height());
    win->updateWorkArea(workArea);
    // Never larger than the work area, and placed fully inside it (small screens).
    // WinWindow has a minimum size (460 px wide); on a smaller work area that would push the
    // close button off screen, so let the window shrink to the work area there.
    win->setMinimumSize(win->minimumSize().boundedTo(workArea.size()));
    win->resize(initialSize.boundedTo(workArea.size()));
    // resize() honours the window's minimum size, so place it with the size it really got.
    const QSize size = win->size();

    const int offset = ((id - 1) % 6) * 32;
    const int x = qBound(0, qMax(140, (width() - size.width()) / 2 + offset - 40),
                         qMax(0, workArea.width() - size.width()));
    const int y = qBound(0, qMax(24, (workArea.height() - size.height()) / 2 + offset - 30),
                         qMax(0, workArea.height() - size.height()));
    win->move(x, y);

    m_windows.insert(id, win);
    m_windowAppIds.insert(id, appId);
    m_windowDesktop.insert(id, m_currentDesktop);
    m_taskbar->addWindow(id, appId, win->title());
    const QRect globalWinRect(mapToGlobal(win->pos()), win->size());
    m_taskbar->updateWindowGeometry(id, globalWinRect);
    for (auto *tb : m_secondaryTaskbars) {
        tb->addWindow(id, appId, win->title());
        tb->updateWindowGeometry(id, globalWinRect);
    }

    connect(win, &WinWindow::activated, this, &Desktop::activateWindow);
    connect(win, &WinWindow::minimizeRequested, this, &Desktop::minimizeWindow);
    connect(win, &WinWindow::closeRequested, this, &Desktop::closeWindow);
    connect(win, &WinWindow::titleChanged, m_taskbar, &Taskbar::updateWindowTitle);
    connect(win, &WinWindow::snapped, this, [this](int wid, WinWindow::SnapZone z) {
        onWindowSnapped(wid, static_cast<int>(z));
    });
    connect(win, &WinWindow::dragMoved, this, &Desktop::onWindowDragMoved);
    connect(win, &WinWindow::dragFinished, this, &Desktop::onWindowDragFinished);
    connect(win, &WinWindow::aeroShakeTriggered, this, &Desktop::onAeroShake);
    connect(win, &WinWindow::pipToggled, this, [this](int wid, bool enabled) {
        if (enabled) {
            m_pinnedOnTop.insert(wid);
            m_stickyAllDesktops.insert(wid);
            if (auto *w = m_windows.value(wid, nullptr)) w->setOnAllDesktops(true);
            showToast("Picture-in-Picture", "Venster vastgezet in compacte PiP-modus.");
        } else {
            m_pinnedOnTop.remove(wid);
        }
        raiseOverlays();
    });
    connect(win, &WinWindow::allDesktopsToggled, this, &Desktop::toggleWindowOnAllDesktops);
    connect(win, &WinWindow::tabMergeRequested, this, &Desktop::mergeWindowAsTab);

    win->animateOpen();
    activateWindow(id);
}

void Desktop::activateWindow(int id)
{
    auto *target = m_windows.value(id, nullptr);
    if (!target)
        return;
    hidePopups();
    if (m_activeWindowId != id) {
        if (auto *prev = m_windows.value(m_activeWindowId, nullptr))
            prev->rememberFocus();
    }
    if (!target->isVisible()) {
        const QRect tbRect = taskbarIconRect(m_windowAppIds.value(id));
        target->animateRestoreFrom(tbRect);
    } else {
        target->raise();
    }
    m_activeWindowId = id;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it)
        it.value()->setActive(it.key() == id);
    m_taskbar->setActiveWindow(id);
    for (auto *tb : m_secondaryTaskbars) tb->setActiveWindow(id);
    raiseOverlays();
    touchFocusHistory(QString("i:%1").arg(id));
    bringBuiltinWindowToFront(id);
    target->focusContent();
    // Re-apply after the restore/open animation has shown the widget tree
    QTimer::singleShot(0, target, [this, target, id] {
        if (m_activeWindowId == id && target->isVisible() && !target->isAncestorOf(QApplication::focusWidget()))
            target->focusContent();
    });
}

void Desktop::bringBuiltinWindowToFront(int id)
{
    auto *target = m_windows.value(id, nullptr);
    if (!target)
        return;
    // Built-in windows live inside the Desktop (bottom-most) X11 window. To make them really come to
    // the front, give the Desktop keyboard focus and minimize external windows that would cover it.
    if (m_x11 && DisplayBackend::isX11()) {
        // While restoring, the window is still a small rectangle near the taskbar: use where it ends up
        QRect geom = target->property("arentoRestoreTarget").toRect();
        if (!geom.isValid())
            geom = target->geometry();
        const QRect globalRect(mapToGlobal(geom.topLeft()), geom.size());
        for (const auto &ew : m_x11->windows()) {
            if (!ew.minimized && ew.geometry.isValid() && ew.geometry.intersects(globalRect))
                m_x11->minimizeWindow(ew.xid);
        }
    }
    if (!isActiveWindow())
        QWidget::activateWindow();
}

void Desktop::touchFocusHistory(const QString &key)
{
    m_focusHistory.removeAll(key);
    m_focusHistory.prepend(key);
    while (m_focusHistory.size() > 64)
        m_focusHistory.removeLast();
}

void Desktop::closeActiveWindow()
{
    if (m_securityScreen && m_securityScreen->isVisible())
        return;
    if (m_shutdownDialog && m_shutdownDialog->isVisible()) {
        m_shutdownDialog->reject();
        return;
    }
    // External app active -> graceful _NET_CLOSE_WINDOW via the WM (same as Openbox's own Alt+F4)
    if (m_x11) {
        const unsigned long ax = m_x11->activeWindowXid();
        bool listed = false;
        for (const auto &ew : m_x11->windows()) {
            if (ew.xid != ax)
                continue;
            listed = true;
            if (!ew.minimized) {
                m_x11->closeWindow(ax);
                return;
            }
        }
        // Transient dialogs have no taskbar entry: when the shell itself is not focused, the
        // active window still is the target, never a built-in window behind it
        if (!listed && ax != 0 && !QApplication::activeWindow()) {
            bool ours = ax == static_cast<unsigned long>(winId());
            for (QWidget *w : QApplication::topLevelWidgets())
                ours = ours || (w->internalWinId() != 0 && static_cast<unsigned long>(w->internalWinId()) == ax);
            if (!ours) {
                m_x11->closeWindow(ax);
                return;
            }
        }
    }
    if (auto *win = m_windows.value(m_activeWindowId, nullptr)) {
        if (win->isVisible()) {
            closeWindow(m_activeWindowId);
            return;
        }
    }
    // Nothing but the desktop (or the taskbar) has focus: Windows shows the shutdown dialog
    if (desktopHasFocus())
        showShutdownDialog();
}

bool Desktop::desktopHasFocus() const
{
    if (auto *win = m_windows.value(m_activeWindowId, nullptr)) {
        if (win->isVisible())
            return false;
    }
    if (!m_x11)
        return true;
    const unsigned long ax = m_x11->activeWindowXid();
    if (ax == 0 || ax == static_cast<unsigned long>(winId()))
        return true;
    if (m_taskbar->isWindow() && ax == static_cast<unsigned long>(m_taskbar->winId()))
        return true;
    // An app window that is on screen has focus
    for (const auto &ew : m_x11->windows()) {
        if (ew.xid == ax)
            return ew.minimized;
    }
    // One of our own top-levels (Run dialog, Start menu, ...) has focus
    for (QWidget *w : QApplication::topLevelWidgets()) {
        if (w->isVisible() && w->internalWinId() == static_cast<WId>(ax))
            return false;
    }
    // Stale or unknown id (e.g. a window that has since closed): the desktop is what's left
    return true;
}

void Desktop::showWinXMenu()
{
    // A secondary taskbar's Start button opens the menu on its own screen
    auto *from = qobject_cast<Taskbar *>(sender());
    Taskbar *bar = from ? from : m_taskbar;
    hidePopups();
    if (m_startMenu && m_startMenu->isVisible())
        m_startMenu->hide();
    QMenu *menu = WinXMenu::build(this, m_dark, [this](const QString &a) {
        QTimer::singleShot(0, this, [this, a] { runWinXAction(a); });
    });
    menu->setAttribute(Qt::WA_DeleteOnClose);
    const QRect button = bar->startButtonGlobalRect();
    QScreen *scr = QGuiApplication::screenAt(button.center());
    if (!scr)
        scr = screen() ? screen() : QGuiApplication::primaryScreen();
    const QRect avail = scr ? scr->geometry() : geometry();
    menu->popup(WinXMenu::popupPosition(button, menu->sizeHint(), avail));
    // While Win is still held our hotkey grab owns the keyboard; take it over once it is free
    for (int ms : {120, 350, 800}) {
        QTimer::singleShot(ms, menu, [menu] {
            if (menu->isVisible() && QWidget::keyboardGrabber() != menu) {
                menu->activateWindow();
                menu->grabKeyboard();
            }
        });
    }
}

void Desktop::runWinXAction(const QString &a)
{
    if (a == "installedapps" || a == "power" || a == "system" || a == "network" || a == "settings")
        openSettings();
    else if (a == "winver")        openAboutDialog();
    else if (a == "eventviewer")   openEventViewer();
    else if (a == "devicemanager") openDeviceManager();
    else if (a == "disks")         openDiskManager();
    else if (a == "computermgmt")  runSystemAction("services");
    else if (a == "terminal")      openTerminal();
    else if (a == "terminaladmin") {
        const QString bin = QFileInfo::exists("/usr/local/bin/arento")
            ? QStringLiteral("/usr/local/bin/arento")
            : QCoreApplication::applicationFilePath();
        QStringList args = {bin, "--app=terminal", "--standalone"};
        const QString wl = qEnvironmentVariable("WAYLAND_DISPLAY");
        const QString xdg = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (!wl.isEmpty()) args << ("--wayland-display=" + wl);
        if (!xdg.isEmpty()) args << ("--xdg-runtime-dir=" + xdg);
        QProcess::startDetached("pkexec", args);
    }
    else if (a == "taskmgr")       openTaskManager();
    else if (a == "explorer")      openExplorerAt();
    else if (a == "search")        toggleSearchPopup();
    else if (a == "run")           openRunDialog();
    else if (a == "desktop")       toggleShowDesktop();
    else                           performPowerAction(a);
}

void Desktop::showShutdownDialog()
{
    hidePopups();
    if (!m_shutdownDialog) {
        // No Qt parent: a WM_TRANSIENT_FOR pointing at the DESKTOP-type window keeps it from being shown
        m_shutdownDialog = new ShutdownDialog(nullptr);
        connect(this, &QObject::destroyed, m_shutdownDialog, &QObject::deleteLater);
        connect(m_shutdownDialog, &ShutdownDialog::actionChosen, this, &Desktop::performPowerAction);
    }
    m_shutdownDialog->setSelectedAction(ShutdownDialog::defaultAction());
    m_shutdownDialog->adjustSize();
    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    const QRect g = scr ? scr->availableGeometry() : geometry();
    m_shutdownDialog->move(g.center() - QPoint(m_shutdownDialog->width() / 2, m_shutdownDialog->height() / 2));
    m_shutdownDialog->show();
    m_shutdownDialog->raise();
    m_shutdownDialog->activateWindow();
    m_shutdownDialog->comboBox()->setFocus();
}

void Desktop::showSecurityScreen()
{
    if (m_lockScreen && m_lockScreen->isEngaged())
        return;
    hidePopups();
    closeTaskView();
    if (m_altTabOverlay && m_altTabOverlay->isVisible())
        cancelAltTab();
    if (!m_securityScreen) {
        m_securityScreen = new SecurityScreen(nullptr);
        connect(this, &QObject::destroyed, m_securityScreen, &QObject::deleteLater);
        connect(m_securityScreen, &SecurityScreen::actionRequested, this, [this](const QString &a) {
            if (a == "password" || a == "accessibility")
                openSettings();
            else if (a == "taskmgr")
                openTaskManager();
            else
                performPowerAction(a);
        });
    }
    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    m_securityScreen->open(scr ? scr->geometry() : geometry());
}

void Desktop::performPowerAction(const QString &a)
{
    if (a == "lock")            lockScreen();
    else if (a == "switchuser") m_startMenu->switchUser();
    else if (a == "signout")    qApp->quit();
    else if (a == "sleep")      QProcess::startDetached("systemctl", {"suspend"});
    else if (a == "restart")    QProcess::startDetached("systemctl", {"reboot"});
    else if (a == "shutdown")   QProcess::startDetached("systemctl", {"poweroff"});
}

void Desktop::minimizeAllWindows()
{
    hidePopups();
    // Keep what an earlier Win+M recorded: a second press must not forget those windows
    QList<int> shown;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        if (it.value()->isVisible())
            shown << it.key();
    }
    for (int id : std::as_const(shown)) {
        if (!m_winMInternal.contains(id))
            m_winMInternal << id;
        minimizeWindow(id);
    }
    if (m_x11) {
        for (const auto &ew : m_x11->windows()) {
            if (!ew.minimized && !m_winMExternal.contains(ew.xid))
                m_winMExternal << ew.xid;
        }
        m_x11->minimizeAll();
    }
}

void Desktop::restoreMinimizedAll()
{
    if (m_x11) {
        for (unsigned long xid : std::as_const(m_winMExternal)) {
            for (const auto &ew : m_x11->windows()) {
                if (ew.xid == xid && ew.minimized) {
                    m_x11->activateWindow(xid);
                    break;
                }
            }
        }
    }
    QList<int> elsewhere; // windows of another virtual desktop stay minimized there
    const QList<int> recorded = m_winMInternal;
    for (int id : recorded) {
        if (!m_windows.contains(id) || m_windows.value(id)->isVisible())
            continue;
        if (m_windowDesktop.value(id, m_currentDesktop) != m_currentDesktop && !m_stickyAllDesktops.contains(id))
            elsewhere << id;
        else
            activateWindow(id);
    }
    m_winMInternal = elsewhere;
    m_winMExternal.clear();
}

void Desktop::minimizeOtherWindows()
{
    const unsigned long ax = m_x11 ? m_x11->activeWindowXid() : 0;
    bool externalActive = false;
    if (m_x11) {
        for (const auto &ew : m_x11->windows()) {
            if (ew.xid == ax && !ew.minimized)
                externalActive = true;
        }
        for (const auto &ew : m_x11->windows()) {
            if (!ew.minimized && ew.xid != ax)
                m_x11->minimizeWindow(ew.xid);
        }
    }
    const QList<int> ids = m_windows.keys();
    for (int id : ids) {
        if (m_windows.value(id)->isVisible() && (externalActive || id != m_activeWindowId))
            minimizeWindow(id);
    }
}

unsigned long Desktop::activeExternalWindow() const
{
    // The externally focused window wins: m_activeWindowId still names the last built-in one.
    // The tracker's active-window cache lags up to 500 ms, so a focused shell window decides first.
    if (!m_x11 || QApplication::activeWindow())
        return 0;
    const unsigned long active = m_x11->activeWindowXid();
    for (const auto &ew : m_x11->windows()) {
        if (ew.xid == active && !ew.minimized)
            return active;
    }
    return 0;
}

QRect Desktop::screenWorkArea(QScreen *screen) const
{
    QScreen *primary = QGuiApplication::primaryScreen();
    if (!screen)
        screen = primary;
    if (!screen)
        return QRect();
    const Taskbar *bar = screen == primary ? m_taskbar : m_secondaryTaskbars.value(screen, nullptr);
    return screen->geometry().adjusted(0, 0, 0, bar ? -bar->height() : 0);
}

Desktop::ExternalSnap Desktop::externalSnap(unsigned long xid) const
{
    return externalSnapAt(xid, m_x11->frameGeometry(xid));
}

Desktop::ExternalSnap Desktop::externalSnapAt(unsigned long xid, const QRect &frame) const
{
    ExternalSnap state = m_extSnaps.value(xid);
    if (state.since.isValid() && !state.since.hasExpired(1200))
        return state;
    // Moved, resized or maximized with the mouse meanwhile? The position tells.
    // Terminals and the like stop at whole characters, so a few pixels are allowed to be missing.
    constexpr int kTolerance = 32;
    state.rect = frame;
    const QRect area = screenWorkArea(QGuiApplication::screenAt(state.rect.center()));
    state.zone = WindowSnap::zoneOf(state.rect, area, kTolerance);
    state.maximized = WindowSnap::fills(state.rect, area, kTolerance);
    if (state.zone == WinWindow::SnapNone && !state.maximized)
        state.normal = state.rect;
    return state;
}

void Desktop::snapActiveWindow(WindowSnap::Direction direction)
{
    unsigned long xid = activeExternalWindow();
    if (m_snapAssist && m_snapAssist->isVisible()) {
        // Win+Left, then Win+Up: Snap Assist has the keyboard, the arrow is for the window just snapped
        m_snapAssist->hide();
        m_assistZones.clear();
        if (m_assistOwnerXid != 0)
            xid = m_assistOwnerXid;
    }
    if (xid == 0) {
        WinWindow *win = m_windows.value(m_activeWindowId, nullptr);
        if (!win || !win->isVisible())
            return;
        const WindowSnap::Step step = WindowSnap::next(win->snapZone(), win->isMaximizedState(), direction);
        switch (step.action) {
        case WindowSnap::Action::Nothing:  break;
        case WindowSnap::Action::Snap:     win->snapTo(step.zone); break;
        case WindowSnap::Action::Maximize: win->toggleMaximize(); break;
        case WindowSnap::Action::Restore:  win->restoreNormal(); break;
        case WindowSnap::Action::Minimize: minimizeWindow(m_activeWindowId); break;
        }
        return;
    }

    ExternalSnap state = externalSnap(xid);
    const QRect area = screenWorkArea(QGuiApplication::screenAt(state.rect.center()));
    const WindowSnap::Step step = WindowSnap::next(state.zone, state.maximized, direction);
    switch (step.action) {
    case WindowSnap::Action::Nothing:
        return;
    case WindowSnap::Action::Minimize:
        m_x11->minimizeWindow(xid);
        return;
    case WindowSnap::Action::Snap:
        state.rect = WindowSnap::zoneRect(area, step.zone);
        break;
    case WindowSnap::Action::Maximize:
        state.rect = area;
        break;
    case WindowSnap::Action::Restore:
        if (!state.normal.isValid()) {
            if (state.maximized) { // maximized with its own button: the window manager knows the size
                m_x11->unmaximizeWindow(xid);
                return;
            }
            state.normal = QRect(QPoint(0, 0), area.size() * 2 / 3);
            state.normal.moveCenter(area.center());
        }
        state.rect = state.normal;
        break;
    }
    state.zone = step.zone;
    state.maximized = step.action == WindowSnap::Action::Maximize;
    m_x11->snapWindow(xid, state.rect, step.action != WindowSnap::Action::Restore);
    state.since.start();
    m_extSnaps.insert(xid, state);
    if (step.action == WindowSnap::Action::Snap && area.topLeft() == mapToGlobal(QPoint(0, 0))) {
        m_lastSnappedExtXid = xid;
        startSnapAssist(step.zone, -1, xid);
    }
}

void Desktop::moveActiveWindowToScreen(int step)
{
    // A built-in window is part of the desktop on the primary screen and stays there
    const unsigned long xid = activeExternalWindow();
    QList<QScreen *> screens = QGuiApplication::screens();
    if (xid == 0 || screens.size() < 2)
        return;
    std::sort(screens.begin(), screens.end(), [](const QScreen *a, const QScreen *b) {
        const QPoint pa = a->geometry().topLeft();
        const QPoint pb = b->geometry().topLeft();
        return pa.x() != pb.x() ? pa.x() < pb.x() : pa.y() < pb.y();
    });
    ExternalSnap state = externalSnap(xid);
    const int count = int(screens.size());
    const int from = qMax(0, int(screens.indexOf(QGuiApplication::screenAt(state.rect.center()))));
    const QRect oldArea = screenWorkArea(screens.at(from));
    const QRect newArea = screenWorkArea(screens.at((from + step + count) % count));
    if (state.normal.isValid())
        state.normal = WindowSnap::moveToArea(state.normal, oldArea, newArea);
    const bool filled = state.maximized || state.zone != WinWindow::SnapNone;
    if (state.maximized)
        state.rect = newArea;
    else if (filled)
        state.rect = WindowSnap::zoneRect(newArea, state.zone);
    else
        state.rect = WindowSnap::moveToArea(state.rect, oldArea, newArea);
    m_x11->snapWindow(xid, state.rect, filled);
    state.since.start();
    m_extSnaps.insert(xid, state);
}

void Desktop::addVirtualDesktop()
{
    ++m_desktopCount;
    switchVirtualDesktop(m_desktopCount - 1);
}

void Desktop::closeCurrentVirtualDesktop()
{
    if (m_desktopCount <= 1)
        return;
    const int closed = m_currentDesktop;
    m_windowDesktop = remapDesktopsAfterClose(m_windowDesktop, closed);
    // Names and wallpapers of the desktops to the right move one place left
    QSettings st("Arento", "ArentoOS");
    for (int i = closed; i < m_desktopCount - 1; ++i) {
        for (const char *k : {"desktops/name_%1", "desktops/wallpaper_%1"}) {
            const QString from = QString::fromLatin1(k).arg(i + 1), to = QString::fromLatin1(k).arg(i);
            if (st.contains(from)) st.setValue(to, st.value(from));
            else st.remove(to);
        }
    }
    st.remove(QString("desktops/name_%1").arg(m_desktopCount - 1));
    st.remove(QString("desktops/wallpaper_%1").arg(m_desktopCount - 1));
    QMap<int, QString> wps;
    for (auto it = m_desktopWallpapers.cbegin(); it != m_desktopWallpapers.cend(); ++it) {
        if (it.key() < closed) wps.insert(it.key(), it.value());
        else if (it.key() > closed) wps.insert(it.key() - 1, it.value());
    }
    m_desktopWallpapers = wps;
    if (m_x11) {
        for (const ExternalWindow &ew : m_x11->allWindows()) {
            if (ew.desktop >= closed && ew.desktop > 0)
                m_x11->setWindowDesktop(ew.xid, ew.desktop - 1);
        }
    }
    --m_desktopCount;
    m_currentDesktop = -1; // force a full re-show of the target desktop's windows
    switchVirtualDesktop(qMax(0, closed - 1));
}

QRect Desktop::taskbarIconRect(const QString &appId) const
{
    // A top-level taskbar (DOCK window / layer surface) reports global
    // coordinates; window animations and hit tests work in Desktop space.
    QRect r = m_taskbar->iconRectForApp(appId);
    if (!m_taskbar->parentWidget())
        r.moveTopLeft(mapFromGlobal(r.topLeft()));
    return r;
}

void Desktop::minimizeWindow(int id)
{
    if (auto *win = m_windows.value(id, nullptr)) {
        win->rememberFocus();
        const QRect tbRect = taskbarIconRect(m_windowAppIds.value(id));
        win->animateMinimizeTo(tbRect);
        win->setActive(false);
        if (m_activeWindowId == id) {
            m_activeWindowId = -1;
            m_taskbar->setActiveWindow(-1);
            for (auto *tb : m_secondaryTaskbars) tb->setActiveWindow(-1);
        }
    }
}

void Desktop::forgetVirtualDesktopState(int winId)
{
    if (auto anim = m_vdeskAnims.take(winId))
        anim->stop();
    m_vdeskTargetPos.remove(winId);
    m_vdeskMinimized.remove(winId);
    m_showDesktopHidden.remove(winId);
}

bool Desktop::closeWindow(int id)
{
    WinWindow *candidate = m_windows.value(id, nullptr);
    if (!candidate)
        return true;
    if (!candidate->canCloseAllContent())
        return false;
    if (auto *win = m_windows.take(id)) {
        m_windowAppIds.remove(id);
        m_windowDesktop.remove(id);
        m_stickyAllDesktops.remove(id);
        forgetVirtualDesktopState(id);
        if (m_snapGroups.contains(id)) {
            const int partner = m_snapGroups.take(id);
            m_snapGroups.remove(partner);
        }
        if (m_snapPair.leftWinId == id || m_snapPair.rightWinId == id) {
            m_snapPair = {};
            detachSnapDivider();
        }
        m_aeroShakenIds.removeAll(id);
        m_taskbar->removeWindow(id);
        for (auto *tb : m_secondaryTaskbars) tb->removeWindow(id);
        const bool wasActive = (m_activeWindowId == id);
        if (wasActive) {
            m_activeWindowId = -1;
            m_taskbar->setActiveWindow(-1);
            for (auto *tb : m_secondaryTaskbars) tb->setActiveWindow(-1);
        }
        m_focusHistory.removeAll(QString("i:%1").arg(id));
        win->animateClose([win] { win->deleteLater(); });
        // Like Windows: focus moves to the next window in MRU order when that is a built-in one
        if (wasActive && !m_closingFromSwitcher && !m_focusHistory.isEmpty()
            && m_focusHistory.first().startsWith("i:")) {
            const int next = m_focusHistory.first().mid(2).toInt();
            if (auto *nw = m_windows.value(next, nullptr)) {
                if (nw->isVisible())
                    activateWindow(next);
            }
        }
    }
    return true;
}

void Desktop::onTaskbarWindowClicked(int id)
{
    auto *win = m_windows.value(id, nullptr);
    if (!win)
        return;
    if (win->isVisible() && m_activeWindowId == id)
        minimizeWindow(id);
    else
        activateWindow(id);
}

void Desktop::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    Acrylic::updateBackdrop(m_wallpaper, QColor(m_bgColor), size());
    placeChildren();
}

void Desktop::animatePopupShow(QWidget *popup)
{
    if (!popup) return;
    if (popup->isWindow()) {
        // Top-level popup: no slide (moving a managed window is janky), just present it.
        Acrylic::captureLiveRegion(this, QRect(mapFromGlobal(popup->pos()), popup->size()));
        PopupHost::present(popup);
        return;
    }
    const QPoint target = popup->pos();
    // Capture live desktop + open windows behind the popup's final resting rectangle for real Acrylic blur
    Acrylic::captureLiveRegion(this, QRect(target, popup->size()));
    popup->move(target.x(), target.y() + 18);
    popup->show();
    popup->raise();
    auto *anim = new QPropertyAnimation(popup, "pos", popup);
    anim->setDuration(165);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    anim->setStartValue(QPoint(target.x(), target.y() + 18));
    anim->setEndValue(target);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void Desktop::toggleStartMenu()
{
    const bool showNow = !m_startMenu->isVisible() && !PopupHost::consumeRecentAutoHide(m_startMenu);
    hidePopups();
    if (showNow) {
        m_startMenu->applySettings();
        placeChildren();
        animatePopupShow(m_startMenu);
    }
    raiseOverlays();
}

void Desktop::toggleSearchPopup()
{
    const bool showNow = !m_searchPopup->isVisible() && !PopupHost::consumeRecentAutoHide(m_searchPopup);
    hidePopups();
    if (showNow) {
        placeChildren();
        animatePopupShow(m_searchPopup);
        m_searchPopup->focusInput();
    }
    raiseOverlays();
}

void Desktop::toggleWidgets()
{
    const bool showNow = !m_widgetsPanel->isVisible() && !PopupHost::consumeRecentAutoHide(m_widgetsPanel);
    hidePopups();
    if (showNow) {
        placeChildren();
        animatePopupShow(m_widgetsPanel);
    }
    raiseOverlays();
}

void Desktop::showTaskView()
{
    // Win+Tab / the taskbar button toggle Task View
    if (m_taskView && m_taskView->isVisible()) {
        closeTaskView();
        return;
    }
    hidePopups();
    if (m_altTabOverlay)
        cancelAltTab();

    if (!m_taskView) {
        m_taskView = new TaskViewOverlay(this);
        if (DisplayBackend::isWayland()) {
            // The desktop is the background layer below every window, so Task View needs an overlay
            // surface of its own. Zone 0 keeps the taskbar visible; the keyboard comes with it.
            DisplayBackend::LayerSurfaceConfig layer;
            layer.role = DisplayBackend::LayerRole::Overlay;
            layer.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorBottom
                          | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
            layer.exclusiveZone = 0;
            layer.keyboard = DisplayBackend::KeyboardInteractivity::Exclusive;
            layer.scope = QStringLiteral("arento-taskview");
            layer.screen = screen() ? screen() : QGuiApplication::primaryScreen();
            m_taskView->resize(taskViewArea().size());
            DisplayBackend::configureLayerSurface(m_taskView, layer);
            m_taskView->setFallbackBackdrop(desktopPreview(m_currentDesktop)); // the screen cannot be read here
        }
        m_taskView->thumbProvider = [this](const QString &key, const QSize &max) { return switchThumb(key, max); };
        connect(m_taskView, &TaskViewOverlay::activateRequested, this, [this](const QString &key) {
            closeTaskView();
            activateSwitchKey(key);
        });
        connect(m_taskView, &TaskViewOverlay::closeRequested, this, [this](const QString &key) {
            // Hide the card at once; an app may refuse to close ("Save changes?"), so the
            // card comes back when the window is still there a moment later
            m_pendingCloseKeys.insert(key);
            closeSwitchKey(key);
            refreshTaskViewItems();
            QTimer::singleShot(1500, this, [this, key] {
                m_pendingCloseKeys.remove(key);
                refreshTaskViewItems();
            });
        });
        connect(m_taskView, &TaskViewOverlay::contextMenuRequested, this, &Desktop::showSwitchCardMenu);
        connect(m_taskView, &TaskViewOverlay::dismissed, this, [this] {
            if (m_vdeskBar) m_vdeskBar->hide();
            updateLiveCapturePolicy();
            if (DisplayBackend::isWayland() && m_taskView) { // a layer surface is used once
                m_taskView->deleteLater();
                m_taskView = nullptr;
                m_vdeskBar = nullptr; // was a child of it
            }
        });
    }

    // Previews are taken before the overlay covers the screen
    m_pendingCloseKeys.clear();
    const QList<SwitchItem> items = buildSwitchItems(buildSwitchList(), QSize(640, 400));
    m_taskView->open(taskViewArea());
    updateLiveCapturePolicy();
    if (QSettings("Arento", "ArentoOS").value("multitasking/virtualDesktops", true).toBool()) {
        rebuildVirtualDesktopBar(); // parents itself into the Task View while it is open
    } else if (m_vdeskBar) {
        m_vdeskBar->hide();
    }
    m_taskView->setItems(items, m_dark);
}

QRect Desktop::taskViewArea() const
{
    // Task View covers every app window but leaves the taskbar visible
    QScreen *scr = screen() ? screen() : QGuiApplication::primaryScreen();
    QRect area = scr ? scr->geometry() : geometry();
    if (m_taskbar && m_taskbar->isVisible())
        area.setBottom(area.bottom() - m_taskbar->height());
    return area;
}

void Desktop::refreshTaskViewItems()
{
    if (!m_taskView || !m_taskView->isVisible())
        return;
    QStringList keys = buildSwitchList();
    for (const QString &k : std::as_const(m_pendingCloseKeys))
        keys.removeAll(k);
    m_taskView->setItems(buildSwitchItems(keys, QSize(640, 400)), m_dark);
}

void Desktop::updateLiveCapturePolicy()
{
    if (!m_x11)
        return;
    const bool overlayUp = (m_taskView && m_taskView->isVisible())
                           || (m_altTabOverlay && m_altTabOverlay->isVisible());
    m_x11->setLiveCaptureAllowed(!overlayUp);
}

void Desktop::showSwitchCardMenu(const QString &key, const QPoint &globalPos)
{
    if (key.startsWith(QLatin1String("x:")) && m_x11) {
        const unsigned long xid = key.mid(2).toULong();
        int desk = -1;
        for (const ExternalWindow &ew : m_x11->allWindows()) {
            if (ew.xid == xid)
                desk = ew.desktop;
        }
        QMenu m(m_taskView);
        auto *all = m.addAction(QStringLiteral("Dit venster op alle bureaubladen tonen"));
        all->setCheckable(true);
        all->setChecked(desk < 0);
        connect(all, &QAction::triggered, this, [this, xid, desk] {
            m_x11->setWindowDesktop(xid, desk < 0 ? m_currentDesktop : -1);
        });
        for (int i = 0; i < m_desktopCount; ++i) {
            if (i != desk)
                m.addAction(QStringLiteral("Verplaatsen naar Bureaublad %1").arg(i + 1), this,
                            [this, xid, i] { moveWindowToDesktop(-static_cast<int>(xid), i); });
        }
        m.addSeparator();
        m.addAction(QStringLiteral("Sluiten"), this, [this, key] { emit m_taskView->closeRequested(key); });
        m.exec(globalPos);
        if (m_taskView && m_taskView->isVisible()) {
            m_taskView->grabKeyboard(); // the menu took the keyboard grab
            refreshTaskViewItems();
        }
        return;
    }
    if (key.startsWith(QLatin1String("w:"))) {
        QMenu m(m_taskView);
        m.addAction(QStringLiteral("Sluiten"), this, [this, key] { emit m_taskView->closeRequested(key); });
        m.exec(globalPos);
        return;
    }
    if (!key.startsWith(QLatin1String("i:")))
        return;
    const int wid = key.mid(2).toInt();
    if (!m_windows.contains(wid))
        return;
    QMenu m(m_taskView);
    auto *st = m.addAction(QStringLiteral("Dit venster op alle bureaubladen tonen"));
    st->setCheckable(true);
    st->setChecked(m_stickyAllDesktops.contains(wid));
    connect(st, &QAction::triggered, this, [this, wid] { toggleWindowOnAllDesktops(wid); });
    for (int dsk = 0; dsk < m_desktopCount; ++dsk) {
        if (dsk == m_windowDesktop.value(wid, 0))
            continue;
        m.addAction(QStringLiteral("Verplaatsen naar Bureaublad %1").arg(dsk + 1), this,
                    [this, wid, dsk] { moveWindowToDesktop(wid, dsk); });
    }
    m.addSeparator();
    m.addAction(QStringLiteral("Sluiten"), this, [this, key] { emit m_taskView->closeRequested(key); });
    m.exec(globalPos);
    if (m_taskView && m_taskView->isVisible()) {
        m_taskView->grabKeyboard(); // the menu took the keyboard grab
        refreshTaskViewItems();
    }
}

void Desktop::closeTaskView()
{
    if (m_taskView && m_taskView->isVisible())
        m_taskView->dismiss();
}

QPixmap Desktop::switchThumb(const QString &key, const QSize &thumbMax) const
{
    if (key.startsWith(QLatin1String("i:"))) {
        auto *win = m_windows.value(key.mid(2).toInt(), nullptr);
        if (!win)
            return QPixmap();
        return win->grab().scaled(thumbMax, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    if (key.startsWith(QLatin1String("x:")) && m_x11)
        return m_x11->captureWindowThumbnail(key.mid(2).toULong(), thumbMax);
    return QPixmap();
}

QList<SwitchItem> Desktop::buildSwitchItems(const QStringList &keys, const QSize &thumbMax) const
{
    QList<SwitchItem> items;
    for (const QString &key : keys) {
        SwitchItem it;
        it.key = key;
        if (key.startsWith(QLatin1String("i:"))) {
            const int id = key.mid(2).toInt();
            auto *win = m_windows.value(id, nullptr);
            if (!win)
                continue;
            it.title = win->title();
            it.icon = taskbarIconForWindow(m_windowAppIds.value(id), QString(), it.title);
            it.aspect = win->size();
        } else if (key.startsWith(QLatin1String("w:"))) {
            const QList<WaylandToplevels::Window> others = m_wayWindows ? m_wayWindows->windows() : QList<WaylandToplevels::Window>();
            for (const auto &window : others) {
                if (window.id == key.mid(2).toInt()) {
                    it.title = window.title.isEmpty() ? window.appId : window.title;
                    it.icon = taskbarIconForWindow(X11WindowTracker::appIdForClass(window.appId), window.appId, window.title);
                }
            }
            if (it.title.isEmpty())
                continue;
        } else if (m_x11) {
            const unsigned long xid = key.mid(2).toULong();
            bool found = false;
            for (const auto &ew : m_x11->windows()) {
                if (ew.xid == xid) {
                    it.title = ew.title;
                    it.icon = taskbarIconForWindow(ew.mappedAppId, ew.wmClass, ew.title);
                    it.aspect = ew.geometry.size();
                    found = true;
                    break;
                }
            }
            if (!found)
                continue;
        } else {
            continue;
        }
        it.thumb = switchThumb(key, thumbMax);
        items << it;
    }
    return items;
}

void Desktop::activateSwitchKey(const QString &key)
{
    if (key.startsWith(QLatin1String("i:"))) {
        activateWindow(key.mid(2).toInt());
    } else if (key.startsWith(QLatin1String("x:")) && m_x11) {
        m_x11->activateWindow(key.mid(2).toULong());
        touchFocusHistory(key);
    } else if (key.startsWith(QLatin1String("w:")) && m_wayWindows) {
        m_wayWindows->activate(key.mid(2).toInt());
    }
}

bool Desktop::closeSwitchKey(const QString &key)
{
    if (key.startsWith(QLatin1String("i:"))) {
        // No automatic focus hand-over: activating a window would close the switcher
        m_closingFromSwitcher = true;
        const bool closed = closeWindow(key.mid(2).toInt());
        m_closingFromSwitcher = false;
        if (!closed)
            return false;
    } else if (key.startsWith(QLatin1String("x:")) && m_x11) {
        m_x11->closeWindow(key.mid(2).toULong());
    } else if (key.startsWith(QLatin1String("w:")) && m_wayWindows) {
        m_wayWindows->close(key.mid(2).toInt());
    }
    m_focusHistory.removeAll(key);
    return true;
}

void Desktop::setWallpaperForDesktop(int desktopIndex, const QString &imagePath)
{
    if (imagePath.isEmpty() || !QFile::exists(imagePath))
        return;
    m_desktopWallpapers.insert(desktopIndex, imagePath);
    QSettings("Arento", "ArentoOS").setValue(QString("desktops/wallpaper_%1").arg(desktopIndex), imagePath);
    if (desktopIndex == m_currentDesktop) {
        m_switchingDesktopWallpaper = true;
        setWallpaper(imagePath);
        m_switchingDesktopWallpaper = false;
    }
}

void Desktop::syncWindowManagerDesktops()
{
    if (!m_x11 || !DisplayBackend::isX11())
        return;
    // The desktop, taskbars and open panels of the shell itself are on every desktop
    const auto tops = QApplication::topLevelWidgets();
    for (QWidget *w : tops) {
        if (w->isVisible() && w->internalWinId())
            m_x11->setWindowDesktop(static_cast<unsigned long>(w->internalWinId()), -1);
    }
    m_x11->setDesktops(m_desktopCount, m_currentDesktop);
}

QPixmap Desktop::desktopPreview(int index)
{
    const QSize full = size();
    if (full.isEmpty())
        return QPixmap();
    const qreal scale = 480.0 / full.width();
    QPixmap out(QSize(480, qMax(1, qRound(full.height() * scale))));
    out.fill(QColor(m_bgColor));
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPixmap wall = index == m_currentDesktop ? m_wallpaper : m_defaultWallpaper;
    QString own = m_desktopWallpapers.value(index);
    if (own.isEmpty())
        own = QSettings("Arento", "ArentoOS").value(QString("desktops/wallpaper_%1").arg(index)).toString();
    if (index != m_currentDesktop && !own.isEmpty() && QFile::exists(own))
        wall = QPixmap(own);
    if (!wall.isNull()) {
        const QPixmap scaled = wall.scaled(out.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((out.width() - scaled.width()) / 2, (out.height() - scaled.height()) / 2, scaled);
    }
    auto draw = [&](const QRect &r, const QPixmap &pm) {
        const QRectF target(r.x() * scale, r.y() * scale, r.width() * scale, r.height() * scale);
        if (pm.isNull())
            p.fillRect(target, m_dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(0xf3, 0xf3, 0xf3));
        else
            p.drawPixmap(target, pm, QRectF(pm.rect()));
    };
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        const bool here = m_stickyAllDesktops.contains(it.key()) || m_windowDesktop.value(it.key(), 0) == index;
        const bool minimized = index == m_currentDesktop ? !it.value()->isVisible() : m_vdeskMinimized.contains(it.key());
        if (here && !minimized)
            draw(it.value()->geometry(), it.value()->grab());
    }
    if (m_x11) {
        const QPoint origin = mapToGlobal(QPoint(0, 0));
        const QList<ExternalWindow> all = m_x11->allWindows();
        const QList<unsigned long> order = m_x11->stackingOrder();
        for (unsigned long xid : order) {
            for (const ExternalWindow &ew : all) {
                if (ew.xid == xid && !ew.minimized && (ew.desktop < 0 || ew.desktop == index))
                    draw(ew.geometry.translated(-origin), m_x11->captureWindowThumbnail(xid, QSize(480, 300)));
            }
        }
    }
    return out;
}

void Desktop::moveWindowToDesktop(int winId, int targetDesktop)
{
    if (winId < -1 && m_x11) { // the window of a program: its X11 id with a minus sign
        m_x11->setWindowDesktop(static_cast<unsigned long>(-static_cast<qint64>(winId)),
                                qBound(0, targetDesktop, m_desktopCount - 1));
        if (m_taskView && m_taskView->isVisible()) {
            rebuildVirtualDesktopBar();
            refreshTaskViewItems();
        }
        return;
    }
    if (!m_windows.contains(winId))
        return;
    const int dst = qBound(0, targetDesktop, m_desktopCount - 1);
    m_windowDesktop.insert(winId, dst);
    if (auto *w = m_windows.value(winId, nullptr)) {
        const bool visibleNow = (dst == m_currentDesktop || m_stickyAllDesktops.contains(winId));
        w->setVisible(visibleNow);
    }
    if (m_taskView && m_taskView->isVisible()) {
        rebuildVirtualDesktopBar();
        m_taskView->setItems(buildSwitchItems(buildSwitchList(), QSize(640, 400)), m_dark);
    } else if (m_vdeskBar && m_vdeskBar->isVisible()) {
        rebuildVirtualDesktopBar();
        m_vdeskBar->show();
        m_vdeskBar->raise();
    }
}

void Desktop::toggleWindowOnAllDesktops(int winId)
{
    if (!m_windows.contains(winId))
        return;
    const bool nowSticky = !m_stickyAllDesktops.contains(winId);
    if (nowSticky) m_stickyAllDesktops.insert(winId);
    else m_stickyAllDesktops.remove(winId);
    if (auto *w = m_windows.value(winId, nullptr)) {
        w->setOnAllDesktops(nowSticky);
        if (nowSticky) {
            m_vdeskMinimized.remove(winId);
            w->show();
        }
    }
    showToast("Virtuele bureaubladen", nowSticky
        ? "Venster wordt nu op alle bureaubladen weergegeven."
        : "Venster wordt alleen op dit bureaublad weergegeven.");
}

void Desktop::mergeWindowAsTab(int winId)
{
    QPointer<WinWindow> host = m_windows.value(winId, nullptr);
    if (!host) return;
    QStringList choices;
    QList<int> ids;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        if (it.key() == winId) continue;
        choices << it.value()->title();
        ids << it.key();
    }
    if (choices.isEmpty()) {
        showToast("Venstertabbladen", "Open nog een tweede venster om samen te voegen als tabblad.");
        return;
    }
    bool ok = false;
    const QString picked = QInputDialog::getItem(nullptr, "Samenvoegen als tabblad",
        "Kies welk venster als tabblad moet worden toegevoegd:", choices, 0, false, &ok);
    if (!ok || !host || !m_windows.contains(winId)) return;
    const int idx = choices.indexOf(picked);
    if (idx < 0 || idx >= ids.size()) return;
    const int otherId = ids[idx];
    if (auto *other = m_windows.take(otherId)) {
        const bool otherWasActive = (m_activeWindowId == otherId);
        m_windowAppIds.remove(otherId);
        m_windowDesktop.remove(otherId);
        m_stickyAllDesktops.remove(otherId);
        forgetVirtualDesktopState(otherId);
        m_pinnedOnTop.remove(otherId);
        if (m_snapGroups.contains(otherId)) {
            const int partner = m_snapGroups.take(otherId);
            m_snapGroups.remove(partner);
        }
        if (m_snapPair.leftWinId == otherId || m_snapPair.rightWinId == otherId) {
            m_snapPair = {};
            detachSnapDivider();
        }
        m_aeroShakenIds.removeAll(otherId);
        m_focusHistory.removeAll(QString("i:%1").arg(otherId));
        m_taskbar->removeWindow(otherId);
        for (auto *tb : m_secondaryTaskbars) tb->removeWindow(otherId);
        host->addTabbedContent(other->title(), other->contentWidget());
        other->hide();
        other->deleteLater();
        if (otherWasActive)
            activateWindow(winId);
        showToast("Venstertabbladen", QString("'%1' toegevoegd als tabblad.").arg(picked));
    }
}

void Desktop::openScreenCastPicker()
{
    static QPointer<ScreenCastPickerDialog> s_dlg;
    if (s_dlg) {
        s_dlg->raise();
        s_dlg->activateWindow();
        return;
    }
    if (m_screenCastPending)
        return;
    auto showPicker = [this](const QPixmap &waylandCap) {
        m_screenCastPending = false;
        // The screen may have been locked while the capture ran
        if (s_dlg || (m_lockScreen && m_lockScreen->isEngaged())) return;
        QList<ScreenCastSource> sources;
        int sIdx = 1;
        for (QScreen *scr : QGuiApplication::screens()) {
            if (!scr) continue;
            ScreenCastSource sc;
            sc.kind = ScreenCastSource::Kind::Screen;
            sc.id = scr->name();
            sc.title = QString("Beeldscherm %1 (%2)").arg(sIdx++).arg(scr->name());
            sc.geometry = scr->geometry();
            // captureScreen() only grabs the primary screen: other outputs get the placeholder
            sc.thumbnail = !DisplayBackend::isWayland() ? scr->grabWindow(0)
                         : scr == QGuiApplication::primaryScreen() ? waylandCap : QPixmap();
            sources << sc;
        }
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            ScreenCastSource wc;
            wc.kind = ScreenCastSource::Kind::InternalWindow;
            wc.id = QString("win-%1").arg(it.key());
            wc.title = it.value()->title();
            // The share overlay is a top-level window: it needs screen coordinates
            wc.geometry = QRect(it.value()->mapToGlobal(QPoint(0, 0)), it.value()->size());
            wc.thumbnail = it.value()->grab();
            wc.internalWinId = it.key();
            sources << wc;
        }
        if (m_x11) {
            for (const auto &ew : m_x11->windows()) {
                if (ew.minimized) continue;
                ScreenCastSource ec;
                ec.kind = ScreenCastSource::Kind::ExternalWindow;
                ec.id = QString("x11-%1").arg(ew.xid);
                ec.title = ew.title;
                ec.geometry = ew.geometry;
                ec.thumbnail = m_x11->captureWindowThumbnail(ew.xid, QSize(170, 88));
                ec.externalXid = ew.xid;
                sources << ec;
            }
        }
        auto *dlg = new ScreenCastPickerDialog(sources, m_dark, nullptr);
        dlg->setWindowFlag(Qt::WindowStaysOnTopHint, true);
        dlg->setAttribute(Qt::WA_DeleteOnClose, true);
        s_dlg = dlg;
        connect(dlg, &QDialog::accepted, this, [this, dlg] {
            if (dlg->hasSelection() && m_shareOverlay) {
                // The picker is not modal: the chosen window may have moved or closed since
                ScreenCastSource src = dlg->selectedSource();
                if (!revalidateShareSource(src, m_windows.value(src.internalWinId, nullptr))) {
                    showToast("Schermdeling", "Het gekozen venster is gesloten.");
                    return;
                }
                m_shareOverlay->startSharing(src);
                raiseOverlays();
            }
        });
        dlg->ensurePolished(); // the title bar and round corners come before the window
        dlg->show();
        dlg->raise();
        dlg->activateWindow();
    };
    if (DisplayBackend::isWayland()) {
        m_screenCastPending = true;
        captureScreen([showPicker](const QPixmap &pm, const QString &) { showPicker(pm); });
    } else {
        showPicker(QPixmap());
    }
}

namespace {
class DragWinChip : public QPushButton
{
public:
    DragWinChip(int winId, const QString &title, QWidget *parent)
        : QPushButton(title, parent), m_winId(winId)
    {
        setCursor(Qt::OpenHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void mousePressEvent(QMouseEvent *e) override {
        if (e->button() == Qt::LeftButton) m_pressPos = e->pos();
        QPushButton::mousePressEvent(e);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        if ((e->buttons() & Qt::LeftButton) && (e->pos() - m_pressPos).manhattanLength() >= 8) {
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData;
            mime->setData("application/x-arento-winid", QByteArray::number(m_winId));
            drag->setMimeData(mime);
            drag->exec(Qt::MoveAction);
            return;
        }
        QPushButton::mouseMoveEvent(e);
    }
private:
    int m_winId = -1;
    QPoint m_pressPos;
};

class DropDesktopCard : public QPushButton
{
public:
    DropDesktopCard(const QString &text, QWidget *parent) : QPushButton(text, parent)
    {
        setAcceptDrops(true);
    }
    std::function<void(int)> onWinDropped;
protected:
    void dragEnterEvent(QDragEnterEvent *e) override {
        if (e->mimeData() && e->mimeData()->hasFormat("application/x-arento-winid"))
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override {
        if (e->mimeData() && e->mimeData()->hasFormat("application/x-arento-winid") && onWinDropped) {
            const int wid = e->mimeData()->data("application/x-arento-winid").toInt();
            onWinDropped(wid);
            e->acceptProposedAction();
        }
    }
};
} // namespace

void Desktop::rebuildVirtualDesktopBar()
{
    if (m_vdeskBar) {
        m_vdeskBar->deleteLater();
        m_vdeskBar = nullptr;
    }
    const bool inTaskView = m_taskView && m_taskView->isVisible();
    if (inTaskView) {
        // Task View: the Windows 11 desktop strip (inline rename, drop targets for the window
        // cards, Tab focus, scrolls horizontally when the desktops do not fit)
        QSettings names("Arento", "ArentoOS");
        QList<DesktopInfo> desks;
        for (int i = 0; i < m_desktopCount; ++i) {
            DesktopInfo d;
            d.name = names.value(QString("desktops/name_%1").arg(i), QString("Bureaublad %1").arg(i + 1)).toString();
            d.current = i == m_currentDesktop;
            d.preview = desktopPreview(i);
            desks.append(d);
        }
        auto *strip = new VirtualDesktopStrip(m_taskView);
        strip->setDesktops(desks, m_dark);
        connect(strip, &VirtualDesktopStrip::desktopActivated, this, [this](int i) { switchVirtualDesktop(i); });
        connect(strip, &VirtualDesktopStrip::newDesktopRequested, this, [this] {
            ++m_desktopCount;
            switchVirtualDesktop(m_desktopCount - 1);
        });
        connect(strip, &VirtualDesktopStrip::desktopRenamed, this, [](int i, const QString &name) {
            QSettings("Arento", "ArentoOS").setValue(QString("desktops/name_%1").arg(i), name);
        });
        connect(strip, &VirtualDesktopStrip::windowDropped, this,
                [this](int winId, int desk) { moveWindowToDesktop(winId, desk); });
        const QPointer<VirtualDesktopStrip> stripGuard(strip);
        connect(strip, &VirtualDesktopStrip::contextMenuRequested, this,
                [this, stripGuard](int i, const QPoint &globalPos) {
            QMenu m(this);
            m.addAction("Hernoemen", this, [stripGuard, i] {
                if (stripGuard && i >= 0 && i < stripGuard->cards().size())
                    stripGuard->cards().at(i)->beginRename();
            });
            m.addAction("Achtergrond kiezen...", this, [this, i] {
                closeTaskView();
                const QString wp = QFileDialog::getOpenFileName(nullptr, "Achtergrond voor bureaublad kiezen",
                    QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                    "Afbeeldingen (*.png *.jpg *.jpeg *.webp)");
                if (!wp.isEmpty()) setWallpaperForDesktop(i, wp);
            });
            m.exec(globalPos);
        });
        m_vdeskBar = strip;
        m_taskView->setBottomWidget(strip);
        return;
    }
    m_vdeskBar = new QWidget(this);
    m_vdeskBar->setObjectName("vdeskBar");
    const bool hasWins = !m_windows.isEmpty();
    const int barH = hasWins ? 132 : 88;
    m_vdeskBar->setFixedHeight(barH);
    m_vdeskBar->setStyleSheet(m_dark
        ? "QWidget#vdeskBar { background: rgba(28, 28, 32, 242); border-top: 1px solid #3f3f46; }"
          "QPushButton#deskCard { background: #2d2d34; color: #f3f3f3; border: 2px solid #44444d; border-radius: 8px; padding: 8px 16px; font-size: 12px; }"
          "QPushButton#deskCard[active='true'] { border-color: #60cdff; background: #1e3a5f; font-weight: bold; }"
          "QPushButton#winChip { background: #363640; color: #f3f3f3; border: 1px solid #4a4a56; border-radius: 6px; padding: 4px 10px; font-size: 11px; }"
        : "QWidget#vdeskBar { background: rgba(240, 240, 244, 246); border-top: 1px solid #d4d4d8; }"
          "QPushButton#deskCard { background: #ffffff; color: #1a1a1a; border: 2px solid #d4d4d8; border-radius: 8px; padding: 8px 16px; font-size: 12px; }"
          "QPushButton#deskCard[active='true'] { border-color: #0067c0; background: #e5f1fb; font-weight: bold; }"
          "QPushButton#winChip { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 4px 10px; font-size: 11px; }");

    auto *outer = new QVBoxLayout(m_vdeskBar);
    outer->setContentsMargins(20, 8, 20, 10);
    outer->setSpacing(8);

    // Draggable open windows strip (drag onto any desktop card to move, right-click for sticky)
    if (hasWins) {
        auto *winRow = new QHBoxLayout;
        winRow->setSpacing(8);
        winRow->addStretch();
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            const int wid = it.key();
            const bool sticky = m_stickyAllDesktops.contains(wid);
            auto *chip = new DragWinChip(wid, (sticky ? "[Alle] " : "") + it.value()->title(), m_vdeskBar);
            chip->setObjectName("winChip");
            chip->setToolTip("Sleep naar een bureaublad om te verplaatsen • Rechtermuisklik voor opties");
            chip->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(chip, &QWidget::customContextMenuRequested, this, [this, wid, chip](const QPoint &p) {
                QMenu m(this);
                auto *st = m.addAction("Dit venster op alle bureaubladen tonen");
                st->setCheckable(true);
                st->setChecked(m_stickyAllDesktops.contains(wid));
                connect(st, &QAction::triggered, this, [this, wid] { toggleWindowOnAllDesktops(wid); });
                for (int d = 0; d < m_desktopCount; ++d) {
                    m.addAction(QString("Verplaatsen naar Bureaublad %1").arg(d + 1), this, [this, wid, d] {
                        moveWindowToDesktop(wid, d);
                    });
                }
                m.exec(chip->mapToGlobal(p));
            });
            winRow->addWidget(chip);
        }
        winRow->addStretch();
        outer->addLayout(winRow);
    }

    auto *hl = new QHBoxLayout;
    hl->setSpacing(12);
    hl->addStretch();

    for (int i = 0; i < m_desktopCount; ++i) {
        int winCount = 0;
        for (auto it = m_windowDesktop.cbegin(); it != m_windowDesktop.cend(); ++it) {
            if (it.value() == i || m_stickyAllDesktops.contains(it.key())) ++winCount;
        }
        const QString deskName = QSettings("Arento", "ArentoOS")
            .value(QString("desktops/name_%1").arg(i), QString("Bureaublad %1").arg(i + 1)).toString();
        auto *b = new DropDesktopCard(QString("%1\n%2 venster(s)").arg(deskName).arg(winCount), m_vdeskBar);
        b->setObjectName("deskCard");
        b->setProperty("active", i == m_currentDesktop);
        b->setFixedSize(160, 60);
        b->setFocusPolicy(Qt::NoFocus);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        b->setToolTip("Klik om te wisselen • Sleep venster hierheen • Rechtermuisklik voor naam & achtergrond");
        b->onWinDropped = [this, i](int wid) { moveWindowToDesktop(wid, i); };
        connect(b, &QPushButton::clicked, this, [this, i] { switchVirtualDesktop(i); });
        connect(b, &QWidget::customContextMenuRequested, this, [this, i, deskName, b](const QPoint &p) {
            QMenu m(this);
            m.addAction("Bureaublad hernoemen...", this, [this, i, deskName] {
                closeTaskView();
                bool ok = false;
                const QString renamed = QInputDialog::getText(nullptr, "Bureaublad hernoemen",
                    "Nieuwe naam voor dit bureaublad:", QLineEdit::Normal, deskName, &ok);
                if (ok && !renamed.trimmed().isEmpty()) {
                    QSettings("Arento", "ArentoOS").setValue(QString("desktops/name_%1").arg(i), renamed.trimmed());
                    rebuildVirtualDesktopBar();
                    if (m_vdeskBar) { m_vdeskBar->show(); m_vdeskBar->raise(); }
                }
            });
            m.addAction("Eigen achtergrond kiezen voor dit bureaublad...", this, [this, i] {
                closeTaskView();
                const QString wp = QFileDialog::getOpenFileName(nullptr, "Achtergrond voor bureaublad kiezen",
                    QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
                    "Afbeeldingen (*.png *.jpg *.jpeg *.webp)");
                if (!wp.isEmpty()) setWallpaperForDesktop(i, wp);
            });
            m.exec(b->mapToGlobal(p));
        });
        hl->addWidget(b);
    }

    auto *addBtn = new QPushButton("+ Nieuw bureaublad", m_vdeskBar);
    addBtn->setObjectName("deskCard");
    addBtn->setFixedSize(185, 60);
    addBtn->setFocusPolicy(Qt::NoFocus);
    connect(addBtn, &QPushButton::clicked, this, [this] {
        ++m_desktopCount;
        switchVirtualDesktop(m_desktopCount - 1);
    });
    hl->addWidget(addBtn);
    hl->addStretch();
    outer->addLayout(hl);

    m_vdeskBar->setGeometry(0, height() - m_taskbar->height() - barH, width(), barH);
}

void Desktop::switchVirtualDesktop(int desktopIndex)
{
    const int nextIdx = qBound(0, desktopIndex, m_desktopCount - 1);
    if (nextIdx == m_currentDesktop) {
        closeTaskView();
        if (m_vdeskBar)
            m_vdeskBar->hide();
        return;
    }

    const int prevDesktop = m_currentDesktop;
    const int dir = (nextIdx > prevDesktop) ? 1 : -1;

    // Exit Show Desktop before switching: restore what it hid, so those windows
    // aren't recorded as minimized and external windows come back too
    if (m_showDesktopActive) {
        if (m_x11)
            m_x11->setShowingDesktop(false);
        for (int wid : std::as_const(m_showDesktopHidden)) {
            if (auto *w = m_windows.value(wid, nullptr))
                w->show();
        }
        m_showDesktopActive = false;
        m_showDesktopHidden.clear();
    }

    // Record which windows on the leaving desktop were already minimized (hidden)
    // and cancel any in-flight slide animations so target positions never drift.
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        const int wid = it.key();
        auto *w = it.value();
        if (!w) continue;
        if (auto anim = m_vdeskAnims.take(wid)) {
            anim->stop();
            anim->deleteLater();
            if (m_vdeskTargetPos.contains(wid))
                w->move(m_vdeskTargetPos.take(wid));
        }
        const bool wasOnPrev = (m_windowDesktop.value(wid, 0) == prevDesktop);
        if (wasOnPrev && !m_stickyAllDesktops.contains(wid)) {
            if (!w->isVisible())
                m_vdeskMinimized.insert(wid);
            else
                m_vdeskMinimized.remove(wid);
        }
    }

    m_currentDesktop = nextIdx;
    syncWindowManagerDesktops();

    // Load per-desktop custom wallpaper if configured, or restore default wallpaper
    QString wp = m_desktopWallpapers.value(m_currentDesktop);
    if (wp.isEmpty())
        wp = QSettings("Arento", "ArentoOS").value(QString("desktops/wallpaper_%1").arg(m_currentDesktop)).toString();
    m_switchingDesktopWallpaper = true;
    if (!wp.isEmpty() && QFile::exists(wp)) {
        setWallpaper(wp);
    } else {
        m_wallpaper = m_defaultWallpaper;
        syncBackdrops();
        Acrylic::updateBackdrop(m_wallpaper, QColor(m_bgColor), size());
        update();
        m_taskbar->update();
        for (auto *tb : m_secondaryTaskbars) tb->update();
        for (auto *win : m_windows) win->update();
    }
    m_switchingDesktopWallpaper = false;

    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        const int wid = it.key();
        const bool onThis = (m_windowDesktop.value(wid, 0) == m_currentDesktop) ||
                            m_stickyAllDesktops.contains(wid);
        auto *w = it.value();
        if (!w) continue;
        if (onThis) {
            if (m_vdeskMinimized.contains(wid)) {
                w->hide();
                continue;
            }
            if (!m_stickyAllDesktops.contains(wid)) {
                const QPoint target = w->pos();
                m_vdeskTargetPos[wid] = target;
                w->move(target.x() + dir * 70, target.y());
                w->show();
                auto *anim = new QPropertyAnimation(w, "pos", w);
                anim->setDuration(175);
                anim->setEasingCurve(QEasingCurve::OutCubic);
                anim->setStartValue(QPoint(target.x() + dir * 70, target.y()));
                anim->setEndValue(target);
                m_vdeskAnims[wid] = anim;
                connect(anim, &QObject::destroyed, this, [this, wid] {
                    // QPointer is already cleared here; a live replacement animation stays
                    if (m_vdeskAnims.contains(wid) && !m_vdeskAnims.value(wid)) {
                        m_vdeskAnims.remove(wid);
                        m_vdeskTargetPos.remove(wid);
                    }
                });
                anim->start(QAbstractAnimation::DeleteWhenStopped);
            } else {
                w->show();
            }
        } else {
            w->hide();
        }
    }

    // Clear active window state if the previously active window is no longer on this desktop
    if (m_activeWindowId != -1) {
        const bool activeOnThis = (m_windowDesktop.value(m_activeWindowId, 0) == m_currentDesktop) ||
                                  m_stickyAllDesktops.contains(m_activeWindowId);
        if (!activeOnThis || m_vdeskMinimized.contains(m_activeWindowId)) {
            m_activeWindowId = -1;
            m_taskbar->setActiveWindow(-1);
            for (auto *tb : m_secondaryTaskbars)
                tb->setActiveWindow(-1);
        }
    }

    closeTaskView();
    if (m_vdeskBar)
        m_vdeskBar->hide();
    if (m_desktopHud)
        m_desktopHud->showDesktopIndex(m_currentDesktop, m_desktopCount, size());
    raiseOverlays();
}

void Desktop::showAltTabOverlay()
{
    stepAltTab(+1);
}

QStringList Desktop::buildSwitchList() const
{
    QStringList alive;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        if (m_windowDesktop.value(it.key(), 0) == m_currentDesktop || m_stickyAllDesktops.contains(it.key()))
            alive << QString("i:%1").arg(it.key());
    }
    if (m_wayWindows && m_wayWindows->isAvailable()) { // also has the X11 apps
        for (const auto &window : m_wayWindows->windows())
            alive << QString("w:%1").arg(window.id);
    } else if (m_x11) {
        for (const auto &ew : m_x11->windows())
            alive << QString("x:%1").arg(ew.xid);
    }
    QStringList ordered;
    // Currently focused window first, then most-recently-used order, then everything else
    QString current;
    if (m_x11) {
        const unsigned long ax = m_x11->activeWindowXid();
        for (const auto &ew : m_x11->windows()) {
            if (ew.xid == ax && !ew.minimized) { current = QString("x:%1").arg(ax); break; }
        }
    }
    if (current.isEmpty() && m_windows.contains(m_activeWindowId) && m_windows.value(m_activeWindowId)->isVisible())
        current = QString("i:%1").arg(m_activeWindowId);
    if (!current.isEmpty() && alive.contains(current))
        ordered << current;
    for (const QString &k : m_focusHistory) {
        if (alive.contains(k) && !ordered.contains(k))
            ordered << k;
    }
    for (const QString &k : alive) {
        if (!ordered.contains(k))
            ordered << k;
    }
    return ordered;
}

void Desktop::stepAltTab(int direction)
{
    if (m_altTabOverlay && m_altTabOverlay->isVisible() && !m_altTabKeys.isEmpty()) {
        const int n = m_altTabKeys.size();
        m_altTabIdx = ((m_altTabIdx + direction) % n + n) % n;
        updateAltTabSelection();
        return;
    }
    closeTaskView();
    m_altTabKeys = buildSwitchList();
    if (m_altTabKeys.isEmpty())
        return;
    const int n = m_altTabKeys.size();
    m_altTabIdx = n > 1 ? (direction >= 0 ? 1 : n - 1) : 0;
    buildAltTabOverlay();

    // Commit when Alt is released (works while an external app owns keyboard focus too);
    // refresh the previews about once a second while the switcher stays open.
    if (!m_altTabPoll) {
        m_altTabPoll = new QTimer(this);
        m_altTabPoll->setInterval(40);
        connect(m_altTabPoll, &QTimer::timeout, this, [this] {
            if (!(QGuiApplication::queryKeyboardModifiers() & Qt::AltModifier)) {
                commitAltTab();
                return;
            }
            // Escape reaches an externally focused app, not our event filter
            if (m_globalHotkeys && m_globalHotkeys->escapeIsDown()) {
                cancelAltTab();
                return;
            }
            if (++m_altTabTicks % 25 == 0) {
                for (auto *card : m_altTabCards)
                    card->setThumb(switchThumb(card->key(), card->thumbRect().size() * 2));
            }
        });
    }
    m_altTabTicks = 0;
    m_altTabPoll->start();
}

void Desktop::buildAltTabOverlay()
{
    if (m_altTabOverlay) {
        m_altTabOverlay->hide();
        m_altTabOverlay->deleteLater();
        m_altTabOverlay = nullptr;
    }
    m_altTabCards.clear();
    m_altTabScroll = nullptr;
    const QList<SwitchItem> items = buildSwitchItems(m_altTabKeys, QSize(640, 400));
    // Keys whose window vanished are dropped so indices match the cards
    QStringList keys;
    for (const auto &it : items)
        keys << it.key;
    if (keys.isEmpty()) {
        cancelAltTab();
        return;
    }
    if (keys != m_altTabKeys) {
        const QString selKey = m_altTabKeys.value(m_altTabIdx);
        m_altTabKeys = keys;
        m_altTabIdx = qMax(0, keys.indexOf(selKey));
    }
    m_altTabIdx = qBound(0, m_altTabIdx, int(m_altTabKeys.size()) - 1);

    // Separate override-redirect top-level so it appears above external (X11) apps as well
    m_altTabOverlay = new QWidget(this, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                                            | Qt::X11BypassWindowManagerHint | Qt::WindowDoesNotAcceptFocus
                                            | Qt::Tool);
    m_altTabOverlay->setAttribute(Qt::WA_TranslucentBackground);
    m_altTabOverlay->setAttribute(Qt::WA_ShowWithoutActivating);
    m_altTabOverlay->setAccessibleName(QStringLiteral("Taakwisselaar"));
    auto *frame = new AcrylicPanel(m_dark, m_altTabOverlay);
    frame->setObjectName("altTab");

    const QRect screenRect = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry() : geometry();
    // Windows 11: previews ~160 px high, rows wrap at ~85% of the screen width; the panel
    // never grows past ~85% of the screen height (smaller previews first, then it scrolls)
    const int maxW = int(screenRect.width() * 0.85) - 32;
    const int maxH = int(screenRect.height() * 0.85) - 32;
    QList<QSize> aspects;
    for (const auto &it : items)
        aspects << it.aspect;
    const int baseH = screenRect.height() >= 900 ? 160 : 130;
    const int thumbH = fitThumbHeightIn(aspects, QRect(0, 0, maxW, maxH), 4, baseH, 90);
    const bool scroll = !thumbLayoutFits(aspects, QRect(0, 0, maxW, maxH), 4, thumbH);

    m_altTabScroll = new QScrollArea(frame);
    m_altTabScroll->setFrameShape(QFrame::NoFrame);
    m_altTabScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_altTabScroll->setVerticalScrollBarPolicy(scroll ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
    m_altTabScroll->setFocusPolicy(Qt::NoFocus);
    m_altTabScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    m_altTabScroll->viewport()->setAutoFillBackground(false);
    auto *content = new QWidget;
    content->setAutoFillBackground(false);
    m_altTabScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent;"));
    m_altTabScroll->setWidget(content);

    QList<QSize> sizes;
    for (int i = 0; i < items.size(); ++i) {
        auto *card = new WindowThumbCard(items.at(i), thumbH, m_dark, content);
        card->setSelected(i == m_altTabIdx);
        connect(card, &WindowThumbCard::activated, this, [this](const QString &key) {
            m_altTabIdx = qMax(0, m_altTabKeys.indexOf(key));
            commitAltTab();
        });
        connect(card, &WindowThumbCard::closeRequested, this, [this](const QString &key) {
            const int idx = m_altTabKeys.indexOf(key);
            if (!closeSwitchKey(key))
                return; // refused: the window is still open, keep its card
            m_altTabKeys.removeAll(key);
            if (m_altTabKeys.isEmpty()) {
                cancelAltTab();
                return;
            }
            if (idx >= 0 && idx < m_altTabIdx)
                --m_altTabIdx;
            // Keep the index valid right away: Alt may be released before the rebuild runs
            m_altTabIdx = qBound(0, m_altTabIdx, int(m_altTabKeys.size()) - 1);
            QTimer::singleShot(0, this, [this] { if (m_altTabOverlay) buildAltTabOverlay(); });
        });
        sizes << card->size();
        m_altTabCards << card;
    }
    int rowW = 0;
    for (const QSize &s : sizes)
        rowW += s.width() + 4;
    const int sbW = scroll ? 14 : 0;
    const QRect area(0, 0, qMin(maxW - sbW, qMax(0, rowW - 4)), 100000);
    const QList<QRect> rects = layoutThumbCards(sizes, area, 4);
    QRect bounds;
    for (int i = 0; i < rects.size(); ++i)
        bounds = bounds.united(rects.at(i));
    // layoutThumbCards centers vertically in the (huge) area: shift everything to the top
    for (int i = 0; i < rects.size(); ++i)
        m_altTabCards.at(i)->setGeometry(rects.at(i).translated(-bounds.left(), -bounds.top()));
    content->resize(bounds.width(), bounds.height());
    const QSize view(bounds.width() + sbW, qMin(bounds.height(), maxH));
    m_altTabScroll->setGeometry(16, 16, view.width(), view.height());
    frame->setGeometry(0, 0, view.width() + 32, view.height() + 32);
    m_altTabOverlay->resize(frame->size());
    m_altTabOverlay->move(screenRect.center() - QPoint(m_altTabOverlay->width() / 2, m_altTabOverlay->height() / 2));
    frame->setBackdrop(blurredScreenBackdrop(m_altTabOverlay->geometry()));
    m_altTabOverlay->show();
    m_altTabOverlay->raise();
    updateAltTabSelection();
    updateLiveCapturePolicy();
}

void Desktop::updateAltTabSelection()
{
    for (int i = 0; i < m_altTabCards.size(); ++i)
        m_altTabCards.at(i)->setSelected(i == m_altTabIdx);
    if (m_altTabScroll && m_altTabIdx >= 0 && m_altTabIdx < m_altTabCards.size())
        m_altTabScroll->ensureWidgetVisible(m_altTabCards.at(m_altTabIdx), 0, 8);
}

void Desktop::cancelAltTab()
{
    if (m_altTabPoll) m_altTabPoll->stop();
    m_altTabCards.clear();
    m_altTabKeys.clear();
    m_altTabScroll = nullptr;
    if (m_altTabOverlay) {
        m_altTabOverlay->hide();
        m_altTabOverlay->deleteLater();
        m_altTabOverlay = nullptr;
    }
    updateLiveCapturePolicy();
}

void Desktop::commitAltTab()
{
    const QString key = (m_altTabIdx >= 0 && m_altTabIdx < m_altTabKeys.size()) ? m_altTabKeys.at(m_altTabIdx) : QString();
    cancelAltTab();
    activateSwitchKey(key);
}

void Desktop::showAppPreview(const QString &appId, const QPoint &globalTopCenter)
{
    if (m_previewHideTimer)
        m_previewHideTimer->stop();

    int matchId = -1;
    for (auto it = m_windowAppIds.cbegin(); it != m_windowAppIds.cend(); ++it) {
        if (it.value() == appId && m_windows.contains(it.key())
            && m_windowDesktop.value(it.key(), 0) == m_currentDesktop) {
            matchId = it.key();
            break;
        }
    }

    // Also support live X11 thumbnails for external apps (Zen Browser, ONLYOFFICE, Terminal, etc.)
    unsigned long extXid = 0;
    QString extTitle;
    if (matchId == -1 && m_x11) {
        const DesktopAppEntry installed = AppIndex::appForPinId(appId); // empty for built-in apps
        for (const auto &ew : m_x11->windows()) {
            if (ew.mappedAppId == appId || appId == QString("ext:%1").arg(ew.xid)
                || (!installed.desktopFile.isEmpty() && AppIndex::matchesWmClass(installed, ew.wmClass))) {
                extXid = ew.xid;
                extTitle = ew.title;
                break;
            }
        }
    }
    if (matchId == -1 && extXid == 0) {
        hideAppPreview();
        return;
    }

    const int partnerId = (matchId != -1) ? m_snapGroups.value(matchId, -1) : -1;
    const bool hasGroup = (partnerId != -1 && m_windows.contains(partnerId));

    // Detect active MPRIS2 media service for media apps (Spotify, Mediaspeler, VLC, Browser)
    QString mprisService;
    if (auto *iface = QDBusConnection::sessionBus().interface()) {
        for (const QString &svc : iface->registeredServiceNames().value()) {
            if (svc.startsWith("org.mpris.MediaPlayer2.")) {
                if (appId == "mediaplayer" || appId == "browser" || svc.contains(appId, Qt::CaseInsensitive)
                    || svc.contains("spotify", Qt::CaseInsensitive) || svc.contains("vlc", Qt::CaseInsensitive)
                    || svc.contains("mpv", Qt::CaseInsensitive)) {
                    mprisService = svc;
                    break;
                }
            }
        }
    }
    const bool showMediaControls = (!mprisService.isEmpty() || appId == "mediaplayer");

    if (m_previewLiveTimer) {
        m_previewLiveTimer->stop();
        m_previewLiveTimer->deleteLater();
        m_previewLiveTimer = nullptr;
    }
    if (m_previewPopup) {
        m_previewPopup->deleteLater();
        m_previewPopup = nullptr;
    }
    m_previewPopup = new QWidget(this);
    m_previewPopup->setObjectName("previewCard");
    int cardH = 164;
    if (hasGroup) cardH += 32;
    if (showMediaControls) cardH += 34;
    m_previewPopup->setFixedSize(hasGroup ? 248 : 232, cardH);
    m_previewPopup->setStyleSheet(m_dark
        ? "QWidget#previewCard { background: rgba(34, 34, 38, 250); border: 1px solid #484850; border-radius: 10px; }"
          "QLabel { color: #f3f3f3; background: transparent; }"
          "QPushButton { background: transparent; border: none; color: #f3f3f3; border-radius: 4px; }"
          "QPushButton:hover { background: rgba(255,255,255,28); }"
          "QPushButton#closeThumbBtn:hover { background: #c42b1c; color: white; }"
          "QPushButton#groupBtn { background: rgba(0,103,192,45); color: #60cdff; border: 1px solid rgba(96,205,255,70); border-radius: 6px; padding: 4px 8px; font-size: 11px; }"
          "QPushButton#groupBtn:hover { background: #0067c0; color: white; }"
        : "QWidget#previewCard { background: rgba(248, 249, 251, 252); border: 1px solid #d4d4d8; border-radius: 10px; }"
          "QLabel { color: #1a1a1a; background: transparent; }"
          "QPushButton { background: transparent; border: none; color: #1a1a1a; border-radius: 4px; }"
          "QPushButton:hover { background: rgba(0,0,0,16); }"
          "QPushButton#closeThumbBtn:hover { background: #c42b1c; color: white; }"
          "QPushButton#groupBtn { background: #e5f1fb; color: #0067c0; border: 1px solid #bfdbfe; border-radius: 6px; padding: 4px 8px; font-size: 11px; }"
          "QPushButton#groupBtn:hover { background: #0067c0; color: white; }");

    auto *vl = new QVBoxLayout(m_previewPopup);
    vl->setContentsMargins(10, 8, 10, 10);
    vl->setSpacing(6);

    auto *hdr = new QHBoxLayout();
    const QString titleText = (matchId != -1) ? m_windows.value(matchId)->title() : extTitle;
    auto *ttl = new QLabel(titleText, m_previewPopup);
    ttl->setStyleSheet("font-size: 11px; font-weight: bold;");
    hdr->addWidget(ttl, 1);

    // Close button works for BOTH internal WinWindows and external X11 apps
    auto *cls = new QPushButton("\u2715", m_previewPopup);
    cls->setObjectName("closeThumbBtn");
    cls->setFixedSize(22, 22);
    cls->setToolTip("Venster sluiten");
    connect(cls, &QPushButton::clicked, this, [this, matchId, extXid] {
        hideAppPreview();
        if (matchId != -1) closeWindow(matchId);
        else if (m_x11 && extXid != 0) m_x11->closeWindow(extXid);
    });
    hdr->addWidget(cls);
    vl->addLayout(hdr);

    auto *thumbBtn = new QPushButton(m_previewPopup);
    thumbBtn->setFlat(true);
    thumbBtn->setAttribute(Qt::WA_Hover, true);
    auto refreshThumb = [this, thumbBtn, matchId, extXid]() {
        if (!thumbBtn) return;
        QPixmap thumbPm;
        if (matchId != -1 && m_windows.contains(matchId))
            thumbPm = m_windows.value(matchId)->grab().scaled(208, 116, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        else if (m_x11 && extXid != 0)
            thumbPm = m_x11->captureWindowThumbnail(extXid, QSize(208, 116));
        if (!thumbPm.isNull()) {
            thumbBtn->setIcon(QIcon(thumbPm));
            thumbBtn->setIconSize(QSize(208, 116));
        }
    };
    refreshThumb();
    thumbBtn->setStyleSheet("QPushButton { background: transparent; border: none; }");
    connect(thumbBtn, &QPushButton::clicked, this, [this, matchId, extXid] {
        hideAppPreview();
        if (matchId != -1) activateWindow(matchId);
        else if (m_x11 && extXid != 0) m_x11->toggleWindow(extXid);
    });
    vl->addWidget(thumbBtn, 1);

    // Live 8fps video-frame thumbnail refresh while hover preview is open
    m_previewLiveTimer = new QTimer(m_previewPopup);
    m_previewLiveTimer->setInterval(125);
    connect(m_previewLiveTimer, &QTimer::timeout, m_previewPopup, refreshThumb);
    m_previewLiveTimer->start();

    // Activate Aero Peek while previewing an internal window
    if (matchId != -1)
        beginAeroPeek(matchId);

    // Media transport buttons (Prev / Play-Pause / Next) directly inside thumbnail preview
    if (showMediaControls) {
        auto *mediaRow = new QHBoxLayout();
        mediaRow->setSpacing(8);
        mediaRow->addStretch();
        auto sendMpris = [mprisService](const QString &method) {
            if (!mprisService.isEmpty()) {
                // A plain method call: a QDBusInterface would first introspect the player synchronously
                QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
                    mprisService, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", method));
            }
        };
        auto *prevBtn = new QPushButton(m_previewPopup);
        prevBtn->setIcon(WinIcons::fluentGlyph("previous", 16, m_dark ? Qt::white : QColor("#1a1a1a")));
        auto *playBtn = new QPushButton(m_previewPopup);
        playBtn->setIcon(WinIcons::fluentGlyph("play", 16, m_dark ? Qt::white : QColor("#1a1a1a")));
        auto *nextBtn = new QPushButton(m_previewPopup);
        nextBtn->setIcon(WinIcons::fluentGlyph("next", 16, m_dark ? Qt::white : QColor("#1a1a1a")));
        for (auto *mb : {prevBtn, playBtn, nextBtn}) {
            mb->setFixedSize(34, 26);
            mb->setFocusPolicy(Qt::NoFocus);
        }
        prevBtn->setToolTip("Vorige");
        playBtn->setToolTip("Afspelen / Pauzeren");
        nextBtn->setToolTip("Volgende");
        connect(prevBtn, &QPushButton::clicked, this, [sendMpris] { sendMpris("Previous"); });
        connect(playBtn, &QPushButton::clicked, this, [sendMpris] { sendMpris("PlayPause"); });
        connect(nextBtn, &QPushButton::clicked, this, [sendMpris] { sendMpris("Next"); });
        mediaRow->addWidget(prevBtn);
        mediaRow->addWidget(playBtn);
        mediaRow->addWidget(nextBtn);
        mediaRow->addStretch();
        vl->addLayout(mediaRow);
    }

    if (hasGroup) {
        auto *grpBtn = new QPushButton(
            QString("Snap-groep: %1 + %2").arg(titleText, m_windows.value(partnerId)->title()),
            m_previewPopup);
        grpBtn->setObjectName("groupBtn");
        grpBtn->setFocusPolicy(Qt::NoFocus);
        connect(grpBtn, &QPushButton::clicked, this, [this, matchId, partnerId] {
            hideAppPreview();
            activateWindow(partnerId);
            activateWindow(matchId);
        });
        vl->addWidget(grpBtn);
    }

    const QPoint localCenter = mapFromGlobal(globalTopCenter);
    const int px = qBound(10, localCenter.x() - m_previewPopup->width() / 2, width() - m_previewPopup->width() - 10);
    const int py = height() - m_taskbar->height() - m_previewPopup->height() - 10;
    if ((DisplayBackend::isX11() || DisplayBackend::isWayland()) && !m_previewPopup->property("_arento_floating").toBool()) {
        PopupHost::makeFloating(m_previewPopup, this, PopupHost::Options{false, true, false});
    }
    const QPoint prevLocal(px, py);
    m_previewPopup->move(m_previewPopup->isWindow() ? mapToGlobal(prevLocal) : prevLocal);
    if (m_previewPopup->isWindow())
        PopupHost::present(m_previewPopup);
    else {
        m_previewPopup->show();
        m_previewPopup->raise();
    }
}

void Desktop::beginAeroPeek(int targetWinId)
{
    m_aeroPeekActive = true;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        auto *w = it.value();
        if (!w || !w->isVisible()) continue;
        if (it.key() == targetWinId) {
            if (qobject_cast<QGraphicsOpacityEffect *>(w->graphicsEffect()))
                w->setGraphicsEffect(nullptr);
            w->raise();
        } else {
            auto *eff = new QGraphicsOpacityEffect(w);
            eff->setOpacity(0.14);
            w->setGraphicsEffect(eff);
        }
    }
    if (m_previewPopup) m_previewPopup->raise();
    m_taskbar->raise();
}

void Desktop::endAeroPeek()
{
    if (!m_aeroPeekActive)
        return;
    m_aeroPeekActive = false;
    for (auto *w : m_windows) {
        if (!w) continue;
        if (qobject_cast<QGraphicsOpacityEffect *>(w->graphicsEffect()))
            w->setGraphicsEffect(nullptr);
        w->setDarkTheme(m_dark); // restores elevation shadow cleanly
    }
}

void Desktop::hideAppPreview()
{
    if (m_previewLiveTimer)
        m_previewLiveTimer->stop();
    endAeroPeek();
    if (m_previewPopup)
        m_previewPopup->hide();
}

void Desktop::toggleShowDesktop()
{
    hidePopups();
    auto isOnCurrentDesktop = [this](int wid) {
        return m_windowDesktop.value(wid, 0) == m_currentDesktop || m_stickyAllDesktops.contains(wid);
    };

    bool anyVisible = false;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        if (it.value() && isOnCurrentDesktop(it.key()) && it.value()->isVisible()) {
            anyVisible = true;
            break;
        }
    }
    if (!anyVisible && m_x11 && !m_showDesktopActive) {
        for (const auto &ew : m_x11->windows()) {
            if (!ew.minimized) {
                anyVisible = true;
                break;
            }
        }
    }

    if (anyVisible || !m_showDesktopActive) {
        // Hiding again within one session keeps what was hidden before, so it all comes back
        if (!m_showDesktopActive)
            m_showDesktopHidden.clear();
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            if (it.value() && isOnCurrentDesktop(it.key()) && it.value()->isVisible()) {
                m_showDesktopHidden.insert(it.key());
                it.value()->hide();
            }
        }
        if (m_x11)
            m_x11->setShowingDesktop(true);
        m_showDesktopActive = true;
        m_activeWindowId = -1;
        m_taskbar->setActiveWindow(-1);
    } else {
        for (int wid : std::as_const(m_showDesktopHidden)) {
            if (auto *w = m_windows.value(wid, nullptr); w && isOnCurrentDesktop(wid)) {
                w->show();
                w->raise();
            }
        }
        m_showDesktopHidden.clear();
        if (m_x11)
            m_x11->setShowingDesktop(false);
        m_showDesktopActive = false;
    }
    raiseOverlays();
}

void Desktop::toggleChevronPopup()
{
    const bool showNow = !m_chevronPopup->isVisible() && !PopupHost::consumeRecentAutoHide(m_chevronPopup);
    hidePopups();
    if (showNow) {
        m_chevronPopup->setItems(m_taskbar->overflowTrayItems());
        placeChildren();
        PopupHost::present(m_chevronPopup);
    }
    raiseOverlays();
}

void Desktop::toggleLangPopup()
{
    const bool showNow = !m_langPopup->isVisible() && !PopupHost::consumeRecentAutoHide(m_langPopup);
    hidePopups();
    if (showNow) { placeChildren(); PopupHost::present(m_langPopup); }
    raiseOverlays();
}

void Desktop::toggleQuickSettings()
{
    const bool showNow = !m_quickSettings->isVisible() && !PopupHost::consumeRecentAutoHide(m_quickSettings);
    hidePopups();
    if (showNow) {
        m_quickSettings->setOverlayState(m_magnifier && m_magnifier->isVisible(),
                                         m_captions && m_captions->isVisible());
        m_quickSettings->resetToMain();
        placeChildren();
        animatePopupShow(m_quickSettings);
    }
    raiseOverlays();
}

void Desktop::toggleCalendar()
{
    const bool showNow = !m_calendarPopup->isVisible() && !PopupHost::consumeRecentAutoHide(m_calendarPopup);
    hidePopups();
    if (showNow) {
        placeChildren();
        animatePopupShow(m_calendarPopup);
    }
    raiseOverlays();
}

void Desktop::syncExternalThemes(bool dark)
{
    // Windows 11 typography for every app, not just the shell
    FluentFont::exportForSystem();
    // Windows 11 GTK theme (theme/gtk, installed to /usr/share/themes/Arento-Light|Dark);
    // Adwaita is the fallback when it is not installed (e.g. run from the build tree).
    const bool arentoGtk = QFile::exists(QStringLiteral("/usr/share/themes/Arento-Light/gtk-3.0/gtk.css"));
    const bool arentoIcons = QFile::exists(QStringLiteral("/usr/share/icons/Arento/index.theme"));
    const QString themeName = arentoGtk ? (dark ? "Arento-Dark" : "Arento-Light")
                                        : (dark ? "Adwaita-dark" : "Adwaita");
    const QString iconTheme = arentoIcons ? QStringLiteral("Arento") : QStringLiteral("Adwaita");
    const QString gtkIni = QString(
        "[Settings]\n"
        "gtk-application-prefer-dark-theme=%1\n"
        "gtk-theme-name=%2\n"
        "gtk-icon-theme-name=%3\n"
        "gtk-cursor-theme-name=Adwaita\n"
        "gtk-cursor-theme-size=%4\n"
        "gtk-font-name=Selawik 10\n"
        "gtk-decoration-layout=:minimize,maximize,close\n")
        .arg(dark ? "1" : "0", themeName, iconTheme, QString::number(A11yI18n::cursorSizePx()));
    const QString fluentCss = FluentChrome::generateGtkCss(dark);

    // 1. Sync GTK3 & GTK4 (libadwaita / GIMP / ONLYOFFICE / Zen Browser) with Fluent CSD CSS
    for (const QString &sub : QStringList{"/.config/gtk-3.0", "/.config/gtk-4.0"}) {
        // GTK3 gets everything from the Arento theme; the Fluent CSD overrides stay for
        // GTK4 (libadwaita ignores gtk-theme-name and only reads the user gtk.css).
        const QString gtkCss = (arentoGtk && sub.endsWith(QLatin1String("gtk-3.0")))
            ? QStringLiteral("/* Arento OS: styled by the system Arento-Light/Arento-Dark GTK theme. */\n")
            : fluentCss;
        const QString dir = QDir::homePath() + sub;
        QDir().mkpath(dir);
        QSaveFile f(dir + "/settings.ini");
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(gtkIni.toUtf8());
            f.commit();
        }
        QSaveFile css(dir + "/gtk.css");
        if (css.open(QIODevice::WriteOnly | QIODevice::Text)) {
            css.write(gtkCss.toUtf8());
            css.commit();
        }
    }

    // 2. Sync xdg-desktop-portal / GNOME / Firefox / Chromium / Electron color-scheme
    QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "color-scheme",
                                          dark ? "prefer-dark" : "prefer-light"});
    QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "gtk-theme", themeName});
    QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "font-name", "Selawik 10"});
    QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "icon-theme", iconTheme});

    // 3. Sync Qt5 & Qt6 external apps (qt5ct / qt6ct; arento-session selects them when both
    //    are installed, because Qt 5's gtk3 platform theme does not apply the GTK palette).
    //    Each tool ships its own colour schemes; file dialogs stay GTK.
    for (const QString &tool : QStringList{QStringLiteral("qt5ct"), QStringLiteral("qt6ct")}) {
        const QString qtIni = QString(
            "[Appearance]\n"
            "style=Fusion\n"
            "icon_theme=%1\n"
            "standard_dialogs=gtk3\n"
            "custom_palette=true\n"
            "color_scheme_path=/usr/share/%2/colors/%3.conf\n"
            "\n"
            // Without [Fonts] qt5ct/qt6ct use the UI font for FixedFont as well, so text columns
            // in external apps lose their alignment. QFont::toString() 10-field form (read by Qt 5
            // and Qt 6); quoted, or QSettings splits the value at the commas into a list.
            "[Fonts]\n"
            "general=\"Selawik,10,-1,5,50,0,0,0,0,0\"\n"
            "fixed=\"Monospace,10,-1,2,50,0,0,0,1,0\"\n")
            .arg(iconTheme, tool, dark ? QStringLiteral("darker") : QStringLiteral("airy"));
        const QString full = QDir::homePath() + "/.config/" + tool + "/" + tool + ".conf";
        QDir().mkpath(QFileInfo(full).absolutePath());
        QSaveFile f(full);
        if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
            f.write(qtIni.toUtf8());
            f.commit();
        }
    }

    // 4. Sync Openbox titlebar theme (Arento-Dark vs Arento-Light) and reconfigure live
    const QString obRc = QDir::homePath() + "/.config/openbox/rc.xml";
    if (QFile::exists(obRc)) {
        QFile in(obRc);
        if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QString xml = QString::fromUtf8(in.readAll());
            in.close();
            const QString targetTheme = AppConnect::windowThemeName(dark);
            xml.replace(QRegularExpression("<theme>\\s*<name>[^<]*</name>"),
                        QString("<theme>\n    <name>%1</name>").arg(targetTheme));
            // Win11 title bar order: app icon + title left, minimise/maximise/close right
            xml.replace(QStringLiteral("<titleLayout>LIMC</titleLayout>"), QStringLiteral("<titleLayout>NLIMC</titleLayout>"));
            if (!xml.contains("Arento Fluent CSD") && xml.contains("</applications>")) {
                xml.replace("</applications>", FluentChrome::generateOpenboxAppRules() + "</applications>");
            }
            QSaveFile out(obRc);
            if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
                out.write(xml.toUtf8());
                if (out.commit())
                    QProcess::startDetached("openbox", {"--reconfigure"});
            }
        }
    }

    // 5. Configure Wine X11 Driver to skip double Openbox titlebars
    FluentChrome::applyWineDecorations(QString(), dark);
}

// Switches of Instellingen > Systeem > Multitasking; everything is on until it is switched off
static bool multitaskingOn(const char *name)
{
    return QSettings("Arento", "ArentoOS").value(QStringLiteral("multitasking/") + QLatin1String(name), true).toBool();
}

void Desktop::onWindowDragMoved(int id, const QPoint &desktopPos)
{
    auto *win = m_windows.value(id, nullptr);
    if (!win || !m_snapBar || !m_snapPreview)
        return;
    if (!QSettings("Arento", "ArentoOS").value("multitasking/snapLayouts", true).toBool())
        return; // Snap Layouts uitgeschakeld in Instellingen > Multitasking

    // Show Top-of-Screen Snap Bar when dragging near top edge (or while hovering inside it)
    if (desktopPos.y() <= 16 || (m_snapBar->isVisible() && desktopPos.y() <= m_snapBar->height() + 26)) {
        m_snapBar->showAnimated(width());
        const WinWindow::SnapZone z = m_snapBar->hitTest(desktopPos);
        if (z != WinWindow::SnapNone)
            m_snapPreview->showAt(win->snapRectFor(z));
        else
            m_snapPreview->hidePreview();
    } else {
        m_snapBar->hideAnimated();
        const QRect workArea(0, 0, width(), height() - m_taskbar->height());
        if (!multitaskingOn("snapEdges"))
            m_snapPreview->hidePreview();
        else if (desktopPos.x() <= 10)
            m_snapPreview->showAt(win->snapRectFor(WinWindow::SnapLeft));
        else if (desktopPos.x() >= workArea.width() - 10)
            m_snapPreview->showAt(win->snapRectFor(WinWindow::SnapRight));
        else
            m_snapPreview->hidePreview();
    }
    raiseOverlays();
}

void Desktop::onWindowDragFinished(int id, const QPoint &desktopPos, bool *handled)
{
    auto *win = m_windows.value(id, nullptr);
    if (m_snapPreview)
        m_snapPreview->hidePreview();
    if (win && m_snapBar && m_snapBar->isVisible()) {
        const WinWindow::SnapZone z = m_snapBar->hitTest(desktopPos);
        m_snapBar->hideAnimated();
        if (z != WinWindow::SnapNone) {
            win->snapTo(z);
            if (handled) *handled = true;
            return;
        }
    }
    if (m_snapBar)
        m_snapBar->hideAnimated();
}

void Desktop::onWindowSnapped(int id, int zoneInt)
{
    if (m_windows.value(id, nullptr))
        startSnapAssist(static_cast<WinWindow::SnapZone>(zoneInt), id, 0);
}

void Desktop::startSnapAssist(WinWindow::SnapZone zone, int winId, unsigned long xid)
{
    if (!multitaskingOn("snapAssist"))
        return;
    m_assistUsed.clear();
    m_assistUsedExt.clear();
    if (winId >= 0)
        m_assistUsed.insert(winId);
    if (xid != 0)
        m_assistUsedExt.insert(xid);
    m_assistOwnerXid = xid;
    m_assistZones = WindowSnap::remaining(zone);
    offerNextSnapZone();
}

void Desktop::offerNextSnapZone()
{
    if (!m_snapAssist || m_assistZones.isEmpty())
        return;
    const QRect workArea(0, 0, width(), height() - m_taskbar->height());
    QList<SnapAssistCandidate> candidates;
    QSet<int> taken; // zones that another window already fills
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
        if (m_assistUsed.contains(it.key()) || m_windowDesktop.value(it.key(), 0) != m_currentDesktop)
            continue;
        auto *w = it.value();
        if (w->isVisible() && w->snapZone() != WinWindow::SnapNone)
            taken.insert(int(w->snapZone()));
        candidates.append({it.key(), w->title(), w->grab(), 0});
    }
    if (m_x11) {
        const QPoint origin = mapToGlobal(QPoint(0, 0));
        for (const auto &ew : m_x11->windows()) {
            if (ew.minimized || m_assistUsedExt.contains(ew.xid))
                continue;
            const auto zone = WindowSnap::zoneOf(ew.geometry.translated(-origin), workArea, 48);
            if (zone != WinWindow::SnapNone)
                taken.insert(int(zone));
            candidates.append({-1, ew.title, m_x11->captureWindowThumbnail(ew.xid, QSize(190, 106)), ew.xid});
        }
    }
    while (!m_assistZones.isEmpty() && taken.contains(int(m_assistZones.first())))
        m_assistZones.removeFirst();
    if (candidates.isEmpty() || m_assistZones.isEmpty())
        return;
    const WinWindow::SnapZone zone = m_assistZones.takeFirst();
    m_snapAssist->present(WindowSnap::zoneRect(workArea, zone), zone, candidates);
    raiseOverlays();
}

void Desktop::peekDesktop()
{
    if (m_showDesktopActive)
        return;
    toggleShowDesktop();
    auto *wait = new QTimer(this);
    connect(wait, &QTimer::timeout, this, [this, wait] {
        if (QGuiApplication::queryKeyboardModifiers() & Qt::MetaModifier)
            return;
        wait->deleteLater();
        wait->stop();
        if (m_showDesktopActive)
            toggleShowDesktop();
    });
    wait->start(120);
}

void Desktop::onExternalWindowSnapped(unsigned long xid, int zoneInt)
{
    if (!m_x11 || xid == 0)
        return;
    const auto zone = static_cast<WinWindow::SnapZone>(zoneInt);
    const QRect area = screenWorkArea(QGuiApplication::screenAt(m_x11->frameGeometry(xid).center()));
    snapExternalTo(xid, externalSnap(xid), area, zone);
}

void Desktop::snapExternalTo(unsigned long xid, ExternalSnap state, const QRect &area, WinWindow::SnapZone zone)
{
    // SnapNone here means the whole work area, as dragging to the top edge does
    state.zone = zone;
    state.maximized = zone == WinWindow::SnapNone;
    state.rect = state.maximized ? area : WindowSnap::zoneRect(area, zone);
    m_x11->snapWindow(xid, state.rect);
    state.since.start();
    m_extSnaps.insert(xid, state);
    if (state.maximized)
        return;
    if (m_lastSnappedExtXid != 0 && m_lastSnappedExtXid != xid && m_x11->isTrackedWindow(m_lastSnappedExtXid)) {
        m_extSnapGroups.insert(xid, m_lastSnappedExtXid);
        m_extSnapGroups.insert(m_lastSnappedExtXid, xid);
    }
    m_lastSnappedExtXid = xid;
    if (area.topLeft() == mapToGlobal(QPoint(0, 0)))
        startSnapAssist(zone, -1, xid);
}

void Desktop::toggleSnapPicker()
{
    if (!m_snapPicker || !QSettings("Arento", "ArentoOS").value("multitasking/snapLayouts", true).toBool())
        return;
    if (m_snapPicker->isVisible()) {
        m_snapPicker->hideAnimated();
        return;
    }
    m_snapPickerXid = activeExternalWindow(); // before the bar itself becomes the active window
    if (m_snapPickerXid != 0 || m_windows.contains(m_activeWindowId))
        m_snapPicker->showInteractive(width());
}

// The window manager moves the windows of programs; following them is the only way to know
// that one is dragged. Checked 5 times a second, and closely only while the button is down.
void Desktop::followExternalDrag()
{
    if (!m_x11 || !m_snapBar || !m_extSnapPreview)
        return;
    const bool down = m_x11->primaryButtonDown();
    ExternalDrag &drag = m_extDrag;
    if (!drag.buttonDown) {
        if (!down)
            return;
        drag = ExternalDrag{};
        drag.buttonDown = true;
        drag.before = m_x11->windows();
        m_extDragTimer->start();
        return;
    }
    const QPoint cursor = QCursor::pos();
    if (down && drag.xid == 0) {
        const unsigned long active = m_x11->queryActiveWindow();
        for (const ExternalWindow &ew : std::as_const(drag.before)) {
            if (ew.xid != active || ew.minimized)
                continue;
            const QRect now = m_x11->liveFrameGeometry(active);
            const QRect old = m_x11->withFrame(active, ew.geometry);
            if (now.size() == old.size() && (now.topLeft() - old.topLeft()).manhattanLength() > 12
                && now.adjusted(-40, -40, 40, 40).contains(cursor)) {
                drag.xid = active;
                drag.state = externalSnapAt(active, old);
                if (m_extSnapFlyout)
                    m_extSnapFlyout->hide();
            }
        }
    }
    const bool layouts = QSettings("Arento", "ArentoOS").value("multitasking/snapLayouts", true).toBool();
    QScreen *screen = QGuiApplication::screenAt(cursor);
    const QRect area = screenWorkArea(screen);
    WinWindow::SnapZone zone = WinWindow::SnapNone;
    bool maximize = false;
    if (drag.xid != 0 && layouts && screen) {
        const QRect full = screen->geometry();
        const bool main = screen == QGuiApplication::primaryScreen();
        const QPoint local = mapFromGlobal(cursor);
        const bool nearTop = cursor.y() <= full.top() + 16;
        if (main && (nearTop || (m_snapBar->isVisible() && local.y() <= m_snapBar->height() + 26))) {
            m_snapBar->showAnimated(width());
            zone = m_snapBar->hitTest(local);
        } else {
            m_snapBar->hideAnimated();
        }
        if (zone == WinWindow::SnapNone && multitaskingOn("snapEdges")) {
            zone = WindowSnap::edgeZone(cursor, full);
            maximize = zone == WinWindow::SnapNone && cursor.y() <= full.top() + 1;
        }
    }
    if (down) {
        if (zone != WinWindow::SnapNone || maximize)
            m_extSnapPreview->showAt(maximize ? area : WindowSnap::zoneRect(area, zone));
        else
            m_extSnapPreview->hidePreview();
        if (m_snapBar->isVisible())
            m_snapBar->raise();
        return;
    }

    // Released
    m_extDragTimer->stop();
    m_extSnapPreview->hidePreview();
    const ExternalDrag done = drag;
    drag = ExternalDrag{};
    if (done.xid == 0)
        return;
    m_snapBar->hideAnimated();
    QTimer::singleShot(60, this, [this, done, zone, maximize, area, cursor] { // the window manager lets go first
        if (zone != WinWindow::SnapNone || maximize) {
            snapExternalTo(done.xid, done.state, area, zone);
            return;
        }
        m_extSnaps.remove(done.xid);
        const bool filled = done.state.maximized || done.state.zone != WinWindow::SnapNone;
        if (!filled || !done.state.normal.isValid())
            return;
        // Dragged away from its place: the earlier size again, still under the pointer
        const QRect now = m_x11->liveFrameGeometry(done.xid);
        QRect back(now.topLeft(), done.state.normal.size());
        const qreal along = qreal(cursor.x() - now.left()) / qMax(1, now.width());
        back.moveLeft(cursor.x() - qRound(along * back.width()));
        m_x11->snapWindow(done.xid, back, false);
    });
}

void Desktop::pollExternalMaximizeHover()
{
    if (!m_x11 || !m_extSnapFlyout)
        return;
    if (m_extSnapFlyout->isVisible()) {
        // The pointer may leave without ever having been over the flyout, and the window can close
        const QPoint at = QCursor::pos();
        QRect stay;
        for (const auto &ew : m_x11->windows()) {
            if (ew.xid == m_extSnapFlyout->targetXid() && !ew.minimized)
                stay = m_extSnapFlyout->geometry().united(ExternalSnapFlyout::maximizeButtonHitRect(ew.geometry));
        }
        m_extHoverTicks = stay.contains(at) ? 0 : m_extHoverTicks + 1;
        if (!stay.isValid() || m_extHoverTicks >= 2) {
            m_extHoverTicks = 0;
            m_extSnapFlyout->hide();
        }
        return;
    }
    if (!QSettings("Arento", "ArentoOS").value("multitasking/snapLayouts", true).toBool())
        return;
    const unsigned long activeXid = m_x11->activeWindowXid();
    if (activeXid == 0) {
        m_extHoverTicks = 0;
        m_extHoverCandidateXid = 0;
        return;
    }
    const QPoint cursor = QCursor::pos();
    for (const auto &ew : m_x11->windows()) {
        if (ew.xid != activeXid || ew.minimized)
            continue;
        const QRect maxHit = ExternalSnapFlyout::maximizeButtonHitRect(ew.geometry);
        if (maxHit.isValid() && maxHit.contains(cursor)) {
            if (m_extHoverCandidateXid == activeXid) {
                ++m_extHoverTicks;
                if (m_extHoverTicks >= 2) { // ~360ms hover debounce
                    m_extHoverTicks = 0;
                    m_extSnapFlyout->showForWindow(activeXid, ew.geometry);
                }
            } else {
                m_extHoverCandidateXid = activeXid;
                m_extHoverTicks = 1;
            }
            return;
        }
    }
    m_extHoverTicks = 0;
    m_extHoverCandidateXid = 0;
}

void Desktop::attachSnapDivider(const QRect &workArea)
{
    const bool external = m_snapPair.leftExtXid != 0 || m_snapPair.rightExtXid != 0;
    if (external && m_floatingSnapDivider) {
        m_snapDivider->detach();
        m_floatingSnapDivider->attachToSplit(workArea, m_snapPair.ratio);
        // The tracker has not seen the new geometry yet: the timer shows it once the pair is there
        m_floatingSnapDivider->hide();
    } else {
        if (m_floatingSnapDivider)
            m_floatingSnapDivider->detach();
        m_snapDivider->attachToSplit(workArea, m_snapPair.ratio);
    }
}

void Desktop::detachSnapDivider()
{
    if (m_snapDivider)
        m_snapDivider->detach();
    if (m_floatingSnapDivider)
        m_floatingSnapDivider->detach();
}

void Desktop::updateFloatingSnapDivider()
{
    SnapDividerHandle *handle = m_floatingSnapDivider;
    if (!handle || !m_x11 || handle->isDragging())
        return;

    const unsigned long leftXid = m_snapPair.leftExtXid, rightXid = m_snapPair.rightExtXid;
    bool show = (leftXid != 0 || rightXid != 0)
                && !(m_lockScreen && m_lockScreen->isEngaged())
                && !(m_taskView && m_taskView->isVisible())
                && !(m_altTabOverlay && m_altTabOverlay->isVisible())
                && !(m_securityScreen && m_securityScreen->isVisible());
    if (show) {
        const QPoint origin = mapToGlobal(QPoint(0, 0));
        const QRect workArea(0, 0, width(), height() - m_taskbar->height());
        QList<SnapStackWindow> stack;
        // External windows are all above the desktop window and thus above every WinWindow
        const QList<ExternalWindow> external = m_x11->windows();
        const QList<unsigned long> order = m_x11->stackingOrder();
        for (int i = order.size() - 1; i >= 0; --i) {
            bool tracked = false;
            for (const ExternalWindow &ew : external)
                tracked = tracked || ew.xid == order.at(i);
            // Dialogs of other apps are not tracked but do cover the pair
            if (!tracked) {
                const QRect local = m_x11->foreignViewableGeometry(order.at(i)).translated(-origin);
                if (local.isValid() && local.intersects(workArea))
                    stack.append({local, 0});
            }
            for (const ExternalWindow &ew : external) {
                const QRect local = ew.geometry.translated(-origin);
                if (ew.xid != order.at(i) || ew.minimized || !local.intersects(workArea))
                    continue;
                stack.append({local, ew.xid == leftXid ? -1 : ew.xid == rightXid ? 1 : 0});
            }
        }
        const QObjectList kids = children(); // bottom to top
        for (int i = kids.size() - 1; i >= 0; --i) {
            auto *w = qobject_cast<WinWindow *>(kids.at(i));
            if (!w || w->isWindow() || !w->isVisible())
                continue;
            const int id = m_windows.key(w, -1);
            const int side = id == -1 ? 0 : id == m_snapPair.leftWinId ? -1 : id == m_snapPair.rightWinId ? 1 : 0;
            stack.append({w->geometry(), side});
        }
        const int splitX = workArea.x() + qRound(workArea.width() * m_snapPair.ratio);
        show = SnapDividerHandle::pairIsFrontmost(stack, splitX);
    }
    if (show) {
        // Never across the shell's own floating popups and dialogs
        const auto tops = QApplication::topLevelWidgets();
        for (QWidget *top : tops) {
            if (top != handle && top != window() && top->isVisible()
                && !top->testAttribute(Qt::WA_TransparentForMouseEvents)
                && top->geometry().intersects(handle->geometry())) {
                show = false;
                break;
            }
        }
    }
    if (show == handle->isVisible())
        return;
    if (show) {
        handle->show();
        handle->raise();
    } else {
        handle->hide();
    }
}

void Desktop::applySnapSplitRatio(double ratio)
{
    m_snapPair.ratio = ratio;
    const QRect workArea(0, 0, width(), height() - m_taskbar->height());
    const auto rects = SnapDividerHandle::computeSplitRects(workArea, ratio);

    if (m_snapPair.leftWinId != -1) {
        if (auto *lw = m_windows.value(m_snapPair.leftWinId, nullptr))
            lw->setGeometry(rects.first);
    }
    if (m_snapPair.rightWinId != -1) {
        if (auto *rw = m_windows.value(m_snapPair.rightWinId, nullptr))
            rw->setGeometry(rects.second);
    }
    if (m_x11 && m_snapPair.leftExtXid != 0)
        m_x11->snapWindow(m_snapPair.leftExtXid, rects.first.translated(mapToGlobal(QPoint(0, 0))));
    if (m_x11 && m_snapPair.rightExtXid != 0)
        m_x11->snapWindow(m_snapPair.rightExtXid, rects.second.translated(mapToGlobal(QPoint(0, 0))));
}

void Desktop::onAeroShake(int id)
{
    if (!multitaskingOn("titleShake"))
        return;
    if (m_aeroShakenIds.isEmpty()) {
        // Minimize all OTHER visible windows on this desktop
        for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it) {
            if (it.key() == id) continue;
            if (m_windowDesktop.value(it.key(), 0) != m_currentDesktop) continue;
            if (it.value()->isVisible()) {
                m_aeroShakenIds.append(it.key());
                minimizeWindow(it.key());
            }
        }
        if (!m_aeroShakenIds.isEmpty())
            showToast("Aero Shake", "Overige vensters geminimaliseerd (schud opnieuw om te herstellen).");
    } else {
        // Restore previously shaken windows
        const QList<int> toRestore = m_aeroShakenIds;
        m_aeroShakenIds.clear();
        for (int wid : toRestore) {
            if (auto *w = m_windows.value(wid, nullptr))
                w->animateRestoreFrom(taskbarIconRect(m_windowAppIds.value(wid)));
        }
        activateWindow(id);
    }
}

void Desktop::mousePressEvent(QMouseEvent *e)
{
    hidePopups();
    m_activeWindowId = -1;
    for (auto *win : m_windows)
        win->setActive(false);
    m_taskbar->setActiveWindow(-1);
    if (auto *name = m_iconArea->findChild<QLineEdit *>("desktopIconName"))
        static_cast<IconNameEdit *>(name)->finish(true);
    if (e->button() == Qt::LeftButton) {
        m_selecting = true;
        m_selOrigin = e->pos();
        m_selRect = QRect(m_selOrigin, QSize());
        if (!(e->modifiers() & Qt::ControlModifier)) {
            for (QToolButton *btn : std::as_const(m_desktopIcons))
                static_cast<DesktopIconButton *>(btn)->setSelected(false);
        }
    }
    QWidget::mousePressEvent(e);
}

void Desktop::mouseMoveEvent(QMouseEvent *e)
{
    if (m_selecting) {
        m_selRect = QRect(m_selOrigin, e->pos()).normalized();
        const bool add = e->modifiers() & Qt::ControlModifier;
        for (QToolButton *btn : std::as_const(m_desktopIcons)) {
            if (btn->isHidden())
                continue;
            const bool hit = m_selRect.intersects(QRect(btn->mapTo(this, QPoint(0, 0)), btn->size()));
            if (hit || !add)
                static_cast<DesktopIconButton *>(btn)->setSelected(hit);
        }
        update();
    }
    QWidget::mouseMoveEvent(e);
}

void Desktop::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_selecting) {
        m_selecting = false;
        m_selRect = QRect();
        update();
    }
    QWidget::mouseReleaseEvent(e);
}

void Desktop::promptDesktopName(const QString &title, const QString &initial,
                                const std::function<void(const QString &)> &done, const QString &label)
{
    // Non-modal, parentless input (a modal dialog transient for the desktop window stays hidden)
    auto *dlg = new QInputDialog(nullptr);
    dlg->setWindowTitle(title);
    dlg->setLabelText(label);
    dlg->setTextValue(initial);
    PopupHost::makeFloating(dlg, this, PopupHost::Options{false, false});
    dlg->setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint);
    connect(dlg, &QDialog::finished, dlg, &QObject::deleteLater);
    connect(dlg, &QInputDialog::textValueSelected, this, [done](const QString &name) {
        if (!name.trimmed().isEmpty())
            done(name.trimmed());
    });
    dlg->adjustSize();
    dlg->move(mapToGlobal(QPoint((width() - dlg->width()) / 2, (height() - dlg->height()) / 3)));
    PopupHost::present(dlg);
}

void Desktop::newDesktopFolder()
{
    promptDesktopName("Nieuwe map", "Nieuwe map", [this](const QString &name) {
        const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        QDir().mkpath(desk);
        QDir(desk).mkdir(name);
        rebuildDesktopIcons();
    });
}

void Desktop::newDesktopFile(const NewFile::Kind &kind)
{
    promptDesktopName(kind.label, kind.defaultName, [this, kind](const QString &name) {
        const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        QDir().mkpath(desk);
        if (name.contains('/') || !NewFile::create(kind, QDir(desk).filePath(name)))
            showToast(kind.label, QString("'%1' kon niet worden gemaakt. Bestaat de naam al?").arg(name));
        rebuildDesktopIcons();
    });
}

void Desktop::newDesktopShortcut()
{
    promptDesktopName("Snelkoppeling maken", QDir::homePath() + '/', [this](const QString &target) {
        const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        QDir().mkpath(desk);
        const QString path = target.startsWith("~/") ? QDir::homePath() + target.mid(1) : target;
        if (NewFile::createShortcut(path, desk).isEmpty())
            showToast("Snelkoppeling maken", QString("'%1' is niet gevonden.").arg(target));
        rebuildDesktopIcons();
    }, "Locatie van het bestand of de map:");
}

void Desktop::wheelEvent(QWheelEvent *e)
{
    if (!(e->modifiers() & Qt::ControlModifier) || e->angleDelta().y() == 0) {
        QWidget::wheelEvent(e);
        return;
    }
    // Ctrl + wheel: small, medium, large
    static const QStringList sizes{"small", "medium", "large"};
    QSettings cfg("Arento", "ArentoOS");
    const int now = qMax(0, int(sizes.indexOf(cfg.value("desktop/iconSizeKey", "medium").toString())));
    const int next = qBound(0, now + (e->angleDelta().y() > 0 ? 1 : -1), 2);
    if (next != now) {
        cfg.setValue("desktop/iconSizeKey", sizes.at(next));
        // Later: the icon under the pointer may be the one that passed this event on
        QTimer::singleShot(0, this, &Desktop::rebuildDesktopIcons);
    }
    e->accept();
}

void Desktop::selectDesktopIcon(int index)
{
    for (int i = 0; i < m_desktopIcons.size(); ++i)
        static_cast<DesktopIconButton *>(m_desktopIcons.at(i))->setSelected(i == index);
}

QStringList Desktop::selectedDesktopPaths() const
{
    QStringList paths;
    for (QToolButton *btn : selectedDesktopIcons()) {
        const QString path = static_cast<DesktopIconButton *>(btn)->path;
        if (!path.isEmpty())
            paths << path;
    }
    return paths;
}

bool Desktop::handleIconKey(QKeyEvent *e)
{
    if (!m_iconArea || !m_iconArea->isVisible())
        return false;
    int shown = 0;
    int current = -1;
    QStringList names;
    QList<QPoint> places;
    for (QToolButton *btn : std::as_const(m_desktopIcons)) {
        if (btn->isHidden())
            break;
        if (static_cast<DesktopIconButton *>(btn)->isSelected() && current < 0)
            current = shown;
        names << btn->text();
        places << btn->pos();
        ++shown;
    }
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    if (mods == Qt::ControlModifier && e->key() == Qt::Key_C) {
        copyDesktopFiles(selectedDesktopPaths());
        return true;
    }
    if (mods == Qt::ControlModifier && e->key() == Qt::Key_X) {
        copyDesktopFiles(selectedDesktopPaths(), true);
        return true;
    }
    if (mods == Qt::ControlModifier && e->key() == Qt::Key_V) {
        pasteDesktopFiles();
        return true;
    }
    if (mods & ~Qt::ShiftModifier)
        return false;
    switch (e->key()) {
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Home:
    case Qt::Key_End:
        selectDesktopIcon(WinParity::nextIcon(places, current, e->key()));
        return true;
    case Qt::Key_F2:
        if (const QStringList paths = selectedDesktopPaths(); !paths.isEmpty())
            renameDesktopFile(paths.first());
        return true;
    case Qt::Key_Delete:
        if (mods == Qt::NoModifier)
            trashDesktopFiles(selectedDesktopPaths());
        return true;
    default:
        break;
    }
    const QString text = e->text();
    if (text.isEmpty() || !text.at(0).isPrint() || (text.at(0).isSpace() && m_typedName.isEmpty()))
        return false;
    if (!m_typedAt.isValid() || m_typedAt.elapsed() > 1000)
        m_typedName.clear();
    m_typedAt.start();
    // The same letter again goes to the next item with that letter
    m_typedName = m_typedName == text ? text : m_typedName + text;
    const int hit = WinParity::findByPrefix(names, current, m_typedName);
    if (hit >= 0)
        selectDesktopIcon(hit);
    return true;
}

void Desktop::loadIconPlaces()
{
    m_iconPlaces.clear();
    const QJsonObject saved = QJsonDocument::fromJson(QSettings("Arento", "ArentoOS").value("desktop/iconPlaces").toString().toUtf8()).object();
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        const QJsonArray at = it.value().toArray();
        if (at.size() == 2)
            m_iconPlaces.insert(it.key(), QPointF(at.at(0).toDouble(), at.at(1).toDouble()));
    }
}

void Desktop::saveIconPlaces() const
{
    QJsonObject saved;
    for (auto it = m_iconPlaces.cbegin(); it != m_iconPlaces.cend(); ++it)
        saved.insert(it.key(), QJsonArray{it->x(), it->y()});
    QSettings("Arento", "ArentoOS").setValue("desktop/iconPlaces", QString::fromUtf8(QJsonDocument(saved).toJson(QJsonDocument::Compact)));
}

void Desktop::startIconDrag(QToolButton *icon, const QPoint &hotSpot)
{
    auto *grabbed = static_cast<DesktopIconButton *>(icon);
    if (!grabbed->isSelected())
        selectDesktopIcon(int(m_desktopIcons.indexOf(icon)));
    auto *data = new QMimeData;
    data->setData(kIconDragFormat, grabbed->key.toUtf8());
    QList<QUrl> urls;
    for (const QString &path : selectedDesktopPaths())
        urls << QUrl::fromLocalFile(path);
    if (!urls.isEmpty())
        data->setUrls(urls);
    m_draggedIcon = grabbed->key;
    m_dragHotSpot = hotSpot;
    auto *drag = new QDrag(this);
    drag->setMimeData(data);
    drag->setPixmap(icon->grab());
    drag->setHotSpot(hotSpot);
    drag->exec(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, Qt::CopyAction);
    m_draggedIcon.clear();
}

void Desktop::moveDraggedIcons(const QPoint &dropAt)
{
    QSettings cfg("Arento", "ArentoOS");
    if (cfg.value("desktop/autoArrange", false).toBool() || m_moreDesktopIcons->isVisible())
        return; // the icons keep to their own order
    const auto cellOf = [this](const QPoint &pixel) {
        const QPoint d = pixel - m_iconGrid.origin;
        return QPointF(double(d.x()) / m_iconGrid.pitch.width(), double(d.y()) / m_iconGrid.pitch.height());
    };
    QPoint shift;
    QStringList staying, moving;
    QMap<QString, QPointF> wanted;
    for (QToolButton *btn : std::as_const(m_desktopIcons)) {
        auto *icon = static_cast<DesktopIconButton *>(btn);
        if (icon->key == m_draggedIcon)
            shift = dropAt - m_dragHotSpot - icon->pos();
        (icon->isSelected() ? moving : staying) << icon->key;
    }
    for (QToolButton *btn : std::as_const(m_desktopIcons)) {
        auto *icon = static_cast<DesktopIconButton *>(btn);
        wanted.insert(icon->key, cellOf(icon->isSelected() ? icon->pos() + shift : icon->pos()));
    }
    // From now on every icon has a place of its own; what stayed put is not pushed aside
    const QStringList order = staying + moving;
    const QList<QPoint> places = WinParity::placeIcons(order, wanted, m_iconGrid, cfg.value("desktop/alignToGrid", true).toBool());
    for (int i = 0; i < order.size(); ++i)
        m_iconPlaces.insert(order.at(i), cellOf(places.at(i)));
    saveIconPlaces();
    layoutDesktopIcons();
}

void Desktop::transferFiles(const QStringList &paths, const QString &dir, bool move)
{
    if (paths.isEmpty() || !QDir().mkpath(dir))
        return;
    auto *work = new FileOpProgressDialog(paths, dir, move, m_dark); // no parent: a dialog of the desktop window stays hidden
    work->setAttribute(Qt::WA_DeleteOnClose);
    connect(work, &FileOpProgressDialog::operationFinished, this, [this, work, move] {
        const FileOpResult result = work->result();
        if (!result.errors.isEmpty())
            showToast(move ? "Verplaatsen" : "Kopiëren", QString("%1 item(s) zijn niet gelukt: %2").arg(result.errors.size()).arg(result.errors.first()));
        rebuildDesktopIcons();
    });
    work->start();
}

void Desktop::pasteDesktopFiles()
{
    const QMimeData *data = QApplication::clipboard()->mimeData();
    QStringList paths;
    if (data) {
        for (const QUrl &url : data->urls()) {
            if (url.isLocalFile())
                paths << QDir::cleanPath(url.toLocalFile());
        }
    }
    if (paths.isEmpty())
        return;
    const bool cut = data->data("x-special/gnome-copied-files").startsWith("cut")
                     || data->data("application/x-kde-cutselection").trimmed() == "1";
    const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (cut) {
        QApplication::clipboard()->clear(); // what was cut can be pasted once
        paths.removeIf([&desk](const QString &p) { return QFileInfo(p).absolutePath() == desk; });
    }
    transferFiles(paths, desk, cut);
}

void Desktop::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() || e->mimeData()->hasFormat(kIconDragFormat))
        e->acceptProposedAction();
}

void Desktop::dragMoveEvent(QDragMoveEvent *e)
{
    // Only the desktop itself: a window or bar on top of it is no place for a file
    const QWidget *under = childAt(e->position().toPoint());
    e->setAccepted(!under || under == m_iconArea || m_iconArea->isAncestorOf(under));
}

void Desktop::dropEvent(QDropEvent *e)
{
    const QPoint at = m_iconArea->mapFrom(this, e->position().toPoint());
    const bool own = e->source() == this && !m_draggedIcon.isEmpty();
    QStringList paths;
    for (const QUrl &url : e->mimeData()->urls()) {
        if (url.isLocalFile())
            paths << QDir::cleanPath(url.toLocalFile());
    }
    auto *onto = dynamic_cast<DesktopIconButton *>(m_iconArea->childAt(at));
    if (onto && own && onto->isSelected())
        onto = nullptr; // dropped on itself: a small move
    const bool trash = onto && onto->key == QLatin1String("sys:trash");
    const bool folder = onto && !onto->path.isEmpty() && QFileInfo(onto->path).isDir();
    e->setDropAction(Qt::CopyAction); // the files are handled here, the source must not touch them
    e->accept();
    // Later: the source may still be inside its drag loop
    if (trash && !paths.isEmpty()) {
        QTimer::singleShot(0, this, [this, paths] { trashDesktopFiles(paths); });
        return;
    }
    const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    const QString target = folder ? onto->path : desk;
    if (own && !folder && !(e->modifiers() & Qt::AltModifier)) {
        moveDraggedIcons(at);
        return;
    }
    if (FileOps::dropActionForModifiers(e->modifiers()) == Qt::LinkAction) {
        QTimer::singleShot(0, this, [this, paths, target] {
            for (const QString &p : paths)
                NewFile::createShortcut(p, target);
            rebuildDesktopIcons();
        });
        return;
    }
    paths.removeIf([&target](const QString &p) { return p == target || QFileInfo(p).absolutePath() == target; });
    const bool move = own ? !(e->modifiers() & Qt::ControlModifier) : FileOps::dropActionForModifiers(e->modifiers(), FileOps::onSameDrive(paths, target)) == Qt::MoveAction;
    QTimer::singleShot(0, this, [this, paths, target, move] { transferFiles(paths, target, move); });
}

void Desktop::copyDesktopFiles(const QStringList &paths, bool cut)
{
    if (paths.isEmpty())
        return;
    QList<QUrl> urls;
    QByteArray gnome(cut ? "cut" : "copy");
    for (const QString &p : paths) {
        urls << QUrl::fromLocalFile(p);
        gnome += '\n' + urls.last().toEncoded();
    }
    auto *data = new QMimeData;
    data->setUrls(urls);
    data->setData("x-special/gnome-copied-files", gnome);
    QApplication::clipboard()->setMimeData(data);
}

void Desktop::renameDesktopFile(const QString &path)
{
    const QFileInfo file(path);
    QToolButton *icon = nullptr;
    for (QToolButton *btn : std::as_const(m_desktopIcons)) {
        if (static_cast<DesktopIconButton *>(btn)->path == path)
            icon = btn;
    }
    if (!icon || icon->isHidden())
        return;
    // In the place of the name, like Windows
    auto *edit = new IconNameEdit(file.fileName(), m_iconArea);
    edit->setObjectName("desktopIconName");
    edit->setAlignment(Qt::AlignCenter);
    edit->setStyleSheet("QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #0067c0; border-radius: 3px; font-size: 12px; padding: 1px; }");
    edit->setGeometry(icon->x() - 8, icon->y() + icon->iconSize().height() + 14, icon->width() + 16, 24);
    edit->onDone = [this, file](const QString &typed) {
        const QString name = typed.trimmed();
        if (name.isEmpty() || name == file.fileName())
            return;
        const QString target = file.dir().filePath(name);
        // QFile::rename() never replaces an existing file
        if (name.contains('/') || !QFile::rename(file.filePath(), target)) {
            showToast("Naam wijzigen", QString("'%1' kan niet worden gebruikt. Bestaat de naam al?").arg(name));
        } else if (m_iconPlaces.contains(file.fileName())) {
            m_iconPlaces.insert(name, m_iconPlaces.take(file.fileName()));
            saveIconPlaces();
        }
        rebuildDesktopIcons();
    };
    edit->show();
    edit->raise();
    QWidget::activateWindow();
    edit->setFocus(Qt::OtherFocusReason);
    // The extension stays when typing starts at once
    edit->setSelection(0, int(file.isDir() ? file.fileName().size() : file.completeBaseName().size()));
}

void Desktop::trashDesktopFiles(const QStringList &paths)
{
    int failed = 0;
    for (const QString &p : paths)
        failed += QFile::moveToTrash(p) ? 0 : 1;
    if (failed > 0)
        showToast("Verwijderen", QString("%1 item(s) konden niet naar de Prullenbak.").arg(failed));
    if (!paths.isEmpty())
        rebuildDesktopIcons();
}

void Desktop::showDesktopFileMenu(const QStringList &paths, const QPoint &at)
{
    if (paths.isEmpty())
        return;
    const QString first = paths.first();
    QMenu *menu = ContextMenu::create(this);
    ContextMenu::addCommandBar(menu, {{"cut", "Knippen (Ctrl+X)", [this, paths] { copyDesktopFiles(paths, true); }, true},
                                      {"copy", "Kopiëren (Ctrl+C)", [this, paths] { copyDesktopFiles(paths); }, true},
                                      {"rename", "Naam wijzigen (F2)", [this, first] { renameDesktopFile(first); }, paths.size() == 1},
                                      {"delete", "Verwijderen (Delete)", [this, paths] { trashDesktopFiles(paths); }, true}});
    ContextMenu::addItem(menu, "open", "Openen", [this] {
        const auto selected = selectedDesktopIcons();
        for (QToolButton *btn : selected.mid(0, 15)) {
            if (const auto open = static_cast<DesktopIconButton *>(btn)->onActivate)
                QTimer::singleShot(0, this, open);
        }
    }, "Enter");
    if (paths.size() == 1 && QFileInfo(first).isDir())
        ContextMenu::addItem(menu, "terminal", "Openen in Terminal", [this, first] { openTerminal(first); });
    ContextMenu::addItem(menu, "link", "Als pad kopiëren", [paths] { QApplication::clipboard()->setText(paths.join('\n')); });
    menu->addSeparator();
    ContextMenu::addItem(menu, "folder", "Bureaublad openen in Verkenner", [this, first] { openExplorerAt(QFileInfo(first).absolutePath()); });
    menu->popup(at);
    menu->raise();
}

void Desktop::fillClassicDesktopMenu(QMenu *menu)
{
    menu->addAction("Vernieuwen", this, [this] { rebuildDesktopIcons(); update(); });
    menu->addAction("Nieuwe map", this, &Desktop::newDesktopFolder);
    for (const NewFile::Kind &kind : NewFile::kinds())
        menu->addAction("Nieuw: " + kind.label, this, [this, kind] { newDesktopFile(kind); });
    menu->addAction("Snelkoppeling maken", this, &Desktop::newDesktopShortcut);
    menu->addSeparator();
    menu->addAction("Knipprogramma (Schermafbeelding)", this, &Desktop::takeScreenshot);
    menu->addAction("Uitvoeren... (Win + R)", this, &Desktop::openRunDialog);
    menu->addAction("Taakbeheer", this, &Desktop::openTaskManager);
    menu->addAction("Arento Store", this, &Desktop::openArentoStore);
    menu->addAction("Vergrendelen (Win + L)", this, &Desktop::lockScreen);
    menu->addAction("Eerste configuratie", this, &Desktop::openOobeWizard);
    menu->addSeparator();
    menu->addAction("Persoonlijke instellingen", this, &Desktop::openSettings);
}

void Desktop::contextMenuEvent(QContextMenuEvent *e)
{
    // Heap menu shown with popup() after the press has been fully processed (Openbox
    // handles the press on the DESKTOP-type window first); no nested exec() loop.
    const QPoint at = e->globalPos();
    e->accept();
    // On a file or folder: the menu of that item, not of the desktop
    if (e->reason() == QContextMenuEvent::Mouse && m_iconArea && m_iconArea->isVisible()) {
        auto *icon = dynamic_cast<DesktopIconButton *>(m_iconArea->childAt(m_iconArea->mapFromGlobal(at)));
        if (icon && !icon->path.isEmpty()) {
            if (!icon->isSelected())
                selectDesktopIcon(int(m_desktopIcons.indexOf(icon)));
            QTimer::singleShot(0, this, [this, at, paths = selectedDesktopPaths()] { showDesktopFileMenu(paths, at); });
            return;
        }
    }
    auto classic = [this](QMenu *m) { fillClassicDesktopMenu(m); };
    // Shift+right-click, Shift+F10 and the Menu key open the classic menu directly
    if (ContextMenu::classicRequested() || e->reason() == QContextMenuEvent::Keyboard) {
        QTimer::singleShot(0, this, [this, at, classic] { ContextMenu::showClassic(this, at, classic); });
        return;
    }

    QSettings st("Arento", "ArentoOS");
    const QString sizeKey = st.value("desktop/iconSizeKey", "medium").toString();
    const QString sortKey = st.value("desktop/sortKey", "name").toString();
    const bool iconsShown = st.value("desktop/showIcons", true).toBool();

    DesktopView::MenuHandlers h;
    h.setIconSize = [this](const QString &k) {
        QSettings("Arento", "ArentoOS").setValue("desktop/iconSizeKey", k);
        rebuildDesktopIcons();
    };
    h.setSort = [this](const QString &k) {
        QSettings("Arento", "ArentoOS").setValue("desktop/sortKey", k);
        m_iconPlaces.clear(); // sorting puts everything in a row again
        saveIconPlaces();
        rebuildDesktopIcons();
    };
    h.autoArrange = st.value("desktop/autoArrange", false).toBool();
    h.alignToGrid = st.value("desktop/alignToGrid", true).toBool();
    h.setAutoArrange = [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("desktop/autoArrange", on);
        if (on) {
            m_iconPlaces.clear();
            saveIconPlaces();
        }
        layoutDesktopIcons();
    };
    h.setAlignToGrid = [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("desktop/alignToGrid", on);
        layoutDesktopIcons();
    };
    if (const QMimeData *clip = QApplication::clipboard()->mimeData(); clip && clip->hasUrls())
        h.paste = [this] { pasteDesktopFiles(); };
    h.showIcons = [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("desktop/showIcons", on);
        if (m_iconArea) m_iconArea->setVisible(on);
    };
    h.refresh = [this] { rebuildDesktopIcons(); update(); };
    h.newFolder = [this] { newDesktopFolder(); };
    h.newFile = [this](const NewFile::Kind &kind) { newDesktopFile(kind); };
    h.newShortcut = [this] { newDesktopShortcut(); };
    h.displaySettings = [this] { openSettingsPage("display"); };
    h.personalization = [this] { openSettingsPage("personalization"); };
    h.openTerminal = [this] { openTerminal(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)); };
    h.fillClassic = classic;
    if (st.value("desktop/slideshowMinutes", 0).toInt() > 0 && !st.value("desktop/slideshowFolder").toString().isEmpty())
        h.nextBackground = [this] { m_schedule->showNextPicture(); };
    QMenu *menu = DesktopView::buildMenu(this, sizeKey, sortKey, iconsShown, h);

    QPointer<QMenu> guard(menu);
    QTimer::singleShot(0, this, [guard, at] {
        if (!guard) return;
        guard->popup(at);
        guard->raise();
    });
}

bool Desktop::eventFilter(QObject *watched, QEvent *event)
{
    // While the screen is locked the shell must not react to any shortcut, Win-tap or
    // gesture: swallow them so Win+X / Win+R / Alt+Tab / swipes cannot bypass the lock.
    if (m_lockScreen && m_lockScreen->isEngaged()) {
        switch (event->type()) {
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::NativeGesture:
            return true;
        case QEvent::KeyPress:
        case QEvent::KeyRelease: {
            auto *lk = static_cast<QKeyEvent *>(event);
            const auto lmods = lk->modifiers();
            const bool shellKey = (lmods & Qt::MetaModifier) || lk->key() == Qt::Key_Meta
                || lk->key() == Qt::Key_Super_L || lk->key() == Qt::Key_Super_R
                || ((lmods & Qt::AltModifier) && (lk->key() == Qt::Key_Tab || lk->key() == Qt::Key_Backtab
                                                  || lk->key() == Qt::Key_F4))
                || ((lmods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)
                    && (lk->key() == Qt::Key_Escape || lk->key() == Qt::Key_V));
            if (shellKey)
                return true;
            break;
        }
        default:
            break;
        }
        return QWidget::eventFilter(watched, event);
    }
    if (m_gestures && (event->type() == QEvent::TouchBegin || event->type() == QEvent::TouchUpdate ||
                       event->type() == QEvent::TouchEnd || event->type() == QEvent::TouchCancel ||
                       event->type() == QEvent::NativeGesture)) {
        if (m_gestures->processEvent(event, size()))
            return true;
    }
    // Win key alone (fallback when the X11 Super grab is unavailable): toggle Start on
    // release, only if no other key was pressed while it was held. Never on key press,
    // so a bare Meta press propagating up from e.g. Notepad can no longer open Start.
    static bool metaTapArmed = false;
    if (event->type() == QEvent::MouseButtonPress)
        metaTapArmed = false;
    if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const bool isMeta = ke->key() == Qt::Key_Meta || ke->key() == Qt::Key_Super_L || ke->key() == Qt::Key_Super_R;
        if (event->type() == QEvent::KeyPress) {
            if (isMeta) {
                // Shift/Ctrl/Alt held first is not a bare Win tap
                if (!ke->isAutoRepeat())
                    metaTapArmed = !(ke->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier));
            } else {
                metaTapArmed = false;
            }
        } else if (isMeta && !ke->isAutoRepeat()) {
            const bool toggle = GlobalHotkeyManager::superTapShouldToggle(metaTapArmed, false, false);
            metaTapArmed = false;
            if (toggle) {
                toggleStartMenu();
                return true;
            }
        }
    }
    if (event->type() == QEvent::KeyPress && watched != this) {
        auto *ke = static_cast<QKeyEvent *>(event);
        const auto mods = ke->modifiers();
        const bool isGlobalShortcut =
            (mods & Qt::MetaModifier)
            || ((mods & Qt::AltModifier) && (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab
                                             || ke->key() == Qt::Key_F4))
            || (ke->key() == Qt::Key_Escape && m_altTabOverlay && m_altTabOverlay->isVisible())
            || ((mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)
                && (ke->key() == Qt::Key_Escape || ke->key() == Qt::Key_V));
        if (isGlobalShortcut) {
            keyPressEvent(ke);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Desktop::keyPressEvent(QKeyEvent *e)
{
    if (m_lockScreen && m_lockScreen->isEngaged()) {
        e->accept();
        return;
    }
    const auto mods = e->modifiers();
    if ((mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)
        && e->key() == Qt::Key_Escape) {
        openTaskManager();
    } else if ((mods & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)
               && e->key() == Qt::Key_V) {
        const QString plain = QApplication::clipboard() ? QApplication::clipboard()->text() : QString();
        QWidget *fw = QApplication::focusWidget();
        if (auto *le = qobject_cast<QLineEdit *>(fw)) {
            if (!le->isReadOnly()) le->insert(plain);
        } else if (auto *te = qobject_cast<QTextEdit *>(fw)) {
            if (!te->isReadOnly()) te->insertPlainText(plain);
        } else if (auto *pe = qobject_cast<QPlainTextEdit *>(fw)) {
            if (!pe->isReadOnly()) pe->insertPlainText(plain);
        } else if (!QStandardPaths::findExecutable("xdotool").isEmpty() && !DisplayBackend::isWayland()) {
            PowerToys::pastePlainText();
        } else {
            if (QApplication::clipboard() && !plain.isEmpty())
                QApplication::clipboard()->setText(plain);
            showToast("Plakken zonder opmaak", "Platte tekst op klembord geplaatst (druk op Ctrl+V om te plakken).");
        }
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_S) {
        takeScreenshot();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_T) {
        extractTextFromScreen();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::AltModifier) && e->key() == Qt::Key_A) {
        openAiAssistant();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::AltModifier) && e->key() == Qt::Key_R && m_gameBar) {
        m_gameBar->toggleRecording();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::AltModifier) && e->key() == Qt::Key_G && m_gameBar) {
        m_gameBar->saveReplayClip();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::AltModifier) && e->key() == Qt::Key_K) {
        QProcess::startDetached("pactl", {"set-source-mute", "@DEFAULT_SOURCE@", "toggle"});
        if (m_osd)
            m_osd->showState("\U0001F3A4", "Microfoon gedempt / hersteld", size());
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_C) {
        openColorPicker();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_M) {
        restoreMinimizedAll();
    } else if ((mods & (Qt::ControlModifier | Qt::MetaModifier)) == (Qt::ControlModifier | Qt::MetaModifier)) {
        if (e->key() == Qt::Key_Left) switchVirtualDesktop(m_currentDesktop - 1);
        else if (e->key() == Qt::Key_Right) switchVirtualDesktop(m_currentDesktop + 1);
        else if (e->key() == Qt::Key_O && m_osk) m_osk->toggleOpen(size());
        else if (e->key() == Qt::Key_L && m_captions) m_captions->toggleOpen(size());
        else if (e->key() == Qt::Key_T) toggleAlwaysOnTop();
        else if (e->key() == Qt::Key_B && (mods & Qt::ShiftModifier)) restartGraphics();
        else if (e->key() == Qt::Key_D) addVirtualDesktop();
        else if (e->key() == Qt::Key_F4) closeCurrentVirtualDesktop();
        else if (e->key() == Qt::Key_C) Accessibility::setColorFilterEnabled(!Accessibility::colorFilterEnabled());
        else if (e->key() == Qt::Key_V) openSettingsPage("sound");
        else if (e->key() == Qt::Key_N || e->key() == Qt::Key_M) openSettingsPage("accessibility");
        else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) toggleScreenReader();
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_Left) {
        moveActiveWindowToScreen(-1);
    } else if ((mods & Qt::MetaModifier) && (mods & Qt::ShiftModifier) && e->key() == Qt::Key_Right) {
        moveActiveWindowToScreen(+1);
    } else if (mods & Qt::MetaModifier) {
        if (e->key() == Qt::Key_E) openExplorerAt();
        else if (e->key() == Qt::Key_X) showWinXMenu();
        else if (e->key() == Qt::Key_M) minimizeAllWindows();
        else if (e->key() == Qt::Key_Home) minimizeOtherWindows();
        else if (e->key() >= Qt::Key_1 && e->key() <= Qt::Key_9) m_taskbar->activateAppButton(e->key() - Qt::Key_1);
        else if (e->key() == Qt::Key_0) m_taskbar->activateAppButton(9);
        else if (e->key() == Qt::Key_U) openSettingsPage("accessibility");
        else if (e->key() == Qt::Key_Pause) openSettingsPage("about");
        else if (e->key() == Qt::Key_I) openSettings();
        else if (e->key() == Qt::Key_D) toggleShowDesktop();
        else if (e->key() == Qt::Key_L) lockScreen();
        else if (e->key() == Qt::Key_R) openRunDialog();
        else if (e->key() == Qt::Key_V) showClipboardHistory();
        else if (e->key() == Qt::Key_W) toggleWidgets();
        else if (e->key() == Qt::Key_N) toggleCalendar();
        else if (e->key() == Qt::Key_A) toggleQuickSettings();
        else if (e->key() == Qt::Key_G && m_gameBar) {
            m_gameBar->toggleVisible(size());
            if (m_gameBar->isVisible()) PopupHost::present(m_gameBar);
        }
        else if (e->key() == Qt::Key_Period) showEmojiPicker();
        else if ((e->key() == Qt::Key_Plus || e->key() == Qt::Key_Equal) && m_magnifier) m_magnifier->zoomIn();
        else if (e->key() == Qt::Key_Minus && m_magnifier) m_magnifier->zoomOut();
        else if (e->key() == Qt::Key_Tab) showTaskView();
        else if (e->key() == Qt::Key_S || e->key() == Qt::Key_Q) toggleSearchPopup();
        else if (e->key() == Qt::Key_P) showProjectMenu();
        else if (e->key() == Qt::Key_K) connectWirelessDisplay();
        else if (e->key() == Qt::Key_B || e->key() == Qt::Key_T) {
            if (const unsigned long xid = activeExternalWindow())
                m_beforeTaskbarXid = xid;
            if (e->key() == Qt::Key_B) m_taskbar->focusTray();
            else m_taskbar->focusNextApp();
        }
        else if (e->key() == Qt::Key_Comma) peekDesktop();
        else if (e->key() == Qt::Key_F) openFeedbackHub();
        else if (e->key() == Qt::Key_C) openAiAssistant();
        else if (e->key() == Qt::Key_Escape && m_magnifier && m_magnifier->isVisible()) m_magnifier->toggleOpen();
        else if (e->key() == Qt::Key_H && m_voiceTyping) m_voiceTyping->toggle();
        else if (e->key() == Qt::Key_Space) nextKeyboardLayout();
        else if (e->key() == Qt::Key_Print) saveScreenshot();
        else if (e->key() == Qt::Key_Left) snapActiveWindow(WindowSnap::Direction::Left);
        else if (e->key() == Qt::Key_Right) snapActiveWindow(WindowSnap::Direction::Right);
        else if (e->key() == Qt::Key_Up) snapActiveWindow(WindowSnap::Direction::Up);
        else if (e->key() == Qt::Key_Down) snapActiveWindow(WindowSnap::Direction::Down);
    } else if ((mods & Qt::AltModifier) && (e->key() == Qt::Key_Tab || e->key() == Qt::Key_Backtab)) {
        stepAltTab((e->key() == Qt::Key_Backtab || (mods & Qt::ShiftModifier)) ? -1 : +1);
    } else if ((mods & Qt::AltModifier) && e->key() == Qt::Key_F4) {
        closeActiveWindow();
    } else if (e->key() == Qt::Key_Escape && m_altTabOverlay && m_altTabOverlay->isVisible()) {
        cancelAltTab();
    } else if (e->key() == Qt::Key_VolumeUp && m_osd) {
        m_osdVol = qMin(100, m_osdVol + 5);
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(m_osdVol)});
        m_osd->showLevel("\U0001F50A", "Volume", m_osdVol, size());
    } else if (e->key() == Qt::Key_VolumeDown && m_osd) {
        m_osdVol = qMax(0, m_osdVol - 5);
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(m_osdVol)});
        m_osd->showLevel("\U0001F509", "Volume", m_osdVol, size());
    } else if (e->key() == Qt::Key_VolumeMute && m_osd) {
        QProcess::startDetached("pactl", {"set-sink-mute", "@DEFAULT_SINK@", "toggle"});
        m_osd->showState("\U0001F507", "Geluid gedempt / hersteld", size());
    } else if (e->key() == Qt::Key_MonBrightnessUp && m_osd) {
        m_osdBright = qMin(100, m_osdBright + 10);
        QProcess::startDetached("brightnessctl", {"set", "+10%"});
        m_osd->showLevel("\u2600", "Helderheid", m_osdBright, size());
    } else if (e->key() == Qt::Key_MonBrightnessDown && m_osd) {
        m_osdBright = qMax(10, m_osdBright - 10);
        QProcess::startDetached("brightnessctl", {"set", "10%-"});
        m_osd->showLevel("\u2600", "Helderheid", m_osdBright, size());
    } else if (e->key() == Qt::Key_CapsLock && m_osd) {
        m_osd->showState("\u21EA", "Caps Lock geschakeld", size());
    } else if (e->key() == Qt::Key_Escape) {
        hidePopups();
    } else if (m_activeWindowId != -1 || (QApplication::focusWidget() && QApplication::focusWidget() != this)) {
        // The keys below belong to the desktop itself, not to a window on it
        QWidget::keyPressEvent(e);
    } else if (handleIconKey(e)) {
        e->accept();
    } else if (e->key() == Qt::Key_F5) {
        rebuildDesktopIcons();
    } else if (mods == Qt::ControlModifier && e->key() == Qt::Key_A) {
        for (QToolButton *btn : std::as_const(m_desktopIcons))
            static_cast<DesktopIconButton *>(btn)->setSelected(!btn->isHidden());
    } else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const auto selected = selectedDesktopIcons();
        for (QToolButton *btn : selected.mid(0, 15)) {
            // A copy: opening an item can rebuild the icons
            if (const auto open = static_cast<DesktopIconButton *>(btn)->onActivate)
                QTimer::singleShot(0, this, open);
        }
    }
}
