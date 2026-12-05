#include "taskbar.h"
#include "icons.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QDateTime>
#include <QPainter>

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
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover, true);
        setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; }"
                      "QPushButton:hover { background: rgba(0, 0, 0, 14); }");
    }

    void setAppState(bool open, bool active)
    {
        if (m_open == open && m_active == active)
            return;
        m_open = open;
        m_active = active;
        setStyleSheet(active
            ? "QPushButton { background: rgba(255, 255, 255, 210); border: 1px solid rgba(0, 0, 0, 16); border-radius: 6px; }"
              "QPushButton:hover { background: rgba(255, 255, 255, 240); }"
            : "QPushButton { background: transparent; border: none; border-radius: 6px; }"
              "QPushButton:hover { background: rgba(0, 0, 0, 14); }");
        update();
    }

protected:
    void paintEvent(QPaintEvent *e) override
    {
        QPushButton::paintEvent(e);
        if (!m_open)
            return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        const qreal pillW = m_active ? 16.0 : 6.0;
        const qreal pillH = 3.0;
        const qreal x = (width() - pillW) / 2.0;
        const qreal y = height() - 4.0;
        p.setBrush(m_active ? QColor("#0067c0") : QColor("#71717a"));
        p.drawRoundedRect(QRectF(x, y, pillW, pillH), 1.5, 1.5);
    }

