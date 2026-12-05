#include "desktop.h"
#include "taskbar.h"
#include "startmenu.h"
#include "winwindow.h"
#include "explorer.h"
#include "settings.h"
#include "popups.h"
#include "icons.h"
#include "x11tracker.h"
#include "taskmanager.h"
#include <QKeyEvent>
#include <QContextMenuEvent>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QRadialGradient>
#include <QSettings>
#include <QToolButton>
#include <QVBoxLayout>
#include <QMenu>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QInputDialog>
#include <QCalendarWidget>
#include <QSlider>
#include <QPushButton>
#include <QLabel>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPlainTextEdit>
#include <QDate>
#include <QFileDialog>
#include <QTextStream>
#include <QStyle>
#include <functional>

namespace {
class DesktopIconButton : public QToolButton
{
public:
    explicit DesktopIconButton(const QString &text, const QIcon &icon, QWidget *parent = nullptr)
        : QToolButton(parent)
    {
        setText(text);
        setIcon(icon);
        setIconSize(QSize(52, 52));
        setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        setFixedSize(102, 96);
        setFocusPolicy(Qt::NoFocus);
        setStyleSheet(
            "QToolButton { color: white; background: transparent; border: 1px solid transparent; border-radius: 8px; padding: 6px 4px; font-size: 13px; }"
            "QToolButton:hover { background: rgba(255, 255, 255, 34); border: 1px solid rgba(255, 255, 255, 55); }"
            "QToolButton:pressed { background: rgba(76, 194, 255, 70); border: 1px solid rgba(76, 194, 255, 150); }");
    }

    std::function<void()> onActivate;

protected:
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && onActivate)
            onActivate();
        QToolButton::mouseDoubleClickEvent(e);
    }
};
} // namespace

Desktop::Desktop(QWidget *parent)
    : QWidget(parent)
    , m_taskbar(new Taskbar(this))
    , m_startMenu(new StartMenu(this))
    , m_iconArea(new QWidget(this))
{
    setAttribute(Qt::WA_StyledBackground, true);
    m_startMenu->hide();

    QSettings cfg("Arento", "ArentoOS");
    m_taskbar->setDarkTheme(cfg.value("theme/dark", false).toBool());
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

    createDesktopIcons();
    createTrayPopups();

    connect(m_taskbar, &Taskbar::widgetsClicked, this, &Desktop::toggleWidgets);
    connect(m_taskbar, &Taskbar::startClicked, this, &Desktop::toggleStartMenu);
    connect(m_taskbar, &Taskbar::searchClicked, this, &Desktop::toggleSearchPopup);
    connect(m_taskbar, &Taskbar::taskViewClicked, this, &Desktop::showTaskView);
    connect(m_taskbar, &Taskbar::pinnedAppClicked, this, &Desktop::launchPinnedApp);
    connect(m_taskbar, &Taskbar::chevronClicked, this, &Desktop::toggleChevronPopup);
    connect(m_taskbar, &Taskbar::langClicked, this, &Desktop::toggleLangPopup);
    connect(m_taskbar, &Taskbar::quickSettingsClicked, this, &Desktop::toggleQuickSettings);
    connect(m_taskbar, &Taskbar::clockClicked, this, &Desktop::toggleCalendar);
    connect(m_taskbar, &Taskbar::showDesktopClicked, this, &Desktop::toggleShowDesktop);
    connect(m_taskbar, &Taskbar::windowClicked, this, &Desktop::onTaskbarWindowClicked);

    m_x11 = new X11WindowTracker(this);
    connect(m_x11, &X11WindowTracker::windowsChanged, m_taskbar, &Taskbar::setExternalWindows);
    connect(m_taskbar, &Taskbar::externalWindowClicked, m_x11, &X11WindowTracker::toggleWindow);

    connect(m_startMenu, &StartMenu::shutdownRequested, qApp, &QApplication::quit);
    connect(m_startMenu, &StartMenu::openAppRequested, this, &Desktop::launchPinnedApp);
    connect(m_startMenu, &StartMenu::openPathRequested, this, &Desktop::openExplorerAt);
}

