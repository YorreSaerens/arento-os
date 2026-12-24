#include "taskbar.h"
#include "uitranslate.h"
#include "settingsextra.h"
#include "contextmenu.h"
#include <algorithm>
#include "icons.h"
#include "acrylic.h"
#include "security.h"
#include "appindex.h"
#include "asyncproc.h"
#include "displaybackend.h"
#include <QWindow>
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QMenu>
#include <QDateTime>
#include <QLocale>
#include <QPainter>
#include <QKeyEvent>
#include <QDir>
#include <QFile>
#include "powersecurity.h"
#include <QProcess>
#include <QJsonDocument>
#include <QJsonObject>
#include <QEnterEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPropertyAnimation>
#include <QRegularExpression>
#include <QFontMetrics>
#include <QUrl>
#include <QContextMenuEvent>
#include <QSettings>
#include <QDBusConnection>
#include <QVariantMap>
#include <QAction>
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

static QIcon iconForInternalApp(const QString &appId, const QString &title)
{
    const int sz = 26;
    static const QStringList kKnown = {
        "settings", "taskmgr", "explorer", "browser", "terminal", "calculator", "notepad", "sticky",
        "paint", "store", "onlyoffice", "photos", "clock", "snip", "recorder", "disks", "thispc",
        "camera", "trash", "gaming", "devicemanager", "eventviewer", "winver", "security", "recovery", "weather",
        "contacts", "drivers", "ai", "mediaplayer", "maps", "mail", "phonelink", "rdp", "services", "crashes",
        "feedback", "tips"};
    if (kKnown.contains(appId))
        return WinIcons::forAppId(appId, sz);
    if (appId == "settings" || appId == "taskmgr") return WinIcons::settings(sz);
    if (appId == "explorer") return WinIcons::explorer(sz);
    if (appId == "browser") return WinIcons::browser(sz);
    if (appId == "terminal") return WinIcons::terminal(sz);
    if (appId == "calculator") return WinIcons::calculator(sz);
    if (appId == "notepad" || appId == "paint" || appId == "sticky") return WinIcons::notepad(sz);
    if (appId == "store") return WinIcons::store(sz);
    if (appId == "weather" || appId == "photos") return WinIcons::weather(sz);
    if (appId == "disks" || appId == "devicemanager" || appId == "drivers") return WinIcons::thisPc(sz);
    if (appId == "clock") return WinIcons::bell(sz, QColor("#0067c0"));
    if (appId == "recorder" || appId == "mediaplayer") return WinIcons::volume(sz, QColor("#0067c0"));
    // Generic Fluent-style letter tile
    QPixmap pm(sz * 2, sz * 2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#0067c0"));
    p.drawRoundedRect(QRectF(4, 4, pm.width() - 8, pm.height() - 8), 10, 10);
    QFont f;
    f.setPixelSize(pm.height() / 2);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    const QString src = title.isEmpty() ? appId : title;
    p.drawText(pm.rect(), Qt::AlignCenter, src.isEmpty() ? QStringLiteral("?") : src.left(1).toUpper());
    p.end();
    return QIcon(pm);
}

// Settings > Taakbalk > "Badges weergeven in taakbalk-apps"
static bool s_showBadges = true;

class TaskbarAppButton : public QPushButton
{
public:
    explicit TaskbarAppButton(const QString &appId, const QIcon &icon, const QString &tooltip, QWidget *parent = nullptr)
        : QPushButton(parent)
        , m_appId(appId)
        , m_label(tooltip)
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

        m_dragRaiseTimer = new QTimer(this);
        m_dragRaiseTimer->setSingleShot(true);
        m_dragRaiseTimer->setInterval(500);
        connect(m_dragRaiseTimer, &QTimer::timeout, this, [this] {
            if (onDragHoverRaise) onDragHoverRaise();
        });
        applyStyle();
    }

    QString appId() const { return m_appId; }

    void setProgress(int pct, Taskbar::ProgressState state = Taskbar::ProgressState::Normal)
    {
        m_progress = qBound(0, pct, 100);
        m_progressState = state;
        update();
    }

    void setBadge(int count, const QColor &color = QColor("#dc2626"))
    {
        m_badgeCount = qMax(0, count);
        m_badgeColor = color;
        update();
    }

    void setLabelMode(bool showLabel, const QString &title = QString())
    {
        m_showLabel = showLabel;
        if (!title.isEmpty()) m_label = title;
        if (m_showLabel) {
            setFixedSize(156, 38);
            const QString elided = QFontMetrics(font()).elidedText(m_label, Qt::ElideRight, 108);
            setText("  " + elided);
        } else {
            setFixedSize(42, 42);
            setText(QString());
        }
        applyStyle();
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
    std::function<void()> onDragHoverRaise;
    std::function<void(const QString &)> onReorderedFrom;
    std::function<void(bool)> onNewInstance; // bool asAdmin

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::MiddleButton) {
            if (onNewInstance) onNewInstance(false);
            e->accept();
            return;
        }
        if (e->button() == Qt::LeftButton) {
            const auto mods = e->modifiers();
            if ((mods & Qt::ControlModifier) && (mods & Qt::ShiftModifier)) {
                if (onNewInstance) onNewInstance(true);
                e->accept();
                return;
            }
            if (mods & Qt::ShiftModifier) {
                if (onNewInstance) onNewInstance(false);
                e->accept();
                return;
            }
            m_dragStartPos = e->pos();
        }
        QPushButton::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if ((e->buttons() & Qt::LeftButton) && !m_appId.isEmpty() &&
            (e->pos() - m_dragStartPos).manhattanLength() >= 10) {
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData;
            mime->setData("application/x-arento-tb-reorder", m_appId.toUtf8());
            drag->setMimeData(mime);
            drag->setPixmap(grab());
            drag->exec(Qt::MoveAction);
            return;
        }
        QPushButton::mouseMoveEvent(e);
    }

    void dragEnterEvent(QDragEnterEvent *e) override
    {
        if (!e->mimeData()) return;
        if (e->mimeData()->hasFormat("application/x-arento-tb-reorder")) {
            e->acceptProposedAction();
            return;
        }
        if (e->mimeData()->hasUrls()) {
            m_dragRaiseTimer->start(); // Bring window to foreground after 500ms hover
            e->acceptProposedAction();
        }
    }

    void dragLeaveEvent(QDragLeaveEvent *e) override
    {
        m_dragRaiseTimer->stop();
        QPushButton::dragLeaveEvent(e);
    }

    void dropEvent(QDropEvent *e) override
    {
        m_dragRaiseTimer->stop();
        if (!e->mimeData()) return;
        if (e->mimeData()->hasFormat("application/x-arento-tb-reorder") && onReorderedFrom) {
            const QString fromId = QString::fromUtf8(e->mimeData()->data("application/x-arento-tb-reorder"));
            if (!fromId.isEmpty() && fromId != m_appId)
                onReorderedFrom(fromId);
            e->acceptProposedAction();
            return;
        }
        if (e->mimeData()->hasUrls() && onFileDropped) {
            const auto urls = e->mimeData()->urls();
            if (!urls.isEmpty()) {
                const QString p = urls.first().toLocalFile();
                if (!p.isEmpty()) onFileDropped(p);
            }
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

        if (hasFocus()) { // Win+T
            p.setPen(QPen(palette().color(QPalette::WindowText), 2));
            p.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 5, 5);
            p.setPen(Qt::NoPen);
        }

        // 1. Colored 3-state progress bar (Green = Normal, Yellow = Paused, Red = Error)
        if (m_progress > 0 && m_progress < 100) {
            QColor fillCol(22, 163, 74, 52), barCol("#16a34a");
            if (m_progressState == Taskbar::ProgressState::Paused) {
                fillCol = QColor(234, 179, 8, 56);
                barCol = QColor("#eab308");
            } else if (m_progressState == Taskbar::ProgressState::Error) {
                fillCol = QColor(220, 38, 38, 60);
                barCol = QColor("#dc2626");
            }
            p.setBrush(fillCol);
            p.drawRoundedRect(QRectF(2, 2, (width() - 4) * (m_progress / 100.0), height() - 4), 5, 5);
            p.setBrush(barCol);
            p.drawRoundedRect(QRectF(4, height() - 4, (width() - 8) * (m_progress / 100.0), 3), 1.5, 1.5);
        } else if (m_attention) {
            p.setBrush(QColor(245, 158, 11, 56));
            p.drawRoundedRect(QRectF(2, 2, width() - 4, height() - 4), 6, 6);
            p.setBrush(QColor("#ea580c"));
            p.drawRoundedRect(QRectF((width() - 18.0) / 2.0, height() - 4.0, 18.0, 3.0), 1.5, 1.5);
        } else if (m_open) {
            const qreal pillW = m_active ? 16.0 : 6.0;
            const qreal pillH = 3.0;
            const qreal x = (width() - pillW) / 2.0;
            const qreal y = height() - 4.0;
            p.setBrush(m_active ? (m_dark ? QColor("#60cdff") : QColor("#0067c0")) : QColor("#71717a"));
            p.drawRoundedRect(QRectF(x, y, pillW, pillH), 1.5, 1.5);
        }

        // 2. Unread notification counter badge (red/blue pill with exact digit)
        if (m_badgeCount > 0 && s_showBadges) {
            const QString txt = m_badgeCount > 99 ? QStringLiteral("99+") : QString::number(m_badgeCount);
            const int bw = txt.size() >= 3 ? 22 : (txt.size() == 2 ? 18 : 15);
            const QRect br(width() - bw - 2, 2, bw, 15);
            p.setBrush(m_badgeColor);
            p.setPen(QPen(m_dark ? QColor("#18181b") : QColor("#ffffff"), 1));
            p.drawRoundedRect(br, 7.5, 7.5);
            p.setPen(Qt::white);
            QFont bf = font();
            bf.setPixelSize(9);
            bf.setBold(true);
            p.setFont(bf);
            p.drawText(br, Qt::AlignCenter, txt);
        }
    }

