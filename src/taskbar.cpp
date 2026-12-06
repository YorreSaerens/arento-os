#include "taskbar.h"
#include "icons.h"
#include "acrylic.h"
#include "security.h"
#include "appindex.h"
#include "asyncproc.h"
#include "displaybackend.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QMenu>
#include <QDateTime>
#include <QPainter>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QEnterEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QUrl>
#include <QContextMenuEvent>
#include <QSettings>
#include <QDBusConnection>
#include <QVariantMap>
#include <functional>

static QIcon resolveExternalAppIcon(const QString &wmClass)
{
    if (!wmClass.isEmpty()) {
        const QString lc = wmClass.toLower();
        QIcon ic = QIcon::fromTheme(lc);
        if (!ic.isNull()) return ic;
        for (const QString &dir : QStringList{"/usr/share/applications",
                                              QDir::homePath() + "/.local/share/applications",
                                              QDir::homePath() + "/.local/share/flatpak/exports/share/applications"}) {
            const QFileInfoList files = QDir(dir).entryInfoList({"*.desktop"}, QDir::Files);
            for (const QFileInfo &fi : files) {
                if (fi.completeBaseName().toLower().contains(lc)) {
                    QFile f(fi.absoluteFilePath());
                    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        while (!f.atEnd()) {
                            const QString ln = QString::fromUtf8(f.readLine()).trimmed();
                            if (ln.startsWith("Icon=")) {
                                const QString val = ln.mid(5).trimmed();
                                QIcon dIc = QFile::exists(val) ? QIcon(val) : QIcon::fromTheme(val);
                                if (!dIc.isNull()) return dIc;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }
    return WinIcons::thisPc(26);
}

class TaskbarAppButton : public QPushButton
{
public:
    explicit TaskbarAppButton(const QIcon &icon, const QString &tooltip, QWidget *parent = nullptr)
        : QPushButton(parent)
    {
        setIcon(icon);
        setIconSize(QSize(26, 26));
        setFixedSize(42, 42);
        setToolTip(tooltip);
        setAccessibleName(tooltip);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
        setAcceptDrops(true);
        setContextMenuPolicy(Qt::CustomContextMenu);
        applyStyle();
    }

    void setProgress(int pct)
    {
        m_progress = qBound(0, pct, 100);
        update();
    }

    void setAttention(bool att)
    {
        if (m_attention == att) return;
        m_attention = att;
        update();
    }

    void setAppState(bool open, bool active)
    {
        if (m_open == open && m_active == active)
            return;
        m_open = open;
        m_active = active;
        applyStyle();
        update();
    }

    void setDark(bool dark)
    {
        if (m_dark == dark)
            return;
        m_dark = dark;
        applyStyle();
        update();
    }

    std::function<void()> onEnter;
    std::function<void()> onLeave;
    std::function<void(const QString &)> onFileDropped;

protected:
    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (e->mimeData() && e->mimeData()->hasUrls())
            e->acceptProposedAction();
    }
    void dropEvent(QDropEvent *e) override
    {
        if (e->mimeData() && e->mimeData()->hasUrls() && onFileDropped) {
            const QString p = e->mimeData()->urls().first().toLocalFile();
            if (!p.isEmpty()) onFileDropped(p);
            e->acceptProposedAction();
        }
    }
    void enterEvent(QEnterEvent *e) override
    {
        if (onEnter) onEnter();
        QPushButton::enterEvent(e);
    }
    void leaveEvent(QEvent *e) override
    {
        if (onLeave) onLeave();
        QPushButton::leaveEvent(e);
    }
    void paintEvent(QPaintEvent *e) override
    {
        QPushButton::paintEvent(e);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        if (m_progress > 0 && m_progress < 100) {
            p.setBrush(QColor(22, 163, 74, 52));
            p.drawRoundedRect(QRectF(2, 2, (width() - 4) * (m_progress / 100.0), height() - 4), 5, 5);
            p.setBrush(QColor("#16a34a"));
            p.drawRoundedRect(QRectF(4, height() - 4, (width() - 8) * (m_progress / 100.0), 3), 1.5, 1.5);
            return;
        }
        if (m_attention) {
            p.setBrush(QColor(245, 158, 11, 56));
            p.drawRoundedRect(QRectF(2, 2, width() - 4, height() - 4), 6, 6);
            p.setBrush(QColor("#ea580c"));
            p.drawRoundedRect(QRectF((width() - 18.0) / 2.0, height() - 4.0, 18.0, 3.0), 1.5, 1.5);
            return;
        }
        if (!m_open)
            return;
        const qreal pillW = m_active ? 16.0 : 6.0;
        const qreal pillH = 3.0;
        const qreal x = (width() - pillW) / 2.0;
        const qreal y = height() - 4.0;
        p.setBrush(m_active ? (m_dark ? QColor("#60cdff") : QColor("#0067c0")) : QColor("#71717a"));
        p.drawRoundedRect(QRectF(x, y, pillW, pillH), 1.5, 1.5);
    }

private:
    void applyStyle()
    {
        if (m_dark) {
            setStyleSheet(m_active
                ? "QPushButton { background: rgba(255, 255, 255, 28); border: 1px solid rgba(255, 255, 255, 36); border-radius: 6px; }"
                  "QPushButton:hover { background: rgba(255, 255, 255, 40); }"
                : "QPushButton { background: transparent; border: none; border-radius: 6px; }"
                  "QPushButton:hover { background: rgba(255, 255, 255, 20); }");
        } else {
            setStyleSheet(m_active
                ? "QPushButton { background: rgba(255, 255, 255, 210); border: 1px solid rgba(0, 0, 0, 16); border-radius: 6px; }"
                  "QPushButton:hover { background: rgba(255, 255, 255, 240); }"
                : "QPushButton { background: transparent; border: none; border-radius: 6px; }"
                  "QPushButton:hover { background: rgba(0, 0, 0, 14); }");
        }
    }

    bool m_open = false;
    bool m_active = false;
    bool m_dark = false;
    bool m_attention = false;
    int m_progress = 0;
};

namespace {
QString wmoCodeToDutch(int code)
{
    if (code == 0) return "Zonnig";
    if (code <= 2) return "Licht bewolkt";
    if (code == 3) return "Bewolkt";
    if (code <= 48) return "Mistig";
    if (code <= 57) return "Motregen";
    if (code <= 67) return "Regen";
    if (code <= 77) return "Sneeuw";
    if (code <= 82) return "Buien";
    return "Onweer";
}
} // namespace

Taskbar::Taskbar(QWidget *parent)
    : QWidget(parent)
    , m_widgetsBtn(new QPushButton(this))
    , m_centerBox(new QWidget(this))
    , m_centerLayout(new QHBoxLayout(m_centerBox))
    , m_start(new QPushButton(m_centerBox))
    , m_search(new QPushButton("  Zoeken", m_centerBox))
    , m_taskView(new QPushButton(m_centerBox))
    , m_trayBox(new QWidget(this))
    , m_chevronBtn(new QPushButton(m_trayBox))
    , m_langBtn(new QPushButton("NLD\nBEP", m_trayBox))
    , m_qsPill(new QPushButton(m_trayBox))
    , m_clockPill(new QPushButton(m_trayBox))
    , m_clockLabel(new QLabel(m_clockPill))
    , m_showDesktopBtn(new QPushButton(m_trayBox))
    , m_timer(new QTimer(this))
{
    setFixedHeight(48);
    setAttribute(Qt::WA_StyledBackground, true);

    // 1. Far Left: Weather / Widgets pill
    m_widgetsBtn->setObjectName("winPill");
    m_widgetsBtn->setFocusPolicy(Qt::NoFocus);
    m_widgetsBtn->setFixedSize(142, 40);
    m_widgetsBtn->setToolTip("Widgets");
    auto *wl = new QHBoxLayout(m_widgetsBtn);
    wl->setContentsMargins(8, 2, 10, 2);
    wl->setSpacing(8);
    auto *wIcon = new QLabel(m_widgetsBtn);
    wIcon->setPixmap(WinIcons::weather(26).pixmap(26, 26));
    wIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_weatherText = new QLabel("<b>6°C</b><br><span style='color:#71717a;font-size:10px;'>Bewolkt</span>", m_widgetsBtn);
    m_weatherText->setAttribute(Qt::WA_TransparentForMouseEvents);
    wl->addWidget(wIcon);
    wl->addWidget(m_weatherText);

    // 2. Center: Start, Search Pill, Task View, Pinned Apps
    m_start->setObjectName("iconBtn");
    m_start->setIcon(WinIcons::startLogo(26));
    m_start->setIconSize(QSize(26, 26));
    m_start->setFixedSize(42, 42);
    m_start->setToolTip("Start");

    m_search->setObjectName("searchPill");
    m_search->setIcon(WinIcons::search(16));
    m_search->setIconSize(QSize(16, 16));
    m_search->setFixedSize(210, 32);
    m_search->setFocusPolicy(Qt::NoFocus);

    m_taskView->setObjectName("iconBtn");
    m_taskView->setIcon(WinIcons::taskView(22));
    m_taskView->setIconSize(QSize(22, 22));
    m_taskView->setFixedSize(40, 42);
    m_taskView->setToolTip("Taakweergave");
    m_taskView->setFocusPolicy(Qt::NoFocus);

    m_centerLayout->setContentsMargins(0, 0, 0, 0);
    m_centerLayout->setSpacing(5);
    m_centerLayout->addWidget(m_start);
    m_centerLayout->addWidget(m_search);
    m_centerLayout->addWidget(m_taskView);

    struct Pinned { const char *id; const char *tip; QIcon icon; };
    const Pinned pinned[] = {
        {"explorer", "Verkenner",    WinIcons::explorer(28)},
        {"browser",  "Browser",      WinIcons::browser(28)},
        {"store",    "Arento Store", WinIcons::store(28)},
        {"terminal", "Terminal",     WinIcons::terminal(28)},
        {"settings", "Instellingen", WinIcons::settings(28)},
    };
    for (const auto &p : pinned) {
        auto *btn = new TaskbarAppButton(p.icon, p.tip, m_centerBox);
        const QString appId = p.id;
        const QString tip = p.tip;
        connect(btn, &QPushButton::clicked, this, [this, appId] {
            for (const auto &ew : m_externalWindows) {
                if (ew.mappedAppId == appId) {
                    emit externalWindowClicked(ew.xid);
                    return;
                }
            }
            int existingId = -1;
            for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
                if (it.value() == appId) {
                    existingId = it.key();
                    if (existingId == m_activeId) break;
                }
            }
            if (existingId != -1)
                emit windowClicked(existingId);
            else
                emit pinnedAppClicked(appId);
        });
        connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, appId, tip](const QPoint &pos) {
            QMenu m(this);
            // Rich Windows 11 Jump Lists per pinned app
            if (appId == "explorer") {
                m.addAction("Thuis", this, [this] { emit jumpActionRequested("explorer", "home"); });
                m.addAction("Downloads", this, [this] { emit jumpActionRequested("explorer", "downloads"); });
                m.addAction("Documenten", this, [this] { emit jumpActionRequested("explorer", "documents"); });
                m.addAction("Bureaublad", this, [this] { emit jumpActionRequested("explorer", "desktop"); });
                m.addAction("Deze pc", this, [this] { emit jumpActionRequested("explorer", "thispc"); });
                m.addSeparator();
            } else if (appId == "browser") {
                m.addAction("Nieuw venster", this, [this] { emit jumpActionRequested("browser", "new"); });
                m.addAction("Nieuw privévenster", this, [this] { emit jumpActionRequested("browser", "private"); });
                m.addSeparator();
            } else if (appId == "settings") {
                m.addAction("Beeldscherm", this, [this] { emit jumpActionRequested("settings", "display"); });
                m.addAction("Geluid", this, [this] { emit jumpActionRequested("settings", "sound"); });
                m.addAction("Netwerk en internet", this, [this] { emit jumpActionRequested("settings", "network"); });
                m.addSeparator();
            } else if (appId == "store") {
                m.addAction("Arento Store openen", this, [this] { emit pinnedAppClicked("store"); });
                m.addSeparator();
            } else {
                // External .desktop Jump Lists ([Desktop Action ...])
                const auto matched = AppIndex::searchApps(tip, 1);
                if (!matched.isEmpty()) {
                    const auto jActs = AppIndex::desktopActionsForFile(matched.first().desktopFile);
                    for (const auto &ja : jActs) {
                        m.addAction(ja.name, this, [cmd = ja.execCmd] {
                            QStringList p = QProcess::splitCommand(cmd);
                            if (!p.isEmpty()) QProcess::startDetached(p.first(), p.mid(1));
                        });
                    }
                    if (!jActs.isEmpty()) m.addSeparator();
                }
            }
            m.addAction(QString("%1 openen").arg(tip), this, [this, appId] { emit pinnedAppClicked(appId); });
            int openId = -1;
            for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
                if (it.value() == appId) { openId = it.key(); break; }
            }
            if (openId != -1) {
                m.addSeparator();
                m.addAction("Venster sluiten", this, [this, openId] { emit closeWindowRequested(openId); });
            }
            m.exec(btn->mapToGlobal(pos));
        });
        m_pinnedButtons.insert(appId, btn);
        btn->onEnter = [this, btn, appId] {
            emit appHovered(appId, btn->mapToGlobal(QPoint(btn->width() / 2, 0)));
        };
        btn->onLeave = [this] {
            emit appHoverLeft();
        };
        btn->onFileDropped = [this, appId](const QString &filePath) {
            emit fileDroppedOnApp(appId, filePath);
        };
        m_centerLayout->addWidget(btn);
    }

    // 3. Far Right: Chevron, NLD/BEP, Unified Quick Settings pill, Unified Clock+Bell pill, Show Desktop sliver
    m_chevronBtn->setObjectName("iconBtn");
    m_chevronBtn->setIcon(WinIcons::chevronUp(14));
    m_chevronBtn->setIconSize(QSize(14, 14));
    m_chevronBtn->setFixedSize(28, 38);
    m_chevronBtn->setToolTip("Verborgen pictogrammen weergeven");
    m_chevronBtn->setFocusPolicy(Qt::NoFocus);

    m_langBtn->setObjectName("langBtn");
    m_langBtn->setFixedSize(36, 38);
    m_langBtn->setToolTip("Toetsenbordindeling");
    m_langBtn->setFocusPolicy(Qt::NoFocus);

    // Unified Quick Settings pill (Wi-Fi + Volume + Battery)
    m_qsPill->setObjectName("winPill");
    m_qsPill->setFocusPolicy(Qt::NoFocus);
    m_qsPill->setFixedSize(84, 38);
    auto *qsl = new QHBoxLayout(m_qsPill);
    qsl->setContentsMargins(8, 0, 8, 0);
    qsl->setSpacing(8);
    m_netIcon = new QLabel(m_qsPill);
    m_volIcon = new QLabel(m_qsPill);
    m_batIcon = new QLabel(m_qsPill);
    for (auto *lbl : {m_netIcon, m_volIcon, m_batIcon}) {
        lbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        lbl->setStyleSheet("background: transparent;");
        qsl->addWidget(lbl);
    }

    // Unified Clock + Notification Bell pill
    m_clockPill->setObjectName("winPill");
    m_clockPill->setFocusPolicy(Qt::NoFocus);
    m_clockPill->setFixedSize(110, 38);
    m_clockPill->setToolTip("Datum, tijd en meldingen");
    auto *cl = new QHBoxLayout(m_clockPill);
    cl->setContentsMargins(8, 0, 8, 0);
    cl->setSpacing(8);
    m_clockLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_clockLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_bellIcon = new QLabel(m_clockPill);
    m_bellIcon->setStyleSheet("background: transparent;");
    m_bellIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_notifBadge = new QLabel(m_clockPill);
    m_notifBadge->setAlignment(Qt::AlignCenter);
    m_notifBadge->setFixedSize(18, 18);
    m_notifBadge->setStyleSheet("background: #0067c0; color: white; border-radius: 9px; font-size: 10px; font-weight: bold;");
    m_notifBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_notifBadge->hide();
    cl->addWidget(m_clockLabel);
    cl->addWidget(m_bellIcon);
    cl->addWidget(m_notifBadge);

    // Far-right Show Desktop sliver
    m_showDesktopBtn->setObjectName("showDesktop");
    m_showDesktopBtn->setFixedSize(10, 48);
    m_showDesktopBtn->setToolTip("Bureaublad weergeven");
    m_showDesktopBtn->setFocusPolicy(Qt::NoFocus);

    auto *trayLayout = new QHBoxLayout(m_trayBox);
    trayLayout->setContentsMargins(0, 0, 0, 0);
    trayLayout->setSpacing(2);

    // Privacy indicator dots (Orange = Mic active, Green = Camera active)
    m_micDot = new QLabel(m_trayBox);
    m_micDot->setFixedSize(10, 10);
    m_micDot->setToolTip("Privacy-indicator: Microfoon is actief in gebruik");
    m_micDot->setStyleSheet("background: #f97316; border-radius: 5px;");
    m_micDot->hide();
    m_camDot = new QLabel(m_trayBox);
    m_camDot->setFixedSize(10, 10);
    m_camDot->setToolTip("Privacy-indicator: Camera is actief in gebruik");
    m_camDot->setStyleSheet("background: #22c55e; border-radius: 5px;");
    m_camDot->hide();

    m_sniBox = new QWidget(m_trayBox);
    auto *sniLayout = new QHBoxLayout(m_sniBox);
    sniLayout->setContentsMargins(0, 0, 0, 0);
    sniLayout->setSpacing(2);

    trayLayout->addWidget(m_sniBox);
    trayLayout->addWidget(m_micDot);
    trayLayout->addWidget(m_camDot);
    trayLayout->addWidget(m_chevronBtn);

    auto *privTimer = new QTimer(this);
    connect(privTimer, &QTimer::timeout, this, [this] {
        // Non-blocking async mic & camera probe (never blocks the UI thread!)
        AsyncProc::run("pactl", {"list", "short", "source-outputs"}, this, [this](int code, const QString &out, const QString &) {
            const bool mic = (code == 0 && !out.isEmpty());
            if (m_micDot->isVisible() != mic) {
                m_micDot->setVisible(mic);
                layoutItems();
            }
        });
        const auto devs = QDir("/dev").entryList({"video*"}, QDir::System);
        if (!devs.isEmpty()) {
            QStringList args;
            for (const QString &d : devs) args << ("/dev/" + d);
            AsyncProc::run("fuser", args, this, [this](int code, const QString &, const QString &) {
                const bool cam = (code == 0);
                if (m_camDot->isVisible() != cam) {
                    m_camDot->setVisible(cam);
                    layoutItems();
                }
            });
        }
    });
    privTimer->start(4000);
    trayLayout->addWidget(m_langBtn);
    trayLayout->addWidget(m_qsPill);
    trayLayout->addWidget(m_clockPill);
    trayLayout->addSpacing(4);
    trayLayout->addWidget(m_showDesktopBtn);

    connect(m_widgetsBtn, &QPushButton::clicked, this, &Taskbar::widgetsClicked);
    connect(m_start, &QPushButton::clicked, this, &Taskbar::startClicked);
    connect(m_search, &QPushButton::clicked, this, &Taskbar::searchClicked);
    connect(m_taskView, &QPushButton::clicked, this, &Taskbar::taskViewClicked);
    connect(m_chevronBtn, &QPushButton::clicked, this, &Taskbar::chevronClicked);
    connect(m_langBtn, &QPushButton::clicked, this, &Taskbar::langClicked);
    connect(m_qsPill, &QPushButton::clicked, this, &Taskbar::quickSettingsClicked);
    connect(m_clockPill, &QPushButton::clicked, this, &Taskbar::clockClicked);
    connect(m_showDesktopBtn, &QPushButton::clicked, this, &Taskbar::showDesktopClicked);

    setDarkTheme(false);

    // Restore persisted taskbar preferences
    QSettings tbCfg("Arento", "ArentoOS");
    m_showSeconds = tbCfg.value("taskbar/showSeconds", false).toBool();
    m_compact = tbCfg.value("taskbar/compact", false).toBool();
    m_autoHide = tbCfg.value("taskbar/autoHide", false).toBool();
    if (m_compact) setFixedHeight(40);

    // Subscribe to Unity LauncherEntry D-Bus updates (Firefox, Steam, Telegram, qBittorrent)
    QDBusConnection::sessionBus().connect(
        QString(), QString(), "com.canonical.Unity.LauncherEntry", "Update",
        this, SLOT(onUnityLauncherUpdate(QString, QVariantMap)));

    connect(m_timer, &QTimer::timeout, this, &Taskbar::updateClock);
    m_timer->start(1000);
    updateClock();
    updateBatteryTooltip();

    auto *batTimer = new QTimer(this);
    connect(batTimer, &QTimer::timeout, this, &Taskbar::updateBatteryTooltip);
    batTimer->start(30000);

    auto *weatherTimer = new QTimer(this);
    connect(weatherTimer, &QTimer::timeout, this, &Taskbar::fetchLiveWeather);
    weatherTimer->start(900000); // 15 minutes
    QTimer::singleShot(1500, this, &Taskbar::fetchLiveWeather);
}