private:
    bool m_open = false;
    bool m_active = false;
};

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
    setStyleSheet(
        "Taskbar { background-color: rgba(243, 243, 243, 244); border-top: 1px solid rgba(0, 0, 0, 22); }"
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

    // 1. Far Left: Weather / Widgets pill (just like Windows 11)
    m_widgetsBtn->setObjectName("winPill");
    m_widgetsBtn->setFocusPolicy(Qt::NoFocus);
    m_widgetsBtn->setFixedSize(136, 40);
    m_widgetsBtn->setToolTip("Widgets");
    auto *wl = new QHBoxLayout(m_widgetsBtn);
    wl->setContentsMargins(8, 2, 10, 2);
    wl->setSpacing(8);
    auto *wIcon = new QLabel(m_widgetsBtn);
    wIcon->setPixmap(WinIcons::weather(26).pixmap(26, 26));
    wIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *wText = new QLabel("<b>6°C</b><br><span style='color:#52525b;font-size:10px;'>Bewolkt</span>", m_widgetsBtn);
    wText->setStyleSheet("color: #1a1a1a; font-size: 12px; background: transparent;");
    wText->setAttribute(Qt::WA_TransparentForMouseEvents);
    wl->addWidget(wIcon);
    wl->addWidget(wText);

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
        {"terminal", "Terminal",     WinIcons::terminal(28)},
        {"settings", "Instellingen", WinIcons::settings(28)},
    };
    for (const auto &p : pinned) {
        auto *btn = new TaskbarAppButton(p.icon, p.tip, m_centerBox);
        const QString appId = p.id;
        connect(btn, &QPushButton::clicked, this, [this, appId] {
            // 1. Check external X11 windows mapped to this pinned app (e.g. Firefox, Terminal)
            for (const auto &ew : m_externalWindows) {
                if (ew.mappedAppId == appId) {
                    emit externalWindowClicked(ew.xid);
                    return;
                }
            }
            // 2. Check internal WinWindow instances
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
        m_pinnedButtons.insert(appId, btn);
        m_centerLayout->addWidget(btn);
    }

    // 3. Far Right: Chevron, NLD/VS, Unified Quick Settings pill, Unified Clock+Bell pill, Show Desktop sliver
    m_chevronBtn->setObjectName("iconBtn");
    m_chevronBtn->setIcon(WinIcons::chevronUp(14));
    m_chevronBtn->setIconSize(QSize(14, 14));
    m_chevronBtn->setFixedSize(28, 38);
    m_chevronBtn->setToolTip("Verborgen pictogrammen weergeven");
    m_chevronBtn->setFocusPolicy(Qt::NoFocus);

    m_langBtn->setObjectName("langBtn");
    m_langBtn->setFixedSize(36, 38);
    m_langBtn->setToolTip("Toetsenbordindeling: Nederlands (VS)");
    m_langBtn->setFocusPolicy(Qt::NoFocus);

    // Unified Quick Settings pill (Wi-Fi + Volume + Battery)
    m_qsPill->setObjectName("winPill");
    m_qsPill->setFocusPolicy(Qt::NoFocus);
    m_qsPill->setFixedSize(84, 38);
    m_qsPill->setToolTip("Netwerk, geluid en batterij (Snelle instellingen)");
    auto *qsl = new QHBoxLayout(m_qsPill);
    qsl->setContentsMargins(8, 0, 8, 0);
    qsl->setSpacing(8);
    for (const QIcon &ic : {WinIcons::network(16), WinIcons::volume(16), WinIcons::battery(18)}) {
        auto *lbl = new QLabel(m_qsPill);
        lbl->setPixmap(ic.pixmap(16, 16));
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
    m_clockLabel->setStyleSheet("color: #1a1a1a; font-size: 11px; background: transparent;");
    m_clockLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    auto *bellLbl = new QLabel(m_clockPill);
    bellLbl->setPixmap(WinIcons::bell(16).pixmap(16, 16));
    bellLbl->setStyleSheet("background: transparent;");
    bellLbl->setAttribute(Qt::WA_TransparentForMouseEvents);
    cl->addWidget(m_clockLabel);
    cl->addWidget(bellLbl);

    // Far-right Show Desktop sliver
    m_showDesktopBtn->setObjectName("showDesktop");
    m_showDesktopBtn->setFixedSize(10, 48);
    m_showDesktopBtn->setToolTip("Bureaublad weergeven");
    m_showDesktopBtn->setFocusPolicy(Qt::NoFocus);

    auto *trayLayout = new QHBoxLayout(m_trayBox);
    trayLayout->setContentsMargins(0, 0, 0, 0);
    trayLayout->setSpacing(2);
    trayLayout->addWidget(m_chevronBtn);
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

    connect(m_timer, &QTimer::timeout, this, &Taskbar::updateClock);
    m_timer->start(1000);
    updateClock();
}

void Taskbar::addWindow(int id, const QString &appId, const QString &)
{
    m_windowAppId.insert(id, appId);
    refreshAppIndicators();
}

void Taskbar::removeWindow(int id)
{
    m_windowAppId.remove(id);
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

void Taskbar::setLanguageLabel(const QString &label)
{
    m_langBtn->setText(label);
}

void Taskbar::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "Taskbar { background-color: rgba(28, 28, 32, 242); border-top: 1px solid rgba(255, 255, 255, 24); }"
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
    } else {
        setStyleSheet(
            "Taskbar { background-color: rgba(243, 243, 243, 244); border-top: 1px solid rgba(0, 0, 0, 22); }"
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
    }
    const QColor ink = dark ? QColor("#e4e4e7") : QColor("#1a1a1a");
    m_search->setIcon(WinIcons::search(16, ink));
    m_taskView->setIcon(WinIcons::taskView(22, ink));
    m_chevronBtn->setIcon(WinIcons::chevronUp(14, ink));
}

void Taskbar::setExternalWindows(const QList<ExternalWindow> &windows, unsigned long activeXid)
{
    m_externalWindows = windows;
    m_activeExternalXid = activeXid;

    // Sync dynamic buttons for unmapped external windows (e.g. Wine .exe apps, Steam, etc.)
    QList<unsigned long> aliveUnmapped;
    for (const auto &ew : m_externalWindows) {
        if (!ew.mappedAppId.isEmpty())
            continue;
        aliveUnmapped << ew.xid;
        if (!m_dynamicExtButtons.contains(ew.xid)) {
            auto *btn = new TaskbarAppButton(WinIcons::thisPc(26), ew.title, m_centerBox);
            const unsigned long xid = ew.xid;
            connect(btn, &QPushButton::clicked, this, [this, xid] { emit externalWindowClicked(xid); });
            m_dynamicExtButtons.insert(ew.xid, btn);
            m_centerLayout->addWidget(btn);
        } else {
            m_dynamicExtButtons[ew.xid]->setToolTip(ew.title);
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
    const QString activeInternalApp = m_windowAppId.value(m_activeId);
    for (auto it = m_pinnedButtons.cbegin(); it != m_pinnedButtons.cend(); ++it) {
        const QString &appId = it.key();
        bool isOpen = false;
        bool isActive = (m_activeId != -1 && activeInternalApp == appId && m_activeExternalXid == 0);
        for (const QString &openApp : m_windowAppId) {
            if (openApp == appId) { isOpen = true; break; }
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
    m_widgetsBtn->setGeometry(10, (height() - m_widgetsBtn->height()) / 2, m_widgetsBtn->width(), m_widgetsBtn->height());

    m_centerBox->adjustSize();
    const int cw = m_centerBox->sizeHint().width();
    const int ch = m_centerBox->sizeHint().height();
    m_centerBox->setGeometry((width() - cw) / 2, (height() - ch) / 2, cw, ch);

    m_trayBox->adjustSize();
    const int tw = m_trayBox->sizeHint().width();
    m_trayBox->setGeometry(width() - tw, 0, tw, height());
}

void Taskbar::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    layoutItems();
}

void Taskbar::updateClock()
{
    m_clockLabel->setText(QDateTime::currentDateTime().toString("HH:mm\nd/MM/yyyy"));
    layoutItems();
}
