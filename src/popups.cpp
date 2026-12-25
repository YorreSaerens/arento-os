#include "popups.h"
#include "theme.h"
#include "fluentchrome.h"
#include "uitranslate.h"
#include "systemdepth.h"
#include "displaybackend.h"
#include "fluentfont.h"
#include "devicesettings.h"
#include "sysbackends.h"
#include "icons.h"
#include "acrylic.h"
#include "network.h"
#include "appindex.h"
#include "pluginapi.h"
#include "asyncproc.h"
#include "accessibility.h"
#include "displaybackend.h"
#include <QDialog>
#include <QDateTime>
#include <QUuid>
#include <QSaveFile>
#include <QElapsedTimer>
#include <QEvent>
#include <QKeyEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalBlocker>
#include <QApplication>
#include <QScreen>
#include <QClipboard>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QStackedWidget>
#include <QLabel>
#include <QPushButton>
#include <QMenu>
#include <QSlider>
#include <QComboBox>
#include <QLineEdit>
#include "fluentcalendar.h"
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QCheckBox>
#include <QProcess>
#include <QTimer>
#include <QDate>
#include <QTime>
#include <QLocale>
#include <QStyleOption>
#include <QStyle>
#include <QInputDialog>
#include <QPointer>
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QClipboard>
#include <QApplication>
#include <QUrl>
#include <QRegularExpression>
#include <QPainter>
#include <QWheelEvent>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <functional>
#include <cmath>

// ============================================================================
// PopupHost — top-level always-on-top popups (see popups.h for the root cause)
// ============================================================================
namespace {
class PopupAutoHideFilter : public QObject
{
public:
    explicit PopupAutoHideFilter(QObject *parent) : QObject(parent) {}

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        auto *w = qobject_cast<QWidget *>(o);
        if (!w || !w->property("_arento_autohide").toBool())
            return false;
        if (e->type() == QEvent::WindowDeactivate && w->isVisible()) {
            // Ignore the activation flapping right after presenting and
            // deactivations caused by our own QMenu popups.
            const qint64 shownAt = w->property("_arento_shown_ms").toLongLong();
            const qint64 age = QDateTime::currentMSecsSinceEpoch() - shownAt;
            if (age < 400) {
                // Look again after the grace period: focus may really have gone elsewhere
                QTimer::singleShot(int(400 - age) + 20, w, [w, shownAt] {
                    if (w->isVisible() && !w->isActiveWindow()
                        && w->property("_arento_shown_ms").toLongLong() == shownAt)
                        autoHide(w);
                });
                return false;
            }
            autoHide(w);
        } else if (e->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(e);
            if (ke->key() == Qt::Key_Escape && ke->modifiers() == Qt::NoModifier && w->isVisible()) {
                closeWidget(w);
                return true;
            }
        }
        return false;
    }

private:
    static void autoHide(QWidget *w)
    {
        if (QApplication::activePopupWidget())
            return;
        if (QWidget *aw = QApplication::activeWindow()) {
            if (aw != w && w->isAncestorOf(aw))
                return;
        }
        w->setProperty("_arento_autohide_ms", QDateTime::currentMSecsSinceEpoch());
        closeWidget(w);
    }

    static void closeWidget(QWidget *w)
    {
        if (auto *dlg = qobject_cast<QDialog *>(w))
            dlg->reject();
        else
            w->hide();
    }
};

// Keeps the layer-shell margins in step with show(), move() and resize
class LayerPlacementFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::Show || e->type() == QEvent::Move || e->type() == QEvent::Resize) {
            if (auto *w = qobject_cast<QWidget *>(o))
                PopupHost::syncPlacement(w);
        }
        return false;
    }
};

QScreen *placementScreen(const QWidget *w)
{
    QScreen *scr = QGuiApplication::screenAt(w->geometry().center());
    return scr ? scr : QGuiApplication::primaryScreen();
}

DisplayBackend::LayerSurfaceConfig popupLayerConfig(const QWidget *w, QScreen *scr)
{
    DisplayBackend::LayerSurfaceConfig cfg;
    cfg.role = DisplayBackend::LayerRole::Overlay;
    cfg.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorLeft;
    cfg.exclusiveZone = 0;
    cfg.keyboard = w->property("_arento_keyboard").toBool()
                       ? DisplayBackend::KeyboardInteractivity::OnDemand
                       : DisplayBackend::KeyboardInteractivity::None;
    cfg.scope = QStringLiteral("arento-popup");
    cfg.screen = scr;
    return cfg;
}

QMargins popupLayerMargins(const QWidget *w, const QScreen *scr)
{
    const QPoint rel = w->pos() - (scr ? scr->geometry().topLeft() : QPoint(0, 0));
    return QMargins(rel.x(), rel.y(), 0, 0); // margins are signed: slide-in animations start off screen
}
} // namespace

namespace PopupHost {

QPoint desktopOrigin(const QWidget *w)
{
    if (!w || !w->isWindow() || !w->property("_arento_floating").toBool())
        return QPoint();
    QScreen *scr = QGuiApplication::primaryScreen();
    return scr ? scr->geometry().topLeft() : QPoint();
}

void syncPlacement(QWidget *w)
{
    if (!DisplayBackend::isWayland() || !w || !w->isWindow() || !w->property("_arento_floating").toBool())
        return;
    DisplayBackend::updateLayerGeometry(w, popupLayerMargins(w, placementScreen(w)));
}

void makeFloating(QWidget *w, QObject *owner)
{
    makeFloating(w, owner, Options{});
}

void makeFloating(QWidget *w, QObject *owner, const Options &opts)
{
    if (!w) return;
    const bool wasVisible = w->isVisible();
    // No Qt parent => no WM_TRANSIENT_FOR pointing at the DESKTOP-type window.
    w->setParent(nullptr);
    Qt::WindowFlags flags = Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                            | Qt::NoDropShadowWindowHint;
    if (!opts.keyboard)
        flags |= Qt::WindowDoesNotAcceptFocus;
    w->setWindowFlags(flags);
    if (opts.translucent || qobject_cast<QDialog *>(w)) // FluentChrome paints the rounded card of a dialog
        w->setAttribute(Qt::WA_TranslucentBackground, true);
    w->setAttribute(Qt::WA_ShowWithoutActivating, !opts.keyboard);
    if (auto *dlg = qobject_cast<QDialog *>(w))
        dlg->setModal(false);
    w->setProperty("_arento_autohide", opts.autoHide);
    w->setProperty("_arento_floating", true);
    w->setProperty("_arento_keyboard", opts.keyboard);
    if (opts.autoHide) {
        auto *f = new PopupAutoHideFilter(w);
        w->installEventFilter(f);
    }
    if (owner && owner != w) {
        QPointer<QWidget> guard(w);
        QObject::connect(owner, &QObject::destroyed, w, [guard] {
            if (guard) delete guard.data();
        });
    }
    if (DisplayBackend::isWayland()) {
        DisplayBackend::configureLayerSurface(w, popupLayerConfig(w, QGuiApplication::primaryScreen()));
        w->installEventFilter(new LayerPlacementFilter(w));
    }
    if (!wasVisible)
        w->hide();
}

void present(QWidget *w)
{
    if (!w) return;
    w->setProperty("_arento_shown_ms", QDateTime::currentMSecsSinceEpoch());
    if (w->isWindow() && w->property("_arento_floating").toBool()) {
        // Make sure the window is never stuck at a transparent opacity.
        w->setWindowOpacity(1.0);
        if (DisplayBackend::isWayland()) {
            QScreen *scr = placementScreen(w);
            // A layer surface cannot change outputs: unmap it first so show() creates one there
            if (w->isVisible() && w->property("_arento_output").toString() != (scr ? scr->name() : QString()))
                w->hide();
            w->setProperty("_arento_output", scr ? scr->name() : QString());
            DisplayBackend::LayerSurfaceConfig cfg = popupLayerConfig(w, scr);
            cfg.margins = popupLayerMargins(w, scr);
            DisplayBackend::configureLayerSurface(w, cfg);
        }
    }
    w->show();
    w->raise();
    if (w->isWindow() && !w->testAttribute(Qt::WA_ShowWithoutActivating))
        w->activateWindow();
}

bool consumeRecentAutoHide(QWidget *w)
{
    if (!w) return false;
    const qint64 t = w->property("_arento_autohide_ms").toLongLong();
    if (t <= 0) return false;
    w->setProperty("_arento_autohide_ms", QVariant());
    return QDateTime::currentMSecsSinceEpoch() - t < 350;
}

} // namespace PopupHost

// ============================================================================
// SystemVolume — real default sink volume (pactl, wpctl fallback)
// ============================================================================
namespace SystemVolume {

// The backend that last answered: pactl can be installed without a reachable PulseAudio server
static Tool s_working = Tool::None;

Tool availableTool()
{
    if (s_working != Tool::None) return s_working;
    if (!QStandardPaths::findExecutable("pactl").isEmpty()) return Tool::Pactl;
    if (!QStandardPaths::findExecutable("wpctl").isEmpty()) return Tool::Wpctl;
    return Tool::None;
}

int parseVolumeOutput(const QString &out)
{
    // pactl: "Volume: front-left: 36044 /  55% / -15.58 dB, ..."
    static const QRegularExpression pctRe("(\\d+)%");
    const auto pm = pctRe.match(out);
    if (pm.hasMatch())
        return qBound(0, pm.captured(1).toInt(), 150);
    // wpctl: "Volume: 0.55" (optionally " [MUTED]")
    static const QRegularExpression wpRe("Volume:\\s*([0-9]+(?:\\.[0-9]+)?)");
    const auto wm = wpRe.match(out);
    if (wm.hasMatch())
        return qBound(0, qRound(wm.captured(1).toDouble() * 100.0), 150);
    return -1;
}

static void queryWith(Tool t, QObject *context, std::function<void(int)> onDone)
{
    const QString prog = (t == Tool::Pactl) ? "pactl" : "wpctl";
    const QStringList args = (t == Tool::Pactl)
        ? QStringList{"get-sink-volume", "@DEFAULT_SINK@"}
        : QStringList{"get-volume", "@DEFAULT_AUDIO_SINK@"};
    AsyncProc::run(prog, args, context, [onDone](int code, const QString &out, const QString &) {
        if (onDone) onDone(code == 0 ? parseVolumeOutput(out) : -1);
    });
}

void query(QObject *context, std::function<void(int)> onDone)
{
    const Tool first = availableTool();
    if (first == Tool::None) {
        if (onDone) onDone(-1);
        return;
    }
    queryWith(first, context, [context, first, onDone](int pct) {
        const Tool other = first == Tool::Pactl ? Tool::Wpctl : Tool::Pactl;
        const QString otherProg = other == Tool::Pactl ? "pactl" : "wpctl";
        if (pct >= 0 || QStandardPaths::findExecutable(otherProg).isEmpty()) {
            if (pct >= 0) s_working = first;
            if (onDone) onDone(pct);
            return;
        }
        queryWith(other, context, [other, onDone](int second) {
            if (second >= 0) s_working = other; // set() then uses the same backend
            if (onDone) onDone(second);
        });
    });
}

void set(int percent)
{
    percent = qBound(0, percent, 150);
    switch (availableTool()) {
    case Tool::Pactl:
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(percent)});
        break;
    case Tool::Wpctl:
        QProcess::startDetached("wpctl", {"set-volume", "@DEFAULT_AUDIO_SINK@",
                                          QString::number(percent / 100.0, 'f', 2)});
        break;
    case Tool::None:
        break;
    }
}

void bindSlider(QSlider *slider)
{
    if (!slider) return;
    if (availableTool() == Tool::None) {
        slider->setEnabled(false);
        slider->setToolTip("Installeer pulseaudio-utils");
        return;
    }
    slider->setEnabled(false); // until the real value is known
    slider->setToolTip("Volume wordt gelezen...");
    QPointer<QSlider> guard(slider);
    // "volGen" counts user changes: an answer to a query started before one is stale
    const int gen = slider->property("volGen").toInt();
    query(slider, [guard, gen](int pct) {
        if (!guard || guard->property("volGen").toInt() != gen) return;
        if (pct < 0) {
            guard->setEnabled(false);
            guard->setToolTip("Er is geen geluidsapparaat gevonden");
            return;
        }
        const QSignalBlocker block(guard);
        guard->setValue(qMin(pct, guard->maximum()));
        guard->setEnabled(true);
        guard->setToolTip(QString("Volume: %1%").arg(pct));
    });
    QObject::connect(slider, &QSlider::valueChanged, slider, [slider](int v) {
        slider->setProperty("volGen", slider->property("volGen").toInt() + 1);
        SystemVolume::set(v);
        slider->setToolTip(QString("Volume: %1%").arg(v));
    });
}

} // namespace SystemVolume

namespace {

// Lightweight recursive-descent math parser for Universal Search inline calculator
struct MathParser {
    QString s;
    int i = 0;
    bool ok = true;
    int depth = 0;
    static constexpr int kMaxDepth = 64;
    void skip() { while (i < s.size() && s[i].isSpace()) ++i; }
    double parseExpr() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0; }
        double v = parseTerm();
        while (ok) {
            skip();
            if (i < s.size() && s[i] == '+') { ++i; v += parseTerm(); }
            else if (i < s.size() && s[i] == '-') { ++i; v -= parseTerm(); }
            else break;
        }
        --depth;
        return v;
    }
    double parseTerm() {
        double v = parseFactor();
        while (ok) {
            skip();
            if (i < s.size() && (s[i] == '*' || s[i] == 'x' || s[i] == 'X')) { ++i; v *= parseFactor(); }
            else if (i < s.size() && s[i] == '/') {
                ++i;
                const double d = parseFactor();
                if (qFuzzyIsNull(d)) { ok = false; return 0; }
                v /= d;
            } else break;
        }
        return v;
    }
    double parseFactor() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0; }
        skip();
        if (i < s.size() && s[i] == '(') {
            ++i;
            double v = parseExpr();
            skip();
            if (i < s.size() && s[i] == ')') ++i;
            else ok = false;
            --depth;
            return v;
        }
        if (i < s.size() && s[i] == '-') {
            ++i;
            const double v = -parseFactor();
            --depth;
            return v;
        }
        const int start = i;
        while (i < s.size() && (s[i].isDigit() || s[i] == '.' || s[i] == ',')) ++i;
        if (i == start) { ok = false; --depth; return 0; }
        QString tok = s.mid(start, i - start).replace(',', '.');
        bool numOk = false;
        const double val = tok.toDouble(&numOk);
        if (!numOk) ok = false;
        --depth;
        return val;
    }
};

bool tryEvaluateMath(const QString &q, QString &outAnswer)
{
    if (!q.contains(QRegularExpression("[+\\-*/xX]")) || !q.contains(QRegularExpression("\\d")))
        return false;
    MathParser mp{q.trimmed(), 0, true, 0};
    const double val = mp.parseExpr();
    mp.skip();
    if (!mp.ok || mp.i != mp.s.size() || !std::isfinite(val))
        return false;
    if (std::fabs(val) < 9e18 && qAbs(val - double(qRound64(val))) < 1e-9) {
        outAnswer = QString::number(qRound64(val));
    } else if (std::fabs(val) >= 1e15) {
        outAnswer = QString::number(val, 'g', 10);
    } else {
        outAnswer = QString::number(val, 'f', 4).remove(QRegularExpression("0+$")).remove(QRegularExpression("\\.$"));
    }
    return true;
}