void Taskbar::updateBatteryTooltip()
{
    QString batInfo = "Netstroom (100%)";
    QDir psDir("/sys/class/power_supply");
    for (const QString &entry : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry.startsWith("BAT")) {
            QFile capF(psDir.filePath(entry + "/capacity"));
            QFile stF(psDir.filePath(entry + "/status"));
            if (capF.open(QIODevice::ReadOnly)) {
                const QString cap = QString::fromUtf8(capF.readAll()).trimmed();
                QString st;
                if (stF.open(QIODevice::ReadOnly))
                    st = QString::fromUtf8(stF.readAll()).trimmed();
                batInfo = QString("Batterij: %1% (%2)").arg(cap, st.isEmpty() ? "Actief" : st);
                break;
            }
        }
    }
    m_qsPill->setToolTip(QString("Netwerk, geluid en batterij\n%1").arg(batInfo));
}

void Taskbar::fetchLiveWeather()
{
    auto *proc = new QProcess(this);
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc](int code, QProcess::ExitStatus) {
        if (code == 0 && m_weatherText) {
            const auto doc = QJsonDocument::fromJson(proc->readAllStandardOutput());
            const auto cur = doc.object().value("current_weather").toObject();
            if (cur.contains("temperature")) {
                const int temp = qRound(cur.value("temperature").toDouble());
                const QString desc = wmoCodeToDutch(cur.value("weathercode").toInt());
                m_weatherText->setText(QString("<b>%1°C</b><br><span style='color:#71717a;font-size:10px;'>%2</span>")
                                           .arg(temp).arg(desc));
            }
        }
        proc->deleteLater();
    });
    proc->start("curl", {"-s", "--max-time", "4",
                         "https://api.open-meteo.com/v1/forecast?latitude=51.05&longitude=3.72&current_weather=true"});
}

