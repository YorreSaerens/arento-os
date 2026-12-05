#include "popups.h"
#include "icons.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QStackedWidget>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QComboBox>
#include <QLineEdit>
#include <QCalendarWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QProcess>
#include <QTimer>
#include <QDate>
#include <QLocale>
#include <QStyle>
#include <QInputDialog>
#include <functional>

namespace {
QWidget *makeToggleRow(const QString &title, const QString &subtitle, bool initial, QWidget *parent)
{
    auto *row = new QWidget(parent);
    auto *hl = new QHBoxLayout(row);
    hl->setContentsMargins(4, 6, 4, 6);
    auto *vl = new QVBoxLayout;
    vl->setSpacing(2);
    auto *t = new QLabel(QString("<b>%1</b>").arg(title), row);
    t->setStyleSheet("color: #1a1a1a; font-size: 13px; background: transparent;");
    auto *s = new QLabel(subtitle, row);
    s->setStyleSheet("color: #52525b; font-size: 11px; background: transparent;");
    s->setWordWrap(true);
    vl->addWidget(t);
    vl->addWidget(s);
    auto *stateLbl = new QLabel(initial ? "Aan" : "Uit", row);
    stateLbl->setStyleSheet("color: #3f3f46; font-size: 12px; background: transparent;");
    auto *sw = new QPushButton(row);
    sw->setCheckable(true);
    sw->setChecked(initial);
    sw->setFixedSize(42, 22);
    sw->setFocusPolicy(Qt::NoFocus);
    auto applySw = [sw, stateLbl](bool on) {
        stateLbl->setText(on ? "Aan" : "Uit");
        sw->setStyleSheet(on
            ? "QPushButton { background: #0067c0; border: none; border-radius: 11px; }"
            : "QPushButton { background: #e4e4e7; border: 1px solid #8a8a93; border-radius: 11px; }");
    };
    applySw(initial);
    QObject::connect(sw, &QPushButton::toggled, row, applySw);
    hl->addLayout(vl, 1);
    hl->addWidget(stateLbl);
    hl->addSpacing(6);
    hl->addWidget(sw);
    return row;
}

QWidget *makeSubHeader(const QString &title, QStackedWidget *stack, QWidget *parent, QWidget *rightWidget = nullptr)
{
    auto *hdr = new QWidget(parent);
    auto *hl = new QHBoxLayout(hdr);
    hl->setContentsMargins(0, 0, 0, 8);
    auto *back = new QPushButton("\u2190", hdr);
    back->setFixedSize(32, 32);
    back->setFocusPolicy(Qt::NoFocus);
    back->setStyleSheet("QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; font-size: 16px; }"
                        "QPushButton:hover { background: rgba(0,0,0,12); }");
    QObject::connect(back, &QPushButton::clicked, stack, [stack] { stack->setCurrentIndex(0); });
    auto *lbl = new QLabel(QString("<b>%1</b>").arg(title), hdr);
    lbl->setStyleSheet("color: #1a1a1a; font-size: 15px; background: transparent;");
    hl->addWidget(back);
    hl->addSpacing(6);
    hl->addWidget(lbl);
    hl->addStretch();
    if (rightWidget)
        hl->addWidget(rightWidget);
    return hdr;
}
} // namespace

// ============================================================================
// 1. QuickSettingsPopup (Exact Windows 11 Light Mode + Page 1/2 + 5 subpages)
// ============================================================================
QuickSettingsPopup::QuickSettingsPopup(QWidget *parent)
    : QWidget(parent)
    , m_stack(new QStackedWidget(this))
    , m_gridPages(new QStackedWidget(this))
{
    setFixedSize(376, 356);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("qsRoot");
    setStyleSheet(
        "QWidget#qsRoot { background-color: rgba(238, 238, 241, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QWidget#qsFooter { background-color: #e3e3e7; border-top: 1px solid #d4d4d8; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
        "QPushButton#qsLink { color: #1a1a1a; background: transparent; border: none; font-size: 12px; padding: 6px 8px; border-radius: 6px; text-align: left; }"
        "QPushButton#qsLink:hover { background: rgba(0,0,0,10); }"
        "QPushButton#qsTile[active='true'] { background: #0067c0; color: white; border: none; border-radius: 6px; font-size: 13px; font-weight: bold; }"
        "QPushButton#qsTile[active='true']:hover { background: #1975c5; }"
        "QPushButton#qsTile[active='false'] { background: #fbfbfb; color: #1a1a1a; border: 1px solid #d8d8dc; border-radius: 6px; font-size: 13px; }"
        "QPushButton#qsTile[active='false']:hover { background: #f2f2f5; }"
        "QPushButton#qsArrow { background: #fbfbfb; color: #1a1a1a; border: 1px solid #d8d8dc; border-left: none; border-top-right-radius: 6px; border-bottom-right-radius: 6px; font-size: 13px; }"
        "QPushButton#qsArrow:hover { background: #efefef; }");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_stack->addWidget(buildMainPage());             // 0
    m_stack->addWidget(buildWifiSubpage());          // 1
    m_stack->addWidget(buildBluetoothSubpage());     // 2
    m_stack->addWidget(buildAccessibilitySubpage()); // 3
    m_stack->addWidget(buildPowerSubpage());         // 4
    m_stack->addWidget(buildSoundOutputSubpage());   // 5

    outer->addWidget(m_stack, 1);
}

void QuickSettingsPopup::resetToMain()
{
    m_stack->setCurrentIndex(0);
    m_gridPages->setCurrentIndex(0);
}