bool tryEvaluateUnits(const QString &q, QString &outTitle, QString &outAnswer)
{
    static const QRegularExpression re("^\\s*(-?\\d+(?:[.,]\\d+)?)\\s*([a-zA-Z°]+)\\s+(?:in|to|naar)\\s+([a-zA-Z°]+)\\s*$",
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = re.match(q);
    if (!m.hasMatch()) return false;
    const double v = m.captured(1).replace(',', '.').toDouble();
    const QString u1 = m.captured(2).toLower();
    const QString u2 = m.captured(3).toLower();

    auto fmt = [](double r, const QString &unit) {
        return QString("%1 %2").arg(QString::number(r, 'f', 2), unit);
    };
    if (u1 == "usd" && u2 == "eur") { outTitle = "Valuta (indicatief)"; outAnswer = fmt(v * 0.92, "EUR"); return true; }
    if (u1 == "eur" && u2 == "usd") { outTitle = "Valuta (indicatief)"; outAnswer = fmt(v * 1.09, "USD"); return true; }
    if (u1 == "gbp" && u2 == "eur") { outTitle = "Valuta (indicatief)"; outAnswer = fmt(v * 1.18, "EUR"); return true; }
    if (u1 == "eur" && u2 == "gbp") { outTitle = "Valuta (indicatief)"; outAnswer = fmt(v * 0.85, "GBP"); return true; }
    if (u1 == "km" && (u2 == "mi" || u2 == "miles")) { outTitle = "Afstand"; outAnswer = fmt(v * 0.621371, "mijl"); return true; }
    if ((u1 == "mi" || u1 == "miles") && u2 == "km") { outTitle = "Afstand"; outAnswer = fmt(v * 1.60934, "km"); return true; }
    if (u1 == "kg" && (u2 == "lb" || u2 == "lbs")) { outTitle = "Gewicht"; outAnswer = fmt(v * 2.20462, "lbs"); return true; }
    if ((u1 == "lb" || u1 == "lbs") && u2 == "kg") { outTitle = "Gewicht"; outAnswer = fmt(v * 0.453592, "kg"); return true; }
    if ((u1 == "c" || u1 == "°c") && (u2 == "f" || u2 == "°f")) { outTitle = "Temperatuur"; outAnswer = fmt(v * 9.0 / 5.0 + 32.0, "°F"); return true; }
    if ((u1 == "f" || u1 == "°f") && (u2 == "c" || u2 == "°c")) { outTitle = "Temperatuur"; outAnswer = fmt((v - 32.0) * 5.0 / 9.0, "°C"); return true; }
    if (u1 == "cm" && u2 == "in") { outTitle = "Lengte"; outAnswer = fmt(v / 2.54, "inch"); return true; }
    if (u1 == "in" && u2 == "cm") { outTitle = "Lengte"; outAnswer = fmt(v * 2.54, "cm"); return true; }
    return false;
}

QWidget *makeToggleRow(const QString &title, const QString &subtitle, bool initial, QWidget *parent,
                       std::function<void(bool)> onChange, QPushButton **switchOut = nullptr)
{
    auto *row = new QWidget(parent);
    auto *hl = new QHBoxLayout(row);
    hl->setContentsMargins(4, 6, 4, 6);
    auto *vl = new QVBoxLayout;
    vl->setSpacing(2);
    auto *t = new QLabel(QString("<b>%1</b>").arg(title), row);
    t->setStyleSheet("font-size: 13px; background: transparent;");
    auto *s = new QLabel(subtitle, row);
    s->setStyleSheet("color: palette(mid); font-size: 11px; background: transparent;");
    s->setWordWrap(true);
    vl->addWidget(t);
    vl->addWidget(s);
    auto *stateLbl = new QLabel(initial ? "Aan" : "Uit", row);
    stateLbl->setStyleSheet("font-size: 12px; background: transparent;");
    auto *sw = new QPushButton(row);
    sw->setCheckable(true);
    sw->setChecked(initial);
    sw->setFixedSize(42, 22);
    sw->setFocusPolicy(Qt::TabFocus);
    sw->setAccessibleName(title);
    auto applySw = [sw, stateLbl](bool on) {
        stateLbl->setText(on ? "Aan" : "Uit");
        sw->setStyleSheet(on
            ? QString("QPushButton { background: %1; border: none; border-radius: 11px; }").arg(ArentoTheme::tokens(FluentChrome::isDarkTheme()).accent.name())
            : "QPushButton { background: rgba(128,128,128,70); border: 1px solid rgba(128,128,128,170); border-radius: 11px; }");
    };
    applySw(initial);
    QObject::connect(sw, &QPushButton::toggled, row, applySw);
    if (onChange)
        QObject::connect(sw, &QPushButton::clicked, row, [onChange](bool on) { onChange(on); });
    if (switchOut)
        *switchOut = sw;
    hl->addLayout(vl, 1);
    hl->addWidget(stateLbl);
    hl->addSpacing(6);
    hl->addWidget(sw);
    return row;
}

// Changes when a device appears, disappears, pairs, connects or its battery changes
QString bluetoothSignature(const QList<SysBackends::BluetoothDevice> &devs)
{
    QStringList parts;
    for (const auto &d : devs)
        parts << QStringLiteral("%1|%2|%3|%4|%5").arg(d.address, d.name).arg(d.paired).arg(d.connected).arg(d.batteryPct);
    return parts.join('\n');
}

// Row buttons of the Wi-Fi / Bluetooth lists: readable on both themes
QString quickListButtonStyle(bool dark)
{
    return dark
        ? "QPushButton { background: #2d2d2d; color: #ffffff; border: 1px solid #3a3a3a; border-radius: 6px; padding: 9px 10px; text-align: left; font-size: 12px; }"
          "QPushButton:hover { background: #3a3a3a; }"
        : "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #e2e2e6; border-radius: 6px; padding: 9px 10px; text-align: left; font-size: 12px; }"
          "QPushButton:hover { background: #eef4fb; }";
}

QString tileDisplayName(const QString &id)
{
    static const QHash<QString, QString> names = {
        {"wifi", "Wi-Fi"}, {"bluetooth", "Bluetooth"}, {"airplane", "Vliegtuigstand"}, {"nightlight", "Nachtlamp"},
        {"hotspot", "Mobiele hotspot"}, {"accessibility", "Toegankelijkheid"}, {"captions", "Liveondertitels"},
        {"vpn", "VPN"}, {"share", "Scherm delen"}, {"display", "Beeldscherm"}, {"project", "Projecteren"},
        {"power", "Energieverbruik"}, {"spatial", "Ruimtelijk geluid"}, {"rotation", "Draaivergrendeling"}};
    return names.value(id, id);
}

QWidget *makeSubHeader(const QString &title, QStackedWidget *stack, QWidget *parent, QWidget *rightWidget = nullptr)
{
    auto *hdr = new QWidget(parent);
    auto *hl = new QHBoxLayout(hdr);
    hl->setContentsMargins(0, 0, 0, 8);
    auto *back = new QPushButton("\u2190", hdr);
    back->setFixedSize(32, 32);
    back->setFocusPolicy(Qt::NoFocus);
    back->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; font-size: 16px; }"
                        "QPushButton:hover { background: rgba(128,128,128,40); }");
    QObject::connect(back, &QPushButton::clicked, stack, [stack] { stack->setCurrentIndex(0); });
    auto *lbl = new QLabel(QString("<b>%1</b>").arg(title), hdr);
    lbl->setStyleSheet("font-size: 15px; background: transparent;");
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
// 1. QuickSettingsPopup (Windows 11 quick settings: paged 3x2 tiles + subpages)
// ============================================================================
namespace {

constexpr int kQsWidth = 376;
constexpr int kQsBaseHeight = 324;   // main page without the media card
constexpr int kQsBodySpacing = 12;
constexpr int kQsTilesPerPage = 6;   // 3 columns x 2 rows, like Windows 11
constexpr int kQsTileWidth = 104;
constexpr int kQsTileHeight = 48;
constexpr int kQsArrowWidth = 32;
constexpr int kQsTileSpacing = 8;
constexpr int kQsTilePageHeight = 150;

// All Quick Settings colours in one place (Windows 11 light / dark).
QString quickSettingsStyle(bool dark)
{
    QString css = QStringLiteral(
        "QWidget#qsRoot { background: transparent; border: none; }"
        "QLabel { color: {text}; background: transparent; }"
        "QLabel#qsTileLabel { font-size: 12px; }"
        "QWidget#qsFooter { background-color: {footerBg}; border-top: 1px solid {footerLine};"
        "  border-bottom-left-radius: 7px; border-bottom-right-radius: 7px; }"
        "QPushButton#qsLink { color: {text}; background: transparent; border: none; font-size: 12px;"
        "  padding: 6px 8px; border-radius: 4px; text-align: left; }"
        "QPushButton#qsLink:hover { background: {hover}; }"
        "QPushButton#qsFooterBtn, QPushButton#qsBattery, QPushButton#qsMixer { color: {text}; background: transparent;"
        "  border: none; border-radius: 4px; font-size: 12px; padding: 0px 6px; }"
        "QPushButton#qsFooterBtn:hover, QPushButton#qsBattery:hover, QPushButton#qsMixer:hover { background: {hover}; }"
        "QPushButton#qsTile { background: {tileBg}; color: {text}; border: 1px solid {tileBorder};"
        "  border-bottom-color: {tileBorderBottom}; border-radius: 5px; }"
        "QPushButton#qsTile:hover { background: {tileHover}; }"
        "QPushButton#qsTile[split=\"true\"] { border-right: none; border-top-right-radius: 0px; border-bottom-right-radius: 0px; }"
        "QPushButton#qsArrow { background: {tileBg}; color: {text}; border: 1px solid {tileBorder};"
        "  border-bottom-color: {tileBorderBottom}; border-left: 1px solid {divider};"
        "  border-top-left-radius: 0px; border-bottom-left-radius: 0px;"
        "  border-top-right-radius: 5px; border-bottom-right-radius: 5px; font-size: 16px; padding-bottom: 2px; }"
        "QPushButton#qsArrow:hover { background: {tileHover}; }"
        "QPushButton#qsTile[active=\"true\"], QPushButton#qsArrow[active=\"true\"] {"
        "  background: {accent}; color: {accentText}; border-color: {accent}; }"
        "QPushButton#qsTile[active=\"true\"]:hover, QPushButton#qsArrow[active=\"true\"]:hover {"
        "  background: {accentHover}; border-color: {accentHover}; }"
        "QPushButton#qsArrow[active=\"true\"] { border-left: 1px solid {accentDivider}; }"
        "QPushButton#qsPageDot { background: {dot}; border: none; border-radius: 3px; margin: 4px; }"
        "QPushButton#qsPageDot[current=\"true\"] { background: {dotCurrent}; }"
        // Keyboard focus: 2 px rounded focus rectangle like Windows 11. Tiles and dots use
        // Qt::TabFocus, so a mouse click never shows the ring.
        "QPushButton#qsTile:focus, QPushButton#qsArrow:focus { border: 2px solid {focusRing}; }"
        "QPushButton#qsTile[split=\"true\"]:focus { border-right: none; }"
        "QPushButton#qsPageDot:focus { border: 2px solid {focusRing}; border-radius: 5px; margin: 2px; }");
    const QList<QPair<QString, QString>> vars = {
        {QStringLiteral("{text}"), dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a")},
        {QStringLiteral("{footerBg}"), dark ? QStringLiteral("#1c1c1c") : QStringLiteral("#e9e9e9")},
        {QStringLiteral("{footerLine}"), dark ? QStringLiteral("#2e2e2e") : QStringLiteral("#dcdcdc")},
        {QStringLiteral("{hover}"), dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)")},
        {QStringLiteral("{tileBg}"), dark ? QStringLiteral("#2d2d2d") : QStringLiteral("#fbfbfb")},
        {QStringLiteral("{tileHover}"), dark ? QStringLiteral("#353535") : QStringLiteral("#f5f5f5")},
        {QStringLiteral("{tileBorder}"), dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5")},
        {QStringLiteral("{tileBorderBottom}"), dark ? QStringLiteral("#333333") : QStringLiteral("#d0d0d0")},
        {QStringLiteral("{divider}"), dark ? QStringLiteral("#424242") : QStringLiteral("#e0e0e0")},
        {QStringLiteral("{accentHover}"), dark ? QStringLiteral("#5ab9e6") : QStringLiteral("#1a6fbf")},
        {QStringLiteral("{accentText}"), dark ? QStringLiteral("#000000") : QStringLiteral("#ffffff")},
        {QStringLiteral("{accentDivider}"), dark ? QStringLiteral("rgba(0,0,0,60)") : QStringLiteral("rgba(255,255,255,90)")},
        {QStringLiteral("{accent}"), dark ? QStringLiteral("#60cdff") : QStringLiteral("#005fb8")},
        {QStringLiteral("{dotCurrent}"), dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a")},
        {QStringLiteral("{dot}"), dark ? QStringLiteral("#7a7a7a") : QStringLiteral("#9a9a9a")},
        {QStringLiteral("{focusRing}"), dark ? QStringLiteral("#ffffff") : QStringLiteral("#000000")},
    };
    for (const auto &v : vars)
        css.replace(v.first, v.second);
    return css;
}

// Icon ink on a quick settings tile: white/black on the accent, normal text colour otherwise.
QColor quickTileInk(bool active, bool dark)
{
    if (active)
        return dark ? QColor("#000000") : QColor("#ffffff");
    return dark ? QColor("#ffffff") : QColor("#1a1a1a");
}

// Charge of the system battery in percent, or -1 when there is none (desktop PC / VM).
int readBatteryPercent()
{
    const QDir psDir(QStringLiteral("/sys/class/power_supply"));
    const QStringList entries = psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &entry : entries) {
        auto readValue = [&psDir, &entry](const QString &name) {
            QFile f(psDir.filePath(entry + QLatin1Char('/') + name));
            if (!f.open(QIODevice::ReadOnly))
                return QString();
            return QString::fromUtf8(f.readAll()).trimmed();
        };
        if (readValue(QStringLiteral("type")) != QLatin1String("Battery"))
            continue;
        // Mice and keyboards report scope "Device"; only the system battery counts
        if (readValue(QStringLiteral("scope")) == QLatin1String("Device"))
            continue;
        bool ok = false;
        const int pct = readValue(QStringLiteral("capacity")).toInt(&ok);
        if (ok)
            return qBound(0, pct, 100);
    }
    return -1;
}

} // namespace

QuickSettingsPopup::QuickSettingsPopup(QWidget *parent)
    : QWidget(parent)
    , m_stack(new QStackedWidget(this))
    , m_gridPages(new QStackedWidget(this))
{
    setFixedSize(kQsWidth, kQsBaseHeight);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("qsRoot");
    setStyleSheet(quickSettingsStyle(false));

    auto *outer = new QVBoxLayout(this);
    // 1 px inset keeps the hairline border visible around the footer
    outer->setContentsMargins(1, 1, 1, 1);
    outer->setSpacing(0);

    m_stack->addWidget(buildMainPage());             // 0
    m_stack->addWidget(buildWifiSubpage());          // 1
    m_stack->addWidget(buildBluetoothSubpage());     // 2
    m_stack->addWidget(buildAccessibilitySubpage()); // 3
    m_stack->addWidget(buildPowerSubpage());         // 4
    m_stack->addWidget(buildSoundOutputSubpage());   // 5
    m_stack->addWidget(buildVpnSubpage());           // 6
    m_stack->addWidget(buildTileEditorSubpage());    // 7
    m_stack->addWidget(buildProjectSubpage());       // 8

    outer->addWidget(m_stack, 1);
    connect(m_stack, &QStackedWidget::currentChanged, this, [this](int) { fitHeightToPage(); });
    refreshBattery();
    FluentFont::retint(this, m_dark);
    fitHeightToPage();
}

void QuickSettingsPopup::resetToMain()
{
    m_stack->setCurrentIndex(0);
    syncSystemState();
    refreshMediaControls();
    refreshBattery();
    fitHeightToPage();
    // Re-read the real volume (async, never blocks showing the popup)
    if (auto *vol = findChild<QSlider *>("qsVolumeSlider")) {
        if (SystemVolume::availableTool() != SystemVolume::Tool::None) {
            QPointer<QSlider> guard(vol);
            SystemVolume::query(this, [guard](int pct) {
                if (!guard || pct < 0) return;
                const QSignalBlocker block(guard);
                guard->setValue(qMin(pct, guard->maximum()));
                guard->setEnabled(true);
            });
        }
    }
}

QStringList QuickSettingsPopup::visibleTileIds() const
{
    QStringList out;
    for (const QString &id : m_tileOrder) {
        if (!m_hiddenTiles.contains(id)) out << id;
    }
    return out;
}

void QuickSettingsPopup::setTileHidden(const QString &id, bool hidden)
{
    if (hidden && !m_hiddenTiles.contains(id)) m_hiddenTiles << id;
    else if (!hidden) m_hiddenTiles.removeAll(id);
    QSettings("Arento", "ArentoOS").setValue("quicksettings/hiddenTiles", m_hiddenTiles);
    rebuildScrollableTiles();
}

bool QuickSettingsPopup::moveTile(const QString &id, int delta)
{
    const int idx = m_tileOrder.indexOf(id);
    const int next = idx + delta;
    if (idx < 0 || next < 0 || next >= m_tileOrder.size())
        return false;
    m_tileOrder.move(idx, next);
    QSettings("Arento", "ArentoOS").setValue("quicksettings/tileOrder", m_tileOrder);
    rebuildScrollableTiles();
    return true;
}

void QuickSettingsPopup::paintEvent(QPaintEvent *)
{
    // Windows 11 flyout: neutral (untinted) surface, 8 px corners, hairline border
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(m_dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 30), 1.0));
    p.setBrush(m_dark ? QColor(0x24, 0x24, 0x24) : QColor(0xf2, 0xf2, 0xf2));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8.0, 8.0);
}

bool QuickSettingsPopup::eventFilter(QObject *watched, QEvent *event)
{
    // Mouse wheel over the tiles flips between tile pages (like Windows 11)
    if (watched == m_gridPages && event->type() == QEvent::Wheel && m_gridPages->count() > 1) {
        const auto *we = static_cast<QWheelEvent *>(event);
        const int dy = we->angleDelta().y();
        if (dy != 0) {
            showTilePage(m_gridPages->currentIndex() + (dy < 0 ? 1 : -1));
            return true;
        }
    }
    // Keyboard access to the tile pages (tiles, ">" parts and page dots are filtered)
    auto *button = qobject_cast<QPushButton *>(watched);
    if (button && m_gridPages && !m_rebuildingTiles) {
        const bool isDot = button->objectName() == QLatin1String("qsPageDot");
        const int tilePage = isDot ? -1 : tilePageOf(button);
        if (tilePage >= 0 && event->type() == QEvent::FocusIn) {
            // A tile on a hidden page received focus: show that page
            if (tilePage != m_gridPages->currentIndex())
                showTilePage(tilePage);
        } else if ((isDot || tilePage >= 0) && event->type() == QEvent::KeyPress) {
            const auto *ke = static_cast<QKeyEvent *>(event);
            const int current = m_gridPages->currentIndex();
            int target = current;
            switch (ke->key()) {
            case Qt::Key_PageUp:
                target = current - 1;
                break;
            case Qt::Key_PageDown:
                target = current + 1;
                break;
            case Qt::Key_Up:
            case Qt::Key_Left:
                if (isDot)
                    target = current - 1;
                break;
            case Qt::Key_Down:
            case Qt::Key_Right:
                if (isDot)
                    target = current + 1;
                break;
            default:
                break;
            }
            if (target != current && target >= 0 && target < m_gridPages->count()) {
                showTilePage(target);
                focusTilePage(target, isDot);
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

int QuickSettingsPopup::tilePageOf(const QWidget *widget) const
{
    if (!m_gridPages)
        return -1;
    for (const QWidget *w = widget; w; w = w->parentWidget()) {
        if (w->parentWidget() == m_gridPages)
            return m_gridPages->indexOf(w);
    }
    return -1;
}

void QuickSettingsPopup::focusTilePage(int index, bool focusDot)
{
    if (focusDot && m_pageDotsBox) {
        const auto dots = m_pageDotsBox->findChildren<QPushButton *>(QStringLiteral("qsPageDot"));
        for (QPushButton *d : dots) {
            if (d->property("pageIndex").toInt() == index) {
                d->setFocus(Qt::TabFocusReason);
                return;
            }
        }
    }
    if (QWidget *page = m_gridPages ? m_gridPages->widget(index) : nullptr) {
        const auto tiles = page->findChildren<QPushButton *>(QStringLiteral("qsTile"));
        if (!tiles.isEmpty())
            tiles.first()->setFocus(Qt::TabFocusReason);
    }
}

void QuickSettingsPopup::showTilePage(int index)
{
    if (!m_gridPages || m_gridPages->count() == 0)
        return;
    const int idx = qBound(0, index, m_gridPages->count() - 1);
    m_gridPages->setCurrentIndex(idx);
    if (!m_pageDotsBox)
        return;
    const auto dots = m_pageDotsBox->findChildren<QPushButton *>(QStringLiteral("qsPageDot"));
    for (QPushButton *d : dots) {
        d->setProperty("current", d->property("pageIndex").toInt() == idx);
        d->style()->unpolish(d);
        d->style()->polish(d);
        d->update();
    }
}

void QuickSettingsPopup::refreshBattery()
{
    if (!m_batteryBtn)
        return;
    const int pct = readBatteryPercent();
    m_batteryBtn->setVisible(pct >= 0);
    if (pct < 0)
        return;
    m_batteryBtn->setText(QStringLiteral(" %1%").arg(pct));
    m_batteryBtn->setAccessibleName(QStringLiteral("Batterij: %1%").arg(pct));
    m_batteryBtn->setToolTip(QStringLiteral("Batterij: %1%").arg(pct));
}

void QuickSettingsPopup::fitHeightToPage()
{
    QWidget *page = m_stack ? m_stack->currentWidget() : nullptr;
    int h = kQsBaseHeight;
    if (page && m_stack->currentIndex() == 0) {
        if (m_mediaCard && !m_mediaCard->isHidden())
            h += m_mediaCard->sizeHint().height() + kQsBodySpacing;
    } else if (page) {
        // Settle the page layout first so freshly added (and explicitly shown) rows count
        if (QLayout *pl = page->layout())
            pl->activate();
        h = qMax(h, page->minimumSizeHint().height() + 2);
    }
    if (h == height())
        return;
    // Grow upwards: the popup sits right above the taskbar
    const int bottom = y() + height();
    setFixedHeight(h);
    if (isVisible()) {
        move(x(), bottom - h);
        PopupHost::syncPlacement(this);
    }
}

void QuickSettingsPopup::refreshMediaControls()
{
    if (!m_mediaCard || !m_mediaTitle || !m_mediaSub)
        return;
    // All D-Bus traffic is asynchronous: a hanging MPRIS player must never freeze the shell
    const int generation = ++m_mediaGeneration;
    const QDBusMessage list = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ListNames"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(list, 2000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *call) {
        call->deleteLater();
        if (generation != m_mediaGeneration)
            return; // a newer refresh is under way
        const QDBusPendingReply<QStringList> names = *call;
        QString service;
        if (!names.isError()) {
            for (const QString &svc : names.value()) {
                if (svc.startsWith("org.mpris.MediaPlayer2.")) {
                    service = svc;
                    break;
                }
            }
        }
        if (service.isEmpty()) {
            m_activeMediaService.clear();
            m_mediaCard->hide();
            fitHeightToPage();
            return;
        }
        // Show the card at once (player name) and fill in the track when the player answers
        if (service != m_activeMediaService || m_mediaCard->isHidden()) {
            m_activeMediaService = service;
            showMediaInfo(service.section('.', 3), "Actieve mediaspeler");
        }
        QDBusMessage get = QDBusMessage::createMethodCall(
            service, QStringLiteral("/org/mpris/MediaPlayer2"),
            QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Get"));
        get << QStringLiteral("org.mpris.MediaPlayer2.Player") << QStringLiteral("Metadata");
        auto *meta = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(get, 2000), this);
        connect(meta, &QDBusPendingCallWatcher::finished, this, [this, generation, service](QDBusPendingCallWatcher *reply) {
            reply->deleteLater();
            if (generation != m_mediaGeneration)
                return;
            const QDBusPendingReply<QDBusVariant> value = *reply;
            if (value.isError())
                return;
            QString title = service.section('.', 3);
            QString artist = "Actieve mediaspeler";
            const QVariantMap map = qdbus_cast<QVariantMap>(value.value().variant());
            if (!map.value("xesam:title").toString().isEmpty())
                title = map.value("xesam:title").toString();
            const QStringList artists = map.value("xesam:artist").toStringList();
            if (!artists.isEmpty())
                artist = artists.join(", ");
            showMediaInfo(title, artist);
        });
    });
}

void QuickSettingsPopup::showMediaInfo(const QString &title, const QString &artist)
{
    m_mediaTitle->setText("<b>" + title.left(34).toHtmlEscaped() + "</b>");
    m_mediaSub->setTextFormat(Qt::PlainText);
    m_mediaSub->setText(artist.left(38));
    m_mediaCard->show();
    fitHeightToPage();
}

QWidget *QuickSettingsPopup::buildMainPage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    auto *body = new QWidget(page);
    auto *bl = new QVBoxLayout(body);
    bl->setContentsMargins(16, 16, 12, 14);
    bl->setSpacing(kQsBodySpacing);

    // Live MPRIS2 Media Controls Card (shown automatically when Spotify / Zen / VLC plays)
    m_mediaCard = new QWidget(body);
    m_mediaCard->setStyleSheet("QWidget { background: rgba(0,103,192,20); border: 1px solid rgba(0,103,192,50); border-radius: 8px; }");
    auto *mhl = new QHBoxLayout(m_mediaCard);
    mhl->setContentsMargins(10, 8, 10, 8);
    mhl->setSpacing(6);
    auto *mInfo = new QVBoxLayout();
    mInfo->setSpacing(1);
    m_mediaTitle = new QLabel("<b>Media</b>", m_mediaCard);
    m_mediaTitle->setStyleSheet("font-size: 12px; border: none; background: transparent;");
    m_mediaSub = new QLabel("", m_mediaCard);
    m_mediaSub->setStyleSheet("font-size: 10px; color: #71717a; border: none; background: transparent;");
    mInfo->addWidget(m_mediaTitle);
    mInfo->addWidget(m_mediaSub);
    mhl->addLayout(mInfo, 1);

    auto makeMediaBtn = [&](const QString &sym, const QString &method) {
        auto *b = new QPushButton(m_mediaCard);
        b->setIcon(WinIcons::fluentGlyph(sym, 16, palette().color(QPalette::ButtonText)));
        b->setAccessibleName(method == "Previous" ? "Vorige" : method == "Next" ? "Volgende" : "Afspelen of pauzeren");
        b->setFixedSize(28, 28);
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet("QPushButton { background: transparent; border: none; border-radius: 6px; font-size: 13px; }"
                         "QPushButton:hover { background: rgba(128,128,128,35); }");
        connect(b, &QPushButton::clicked, this, [this, method] {
            if (m_activeMediaService.isEmpty()) return;
            // No QDBusInterface here: its constructor introspects the player synchronously
            QDBusConnection::sessionBus().asyncCall(QDBusMessage::createMethodCall(
                m_activeMediaService, QStringLiteral("/org/mpris/MediaPlayer2"),
                QStringLiteral("org.mpris.MediaPlayer2.Player"), method));
            QTimer::singleShot(250, this, &QuickSettingsPopup::refreshMediaControls);
        });
        return b;
    };
    mhl->addWidget(makeMediaBtn("previous", "Previous"));
    mhl->addWidget(makeMediaBtn("play", "PlayPause"));
    mhl->addWidget(makeMediaBtn("next", "Next"));
    m_mediaCard->hide();
    bl->addWidget(m_mediaCard);

    // Windows 11 24H2 tile grid: pages of 3x2 tiles (customizable order + add/remove + VPN +
    // Live Captions), page dots on the right, no scrollbar
    const QStringList defaultOrder = {
        "wifi", "bluetooth", "airplane", "nightlight", "hotspot", "accessibility",
        "captions", "vpn", "share", "project", "power", "spatial", "rotation"
    };
    QSettings qsCfg("Arento", "ArentoOS");
    m_tileOrder = qsCfg.value("quicksettings/tileOrder", defaultOrder).toStringList();
    for (const QString &id : defaultOrder) {
        if (!m_tileOrder.contains(id)) m_tileOrder << id;
    }
    for (int i = m_tileOrder.size() - 1; i >= 0; --i) {
        const QString &id = m_tileOrder.at(i);
        // Unknown ids come from older versions; projection needs xrandr (X11)
        if (!defaultOrder.contains(id) || (id == QLatin1String("project") && !DisplayBackend::isX11()))
            m_tileOrder.removeAt(i);
    }
    m_hiddenTiles = qsCfg.value("quicksettings/hiddenTiles").toStringList();

    auto *tileArea = new QWidget(body);
    tileArea->setObjectName("qsTileArea");
    auto *tal = new QHBoxLayout(tileArea);
    tal->setContentsMargins(0, 0, 0, 0);
    tal->setSpacing(4);
    m_gridPages->setParent(tileArea);
    m_gridPages->setObjectName("qsTilePages");
    m_gridPages->setFixedHeight(kQsTilePageHeight);
    m_gridPages->installEventFilter(this);
    tal->addWidget(m_gridPages, 1);
    m_pageDotsBox = new QWidget(tileArea);
    m_pageDotsBox->setObjectName("qsPageDots");
    m_pageDotsBox->setFixedWidth(14);
    QSizePolicy dotsPolicy = m_pageDotsBox->sizePolicy();
    dotsPolicy.setRetainSizeWhenHidden(true);
    m_pageDotsBox->setSizePolicy(dotsPolicy);
    tal->addWidget(m_pageDotsBox);
    rebuildScrollableTiles();
    bl->addWidget(tileArea);
    bl->addSpacing(4);

    // Brightness slider (systemd-logind SetBrightness D-Bus + xrandr fallback)
    auto *brRow = new QHBoxLayout;
    brRow->setSpacing(8);
    auto *brIco = new QLabel("☀", body);
    brIco->setFixedSize(22, 32);
    brIco->setAlignment(Qt::AlignCenter);
    FluentFont::tag(brIco, QStringLiteral("brightness"), 18);
    auto *brSlider = new QSlider(Qt::Horizontal, body);
    brSlider->setObjectName("qsBrightnessSlider");
    brSlider->setRange(15, 100);
    brSlider->setValue(QSettings("Arento", "ArentoOS").value("display/brightness", 100).toInt());
    brSlider->setAccessibleName("Schermhelderheid");
    if (!SysBackends::hasBacklight())
        brSlider->setToolTip("Dit scherm regelt zijn lamp zelf. De schuifregelaar maakt het beeld donkerder.");
    connect(brSlider, &QSlider::valueChanged, this, [](int v) {
        QSettings("Arento", "ArentoOS").setValue("display/brightness", v);
        SysBackends::setBacklightBrightness(v);
    });
    brRow->addWidget(brIco);
    brRow->addWidget(brSlider, 1);
    brRow->addSpacing(44 + 8); // line up with the volume slider (mixer button on its right)
    bl->addLayout(brRow);

    // Volume slider + sound output button (>)
    auto *volRow = new QHBoxLayout;
    volRow->setSpacing(8);
    auto *volIco = new QLabel(body);
    volIco->setFixedSize(22, 32);
    volIco->setAlignment(Qt::AlignCenter);
    volIco->setPixmap(WinIcons::volume(18).pixmap(18, 18));
    FluentFont::tag(volIco, QStringLiteral("volume"), 18);
    auto *volSlider = new QSlider(Qt::Horizontal, body);
    volSlider->setRange(0, 100);
    volSlider->setAccessibleName("Volume");
    volSlider->setObjectName("qsVolumeSlider");
    SystemVolume::bindSlider(volSlider);
    auto *mixerBtn = new QPushButton(" ›", body);
    mixerBtn->setObjectName("qsMixer");
    mixerBtn->setIcon(WinIcons::soundMixer(18));
    mixerBtn->setIconSize(QSize(16, 16));
    FluentFont::tag(mixerBtn, QStringLiteral("sound_mixer"), 16);
    mixerBtn->setFixedSize(44, 32);
    mixerBtn->setFocusPolicy(Qt::NoFocus);
    mixerBtn->setAccessibleName("Geluidsuitvoer kiezen");
    mixerBtn->setToolTip("Geluidsuitvoer kiezen (Win+Ctrl+V)");
    connect(mixerBtn, &QPushButton::clicked, this, [this] { refreshSoundMixer(); m_stack->setCurrentIndex(5); });
    volRow->addWidget(volIco);
    volRow->addWidget(volSlider, 1);
    volRow->addWidget(mixerBtn);
    bl->addLayout(volRow);
    bl->addStretch(1);

    // Footer bar: battery percentage on the left, edit (pencil) and settings (gear) on the right
    auto *footer = new QWidget(page);
    footer->setObjectName("qsFooter");
    footer->setFixedHeight(48);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    fl->setSpacing(4);

    m_batteryBtn = new QPushButton(footer);
    m_batteryBtn->setObjectName("qsBattery");
    m_batteryBtn->setFocusPolicy(Qt::NoFocus);
    m_batteryBtn->setFixedHeight(34);
    m_batteryBtn->setIcon(WinIcons::battery(16));
    m_batteryBtn->setIconSize(QSize(16, 16));
    FluentFont::tag(m_batteryBtn, QStringLiteral("battery"), 16);
    m_batteryBtn->hide();
    connect(m_batteryBtn, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(4); });
    fl->addWidget(m_batteryBtn);
    fl->addStretch();

    auto *reorderBtn = new QPushButton(footer);
    reorderBtn->setObjectName("qsFooterBtn");
    reorderBtn->setFocusPolicy(Qt::NoFocus);
    reorderBtn->setFixedSize(34, 34);
    reorderBtn->setAccessibleName("Snelle instellingen bewerken");
    reorderBtn->setToolTip("Snelle instellingen bewerken");
    // Without the icon font the pencil falls back to a text glyph
    if (!FluentFont::tag(reorderBtn, QStringLiteral("edit"), 16))
        reorderBtn->setText(QStringLiteral("✎"));
    connect(reorderBtn, &QPushButton::clicked, this, [this] {
        m_stack->setCurrentIndex(7);
    });
    fl->addWidget(reorderBtn);

    auto *gear = new QPushButton(footer);
    gear->setObjectName("qsFooterBtn");
    gear->setIcon(WinIcons::settings(18));
    gear->setIconSize(QSize(16, 16));
    FluentFont::tag(gear, QStringLiteral("settings"), 16);
    gear->setAccessibleName("Alle instellingen");
    gear->setToolTip("Alle instellingen");
    gear->setFixedSize(34, 34);
    gear->setFocusPolicy(Qt::NoFocus);
    connect(gear, &QPushButton::clicked, this, &QuickSettingsPopup::openSettingsRequested);
    fl->addWidget(gear);

    outer->addWidget(body, 1);
    outer->addWidget(footer);
    return page;
}