void Taskbar::addWindow(int id, const QString &appId, const QString &)
{
    m_windowAppId.insert(id, appId);
    refreshAppIndicators();
}

void Taskbar::removeWindow(int id)
{
    m_windowAppId.remove(id);
    m_windowRects.remove(id);
    if (m_activeId == id)
        m_activeId = -1;
    refreshAppIndicators();
}

void Taskbar::setActiveWindow(int id)
{
    m_activeId = id;
    refreshAppIndicators();
}

void Taskbar::updateWindowTitle(int, const QString &)
{
}

void Taskbar::updateWindowGeometry(int id, const QRect &globalRect)
{
    m_windowRects.insert(id, globalRect);
    if (m_multiMonitorMode == MultiMonitorMode::OnlyThisScreen)
        refreshAppIndicators();
}

void Taskbar::setScreenGeometry(const QRect &screenRect)
{
    if (m_screenRect == screenRect)
        return;
    m_screenRect = screenRect;
    setExternalWindows(m_allExternalWindows, m_activeExternalXid);
}

void Taskbar::setMultiMonitorMode(MultiMonitorMode mode)
{
    if (m_multiMonitorMode == mode)
        return;
    m_multiMonitorMode = mode;
    setExternalWindows(m_allExternalWindows, m_activeExternalXid);
}