void Desktop::createDesktopIcons()
{
    m_iconArea->setAttribute(Qt::WA_TranslucentBackground);
    auto *layout = new QVBoxLayout(m_iconArea);
    layout->setContentsMargins(16, 18, 16, 16);
    layout->setSpacing(10);

    auto addIcon = [&](const QString &label, const QIcon &icon, std::function<void()> action) {
        auto *btn = new DesktopIconButton(label, icon, m_iconArea);
        btn->onActivate = std::move(action);
        layout->addWidget(btn);
        m_desktopIcons << btn;
    };

    addIcon("Deze pc", WinIcons::thisPc(48), [this] { openExplorerAt(QDir::rootPath()); });
    addIcon("Prullenbak", WinIcons::trash(48), [this] {
        const QString trashDir = QDir::homePath() + "/.local/share/Trash/files";
        QDir().mkpath(trashDir);
        openExplorerAt(trashDir);
    });
    addIcon("Verkenner", WinIcons::explorer(48), [this] { openExplorerAt(QDir::homePath()); });
    addIcon("Browser", WinIcons::browser(48), [] {
        QProcess::startDetached("xdg-open", {"https://www.google.com"});
    });
    addIcon("Instellingen", WinIcons::settings(48), [this] { openSettings(); });

    layout->addStretch();
}

void Desktop::createTrayPopups()
{
    m_searchPopup = new SearchPopup(this);
    m_searchPopup->hide();
    connect(m_searchPopup, &SearchPopup::openAppRequested, this, &Desktop::launchPinnedApp);

    m_widgetsPanel = new WidgetsPopup(this);
    m_widgetsPanel->hide();
    connect(m_widgetsPanel, &WidgetsPopup::openSettingsRequested, this, [this] {
        hidePopups();
        openSettings();
    });

    m_chevronPopup = new TrayOverflowPopup(this);
    m_chevronPopup->hide();
    connect(m_chevronPopup, &TrayOverflowPopup::openAppRequested, this, &Desktop::launchPinnedApp);

    m_langPopup = new KeyboardPopup(this);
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

    m_calendarPopup = new NotificationCalendarPopup(this);
    m_calendarPopup->hide();
}

void Desktop::openExplorerAt(const QString &path)
{
    openWindow("explorer", "Verkenner", new Explorer(path), QSize(1020, 620));
}

void Desktop::openSettings()
{
    auto *s = new SettingsApp;
    connect(s, &SettingsApp::backgroundColorChanged, this, &Desktop::setBackgroundColor);
    connect(s, &SettingsApp::wallpaperChanged, this, &Desktop::setWallpaper);
    connect(s, &SettingsApp::themeChanged, m_taskbar, &Taskbar::setDarkTheme);
    openWindow("settings", "Instellingen", s, QSize(1000, 620));
}

void Desktop::openTaskManager()
{
    openWindow("taskmgr", "Taakbeheer", new TaskManager, QSize(960, 600));
}

void Desktop::openNotepad()
{
    auto *w = new QWidget;
    w->setStyleSheet(
        "QWidget { background: #202020; color: white; }"
        "QPlainTextEdit { background: #1c1c1c; color: #f4f4f5; border: none; padding: 12px; font-family: monospace; font-size: 14px; }"
        "QPushButton { background: transparent; color: #e4e4e7; border: none; padding: 6px 12px; border-radius: 5px; font-size: 12px; }"
        "QPushButton:hover { background: #333333; }");
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *bar = new QHBoxLayout;
    bar->setContentsMargins(8, 4, 8, 4);
    auto *btnOpen = new QPushButton("Openen", w);
    auto *btnSave = new QPushButton("Opslaan", w);
    bar->addWidget(btnOpen);
    bar->addWidget(btnSave);
    bar->addStretch();
    auto *ed = new QPlainTextEdit(w);
    ed->setPlaceholderText("Typ hier je tekst...");
    connect(btnOpen, &QPushButton::clicked, w, [w, ed] {
        const QString p = QFileDialog::getOpenFileName(w, "Bestand openen", QDir::homePath());
        QFile f(p);
        if (!p.isEmpty() && f.open(QIODevice::ReadOnly | QIODevice::Text))
            ed->setPlainText(QTextStream(&f).readAll());
    });
    connect(btnSave, &QPushButton::clicked, w, [w, ed] {
        const QString p = QFileDialog::getSaveFileName(w, "Bestand opslaan", QDir::homePath() + "/notitie.txt");
        QFile f(p);
        if (!p.isEmpty() && f.open(QIODevice::WriteOnly | QIODevice::Text))
            QTextStream(&f) << ed->toPlainText();
    });
    vl->addLayout(bar);
    vl->addWidget(ed, 1);
    openWindow("notepad", "Kladblok", w, QSize(720, 480));
}