void QuickSettingsPopup::setTileState(const QString &id, bool active)
{
    m_tileActive.insert(id, active);
    const auto apply = m_tileApply.value(id);
    if (apply)
        apply(active);
}

void QuickSettingsPopup::setOverlayState(bool magnifierOpen, bool captionsOpen)
{
    m_magnifierOpen = magnifierOpen;
    setTileState("captions", captionsOpen);
    syncSubpageSwitches();
}

void QuickSettingsPopup::syncSubpageSwitches()
{
    auto set = [this](const char *id, bool on) {
        if (QPushButton *sw = m_switches.value(QLatin1String(id)))
            sw->setChecked(on); // "clicked" is not emitted, so no action runs
    };
    set("magnifier", m_magnifierOpen);
    set("screenReader", Accessibility::screenReaderEnabled());
    // Checked on every opening: Orca may have been installed meanwhile
    if (QPushButton *sw = m_switches.value(QStringLiteral("screenReader"))) {
        const bool available = Accessibility::screenReaderAvailable();
        sw->setEnabled(available);
        sw->setToolTip(available ? QString() : QStringLiteral("Verteller heeft het pakket 'orca' nodig."));
    }
    set("colorFilter", Accessibility::colorFilterEnabled());
    set("captions", tileActive("captions"));
    set("monoAudio", Accessibility::monoAudioEnabled());
    if (m_switches.contains(QStringLiteral("stickyKeys")))
        set("stickyKeys", Accessibility::stickyKeysEnabled());
    set("saver", SysBackends::powerSaverEnabled());
}

void QuickSettingsPopup::syncSystemState()
{
    setTileState("power", SysBackends::powerSaverEnabled());
    syncSubpageSwitches();
    setTileState("nightlight", SysBackends::nightLightEnabled());
    const QHash<QString, int> gen = m_actionGen;
    AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-t", "-f", "WIFI,WWAN", "radio"}, this,
                   [this, gen](int code, const QString &out, const QString &) {
        bool wifi = false, wwan = false;
        if (code != 0 || !SysBackends::parseNmcliRadio(out, &wifi, &wwan))
            return;
        const bool wifiFresh = gen.value("wifi") == m_actionGen.value("wifi");
        if (wifiFresh)
            setTileState("wifi", wifi);
        if (wifiFresh && gen.value("airplane") == m_actionGen.value("airplane")
            && (SysBackends::radioHardwarePresent("wifi") || SysBackends::radioHardwarePresent("bluetooth")))
            setTileState("airplane", !wifi && !wwan);
    }, 3000);
    AsyncProc::run("env", {"LC_ALL=C", "bluetoothctl", "show"}, this,
                   [this, gen](int code, const QString &out, const QString &) {
        if (gen.value("bluetooth") == m_actionGen.value("bluetooth") && code == 0)
            setTileState("bluetooth", out.contains(QLatin1String("Powered: yes")));
    }, 3000);
    SysBackends::queryHotspot(this, [this, gen](bool ok, const QString &uuid) {
        if (ok && gen.value("hotspot") == m_actionGen.value("hotspot"))
            setTileState("hotspot", !uuid.isEmpty());
    });
}

void QuickSettingsPopup::toggleHotspot(bool on)
{
    SysBackends::setHotspot(on, this, [this, on](bool ok) {
        if (!ok)
            setTileState("hotspot", !on); // no adapter or no permission
        else if (on)
            setTileState("wifi", true);
    });
}

static void showListRowsNow(QWidget *box);

QWidget *QuickSettingsPopup::buildProjectSubpage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(14, 14, 14, 14);
    vl->setSpacing(8);
    auto *back = new QPushButton("\u2190  Projecteren", page);
    back->setObjectName("qsLink");
    connect(back, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    vl->addWidget(back, 0, Qt::AlignLeft);
    m_projectListBox = new QWidget(page);
    new QVBoxLayout(m_projectListBox);
    vl->addWidget(m_projectListBox, 1);
    return page;
}

void QuickSettingsPopup::showProjectPage()
{
    refreshProjectList();
    m_stack->setCurrentIndex(8);
}

void QuickSettingsPopup::refreshProjectList()
{
    if (!m_projectListBox) return;
    auto *vl = qobject_cast<QVBoxLayout *>(m_projectListBox->layout());
    if (!vl) return;
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
    const int generation = ++m_projectGen;
    AsyncProc::run("xrandr", {"--query"}, m_projectListBox,
                   [this, vl, generation](int code, const QString &out, const QString &) {
        if (generation != m_projectGen)
            return;
        const QStringList outputs = code == 0 ? SysBackends::parseConnectedOutputs(out) : QStringList();
        if (outputs.size() < 2) {
            auto *lbl = new QLabel("Geen tweede beeldscherm gevonden. Sluit een scherm aan om te projecteren.",
                                   m_projectListBox);
            lbl->setWordWrap(true);
            vl->addWidget(lbl);
        } else {
            const QList<QPair<QString, SysBackends::Projection>> modes = {
                {"Alleen pc-scherm", SysBackends::Projection::PcOnly},
                {"Dupliceren", SysBackends::Projection::Duplicate},
                {"Uitbreiden", SysBackends::Projection::Extend},
                {"Alleen tweede scherm", SysBackends::Projection::SecondOnly},
            };
            for (const auto &mode : modes) {
                auto *b = new QPushButton(mode.first, m_projectListBox);
                b->setObjectName("qsLink");
                const QStringList args = SysBackends::projectionArgs(mode.second, outputs);
                connect(b, &QPushButton::clicked, this, [this, args] {
                    QProcess::startDetached("xrandr", args);
                    m_stack->setCurrentIndex(0);
                });
                vl->addWidget(b);
            }
        }
        vl->addStretch();
        showListRowsNow(m_projectListBox);
        fitHeightToPage();
    }, 4000);
}

void QuickSettingsPopup::setNightLight(bool on)
{
    SysBackends::setNightLight(on);
}

// Widgets added to a layout of a visible parent are only shown via a queued call, so until
// then they are hidden and minimumSizeHint() ignores them. Show the rows now (unless one was
// hidden on purpose) and activate the list layout, so fitHeightToPage() measures the real list.
static void showListRowsNow(QWidget *box)
{
    QLayout *l = box ? box->layout() : nullptr;
    if (!l)
        return;
    for (int i = 0; i < l->count(); ++i) {
        QWidget *w = l->itemAt(i)->widget();
        if (w && !w->testAttribute(Qt::WA_WState_ExplicitShowHide))
            w->show();
    }
    l->activate();
}

// Removes every row of a list layout
static void clearRows(QLayout *l)
{
    while (QLayoutItem *it = l->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }
}

// Placeholder while a list is loading; a filled list stays visible until the new result arrives
static void showLoadingRow(QWidget *box, const QString &text)
{
    if (!box->layout() || box->layout()->count() > 0)
        return;
    auto *loading = new QLabel(text, box);
    loading->setStyleSheet("color: #71717a; font-size: 12px; padding: 6px;");
    box->layout()->addWidget(loading);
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
    auto *loading = new QLabel("Wi-Fi-netwerken scannen...", m_wifiListBox);
    loading->setStyleSheet("color: #71717a; font-size: 12px; padding: 6px;");
    vl->addWidget(loading);

    QPointer<QuickSettingsPopup> self(this);
    QPointer<QWidget> safeBox(m_wifiListBox);
    SysBackends::scanWifiAsync(this, [self, safeBox](const QList<SysBackends::WifiEntry> &nets) {
        if (!self || !safeBox) return;
        auto *vl2 = qobject_cast<QVBoxLayout *>(safeBox->layout());
        if (!vl2) return;
        while (QLayoutItem *it = vl2->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        int count = 0;
        for (const auto &w : nets) {
            const QString tag = w.inUse ? "  \u2713" : "";
            auto *btn = new QPushButton(QString("  %1   (%2%)%3").arg(w.ssid).arg(w.signal).arg(tag), safeBox);
            btn->setIcon(WinIcons::network(16));
            btn->setStyleSheet(quickListButtonStyle(self->m_dark));
            QObject::connect(btn, &QPushButton::clicked, self, [self, ssid = w.ssid] {
                bool ok = false;
                const QString pw = QInputDialog::getText(self, "Wi-Fi verbinden",
                    QString("Wachtwoord voor %1:").arg(ssid), QLineEdit::Password, QString(), &ok);
                if (ok) {
                    SysBackends::connectWifiWithSecret(ssid, pw, false);
                }
            });
            vl2->addWidget(btn);
            if (++count >= 6) break;
        }
        if (count == 0) {
            auto *lbl = new QLabel("Bekabeld netwerk actief (geen Wi-Fi-adapter gedetecteerd).", safeBox);
            lbl->setWordWrap(true);
            lbl->setStyleSheet("color: #52525b; font-size: 12px; padding: 6px;");
            vl2->addWidget(lbl);
        }
        vl2->addStretch();
        // The page has no scroll area: grow the popup now that the list is filled
        showListRowsNow(safeBox);
        self->fitHeightToPage();
    });
}

void QuickSettingsPopup::refreshBluetoothList()
{
    if (!m_btListBox)
        return;
    showLoadingRow(m_btListBox, "Bluetooth-apparaten zoeken...");
    SysBackends::listBluezDevicesAsync(this, [this](const QList<SysBackends::BluetoothDevice> &devs) {
        fillBluetoothList(devs);
    });
}

void QuickSettingsPopup::fillBluetoothList(const QList<SysBackends::BluetoothDevice> &devs)
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_btListBox->layout());
    if (!vl)
        return;
    clearRows(vl);
    m_btListBox->setProperty("deviceSignature", bluetoothSignature(devs));
    int count = 0;
    for (const auto &d : devs) {
        const QString bat = d.batteryPct >= 0 ? QString("  •  %1%").arg(d.batteryPct) : "";
        const QString st = d.connected ? " [Verbonden]" : "";
        auto *b = new QPushButton(QString("  %1%2%3").arg(d.name, bat, st), m_btListBox);
        b->setIcon(WinIcons::bluetooth(16));
        b->setStyleSheet(quickListButtonStyle(m_dark));
        connect(b, &QPushButton::clicked, this, [this, d] {
            if (!d.paired) SysBackends::bluezPairWithPinConfirm(d, this);
            else SysBackends::bluezConnect(d.objectPath, !d.connected);
            // The result arrives asynchronously: show it
            QTimer::singleShot(2000, this, &QuickSettingsPopup::refreshBluetoothList);
        });
        vl->addWidget(b);
        if (++count >= 6) break;
    }
    if (count == 0) {
        auto *lbl = new QLabel("Er zijn geen gekoppelde Bluetooth-apparaten.", m_btListBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #52525b; font-size: 12px; padding: 6px;");
        vl->addWidget(lbl);
    }
    vl->addStretch();
    // Also needed when the list is refreshed while the page is already open
    showListRowsNow(m_btListBox);
    fitHeightToPage();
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
    // While the page is open, pick up scan / pair / connect results by itself
    auto *btPoll = new QTimer(m_btListBox);
    btPoll->setInterval(3000);
    connect(btPoll, &QTimer::timeout, this, [this] {
        if (!m_btListBox || !m_btListBox->isVisible())
            return;
        SysBackends::listBluezDevicesAsync(m_btListBox, [this](const QList<SysBackends::BluetoothDevice> &devs) {
            if (bluetoothSignature(devs) != m_btListBox->property("deviceSignature").toString())
                fillBluetoothList(devs);
        });
    });
    btPoll->start();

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
    scroll->setStyleSheet("QScrollArea { background: transparent; }");

    auto *body = new QWidget(scroll);
    body->setStyleSheet("background: transparent;");
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 10);
    vl->setSpacing(6);
    vl->addWidget(makeSubHeader("Toegankelijkheid", m_stack, body));
    vl->addWidget(new QLabel("<b>Gezichtsvermogen</b>", body));
    auto row = [this, vl, body](const char *id, const QString &title, const QString &subtitle,
                                std::function<void(bool)> onChange) {
        QPushButton *sw = nullptr;
        vl->addWidget(makeToggleRow(title, subtitle, false, body, std::move(onChange), &sw));
        m_switches.insert(QLatin1String(id), sw);
    };
    row("magnifier", "Vergrootglas", "Woorden en afbeeldingen beter zien", [this](bool on) {
        m_magnifierOpen = on;
        emit magnifierToggled(on);
    });
    row("screenReader", "Verteller", "Je ingebouwde schermlezer",
        [](bool on) { Accessibility::setScreenReader(on); });
    row("colorFilter", "Kleurfilters", "Kleuren eenvoudig onderscheiden",
        [](bool on) { Accessibility::setColorFilterEnabled(on); });
    vl->addSpacing(6);
    vl->addWidget(new QLabel("<b>Gehoor</b>", body));
    row("captions", "Liveondertitels", "Audiotranscriptie in realtime", [this](bool on) {
        setTileState("captions", on);
        emit liveCaptionsToggled(on);
    });
    row("monoAudio", "Mono-audio", "Audiokanalen links en rechts samenvoegen",
        [](bool on) { Accessibility::setMonoAudio(on); });
    // Sticky keys use XKB; a Wayland compositor has no equivalent we can drive
    if (DisplayBackend::isX11()) {
        vl->addSpacing(6);
        vl->addWidget(new QLabel("<b>Motor en mobiliteit</b>", body));
        row("stickyKeys", "Plaktoetsen", "Gebruik toetsencombinaties één voor één",
            [](bool on) { Accessibility::setStickyKeys(on); });
    }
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
    QPushButton *saver = nullptr;
    vl->addWidget(makeToggleRow("Energiebesparing", "Verminder het energieverbruik en verleng de batterijduur",
                                SysBackends::powerSaverEnabled(), body, [this](bool on) {
        SysBackends::setPowerSaver(on);
        setTileState("power", on);
    }, &saver));
    m_switches.insert(QStringLiteral("saver"), saver);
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
    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *body = new QWidget(scroll);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(8);
    auto *badge = new QLabel("Win + Ctrl + V", body);
    badge->setStyleSheet("color: palette(mid); background: transparent; border: 1px solid rgba(128,128,128,120); border-radius: 4px; padding: 2px 6px; font-size: 10px;");
    vl->addWidget(makeSubHeader("Volumemixer & uitvoer", m_stack, body, badge));

    m_soundMixerBox = new QWidget(body);
    auto *ml = new QVBoxLayout(m_soundMixerBox);
    ml->setContentsMargins(0, 0, 0, 0);
    ml->setSpacing(8);
    vl->addWidget(m_soundMixerBox);
    vl->addStretch();
    scroll->setWidget(body);
    // Filled lazily (refreshSoundMixer) when the page is opened — keeps startup non-blocking.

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

    outer->addWidget(scroll, 1);
    outer->addWidget(footer);
    return page;
}