private:
    void applyStyle()
    {
        const QString align = m_showLabel ? "text-align: left; padding: 0 10px; font-size: 12px;" : "";
        const QString fg = m_dark ? "color: #f3f3f3;" : "color: #1a1a1a;";
        if (m_dark) {
            setStyleSheet(m_active
                ? QString("QPushButton { %1 %2 background: rgba(255, 255, 255, 28); border: 1px solid rgba(255, 255, 255, 36); border-radius: 6px; }"
                          "QPushButton:hover { background: rgba(255, 255, 255, 40); }").arg(fg, align)
                : QString("QPushButton { %1 %2 background: transparent; border: none; border-radius: 6px; }"
                          "QPushButton:hover { background: rgba(255, 255, 255, 20); }").arg(fg, align));
        } else {
            setStyleSheet(m_active
                ? QString("QPushButton { %1 %2 background: rgba(255, 255, 255, 210); border: 1px solid rgba(0, 0, 0, 16); border-radius: 6px; }"
                          "QPushButton:hover { background: rgba(255, 255, 255, 240); }").arg(fg, align)
                : QString("QPushButton { %1 %2 background: transparent; border: none; border-radius: 6px; }"
                          "QPushButton:hover { background: rgba(0, 0, 0, 14); }").arg(fg, align));
        }
    }

    QString m_appId;
    QString m_label;
    bool m_showLabel = false;
    bool m_open = false;
    bool m_active = false;
    bool m_dark = false;
    bool m_attention = false;
    int m_progress = 0;
    Taskbar::ProgressState m_progressState = Taskbar::ProgressState::Normal;
    int m_badgeCount = 0;
    QColor m_badgeColor = QColor("#dc2626");
    QPoint m_dragStartPos;
    QTimer *m_dragRaiseTimer = nullptr;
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
    , m_langBtn(new QPushButton(m_trayBox))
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
    m_weatherText = new QLabel(QStringLiteral("Widgets"), m_widgetsBtn); // the weather follows once it is known
    m_weatherText->setAttribute(Qt::WA_TransparentForMouseEvents);
    wl->addWidget(wIcon);
    wl->addWidget(m_weatherText);

    // 2. Center: Start, Search Pill, Task View, Pinned Apps
    m_start->setObjectName("iconBtn");
    m_start->setIcon(WinIcons::startLogo(26));
    m_start->setIconSize(QSize(26, 26));
    m_start->setFixedSize(42, 42);
    m_start->setToolTip("Start");
    m_start->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_start, &QWidget::customContextMenuRequested, this, [this] { emit startContextMenuRequested(); });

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

    m_pinnedOrder = pinnedApps();
    for (const QString &id : std::as_const(m_pinnedOrder))
        m_centerLayout->addWidget(createPinnedButton(id));

    // Overflow (...) button shown automatically when open apps exceed taskbar width
    m_overflowBtn = new QPushButton("\u2026", m_centerBox);
    m_overflowBtn->setObjectName("iconBtn");
    m_overflowBtn->setFixedSize(36, 38);
    m_overflowBtn->setToolTip("Meer open apps (Taakbalk-overloop)");
    m_overflowBtn->setFocusPolicy(Qt::NoFocus);
    m_overflowBtn->hide();
    connect(m_overflowBtn, &QPushButton::clicked, this, &Taskbar::showOverflowMenu);
    m_centerLayout->addWidget(m_overflowBtn);

    // 3. Far Right: Chevron (accepts dropped tray icons), NLD/BEP, Unified Quick Settings pill (scroll wheel = volume!), Clock+Bell, Show Desktop
    m_chevronBtn->setObjectName("iconBtn");
    m_chevronBtn->setIcon(WinIcons::chevronUp(14));
    m_chevronBtn->setIconSize(QSize(14, 14));
    m_chevronBtn->setFixedSize(28, 38);
    m_chevronBtn->setToolTip("Verborgen pictogrammen weergeven (sleep pictogram hierheen om te verbergen)");
    m_chevronBtn->setFocusPolicy(Qt::NoFocus);
    m_chevronBtn->setAcceptDrops(true);
    m_chevronBtn->installEventFilter(this);

    m_langBtn->setObjectName("langBtn");
    m_langBtn->setFixedSize(36, 38);
    m_langBtn->setToolTip("Toetsenbordindeling");
    m_langBtn->setFocusPolicy(Qt::NoFocus);

    // Unified Quick Settings pill (Wi-Fi + Volume + Battery) — mouse wheel directly adjusts volume!
    m_qsPill->setObjectName("winPill");
    m_qsPill->setFocusPolicy(Qt::NoFocus);
    m_qsPill->setFixedSize(84, 38);
    m_qsPill->installEventFilter(this);
    auto *qsl = new QHBoxLayout(m_qsPill);
    qsl->setContentsMargins(8, 0, 8, 0);
    qsl->setSpacing(8);
    m_netIcon = new QLabel(m_qsPill);
    m_volIcon = new QLabel(m_qsPill);
    m_batIcon = new QLabel(m_qsPill);
    m_netIcon->setObjectName("trayNetIcon"); // Instellingen > Taakbalk > systeemvakpictogrammen
    m_volIcon->setObjectName("trayVolIcon");
    for (auto *lbl : {m_netIcon, m_volIcon, m_batIcon}) {
        lbl->setAttribute(Qt::WA_TransparentForMouseEvents);
        lbl->setStyleSheet("background: transparent;");
        qsl->addWidget(lbl);
    }

    m_batPercent = new QLabel(m_qsPill);
    m_batPercent->setObjectName("batteryPercent");
    m_batPercent->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_batPercent->setStyleSheet("background: transparent; font-size: 12px;");
    m_batPercent->hide();
    qsl->addWidget(m_batPercent);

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

    // 1-click Microphone Mute button during video calls (Teams / Zoom / Discord)
    m_micMuteBtn = new QPushButton("\xF0\x9F\x8E\xA4", m_trayBox);
    m_micMuteBtn->setFixedSize(28, 28);
    m_micMuteBtn->setFocusPolicy(Qt::NoFocus);
    m_micMuteBtn->setToolTip("Microfoon dempen / dempen opheffen (1 klik tijdens gesprek)");
    m_micMuteBtn->setStyleSheet("QPushButton { background: rgba(249,115,22,40); color: #f97316; border: 1px solid #f97316; border-radius: 6px; font-size: 12px; }");
    connect(m_micMuteBtn, &QPushButton::clicked, this, &Taskbar::toggleMicMute);
    m_micMuteBtn->hide();

    // Clickable Privacy indicator buttons (Orange = Mic, Green = Camera, Blue = Location)
    m_micDot = new QPushButton(m_trayBox);
    m_micDot->setFixedSize(12, 12);
    m_micDot->setFocusPolicy(Qt::NoFocus);
    m_micDot->setCursor(Qt::PointingHandCursor);
    m_micDot->setToolTip("Privacy: Microfoon actief — klik voor app-info & toegang intrekken");
    m_micDot->setStyleSheet("QPushButton { background: #f97316; border: none; border-radius: 6px; }");
    connect(m_micDot, &QPushButton::clicked, this, [this] {
        showPrivacyFlyout("Microfoon", m_activeMicApp.isEmpty() ? "Actieve audio-app" : m_activeMicApp, m_micDot);
    });
    m_micDot->hide();

    m_camDot = new QPushButton(m_trayBox);
    m_camDot->setFixedSize(12, 12);
    m_camDot->setFocusPolicy(Qt::NoFocus);
    m_camDot->setCursor(Qt::PointingHandCursor);
    m_camDot->setToolTip("Privacy: Camera actief — klik voor app-info & toegang intrekken");
    m_camDot->setStyleSheet("QPushButton { background: #22c55e; border: none; border-radius: 6px; }");
    connect(m_camDot, &QPushButton::clicked, this, [this] {
        showPrivacyFlyout("Camera", m_activeCamApp.isEmpty() ? "Actieve video-app" : m_activeCamApp, m_camDot);
    });
    m_camDot->hide();

    m_locDot = new QPushButton(m_trayBox);
    m_locDot->setFixedSize(12, 12);
    m_locDot->setFocusPolicy(Qt::NoFocus);
    m_locDot->setCursor(Qt::PointingHandCursor);
    m_locDot->setToolTip("Privacy: Locatie actief — klik voor app-info & toegang intrekken");
    m_locDot->setStyleSheet("QPushButton { background: #3b82f6; border: none; border-radius: 6px; }");
    connect(m_locDot, &QPushButton::clicked, this, [this] {
        showPrivacyFlyout("Locatie", m_activeLocApp.isEmpty() ? "Kaarten / Locatieservice" : m_activeLocApp, m_locDot);
    });
    m_locDot->hide();

    m_sniBox = new QWidget(m_trayBox);
    auto *sniLayout = new QHBoxLayout(m_sniBox);
    sniLayout->setContentsMargins(0, 0, 0, 0);
    sniLayout->setSpacing(2);

    trayLayout->addWidget(m_sniBox);
    trayLayout->addWidget(m_micMuteBtn);
    trayLayout->addWidget(m_micDot);
    trayLayout->addWidget(m_camDot);
    trayLayout->addWidget(m_locDot);
    trayLayout->addWidget(m_chevronBtn);

    auto *privTimer = new QTimer(this);
    connect(privTimer, &QTimer::timeout, this, [this] {
        // Non-blocking async mic & camera probe with exact app-name extraction
        AsyncProc::run("pactl", {"list", "source-outputs"}, this, [this](int code, const QString &out, const QString &) {
            const bool mic = (code == 0 && out.contains("Source Output #"));
            QString appName;
            if (mic) {
                static const QRegularExpression re("application\\.name\\s*=\\s*\"([^\"]+)\"");
                const auto m = re.match(out);
                if (m.hasMatch()) appName = m.captured(1);
            }
            static bool micBefore = false; // one log for the taskbars of all screens
            if (mic && !micBefore)
                PowerSecurity::PrivacyAuditLog::record(appName, "microphone");
            micBefore = mic;
            setMicCallActive(mic, appName);
        });
        const auto devs = QDir("/dev").entryList({"video*"}, QDir::System);
        if (!devs.isEmpty()) {
            QStringList args;
            for (const QString &d : devs) args << ("/dev/" + d);
            AsyncProc::run("fuser", args, this, [this](int code, const QString &pids, const QString &) {
                const bool cam = (code == 0);
                QString app;
                if (cam) {
                    QFile comm("/proc/" + pids.simplified().section(' ', 0, 0) + "/comm");
                    app = comm.open(QIODevice::ReadOnly) ? QString::fromUtf8(comm.readAll()).trimmed() : QStringLiteral("Onbekende app");
                }
                static bool camBefore = false;
                if (cam && !camBefore)
                    PowerSecurity::PrivacyAuditLog::record(app, "camera");
                camBefore = cam;
                m_activeCamApp = app;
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
    m_combineMode = tbCfg.value("taskbar/combineMode", 0).toInt();
    if (!tbCfg.value("tray/showNetwork", true).toBool()) m_netIcon->hide();
    if (!tbCfg.value("tray/showVolume", true).toBool()) m_volIcon->hide();
    m_overflowSniServices = tbCfg.value("tray/overflowServices").toStringList();
    if (m_compact) setFixedHeight(40);
    if (m_combineMode != 0) setCombineMode(m_combineMode);
    applyBehaviourSettings();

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

QStringList Taskbar::pinnedApps()
{
    const QSettings cfg("Arento", "ArentoOS");
    const QStringList apps = cfg.contains("taskbar/pinnedApps")
        ? cfg.value("taskbar/pinnedApps").toStringList()
        : QStringList{"explorer", "browser", "store", "terminal", "settings"};
    // The order the user dragged the pinned apps into; a new pin comes last
    QStringList out;
    for (const QString &id : cfg.value("taskbar/pinnedOrder").toStringList() + apps) {
        if (apps.contains(id) && !out.contains(id))
            out << id;
    }
    return out;
}

void Taskbar::setAppPinned(const QString &appId, bool pinned)
{
    if (appId.isEmpty() || pinnedApps().contains(appId) == pinned)
        return;
    QStringList apps = pinnedApps();
    if (pinned)
        apps << appId;
    else
        apps.removeAll(appId);
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("taskbar/pinnedApps", apps);
    cfg.setValue("taskbar/pinnedOrder", apps);
    reloadPinnedApps();
    emit pinnedAppsChanged();
}

void Taskbar::reloadPinnedApps()
{
    const QStringList wanted = pinnedApps();
    const QStringList shown = m_pinnedButtons.keys();
    for (const QString &id : shown) {
        if (wanted.contains(id))
            continue;
        TaskbarAppButton *btn = m_pinnedButtons.take(id);
        m_overflowedButtons.removeAll(btn);
        m_centerLayout->removeWidget(btn);
        btn->hide();
        btn->deleteLater();
    }
    m_pinnedOrder = wanted;
    const int base = m_centerLayout->indexOf(m_taskView) + 1;
    for (int i = 0; i < m_pinnedOrder.size(); ++i) {
        const QString &id = m_pinnedOrder.at(i);
        // The pinned button takes over from the button of the running app
        if (TaskbarAppButton *running = m_internalAppButtons.take(id)) {
            m_internalAppOrder.removeAll(id);
            m_overflowedButtons.removeAll(running);
            m_centerLayout->removeWidget(running);
            running->hide();
            running->deleteLater();
        }
        TaskbarAppButton *btn = m_pinnedButtons.value(id, nullptr);
        if (!btn) {
            btn = createPinnedButton(id);
            btn->setDark(m_dark);
            btn->setLabelMode(m_showLabels, btn->toolTip());
        } else {
            m_centerLayout->removeWidget(btn);
        }
        m_centerLayout->insertWidget(base + i, btn);
    }
    // An app that is still open keeps a button of its own
    for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
        if (!m_pinnedButtons.contains(it.value()))
            ensureInternalAppButton(it.value(), m_windowTitles.value(it.key()));
    }
    setExternalWindows(m_allExternalWindows, m_activeExternalXid);
}

QString Taskbar::pinIdForWindow(const ExternalWindow &window) const
{
    if (!window.mappedAppId.isEmpty() && !AppIndex::isInstalledAppId(window.mappedAppId))
        return window.mappedAppId;
    for (const QString &id : m_pinnedOrder) {
        if (AppIndex::isInstalledAppId(id) && AppIndex::matchesWmClass(m_pinnedEntries.value(id), window.wmClass))
            return id;
    }
    return QString();
}

void Taskbar::execAppMenu(QMenu &menu, const QPoint &globalPos, const QString &appId, bool endsWithClose)
{
    QAction *pin = nullptr;
    const bool pinned = m_pinnedButtons.contains(appId);
    if (!appId.isEmpty()) {
        pin = new QAction(pinned ? QStringLiteral("Losmaken van taakbalk") : QStringLiteral("Aan taakbalk vastmaken"), &menu);
        // "Venster sluiten" stays the last item, like in Windows
        menu.insertAction(endsWithClose ? menu.actions().value(menu.actions().size() - 1) : nullptr, pin);
    }
    // Afterwards, not from the menu: this removes the button that is showing it
    if (menu.exec(globalPos) == pin && pin)
        QTimer::singleShot(0, this, [this, appId, pinned] { setAppPinned(appId, !pinned); });
}

TaskbarAppButton *Taskbar::createPinnedButton(const QString &appId)
{
    const QString tip = AppIndex::nameForPinId(appId);
    if (AppIndex::isInstalledAppId(appId))
        m_pinnedEntries.insert(appId, AppIndex::appForPinId(appId));
    auto *btn = new TaskbarAppButton(appId, AppIndex::iconForPinId(appId, 28), tip, m_centerBox);
    connect(btn, &QPushButton::clicked, this, [this, appId] {
        QList<unsigned long> mapped;
        for (const auto &ew : m_externalWindows) {
            if (ew.mappedAppId == appId)
                mapped << ew.xid;
        }
        if (!mapped.isEmpty()) {
            // Several windows of one app: clicking the active one moves on to the next (Windows-like)
            const int activeIdx = mapped.indexOf(m_activeExternalXid);
            if (activeIdx >= 0 && mapped.size() > 1)
                emit externalWindowClicked(mapped.at((activeIdx + 1) % mapped.size()));
            else
                emit externalWindowClicked(activeIdx >= 0 ? mapped.at(activeIdx) : mapped.first());
            return;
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
            ContextMenu::addItem(&m, "home", "Thuis", [this] { emit jumpActionRequested("explorer", "home"); });
            ContextMenu::addItem(&m, "download", "Downloads", [this] { emit jumpActionRequested("explorer", "downloads"); });
            ContextMenu::addItem(&m, "document", "Documenten", [this] { emit jumpActionRequested("explorer", "documents"); });
            ContextMenu::addItem(&m, "desktop", "Bureaublad", [this] { emit jumpActionRequested("explorer", "desktop"); });
            ContextMenu::addItem(&m, "pc", "Deze pc", [this] { emit jumpActionRequested("explorer", "thispc"); });
            m.addSeparator();
        } else if (appId == "browser") {
            ContextMenu::addItem(&m, "new_tab", "Nieuw venster", [this] { emit jumpActionRequested("browser", "new"); });
            ContextMenu::addItem(&m, "eye", "Nieuw InPrivate-venster", [this] { emit jumpActionRequested("browser", "private"); });
            m.addSeparator();
        } else if (appId == "settings") {
            ContextMenu::addItem(&m, "display", "Beeldscherm", [this] { emit jumpActionRequested("settings", "display"); });
            ContextMenu::addItem(&m, "sound", "Geluid", [this] { emit jumpActionRequested("settings", "sound"); });
            ContextMenu::addItem(&m, "network", "Netwerk en internet", [this] { emit jumpActionRequested("settings", "network"); });
            m.addSeparator();
        } else if (appId == "store") {
            m.addAction("Arento Store openen", this, [this] { emit pinnedAppClicked("store"); });
            m.addSeparator();
        } else {
            // External .desktop Jump Lists ([Desktop Action ...])
            const auto matched = AppIndex::isInstalledAppId(appId)
                ? QList<DesktopAppEntry>{m_pinnedEntries.value(appId)} : AppIndex::searchApps(tip, 1);
            if (!matched.isEmpty()) {
                const auto jActs = AppIndex::desktopActionsForFile(matched.first().desktopFile);
                for (const auto &ja : jActs) {
                    // Same Terminal= and Path= handling as the app itself
                    DesktopAppEntry action = matched.first();
                    action.execCmd = ja.execCmd;
                    m.addAction(ja.name, this, [action] { AppIndex::launchApp(action); });
                }
                if (!jActs.isEmpty()) m.addSeparator();
            }
        }
        // Windows 11: the app itself (with its icon), then window actions
        m.addAction(btn->icon(), tip, this, [this, appId] { emit pinnedAppClicked(appId); });
        int openId = -1;
        for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
            if (it.value() == appId) { openId = it.key(); break; }
        }
        if (openId != -1) {
            m.addSeparator();
            ContextMenu::addItem(&m, "close", "Venster sluiten", [this, openId] { emit closeWindowRequested(openId); });
        }
        execAppMenu(m, btn->mapToGlobal(pos), appId, openId != -1);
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
    btn->onDragHoverRaise = [this, appId] {
        emit dragHoverRaiseRequested(appId);
    };
    btn->onReorderedFrom = [this, appId](const QString &fromId) {
        reorderPinnedApp(fromId, appId);
    };
    btn->onNewInstance = [this, appId](bool asAdmin) {
        emit launchNewInstanceRequested(appId, asAdmin);
    };
    return btn;
}

void Taskbar::updateBatteryTooltip()
{
    QString batInfo;
    QString percent; // stays empty without a battery
    m_batLevel = -1;
    QDir psDir("/sys/class/power_supply");
    for (const QString &entry : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (entry.startsWith("BAT")) {
            QFile capF(psDir.filePath(entry + "/capacity"));
            QFile stF(psDir.filePath(entry + "/status"));
            if (capF.open(QIODevice::ReadOnly)) {
                const QString cap = QString::fromUtf8(capF.readAll()).trimmed();
                percent = cap + "%";
                m_batLevel = cap.toInt();
                QString st;
                if (stF.open(QIODevice::ReadOnly))
                    st = QString::fromUtf8(stF.readAll()).trimmed();
                m_batCharging = st == QLatin1String("Charging");
                static const QHash<QString, QString> states = {
                    {"Charging", "wordt opgeladen"}, {"Discharging", "op batterij"}, {"Full", "volledig opgeladen"},
                    {"Not charging", "aangesloten, laadt niet op"}};
                batInfo = QString("\nBatterij: %1%").arg(cap) + (states.contains(st) ? QString(" (%1)").arg(states.value(st)) : QString());
                break;
            }
        }
    }
    if (!QSettings("Arento", "ArentoOS").value("taskbar/batteryPercent", false).toBool())
        percent.clear();
    m_batPercent->setText(percent);
    m_batPercent->setVisible(!percent.isEmpty());
    m_batIcon->setVisible(m_batLevel >= 0); // a desktop computer has no battery
    refreshBatteryIcon();
    m_qsPill->setFixedWidth((m_batLevel >= 0 ? 84 : 60) + (percent.isEmpty() ? 0 : m_batPercent->sizeHint().width() + 8));
    layoutItems();
    m_qsPill->setToolTip((m_batLevel >= 0 ? QStringLiteral("Netwerk, geluid en batterij") : QStringLiteral("Netwerk en geluid")) + batInfo);
}

void Taskbar::refreshBatteryIcon()
{
    if (m_batLevel >= 0)
        m_batIcon->setPixmap(WinIcons::batteryLevel(36, m_dark ? QColor("#e4e4e7") : QColor("#1a1a1a"), m_batLevel, m_batCharging)
                                 .pixmap(18, 18));
}

void Taskbar::fetchLiveWeather()
{
    // AsyncProc: curl is not a child of the taskbar, so destroying the taskbar while it runs
    // cannot call back into the already-deleted weather label
    // Same location setting as the weather widget, not a fixed city
    const QSettings cfg("Arento", "ArentoOS");
    const double lat = cfg.value("weather/latitude", 51.05).toDouble();
    const double lon = cfg.value("weather/longitude", 3.72).toDouble();
    AsyncProc::run("curl", {"-s", "--max-time", "4",
                            QString("https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2&current_weather=true")
                                .arg(lat, 0, 'f', 2).arg(lon, 0, 'f', 2)},
                   this, [this](int code, const QString &out, const QString &) {
        if (code == 0 && m_weatherText) {
            const auto doc = QJsonDocument::fromJson(out.toUtf8());
            const auto cur = doc.object().value("current_weather").toObject();
            if (cur.contains("temperature")) {
                const int temp = qRound(cur.value("temperature").toDouble());
                const QString desc = wmoCodeToDutch(cur.value("weathercode").toInt());
                m_weatherText->setText(QString("<b>%1°C</b><br><span style='color:%3;font-size:10px;'>%2</span>")
                                           .arg(temp).arg(desc, QLatin1String(m_dark ? "#a9a9b1" : "#71717a")));
            }
        }
    });
}

void Taskbar::addWindow(int id, const QString &appId, const QString &title)
{
    m_windowAppId.insert(id, appId);
    m_windowTitles.insert(id, title);
    if (!m_pinnedButtons.contains(appId))
        ensureInternalAppButton(appId, title);
    refreshAppIndicators();
}

void Taskbar::removeWindow(int id)
{
    const QString appId = m_windowAppId.take(id);
    m_windowRects.remove(id);
    m_windowTitles.remove(id);
    if (m_activeId == id)
        m_activeId = -1;
    if (!appId.isEmpty() && !m_windowAppId.values().contains(appId)) {
        if (auto *btn = m_internalAppButtons.take(appId)) {
            m_internalAppOrder.removeAll(appId);
            m_overflowedButtons.removeAll(btn);
            m_centerLayout->removeWidget(btn);
            btn->hide();
            btn->deleteLater();
            layoutItems();
        }
    }
    refreshAppIndicators();
}

int Taskbar::pickWindowForApp(const QString &appId) const
{
    int pick = -1;
    for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
        if (it.value() != appId)
            continue;
        if (it.key() == m_activeId)
            return it.key();
        pick = it.key(); // most recently opened (highest id)
    }
    return pick;
}

void Taskbar::ensureInternalAppButton(const QString &appId, const QString &title)
{
    if (appId.isEmpty() || m_internalAppButtons.contains(appId))
        return;
    auto *btn = new TaskbarAppButton(appId, iconForInternalApp(appId, title), title, m_centerBox);
    btn->setDark(m_dark);
    btn->setLabelMode(m_showLabels, title);
    connect(btn, &QPushButton::clicked, this, [this, appId] {
        const int wid = pickWindowForApp(appId);
        if (wid != -1)
            emit windowClicked(wid);
    });
    connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, appId](const QPoint &pos) {
        QMenu m(this);
        QList<int> ids;
        for (auto it = m_windowAppId.cbegin(); it != m_windowAppId.cend(); ++it) {
            if (it.value() == appId) ids << it.key();
        }
        for (int wid : ids)
            m.addAction(btn->icon(), m_windowTitles.value(wid, btn->toolTip()), this, [this, wid] { emit windowClicked(wid); });
        m.addSeparator();
        ContextMenu::addItem(&m, "close", ids.size() > 1 ? QStringLiteral("Alle vensters sluiten") : QStringLiteral("Venster sluiten"),
                             [this, ids] {
                                 for (int wid : ids) emit closeWindowRequested(wid);
                             });
        execAppMenu(m, btn->mapToGlobal(pos), appId, true);
    });
    btn->onEnter = [this, btn, appId] {
        emit appHovered(appId, btn->mapToGlobal(QPoint(btn->width() / 2, 0)));
    };
    btn->onLeave = [this] { emit appHoverLeft(); };
    m_internalAppButtons.insert(appId, btn);
    m_internalAppOrder << appId;
    const int ovIdx = m_overflowBtn ? m_centerLayout->indexOf(m_overflowBtn) : -1;
    // Built-in app buttons sit right after the pinned apps, before external app buttons
    int insertAt = ovIdx;
    for (auto *ext : m_dynamicExtButtons) {
        const int idx = m_centerLayout->indexOf(ext);
        if (idx >= 0 && (insertAt < 0 || idx < insertAt)) insertAt = idx;
    }
    if (insertAt >= 0) m_centerLayout->insertWidget(insertAt, btn);
    else m_centerLayout->addWidget(btn);
    layoutItems();
}

bool Taskbar::hasButtonForApp(const QString &appId) const
{
    return m_pinnedButtons.contains(appId) || m_internalAppButtons.contains(appId);
}

void Taskbar::setActiveWindow(int id)
{
    m_activeId = id;
    refreshAppIndicators();
}

void Taskbar::updateWindowTitle(int id, const QString &title)
{
    if (!m_windowAppId.contains(id))
        return;
    m_windowTitles.insert(id, title);
    if (auto *btn = m_internalAppButtons.value(m_windowAppId.value(id), nullptr)) {
        btn->setToolTip(title);
        if (m_showLabels)
            btn->setLabelMode(true, title);
    }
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
    QRect nativeScreenRect;
    for (QScreen *scr : QGuiApplication::screens()) {
        if (scr && scr->geometry() == screenRect) {
            const qreal dpr = qMax<qreal>(1.0, scr->devicePixelRatio());
            nativeScreenRect = QRect(screenRect.topLeft(),
                                     QSize(qRound(screenRect.width() * dpr),
                                           qRound(screenRect.height() * dpr)));
            break;
        }
    }
    QList<ExternalWindow> filtered;
    for (const auto &ew : all) {
        if (nativeScreenRect.isValid() && ew.nativeGeometry.isValid()) {
            if (nativeScreenRect.contains(ew.nativeGeometry.center())
                || nativeScreenRect.intersects(ew.nativeGeometry))
                filtered << ew;
            continue;
        }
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
    // Only reachable with Win+B and Win+T
    setStyleSheet(styleSheet() + QString("QPushButton#winPill:focus, QPushButton#iconBtn:focus, QPushButton#langBtn:focus { border: 2px solid %1; }")
                                     .arg(dark ? "#ffffff" : "#1a1a1a"));
    const QColor ink = dark ? QColor("#e4e4e7") : QColor("#1a1a1a");
    m_search->setIcon(WinIcons::search(16, ink));
    m_taskView->setIcon(WinIcons::taskView(22, ink));
    m_chevronBtn->setIcon(WinIcons::chevronUp(14, ink));
    if (m_netIcon) m_netIcon->setPixmap(WinIcons::network(16, ink).pixmap(16, 16));
    if (m_volIcon) m_volIcon->setPixmap(WinIcons::volume(16, ink).pixmap(16, 16));
    if (m_batIcon) refreshBatteryIcon();
    if (m_bellIcon) m_bellIcon->setPixmap(WinIcons::bell(16, ink).pixmap(16, 16));
    for (auto *b : m_pinnedButtons) b->setDark(dark);
    for (auto *b : m_dynamicExtButtons) b->setDark(dark);
    for (auto *b : m_internalAppButtons) b->setDark(dark);
}

QIcon taskbarIconForWindow(const QString &mappedAppId, const QString &wmClass, const QString &title)
{
    return mappedAppId.isEmpty() ? resolveExternalAppIcon(wmClass) : iconForInternalApp(mappedAppId, title);
}

QList<QList<unsigned long>> Taskbar::groupWindows(const QList<ExternalWindow> &windows, bool combine)
{
    QList<QList<unsigned long>> groups;
    QHash<QString, int> groupOf;
    for (const ExternalWindow &w : windows) {
        const QString key = !w.mappedAppId.isEmpty() ? w.mappedAppId : w.wmClass.toLower();
        const int existing = combine && !key.isEmpty() ? groupOf.value(key, -1) : -1;
        if (existing >= 0) {
            groups[existing] << w.xid;
        } else {
            groupOf.insert(key, int(groups.size()));
            groups << QList<unsigned long>{w.xid};
        }
    }
    return groups;
}

TaskbarAppButton *Taskbar::createWindowButton(const ExternalWindow &ew)
{
    const unsigned long key = ew.xid;
    const QString extId = QString("ext:%1").arg(key);
    const QIcon icon = ew.mappedAppId.isEmpty() ? resolveExternalAppIcon(ew.wmClass)
                                                : iconForInternalApp(ew.mappedAppId, ew.title);
    auto *btn = new TaskbarAppButton(extId, icon, ew.title, m_centerBox);
    btn->setDark(m_dark);
    btn->setLabelMode(m_showLabels, ew.title);
    connect(btn, &QPushButton::clicked, this, [this, key] {
        const QList<unsigned long> group = m_extGroups.value(key, {key});
        const int active = int(group.indexOf(m_activeExternalXid));
        // Several windows: a click on the active one moves on to the next
        emit externalWindowClicked(group.at(active < 0 ? 0 : (active + 1) % group.size()));
    });
    connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, key](const QPoint &pos) {
        QMenu m(this);
        const QList<unsigned long> group = m_extGroups.value(key, {key});
        QString appId;
        for (const auto &w : std::as_const(m_externalWindows)) {
            if (!group.contains(w.xid))
                continue;
            m.addAction(btn->icon(), QString(w.title).replace('&', "&&"), this,
                        [this, xid = w.xid] { emit externalWindowClicked(xid); });
            if (appId.isEmpty())
                appId = w.mappedAppId.isEmpty() ? AppIndex::pinIdForApp(AppIndex::appForWmClass(w.wmClass)) : w.mappedAppId;
        }
        m.addSeparator();
        if (QSettings("Arento", "ArentoOS").value("taskbar/endTask", false).toBool())
            ContextMenu::addItem(&m, "close", "Taak beëindigen", [this, key] { emit endExternalTaskRequested(key); });
        ContextMenu::addItem(&m, "close", group.size() > 1 ? QStringLiteral("Alle vensters sluiten") : QStringLiteral("Venster sluiten"),
                             [this, group] {
                                 for (unsigned long xid : group) emit closeExternalWindowRequested(xid);
                             });
        execAppMenu(m, btn->mapToGlobal(pos), appId, true);
    });
    btn->onEnter = [this, btn, extId] { emit appHovered(extId, btn->mapToGlobal(QPoint(btn->width() / 2, 0))); };
    btn->onLeave = [this] { emit appHoverLeft(); };
    const int ovIdx = m_overflowBtn ? m_centerLayout->indexOf(m_overflowBtn) : -1;
    if (ovIdx >= 0)
        m_centerLayout->insertWidget(ovIdx, btn);
    else
        m_centerLayout->addWidget(btn);
    return btn;
}

void Taskbar::updateLabels()
{
    bool show = m_combineMode == 1;
    if (m_combineMode == 2) {
        int buttons = int(m_pinnedButtons.size() + m_internalAppButtons.size());
        for (const auto &ew : std::as_const(m_externalWindows)) {
            if (ew.mappedAppId.isEmpty() || !m_pinnedButtons.contains(ew.mappedAppId))
                ++buttons;
        }
        // Start, search, the widgets and the tray take the rest
        show = labelsFit(buttons, width() - m_trayBox->sizeHint().width() - 520);
    }
    if (show == m_showLabels)
        return;
    m_showLabels = show;
    for (auto *b : std::as_const(m_pinnedButtons)) b->setLabelMode(show, b->toolTip());
    for (auto *b : std::as_const(m_dynamicExtButtons)) b->setLabelMode(show, b->toolTip());
    for (auto *b : std::as_const(m_internalAppButtons)) b->setLabelMode(show, b->toolTip());
}

void Taskbar::setExternalWindows(const QList<ExternalWindow> &windows, unsigned long activeXid)
{
    m_allExternalWindows = windows;
    // An installed app that is pinned: its windows belong to the pinned button
    for (ExternalWindow &ew : m_allExternalWindows)
        ew.mappedAppId = pinIdForWindow(ew);
    m_externalWindows = filterWindowsForScreen(
        m_allExternalWindows, m_screenRect, m_multiMonitorMode == MultiMonitorMode::OnlyThisScreen);
    // _NET_ACTIVE_WINDOW may point at the shell's own Desktop window (built-in app focused):
    // only treat it as an external activation when it is a tracked client window.
    bool activeIsClient = false;
    for (const auto &ew : windows) {
        if (ew.xid == activeXid) { activeIsClient = true; break; }
    }
    m_activeExternalXid = activeIsClient ? activeXid : 0;

    updateLabels();
    // Windows of a pinned app light up that pinned button; every other window
    // (also a built-in app in its own process that is not pinned) gets a button here.
    QList<ExternalWindow> unmapped;
    QHash<unsigned long, ExternalWindow> byXid;
    for (const auto &ew : m_externalWindows) {
        if (!ew.mappedAppId.isEmpty() && m_pinnedButtons.contains(ew.mappedAppId))
            continue;
        unmapped << ew;
        byXid.insert(ew.xid, ew);
    }
    const auto groups = groupWindows(unmapped, !m_showLabels);
    m_extGroups.clear();
    for (const auto &group : groups)
        m_extGroups.insert(group.first(), group);

    for (auto it = m_dynamicExtButtons.begin(); it != m_dynamicExtButtons.end(); ) {
        if (!m_extGroups.contains(it.key())) {
            m_centerLayout->removeWidget(it.value());
            it.value()->hide();
            it.value()->deleteLater();
            it = m_dynamicExtButtons.erase(it);
        } else {
            ++it;
        }
    }
    for (const auto &group : groups) {
        const unsigned long key = group.first();
        const ExternalWindow ew = byXid.value(key);
        const bool attention = std::any_of(group.cbegin(), group.cend(),
                                           [&byXid](unsigned long x) { return byXid.value(x).demandsAttention; });
        const QString title = group.size() > 1 ? QString("%1 (%2 vensters)").arg(ew.title).arg(group.size()) : ew.title;
        TaskbarAppButton *btn = m_dynamicExtButtons.value(key, nullptr);
        if (!btn) {
            btn = createWindowButton(ew);
            m_dynamicExtButtons.insert(key, btn);
        }
        btn->setToolTip(title);
        btn->setAccessibleName(title);
        btn->setAttention(attention);
        if (m_showLabels)
            btn->setLabelMode(true, ew.title);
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

    for (auto it = m_internalAppButtons.cbegin(); it != m_internalAppButtons.cend(); ++it) {
        bool onScreen = false;
        for (auto wit = m_windowAppId.cbegin(); wit != m_windowAppId.cend(); ++wit) {
            if (wit.value() == it.key() && internalWindowOnScreen(wit.key())) { onScreen = true; break; }
        }
        it.value()->setAppState(onScreen, m_activeId != -1 && activeInternalApp == it.key() && m_activeExternalXid == 0);
    }

    for (auto it = m_dynamicExtButtons.cbegin(); it != m_dynamicExtButtons.cend(); ++it) {
        const QList<unsigned long> group = m_extGroups.value(it.key(), {it.key()});
        bool isActive = group.contains(m_activeExternalXid);
        for (const auto &ew : m_externalWindows) {
            if (ew.xid == m_activeExternalXid && ew.minimized)
                isActive = false;
        }
        it.value()->setAppState(true, isActive);
    }
}

bool Taskbar::appRowClearOfTray() const
{
    return m_centerBox->geometry().right() < m_trayBox->geometry().left();
}

void Taskbar::layoutItems()
{
    updateLabels();
    m_trayBox->adjustSize();
    const int tw = m_trayBox->sizeHint().width();
    m_trayBox->setGeometry(width() - tw, 0, tw, height());

    // Compute available width for center app icons and move excess apps into overflow (...) menu
    const int leftReserved = (m_widgetsBtn && m_widgetsBtn->isVisible()) ? (m_widgetsBtn->width() + 24) : 16;
    const int maxCenterW = qMax(200, width() - tw - leftReserved - 16);
    m_overflowedButtons.clear();
    if (m_overflowBtn) m_overflowBtn->hide();
    // Full search pill by default; collapsed to an icon below only when even an empty row does not fit.
    m_search->setText(QStringLiteral("  Zoeken"));
    m_search->setFixedSize(210, 32);

    int usedW = m_start->width() + 8;
    if (m_search->isVisible()) usedW += m_search->width() + 6;
    if (m_taskView->isVisible()) usedW += m_taskView->width() + 6;

    QList<TaskbarAppButton *> allAppBtns;
    for (const QString &id : m_pinnedOrder) {
        if (auto *b = m_pinnedButtons.value(id, nullptr)) allAppBtns << b;
    }
    for (const QString &id : m_internalAppOrder) {
        if (auto *b = m_internalAppButtons.value(id, nullptr)) allAppBtns << b;
    }
    for (auto *b : m_dynamicExtButtons) allAppBtns << b;

    for (auto *b : allAppBtns) {
        const int bw = b->width() + 5;
        if (usedW + bw + 40 > maxCenterW && width() > 300) {
            b->hide();
            m_overflowedButtons << b;
        } else {
            b->show();
            usedW += bw;
        }
    }
    if (m_overflowBtn)
        m_overflowBtn->setVisible(!m_overflowedButtons.isEmpty());

    m_centerBox->adjustSize();
    // The estimate above ignores layout spacing and margins: measure the real row and move
    // more buttons into the overflow until the row (with its ... button) fits beside the tray.
    const int rowLimit = m_centered
        ? width() - tw - 8 - leftReserved
        : width() - tw - ((m_widgetsBtn && m_widgetsBtn->isVisible()) ? m_widgetsBtn->width() : 0) - 26;
    for (int i = allAppBtns.size() - 1; i >= 0 && m_centerBox->sizeHint().width() > rowLimit; --i) {
        TaskbarAppButton *b = allAppBtns.at(i);
        if (m_overflowedButtons.contains(b))
            continue;
        b->hide();
        m_overflowedButtons.prepend(b);
        if (m_overflowBtn) m_overflowBtn->show();
        m_centerBox->adjustSize();
    }
    if (m_centerBox->sizeHint().width() > rowLimit && m_search->isVisible()) {
        // Like Windows 11 on narrow taskbars: the search box becomes a search button.
        m_search->setText(QString());
        m_search->setFixedSize(40, 32);
        m_search->setToolTip(QStringLiteral("Zoeken"));
        m_centerBox->adjustSize();
        // The search button freed room: bring overflowed apps back while they fit.
        while (!m_overflowedButtons.isEmpty()) {
            TaskbarAppButton *b = m_overflowedButtons.first();
            b->show();
            if (m_overflowedButtons.size() == 1 && m_overflowBtn) m_overflowBtn->hide();
            m_centerBox->adjustSize();
            if (m_centerBox->sizeHint().width() > rowLimit) {
                b->hide();
                if (m_overflowBtn) m_overflowBtn->show();
                m_centerBox->adjustSize();
                break;
            }
            m_overflowedButtons.removeFirst();
        }
    }
    const int cw = m_centerBox->sizeHint().width();
    const int ch = m_centerBox->sizeHint().height();

    if (m_centered) {
        m_widgetsBtn->setGeometry(10, (height() - m_widgetsBtn->height()) / 2, m_widgetsBtn->width(), m_widgetsBtn->height());
        // Centred like Windows 11, but never under the tray: a long row of app buttons
        // shifts left instead of hiding the overflow (...) button behind the clock.
        int cx = qMax(leftReserved, (width() - cw) / 2);
        const int maxRight = width() - tw - 8;
        if (cx + cw > maxRight)
            cx = qMax(leftReserved, maxRight - cw);
        m_centerBox->setGeometry(cx, (height() - ch) / 2, cw, ch);
    } else {
        m_centerBox->setGeometry(10, (height() - ch) / 2, cw, ch);
        m_widgetsBtn->setGeometry(width() - tw - m_widgetsBtn->width() - 8, (height() - m_widgetsBtn->height()) / 2,
                                  m_widgetsBtn->width(), m_widgetsBtn->height());
    }
}

bool Taskbar::event(QEvent *event)
{
    if (event->type() == QEvent::WindowDeactivate && !m_keyRow.isEmpty() && window() == this) {
        // Done with the keys: a click on the taskbar must not take the keyboard from a window
        if (QWidget *focused = focusWidget())
            focused->clearFocus();
        if (QWindow *handle = windowHandle())
            handle->setFlag(Qt::WindowDoesNotAcceptFocus, true);
    }
    return QWidget::event(event);
}

bool Taskbar::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::KeyPress && watched->property("keyRow").toBool()) {
        auto *button = static_cast<QPushButton *>(watched);
        const int at = int(m_keyRow.indexOf(button));
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (at >= 0 && (key == Qt::Key_Left || key == Qt::Key_Right)) {
            const int next = int((at + (key == Qt::Key_Right ? 1 : m_keyRow.size() - 1)) % m_keyRow.size());
            if (m_keyRow.at(next))
                m_keyRow.at(next)->setFocus(Qt::TabFocusReason);
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            button->clearFocus();
            button->click();
            return true;
        }
        if (key == Qt::Key_Escape) {
            button->clearFocus();
            emit keyboardLeft();
            return true;
        }
    }
    // Mouse wheel on Quick Settings / Volume pill directly adjusts system volume (+/-5%)
    if (watched == m_qsPill && event->type() == QEvent::Wheel) {
        auto *we = static_cast<QWheelEvent *>(event);
        const int delta = (we->angleDelta().y() >= 0) ? 5 : -5;
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", delta > 0 ? "+5%" : "-5%"});
        emit volumeWheelDelta(delta);
        return true;
    }
    // Start dragging a tray icon (towards the ^ chevron)
    const QString dragService = watched->property("sniService").toString();
    if (!dragService.isEmpty()) {
        auto *btn = static_cast<QPushButton *>(watched);
        if (event->type() == QEvent::MouseButtonPress) {
            auto *me = static_cast<QMouseEvent *>(event);
            if (me->button() == Qt::LeftButton)
                btn->setProperty("dragStart", me->position().toPoint());
        } else if (event->type() == QEvent::MouseMove) {
            auto *me = static_cast<QMouseEvent *>(event);
            const QPoint start = btn->property("dragStart").toPoint();
            if ((me->buttons() & Qt::LeftButton)
                && (me->position().toPoint() - start).manhattanLength() >= QApplication::startDragDistance()) {
                btn->setDown(false); // the drag is not a click
                auto *drag = new QDrag(btn);
                auto *mime = new QMimeData;
                mime->setData("application/x-arento-sni-service", dragService.toUtf8());
                drag->setMimeData(mime);
                drag->setPixmap(btn->icon().pixmap(16, 16));
                drag->exec(Qt::MoveAction);
                return true;
            }
        }
    }
    // Drag-and-drop SNI tray icons onto the overflow chevron (^) to hide them persistently
    if (watched == m_chevronBtn) {
        if (event->type() == QEvent::DragEnter) {
            auto *de = static_cast<QDragEnterEvent *>(event);
            if (de->mimeData() && de->mimeData()->hasFormat("application/x-arento-sni-service")) {
                de->acceptProposedAction();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto *de = static_cast<QDropEvent *>(event);
            if (de->mimeData() && de->mimeData()->hasFormat("application/x-arento-sni-service")) {
                const QString svc = QString::fromUtf8(de->mimeData()->data("application/x-arento-sni-service"));
                setTrayItemOverflow(svc, true);
                de->acceptProposedAction();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void Taskbar::showOverflowMenu()
{
    if (m_overflowedButtons.isEmpty() || !m_overflowBtn)
        return;
    QMenu menu(this);
    for (auto *b : m_overflowedButtons) {
        menu.addAction(b->icon(), b->toolTip(), b, &QPushButton::click);
    }
    menu.exec(m_overflowBtn->mapToGlobal(QPoint(0, -menu.sizeHint().height() - 6)));
}

void Taskbar::showPrivacyFlyout(const QString &resource, const QString &appName, QWidget *anchor)
{
    QMenu menu(this);
    auto *hdr = menu.addAction(QString("%1 in gebruik door: %2").arg(resource, appName));
    hdr->setEnabled(false);
    menu.addSeparator();
    menu.addAction(QString("Toegang intrekken voor %1").arg(appName), this, [this, resource, appName] {
        if (resource == "Microfoon") {
            QProcess::startDetached("pactl", {"set-source-mute", "@DEFAULT_SOURCE@", "1"});
            m_micMuted = true;
        }
        emit privacyRevoked(resource, appName);
    });
    if (anchor)
        menu.exec(anchor->mapToGlobal(QPoint(0, -menu.sizeHint().height() - 6)));
}

void Taskbar::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    layoutItems();
}

QColor Taskbar::surfaceColor(bool dark)
{
    // Windows 11 taskbar: neutral Mica-like grey, no blue wallpaper cast
    return dark ? QColor(0x1c, 0x1c, 0x1c) : QColor(0xee, 0xee, 0xee);
}

void Taskbar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), surfaceColor(m_dark));
    // 1 px top hairline (rgba(0,0,0,0.08) light, a faint light line in dark mode)
    p.fillRect(QRect(0, 0, width(), 1), m_dark ? QColor(255, 255, 255, 20) : QColor(0, 0, 0, 20));
}

void Taskbar::setNotificationCount(int count)
{
    if (!m_notifBadge) return;
    if (count > 0) {
        m_notifBadge->setText(count > 9 ? "9+" : QString::number(count));
        m_notifBadge->show();
    } else {
        m_notifBadge->hide();
    }
    updateClock();
}

void Taskbar::setExternalTrayItems(const QList<SniTrayItem> &items)
{
    m_allSniItems = items;
    rebuildSniTray();
}

void Taskbar::setTrayItemOverflow(const QString &service, bool inOverflow)
{
    if (service.isEmpty()) return;
    if (inOverflow && !m_overflowSniServices.contains(service))
        m_overflowSniServices << service;
    else if (!inOverflow)
        m_overflowSniServices.removeAll(service);
    QSettings("Arento", "ArentoOS").setValue("tray/overflowServices", m_overflowSniServices);
    rebuildSniTray();
}

bool Taskbar::isTrayItemOverflow(const QString &service) const
{
    return m_overflowSniServices.contains(service);
}

void Taskbar::applyBehaviourSettings()
{
    QSettings c("Arento", "ArentoOS");
    s_showBadges = c.value("taskbar/showBadges", true).toBool();
    const bool corner = c.value("taskbar/showDesktopCorner", true).toBool();
    m_showDesktopBtn->setEnabled(corner);
    m_showDesktopBtn->setToolTip(corner ? QStringLiteral("Bureaublad weergeven") : QString());
    updateBatteryTooltip();
    update();
    for (QWidget *w : findChildren<QWidget *>())
        w->update();
}

QList<SniTrayItem> Taskbar::overflowTrayItems() const
{
    QList<SniTrayItem> out;
    for (const SniTrayItem &item : m_allSniItems) {
        if (m_overflowSniServices.contains(item.service))
            out << item;
    }
    return out;
}

void Taskbar::rebuildSniTray()
{
    if (!m_sniBox) return;
    auto *hl = qobject_cast<QHBoxLayout *>(m_sniBox->layout());
    if (!hl) return;
    while (QLayoutItem *it = hl->takeAt(0)) {
        if (QWidget *w = it->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }
    for (const SniTrayItem &item : m_allSniItems) {
        if (m_overflowSniServices.contains(item.service))
            continue;
        auto *btn = new QPushButton(m_sniBox);
        btn->setObjectName("iconBtn");
        btn->setFixedSize(28, 32);
        btn->setFocusPolicy(Qt::NoFocus);
        btn->setToolTip(item.title + "\n(Sleep naar ^ of rechtermuisklik om te verbergen)");
        QIcon ic = !item.iconName.isEmpty() ? QIcon::fromTheme(item.iconName) : QIcon();
        if (ic.isNull()) ic = WinIcons::fluentGlyph("app", 16);
        btn->setIcon(ic);
        btn->setIconSize(QSize(16, 16));
        btn->setContextMenuPolicy(Qt::CustomContextMenu);
        const QString svc = item.service;
        const QString path = item.objectPath;
        // Dragging the icon onto the ^ chevron hides it (see eventFilter)
        btn->setProperty("sniService", svc);
        btn->installEventFilter(this);
        connect(btn, &QPushButton::clicked, this, [this, btn, svc, path] {
            const QPoint gp = btn->mapToGlobal(btn->rect().center());
            emit sniItemActivated(svc, path, gp.x(), gp.y());
        });
        connect(btn, &QWidget::customContextMenuRequested, this, [this, btn, svc, path](const QPoint &p) {
            QMenu m(this);
            m.addAction("Naar verborgen pictogrammen (^) verplaatsen", this, [this, svc] {
                setTrayItemOverflow(svc, true);
            });
            m.addAction("App-contextmenu openen", this, [this, btn, svc, path, p] {
                const QPoint gp = btn->mapToGlobal(p);
                emit sniItemContextMenu(svc, path, gp.x(), gp.y());
            });
            m.exec(btn->mapToGlobal(p));
        });
        hl->addWidget(btn);
    }
    layoutItems();
}

void Taskbar::setAppProgress(const QString &appId, int percent, ProgressState state)
{
    if (auto *btn = m_pinnedButtons.value(appId, nullptr))
        btn->setProgress(percent, state);
}

void Taskbar::setAppBadgeCount(const QString &appId, int count, const QColor &badgeColor)
{
    if (auto *btn = m_pinnedButtons.value(appId, nullptr))
        btn->setBadge(count, badgeColor);
}

void Taskbar::setCombineMode(int mode)
{
    m_combineMode = qBound(0, mode, 2);
    updateLabels();
    setExternalWindows(m_allExternalWindows, m_activeExternalXid); // the groups depend on the mode
    layoutItems();
}

bool Taskbar::reorderPinnedApp(const QString &fromAppId, const QString &toAppId)
{
    const int fromIdx = m_pinnedOrder.indexOf(fromAppId);
    const int toIdx = m_pinnedOrder.indexOf(toAppId);
    if (fromIdx < 0 || toIdx < 0 || fromIdx == toIdx)
        return false;

    m_pinnedOrder.move(fromIdx, toIdx);
    QSettings("Arento", "ArentoOS").setValue("taskbar/pinnedOrder", m_pinnedOrder);

    // Reorder widgets inside m_centerLayout right after m_taskView with smooth slide animation
    const int baseIdx = m_centerLayout->indexOf(m_taskView) + 1;
    for (int i = 0; i < m_pinnedOrder.size(); ++i) {
        if (auto *b = m_pinnedButtons.value(m_pinnedOrder[i], nullptr)) {
            const QPoint oldPos = b->pos();
            m_centerLayout->removeWidget(b);
            m_centerLayout->insertWidget(baseIdx + i, b);
            b->move(oldPos);
        }
    }
    layoutItems();
    if (auto *moved = m_pinnedButtons.value(fromAppId, nullptr)) {
        auto *anim = new QPropertyAnimation(moved, "pos", moved);
        anim->setDuration(140);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(moved->pos() + QPoint(fromIdx < toIdx ? -18 : 18, 0));
        anim->setEndValue(moved->pos());
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
    return true;
}

void Taskbar::setMicCallActive(bool active, const QString &appName)
{
    m_activeMicApp = appName;
    if (m_micDot) m_micDot->setVisible(active);
    if (m_micMuteBtn) m_micMuteBtn->setVisible(active);
    layoutItems();
}

void Taskbar::toggleMicMute()
{
    m_micMuted = !m_micMuted;
    QProcess::startDetached("pactl", {"set-source-mute", "@DEFAULT_SOURCE@", m_micMuted ? "1" : "0"});
    if (m_micMuteBtn) {
        m_micMuteBtn->setText(m_micMuted ? "\xF0\x9F\x94\x87" : "\xF0\x9F\x8E\xA4");
        m_micMuteBtn->setStyleSheet(m_micMuted
            ? "QPushButton { background: rgba(220,38,38,55); color: #dc2626; border: 1px solid #dc2626; border-radius: 6px; font-size: 12px; }"
            : "QPushButton { background: rgba(249,115,22,40); color: #f97316; border: 1px solid #f97316; border-radius: 6px; font-size: 12px; }");
    }
}

QRect Taskbar::iconRectForApp(const QString &appId) const
{
    auto *btn = m_pinnedButtons.value(appId, nullptr);
    if (!btn) btn = m_internalAppButtons.value(appId, nullptr);
    if (btn && btn->isVisible()) {
        const QPoint topLeft = parentWidget()
                                   ? btn->mapTo(parentWidget(), QPoint(0, 0))
                                   : btn->mapToGlobal(QPoint(0, 0));
        return QRect(topLeft, btn->size());
    }
    if (!parentWidget())
        return QRect(mapToGlobal(QPoint(width() / 2 - 20, 4)), QSize(40, 40));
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
    // Windows 11 shows exactly these two; Arento's quick toggles follow below a separator
    ContextMenu::addItem(&menu, "task_manager", "Taakbeheer", [this] { emit taskManagerRequested(); }, "Ctrl+Shift+Esc");
    ContextMenu::addItem(&menu, "settings", "Taakbalkinstellingen", [this] { emit taskbarSettingsRequested(); });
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
    else if (lc.contains("explorer") || lc.contains("files")) appId = "explorer";
    if (appId.isEmpty()) return;

    if (props.contains("progress-visible")) {
        const bool visible = props.value("progress-visible", false).toBool();
        const double prog = props.value("progress", 0.0).toDouble();
        setAppProgress(appId, visible ? qRound(prog * 100.0) : 0);
    }
    if (props.contains("count-visible")) {
        const bool cVis = props.value("count-visible", false).toBool();
        const int cnt = props.value("count", 0).toInt();
        setAppBadgeCount(appId, cVis ? cnt : 0);
    }
}

QString Taskbar::clockText(const QDateTime &now, bool showSeconds, bool showDate)
{
    // Time + date in the user's locale (nl_NL/nl_BE short date: 7-12-2026, like Windows)
    const QLocale loc; // default locale == system locale (LANG) unless overridden
    QString datePart = loc.toString(now.date(), QLocale::ShortFormat);
    // Windows shows the day without leading zero in the taskbar (7-12-2026, not 07-12-2026)
    if (datePart.startsWith(QLatin1Char('0')) && datePart.size() > 1 && !datePart.at(1).isLetter())
        datePart.remove(0, 1);
    const QString timePart = now.time().toString(showSeconds ? QStringLiteral("HH:mm:ss") : QStringLiteral("HH:mm"));
    return showDate ? timePart + QLatin1Char('\n') + datePart : timePart;
}

void Taskbar::updateClock()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QSettings cfg("Arento", "ArentoOS");
    m_clockLabel->setText(clockText(now, m_showSeconds, cfg.value("taskbar/clockDate", true).toBool()));
    if (m_secondaryMonitor)
        m_clockPill->setVisible(cfg.value("taskbar/clockOnAllMonitors", true).toBool());
    QStringList tip{UiTranslate::locale().toString(now, "dddd d MMMM yyyy")};
    tip += SettingsExtra::extraClockLines(now, cfg.value("time/extraClocks").toStringList());
    m_clockPill->setToolTip(tip.join('\n'));
    // The pill follows the text (seconds, long date formats) instead of a fixed width
    const QFontMetrics fm(m_clockLabel->font());
    int textW = 0;
    for (const QString &line : m_clockLabel->text().split('\n'))
        textW = qMax(textW, fm.horizontalAdvance(line));
    int w = 8 + textW + 8 + 8 + 20; // margins, spacing, bell
    if (m_notifBadge && !m_notifBadge->isHidden())
        w += 8 + 18;
    const int least = !m_clockLabel->text().contains('\n') ? 0 : m_notifBadge && !m_notifBadge->isHidden() ? 130 : 110;
    m_clockPill->setFixedSize(qMax(w, least), 38);
    layoutItems();
}

QRect Taskbar::startButtonGlobalRect() const
{
    return QRect(m_start->mapToGlobal(QPoint(0, 0)), m_start->size());
}

static QList<TaskbarAppButton *> orderedAppButtons(QWidget *box)
{
    QList<TaskbarAppButton *> btns;
    // TaskbarAppButton has no Q_OBJECT, so findChildren<TaskbarAppButton *> is not allowed (Qt >= 6.x)
    for (auto *pb : box->findChildren<QPushButton *>(Qt::FindDirectChildrenOnly)) {
        if (auto *b = dynamic_cast<TaskbarAppButton *>(pb); b && b->isVisible())
            btns << b;
    }
    std::sort(btns.begin(), btns.end(), [](QWidget *a, QWidget *b) { return a->x() < b->x(); });
    return btns;
}

int Taskbar::appButtonCount() const
{
    return orderedAppButtons(m_centerBox).size();
}

void Taskbar::focusRow(const QList<QPushButton *> &row, int index)
{
    if (row.isEmpty())
        return;
    m_keyRow.clear();
    for (QPushButton *b : row) {
        b->removeEventFilter(this); // never twice
        b->installEventFilter(this);
        b->setProperty("keyRow", true);
        m_keyRow << b;
    }
    // As a window of its own the taskbar never takes the keyboard, except for these keys
    if (QWindow *handle = window() == this ? windowHandle() : nullptr)
        handle->setFlag(Qt::WindowDoesNotAcceptFocus, false);
    window()->activateWindow();
    // The desktop hands the focus to its icons when it becomes active: only then it is our turn
    QTimer::singleShot(80, row.at(index), [button = row.at(index)] { button->setFocus(Qt::TabFocusReason); });
}

void Taskbar::focusTray()
{
    QList<QPushButton *> row;
    for (QPushButton *b : {m_chevronBtn, m_langBtn, m_qsPill, m_clockPill}) {
        if (b && b->isVisible())
            row << b;
    }
    focusRow(row, 0);
}

void Taskbar::focusNextApp()
{
    QList<QPushButton *> row;
    for (auto *b : orderedAppButtons(m_centerBox))
        row << b;
    if (!row.isEmpty())
        focusRow(row, int((row.indexOf(qobject_cast<QPushButton *>(focusWidget())) + 1) % row.size()));
}

bool Taskbar::activateAppButton(int index)
{
    const auto btns = orderedAppButtons(m_centerBox);
    if (index < 0 || index >= btns.size())
        return false;
    btns.at(index)->click();
    return true;
}