void Desktop::openCalculator()
{
    auto *w = new QWidget;
    w->setStyleSheet(
        "QWidget { background: #202020; color: white; }"
        "QLabel#calcDisp { background: #18181b; color: white; font-size: 30px; font-weight: bold; padding: 14px; border-radius: 8px; }"
        "QPushButton { background: #32323a; color: white; border: none; border-radius: 6px; font-size: 16px; min-height: 46px; }"
        "QPushButton:hover { background: #3e3e48; }"
        "QPushButton#eqBtn { background: #4cc2ff; color: #09131c; font-weight: bold; }");
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(14, 14, 14, 14);
    vl->setSpacing(10);
    auto *disp = new QLabel("0", w);
    disp->setObjectName("calcDisp");
    disp->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    vl->addWidget(disp);

    auto *acc = new double(0.0);
    auto *op = new QString();
    auto *fresh = new bool(true);
    QObject::connect(w, &QObject::destroyed, [acc, op, fresh] { delete acc; delete op; delete fresh; });

    auto *grid = new QGridLayout;
    grid->setSpacing(6);
    const char *keys[4][4] = {
        {"7", "8", "9", "/"},
        {"4", "5", "6", "*"},
        {"1", "2", "3", "-"},
        {"C", "0", "=", "+"},
    };
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            const QString k = keys[r][c];
            auto *b = new QPushButton(k, w);
            if (k == "=") b->setObjectName("eqBtn");
            connect(b, &QPushButton::clicked, w, [k, disp, acc, op, fresh] {
                if (k == "C") { *acc = 0; op->clear(); *fresh = true; disp->setText("0"); return; }
                if (k == "+" || k == "-" || k == "*" || k == "/") {
                    *acc = disp->text().toDouble(); *op = k; *fresh = true; return;
                }
                if (k == "=") {
                    const double cur = disp->text().toDouble();
                    double res = cur;
                    if (*op == "+") res = *acc + cur;
                    else if (*op == "-") res = *acc - cur;
                    else if (*op == "*") res = *acc * cur;
                    else if (*op == "/" && cur != 0) res = *acc / cur;
                    disp->setText(QString::number(res));
                    op->clear(); *fresh = true; return;
                }
                disp->setText((*fresh || disp->text() == "0") ? k : disp->text() + k);
                *fresh = false;
            });
            grid->addWidget(b, r, c);
        }
    }
    vl->addLayout(grid, 1);
    openWindow("calculator", "Rekenmachine", w, QSize(340, 420));
}

void Desktop::launchPinnedApp(const QString &appId)
{
    hidePopups();
    if (appId == "explorer")
        openExplorerAt();
    else if (appId == "thispc")
        openExplorerAt(QDir::rootPath());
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
    else if (appId == "browser")
        QProcess::startDetached("xdg-open", {"https://www.google.com"});
    else if (appId == "terminal")
        QProcess::startDetached("x-terminal-emulator", {});
}

void Desktop::setBackgroundColor(const QString &hexColor)
{
    m_bgColor = hexColor;
    m_wallpaper = QPixmap();
    update();
}

void Desktop::setWallpaper(const QString &imagePath)
{
    QPixmap pm(imagePath);
    if (!pm.isNull()) {
        m_wallpaper = pm;
        update();
    }
}

void Desktop::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!m_wallpaper.isNull()) {
        const QPixmap scaled = m_wallpaper.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((width() - scaled.width()) / 2, (height() - scaled.height()) / 2, scaled);
        return;
    }

    // Smooth full-bleed studio gradient fallback (no hard circle edges)
    const QColor base(m_bgColor);
    QRadialGradient bg(width() * 0.5, height() * 0.45, qMax(width(), height()) * 0.85);
    bg.setColorAt(0.0, base.lighter(135));
    bg.setColorAt(0.45, base.darker(140));
    bg.setColorAt(1.0, base.darker(290));
    p.fillRect(rect(), bg);
}