void QuickSettingsPopup::refreshSoundMixer()
{
    if (!m_soundMixerBox) return;
    auto *ml = qobject_cast<QVBoxLayout *>(m_soundMixerBox->layout());
    if (!ml) return;
    clearRows(ml);

    auto addSection = [this, ml](const QString &heading) {
        ml->addWidget(new QLabel(heading, m_soundMixerBox));
        auto *box = new QWidget(m_soundMixerBox);
        auto *bl = new QVBoxLayout(box);
        bl->setContentsMargins(0, 0, 0, 0);
        bl->setSpacing(8);
        showLoadingRow(box, "Geluidsapparaten laden...");
        ml->addWidget(box);
        return box;
    };
    // The callbacks only hold a QPointer: a later refresh deletes these boxes
    const QPointer<QWidget> sinkBox = addSection("<b>Uitvoerapparaat</b>");
    ml->addSpacing(6);
    const QPointer<QWidget> streamBox = addSection("<b>Volumemixer per app</b>");

    AsyncProc::run("env", {"LC_ALL=C", "pactl", "list", "sinks"}, this,
                   [this, sinkBox](int, const QString &out, const QString &) {
        if (sinkBox) fillSinkList(sinkBox, out);
    }, 3000);
    AsyncProc::run("pactl", {"list", "sink-inputs"}, this,
                   [this, streamBox](int, const QString &out, const QString &) {
        if (streamBox) fillStreamList(streamBox, out);
    }, 3000);
}

void QuickSettingsPopup::fillSinkList(QWidget *box, const QString &pactlOutput)
{
    auto *bl = qobject_cast<QVBoxLayout *>(box->layout());
    if (!bl) return;
    clearRows(bl);
    auto sinks = SystemDepth::parseAudioDevices(pactlOutput, false);
    if (sinks.isEmpty())
        sinks << SystemDepth::AudioDeviceInfo{QString(), "Geen geluidsapparaat gevonden", false};
    for (const auto &device : sinks) {
        const QString sink = device.id;
        auto *b = new QPushButton(QString(device.description).replace('&', "&&"), box);
        b->setEnabled(!sink.isEmpty() && sink != QLatin1String("auto_null"));
        b->setObjectName("qsSink");
        b->setStyleSheet("QPushButton { background: rgba(128,128,128,22); border: 1px solid rgba(128,128,128,45); border-left: 3px solid #0067c0; border-radius: 6px; padding: 8px 10px; text-align: left; font-size: 11px; }"
                         "QPushButton:hover { background: rgba(0,103,192,35); }");
        connect(b, &QPushButton::clicked, this, [sink] {
            Accessibility::selectOutputSink(sink);
        });
        bl->addWidget(b);
    }
}

void QuickSettingsPopup::fillStreamList(QWidget *box, const QString &pactlOutput)
{
    auto *bl = qobject_cast<QVBoxLayout *>(box->layout());
    if (!bl) return;
    clearRows(bl);
    const auto streams = SysBackends::parseSinkInputs(pactlOutput);
    for (const SysBackends::AppAudioStream &stream : streams) {
        const int idx = stream.index;
        const QString appName = stream.appName;
        const int curVol = qBound(0, stream.volumePct, 150);

        auto *row = new QWidget(box);
        auto *rvl = new QVBoxLayout(row);
        rvl->setContentsMargins(4, 2, 4, 2);
        rvl->setSpacing(2);
        auto *lbl = new QLabel(QString("%1 — %2%").arg(appName).arg(curVol), row);
        lbl->setStyleSheet("font-size: 11px;");
        auto *sl = new QSlider(Qt::Horizontal, row);
        sl->setRange(0, 120);
        sl->setValue(qMin(120, curVol));
        connect(sl, &QSlider::valueChanged, this, [idx, appName, lbl](int v) {
            lbl->setText(QString("%1 — %2%").arg(appName).arg(v));
            SysBackends::setAppStreamVolume(idx, v);
        });
        rvl->addWidget(lbl);
        rvl->addWidget(sl);
        bl->addWidget(row);
    }
    if (streams.isEmpty()) {
        auto *none = new QLabel("Geen actieve audio-apps op dit moment.", box);
        none->setStyleSheet("color: #71717a; font-size: 11px;");
        bl->addWidget(none);
    }
}

void QuickSettingsPopup::rebuildScrollableTiles()
{
    if (!m_gridPages)
        return;
    const int previousPage = qMax(0, m_gridPages->currentIndex());
    m_rebuildingTiles = true;
    m_tileApply.clear();
    // Drop the old pages right away (no deleteLater: stale tiles must not linger as children).
    // Never called from a tile's own click handler, only from the editor page and theme changes.
    while (m_gridPages->count() > 0) {
        QWidget *old = m_gridPages->widget(0);
        m_gridPages->removeWidget(old);
        delete old;
    }

    auto makeTile = [this](QWidget *pageWidget, const QString &id,
                           std::function<QIcon(int, const QColor &)> iconFn, const QString &caption,
                           bool defaultOn, int subPageIdx, std::function<void(bool)> onToggle) -> QWidget * {
        const bool on = m_tileActive.value(id, defaultOn);
        auto *wrap = new QWidget(pageWidget);
        wrap->setObjectName("qsTileWrap");
        wrap->setFixedWidth(kQsTileWidth);
        auto *vl = new QVBoxLayout(wrap);
        vl->setContentsMargins(0, 0, 0, 0);
        vl->setSpacing(4);
        auto *row = new QHBoxLayout;
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(0);

        // Main (toggle) part of the tile
        auto *btn = new QPushButton(wrap);
        btn->setObjectName("qsTile");
        btn->setFixedHeight(kQsTileHeight);
        btn->setIconSize(QSize(16, 16));
        // Reachable with Tab (not by mouse click, so the focus ring only shows for keyboard use)
        btn->setFocusPolicy(Qt::TabFocus);
        btn->installEventFilter(this);
        btn->setAccessibleName(caption);
        btn->setToolTip(caption);
        btn->setProperty("tileId", id);
        btn->setProperty("split", subPageIdx > 0);
        row->addWidget(btn, 1);

        // Optional ">" part that opens the tile's subpage
        QPushButton *arr = nullptr;
        if (subPageIdx > 0) {
            arr = new QPushButton(QStringLiteral("\u203A"), wrap);
            arr->setObjectName("qsArrow");
            arr->setFixedSize(kQsArrowWidth, kQsTileHeight);
            arr->setFocusPolicy(Qt::TabFocus);
            arr->installEventFilter(this);
            arr->setAccessibleName(QStringLiteral("%1 beheren").arg(caption));
            arr->setToolTip(QStringLiteral("%1 beheren").arg(caption));
            connect(arr, &QPushButton::clicked, this, [this, subPageIdx] {
                if (subPageIdx == 1) refreshWifiList();
                if (subPageIdx == 2) refreshBluetoothList();
                if (subPageIdx == 6) refreshVpnList();
                if (subPageIdx == 8) refreshProjectList();
                if (subPageIdx == 3 || subPageIdx == 4) syncSubpageSwitches();
                m_stack->setCurrentIndex(subPageIdx);
            });
            row->addWidget(arr);
        }

        const bool dark = m_dark;
        auto applyState = [btn, arr, iconFn, dark](bool active) {
            btn->setProperty("active", active);
            btn->setIcon(iconFn(16, quickTileInk(active, dark)));
            btn->style()->unpolish(btn);
            btn->style()->polish(btn);
            btn->update();
            if (arr) {
                arr->setProperty("active", active);
                arr->style()->unpolish(arr);
                arr->style()->polish(arr);
                arr->update();
            }
        };
        applyState(on);
        if ((id == QLatin1String("wifi") || id == QLatin1String("bluetooth")) && !SysBackends::radioHardwarePresent(id)) {
            // Nothing to switch on: say so instead of showing a switch that does nothing
            applyState(false);
            btn->setEnabled(false);
            if (arr)
                arr->setEnabled(false);
            const QString why = QStringLiteral("Deze computer heeft geen %1").arg(caption);
            btn->setToolTip(why);
            btn->setAccessibleDescription(why);
            wrap->setToolTip(why);
        } else {
            m_tileApply.insert(id, applyState);
        }
        // Tiles without an on/off state: they run an action or open their page
        const bool momentary = id == QLatin1String("share") || id == QLatin1String("project")
                               || id == QLatin1String("accessibility");
        connect(btn, &QPushButton::clicked, wrap, [this, id, btn, arr, applyState, onToggle, momentary] {
            ++m_actionGen[id];
            if (id == QLatin1String("airplane")) { // also switches both radios
                ++m_actionGen["wifi"];
                ++m_actionGen["bluetooth"];
                ++m_actionGen["hotspot"];
            }
            if (momentary) {
                if (arr)
                    arr->click();
                else if (onToggle)
                    onToggle(true);
                return;
            }
            const bool next = !btn->property("active").toBool();
            m_tileActive.insert(id, next);
            applyState(next);
            if (onToggle)
                onToggle(next);
        });

        auto *lbl = new QLabel(caption, wrap);
        lbl->setObjectName("qsTileLabel");
        lbl->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        lbl->setFixedHeight(18);
        vl->addLayout(row);
        vl->addWidget(lbl);
        return wrap;
    };

    QWidget *pageWidget = nullptr;
    QGridLayout *grid = nullptr;
    int slot = 0;
    for (const QString &id : visibleTileIds()) {
        std::function<QIcon(int, const QColor &)> iconFn;
        QString caption;
        bool defaultOn = false;
        int subPage = 0;
        std::function<void(bool)> onToggle;
        if (id == "wifi") {
            iconFn = WinIcons::network; caption = "Wi-Fi"; subPage = 1;
            onToggle = [](bool on) { QProcess::startDetached("nmcli", {"radio", "wifi", on ? "on" : "off"}); };
        } else if (id == "bluetooth") {
            iconFn = WinIcons::bluetooth; caption = "Bluetooth"; subPage = 2;
            onToggle = [](bool on) { QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"}); };
        } else if (id == "airplane") {
            iconFn = WinIcons::airplane; caption = "Vliegtuigstand";
            onToggle = [this](bool on) {
                SysBackends::setAirplaneMode(on);
                setTileState("wifi", !on);
                setTileState("bluetooth", !on);
                if (on)
                    setTileState("hotspot", false); // the radio goes off, so does the hotspot
            };
        } else if (id == "nightlight") {
            iconFn = WinIcons::nightLight; caption = "Nachtlamp";
            defaultOn = SysBackends::nightLightEnabled();
            onToggle = [this](bool on) { setNightLight(on); };
        } else if (id == "hotspot") {
            iconFn = WinIcons::hotspot; caption = "Mobiele hotspot";
            onToggle = [this](bool on) { toggleHotspot(on); };
        } else if (id == "accessibility") {
            iconFn = WinIcons::accessibility; caption = "Toegankelijkheid"; subPage = 3;
        } else if (id == "captions") {
            iconFn = WinIcons::captions; caption = "Liveondertitels";
            onToggle = [this](bool on) { emit liveCaptionsToggled(on); };
        } else if (id == "vpn") {
            iconFn = WinIcons::network; caption = "VPN"; subPage = 6;
            onToggle = [this](bool on) {
                Network::togglePrimaryVpn(on, this, [this](bool found) {
                    if (!found)
                        setTileState("vpn", false); // no VPN profile: nothing to switch on
                });
            };
        } else if (id == "share") {
            iconFn = WinIcons::share; caption = "Scherm delen";
            onToggle = [this](bool) { emit screenShareRequested(); };
        } else if (id == "project") {
            iconFn = WinIcons::project; caption = "Projecteren"; subPage = 8;
        } else if (id == "power") {
            iconFn = WinIcons::battery; caption = "Energiebesparing"; subPage = 4;
            defaultOn = SysBackends::powerSaverEnabled();
            onToggle = [](bool on) { SysBackends::setPowerSaver(on); };
        } else if (id == "spatial") {
            iconFn = WinIcons::volume; caption = "Ruimtelijk geluid";
            defaultOn = DeviceSettings::spatialSound();
            onToggle = [](bool on) { DeviceSettings::setSpatialSound(on); };
        } else if (id == "rotation") {
            iconFn = [](int size, const QColor &ink) { return FluentFont::icon(QStringLiteral("rotate"), size, ink); };
            caption = "Draaivergrendeling";
            defaultOn = DeviceSettings::rotationLocked();
            onToggle = [](bool on) { DeviceSettings::setRotationLocked(on); };
        } else {
            continue; // unknown id (e.g. from an older settings file)
        }

        if (!pageWidget || slot == kQsTilesPerPage) {
            pageWidget = new QWidget(m_gridPages);
            pageWidget->setObjectName("qsTilePage");
            grid = new QGridLayout(pageWidget);
            grid->setContentsMargins(0, 0, 0, 0);
            grid->setHorizontalSpacing(kQsTileSpacing);
            grid->setVerticalSpacing(10);
            grid->setAlignment(Qt::AlignTop | Qt::AlignLeft);
            m_gridPages->addWidget(pageWidget);
            slot = 0;
        }
        grid->addWidget(makeTile(pageWidget, id, iconFn, caption, defaultOn, subPage, onToggle),
                        slot / 3, slot % 3);
        ++slot;
    }

    // Page dots (only with more than one page)
    const int pages = m_gridPages->count();
    if (m_pageDotsBox) {
        const auto oldDots = m_pageDotsBox->findChildren<QPushButton *>();
        for (QPushButton *d : oldDots)
            delete d;
        delete m_pageDotsBox->layout();
        auto *dl = new QVBoxLayout(m_pageDotsBox);
        dl->setContentsMargins(0, 0, 0, 0);
        dl->setSpacing(0);
        dl->addStretch(1);
        for (int i = 0; i < pages; ++i) {
            auto *dot = new QPushButton(m_pageDotsBox);
            dot->setObjectName("qsPageDot");
            dot->setFixedSize(14, 14);
            // Keyboard users switch tile pages with the dots (Tab, then Space/arrow keys)
            dot->setFocusPolicy(Qt::TabFocus);
            dot->installEventFilter(this);
            dot->setProperty("pageIndex", i);
            dot->setProperty("current", false);
            dot->setAccessibleName(QStringLiteral("Pagina %1 van %2").arg(i + 1).arg(pages));
            connect(dot, &QPushButton::clicked, this, [this, i] { showTilePage(i); });
            dl->addWidget(dot, 0, Qt::AlignHCenter);
        }
        dl->addStretch(1);
        m_pageDotsBox->setVisible(pages > 1);
    }
    m_rebuildingTiles = false;
    showTilePage(qMin(previousPage, qMax(0, pages - 1)));
}

QWidget *QuickSettingsPopup::buildVpnSubpage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(14, 14, 14, 14);
    vl->setSpacing(8);
    auto *hdr = new QHBoxLayout;
    auto *back = new QPushButton("\u2190  VPN-verbindingen", page);
    back->setObjectName("qsLink");
    connect(back, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    hdr->addWidget(back);
    hdr->addStretch();
    vl->addLayout(hdr);
    m_vpnListBox = new QWidget(page);
    new QVBoxLayout(m_vpnListBox);
    vl->addWidget(m_vpnListBox, 1);
    return page;
}

void QuickSettingsPopup::refreshVpnList()
{
    if (!m_vpnListBox) return;
    showLoadingRow(m_vpnListBox, "VPN-profielen laden...");
    const int generation = ++m_vpnGeneration;
    AsyncProc::run("nmcli", {"-t", "-f", "NAME,TYPE,ACTIVE", "con", "show"}, this,
                   [this, generation](int code, const QString &out, const QString &) {
        if (generation != m_vpnGeneration)
            return; // a newer refresh supersedes this answer
        fillVpnList(code == 0 ? out : QString());
    }, 5000);
}

void QuickSettingsPopup::fillVpnList(const QString &nmcliOutput)
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_vpnListBox->layout());
    if (!vl) return;
    clearRows(vl);
    int found = 0;
    for (const QString &ln : nmcliOutput.split('\n', Qt::SkipEmptyParts)) {
        const QStringList parts = SysBackends::splitNmcliTerse(ln);
        if (parts.size() >= 3 && (parts[1].contains("vpn") || parts[1].contains("wireguard"))) {
            const QString name = parts[0];
            const bool active = (parts[2] == "yes");
            auto *b = new QPushButton(QString("%1  •  %2").arg(name, active ? "Verbonden" : "Verbinden"), m_vpnListBox);
            b->setObjectName("qsLink");
            connect(b, &QPushButton::clicked, this, [this, name, active] {
                QProcess::startDetached("nmcli", {"con", active ? "down" : "up", "id", name});
                QTimer::singleShot(500, this, &QuickSettingsPopup::refreshVpnList);
            });
            vl->addWidget(b);
            ++found;
        }
    }
    if (found == 0) {
        auto *lbl = new QLabel("Geen VPN-profielen geconfigureerd.\nVoeg WireGuard of OpenVPN toe via Instellingen → Netwerk.", m_vpnListBox);
        lbl->setWordWrap(true);
        lbl->setStyleSheet("color: #71717a; font-size: 11px;");
        vl->addWidget(lbl);
    }
    vl->addStretch();
    // Also needed after the delayed refresh that follows a connect/disconnect
    showListRowsNow(m_vpnListBox);
    fitHeightToPage();
}

QWidget *QuickSettingsPopup::buildTileEditorSubpage()
{
    auto *page = new QWidget(this);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(6);
    auto *back = new QPushButton("\u2190  Tegels aanpassen (24H2)", page);
    back->setObjectName("qsLink");
    connect(back, &QPushButton::clicked, this, [this] { m_stack->setCurrentIndex(0); });
    vl->addWidget(back);

    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto *box = new QWidget(scroll);
    auto *bl = new QVBoxLayout(box);
    bl->setSpacing(4);
    for (const QString &id : m_tileOrder) {
        auto *row = new QHBoxLayout;
        auto *chk = new QCheckBox(tileDisplayName(id), box);
        chk->setChecked(!m_hiddenTiles.contains(id));
        connect(chk, &QCheckBox::toggled, this, [this, id](bool on) { setTileHidden(id, !on); });
        auto *up = new QPushButton("\u2191", box);
        auto *dn = new QPushButton("\u2193", box);
        up->setFixedSize(24, 22);
        dn->setFixedSize(24, 22);
        // The rows follow m_tileOrder, so move the row along with the tile
        auto moveRow = [this, bl, id](int delta) {
            const int pos = m_tileOrder.indexOf(id);
            if (!moveTile(id, delta))
                return;
            QLayoutItem *item = bl->takeAt(pos);
            bl->insertItem(pos + delta, item);
        };
        connect(up, &QPushButton::clicked, this, [moveRow] { moveRow(-1); });
        connect(dn, &QPushButton::clicked, this, [moveRow] { moveRow(1); });
        row->addWidget(chk, 1);
        row->addWidget(up);
        row->addWidget(dn);
        bl->addLayout(row);
    }
    bl->addStretch();
    scroll->setWidget(box);
    vl->addWidget(scroll, 1);
    return page;
}