QWidget *QuickSettingsPopup::buildMainPage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QWidget(page);
    auto *bl = new QVBoxLayout(body);
    bl->setContentsMargins(16, 16, 10, 14);
    bl->setSpacing(14);

    auto makeSplitTile = [&](std::function<QIcon(int, const QColor &)> iconFn, const QString &caption, bool initialOn, int subPageIdx, QWidget *parent, std::function<void(bool)> onToggle = nullptr) {
        auto *wrap = new QWidget(parent);
        auto *vl = new QVBoxLayout(wrap);
        vl->setContentsMargins(0, 0, 0, 0);
        vl->setSpacing(5);

        auto *row = new QHBoxLayout;
        row->setSpacing(0);
        auto *mainBtn = new QPushButton(wrap);
        mainBtn->setObjectName("qsTile");
        mainBtn->setFixedHeight(46);
        mainBtn->setIconSize(QSize(20, 20));
        mainBtn->setFocusPolicy(Qt::NoFocus);
        mainBtn->setProperty("active", initialOn);
        mainBtn->setIcon(iconFn(20, initialOn ? QColor("#ffffff") : QColor("#1a1a1a")));
        connect(mainBtn, &QPushButton::clicked, wrap, [mainBtn, iconFn, onToggle] {
            const bool next = !mainBtn->property("active").toBool();
            mainBtn->setProperty("active", next);
            mainBtn->setIcon(iconFn(20, next ? QColor("#ffffff") : QColor("#1a1a1a")));
            mainBtn->style()->unpolish(mainBtn);
            mainBtn->style()->polish(mainBtn);
            if (onToggle)
                onToggle(next);
        });
        row->addWidget(mainBtn, 1);

        if (subPageIdx > 0) {
            auto *arr = new QPushButton("\u203A", wrap);
            arr->setObjectName("qsArrow");
            arr->setFixedSize(28, 46);
            arr->setFocusPolicy(Qt::NoFocus);
            connect(arr, &QPushButton::clicked, this, [this, subPageIdx] {
                if (subPageIdx == 1) refreshWifiList();
                if (subPageIdx == 2) refreshBluetoothList();
                m_stack->setCurrentIndex(subPageIdx);
            });
            row->addWidget(arr);
        }

        auto *lbl = new QLabel(caption, wrap);
        lbl->setAlignment(Qt::AlignCenter);
        lbl->setStyleSheet("color: #1a1a1a; font-size: 11px;");
        vl->addLayout(row);
        vl->addWidget(lbl);
        return wrap;
    };

    // Grid Page 1 with real hardware backends (nmcli, bluetoothctl, xrandr)
    auto *p1 = new QWidget(m_gridPages);
    auto *g1 = new QGridLayout(p1);
    g1->setContentsMargins(0, 0, 0, 0);
    g1->setHorizontalSpacing(10);
    g1->setVerticalSpacing(12);
    g1->addWidget(makeSplitTile(WinIcons::network, "Wi-Fi", true, 1, p1, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "wifi", on ? "on" : "off"});
    }), 0, 0);
    g1->addWidget(makeSplitTile(WinIcons::bluetooth, "Bluetooth", true, 2, p1, [](bool on) {
        QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"});
    }), 0, 1);
    g1->addWidget(makeSplitTile(WinIcons::airplane, "Vliegtuigstand", false, 0, p1, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "all", on ? "off" : "on"});
    }), 0, 2);
    g1->addWidget(makeSplitTile(WinIcons::nightLight, "Nachtlamp", false, 0, p1, [this](bool on) {
        setNightLight(on);
    }), 1, 0);
    g1->addWidget(makeSplitTile(WinIcons::hotspot, "Mobiele hotspot", false, 0, p1), 1, 1);
    g1->addWidget(makeSplitTile(WinIcons::accessibility, "Toegankelijkheid", false, 3, p1), 1, 2);

    // Grid Page 2 (exact Fluent icons matching screenshot 8)
    auto *p2 = new QWidget(m_gridPages);
    auto *g2 = new QGridLayout(p2);
    g2->setContentsMargins(0, 0, 0, 0);
    g2->setHorizontalSpacing(10);
    g2->setVerticalSpacing(12);
    g2->addWidget(makeSplitTile(WinIcons::captions,   "Liveondertitels", false, 0, p2), 0, 0);
    g2->addWidget(makeSplitTile(WinIcons::share,      "Delen",           false, 0, p2), 0, 1);
    g2->addWidget(makeSplitTile(WinIcons::castScreen, "Beeldscherm",     true,  0, p2), 0, 2);
    g2->addWidget(makeSplitTile(WinIcons::project,    "Projecteren",     false, 0, p2), 1, 0);
    g2->addWidget(makeSplitTile(WinIcons::battery,    "Energieverbruik", false, 4, p2), 1, 1);

    m_gridPages->addWidget(p1);
    m_gridPages->addWidget(p2);

    auto *gridRow = new QHBoxLayout;
    gridRow->setSpacing(6);
    gridRow->addWidget(m_gridPages, 1);

    auto *dots = new QVBoxLayout;
    dots->addStretch();
    m_dot1 = new QPushButton("\u2022", body);
    m_dot2 = new QPushButton("\u2022", body);
    auto *pageToggle = new QPushButton("\u25BE", body);
    for (auto *d : {m_dot1, m_dot2, pageToggle}) {
        d->setFixedSize(18, 18);
        d->setFocusPolicy(Qt::NoFocus);
        d->setStyleSheet("QPushButton { color: #71717a; background: transparent; border: none; font-size: 14px; }"
                         "QPushButton:hover { color: #1a1a1a; }");
    }
    connect(m_dot1, &QPushButton::clicked, this, [this] { m_gridPages->setCurrentIndex(0); });
    connect(m_dot2, &QPushButton::clicked, this, [this] { m_gridPages->setCurrentIndex(1); });
    connect(pageToggle, &QPushButton::clicked, this, [this] {
        m_gridPages->setCurrentIndex(1 - m_gridPages->currentIndex());
    });
    dots->addWidget(m_dot1);
    dots->addWidget(m_dot2);
    dots->addWidget(pageToggle);
    dots->addStretch();
    gridRow->addLayout(dots);
    bl->addLayout(gridRow);

    // Volume slider + Sound output mixer button (>) — exact match to desktop screenshot 2
    auto *volRow = new QHBoxLayout;
    auto *volIco = new QLabel(body);
    volIco->setPixmap(WinIcons::volume(18).pixmap(18, 18));
    auto *volSlider = new QSlider(Qt::Horizontal, body);
    volSlider->setRange(0, 100);
    volSlider->setValue(55);
    connect(volSlider, &QSlider::valueChanged, this, [](int v) {
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(v)});
    });
    auto *mixerBtn = new QPushButton(" \u203A", body);
    mixerBtn->setIcon(WinIcons::soundMixer(18));
    mixerBtn->setIconSize(QSize(18, 18));
    mixerBtn->setFixedSize(44, 28);
    mixerBtn->setFocusPolicy(Qt::NoFocus);
    mixerBtn->setToolTip("Geluidsuitvoer kiezen (Win+Ctrl+V)");
    mixerBtn->setStyleSheet("QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; font-size: 13px; }"
                            "QPushButton:hover { background: rgba(0,0,0,12); }");
    connect(mixerBtn, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(5); });
    volRow->addWidget(volIco);
    volRow->addWidget(volSlider, 1);
    volRow->addWidget(mixerBtn);
    bl->addLayout(volRow);

    // Footer bar (Settings gear on right — exact match to screenshot 2)
    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(46);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(16, 0, 12, 0);
    fl->addStretch();
    auto *gear = new QPushButton(footer);
    gear->setIcon(WinIcons::settings(18));
    gear->setIconSize(QSize(18, 18));
    gear->setFixedSize(34, 34);
    gear->setFocusPolicy(Qt::NoFocus);
    gear->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; }"
                        "QPushButton:hover { background: rgba(0,0,0,12); }");
    connect(gear, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(gear);

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

void QuickSettingsPopup::setNightLight(bool on)
{
    const QString gamma = on ? "1.0:0.85:0.65" : "1.0:1.0:1.0";
    QProcess::startDetached("/bin/sh", {"-c",
        QString("OUT=$(xrandr --query | awk '/ connected/{print $1; exit}'); [ -n \"$OUT\" ] && xrandr --output \"$OUT\" --gamma %1").arg(gamma)});
}

void QuickSettingsPopup::refreshWifiList()
{
    if (!m_wifiListBox)
        return;
    auto *vl = qobject_cast<QVBoxLayout *>(m_wifiListBox->layout());
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    QProcess proc;
    proc.start("nmcli", {"-t", "-f", "SSID,SIGNAL,SECURITY", "dev", "wifi", "list"});
    proc.waitForFinished(2500);
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    int count = 0;
    if (!out.isEmpty()) {
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            const auto parts = line.split(':');
            if (parts.isEmpty() || parts[0].isEmpty()) continue;
            const QString ssid = parts[0];
            const QString sig = parts.size() > 1 ? parts[1] + "%" : "";
            auto *btn = new QPushButton(QString("  %1   (%2)").arg(ssid, sig), m_wifiListBox);
            btn->setIcon(WinIcons::network(16));
            btn->setStyleSheet("QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #e2e2e6; border-radius: 6px; padding: 9px 10px; text-align: left; font-size: 12px; }"
                               "QPushButton:hover { background: #eef4fb; }");
            connect(btn, &QPushButton::clicked, this, [this, ssid] {
                bool ok = false;
                const QString pw = QInputDialog::getText(this, "Wi-Fi verbinden",
                    QString("Wachtwoord voor %1:").arg(ssid), QLineEdit::Password, QString(), &ok);
                if (ok) {
                    if (pw.isEmpty())
                        QProcess::startDetached("nmcli", {"dev", "wifi", "connect", ssid});
                    else
                        QProcess::startDetached("nmcli", {"dev", "wifi", "connect", ssid, "password", pw});
                }
            });
            vl->addWidget(btn);
            if (++count >= 6) break;
        }
    }
    if (count == 0) {
        auto *lbl = new QLabel("Bekabeld netwerk actief (geen Wi-Fi-adapter gedetecteerd).", m_wifiListBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #52525b; font-size: 12px; padding: 6px;");
        vl->addWidget(lbl);
    }
    vl->addStretch();
}

void QuickSettingsPopup::refreshBluetoothList()
{
    if (!m_btListBox)
        return;
    auto *vl = qobject_cast<QVBoxLayout *>(m_btListBox->layout());
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    QProcess proc;
    proc.start("bluetoothctl", {"devices"});
    proc.waitForFinished(1500);
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    int count = 0;
    if (!out.isEmpty()) {
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            if (!line.startsWith("Device ")) continue;
            const QString rest = line.mid(7);
            const int sp = rest.indexOf(' ');
            if (sp <= 0) continue;
            const QString mac = rest.left(sp);
            const QString name = rest.mid(sp + 1);
            auto *b = new QPushButton(QString("  %1 (%2)").arg(name, mac), m_btListBox);
            b->setIcon(WinIcons::bluetooth(16));
            b->setStyleSheet("QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #e2e2e6; border-radius: 6px; padding: 9px 10px; text-align: left; font-size: 12px; }"
                             "QPushButton:hover { background: #eef4fb; }");
            connect(b, &QPushButton::clicked, this, [mac] {
                QProcess::startDetached("bluetoothctl", {"connect", mac});
            });
            vl->addWidget(b);
            if (++count >= 5) break;
        }
    }
    if (count == 0) {
        auto *lbl = new QLabel("Geen gekoppelde Bluetooth-apparaten gevonden.", m_btListBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #52525b; font-size: 12px; padding: 6px;");
        vl->addWidget(lbl);
    }
    vl->addStretch();
}

QWidget *QuickSettingsPopup::buildWifiSubpage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *body = new QWidget(page);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 10);
    vl->setSpacing(8);

    auto *refreshBtn = new QPushButton("\u21BB", body);
    refreshBtn->setFixedSize(30, 30);
    refreshBtn->setToolTip("Opnieuw scannen");
    refreshBtn->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; font-size: 15px; }"
                              "QPushButton:hover { background: rgba(0,0,0,12); }");
    connect(refreshBtn, &QPushButton::clicked, this, &QuickSettingsPopup::refreshWifiList);
    vl->addWidget(makeSubHeader("Wi-Fi", m_stack, body, refreshBtn));

    m_wifiListBox = new QWidget(body);
    auto *wvl = new QVBoxLayout(m_wifiListBox);
    wvl->setContentsMargins(0, 0, 0, 0);
    wvl->setSpacing(6);
    vl->addWidget(m_wifiListBox, 1);

    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(44);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer Wi-Fi-instellingen", footer);
    more->setObjectName("qsLink");
    connect(more, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

QWidget *QuickSettingsPopup::buildBluetoothSubpage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *body = new QWidget(page);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 10);
    vl->setSpacing(8);

    auto *refreshBtn = new QPushButton("\u21BB", body);
    refreshBtn->setFixedSize(30, 30);
    refreshBtn->setToolTip("Opnieuw scannen");
    refreshBtn->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; font-size: 15px; }"
                              "QPushButton:hover { background: rgba(0,0,0,12); }");
    connect(refreshBtn, &QPushButton::clicked, this, &QuickSettingsPopup::refreshBluetoothList);
    vl->addWidget(makeSubHeader("Bluetooth", m_stack, body, refreshBtn));

    m_btListBox = new QWidget(body);
    auto *bvl = new QVBoxLayout(m_btListBox);
    bvl->setContentsMargins(0, 0, 0, 0);
    bvl->setSpacing(6);
    vl->addWidget(m_btListBox, 1);

    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(44);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer Bluetooth-instellingen", footer);
    more->setObjectName("qsLink");
    connect(more, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

QWidget *QuickSettingsPopup::buildAccessibilitySubpage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);

    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea { background: transparent; } QScrollBar:vertical { background: #ececef; width: 6px; } QScrollBar::handle:vertical { background: #bbbbbf; border-radius: 3px; }");

    auto *body = new QWidget(scroll);
    body->setStyleSheet("background: transparent;");
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 10);
    vl->setSpacing(6);
    vl->addWidget(makeSubHeader("Toegankelijkheid", m_stack, body));
    vl->addWidget(new QLabel("<b>Gezichtsvermogen</b>", body));
    vl->addWidget(makeToggleRow("Vergrootglas", "Woorden en afbeeldingen beter zien", false, body));
    vl->addWidget(makeToggleRow("Verteller", "Je ingebouwde schermlezer", false, body));
    vl->addWidget(makeToggleRow("Kleurfilters", "Kleuren eenvoudig onderscheiden", false, body));
    vl->addSpacing(6);
    vl->addWidget(new QLabel("<b>Gehoor</b>", body));
    vl->addWidget(makeToggleRow("Liveondertitels", "Audiotranscriptie in realtime", false, body));
    vl->addWidget(makeToggleRow("Mono-audio", "Audiokanalen links en rechts samenvoegen", false, body));
    vl->addSpacing(6);
    vl->addWidget(new QLabel("<b>Motor en mobiliteit</b>", body));
    vl->addWidget(makeToggleRow("Spraaktoegang", "Communiceer met je pc via spraak", false, body));
    vl->addWidget(makeToggleRow("Plaktoetsen", "Gebruik toetsencombinaties één voor één", false, body));
    vl->addStretch();
    scroll->setWidget(body);

    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(44);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Toegankelijkheidsinstellingen", footer);
    more->setObjectName("qsLink");
    connect(more, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(scroll, 1);
    outer->addWidget(footer);
    return page;
}