void Taskbar::setSecondaryMonitor(bool secondary)
{
    m_secondaryMonitor = secondary;
    if (m_chevronBtn) m_chevronBtn->setVisible(!secondary);
    if (m_langBtn) m_langBtn->setVisible(!secondary);
    if (m_sniBox) m_sniBox->setVisible(!secondary);
    if (m_qsPill) m_qsPill->setVisible(!secondary);
    if (m_widgetsBtn) m_widgetsBtn->setVisible(!secondary);
    layoutItems();
}

QList<ExternalWindow> Taskbar::filterWindowsForScreen(const QList<ExternalWindow> &all,
                                                      const QRect &screenRect,
                                                      bool onlyThisScreen)
{
    if (!onlyThisScreen || !screenRect.isValid())
        return all;
    QList<ExternalWindow> filtered;
    for (const auto &ew : all) {
        if (!ew.geometry.isValid()) {
            filtered << ew;
            continue;
        }
        const QPoint center = ew.geometry.center();
        if (screenRect.contains(center) || screenRect.intersects(ew.geometry))
            filtered << ew;
    }
    return filtered;
}

void Taskbar::setLanguageLabel(const QString &label)
{
    m_langBtn->setText(label);
}

void Taskbar::setCentered(bool centered)
{
    m_centered = centered;
    layoutItems();
}