void Desktop::placeChildren()
{
    const int h = m_taskbar->height();
    const QRect workArea(0, 0, width(), height() - h);
    m_iconArea->setGeometry(0, 0, 140, workArea.height());
    m_taskbar->setGeometry(0, height() - h, width(), h);
    m_startMenu->move((width() - m_startMenu->width()) / 2,
                      height() - h - m_startMenu->height() - 10);
    if (m_searchPopup)
        m_searchPopup->move((width() - m_searchPopup->width()) / 2,
                            height() - h - m_searchPopup->height() - 10);
    if (m_widgetsPanel)
        m_widgetsPanel->move(12, height() - h - m_widgetsPanel->height() - 10);
    if (m_chevronPopup)
        m_chevronPopup->move(width() - 340, height() - h - m_chevronPopup->height() - 10);
    if (m_langPopup)
        m_langPopup->move(width() - 310, height() - h - m_langPopup->height() - 10);
    if (m_quickSettings)
        m_quickSettings->move(width() - m_quickSettings->width() - 12,
                              height() - h - m_quickSettings->height() - 10);
    if (m_calendarPopup)
        m_calendarPopup->move(width() - m_calendarPopup->width() - 12,
                              height() - h - m_calendarPopup->height() - 10);
    for (auto *win : m_windows)
        win->updateWorkArea(workArea);
    raiseOverlays();
}

void Desktop::raiseOverlays()
{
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
}

void Desktop::openWindow(const QString &appId, const QString &title, QWidget *content, const QSize &initialSize)
{
    const int id = m_nextWindowId++;
    auto *win = new WinWindow(id, title, content, this);
    const QRect workArea(0, 0, width(), height() - m_taskbar->height());
    win->updateWorkArea(workArea);
    win->resize(initialSize);

    const int offset = ((id - 1) % 6) * 32;
    const int x = qMax(140, (width() - initialSize.width()) / 2 + offset - 40);
    const int y = qMax(24, (workArea.height() - initialSize.height()) / 2 + offset - 30);
    win->move(x, y);

    m_windows.insert(id, win);
    m_taskbar->addWindow(id, appId, win->title());

    connect(win, &WinWindow::activated, this, &Desktop::activateWindow);
    connect(win, &WinWindow::minimizeRequested, this, &Desktop::minimizeWindow);
    connect(win, &WinWindow::closeRequested, this, &Desktop::closeWindow);
    connect(win, &WinWindow::titleChanged, m_taskbar, &Taskbar::updateWindowTitle);

    win->show();
    activateWindow(id);
}

void Desktop::activateWindow(int id)
{
    auto *target = m_windows.value(id, nullptr);
    if (!target)
        return;
    hidePopups();
    if (!target->isVisible())
        target->show();
    target->raise();
    m_activeWindowId = id;
    for (auto it = m_windows.cbegin(); it != m_windows.cend(); ++it)
        it.value()->setActive(it.key() == id);
    m_taskbar->setActiveWindow(id);
    raiseOverlays();
}

void Desktop::minimizeWindow(int id)
{
    if (auto *win = m_windows.value(id, nullptr)) {
        win->hide();
        win->setActive(false);
        if (m_activeWindowId == id) {
            m_activeWindowId = -1;
            m_taskbar->setActiveWindow(-1);
        }
    }
}

void Desktop::closeWindow(int id)
{
    if (auto *win = m_windows.take(id)) {
        m_taskbar->removeWindow(id);
        if (m_activeWindowId == id) {
            m_activeWindowId = -1;
            m_taskbar->setActiveWindow(-1);
        }
        win->deleteLater();
    }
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
    placeChildren();
}

void Desktop::toggleStartMenu()
{
    const bool showNow = !m_startMenu->isVisible();
    hidePopups();
    m_startMenu->setVisible(showNow);
    raiseOverlays();
}