QWidget *QuickSettingsPopup::buildPowerSubpage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *body = new QWidget(page);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);
    vl->addWidget(makeSubHeader("Energieverbruik", m_stack, body));
    vl->addWidget(new QLabel("<b>Energiebesparing</b>", body));
    vl->addWidget(makeToggleRow("Energiebesparing", "Verminder het energieverbruik en verleng de batterijduur", false, body));
    vl->addStretch();

    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(44);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer energie- en batterij-instellingen", footer);
    more->setObjectName("qsLink");
    connect(more, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

QWidget *QuickSettingsPopup::buildSoundOutputSubpage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *body = new QWidget(page);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(8);
    auto *badge = new QLabel("Win + Ctrl + V", body);
    badge->setStyleSheet("color: #52525b; background: #ffffff; border: 1px solid #cccccc; border-radius: 4px; padding: 2px 6px; font-size: 10px;");
    vl->addWidget(makeSubHeader("Geluidsuitvoer", m_stack, body, badge));
    vl->addWidget(new QLabel("<b>Uitvoerapparaat</b>", body));
    for (const char *out : {"Standaard geluidsapparaat (PulseAudio / PipeWire)", "VirtualBox HD Audio"}) {
        auto *b = new QPushButton(out, body);
        b->setStyleSheet("QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #e2e2e6; border-left: 3px solid #0067c0; border-radius: 6px; padding: 10px 12px; text-align: left; font-size: 12px; }"
                         "QPushButton:hover { background: #f2f2f5; }");
        vl->addWidget(b);
    }
    vl->addSpacing(8);
    vl->addWidget(new QLabel("<b>Ruimtelijk geluid</b>", body));
    auto *sp = new QLabel("Uit", body);
    sp->setStyleSheet("color: #52525b; font-size: 12px;");
    vl->addWidget(sp);
    vl->addStretch();

    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(44);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer volume-instellingen", footer);
    more->setObjectName("qsLink");
    connect(more, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

// ============================================================================
// 2. NotificationCalendarPopup (Exact Windows 11 Light Mode — screenshot 1)
// ============================================================================
NotificationCalendarPopup::NotificationCalendarPopup(QWidget *parent)
    : QWidget(parent)
    , m_focusLabel(new QLabel(this))
    , m_focusBtn(new QPushButton("\u25B6  Focus", this))
    , m_focusTimer(new QTimer(this))
{
    setFixedSize(356, 510);
    setAttribute(Qt::WA_TranslucentBackground);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // Top card: Meldingen
    auto *notifCard = new QWidget(this);
    notifCard->setObjectName("notifCard");
    notifCard->setFixedHeight(140);
    notifCard->setStyleSheet(
        "QWidget#notifCard { background-color: rgba(238, 238, 241, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 5px; padding: 4px 10px; font-size: 11px; }"
        "QPushButton:hover { background: #f2f2f5; }");
    auto *nl = new QVBoxLayout(notifCard);
    nl->setContentsMargins(16, 14, 16, 14);
    auto *nh = new QHBoxLayout;
    auto *nt = new QLabel("<b>Meldingen</b>", notifCard);
    nt->setStyleSheet("font-size: 14px;");
    auto *dnd = new QPushButton("\U0001F515 Niet storen", notifCard);
    dnd->setFocusPolicy(Qt::NoFocus);
    nh->addWidget(nt);
    nh->addStretch();
    nh->addWidget(dnd);
    nl->addLayout(nh);
    auto *ne = new QLabel("Geen nieuwe meldingen", notifCard);
    ne->setAlignment(Qt::AlignCenter);
    ne->setStyleSheet("color: #52525b; font-size: 12px;");
    nl->addWidget(ne, 1);
    root->addWidget(notifCard);

    // Bottom card: Calendar + Focus timer footer
    auto *calCard = new QWidget(this);
    calCard->setObjectName("calCard");
    calCard->setStyleSheet(
        "QWidget#calCard { background-color: rgba(243, 243, 246, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel#dateHead { color: #1a1a1a; font-size: 14px; padding: 2px 4px; background: transparent; }"
        "QCalendarWidget QWidget#qt_calendar_navigationbar { background-color: #f3f3f6; border-radius: 6px; padding: 2px; }"
        "QCalendarWidget QToolButton { color: #1a1a1a; background: transparent; border: none; border-radius: 4px; padding: 4px 8px; font-weight: bold; }"
        "QCalendarWidget QToolButton:hover { background: rgba(0,0,0,10); }"
        "QCalendarWidget QMenu { background: #ffffff; color: #1a1a1a; }"
        "QCalendarWidget QSpinBox { background: #ffffff; color: #1a1a1a; border: 1px solid #cccccc; border-radius: 4px; }"
        "QCalendarWidget QAbstractItemView:enabled { background: #f3f3f6; color: #1a1a1a; selection-background-color: #0067c0; selection-color: white; alternate-background-color: #ececf0; outline: none; }"
        "QWidget#focusBar { background: #e8e8ec; border-top: 1px solid #d8d8de; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
        "QPushButton#pmBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 4px; font-size: 14px; }"
        "QPushButton#pmBtn:hover { background: #f2f2f5; }"
        "QPushButton#focusBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 14px; font-size: 12px; font-weight: bold; }"
        "QPushButton#focusBtn:hover { background: #0067c0; color: white; border: 1px solid #0067c0; }");

    auto *calOuter = new QVBoxLayout(calCard);
    calOuter->setContentsMargins(0, 0, 0, 0);
    calOuter->setSpacing(0);

    auto *calInner = new QWidget(calCard);
    auto *cl = new QVBoxLayout(calInner);
    cl->setContentsMargins(14, 12, 14, 10);
    cl->setSpacing(8);
    QLocale nlLoc(QLocale::Dutch, QLocale::Netherlands);
    auto *dateHead = new QLabel(nlLoc.toString(QDate::currentDate(), "dddd d MMMM"), calInner);
    dateHead->setObjectName("dateHead");
    cl->addWidget(dateHead);
    auto *cal = new QCalendarWidget(calInner);
    cal->setLocale(nlLoc);
    cal->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    cl->addWidget(cal, 1);

    auto *focusBar = new QWidget(calCard);
    focusBar->setObjectName("focusBar");
    focusBar->setFixedHeight(48);
    auto *fl = new QHBoxLayout(focusBar);
    fl->setContentsMargins(14, 0, 14, 0);
    fl->setSpacing(8);

    auto *minusBtn = new QPushButton("\u2212", focusBar);
    minusBtn->setObjectName("pmBtn");
    minusBtn->setFixedSize(26, 26);
    minusBtn->setFocusPolicy(Qt::NoFocus);
    auto *plusBtn = new QPushButton("+", focusBar);
    plusBtn->setObjectName("pmBtn");
    plusBtn->setFixedSize(26, 26);
    plusBtn->setFocusPolicy(Qt::NoFocus);

    m_focusLabel->setParent(focusBar);
    m_focusLabel->setStyleSheet("color: #1a1a1a; font-size: 12px; background: transparent;");
    m_focusBtn->setParent(focusBar);
    m_focusBtn->setObjectName("focusBtn");
    m_focusBtn->setFocusPolicy(Qt::NoFocus);

    connect(minusBtn, &QPushButton::clicked, this, [this] {
        if (!m_focusRunning && m_focusMinutes > 15) { m_focusMinutes -= 15; updateFocusLabel(); }
    });
    connect(plusBtn, &QPushButton::clicked, this, [this] {
        if (!m_focusRunning && m_focusMinutes < 120) { m_focusMinutes += 15; updateFocusLabel(); }
    });
    connect(m_focusBtn, &QPushButton::clicked, this, [this] {
        m_focusRunning = !m_focusRunning;
        if (m_focusRunning) {
            m_focusSecondsLeft = m_focusMinutes * 60;
            m_focusBtn->setText("\u25A0  Stoppen");
            m_focusTimer->start(1000);
        } else {
            m_focusTimer->stop();
            m_focusBtn->setText("\u25B6  Focus");
        }
        updateFocusLabel();
    });
    connect(m_focusTimer, &QTimer::timeout, this, [this] {
        if (m_focusSecondsLeft > 0) --m_focusSecondsLeft;
        else { m_focusRunning = false; m_focusTimer->stop(); m_focusBtn->setText("\u25B6  Focus"); }
        updateFocusLabel();
    });
    updateFocusLabel();

    fl->addWidget(minusBtn);
    fl->addWidget(m_focusLabel);
    fl->addWidget(plusBtn);
    fl->addStretch();
    fl->addWidget(m_focusBtn);

    calOuter->addWidget(calInner, 1);
    calOuter->addWidget(focusBar);
    root->addWidget(calCard, 1);
}

void NotificationCalendarPopup::updateFocusLabel()
{
    if (m_focusRunning) {
        const int m = m_focusSecondsLeft / 60;
        const int s = m_focusSecondsLeft % 60;
        m_focusLabel->setText(QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0')));
    } else {
        m_focusLabel->setText(QString("<b>%1</b> minuten").arg(m_focusMinutes));
    }
}

// ============================================================================
// 3. SearchPopup (Exact Windows 11 Light Mode — screenshot 15)
// ============================================================================
SearchPopup::SearchPopup(QWidget *parent)
    : QWidget(parent)
    , m_input(new QLineEdit(this))
{
    setFixedSize(620, 560);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("searchPop");
    setStyleSheet(
        "QWidget#searchPop { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 17px; padding: 9px 16px; font-size: 13px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QPushButton#sItem { background: transparent; color: #1a1a1a; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; font-size: 13px; }"
        "QPushButton#sItem:hover { background: rgba(0,0,0,10); }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(24, 20, 24, 20);
    vl->setSpacing(10);

    m_input->setPlaceholderText("Zoeken naar apps, instellingen en bestanden...");
    vl->addWidget(m_input);

    auto *hdr = new QLabel("<b>Recente zoekopdrachten</b>", this);
    hdr->setStyleSheet("font-size: 14px;");
    vl->addWidget(hdr);

    struct Entry { const char *name; const char *sub; const char *app; QIcon icon; };
    const Entry entries[] = {
        {"Verkenner",    "Systeem", "explorer",   WinIcons::explorer(26)},
        {"Instellingen", "App",     "settings",   WinIcons::settings(26)},
        {"Browser",      "App",     "browser",    WinIcons::browser(26)},
        {"Terminal",     "App",     "terminal",   WinIcons::terminal(26)},
        {"Kladblok",     "App",     "notepad",    WinIcons::notepad(26)},
        {"Rekenmachine", "App",     "calculator", WinIcons::calculator(26)},
        {"Taakbeheer",   "Systeem", "taskmgr",    WinIcons::settings(26)},
        {"Deze pc",      "Systeem", "thispc",     WinIcons::thisPc(26)},
        {"Prullenbak",   "Systeem", "trash",      WinIcons::trash(26)},
    };
    QList<QPushButton *> btns;
    for (const auto &e : entries) {
        auto *b = new QPushButton(QString("   %1   —   %2").arg(e.name, e.sub), this);
        b->setObjectName("sItem");
        b->setIcon(e.icon);
        b->setIconSize(QSize(24, 24));
        b->setFocusPolicy(Qt::NoFocus);
        const QString appId = e.app;
        connect(b, &QPushButton::clicked, this, [this, appId] {
            hide();
            emit openAppRequested(appId);
        });
        vl->addWidget(b);
        btns << b;
    }
    vl->addStretch();

    connect(m_input, &QLineEdit::textChanged, this, [btns](const QString &t) {
        const QString q = t.trimmed().toLower();
        for (auto *b : btns)
            b->setVisible(q.isEmpty() || b->text().toLower().contains(q));
    });
}

void SearchPopup::focusInput()
{
    m_input->clear();
    m_input->setFocus();
}

// ============================================================================
// 4. KeyboardPopup (Exact Windows 11 Light Mode — screenshot 12)
// ============================================================================
KeyboardPopup::KeyboardPopup(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(296, 246);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("kbPop");
    setStyleSheet(
        "QWidget#kbPop { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QWidget#kbFooter { background-color: #e4e4e8; border-top: 1px solid #d4d4d8; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QWidget(this);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(14, 14, 14, 10);
    vl->setSpacing(6);

    auto *hdr = new QHBoxLayout;
    auto *title = new QLabel("<b>Toetsenbordindeling</b>", body);
    title->setStyleSheet("font-size: 13px;");
    auto *hint = new QLabel("Win + Spatiebalk", body);
    hint->setStyleSheet("color: #52525b; background: #ffffff; border: 1px solid #cccccc; border-radius: 4px; padding: 2px 6px; font-size: 10px;");
    hdr->addWidget(title);
    hdr->addStretch();
    hdr->addWidget(hint);
    vl->addLayout(hdr);

    struct Kb { const char *code; const char *name; const char *sub; const char *shortLbl; const char *xkb; };
    const Kb kbs[] = {
        {"NLD", "Nederlands (België)",       "Belgisch (punt)",  "NLD\nBEP", "be"},
        {"NLD", "Nederlands (Nederland)",    "Nederlands",       "NLD\nNL",  "nl"},
        {"ENG", "Engels (Verenigde Staten)", "Verenigde Staten", "ENG\nVS",  "us"},
    };
    int idx = 0;
    for (const auto &k : kbs) {
        auto *b = new QPushButton(QString("%1   %2\n         %3").arg(k.code, k.name, k.sub), body);
        b->setFocusPolicy(Qt::NoFocus);
        const QString sLbl = k.shortLbl;
        const QString xkb = k.xkb;
        const int myIdx = idx;
        connect(b, &QPushButton::clicked, this, [this, myIdx, sLbl, xkb] {
            setActiveIndex(myIdx);
            QProcess::startDetached("setxkbmap", {xkb});
            emit layoutSelected(sLbl, xkb);
            hide();
        });
        vl->addWidget(b);
        m_items << b;
        ++idx;
    }
    setActiveIndex(0);

    auto *footer = new QWidget(this);
    footer->setObjectName("kbFooter");
    footer->setFixedHeight(42);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer toetsenbordinstellingen", footer);
    more->setStyleSheet("QPushButton { color: #1a1a1a; background: transparent; border: none; font-size: 12px; text-align: left; }"
                        "QPushButton:hover { color: #0067c0; }");
    connect(more, &QPushButton::clicked, this, &KeyboardPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
}

void KeyboardPopup::setActiveIndex(int idx)
{
    m_active = idx;
    for (int i = 0; i < m_items.size(); ++i) {
        const bool on = (i == m_active);
        m_items[i]->setStyleSheet(on
            ? "QPushButton { background: #e8e8ee; color: #1a1a1a; border: none; border-left: 3px solid #0067c0; border-radius: 6px; padding: 7px 10px; text-align: left; font-size: 12px; }"
            : "QPushButton { background: transparent; color: #3f3f46; border: none; border-radius: 6px; padding: 7px 10px; text-align: left; font-size: 12px; }"
              "QPushButton:hover { background: rgba(0,0,0,8); }");
    }
}

// ============================================================================
// 5. TrayOverflowPopup (Exact Windows 11 Light Mode — screenshot 14)
// ============================================================================
TrayOverflowPopup::TrayOverflowPopup(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(216, 108);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("ovPop");
    setStyleSheet(
        "QWidget#ovPop { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 10px; }"
        "QPushButton { background: transparent; border: none; border-radius: 6px; }"
        "QPushButton:hover { background: rgba(0,0,0,12); }");

    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(10, 10, 10, 10);
    grid->setSpacing(4);
    struct Item { QIcon icon; const char *tip; const char *app; };
    const Item items[] = {
        {WinIcons::startLogo(22), "Arento OS",    "settings"},
        {WinIcons::explorer(22),  "Verkenner",    "explorer"},
        {WinIcons::browser(22),   "Browser",      "browser"},
        {WinIcons::terminal(22),  "Terminal",     "terminal"},
        {WinIcons::settings(22),  "Instellingen", "settings"},
        {WinIcons::thisPc(22),    "Deze pc",      "thispc"},
        {WinIcons::trash(22),     "Prullenbak",   "trash"},
        {WinIcons::weather(22),   "Weer",         "settings"},
    };
    int i = 0;
    for (const auto &it : items) {
        auto *b = new QPushButton(this);
        b->setIcon(it.icon);
        b->setIconSize(QSize(22, 22));
        b->setFixedSize(36, 36);
        b->setToolTip(it.tip);
        b->setFocusPolicy(Qt::NoFocus);
        const QString app = it.app;
        connect(b, &QPushButton::clicked, this, [this, app] { hide(); emit openAppRequested(app); });
        grid->addWidget(b, i / 5, i % 5);
        ++i;
    }
}

// ============================================================================
// 6. WidgetsPopup (Exact Windows 11 Light Mode — screenshots 17–19)
// ============================================================================
WidgetsPopup::WidgetsPopup(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(700, 560);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("widPop");
    setStyleSheet(
        "QWidget#widPop { background-color: rgba(240, 240, 244, 252); border: 1px solid rgba(0,0,0,26); border-radius: 14px; }"
        "QWidget#rail { background-color: #e6e6eb; border-right: 1px solid #d4d4dc; border-top-left-radius: 14px; border-bottom-left-radius: 14px; }"
        "QWidget#wCard { background-color: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QPlainTextEdit { background: #f8f8fa; color: #1a1a1a; border: 1px solid #d4d4dc; border-radius: 6px; padding: 6px; font-size: 12px; }");

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    auto *rail = new QWidget(this);
    rail->setObjectName("rail");
    rail->setFixedWidth(68);
    auto *rl = new QVBoxLayout(rail);
    rl->setContentsMargins(6, 16, 6, 14);
    rl->setSpacing(10);
    auto *rWid = new QPushButton("Widgets", rail);
    rWid->setStyleSheet("QPushButton { color: #0067c0; background: #ffffff; border: 1px solid #d4d4dc; border-radius: 6px; padding: 8px 2px; font-size: 10px; font-weight: bold; }");
    auto *rGear = new QPushButton(rail);
    rGear->setIcon(WinIcons::settings(20));
    rGear->setIconSize(QSize(20, 20));
    rGear->setFixedSize(44, 40);
    rGear->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; }"
                         "QPushButton:hover { background: rgba(0,0,0,12); }");
    connect(rGear, &QPushButton::clicked, this, &WidgetsPopup::openSettingsRequested);
    rl->addWidget(rWid);
    rl->addStretch();
    rl->addWidget(rGear, 0, Qt::AlignHCenter);

    auto *board = new QWidget(this);
    auto *bl = new QVBoxLayout(board);
    bl->setContentsMargins(20, 18, 20, 18);
    bl->setSpacing(14);
    auto *head = new QLabel("<b>Widgets</b>", board);
    head->setStyleSheet("font-size: 18px;");
    bl->addWidget(head);

    auto *grid = new QGridLayout;
    grid->setSpacing(12);

    auto *wCard = new QWidget(board);
    wCard->setObjectName("wCard");
    auto *wcl = new QVBoxLayout(wCard);
    wcl->setContentsMargins(16, 14, 16, 14);
    wcl->setSpacing(8);
    auto *wt = new QHBoxLayout;
    auto *wi = new QLabel(wCard);
    wi->setPixmap(WinIcons::weather(44).pixmap(44, 44));
    auto *wtxt = new QLabel("<span style='font-size:22px;font-weight:bold;'>6°C</span><br><span style='color:#52525b;font-size:12px;'>Bewolkt • België</span>", wCard);
    wt->addWidget(wi);
    wt->addWidget(wtxt, 1);
    wcl->addLayout(wt);
    auto *wf = new QLabel("zo 5°   ma 5°   di 5°   wo 10°   do 9°", wCard);
    wf->setStyleSheet("color: #52525b; font-size: 11px;");
    wcl->addWidget(wf);
    grid->addWidget(wCard, 0, 0);

    auto *mCard = new QWidget(board);
    mCard->setObjectName("wCard");
    auto *mcl = new QVBoxLayout(mCard);
    mcl->setContentsMargins(16, 14, 16, 14);
    mcl->setSpacing(6);
    mcl->addWidget(new QLabel("<b>Aanbevolen voor u (Markten)</b>", mCard));
    auto *mlist = new QLabel(
        "BEL 20     <span style='color:#16a34a;font-weight:bold;'>+0,60%</span><br>"
        "NASDAQ     <span style='color:#dc2626;font-weight:bold;'>-2,37%</span><br>"
        "AEX-index  <span style='color:#16a34a;font-weight:bold;'>+0,11%</span><br>"
        "EUR/USD    <span style='color:#16a34a;font-weight:bold;'>+0,08%</span>", mCard);
    mlist->setStyleSheet("font-size: 12px; color: #1a1a1a;");
    mcl->addWidget(mlist);
    grid->addWidget(mCard, 0, 1);

    auto *sCard = new QWidget(board);
    sCard->setObjectName("wCard");
    auto *scl = new QVBoxLayout(sCard);
    scl->setContentsMargins(16, 14, 16, 14);
    scl->setSpacing(6);
    scl->addWidget(new QLabel("<b>Arento OS</b>", sCard));
    auto *stxt = new QLabel("• Debian Linux 12 kernel\n• Wine 8.0 klaar voor .exe apps\n• 100% gratis alternatief", sCard);
    stxt->setStyleSheet("color: #3f3f46; font-size: 12px;");
    scl->addWidget(stxt);
    grid->addWidget(sCard, 1, 0);

    auto *nCard = new QWidget(board);
    nCard->setObjectName("wCard");
    auto *ncl = new QVBoxLayout(nCard);
    ncl->setContentsMargins(14, 12, 14, 12);
    ncl->setSpacing(6);
    ncl->addWidget(new QLabel("<b>Snelle notitie</b>", nCard));
    auto *ne = new QPlainTextEdit(nCard);
    ne->setPlaceholderText("Schrijf hier een snelle notitie...");
    ne->setFixedHeight(96);
    ncl->addWidget(ne);
    grid->addWidget(nCard, 1, 1);

    bl->addLayout(grid);
    bl->addStretch();

    hl->addWidget(rail);
    hl->addWidget(board, 1);
}

void QuickSettingsPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "QWidget#qsRoot { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QWidget#qsFooter { background-color: #1c1c20; border-top: 1px solid #303036; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#qsLink { color: #f3f3f3; background: transparent; border: none; font-size: 12px; padding: 6px 8px; border-radius: 6px; text-align: left; }"
            "QPushButton#qsLink:hover { background: rgba(255,255,255,14); }"
            "QPushButton#qsTile[active='true'] { background: #60cdff; color: #000000; border: none; border-radius: 6px; font-size: 13px; font-weight: bold; }"
            "QPushButton#qsTile[active='false'] { background: #2d2d32; color: #f3f3f3; border: 1px solid #3f3f46; border-radius: 6px; font-size: 13px; }"
            "QPushButton#qsTile[active='false']:hover { background: #383840; }"
            "QPushButton#qsArrow { background: #2d2d32; color: #f3f3f3; border: 1px solid #3f3f46; border-left: none; border-top-right-radius: 6px; border-bottom-right-radius: 6px; font-size: 13px; }"
            "QPushButton#qsArrow:hover { background: #383840; }");
    } else {
        setStyleSheet(
            "QWidget#qsRoot { background-color: rgba(238, 238, 241, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QWidget#qsFooter { background-color: #e3e3e7; border-top: 1px solid #d4d4d8; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#qsLink { color: #1a1a1a; background: transparent; border: none; font-size: 12px; padding: 6px 8px; border-radius: 6px; text-align: left; }"
            "QPushButton#qsLink:hover { background: rgba(0,0,0,10); }"
            "QPushButton#qsTile[active='true'] { background: #0067c0; color: white; border: none; border-radius: 6px; font-size: 13px; font-weight: bold; }"
            "QPushButton#qsTile[active='true']:hover { background: #1975c5; }"
            "QPushButton#qsTile[active='false'] { background: #fbfbfb; color: #1a1a1a; border: 1px solid #d8d8dc; border-radius: 6px; font-size: 13px; }"
            "QPushButton#qsTile[active='false']:hover { background: #f2f2f5; }"
            "QPushButton#qsArrow { background: #fbfbfb; color: #1a1a1a; border: 1px solid #d8d8dc; border-left: none; border-top-right-radius: 6px; border-bottom-right-radius: 6px; font-size: 13px; }"
            "QPushButton#qsArrow:hover { background: #efefef; }");
    }
}

void NotificationCalendarPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "QWidget#notifCard, QWidget#calCard { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPushButton { background: #2d2d32; color: #f3f3f3; border: 1px solid #404048; border-radius: 6px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #383842; }"
            "QCalendarWidget QWidget { background: #222226; color: #f3f3f3; alternate-background-color: #28282e; }"
            "QCalendarWidget QAbstractItemView:enabled { selection-background-color: #60cdff; selection-color: #000000; }");
    } else {
        setStyleSheet(
            "QWidget#notifCard, QWidget#calCard { background-color: rgba(240, 240, 243, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #f0f0f4; }"
            "QCalendarWidget QWidget { background: #f8f8fa; color: #1a1a1a; alternate-background-color: #f0f0f4; }"
            "QCalendarWidget QAbstractItemView:enabled { selection-background-color: #0067c0; selection-color: #ffffff; }");
    }
}

void SearchPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "SearchPopup { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QLineEdit { background: #202020; color: #ffffff; border: 1px solid #404040; border-bottom: 2px solid #60cdff; border-radius: 17px; padding: 8px 14px; font-size: 13px; }"
            "QPushButton { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; font-size: 13px; }"
            "QPushButton:hover { background: rgba(255,255,255,14); }");
    } else {
        setStyleSheet(
            "SearchPopup { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 17px; padding: 8px 14px; font-size: 13px; }"
            "QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; font-size: 13px; }"
            "QPushButton:hover { background: rgba(0,0,0,10); }");
    }
}

void KeyboardPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "KeyboardPopup { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPushButton { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; }"
            "QPushButton:hover { background: rgba(255,255,255,14); }");
    } else {
        setStyleSheet(
            "KeyboardPopup { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; }"
            "QPushButton:hover { background: rgba(0,0,0,10); }");
    }
}

void TrayOverflowPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "TrayOverflowPopup { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 10px; }"
            "QPushButton { background: transparent; border: none; border-radius: 6px; }"
            "QPushButton:hover { background: rgba(255,255,255,16); }");
    } else {
        setStyleSheet(
            "TrayOverflowPopup { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 10px; }"
            "QPushButton { background: transparent; border: none; border-radius: 6px; }"
            "QPushButton:hover { background: rgba(0,0,0,12); }");
    }
}

void WidgetsPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "WidgetsPopup { background-color: rgba(30, 30, 34, 250); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QWidget#rail { background: #1e1e22; border-right: 1px solid #303036; border-top-left-radius: 12px; border-bottom-left-radius: 12px; }"
            "QWidget#wCard { background: #28282e; border: 1px solid #3a3a42; border-radius: 10px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPlainTextEdit { background: #1e1e22; color: #f3f3f3; border: 1px solid #3a3a42; border-radius: 6px; padding: 6px; font-size: 12px; }");
    } else {
        setStyleSheet(
            "WidgetsPopup { background-color: rgba(240, 240, 245, 250); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QWidget#rail { background: #e8e8ee; border-right: 1px solid #d4d4dc; border-top-left-radius: 12px; border-bottom-left-radius: 12px; }"
            "QWidget#wCard { background: #ffffff; border: 1px solid #e0e0e6; border-radius: 10px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPlainTextEdit { background: #f8f8fa; color: #1a1a1a; border: 1px solid #d4d4dc; border-radius: 6px; padding: 6px; font-size: 12px; }");
    }
}