void Taskbar::setItemsVisible(bool showSearch, bool showTaskView, bool showWidgets)
{
    m_search->setVisible(showSearch);
    m_taskView->setVisible(showTaskView);
    m_widgetsBtn->setVisible(showWidgets);
    layoutItems();
}

void Taskbar::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "Taskbar { background: transparent; border-top: 1px solid rgba(255, 255, 255, 24); }"
            "QPushButton#winPill { background: transparent; border: none; border-radius: 6px; padding: 0 8px; color: white; }"
            "QPushButton#winPill:hover { background: rgba(255, 255, 255, 22); }"
            "QPushButton#iconBtn { background: transparent; border: none; border-radius: 6px; padding: 4px; }"
            "QPushButton#iconBtn:hover { background: rgba(255, 255, 255, 22); }"
            "QPushButton#searchPill { background-color: rgba(255, 255, 255, 20); color: #e4e4e7; border: 1px solid rgba(255, 255, 255, 28); border-radius: 16px; padding: 0 14px; text-align: left; font-size: 13px; }"
            "QPushButton#searchPill:hover { background-color: rgba(255, 255, 255, 30); }"
            "QPushButton#langBtn { background: transparent; border: none; border-radius: 6px; color: #e4e4e7; font-size: 10px; padding: 2px 6px; }"
            "QPushButton#langBtn:hover { background: rgba(255, 255, 255, 22); }"
            "QPushButton#showDesktop { background: transparent; border: none; border-left: 1px solid rgba(255, 255, 255, 28); }"
            "QPushButton#showDesktop:hover { background: rgba(255, 255, 255, 35); }");
        m_clockLabel->setStyleSheet("color: white; font-size: 11px; background: transparent;");
        if (m_weatherText) m_weatherText->setStyleSheet("color: white; font-size: 12px; background: transparent;");
    } else {
        setStyleSheet(
            "Taskbar { background: transparent; border-top: 1px solid rgba(0, 0, 0, 22); }"
            "QPushButton#winPill { background: transparent; border: none; border-radius: 6px; padding: 0 8px; color: #1a1a1a; }"
            "QPushButton#winPill:hover { background: rgba(0, 0, 0, 14); }"
            "QPushButton#iconBtn { background: transparent; border: none; border-radius: 6px; padding: 4px; }"
            "QPushButton#iconBtn:hover { background: rgba(0, 0, 0, 14); }"
            "QPushButton#searchPill { background-color: #ffffff; color: #52525b; border: 1px solid rgba(0, 0, 0, 28); border-radius: 16px; padding: 0 14px; text-align: left; font-size: 13px; }"
            "QPushButton#searchPill:hover { background-color: #fafafa; border: 1px solid rgba(0, 0, 0, 42); }"
            "QPushButton#langBtn { background: transparent; border: none; border-radius: 6px; color: #1a1a1a; font-size: 10px; padding: 2px 6px; }"
            "QPushButton#langBtn:hover { background: rgba(0, 0, 0, 14); }"
            "QPushButton#showDesktop { background: transparent; border: none; border-left: 1px solid rgba(0, 0, 0, 24); }"
            "QPushButton#showDesktop:hover { background: rgba(0, 0, 0, 16); }");
        m_clockLabel->setStyleSheet("color: #1a1a1a; font-size: 11px; background: transparent;");
        if (m_weatherText) m_weatherText->setStyleSheet("color: #1a1a1a; font-size: 12px; background: transparent;");
    }
    const QColor ink = dark ? QColor("#e4e4e7") : QColor("#1a1a1a");
    m_search->setIcon(WinIcons::search(16, ink));
    m_taskView->setIcon(WinIcons::taskView(22, ink));
    m_chevronBtn->setIcon(WinIcons::chevronUp(14, ink));
    if (m_netIcon) m_netIcon->setPixmap(WinIcons::network(16, ink).pixmap(16, 16));
    if (m_volIcon) m_volIcon->setPixmap(WinIcons::volume(16, ink).pixmap(16, 16));
    if (m_batIcon) m_batIcon->setPixmap(WinIcons::battery(18, ink).pixmap(16, 16));
    if (m_bellIcon) m_bellIcon->setPixmap(WinIcons::bell(16, ink).pixmap(16, 16));
    for (auto *b : m_pinnedButtons) b->setDark(dark);
    for (auto *b : m_dynamicExtButtons) b->setDark(dark);
}