// ============================================================================
// 2. NotificationCalendarPopup (Windows 11 notification centre + calendar + Focus)
// ============================================================================
namespace {

// "Niet storen" icon: the Fluent bell with a diagonal slash (bell-off), drawn in the theme ink.
QIcon notifBellOffIcon(const QColor &ink)
{
    const int size = 16;
    const QIcon bell = FluentFont::icon(QStringLiteral("bell"), size, ink);
    if (bell.isNull())
        return QIcon();
    const qreal dpr = qMax<qreal>(1.0, qApp ? qApp->devicePixelRatio() : 1.0);
    QPixmap pm(QSize(size, size) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    bell.paint(&p, QRect(0, 0, size, size));
    const QPointF from(2.5, 2.0);
    const QPointF to(14.0, 13.5);
    // Cut a gap around the slash, then draw the slash itself
    p.setCompositionMode(QPainter::CompositionMode_Clear);
    p.setPen(QPen(Qt::black, 3.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(from, to);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setPen(QPen(ink, 1.3, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(from, to);
    p.end();
    return QIcon(pm);
}

QString notifCardStyle(bool dark)
{
    if (dark)
        return QStringLiteral(
            "QWidget#notifCard { background-color: rgba(36, 36, 40, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QLabel#notifTitle { font-size: 14px; font-weight: 600; }"
            "QLabel#notifEmpty { color: #c5c5c5; font-size: 12px; }"
            "QPushButton#dndBtn, QPushButton#clearAllBtn { background: transparent; color: #f3f3f3; border: none; border-radius: 4px; padding: 4px 8px; font-size: 12px; }"
            "QPushButton#dndBtn:hover, QPushButton#clearAllBtn:hover { background: rgba(255,255,255,15); }"
            "QPushButton#dndBtn:checked { background: rgba(255,255,255,24); }");
    return QStringLiteral(
        "QWidget#notifCard { background-color: rgba(243, 243, 246, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QLabel#notifTitle { font-size: 14px; font-weight: 600; }"
        "QLabel#notifEmpty { color: #5f5f5f; font-size: 12px; }"
        "QPushButton#dndBtn, QPushButton#clearAllBtn { background: transparent; color: #1a1a1a; border: none; border-radius: 4px; padding: 4px 8px; font-size: 12px; }"
        "QPushButton#dndBtn:hover, QPushButton#clearAllBtn:hover { background: rgba(0,0,0,10); }"
        "QPushButton#dndBtn:checked { background: rgba(0,0,0,18); }");
}

} // namespace

NotificationCalendarPopup::NotificationCalendarPopup(QWidget *parent)
    : QWidget(parent)
    , m_focusLabel(new QLabel(this))
    , m_focusBtn(new QPushButton(this))
    , m_focusTimer(new QTimer(this))
{
    setFixedSize(356, kNaturalHeight);
    setAttribute(Qt::WA_TranslucentBackground);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    // Top card: Meldingen (live history + Niet storen + Alles wissen). It takes the
    // height the compact calendar card leaves, like the Windows 11 flyout.
    auto *notifCard = new QWidget(this);
    notifCard->setObjectName("notifCard");
    m_notifCard = notifCard;
    notifCard->setMinimumHeight(90);
    notifCard->setStyleSheet(notifCardStyle(false));
    auto *nl = new QVBoxLayout(notifCard);
    nl->setContentsMargins(14, 10, 10, 12);
    nl->setSpacing(6);
    auto *nh = new QHBoxLayout;
    nh->setSpacing(4);
    auto *nt = new QLabel("Meldingen", notifCard);
    nt->setObjectName("notifTitle");
    m_clearAllBtn = new QPushButton("Alles wissen", notifCard);
    m_clearAllBtn->setObjectName("clearAllBtn");
    m_clearAllBtn->setFocusPolicy(Qt::NoFocus);
    m_clearAllBtn->hide();
    connect(m_clearAllBtn, &QPushButton::clicked, this, [this] {
        if (auto *vl = qobject_cast<QVBoxLayout *>(m_notifListBox->layout())) {
            while (QLayoutItem *it = vl->takeAt(0)) {
                if (it->widget()) it->widget()->deleteLater();
                delete it;
            }
        }
        m_notifCount = 0;
        rebuildNotifEmptyState();
        emit allNotificationsCleared();
    });
    m_dndBtn = new QPushButton("Niet storen", notifCard);
    m_dndBtn->setObjectName("dndBtn");
    m_dndBtn->setCheckable(true);
    m_dndBtn->setIconSize(QSize(16, 16));
    m_dndBtn->setIcon(notifBellOffIcon(QColor("#1a1a1a")));
    m_dndBtn->setToolTip("Niet storen");
    m_dndBtn->setChecked(QSettings("Arento", "ArentoOS").value("notifications/dnd", false).toBool());
    m_dndBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_dndBtn, &QPushButton::toggled, this, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("notifications/dnd", on);
    });
    nh->addWidget(nt);
    nh->addStretch();
    nh->addWidget(m_clearAllBtn);
    nh->addWidget(m_dndBtn);
    nl->addLayout(nh);

    auto *nScroll = new QScrollArea(notifCard);
    nScroll->setWidgetResizable(true);
    nScroll->setFrameShape(QFrame::NoFrame);
    nScroll->setStyleSheet("QScrollArea { background: transparent; }");
    m_notifListBox = new QWidget(nScroll);
    m_notifListBox->setStyleSheet("background: transparent;");
    auto *nll = new QVBoxLayout(m_notifListBox);
    nll->setContentsMargins(0, 0, 0, 0);
    nll->setSpacing(6);
    nll->setAlignment(Qt::AlignTop);
    nScroll->setWidget(m_notifListBox);

    m_notifEmptyLbl = new QLabel("Geen nieuwe meldingen", notifCard);
    m_notifEmptyLbl->setObjectName("notifEmpty");
    m_notifEmptyLbl->setAlignment(Qt::AlignCenter);
    nl->addWidget(m_notifEmptyLbl, 1);
    nl->addWidget(nScroll, 1);
    nScroll->hide();
    m_notifListBox->setProperty("scrollOwner", QVariant::fromValue<QWidget *>(nScroll));
    root->addWidget(notifCard, 1);

    // Bottom card: compact calendar + Focus footer (no world clocks / quick-add row, like Windows)
    auto *calCard = new QWidget(this);
    calCard->setObjectName("calCard");
    m_calCard = calCard;
    calCard->setStyleSheet(calCardStyle(false));

    auto *calOuter = new QVBoxLayout(calCard);
    calOuter->setContentsMargins(0, 0, 0, 0);
    calOuter->setSpacing(0);

    auto *calInner = new QWidget(calCard);
    auto *cl = new QVBoxLayout(calInner);
    cl->setContentsMargins(14, 10, 14, 8);
    cl->setSpacing(4);
    const QLocale uiLocale = UiTranslate::locale();
    // Windows 11: "donderdag 10 december" with a chevron that collapses the month view
    auto *headRow = new QHBoxLayout;
    headRow->setContentsMargins(0, 0, 0, 0);
    auto *dateHead = new QLabel(uiLocale.toString(QDate::currentDate(), "dddd d MMMM"), calInner);
    dateHead->setObjectName("dateHead");
    auto *collapseBtn = new QPushButton(calInner);
    collapseBtn->setObjectName("calCollapseBtn");
    collapseBtn->setFixedSize(32, 32);
    collapseBtn->setFocusPolicy(Qt::NoFocus);
    collapseBtn->setToolTip("Kalender samenvouwen");
    if (!FluentFont::tag(collapseBtn, QStringLiteral("chevron_down"), 14))
        collapseBtn->setText("\u02C5");
    headRow->addWidget(dateHead, 1);
    headRow->addWidget(collapseBtn);
    cl->addLayout(headRow);
    m_calendar = new FluentCalendar(calInner);
    cl->addWidget(m_calendar);
    m_calCollapseBtn = collapseBtn;
    collapseBtn->setAccessibleName(QStringLiteral("Kalender samenvouwen"));
    connect(collapseBtn, &QPushButton::clicked, this, [this] {
        m_calAutoCollapsed = false; // the user decides from now on
        setCalendarCollapsed(!calendarCollapsed());
    });

    // Today's CalDAV / ICS agenda (hidden when there are no events)
    m_agendaListLbl = new QLabel(calInner);
    m_agendaListLbl->setObjectName("agendaList");
    m_agendaListLbl->setWordWrap(true);
    cl->addWidget(m_agendaListLbl);

    auto *agendaTimer = new QTimer(this);
    connect(agendaTimer, &QTimer::timeout, this, &NotificationCalendarPopup::refreshAgendaAndClocks);
    m_calendar->setToday(QDate::currentDate()); // remember "today" so the timer can see the day change
    // The popup may stay alive past midnight: keep the date heading and "today" in step
    connect(agendaTimer, &QTimer::timeout, this, [this, dateHead, uiLocale] {
        const QDate today = QDate::currentDate();
        if (m_calendar && m_calendar->today() != today) {
            const bool followed = m_calendar->selectedDate() == m_calendar->today();
            m_calendar->setToday(today);
            if (followed)
                m_calendar->setSelectedDate(today);
        }
        dateHead->setText(uiLocale.toString(today, "dddd d MMMM"));
    });
    agendaTimer->start(30000);
    refreshAgendaAndClocks();

    // Focus row like Windows: "−  30 minuten  +" and an accent "▷ Focus" button
    auto *focusBar = new QWidget(calCard);
    focusBar->setObjectName("focusBar");
    focusBar->setFixedHeight(52);
    auto *fl = new QHBoxLayout(focusBar);
    fl->setContentsMargins(14, 0, 14, 0);
    fl->setSpacing(8);

    auto *minusBtn = new QPushButton("\u2212", focusBar);
    minusBtn->setObjectName("pmBtn");
    minusBtn->setFixedSize(28, 28);
    minusBtn->setFocusPolicy(Qt::NoFocus);
    minusBtn->setToolTip("Focustijd verkorten");
    minusBtn->setAccessibleName("Focustijd verkorten");
    auto *plusBtn = new QPushButton("+", focusBar);
    plusBtn->setObjectName("pmBtn");
    plusBtn->setFixedSize(28, 28);
    plusBtn->setFocusPolicy(Qt::NoFocus);
    plusBtn->setToolTip("Focustijd verlengen");
    plusBtn->setAccessibleName("Focustijd verlengen");

    m_focusLabel->setParent(focusBar);
    m_focusLabel->setObjectName("focusLabel");
    m_focusLabel->setAlignment(Qt::AlignCenter);
    m_focusLabel->setMinimumWidth(78);
    m_focusBtn->setParent(focusBar);
    m_focusBtn->setObjectName("focusBtn");
    m_focusBtn->setFocusPolicy(Qt::NoFocus);
    m_focusBtn->setIconSize(QSize(14, 14));
    m_focusBtn->setMinimumHeight(32);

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
            m_focusTimer->start(1000);
            // Settings > Focus decides whether a session also silences notifications. Only what Focus
            // switched on is switched off again, so a Niet storen set by hand (read from the setting,
            // the button may be out of date) stays on.
            QSettings cfg("Arento", "ArentoOS");
            if (m_dndBtn && cfg.value("focus/dnd", true).toBool()) {
                const bool wasOn = cfg.value("notifications/dnd", false).toBool();
                m_dndBtn->setChecked(true);
                cfg.setValue("notifications/dnd", true);
                m_dndBtn->setProperty("focusSet", !wasOn);
            }
        } else {
            m_focusTimer->stop();
            if (m_dndBtn && m_dndBtn->property("focusSet").toBool()) {
                m_dndBtn->setChecked(false);
                m_dndBtn->setProperty("focusSet", false);
            }
        }
        updateFocusButton();
        updateFocusLabel();
    });
    connect(m_focusTimer, &QTimer::timeout, this, [this] {
        if (m_focusSecondsLeft > 0) --m_focusSecondsLeft;
        else {
            m_focusRunning = false;
            m_focusTimer->stop();
            updateFocusButton();
            const bool silenced = m_dndBtn && m_dndBtn->property("focusSet").toBool();
            if (silenced) {
                m_dndBtn->setChecked(false);
                m_dndBtn->setProperty("focusSet", false);
            }
            addNotification("Focus", "Focussessie voltooid!", silenced ? "Goed gewerkt — Niet storen is weer uitgeschakeld." : "Goed gewerkt.");
        }
        updateFocusLabel();
    });
    updateFocusButton();
    updateFocusLabel();

    fl->addWidget(minusBtn);
    fl->addWidget(m_focusLabel);
    fl->addWidget(plusBtn);
    fl->addStretch();
    fl->addWidget(m_focusBtn);

    calOuter->addWidget(calInner);
    calOuter->addWidget(focusBar);
    root->addWidget(calCard, 0);
}

void NotificationCalendarPopup::updateFocusLabel()
{
    if (m_focusRunning) {
        const int m = m_focusSecondsLeft / 60;
        const int s = m_focusSecondsLeft % 60;
        m_focusLabel->setText(QString("%1:%2").arg(m, 2, 10, QChar('0')).arg(s, 2, 10, QChar('0')));
    } else {
        m_focusLabel->setText(QString("%1 minuten").arg(m_focusMinutes));
    }
}

void NotificationCalendarPopup::updateFocusButton()
{
    // Accent button: white glyph on the light theme accent, black on the dark one
    const QColor ink = m_darkTheme ? QColor("#000000") : QColor("#ffffff");
    const QIcon play = m_focusRunning ? QIcon() : FluentFont::icon(QStringLiteral("play"), 14, ink);
    m_focusBtn->setIcon(play);
    if (m_focusRunning)
        m_focusBtn->setText(QStringLiteral("\u25A0  Stoppen"));
    else
        m_focusBtn->setText(play.isNull() ? QStringLiteral("\u25B7  Focus") : QStringLiteral("Focus"));
}

QString NotificationCalendarPopup::formatWorldClocks()
{
    // No longer shown in the flyout (Windows has no world clocks there); kept for callers.
    const QDateTime utc = QDateTime::currentDateTimeUtc();
    return QString("Brussel %1  •  Londen %2  •  New York %3  •  Tokio %4")
        .arg(utc.addSecs(3600).toString("HH:mm"),
             utc.toString("HH:mm"),
             utc.addSecs(-5 * 3600).toString("HH:mm"),
             utc.addSecs(9 * 3600).toString("HH:mm"));
}

void NotificationCalendarPopup::addCalendarEvent(const QString &timeStr, const QString &title)
{
    if (title.trimmed().isEmpty()) return;
    const QString todayKey = QDate::currentDate().toString("yyyyMMdd");
    const QString entry = QString("%1 — %2").arg(timeStr, title.trimmed());
    QSettings s("Arento", "ArentoOS");
    QStringList list = s.value("calendar/events_" + todayKey).toStringList();
    list << entry;
    s.setValue("calendar/events_" + todayKey, list);

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QString icsPath = dir + "/calendar.ics";
    QString body;
    QFile old(icsPath);
    bool readable = true;
    if (old.exists()) {
        readable = old.open(QIODevice::ReadOnly);
        if (readable) {
            body = QString::fromUtf8(old.readAll());
            readable = old.error() == QFileDevice::NoError;
        }
    }
    // An existing file that cannot be read is left untouched instead of being overwritten
    if (readable) {
        // RFC 5545: wrapper, UID/DTSTAMP, CRLF line ends, escaped text, no newline injection
        QString summary = QString("%1 (%2)").arg(title.simplified(), timeStr.simplified());
        summary.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char(';'), QLatin1String("\\;")).replace(QLatin1Char(','), QLatin1String("\\,"));
        const int endAt = body.lastIndexOf("END:VCALENDAR");
        if (endAt >= 0) body.truncate(endAt);
        body.replace("\r\n", "\n").replace("\n", "\r\n");
        if (!body.isEmpty() && !body.endsWith("\r\n")) body += "\r\n";
        // Older versions wrote bare VEVENT blocks: keep them inside the new wrapper
        if (!body.contains("BEGIN:VCALENDAR"))
            body.prepend("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Arento OS//NL\r\n");
        QString out;
        out += QString("BEGIN:VEVENT\r\nUID:%1@arento.os\r\nDTSTAMP:%2\r\nDTSTART:%3T090000Z\r\nSUMMARY:%4\r\nEND:VEVENT\r\n")
                   .arg(QUuid::createUuid().toString(QUuid::WithoutBraces),
                        QDateTime::currentDateTimeUtc().toString("yyyyMMdd'T'HHmmss'Z'"), todayKey, summary);
        out = body + out + "END:VCALENDAR\r\n";
        QSaveFile sf(icsPath);
        if (sf.open(QIODevice::WriteOnly)) {
            sf.write(out.toUtf8());
            sf.commit();
        }
    }
    refreshAgendaAndClocks();
}

QStringList NotificationCalendarPopup::todayEvents() const
{
    const QString todayKey = QDate::currentDate().toString("yyyyMMdd");
    return QSettings("Arento", "ArentoOS").value("calendar/events_" + todayKey).toStringList();
}

void NotificationCalendarPopup::refreshAgendaAndClocks()
{
    if (m_agendaListLbl) {
        const QStringList evs = todayEvents();
        // Windows shows nothing when there are no events
        m_agendaListLbl->setVisible(!evs.isEmpty());
        if (evs.isEmpty())
            m_agendaListLbl->clear();
        else {
            QStringList escapedEvs;
            for (const QString &ev : evs.mid(0, 3)) escapedEvs << ev.toHtmlEscaped();
            m_agendaListLbl->setText("<b>Vandaag:</b> " + escapedEvs.join("  •  "));
        }
    }
}

QWidget *NotificationCalendarPopup::notificationGroup(const QString &appName, const QIcon &icon)
{
    auto *vl = static_cast<QVBoxLayout *>(m_notifListBox->layout());
    for (int i = 0; i < vl->count(); ++i) {
        QWidget *group = vl->itemAt(i)->widget();
        if (group && group->property("notifApp").toString().compare(appName, Qt::CaseInsensitive) == 0) {
            vl->removeWidget(group);
            vl->insertWidget(0, group); // the app with the newest notification comes first
            return group;
        }
    }
    auto *group = new QWidget(m_notifListBox);
    group->setProperty("notifApp", appName);
    auto *gl = new QVBoxLayout(group);
    gl->setContentsMargins(0, 0, 0, 4);
    gl->setSpacing(4);
    auto *header = new QHBoxLayout;
    header->setSpacing(6);
    auto *iconLbl = new QLabel(group);
    iconLbl->setPixmap((icon.isNull() ? WinIcons::fluentGlyph("app", 16) : icon).pixmap(16, 16));
    auto *nameLbl = new QLabel(group);
    nameLbl->setTextFormat(Qt::PlainText);
    nameLbl->setText(appName);
    nameLbl->setStyleSheet("font-size: 11px; font-weight: 600; color: #71717a; background: transparent;");
    auto *clearBtn = new QPushButton("\u2715", group);
    clearBtn->setFixedSize(20, 20);
    clearBtn->setToolTip("Meldingen van deze app wissen");
    clearBtn->setAccessibleName("Meldingen van " + appName + " wissen");
    clearBtn->setStyleSheet("QPushButton { border: none; background: transparent; font-size: 10px; padding: 0; color: #71717a; }");
    connect(clearBtn, &QPushButton::clicked, this, [this, group] {
        const auto items = group->findChildren<QWidget *>("notifItem", Qt::FindDirectChildrenOnly);
        for (QWidget *item : items) {
            const uint id = item->property("dbusId").toUInt();
            dropNotificationItem(item);
            if (id > 0)
                emit notificationDismissed(id);
        }
    });
    header->addWidget(iconLbl);
    header->addWidget(nameLbl, 1);
    header->addWidget(clearBtn);
    gl->addLayout(header);
    vl->insertWidget(0, group);
    return group;
}

void NotificationCalendarPopup::dropNotificationItem(QWidget *item)
{
    QWidget *group = item->parentWidget();
    item->setObjectName(QString()); // deleteLater() keeps it a child for now
    item->hide();
    item->deleteLater();
    m_notifCount = qMax(0, m_notifCount - 1);
    if (group && group->findChildren<QWidget *>("notifItem", Qt::FindDirectChildrenOnly).isEmpty()) {
        m_notifListBox->layout()->removeWidget(group);
        group->hide();
        group->deleteLater();
    }
    rebuildNotifEmptyState();
}

void NotificationCalendarPopup::removeNotification(uint dbusId)
{
    if (dbusId == 0 || !m_notifListBox)
        return;
    for (QWidget *item : m_notifListBox->findChildren<QWidget *>("notifItem")) {
        if (item->property("dbusId").toUInt() == dbusId) {
            dropNotificationItem(item);
            return;
        }
    }
}