void Desktop::toggleSearchPopup()
{
    const bool showNow = !m_searchPopup->isVisible();
    hidePopups();
    m_searchPopup->setVisible(showNow);
    if (showNow)
        m_searchPopup->focusInput();
    raiseOverlays();
}

void Desktop::toggleWidgets()
{
    const bool showNow = !m_widgetsPanel->isVisible();
    hidePopups();
    m_widgetsPanel->setVisible(showNow);
    raiseOverlays();
}

void Desktop::showTaskView()
{
    hidePopups();
    if (m_windows.isEmpty())
        return;
    const int n = m_windows.size();
    const int workH = height() - m_taskbar->height();
    const int colW = qMax(460, (width() - 48) / n);
    int i = 0;
    for (auto it = m_windows.begin(); it != m_windows.end(); ++it, ++i) {
        auto *w = it.value();
        if (w->isMaximizedState())
            w->toggleMaximize();
        w->setGeometry(24 + i * colW, 48, colW - 16, workH - 96);
        w->show();
        w->raise();
    }
    raiseOverlays();
}

void Desktop::toggleShowDesktop()
{
    hidePopups();
    if (m_x11)
        m_x11->minimizeAll();
    bool anyVisible = false;
    for (auto *w : m_windows) {
        if (w->isVisible()) { anyVisible = true; break; }
    }
    for (auto *w : m_windows) {
        w->setVisible(!anyVisible);
        if (!anyVisible) w->raise();
    }
    if (anyVisible) {
        m_activeWindowId = -1;
        m_taskbar->setActiveWindow(-1);
    }
    raiseOverlays();
}

void Desktop::toggleChevronPopup()
{
    const bool showNow = !m_chevronPopup->isVisible();
    hidePopups();
    m_chevronPopup->setVisible(showNow);
    raiseOverlays();
}

void Desktop::toggleLangPopup()
{
    const bool showNow = !m_langPopup->isVisible();
    hidePopups();
    m_langPopup->setVisible(showNow);
    raiseOverlays();
}

void Desktop::toggleQuickSettings()
{
    const bool showNow = !m_quickSettings->isVisible();
    hidePopups();
    if (showNow)
        m_quickSettings->resetToMain();
    m_quickSettings->setVisible(showNow);
    raiseOverlays();
}

void Desktop::toggleCalendar()
{
    const bool showNow = !m_calendarPopup->isVisible();
    hidePopups();
    m_calendarPopup->setVisible(showNow);
    raiseOverlays();
}

void Desktop::mousePressEvent(QMouseEvent *e)
{
    hidePopups();
    m_activeWindowId = -1;
    for (auto *win : m_windows)
        win->setActive(false);
    m_taskbar->setActiveWindow(-1);
    QWidget::mousePressEvent(e);
}

void Desktop::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu menu(this);
    menu.setStyleSheet(
        "QMenu { background: #f8f8fa; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 8px 20px; border-radius: 4px; }"
        "QMenu::item:selected { background: #e5e5ea; }");

    menu.addAction("Vernieuwen", this, [this] { update(); });
    menu.addAction("Nieuwe map", this, [this] {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Nieuwe map", "Naam:",
                                                   QLineEdit::Normal, "Nieuwe map", &ok);
        if (ok && !name.isEmpty()) {
            const QString desk = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
            QDir().mkpath(desk);
            QDir(desk).mkdir(name);
            openExplorerAt(desk);
        }
    });
    menu.addAction("Openen in Terminal", this, [] {
        QProcess::startDetached("x-terminal-emulator", {});
    });
    menu.addAction("Taakbeheer", this, &Desktop::openTaskManager);
    menu.addSeparator();
    menu.addAction("Persoonlijke instellingen", this, &Desktop::openSettings);
    menu.exec(e->globalPos());
}

void Desktop::keyPressEvent(QKeyEvent *e)
{
    if ((e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier)) == (Qt::ControlModifier | Qt::ShiftModifier)
        && e->key() == Qt::Key_Escape) {
        openTaskManager();
    } else if (e->key() == Qt::Key_Meta || e->key() == Qt::Key_Super_L)
        toggleStartMenu();
    else if (e->key() == Qt::Key_Escape)
        hidePopups();
}