void Taskbar::setExternalWindows(const QList<ExternalWindow> &windows, unsigned long activeXid)
{
    m_allExternalWindows = windows;
    m_externalWindows = filterWindowsForScreen(
        windows, m_screenRect, m_multiMonitorMode == MultiMonitorMode::OnlyThisScreen);
    m_activeExternalXid = activeXid;

    QList<unsigned long> aliveUnmapped;
    for (const auto &ew : m_externalWindows) {
        if (!ew.mappedAppId.isEmpty())
            continue;
        aliveUnmapped << ew.xid;
        if (!m_dynamicExtButtons.contains(ew.xid)) {
            auto *btn = new TaskbarAppButton(resolveExternalAppIcon(ew.wmClass), ew.title, m_centerBox);
            btn->setDark(m_dark);
            btn->setAttention(ew.demandsAttention);
            const unsigned long xid = ew.xid;
            connect(btn, &QPushButton::clicked, this, [this, xid] { emit externalWindowClicked(xid); });
            m_dynamicExtButtons.insert(ew.xid, btn);
            m_centerLayout->addWidget(btn);
        } else {
            m_dynamicExtButtons[ew.xid]->setToolTip(ew.title);
            m_dynamicExtButtons[ew.xid]->setAttention(ew.demandsAttention);
        }
    }

    for (auto it = m_dynamicExtButtons.begin(); it != m_dynamicExtButtons.end(); ) {
        if (!aliveUnmapped.contains(it.key())) {
            m_centerLayout->removeWidget(it.value());
            it.value()->deleteLater();
            it = m_dynamicExtButtons.erase(it);
        } else {
            ++it;
        }
    }

    refreshAppIndicators();
    layoutItems();
}