bool NotificationCalendarPopup::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease && watched->objectName() == QLatin1String("notifItem")
        && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
        emit notificationActivated(watched->property("dbusId").toUInt(), watched->property("notifApp").toString());
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void NotificationCalendarPopup::addNotification(const QString &appName, const QString &title, const QString &body, uint dbusId,
                                                const NotificationButtons &buttons, const QIcon &icon)
{
    if (!m_notifListBox || !qobject_cast<QVBoxLayout *>(m_notifListBox->layout()))
        return;
    removeNotification(dbusId); // a new version replaces the old one

    QWidget *group = notificationGroup(appName, icon);
    auto *item = new QWidget(group);
    item->setObjectName("notifItem");
    item->setAttribute(Qt::WA_StyledBackground, true);
    item->setProperty("dbusId", dbusId);
    item->setProperty("notifApp", appName);
    item->setCursor(Qt::PointingHandCursor);
    item->installEventFilter(this);
    item->setStyleSheet("QWidget#notifItem { background: rgba(128,128,128,22); border-radius: 8px; }"
                        "QWidget#notifItem:hover { background: rgba(128,128,128,40); }");
    auto *il = new QVBoxLayout(item);
    il->setContentsMargins(10, 6, 10, 6);
    il->setSpacing(2);

    auto *top = new QHBoxLayout();
    auto *tLbl = new QLabel(item);
    tLbl->setTextFormat(Qt::PlainText);
    tLbl->setText(title);
    tLbl->setWordWrap(true);
    tLbl->setStyleSheet("font-size: 12px; font-weight: 600; background: transparent;");
    auto *timeLbl = new QLabel(QTime::currentTime().toString("HH:mm"), item);
    timeLbl->setStyleSheet("font-size: 10px; color: #71717a; background: transparent;");
    auto *xBtn = new QPushButton("\u2715", item);
    xBtn->setFixedSize(18, 18);
    xBtn->setAccessibleName("Melding wissen");
    xBtn->setStyleSheet("QPushButton { border: none; background: transparent; font-size: 10px; padding: 0; }");
    connect(xBtn, &QPushButton::clicked, this, [this, item, dbusId] {
        dropNotificationItem(item);
        if (dbusId > 0)
            emit notificationDismissed(dbusId);
    });
    top->addWidget(tLbl, 1);
    top->addWidget(timeLbl, 0, Qt::AlignTop);
    top->addWidget(xBtn, 0, Qt::AlignTop);
    il->addLayout(top);
    if (!body.isEmpty()) {
        auto *bLbl = new QLabel(item);
        bLbl->setTextFormat(Qt::PlainText);
        bLbl->setText(body);
        bLbl->setWordWrap(true);
        bLbl->setStyleSheet("font-size: 11px; color: #71717a; background: transparent;");
        il->addWidget(bLbl);
    }
    if (!buttons.isEmpty()) {
        auto *row = new QHBoxLayout;
        row->setSpacing(6);
        for (const auto &button : buttons) {
            auto *btn = new QPushButton(QString(button.second).replace('&', "&&"), item);
            btn->setObjectName("notifAction");
            btn->setStyleSheet("QPushButton { border: 1px solid rgba(128,128,128,70); border-radius: 4px; padding: 4px 8px;"
                               " font-size: 11px; background: rgba(128,128,128,24); }"
                               "QPushButton:hover { background: rgba(128,128,128,48); }");
            connect(btn, &QPushButton::clicked, this, [this, dbusId, key = button.first] {
                emit notificationActionInvoked(dbusId, key);
            });
            row->addWidget(btn, 1);
        }
        il->addLayout(row);
    }

    static_cast<QVBoxLayout *>(group->layout())->insertWidget(1, item); // below the app name
    ++m_notifCount;

    // Persist recent notifications across restarts (up to 20 entries)
    QSettings nst("Arento", "ArentoOS");
    QStringList hist = nst.value("notifications/history").toStringList();
    hist.prepend(QString("%1|%2|%3|%4").arg(appName, title, body, QTime::currentTime().toString("HH:mm")));
    while (hist.size() > 20) hist.removeLast();
    nst.setValue("notifications/history", hist);

    rebuildNotifEmptyState();
}

void NotificationCalendarPopup::rebuildNotifEmptyState()
{
    const bool hasAny = (m_notifCount > 0);
    if (m_notifEmptyLbl) m_notifEmptyLbl->setVisible(!hasAny);
    if (m_clearAllBtn) m_clearAllBtn->setVisible(hasAny);
    if (m_notifListBox) {
        if (auto *sc = m_notifListBox->property("scrollOwner").value<QWidget *>())
            sc->setVisible(hasAny);
    }
    emit unreadCountChanged(m_notifCount);
}

// ============================================================================
// 3. SearchPopup (Exact Windows 11 Light Mode — screenshot 15)
// ============================================================================
SearchPopup::SearchPopup(QWidget *parent)
    : QWidget(parent)
    , m_input(new QLineEdit(this))
{
    setFixedSize(760, 560);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("searchPop");

    auto *outerCols = new QHBoxLayout(this);
    outerCols->setContentsMargins(20, 18, 20, 18);
    outerCols->setSpacing(14);

    auto *leftCol = new QWidget(this);
    auto *vl = new QVBoxLayout(leftCol);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(8);
    // Many results must scroll instead of running off the fixed-size popup
    auto *leftScroll = new QScrollArea(this);
    leftScroll->setWidgetResizable(true);
    leftScroll->setFrameShape(QFrame::NoFrame);
    leftScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    leftScroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    leftScroll->viewport()->setAutoFillBackground(false);
    leftScroll->setWidget(leftCol);
    // No WA_TranslucentBackground on a child: it punches a hole through the acrylic backdrop
    leftCol->setAutoFillBackground(false);
    outerCols->addWidget(leftScroll, 3);

    // Rich 2-column Right Preview Pane (path, size, modified date & quick actions)
    m_previewPane = new QWidget(this);
    m_previewPane->setFixedWidth(250);
    m_previewPane->setStyleSheet("QWidget { background: rgba(128,128,136,16); border: 1px solid rgba(128,128,136,36); border-radius: 10px; }");
    auto *pvl = new QVBoxLayout(m_previewPane);
    pvl->setContentsMargins(14, 14, 14, 14);
    pvl->setSpacing(8);
    m_prevTitle = new QLabel("<b>Snelle preview</b>", m_previewPane);
    m_prevTitle->setWordWrap(true);
    m_prevTitle->setStyleSheet("font-size: 14px; border: none; background: transparent;");
    m_prevMeta = new QLabel("Typ om apps, bestanden (incl. full-text), valutakoersen (100 USD in EUR) of definities te vinden.", m_previewPane);
    m_prevMeta->setWordWrap(true);
    m_prevMeta->setStyleSheet("font-size: 11px; color: #71717a; border: none; background: transparent;");
    m_prevOpenBtn = new QPushButton("Openen", m_previewPane);
    m_prevOpenBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 12px; font-size: 12px; font-weight: bold; }");
    m_prevOpenBtn->hide();
    connect(m_prevOpenBtn, &QPushButton::clicked, this, [this] {
        if (!m_prevPath.isEmpty()) {
            QProcess::startDetached("xdg-open", {m_prevPath});
            hide();
        }
    });
    m_prevLocBtn = new QPushButton("Bestandslocatie openen", m_previewPane);
    m_prevLocBtn->setStyleSheet("QPushButton { background: rgba(128,128,136,30); border: none; border-radius: 6px; padding: 6px 10px; font-size: 11px; }");
    m_prevLocBtn->hide();
    connect(m_prevLocBtn, &QPushButton::clicked, this, [this] {
        if (!m_prevPath.isEmpty()) {
            emit openPathRequested(QFileInfo(m_prevPath).absolutePath());
            hide();
        }
    });
    pvl->addWidget(m_prevTitle);
    pvl->addWidget(m_prevMeta);
    pvl->addWidget(m_prevOpenBtn);
    pvl->addWidget(m_prevLocBtn);
    pvl->addStretch();
    outerCols->addWidget(m_previewPane);

    m_input->setPlaceholderText("Zoeken naar apps, bestanden, rekenen (25*48) of omrekenen (100 usd in eur)...");
    vl->addWidget(m_input);

    // Instant Calculator / Unit Converter Answer Card
    m_instantCard = new QWidget(this);
    m_instantCard->setStyleSheet("QWidget { background: rgba(0,103,192,22); border: 1px solid rgba(0,103,192,65); border-radius: 10px; }");
    auto *icl = new QHBoxLayout(m_instantCard);
    icl->setContentsMargins(16, 12, 16, 12);
    auto *iTxt = new QVBoxLayout();
    m_instantTitle = new QLabel("Rekenmachine", m_instantCard);
    m_instantTitle->setStyleSheet("font-size: 11px; color: #0067c0; font-weight: bold; border: none; background: transparent;");
    m_instantValue = new QLabel("= 0", m_instantCard);
    m_instantValue->setStyleSheet("font-size: 22px; font-weight: bold; border: none; background: transparent;");
    iTxt->addWidget(m_instantTitle);
    iTxt->addWidget(m_instantValue);
    m_instantCopy = new QPushButton("Kopiëren", m_instantCard);
    m_instantCopy->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-size: 12px; font-weight: bold; }");
    connect(m_instantCopy, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_lastAnswer);
        hide();
    });
    icl->addLayout(iTxt, 1);
    icl->addWidget(m_instantCopy);
    m_instantCard->hide();
    vl->addWidget(m_instantCard);

    auto *hdr = new QLabel("<b>Apps &amp; Systeem</b>", this);
    hdr->setStyleSheet("font-size: 13px;");
    vl->addWidget(hdr);

    // The same apps and search words as the search box of Start
    QStringList order = {"explorer", "settings", "store", "browser", "terminal", "notepad", "calculator", "snip"};
    QList<BuiltinAppEntry> entries = AppIndex::builtinApps();
    std::stable_sort(entries.begin(), entries.end(), [&order](const BuiltinAppEntry &a, const BuiltinAppEntry &b) {
        const auto rank = [&order](const QString &id) { const int i = int(order.indexOf(id)); return i < 0 ? order.size() : i; };
        return rank(a.id) < rank(b.id);
    });
    for (const BuiltinAppEntry &e : std::as_const(entries)) {
        auto *b = new QPushButton(QString("   %1   —   %2").arg(QString(e.name).replace('&', "&&"), e.category), this);
        b->setObjectName("sItem");
        b->setProperty("searchWords", QString(e.name + ' ' + e.keywords).toLower());
        b->setIcon(WinIcons::forAppId(e.id, 24));
        b->setIconSize(QSize(22, 22));
        b->setFocusPolicy(Qt::NoFocus);
        const QString appId = e.id;
        connect(b, &QPushButton::clicked, this, [this, appId] {
            hide();
            emit openAppRequested(appId);
        });
        vl->addWidget(b);
        m_appBtns << b;
    }

    // Dynamic file search results container
    m_fileResultsBox = new QWidget(this);
    auto *fvl = new QVBoxLayout(m_fileResultsBox);
    fvl->setContentsMargins(0, 4, 0, 0);
    fvl->setSpacing(4);
    m_fileResultsBox->hide();
    vl->addWidget(m_fileResultsBox);

    // Web search action
    m_webBtn = new QPushButton(this);
    m_webBtn->setObjectName("sItem");
    m_webBtn->setIcon(WinIcons::browser(22));
    m_webBtn->setIconSize(QSize(22, 22));
    m_webBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_webBtn, &QPushButton::clicked, this, [this] {
        const QString url = "https://duckduckgo.com/?q=" + QString::fromUtf8(QUrl::toPercentEncoding(m_input->text().trimmed()));
        QProcess::startDetached("xdg-open", {url});
        hide();
    });
    m_webBtn->hide();
    vl->addWidget(m_webBtn);
    vl->addStretch();

    connect(m_input, &QLineEdit::textChanged, this, &SearchPopup::updateResults);
    // Enter activates the first visible result: apps, then files and actions, then the web search
    connect(m_input, &QLineEdit::returnPressed, this, [this] {
        if (m_input->text().trimmed().isEmpty()) return;
        for (auto *b : m_appBtns) {
            if (b->isVisible()) { b->click(); return; }
        }
        for (auto *b : m_fileResultsBox->findChildren<QPushButton *>()) {
            if (b->isVisible() && b->isEnabled()) { b->click(); return; }
        }
        if (m_webBtn->isVisible()) m_webBtn->click();
    });
    setDarkTheme(false);
}

void SearchPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 12, m_dark, false);
}

void SearchPopup::updateResults(const QString &t)
{
    const QString q = t.trimmed();
    const QString ql = q.toLower();

    // 1. Instant Calculator, Currency Converter, Dictionary or Unit Conversion
    QString ans, unitTitle;
    const QString curAns = AppIndex::evaluateCurrency(q);
    const QString dictAns = AppIndex::lookupDictionary(q);
    if (!curAns.isEmpty()) {
        m_lastAnswer = curAns;
        m_instantTitle->setText("Valutakoers (inline)");
        m_instantValue->setText(curAns);
        m_instantCard->show();
    } else if (!dictAns.isEmpty()) {
        m_lastAnswer = dictAns;
        m_instantTitle->setText("Woordenboek");
        m_instantValue->setText(dictAns);
        m_instantCard->show();
    } else if (tryEvaluateUnits(q, unitTitle, ans)) {
        m_lastAnswer = ans;
        m_instantTitle->setText(unitTitle);
        m_instantValue->setText("= " + ans);
        m_instantCard->show();
    } else if (tryEvaluateMath(q, ans)) {
        m_lastAnswer = ans;
        m_instantTitle->setText("Rekenmachine (inline)");
        m_instantValue->setText("= " + ans);
        m_instantCard->show();
    } else {
        m_instantCard->hide();
    }

    // 2. Filter apps
    int shownApps = 0;
    for (auto *b : m_appBtns) {
        const bool match = ql.isEmpty() || b->property("searchWords").toString().contains(ql);
        b->setVisible(match && shownApps < (ql.isEmpty() ? 8 : 5));
        if (!b->isHidden()) ++shownApps;
    }

    // 3. System Actions + External .desktop Apps + Instant Indexed Files
    if (auto *fvl = qobject_cast<QVBoxLayout *>(m_fileResultsBox->layout())) {
        while (QLayoutItem *it = fvl->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        int totalDynamic = 0;
        if (ql.size() >= 2) {
            // 3.0a Windows 11 25H2 Inline System Toggles (Dark Mode, Bluetooth, Wi-Fi, DND)
            auto addInlineToggle = [&](const QString &title, bool checked, std::function<void(bool)> onToggle) {
                auto *rowW = new QWidget(m_fileResultsBox);
                auto *rl = new QHBoxLayout(rowW);
                rl->setContentsMargins(10, 4, 10, 4);
                auto *lbl = new QLabel("<b>" + title + "</b>  <span style='color:#71717a;font-size:11px;'>(Direct schakelen)</span>", rowW);
                auto *chk = new QCheckBox(checked ? "Aan" : "Uit", rowW);
                chk->setChecked(checked);
                connect(chk, &QCheckBox::toggled, rowW, [chk, onToggle](bool on) {
                    chk->setText(on ? "Aan" : "Uit");
                    onToggle(on);
                });
                rl->addWidget(lbl, 1);
                rl->addWidget(chk);
                fvl->addWidget(rowW);
                ++totalDynamic;
            };
            if (ql.contains("donker") || ql.contains("dark")) {
                addInlineToggle("Donkere modus", QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool(),
                                [this](bool on) { emit systemActionRequested(on ? "dark_on" : "dark_off"); });
            }
            if ((ql.contains("bluetooth") || ql == "bt") && SysBackends::radioHardwarePresent("bluetooth")) {
                addInlineToggle("Bluetooth", m_radioOn.value("bluetooth"), [](bool on) { QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"}); });
            }
            if ((ql.contains("wifi") || ql.contains("wi-fi")) && SysBackends::radioHardwarePresent("wifi")) {
                addInlineToggle("Wi-Fi", m_radioOn.value("wifi"), [](bool on) { QProcess::startDetached("nmcli", {"radio", "wifi", on ? "on" : "off"}); });
            }
            if (ql.contains("storen") || ql.contains("dnd")) {
                addInlineToggle("Niet storen", QSettings("Arento", "ArentoOS").value("notifications/dnd", false).toBool(),
                                [](bool on) { QSettings("Arento", "ArentoOS").setValue("notifications/dnd", on); });
            }

            // 3.0b Full-Text File Search Hits (updates right 2-column preview pane!)
            const auto ftHits = AppIndex::searchFullText(q, 3);
            for (const auto &hit : ftHits) {
                const QFileInfo fi(hit.filePath);
                auto *fb = new QPushButton(QString("%1  —  %2").arg(fi.fileName(), hit.snippet.left(42)), m_fileResultsBox);
                fb->setIcon(WinIcons::fluentGlyph("document", 16, palette().color(QPalette::ButtonText)));
                    fb->setObjectName("sItem");
                fb->setFocusPolicy(Qt::NoFocus);
                connect(fb, &QPushButton::clicked, this, [this, fi, snip = hit.snippet] {
                    m_prevPath = fi.absoluteFilePath();
                    m_prevTitle->setText("<b>" + fi.fileName() + "</b>");
                    m_prevMeta->setText(QString("Pad: %1\nGrootte: %2 KB\nGewijzigd: %3\n\nFragment: \"%4\"")
                        .arg(fi.absolutePath())
                        .arg(qMax<qint64>(1, fi.size() / 1024))
                        .arg(fi.lastModified().toString("dd-MM-yyyy HH:mm"), snip));
                    m_prevOpenBtn->show();
                    m_prevLocBtn->show();
                });
                fvl->addWidget(fb);
                ++totalDynamic;
            }

            // 3.0 Instant Calculator & Unit Conversion
            const QString mathRes = AppIndex::evaluateQuickMath(q);
            if (!mathRes.isEmpty()) {
                auto *mb = new QPushButton(QString("%1   \u2192   %2   (klik om te kopiëren)").arg(q, mathRes), m_fileResultsBox);
                mb->setIcon(WinIcons::fluentGlyph("apps", 16, palette().color(QPalette::ButtonText)));
                    mb->setObjectName("sItem");
                mb->setFocusPolicy(Qt::NoFocus);
                connect(mb, &QPushButton::clicked, this, [this, mathRes] {
                    QApplication::clipboard()->setText(mathRes.startsWith("= ") ? mathRes.mid(2) : mathRes);
                    hide();
                });
                fvl->addWidget(mb);
                ++totalDynamic;
            }

            // 3.1 Plug-in Search Providers
            const auto plugRes = ArentoPlugin::Registry::instance().querySearch(q, 3);
            for (const auto &pr : plugRes) {
                auto *pb = new QPushButton(pr.title + "   —   " + pr.subtitle, m_fileResultsBox);
                pb->setIcon(WinIcons::fluentGlyph("app", 16, palette().color(QPalette::ButtonText)));
                    pb->setObjectName("sItem");
                pb->setFocusPolicy(Qt::NoFocus);
                connect(pb, &QPushButton::clicked, this, [this, fn = pr.onActivate] {
                    hide();
                    if (fn) fn();
                });
                fvl->addWidget(pb);
                ++totalDynamic;
            }

            // 3a. Natural Dutch/English System Actions
            const auto actions = AppIndex::matchSystemActions(q, 3);
            if (!actions.isEmpty()) {
                auto *ah = new QLabel("<b>Systeemacties</b>", m_fileResultsBox);
                ah->setStyleSheet("font-size: 12px; margin-top: 4px;");
                fvl->addWidget(ah);
                for (const auto &act : actions) {
                    auto *ab = new QPushButton(act.title + "   —   " + act.subtitle, m_fileResultsBox);
                    ab->setIcon(WinIcons::fluentGlyph("run", 16, palette().color(QPalette::ButtonText)));
                    ab->setObjectName("sItem");
                    ab->setFocusPolicy(Qt::NoFocus);
                    const QString aid = act.id;
                    connect(ab, &QPushButton::clicked, this, [this, aid] {
                        hide();
                        emit systemActionRequested(aid);
                    });
                    fvl->addWidget(ab);
                    ++totalDynamic;
                }
            }

            // 3b. Installed Linux / Flatpak .desktop Apps
            const auto extApps = AppIndex::searchApps(q, 4);
            if (!extApps.isEmpty()) {
                auto *eh = new QLabel("<b>Geïnstalleerde apps</b>", m_fileResultsBox);
                eh->setStyleSheet("font-size: 12px; margin-top: 4px;");
                fvl->addWidget(eh);
                for (const auto &app : extApps) {
                    auto *eb = new QPushButton("   " + app.name, m_fileResultsBox);
                    eb->setObjectName("sItem");
                    eb->setIcon(AppIndex::iconForApp(app, 20));
                    eb->setIconSize(QSize(20, 20));
                    eb->setFocusPolicy(Qt::NoFocus);
                    connect(eb, &QPushButton::clicked, this, [this, app] {
                        hide();
                        AppIndex::launchApp(app);
                    });
                    fvl->addWidget(eb);
                    ++totalDynamic;
                }
            }

            // 3c. Instant in-memory File Index search
            const QStringList files = AppIndex::searchFiles(q, 4);
            if (!files.isEmpty()) {
                auto *fh = new QLabel("<b>Bestanden op deze pc</b>", m_fileResultsBox);
                fh->setStyleSheet("font-size: 12px; margin-top: 4px;");
                fvl->addWidget(fh);
                for (const QString &fPath : files) {
                    const QFileInfo fi(fPath);
                    auto *fb = new QPushButton("   " + fi.fileName() + "   —   " + fi.dir().dirName(), m_fileResultsBox);
                    fb->setObjectName("sItem");
                    fb->setIcon(fi.isDir() ? WinIcons::folder(20) : WinIcons::fileDoc(20));
                    fb->setIconSize(QSize(20, 20));
                    fb->setFocusPolicy(Qt::NoFocus);
                    const QString fp = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();
                    connect(fb, &QPushButton::clicked, this, [this, fp] {
                        hide();
                        emit openPathRequested(fp);
                    });
                    fvl->addWidget(fb);
                    ++totalDynamic;
                }
            }
        }
        m_fileResultsBox->setVisible(totalDynamic > 0);
    }

    // 4. Web search option
    if (!q.isEmpty()) {
        m_webBtn->setText(QString("   Op internet zoeken naar \"%1\"").arg(q));
        m_webBtn->show();
    } else {
        m_webBtn->hide();
    }
}

void SearchPopup::focusInput()
{
    m_input->clear();
    updateResults(QString());
    m_input->setFocus();
    // For the switches between the results
    AsyncProc::run("nmcli", {"-t", "-f", "WIFI", "radio"}, this, [this](int code, const QString &out, const QString &) {
        m_radioOn["wifi"] = code == 0 && out.trimmed() == QLatin1String("enabled");
    }, 3000);
    AsyncProc::run("env", {"LC_ALL=C", "bluetoothctl", "show"}, this, [this](int code, const QString &out, const QString &) {
        m_radioOn["bluetooth"] = code == 0 && out.contains(QLatin1String("Powered: yes"));
    }, 3000);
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
    hint->setObjectName("kbHint");
    hint->setStyleSheet("color: palette(mid); background: transparent; border: 1px solid rgba(128,128,128,120); border-radius: 4px; padding: 2px 6px; font-size: 10px;");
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
        b->setProperty("xkb", xkb);
        b->setProperty("layoutName", QString::fromUtf8(k.name));
        connect(b, &QPushButton::clicked, this, [this, myIdx, sLbl, xkb] {
            if (!SysBackends::applyKeyboardLayout(xkb))
                return; // keep the previous selection
            setActiveIndex(myIdx);
            emit layoutSelected(sLbl, xkb);
            hide();
        });
        vl->addWidget(b);
        m_items << b;
        ++idx;
    }
    {
        // Highlight the layout that is really active (saved by Settings or this popup)
        const QString saved = SysBackends::activeKeyboardLayout();
        int active = 0;
        for (int i = 0; i < idx; ++i)
            if (kbs[i].xkb == saved) active = i;
        setActiveIndex(active);
    }

    auto *footer = new QWidget(this);
    footer->setObjectName("kbFooter");
    footer->setFixedHeight(42);
    auto *fl = new QHBoxLayout(footer);
    fl->setContentsMargins(12, 0, 12, 0);
    auto *more = new QPushButton("Meer toetsenbordinstellingen", footer);
    more->setObjectName("kbMore");
    connect(more, &QPushButton::clicked, this, &KeyboardPopup::openSettingsRequested);
    fl->addWidget(more);
    fl->addStretch();

    outer->addWidget(body, 1);
    outer->addWidget(footer);
}

void KeyboardPopup::syncActiveLayout()
{
    // The layout may have been changed in Settings since the last time
    const QString saved = SysBackends::activeKeyboardLayout();
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i]->property("xkb").toString() == saved)
            setActiveIndex(i);
}