void Taskbar::refreshAppIndicators()
{
    auto internalWindowOnScreen = [this](int winId) -> bool {
        if (m_multiMonitorMode != MultiMonitorMode::OnlyThisScreen || !m_screenRect.isValid())
            return true;
        const QRect r = m_windowRects.value(winId);
        if (!r.isValid())
            return !m_secondaryMonitor; // Primary screen owns unpositioned internal windows
        return m_screenRect.contains(r.center()) || m_screenRect.intersects(r);
    };

    const QString activeInternalApp = internalWindowOnScreen(m_activeId) ? m_windowAppId.value(m_activeId) : QString();
    for (auto it = m_pinnedButtons.cbegin(); it != m_pinnedButtons.cend(); ++it) {
        const QString &appId = it.key();
        bool isOpen = false;
        bool isActive = (m_activeId != -1 && activeInternalApp == appId && m_activeExternalXid == 0);
        for (auto wit = m_windowAppId.cbegin(); wit != m_windowAppId.cend(); ++wit) {
            if (wit.value() == appId && internalWindowOnScreen(wit.key())) { isOpen = true; break; }
        }
        for (const auto &ew : m_externalWindows) {
            if (ew.mappedAppId == appId) {
                isOpen = true;
                if (ew.xid == m_activeExternalXid && !ew.minimized)
                    isActive = true;
            }
        }
        it.value()->setAppState(isOpen, isActive);
    }

    for (auto it = m_dynamicExtButtons.cbegin(); it != m_dynamicExtButtons.cend(); ++it) {
        bool isActive = (it.key() == m_activeExternalXid);
        for (const auto &ew : m_externalWindows) {
            if (ew.xid == it.key() && ew.minimized)
                isActive = false;
        }
        it.value()->setAppState(true, isActive);
    }
}

void Taskbar::layoutItems()
{
    m_centerBox->adjustSize();
    const int cw = m_centerBox->sizeHint().width();
    const int ch = m_centerBox->sizeHint().height();

    m_trayBox->adjustSize();
    const int tw = m_trayBox->sizeHint().width();
    m_trayBox->setGeometry(width() - tw, 0, tw, height());

    if (m_centered) {
        m_widgetsBtn->setGeometry(10, (height() - m_widgetsBtn->height()) / 2, m_widgetsBtn->width(), m_widgetsBtn->height());
        m_centerBox->setGeometry((width() - cw) / 2, (height() - ch) / 2, cw, ch);
    } else {
        m_centerBox->setGeometry(10, (height() - ch) / 2, cw, ch);
        m_widgetsBtn->setGeometry(width() - tw - m_widgetsBtn->width() - 8, (height() - m_widgetsBtn->height()) / 2,
                                  m_widgetsBtn->width(), m_widgetsBtn->height());
    }
}

void Taskbar::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    layoutItems();
}

void Taskbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 0, m_dark, false);
}

void Taskbar::setNotificationCount(int count)
{
    if (!m_notifBadge) return;
    if (count > 0) {
        m_notifBadge->setText(count > 9 ? "9+" : QString::number(count));
        m_notifBadge->show();
        m_clockPill->setFixedSize(130, 38);
    } else {
        m_notifBadge->hide();
        m_clockPill->setFixedSize(110, 38);
    }
    layoutItems();
}