QString KeyboardPopup::activateNext()
{
    syncActiveLayout();
    if (m_items.isEmpty())
        return QString();
    const int idx = (m_active + 1) % int(m_items.size());
    m_items.at(idx)->click(); // applies the layout; the selection only moves when that worked
    return m_active == idx ? m_items.at(idx)->property("layoutName").toString() : QString();
}

void KeyboardPopup::showEvent(QShowEvent *event)
{
    syncActiveLayout();
    QWidget::showEvent(event);
}

void KeyboardPopup::setActiveIndex(int idx)
{
    m_active = idx;
    for (int i = 0; i < m_items.size(); ++i) {
        const bool on = (i == m_active);
        const bool dark = property("darkTheme").toBool();
        const QString ink = dark ? "#f3f3f3" : "#1a1a1a";
        m_items[i]->setStyleSheet(on
            ? QString("QPushButton { background: %1; color: %2; border: none; border-left: 3px solid %3; border-radius: 6px; padding: 7px 10px; text-align: left; font-size: 12px; }")
                  .arg(dark ? "rgba(255,255,255,22)" : "#e8e8ee", ink, dark ? "#60cdff" : "#0067c0")
            : QString("QPushButton { background: transparent; color: %1; border: none; border-radius: 6px; padding: 7px 10px; text-align: left; font-size: 12px; }"
                      "QPushButton:hover { background: %2; }").arg(dark ? "#d4d4d8" : "#3f3f46", dark ? "rgba(255,255,255,14)" : "rgba(0,0,0,8)"));
    }
}

// ============================================================================
// 5. TrayOverflowPopup (Exact Windows 11 Light Mode — screenshot 14)
// ============================================================================
TrayOverflowPopup::TrayOverflowPopup(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("ovPop");
    new QGridLayout(this);
    setDarkTheme(false);
    setItems({});
}

void TrayOverflowPopup::setItems(const QList<SniTrayItem> &items)
{
    auto *grid = static_cast<QGridLayout *>(layout());
    while (QLayoutItem *it = grid->takeAt(0)) {
        if (QWidget *w = it->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete it;
    }
    grid->setContentsMargins(10, 10, 10, 10);
    grid->setSpacing(4);
    if (items.isEmpty()) {
        auto *lbl = new QLabel("Geen verborgen pictogrammen", this);
        lbl->setObjectName("ovEmpty");
        lbl->setAlignment(Qt::AlignCenter);
        grid->addWidget(lbl, 0, 0);
        setFixedSize(216, 56);
        return;
    }
    constexpr int kColumns = 5;
    int i = 0;
    for (const SniTrayItem &item : items) {
        auto *b = new QPushButton(this);
        b->setObjectName("ovItem");
        QIcon ic = !item.iconName.isEmpty() ? QIcon::fromTheme(item.iconName) : QIcon();
        if (ic.isNull()) ic = WinIcons::fluentGlyph("app", 16);
        b->setIcon(ic);
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(36, 36);
        b->setToolTip(item.title);
        b->setAccessibleName(item.title);
        b->setFocusPolicy(Qt::TabFocus);
        b->setContextMenuPolicy(Qt::CustomContextMenu);
        const QString svc = item.service;
        const QString path = item.objectPath;
        connect(b, &QPushButton::clicked, this, [this, b, svc, path] {
            const QPoint gp = b->mapToGlobal(b->rect().center());
            hide();
            emit itemActivated(svc, path, gp.x(), gp.y());
        });
        connect(b, &QWidget::customContextMenuRequested, this, [this, b, svc, path](const QPoint &p) {
            const QPoint gp = b->mapToGlobal(p);
            QMenu m(this);
            m.addAction("Weergeven op de taakbalk", this, [this, svc] { emit itemRestoreRequested(svc); });
            m.addAction("App-contextmenu openen", this, [this, svc, path, gp] {
                emit itemContextMenuRequested(svc, path, gp.x(), gp.y());
            });
            m.exec(gp);
        });
        grid->addWidget(b, i / kColumns, i % kColumns);
        ++i;
    }
    const int rows = (items.size() + kColumns - 1) / kColumns;
    setFixedSize(216, 20 + rows * 36 + (rows - 1) * 4);
}

// ============================================================================
// 6. WidgetsPopup (Exact Windows 11 Light Mode — screenshots 17–19)
// ============================================================================
namespace {
QString widgetsPopupStyle(bool dark);
}

WidgetsPopup::WidgetsPopup(QWidget *parent)
    : QWidget(parent)
{
    setFixedSize(700, 560);
    setAttribute(Qt::WA_StyledBackground, true);
    setObjectName("widPop");
    setStyleSheet(widgetsPopupStyle(false));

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
    rWid->setObjectName("railTab");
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
    bl->setContentsMargins(18, 16, 18, 16);
    bl->setSpacing(10);

    auto *headRow = new QHBoxLayout;
    auto *head = new QLabel("<b>Widgets</b>", board);
    head->setStyleSheet("font-size: 18px;");
    auto *addWidBtn = new QPushButton("+ Widget toevoegen", board);
    addWidBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 5px 12px; font-size: 11px; font-weight: bold; }");
    connect(addWidBtn, &QPushButton::clicked, this, [this, addWidBtn] {
        QMenu m(addWidBtn);
        const QList<QPair<QString, QString>> catalog = {
            {"weather", "Weer"}, {"media", "Mediabediening"}, {"sysmon", "CPU/GPU-grafiek (Live)"},
            {"todo", "Takenlijst (To-Do)"}, {"pomodoro", "Pomodoro-timer"},
            {"rss", "Eigen RSS-feed"}
        };
        for (const auto &c : catalog) {
            auto *act = m.addAction(c.second);
            act->setCheckable(true);
            act->setChecked(m_widgetOrder.contains(c.first));
            connect(act, &QAction::toggled, this, [this, id = c.first](bool on) { setWidgetEnabled(id, on); });
        }
        m.exec(addWidBtn->mapToGlobal(QPoint(0, addWidBtn->height())));
    });
    headRow->addWidget(head);
    headRow->addStretch();
    headRow->addWidget(addWidBtn);
    bl->addLayout(headRow);

    QSettings wCfg("Arento", "ArentoOS");
    const QStringList defOrder = {"weather", "media", "sysmon", "todo", "pomodoro", "rss"};
    m_widgetOrder = knownWidgets(wCfg.value("widgets/order", defOrder).toStringList());
    m_rssUrl = wCfg.value("widgets/rssUrl", "https://feeds.nos.nl/nosnieuwsalgemeen").toString();
    for (const QString &id : defOrder)
        m_widgetSizes.insert(id, wCfg.value("widgets/size_" + id, int(WidgetSize::Medium)).toInt());

    m_pomoTimer = new QTimer(this);
    m_pomoTimer->setInterval(1000);
    connect(m_pomoTimer, &QTimer::timeout, this, [this] {
        if (m_pomoRunning && m_pomoSeconds > 0) --m_pomoSeconds;
        if (m_pomoSeconds == 0) {
            // Stop at 00:00: the timer must not keep ticking and the button must offer a new start
            m_pomoRunning = false;
            m_pomoTimer->stop();
            if (m_pomoLbl && m_pomoLbl->parentWidget()) {
                if (auto *b = m_pomoLbl->parentWidget()->findChild<QPushButton *>("pomoStart"))
                    b->setText("Start");
            }
        }
        if (m_pomoLbl)
            m_pomoLbl->setText(QString("<b>%1:%2</b>").arg(m_pomoSeconds / 60, 2, 10, QChar('0')).arg(m_pomoSeconds % 60, 2, 10, QChar('0')));
    });

    auto *scroll = new QScrollArea(board);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");
    scroll->viewport()->setAutoFillBackground(false);
    m_boardGridHost = new QWidget(scroll);
    m_boardGridHost->setStyleSheet("background: transparent;");
    scroll->setWidget(m_boardGridHost);
    bl->addWidget(scroll, 1);

    rebuildBoard();

    auto *statTimer = new QTimer(this);
    connect(statTimer, &QTimer::timeout, this, &WidgetsPopup::refreshSystemStats);
    statTimer->start(2000);
    refreshSystemStats();

    // Real weather: same open-meteo source as the taskbar weather pill
    auto *weatherTimer = new QTimer(this);
    connect(weatherTimer, &QTimer::timeout, this, &WidgetsPopup::fetchWeather);
    weatherTimer->start(15 * 60 * 1000);
    QTimer::singleShot(1500, this, &WidgetsPopup::fetchWeather);

    hl->addWidget(rail);
    hl->addWidget(board, 1);
}

QStringList WidgetsPopup::knownWidgets(const QStringList &saved)
{
    static const QStringList known = {"weather", "media", "sysmon", "todo", "pomodoro", "rss"};
    QStringList ids;
    for (const QString &s : saved) {
        const QString id = s == QLatin1String("stocks") ? QStringLiteral("media") : s;
        if (known.contains(id) && !ids.contains(id))
            ids << id;
    }
    return ids;
}

void WidgetsPopup::setWidgetEnabled(const QString &id, bool enabled)
{
    if (enabled && !m_widgetOrder.contains(id)) m_widgetOrder << id;
    else if (!enabled) m_widgetOrder.removeAll(id);
    QSettings("Arento", "ArentoOS").setValue("widgets/order", m_widgetOrder);
    rebuildBoard();
}

void WidgetsPopup::setWidgetSize(const QString &id, WidgetSize sz)
{
    m_widgetSizes.insert(id, int(sz));
    QSettings("Arento", "ArentoOS").setValue("widgets/size_" + id, int(sz));
    rebuildBoard();
}

WidgetsPopup::WidgetSize WidgetsPopup::widgetSize(const QString &id) const
{
    return static_cast<WidgetSize>(m_widgetSizes.value(id, int(WidgetSize::Medium)));
}

bool WidgetsPopup::moveWidget(const QString &id, int delta)
{
    const int idx = m_widgetOrder.indexOf(id);
    const int next = idx + delta;
    if (idx < 0 || next < 0 || next >= m_widgetOrder.size()) return false;
    m_widgetOrder.move(idx, next);
    QSettings("Arento", "ArentoOS").setValue("widgets/order", m_widgetOrder);
    rebuildBoard();
    return true;
}

void WidgetsPopup::setRssFeedUrl(const QString &url)
{
    m_rssUrl = url.trimmed();
    QSettings("Arento", "ArentoOS").setValue("widgets/rssUrl", m_rssUrl);
    rebuildBoard();
}

QWidget *WidgetsPopup::buildWidgetCard(const QString &id, QWidget *parent)
{
    auto *card = new QWidget(parent);
    card->setObjectName("wCard");
    const WidgetSize sz = widgetSize(id);
    card->setMinimumHeight(sz == WidgetSize::Small ? 96 : (sz == WidgetSize::Large ? 170 : 132));
    auto *vl = new QVBoxLayout(card);
    vl->setContentsMargins(14, 10, 14, 10);
    vl->setSpacing(6);

    // Compact header with size (Klein/Middel/Groot) + reorder + remove controls
    auto *hdr = new QHBoxLayout;
    QString title = id;
    if (id == "weather") title = "Weer";
    else if (id == "media") title = "Mediabediening";
    else if (id == "sysmon") title = "CPU / GPU-grafiek (Live)";
    else if (id == "todo") title = "Takenlijst";
    else if (id == "pomodoro") title = "Pomodoro-timer";
    else if (id == "rss") title = "Eigen RSS-feed";

    auto *tl = new QLabel("<b>" + title + "</b>", card);
    tl->setStyleSheet("font-size: 12px;");
    auto *optBtn = new QPushButton("\u22EF", card);
    optBtn->setFixedSize(24, 20);
    optBtn->setFocusPolicy(Qt::NoFocus);
    optBtn->setStyleSheet("QPushButton { background: transparent; color: #71717a; border: none; font-size: 13px; padding: 0; }"
                          "QPushButton:hover { background: rgba(128,128,128,40); border-radius: 4px; }");
    connect(optBtn, &QPushButton::clicked, this, [this, id, optBtn] {
        QMenu m(optBtn);
        m.addAction("Formaat: Klein", this, [this, id] { setWidgetSize(id, WidgetSize::Small); });
        m.addAction("Formaat: Middel", this, [this, id] { setWidgetSize(id, WidgetSize::Medium); });
        m.addAction("Formaat: Groot (breed)", this, [this, id] { setWidgetSize(id, WidgetSize::Large); });
        m.addSeparator();
        m.addAction("Omhoog verplaatsen", this, [this, id] { moveWidget(id, -1); });
        m.addAction("Omlaag verplaatsen", this, [this, id] { moveWidget(id, 1); });
        m.addSeparator();
        m.addAction("Widget verwijderen", this, [this, id] { setWidgetEnabled(id, false); });
        m.exec(optBtn->mapToGlobal(QPoint(0, optBtn->height())));
    });
    hdr->addWidget(tl, 1);
    hdr->addWidget(optBtn);
    vl->addLayout(hdr);

    if (id == "weather") {
        auto *wt = new QHBoxLayout;
        auto *wi = new QLabel(card);
        wi->setPixmap(WinIcons::weather(38).pixmap(38, 38));
        m_weatherNowLbl = new QLabel(card);
        m_weatherNowLbl->setWordWrap(true);
        wt->addWidget(wi);
        wt->addWidget(m_weatherNowLbl, 1);
        vl->addLayout(wt);
        m_weatherFcLbl = new QLabel(card);
        m_weatherFcLbl->setWordWrap(true);
        m_weatherFcLbl->setStyleSheet("font-size: 11px;");
        vl->addWidget(m_weatherFcLbl);
        applyWeatherLabels();
    } else if (id == "media") {
        auto *medRow = new QHBoxLayout;
        auto *bPrev = new QPushButton(card); bPrev->setIcon(WinIcons::fluentGlyph("previous", 16, palette().color(QPalette::ButtonText))); bPrev->setFixedSize(30, 26);
        auto *bPlay = new QPushButton(card); bPlay->setIcon(WinIcons::fluentGlyph("play", 16, palette().color(QPalette::ButtonText))); bPlay->setFixedSize(32, 26);
        auto *bNext = new QPushButton(card); bNext->setIcon(WinIcons::fluentGlyph("next", 16, palette().color(QPalette::ButtonText))); bNext->setFixedSize(30, 26);
        bPrev->setToolTip("Vorige");
        bPlay->setToolTip("Afspelen/pauzeren");
        bNext->setToolTip("Volgende");
        connect(bPrev, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"previous"}); });
        connect(bPlay, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"play-pause"}); });
        connect(bNext, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"next"}); });
        medRow->addWidget(bPrev); medRow->addWidget(bPlay); medRow->addWidget(bNext); medRow->addStretch();
        vl->addLayout(medRow);
    } else if (id == "sysmon") {
        m_cpuLbl = new QLabel("CPU: meten...", card);
        m_cpuLbl->setStyleSheet("font-size: 13px; font-weight: bold; color: #0067c0;");
        m_ramLbl = new QLabel("Geheugen / GPU: meten...", card);
        m_ramLbl->setStyleSheet("font-size: 11px;");
        m_graphLbl = new QLabel(cpuSparkline(), card);
        m_graphLbl->setToolTip("CPU-gebruik (laatste 28 seconden, /proc/stat)");
        m_graphLbl->setStyleSheet("font-family: monospace; font-size: 15px; color: #0067c0;");
        vl->addWidget(m_cpuLbl);
        vl->addWidget(m_ramLbl);
        vl->addWidget(m_graphLbl);
    } else if (id == "todo") {
        auto *todoRow = new QHBoxLayout;
        auto *todoIn = new QLineEdit(card);
        todoIn->setPlaceholderText("Nieuwe taak...");
        auto *todoAdd = new QPushButton("+", card);
        todoAdd->setFixedSize(26, 26);
        todoAdd->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; font-weight: bold; }");
        todoRow->addWidget(todoIn, 1);
        todoRow->addWidget(todoAdd);
        vl->addLayout(todoRow);
        auto *todoBox = new QWidget(card);
        auto *todoVl = new QVBoxLayout(todoBox);
        todoVl->setContentsMargins(0, 0, 0, 0);
        todoVl->setSpacing(2);
        vl->addWidget(todoBox);
        auto addItem = [todoBox, todoVl](const QString &txt, bool save) {
            if (txt.trimmed().isEmpty()) return;
            auto *chk = new QCheckBox(txt.trimmed(), todoBox);
            // Stored trimmed, so it must be removed trimmed too
            const QString key = txt.trimmed();
            connect(chk, &QCheckBox::toggled, chk, [chk, key](bool done) {
                if (done) {
                    QSettings cfg("Arento", "ArentoOS");
                    QStringList l = cfg.value("widgets/todos").toStringList();
                    for (QString &e : l) e = e.trimmed();
                    l.removeAll(key);
                    cfg.setValue("widgets/todos", l);
                    chk->deleteLater();
                }
            });
            todoVl->addWidget(chk);
            if (save) {
                QSettings cfg("Arento", "ArentoOS");
                QStringList l = cfg.value("widgets/todos").toStringList();
                l << txt.trimmed();
                cfg.setValue("widgets/todos", l);
            }
        };
        for (const QString &t : QSettings("Arento", "ArentoOS").value("widgets/todos", QStringList{"Arento Store verkennen"}).toStringList())
            addItem(t, false);
        auto sub = [todoIn, addItem] { addItem(todoIn->text(), true); todoIn->clear(); };
        connect(todoAdd, &QPushButton::clicked, this, sub);
        connect(todoIn, &QLineEdit::returnPressed, this, sub);
    } else if (id == "pomodoro") {
        m_pomoLbl = new QLabel(QString("<b>%1:%2</b>").arg(m_pomoSeconds / 60, 2, 10, QChar('0')).arg(m_pomoSeconds % 60, 2, 10, QChar('0')), card);
        m_pomoLbl->setStyleSheet("font-size: 20px; color: #0067c0;");
        auto *pr = new QHBoxLayout;
        auto *startB = new QPushButton(m_pomoRunning ? "Pauze" : "Start", card);
        startB->setObjectName("pomoStart");
        auto *rstB = new QPushButton("Reset", card);
        connect(startB, &QPushButton::clicked, this, [this, startB] {
            if (!m_pomoRunning && m_pomoSeconds == 0) {
                m_pomoSeconds = 25 * 60; // finished: start a fresh session
                if (m_pomoLbl) m_pomoLbl->setText("<b>25:00</b>");
            }
            m_pomoRunning = !m_pomoRunning;
            startB->setText(m_pomoRunning ? "Pauze" : "Start");
            if (m_pomoRunning) m_pomoTimer->start(); else m_pomoTimer->stop();
        });
        connect(rstB, &QPushButton::clicked, this, [this, startB] {
            m_pomoRunning = false;
            m_pomoTimer->stop();
            m_pomoSeconds = 25 * 60;
            startB->setText("Start");
            if (m_pomoLbl) m_pomoLbl->setText("<b>25:00</b>");
        });
        pr->addWidget(m_pomoLbl, 1);
        pr->addWidget(startB);
        pr->addWidget(rstB);
        vl->addLayout(pr);
    } else if (id == "rss") {
        auto *rssRow = new QHBoxLayout;
        auto *rssEdit = new QLineEdit(m_rssUrl, card);
        rssEdit->setPlaceholderText("RSS-feed URL...");
        auto *rssSave = new QPushButton("Opslaan", card);
        connect(rssSave, &QPushButton::clicked, this, [this, rssEdit] { setRssFeedUrl(rssEdit->text()); });
        rssRow->addWidget(rssEdit, 1);
        rssRow->addWidget(rssSave);
        vl->addLayout(rssRow);
        auto *feedLbl = new QLabel(QString("Actieve feed: <span style='color:#0067c0;'>%1</span>").arg(m_rssUrl.left(42).toHtmlEscaped()), card);
        feedLbl->setWordWrap(true);
        vl->addWidget(feedLbl);
    }
    vl->addStretch();
    return card;
}