void Taskbar::setExternalTrayItems(const QList<SniTrayItem> &items)
{
    if (!m_sniBox) return;
    auto *hl = qobject_cast<QHBoxLayout *>(m_sniBox->layout());
    if (!hl) return;
    while (QLayoutItem *it = hl->takeAt(0)) {
        delete it->widget();
        delete it;
    }
    for (const SniTrayItem &item : items) {
        auto *btn = new QPushButton(m_sniBox);
        btn->setObjectName("iconBtn");
        btn->setFixedSize(28, 32);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(item.title);
        QIcon ic = !item.iconName.isEmpty() ? QIcon::fromTheme(item.iconName) : QIcon();
        if (ic.isNull()) ic = WinIcons::fluentGlyph("app", 16);
        btn->setIcon(ic);
        btn->setIconSize(QSize(16, 16));
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        const QString svc = item.service;
        const QString path = item.objectPath;
        connect(btn, &QPushButton::clicked, this, [this, btn, svc, path] {
            const QPoint gp = btn->mapToGlobal(btn->rect().center());
            emit sniItemActivated(svc, path, gp.x(), gp.y());
        });
        connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, svc, path](const QPoint &p) {
            const QPoint gp = btn->mapToGlobal(p);
            emit sniItemContextMenu(svc, path, gp.x(), gp.y());
        });
        hl->addWidget(btn);
    }
    layoutItems();
}

void Taskbar::setAppProgress(const QString &appId, int percent)
{
    if (auto *btn = m_pinnedButtons.value(appId, nullptr))
        btn->setProgress(percent);
}

QRect Taskbar::iconRectForApp(const QString &appId) const
{
    if (auto *btn = m_pinnedButtons.value(appId, nullptr)) {
        const QPoint topLeft = parentWidget()
                                   ? btn->mapTo(parentWidget(), QPoint(0, 0))
                                   : btn->mapToGlobal(QPoint(0, 0));
        return QRect(topLeft, btn->size());
    }
    return QRect(width() / 2 - 20, y() + 4, 40, 40);
}

void Taskbar::setShowSeconds(bool show)
{
    m_showSeconds = show;
    QSettings("Arento", "ArentoOS").setValue("taskbar/showSeconds", show);
    m_clockPill->setFixedSize(show ? 128 : 110, 38);
    updateClock();
}

void Taskbar::setCompactMode(bool compact)
{
    m_compact = compact;
    QSettings("Arento", "ArentoOS").setValue("taskbar/compact", compact);
    setFixedHeight(m_autoHide && !m_hovered ? 4 : (compact ? 40 : 48));
    if (isWindow())
        DisplayBackend::updateExclusiveZone(this, m_autoHide ? 0 : height());
    emit layoutHeightChanged();
    layoutItems();
}

void Taskbar::setAutoHide(bool autoHide)
{
    m_autoHide = autoHide;
    QSettings("Arento", "ArentoOS").setValue("taskbar/autoHide", autoHide);
    setFixedHeight(m_autoHide && !m_hovered ? 4 : (m_compact ? 40 : 48));
    if (isWindow())
        DisplayBackend::updateExclusiveZone(this, m_autoHide ? 0 : height());
    emit layoutHeightChanged();
}

void Taskbar::enterEvent(QEnterEvent *e)
{
    m_hovered = true;
    if (m_autoHide) {
        setFixedHeight(m_compact ? 40 : 48);
        emit layoutHeightChanged();
    }
    QWidget::enterEvent(e);
}

void Taskbar::leaveEvent(QEvent *e)
{
    m_hovered = false;
    if (m_autoHide) {
        setFixedHeight(4);
        emit layoutHeightChanged();
    }
    QWidget::leaveEvent(e);
}

void Taskbar::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu menu(this);
    menu.addAction("Taakbeheer (Ctrl+Shift+Esc)", this, &Taskbar::taskManagerRequested);
    menu.addAction("Taakbalkinstellingen", this, &Taskbar::taskbarSettingsRequested);
    menu.addSeparator();
    auto *actSec = menu.addAction("Seconden weergeven in systeemvakklok");
    actSec->setCheckable(true);
    actSec->setChecked(m_showSeconds);
    connect(actSec, &QAction::toggled, this, &Taskbar::setShowSeconds);

    auto *actComp = menu.addAction("Compacte taakbalk (40 px)");
    actComp->setCheckable(true);
    actComp->setChecked(m_compact);
    connect(actComp, &QAction::toggled, this, &Taskbar::setCompactMode);

    auto *actAuto = menu.addAction("Taakbalk automatisch verbergen");
    actAuto->setCheckable(true);
    actAuto->setChecked(m_autoHide);
    connect(actAuto, &QAction::toggled, this, &Taskbar::setAutoHide);

    menu.exec(e->globalPos());
}

void Taskbar::onUnityLauncherUpdate(const QString &appUri, const QVariantMap &props)
{
    QString appId;
    const QString lc = appUri.toLower();
    if (lc.contains("firefox") || lc.contains("zen") || lc.contains("chrom")) appId = "browser";
    else if (lc.contains("terminal")) appId = "terminal";
    else if (lc.contains("store")) appId = "store";
    if (appId.isEmpty()) return;

    const bool visible = props.value("progress-visible", false).toBool();
    const double prog = props.value("progress", 0.0).toDouble();
    setAppProgress(appId, visible ? qRound(prog * 100.0) : 0);
}

void Taskbar::updateClock()
{
    const QString fmt = m_showSeconds ? "HH:mm:ss\nd/MM/yyyy" : "HH:mm\nd/MM/yyyy";
    m_clockLabel->setText(QDateTime::currentDateTime().toString(fmt));
    layoutItems();
}