void WidgetsPopup::rebuildBoard()
{
    if (!m_boardGridHost) return;
    m_cpuLbl = nullptr;
    m_ramLbl = nullptr;
    m_graphLbl = nullptr;
    m_weatherNowLbl = nullptr;
    m_weatherFcLbl = nullptr;
    m_pomoLbl = nullptr;
    if (m_boardGridHost->layout()) {
        QLayoutItem *it;
        while ((it = m_boardGridHost->layout()->takeAt(0)) != nullptr) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        delete m_boardGridHost->layout();
    }
    auto *grid = new QGridLayout(m_boardGridHost);
    grid->setContentsMargins(0, 0, 4, 0);
    grid->setSpacing(10);
    int row = 0, col = 0;
    for (const QString &id : m_widgetOrder) {
        auto *card = buildWidgetCard(id, m_boardGridHost);
        const bool wide = (widgetSize(id) == WidgetSize::Large);
        if (wide) {
            if (col != 0) { ++row; col = 0; }
            grid->addWidget(card, row, 0, 1, 2);
            ++row;
        } else {
            grid->addWidget(card, row, col);
            if (++col >= 2) { col = 0; ++row; }
        }
    }
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(row + 1, 1);
}

void QuickSettingsPopup::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(quickSettingsStyle(dark));
    // Tile icons are tinted per state and theme (white/black on the accent)
    rebuildScrollableTiles();
    FluentFont::retint(this, dark);
    update();
}

void NotificationCalendarPopup::setDarkTheme(bool dark)
{
    m_darkTheme = dark;
    if (dark) {
        setStyleSheet(
            "QWidget#notifCard, QWidget#calCard { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPushButton { background: #2d2d32; color: #f3f3f3; border: 1px solid #404048; border-radius: 6px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #383842; }");
    } else {
        setStyleSheet(
            "QWidget#notifCard, QWidget#calCard { background-color: rgba(240, 240, 243, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 4px 10px; font-size: 12px; }"
            "QPushButton:hover { background: #f0f0f4; }");
    }
    // The cards have their own sheets (they win over this popup's), so restyle them too
    if (m_notifCard)
        m_notifCard->setStyleSheet(notifCardStyle(dark));
    if (m_calCard)
        m_calCard->setStyleSheet(calCardStyle(dark));
    if (m_calendar)
        m_calendar->setDarkTheme(dark);
    FluentFont::retint(this, dark);
    if (m_dndBtn)
        m_dndBtn->setIcon(notifBellOffIcon(dark ? QColor("#f3f3f3") : QColor("#1a1a1a")));
    updateFocusButton();
}

bool NotificationCalendarPopup::calendarCollapsed() const
{
    return m_calendar && m_calendar->isHidden();
}

void NotificationCalendarPopup::setCalendarCollapsed(bool collapsed)
{
    if (!m_calendar || !m_notifCard)
        return;
    m_calendar->setVisible(!collapsed);
    // The notifications card always takes the height the calendar card leaves, so a
    // folded calendar hands its space to the notifications, like Windows
    m_notifCard->setMaximumHeight(QWIDGETSIZE_MAX);
    if (m_calCollapseBtn) {
        const QString tip = collapsed ? QStringLiteral("Kalender uitvouwen") : QStringLiteral("Kalender samenvouwen");
        m_calCollapseBtn->setToolTip(tip);
        m_calCollapseBtn->setAccessibleName(tip);
        FluentFont::tag(m_calCollapseBtn, collapsed ? QStringLiteral("chevron_up") : QStringLiteral("chevron_down"), 14);
        FluentFont::retint(m_calCollapseBtn, m_darkTheme);
    }
}

void NotificationCalendarPopup::fitToHeight(int maxHeight)
{
    const int h = qBound(360, maxHeight, int(kNaturalHeight));
    if (height() != h)
        setFixedSize(width(), h);
    // On short screens (e.g. 1280x720) the month view does not fit: fold it away
    // automatically, and bring it back when there is room again
    if (h < kFullCalendarMinHeight && !calendarCollapsed()) {
        m_calAutoCollapsed = true;
        setCalendarCollapsed(true);
    } else if (h >= kFullCalendarMinHeight && m_calAutoCollapsed) {
        m_calAutoCollapsed = false;
        setCalendarCollapsed(false);
    }
}

QString NotificationCalendarPopup::calCardStyle(bool dark)
{
    if (dark)
        return QStringLiteral(
            "QWidget#calCard { background-color: rgba(36, 36, 40, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QLabel#dateHead { color: #ffffff; font-size: 14px; font-weight: 600; padding: 2px 4px; background: transparent; }"
            "QLabel#agendaList { font-size: 11px; color: #f3f3f3; background: transparent; }"
            "QLabel#focusLabel { font-size: 12px; color: #f3f3f3; background: transparent; }"
            "QPushButton#calCollapseBtn { background: transparent; border: none; border-radius: 4px; }"
            "QPushButton#calCollapseBtn:hover { background: rgba(255,255,255,15); }"
            "QWidget#focusBar { background: #1c1c20; border-top: 1px solid #303036; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#pmBtn { background: #2d2d32; color: #f3f3f3; border: 1px solid #404048; border-radius: 4px; font-size: 14px; }"
            "QPushButton#pmBtn:hover { background: #383842; }"
            "QPushButton#focusBtn { background: #60cdff; color: #000000; border: 1px solid #60cdff; border-radius: 4px; padding: 5px 16px; font-size: 12px; }"
            "QPushButton#focusBtn:hover { background: #5ab9e6; border-color: #5ab9e6; }"
            "QPushButton#focusBtn:pressed { background: #52a6cf; border-color: #52a6cf; }");
    return QStringLiteral(
        "QWidget#calCard { background-color: rgba(243, 243, 246, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
        "QLabel#dateHead { color: #1a1a1a; font-size: 14px; font-weight: 600; padding: 2px 4px; background: transparent; }"
        "QLabel#agendaList { font-size: 11px; color: #1a1a1a; background: transparent; }"
        "QLabel#focusLabel { font-size: 12px; color: #1a1a1a; background: transparent; }"
        "QPushButton#calCollapseBtn { background: transparent; border: none; border-radius: 4px; }"
        "QPushButton#calCollapseBtn:hover { background: rgba(0,0,0,10); }"
        "QWidget#focusBar { background: #e8e8ec; border-top: 1px solid #d8d8de; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
        "QPushButton#pmBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 4px; font-size: 14px; }"
        "QPushButton#pmBtn:hover { background: #f2f2f5; }"
        "QPushButton#focusBtn { background: #0067c0; color: #ffffff; border: 1px solid #0067c0; border-radius: 4px; padding: 5px 16px; font-size: 12px; }"
        "QPushButton#focusBtn:hover { background: #1975c5; border-color: #1975c5; }"
        "QPushButton#focusBtn:pressed { background: #3183ca; border-color: #3183ca; }");
}

void SearchPopup::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "SearchPopup { background-color: transparent; border: none; border-radius: 12px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QLineEdit { background: #202020; color: #ffffff; border: 1px solid #404040; border-bottom: 2px solid #60cdff; border-radius: 17px; padding: 8px 14px; font-size: 13px; }"
            "QPushButton { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; font-size: 13px; }"
            "QPushButton:hover { background: rgba(255,255,255,14); }");
    } else {
        setStyleSheet(
            "SearchPopup { background-color: transparent; border: none; border-radius: 12px; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 17px; padding: 8px 14px; font-size: 13px; }"
            "QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; font-size: 13px; }"
            "QPushButton:hover { background: rgba(0,0,0,10); }");
    }
}

void KeyboardPopup::setDarkTheme(bool dark)
{
    setProperty("darkTheme", dark);
    setActiveIndex(m_active);
    if (dark) {
        setStyleSheet(
            "KeyboardPopup { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 12px; }"
            "QWidget#kbFooter { background-color: #1c1c1e; border-top: 1px solid #333338; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#kbMore { color: #f3f3f3; background: transparent; border: none; font-size: 12px; text-align: left; padding: 0; }"
            "QPushButton#kbMore:hover { color: #60cdff; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QPushButton { color: #f3f3f3; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; }"
            "QPushButton:hover { background: rgba(255,255,255,14); }");
    } else {
        setStyleSheet(
            "KeyboardPopup { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 12px; }"
            "QWidget#kbFooter { background-color: #e4e4e8; border-top: 1px solid #d4d4d8; border-bottom-left-radius: 12px; border-bottom-right-radius: 12px; }"
            "QPushButton#kbMore { color: #1a1a1a; background: transparent; border: none; font-size: 12px; text-align: left; padding: 0; }"
            "QPushButton#kbMore:hover { color: #0067c0; }"
            "QLabel { color: #1a1a1a; background: transparent; }"
            "QPushButton { color: #1a1a1a; background: transparent; border: none; border-radius: 6px; padding: 8px 12px; text-align: left; }"
            "QPushButton:hover { background: rgba(0,0,0,10); }");
    }
}

void TrayOverflowPopup::paintEvent(QPaintEvent *)
{
    // The window is see-through for its round corners: Qt leaves the background out then
    QPainter p(this);
    QStyleOption opt;
    opt.initFrom(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
}

void TrayOverflowPopup::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "TrayOverflowPopup { background-color: rgba(34, 34, 38, 252); border: 1px solid rgba(255,255,255,24); border-radius: 10px; }"
            "QPushButton { background: transparent; border: none; border-radius: 6px; }"
            "QPushButton:hover { background: rgba(255,255,255,16); }"
            "QLabel#ovEmpty { color: #c5c5c5; font-size: 12px; }");
    } else {
        setStyleSheet(
            "TrayOverflowPopup { background-color: rgba(242, 242, 245, 252); border: 1px solid rgba(0,0,0,26); border-radius: 10px; }"
            "QPushButton { background: transparent; border: none; border-radius: 6px; }"
            "QPushButton:hover { background: rgba(0,0,0,12); }"
            "QLabel#ovEmpty { color: #52525b; font-size: 12px; }");
    }
}

void WidgetsPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintSurface(p, this, rect(), 12, m_dark, false);
}

void WidgetsPopup::refreshSystemStats()
{
    // Read live CPU % from /proc/stat
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly)) {
        const QString line = QString::fromUtf8(sf.readLine()).trimmed();
        const QStringList p = line.split(QRegularExpression("\\s+"));
        if (p.size() >= 5) {
            qint64 idle = p[4].toLongLong();
            qint64 total = 0;
            for (int i = 1; i < p.size(); ++i) total += p[i].toLongLong();
            if (m_prevTotal > 0 && total > m_prevTotal) {
                const int pct = qBound(0, qRound(100.0 * (1.0 - double(idle - m_prevIdle) / double(total - m_prevTotal))), 100);
                if (m_cpuLbl) m_cpuLbl->setText(QString("CPU-gebruik: %1%").arg(pct));
                m_cpuHistory << pct;
                while (m_cpuHistory.size() > 14) m_cpuHistory.removeFirst();
                if (m_graphLbl)
                    m_graphLbl->setText(cpuSparkline());
            }
            m_prevIdle = idle;
            m_prevTotal = total;
        }
    }
    // Read live RAM from /proc/meminfo (readAll() because /proc files report size 0)
    QFile mf("/proc/meminfo");
    if (mf.open(QIODevice::ReadOnly)) {
        qint64 memTotal = 0, memAvail = 0;
        const QStringList lines = QString::fromUtf8(mf.readAll()).split('\n', Qt::SkipEmptyParts);
        for (const QString &ln : lines) {
            if (ln.startsWith("MemTotal:")) memTotal = ln.split(QRegularExpression("\\s+")).value(1).toLongLong();
            else if (ln.startsWith("MemAvailable:")) memAvail = ln.split(QRegularExpression("\\s+")).value(1).toLongLong();
        }
        if (memTotal > 0 && m_ramLbl) {
            const double totGb = memTotal / (1024.0 * 1024.0);
            const double usedGb = (memTotal - memAvail) / (1024.0 * 1024.0);
            m_ramLbl->setText(QString("Geheugen: %1 / %2 GB (%3%)")
                .arg(usedGb, 0, 'f', 1).arg(totGb, 0, 'f', 1)
                .arg(qRound((usedGb / totGb) * 100.0)));
        }
    }
}

namespace {
QString widgetsPopupStyle(bool dark)
{
    // Explicit colours for every interactive control: without them the platform
    // palette (e.g. a dark Fusion palette) rendered buttons as black blocks.
    if (dark) {
        return QStringLiteral(
            "WidgetsPopup { background-color: transparent; border: none; border-radius: 12px; }"
            "QWidget#rail { background: #1e1e22; border-right: 1px solid #303036; border-top-left-radius: 12px; border-bottom-left-radius: 12px; }"
            "QPushButton#railTab { color: #62cbfe; background: #28282e; border: 1px solid #3a3a42; border-radius: 6px; padding: 8px 2px; font-size: 10px; font-weight: bold; }"
            "QWidget#wCard { background: #28282e; border: 1px solid #3a3a42; border-radius: 10px; }"
            "QLabel { color: #f3f3f3; background: transparent; }"
            "QWidget#wCard QPushButton { background: #34343c; color: #f3f3f3; border: 1px solid #4a4a54; border-radius: 6px; padding: 3px 10px; font-size: 12px; }"
            "QWidget#wCard QPushButton:hover { background: #40404a; }"
            "QWidget#wCard QPushButton:pressed { background: #0067c0; color: #ffffff; }"
            "QWidget#wCard QLineEdit { background: #1e1e22; color: #f3f3f3; border: 1px solid #4a4a54; border-radius: 6px; padding: 3px 6px; }"
            "QWidget#wCard QCheckBox { color: #f3f3f3; background: transparent; }"
            "QPlainTextEdit { background: #1e1e22; color: #f3f3f3; border: 1px solid #3a3a42; border-radius: 6px; padding: 6px; font-size: 12px; }");
    }
    return QStringLiteral(
        "WidgetsPopup { background-color: transparent; border: none; border-radius: 12px; }"
        "QWidget#rail { background: #e8e8ee; border-right: 1px solid #d4d4dc; border-top-left-radius: 12px; border-bottom-left-radius: 12px; }"
        "QPushButton#railTab { color: #0067c0; background: #ffffff; border: 1px solid #d4d4dc; border-radius: 6px; padding: 8px 2px; font-size: 10px; font-weight: bold; }"
        "QWidget#wCard { background: #ffffff; border: 1px solid #e0e0e6; border-radius: 10px; }"
        "QLabel { color: #1a1a1a; background: transparent; }"
        "QWidget#wCard QPushButton { background: #f4f4f6; color: #1a1a1a; border: 1px solid #d4d4dc; border-radius: 6px; padding: 3px 10px; font-size: 12px; }"
        "QWidget#wCard QPushButton:hover { background: #e9e9ee; }"
        "QWidget#wCard QPushButton:pressed { background: #0067c0; color: #ffffff; }"
        "QWidget#wCard QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4dc; border-radius: 6px; padding: 3px 6px; }"
        "QWidget#wCard QCheckBox { color: #1a1a1a; background: transparent; }"
        "QPlainTextEdit { background: #f8f8fa; color: #1a1a1a; border: 1px solid #d4d4dc; border-radius: 6px; padding: 6px; font-size: 12px; }");
}

QString wmoCodeToDutchWidget(int code)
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

void WidgetsPopup::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(widgetsPopupStyle(dark));
    applyWeatherLabels();
}

QString WidgetsPopup::cpuSparkline() const
{
    if (m_cpuHistory.isEmpty())
        return QStringLiteral("CPU-geschiedenis wordt verzameld...");
    static const QString bars = QString::fromUtf8("\u2581\u2582\u2583\u2584\u2585\u2586\u2587\u2588");
    QString spark;
    for (int v : m_cpuHistory) spark += bars[qBound(0, (v * 7) / 100, 7)];
    return spark;
}

void WidgetsPopup::applyWeatherLabels()
{
    const QString grey = m_dark ? "#a1a1aa" : "#71717a";
    if (m_weatherNowLbl) {
        m_weatherNowLbl->setText(m_weatherNow.isEmpty()
            ? QString("<span style='color:%1;'>Weer wordt geladen...</span>").arg(grey)
            : m_weatherNow);
    }
    if (m_weatherFcLbl)
        m_weatherFcLbl->setText(m_weatherFc);
}

void WidgetsPopup::fetchWeather()
{
    // Same open-meteo source/location as the taskbar weather pill (no API key).
    QSettings cfg("Arento", "ArentoOS");
    const double lat = cfg.value("weather/latitude", 51.05).toDouble();
    const double lon = cfg.value("weather/longitude", 3.72).toDouble();
    const QString place = cfg.value("weather/place", "Gent").toString();
    const QString url = QString("https://api.open-meteo.com/v1/forecast?latitude=%1&longitude=%2"
                                "&current_weather=true&daily=weathercode,temperature_2m_max,temperature_2m_min"
                                "&timezone=auto&forecast_days=5")
                            .arg(lat, 0, 'f', 2).arg(lon, 0, 'f', 2);
    if (QStandardPaths::findExecutable("curl").isEmpty()) {
        m_weatherNow = "<span style='color:#71717a;'>Niet verbonden — installeer curl voor live weer</span>";
        m_weatherFc.clear();
        applyWeatherLabels();
        return;
    }
    AsyncProc::run("curl", {"-s", "--max-time", "5", url}, this,
                   [this, place](int code, const QString &out, const QString &) {
        const QString grey = m_dark ? "#a1a1aa" : "#71717a";
        const auto root = QJsonDocument::fromJson(out.toUtf8()).object();
        const auto cur = root.value("current_weather").toObject();
        if (code != 0 || !cur.contains("temperature")) {
            if (m_weatherNow.isEmpty() || m_weatherNow.contains("geladen"))
                m_weatherNow = QString("<span style='color:%1;'>Niet verbonden — weerdienst onbereikbaar</span>").arg(grey);
            applyWeatherLabels();
            return;
        }
        const int temp = qRound(cur.value("temperature").toDouble());
        const QString desc = wmoCodeToDutchWidget(cur.value("weathercode").toInt());
        m_weatherNow = QString("<span style='font-size:20px;font-weight:bold;'>%1°C</span>  "
                               "<span style='color:%2;font-size:11px;'>%3 • %4</span>")
                           .arg(temp).arg(grey, desc, place.toHtmlEscaped());
        const auto daily = root.value("daily").toObject();
        const QJsonArray days = daily.value("time").toArray();
        const QJsonArray tmax = daily.value("temperature_2m_max").toArray();
        const QJsonArray tmin = daily.value("temperature_2m_min").toArray();
        QStringList parts;
        const QLocale nl(QLocale::Dutch);
        for (int i = 0; i < days.size() && i < tmax.size() && i < tmin.size() && i < 5; ++i) {
            const QDate d = QDate::fromString(days.at(i).toString(), Qt::ISODate);
            const QString dayName = d.isValid() ? nl.dayName(d.dayOfWeek(), QLocale::ShortFormat) : QString();
            parts << QString("%1 %2°/%3°").arg(dayName)
                         .arg(qRound(tmax.at(i).toDouble()))
                         .arg(qRound(tmin.at(i).toDouble()));
        }
        m_weatherFc = parts.join("  •  ");
        applyWeatherLabels();
    });
}
