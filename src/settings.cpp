#include "settings.h"
#include "uitranslate.h"
#include "winwindow.h"
#include "useraccount.h"
#include "systemdepth.h"
#include "settingspro.h"
#include "dbusnotify.h"
#include "hardwarepro.h"
#include "proapps2.h"
#include "proapps3.h"
#include "storepro.h"
#include "gamingpro.h"
#include "powersecurity.h"
#include "recoverynetwork.h"
#include "a11yi18n.h"
#include "aienterprise.h"
#include "uxoobe.h"
#include "qualityguard.h"
#include "sysbackends.h"
#include "popups.h"
#include "appindex.h"
#include "autostart.h"
#include "settingsextra.h"
#include "systemtools.h"
#include "assist.h"
#include "shellextras.h"
#include "devicesettings.h"
#include "accesssettings.h"
#include "appconnect.h"
#include "settingspro.h"
#include "taskbar.h"
#include "displaybackend.h"
#include "soundeffects.h"
#include "theme.h"
#include "fluentchrome.h"
#include "asyncproc.h"
#include <QCoreApplication>
#include <QClipboard>
#include <QBoxLayout>
#include <QSignalBlocker>
#include <QApplication>
#include "icons.h"
#include "gaming.h"
#include "hardware.h"
#include "security.h"
#include "recovery.h"
#include "network.h"
#include "accessibility.h"
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QListWidget>
#include <QStackedWidget>
#include <QScrollArea>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QCheckBox>
#include <QMessageBox>
#include <QSlider>
#include <QProgressBar>
#include <QFileDialog>
#include <QInputDialog>
#include <QColorDialog>
#include <QPointer>
#include <QSettings>
#include <QSysInfo>
#include <QThread>
#include <QFile>
#include <QDir>
#include <QDirIterator>
#include <QDateTime>
#include <QLocale>
#include <QMenu>
#include <QTimeZone>
#include <QGuiApplication>
#include <QScreen>
#include <QProcess>
#include <QTimer>
#include <QTextDocumentFragment>
#include <QScrollBar>
#include <QAbstractSpinBox>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QRegularExpression>
#include <QPainter>
#include <QPainterPath>
#include <QKeyEvent>
#include <QShowEvent>
#include <QEnterEvent>
#include <QLinearGradient>
#include <QAbstractButton>
#include <QStyledItemDelegate>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QFontDatabase>
#include <QSaveFile>
#include <QDesktopServices>
#include <QUrl>
#include <algorithm>
#include "appprocess.h"
#include "shellipc.h"
#include <memory>
#include <functional>

#ifndef ARENTO_VERSION
#define ARENTO_VERSION "0.0.0-dev"
#endif

// Sticky keys via XKB (implemented at the end of this file to keep X11 macros away from Qt headers)
static bool x11StickyKeysEnabled();
static bool x11SetStickyKeys(bool on);

namespace {
class WinNavDelegate : public QStyledItemDelegate
{
public:
    QString displayText(const QVariant &value, const QLocale &locale) const override
    {
        return UiTranslate::text(QStyledItemDelegate::displayText(value, locale));
    }
    explicit WinNavDelegate(QObject *parent = nullptr) : QStyledItemDelegate(parent) {}
    void setDark(bool dark) { m_dark = dark; }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyledItemDelegate::paint(p, opt, idx);
        if (opt.state & QStyle::State_Selected) {
            p->save();
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(ArentoTheme::tokens(m_dark).accent);
            const qreal pillH = 16.0;
            const qreal y = opt.rect.top() + (opt.rect.height() - pillH) / 2.0;
            p->drawRoundedRect(QRectF(opt.rect.left() + 2.0, y, 3.0, pillH), 1.5, 1.5);
            p->restore();
        }
    }

private:
    bool m_dark = false;
};
class WinToggleSwitch : public QAbstractButton
{
public:
    explicit WinToggleSwitch(bool initial, bool dark, QWidget *parent = nullptr)
        : QAbstractButton(parent), m_dark(dark)
    {
        setCheckable(true);
        setChecked(initial);
        setFixedSize(40, 20);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF track = rect().adjusted(0.8, 0.8, -0.8, -0.8);
        const qreal radius = track.height() / 2.0;

        if (isChecked()) {
            p.setPen(Qt::NoPen);
            p.setBrush(ArentoTheme::tokens(m_dark).accent);
            p.drawRoundedRect(track, radius, radius);
            p.setBrush(m_dark ? QColor("#000000") : QColor("#ffffff"));
            p.drawEllipse(QPointF(width() - 10.0, height() / 2.0), 6.0, 6.0);
        } else {
            p.setPen(QPen(m_dark ? QColor("#9a9aa2") : QColor("#7a7a82"), 1.2));
            p.setBrush(m_dark ? QColor("#2a2a30") : QColor("#ffffff"));
            p.drawRoundedRect(track, radius, radius);
            p.setPen(Qt::NoPen);
            p.setBrush(m_dark ? QColor("#cccccc") : QColor("#5a5a62"));
            p.drawEllipse(QPointF(10.0, height() / 2.0), 6.0, 6.0);
        }
    }

private:
    bool m_dark = false;
};
class WinExpanderCard : public QWidget
{
public:
    explicit WinExpanderCard(const QString &iconKey, const QString &title, const QString &sub,
                             bool dark, bool initiallyOpen, QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setObjectName("card");
        auto *root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        auto *hdrBtn = new QPushButton(this);
        hdrBtn->setFocusPolicy(Qt::NoFocus);
        hdrBtn->setCursor(Qt::PointingHandCursor);
        hdrBtn->setMinimumHeight(sub.isEmpty() ? 48 : 68); // Win11 SettingsCard heights
        hdrBtn->setStyleSheet("QPushButton { background: transparent; border: none; text-align: left; }");
        auto *hl = new QHBoxLayout(hdrBtn);
        hl->setContentsMargins(16, 10, 16, 10);
        hl->setSpacing(14);
        if (!iconKey.isEmpty()) {
            auto *ic = new QLabel(hdrBtn);
            ic->setFixedSize(22, 22);
            ic->setAlignment(Qt::AlignCenter);
            ic->setPixmap(WinIcons::fluentGlyph(iconKey, 18, dark ? QColor("#f3f3f3") : QColor("#1a1a1a")).pixmap(18, 18));
            ic->setAttribute(Qt::WA_TransparentForMouseEvents);
            hl->addWidget(ic);
        }
        auto *vl = new QVBoxLayout();
        vl->setSpacing(1);
        auto *t = new QLabel(title, hdrBtn);
        t->setObjectName("cardTitle");
        t->setAttribute(Qt::WA_TransparentForMouseEvents);
        vl->addWidget(t);
        if (!sub.isEmpty()) {
            auto *s = new QLabel(sub, hdrBtn);
            s->setObjectName("cardMuted");
            s->setAttribute(Qt::WA_TransparentForMouseEvents);
            vl->addWidget(s);
        }
        hl->addLayout(vl, 1);

        auto *chev = new QLabel(initiallyOpen ? "\u2303" : "\u2304", hdrBtn);
        chev->setStyleSheet("font-size: 16px; color: #71717a; background: transparent;");
        chev->setAttribute(Qt::WA_TransparentForMouseEvents);
        hl->addWidget(chev);

        m_body = new QWidget(this);
        m_body->setStyleSheet(dark ? "border-top: 1px solid rgba(255,255,255,14);"
                                   : "border-top: 1px solid rgba(0,0,0,12);");
        m_bodyLayout = new QVBoxLayout(m_body);
        m_bodyLayout->setContentsMargins(16, 10, 16, 12);
        m_bodyLayout->setSpacing(8);
        m_body->setVisible(initiallyOpen);

        connect(hdrBtn, &QPushButton::clicked, this, [this, chev] {
            const bool next = !m_body->isVisible();
            m_body->setVisible(next);
            chev->setText(next ? "\u2303" : "\u2304");
        });

        root->addWidget(hdrBtn);
        root->addWidget(m_body);
    }

    void addChild(QWidget *w) { m_bodyLayout->addWidget(w); }

private:
    QWidget *m_body = nullptr;
    QVBoxLayout *m_bodyLayout = nullptr;
};

// Output of a program without blocking the GUI: onDone(text) runs on the GUI thread, and not at
// all once `context` is gone. A program that hangs is killed after timeoutMs (empty text).
void runQuickCmdAsync(const QString &prog, const QStringList &args, QObject *context,
                      std::function<void(const QString &)> onDone, int timeoutMs = 3000)
{
    AsyncProc::run(prog, args, context, [onDone](int, const QString &out, const QString &) {
        onDone(out);
    }, timeoutMs);
}

// Placeholder in a page whose rows are built (build(layout, output)) once the program has answered
QWidget *makeAsyncRows(QWidget *parent, const QString &prog, const QStringList &args,
                       std::function<void(QVBoxLayout *, const QString &)> build, int spacing = 8)
{
    auto *box = new QWidget(parent);
    auto *lay = new QVBoxLayout(box);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(spacing);
    runQuickCmdAsync(prog, args, box, [lay, build](const QString &out) { build(lay, out); });
    return box;
}

// Slow work (several programs, D-Bus, big directory scans) on a worker thread: work() must not
// touch widgets; done(result) runs on the GUI thread, and not at all once `context` is gone.
template <typename T>
void runBackground(QObject *context, std::function<T()> work, std::function<void(const T &)> done)
{
    auto result = std::make_shared<T>();
    QThread *th = QThread::create([result, work] { *result = work(); });
    QObject::connect(th, &QThread::finished, th, &QObject::deleteLater);
    QObject::connect(th, &QThread::finished, context, [result, done] { done(*result); });
    th->start();
}

void applyNightLightGamma(bool on, int strengthPct)
{
    SysBackends::setNightLight(on, strengthPct);
}

QString readTotalRam()
{
    QFile f("/proc/meminfo");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return "Onbekend";
    for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
        if (line.startsWith("MemTotal:")) {
            const auto parts = line.simplified().split(' ');
            if (parts.size() >= 2)
                return QString("%1 GB").arg(parts[1].toDouble() / (1024.0 * 1024.0), 0, 'f', 1);
        }
    }
    return "Onbekend";
}

QString readCpuModel()
{
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        for (const QString &line : QString::fromUtf8(f.readAll()).split('\n')) {
            if (line.startsWith("model name")) {
                const int idx = line.indexOf(':');
                if (idx >= 0) return line.mid(idx + 1).trimmed();
            }
        }
    }
    return QString("%1-core Processor").arg(QThread::idealThreadCount());
}

QStringList parseXrandrModes(const QString &xrandrOut)
{
    QStringList modes;
    {
        const QRegularExpression re("^\\s*(\\d{3,4}x\\d{3,4})\\s+");
        for (const QString &line : xrandrOut.split('\n')) {
            const auto m = re.match(line);
            if (m.hasMatch() && !modes.contains(m.captured(1)))
                modes << m.captured(1);
        }
    }
    if (modes.isEmpty())
        modes << "1920x1080" << "1600x900" << "1366x768" << "1280x800" << "1280x720";
    return modes;
}

// A screen reader reads the control, not the texts next to it: every control without a name of its
// own gets the title of its row, and the grey text below the title as description.
void nameControls(QWidget *page)
{
    const auto controls = page->findChildren<QWidget *>();
    for (QWidget *w : controls) {
        auto *button = qobject_cast<QAbstractButton *>(w);
        if (!button && !qobject_cast<QComboBox *>(w) && !qobject_cast<QAbstractSlider *>(w) && !qobject_cast<QAbstractSpinBox *>(w)
            && !qobject_cast<QLineEdit *>(w))
            continue;
        if (qobject_cast<QScrollBar *>(w) || w->objectName().startsWith("qt_") || !w->accessibleName().isEmpty())
            continue;
        QWidget *row = w;
        while (row != page && row->objectName() != "card" && row->objectName() != "navRow" && row->parentWidget())
            row = row->parentWidget();
        if (row == page || (row->objectName() != "card" && row->objectName() != "navRow"))
            continue;
        QString title, details;
        for (const QLabel *label : row->findChildren<QLabel *>()) {
            const QString text = QTextDocumentFragment::fromHtml(label->text()).toPlainText().simplified();
            if (title.isEmpty() && (label->objectName() == "cardTitle" || label->objectName() == "cardSub") && text != "Aan" && text != "Uit")
                title = text;
            else if (details.isEmpty() && label->objectName() == "cardMuted")
                details = text;
        }
        if (title.isEmpty())
            continue;
        if (button && !button->text().isEmpty()) {
            if (w->accessibleDescription().isEmpty())
                w->setAccessibleDescription(title); // "Wijzigen", of which row
            continue;
        }
        w->setAccessibleName(title);
        if (w->accessibleDescription().isEmpty())
            w->setAccessibleDescription(details);
    }
}

// Keeps a page as wide as the window: text that would push it wider gets more lines. Also for
// cards that are added later, once a program has answered.
class PageWidthKeeper : public QObject
{
public:
    explicit PageWidthKeeper(QWidget *page) : QObject(page), m_page(page) { page->installEventFilter(this); fit(); }

protected:
    bool eventFilter(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::LayoutRequest || e->type() == QEvent::Show)
            fit();
        return QObject::eventFilter(o, e);
    }

private:
    void fit()
    {
        const auto labels = m_page->findChildren<QLabel *>();
        for (QLabel *label : labels) {
            if (!label->wordWrap() && !label->text().isEmpty() && label->sizeHint().width() > 340)
                label->setWordWrap(true);
        }
        const auto boxes = m_page->findChildren<QComboBox *>();
        for (QComboBox *box : boxes) {
            if (box->maximumWidth() > 320 && box->sizeHint().width() > 320)
                box->setMaximumWidth(320); // the open list shows the whole text
        }
        nameControls(m_page);
    }
    QWidget *m_page;
};

QWidget *makeInfoCard(const QString &title, const QString &value, QWidget *parent)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    card->setMinimumHeight(48);
    // A long value goes under the title: next to it the page would grow wider than the window
    const bool below = title.size() + value.size() > 70;
    auto *l = new QBoxLayout(below ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, card);
    l->setContentsMargins(16, 12, 16, 12);
    l->setSpacing(below ? 2 : 12);
    auto *t = new QLabel(title, card);
    t->setObjectName("cardSub");
    auto *v = new QLabel(value, card);
    v->setObjectName("cardVal");
    v->setWordWrap(below);
    l->addWidget(t);
    if (!below)
        l->addStretch();
    l->addWidget(v);
    return card;
}

QWidget *makeSectionLabel(const QString &text, QWidget *parent)
{
    auto *lbl = new QLabel(text, parent);
    lbl->setObjectName("secLabel");
    return lbl;
}

QWidget *makeToggleRow(const QString &iconKey, const QString &title, const QString &sub,
                       bool init, bool dark, QWidget *parent, std::function<void(bool)> onChange = nullptr)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    card->setMinimumHeight(sub.isEmpty() ? 48 : 68); // Win11 SettingsCard heights
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(16, 12, 16, 12);
    hl->setSpacing(14);

    if (!iconKey.isEmpty()) {
        auto *ic = new QLabel(card);
        ic->setFixedSize(22, 22);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(WinIcons::fluentGlyph(iconKey, 18, dark ? QColor("#f3f3f3") : QColor("#1a1a1a")).pixmap(18, 18));
        ic->setStyleSheet("background: transparent;");
        hl->addWidget(ic);
    }

    auto *vl = new QVBoxLayout();
    vl->setSpacing(1);
    auto *t = new QLabel(title, card);
    t->setObjectName("cardTitle");
    vl->addWidget(t);
    if (!sub.isEmpty()) {
        auto *s = new QLabel(sub, card);
        s->setObjectName("cardMuted");
        s->setWordWrap(true);
        vl->addWidget(s);
    }

    auto *st = new QLabel(init ? "Aan" : "Uit", card);
    st->setObjectName("cardSub");
    auto *sw = new WinToggleSwitch(init, dark, card);
    QObject::connect(sw, &QAbstractButton::toggled, card, [card, st, onChange](bool on) {
        card->setProperty("userToggled", true); // a state still being read is outdated now
        st->setText(on ? "Aan" : "Uit");
        if (onChange) onChange(on);
    });

    hl->addLayout(vl, 1);
    hl->addWidget(st);
    hl->addSpacing(6);
    hl->addWidget(sw);
    return card;
}

// Shows a state read from the system on a makeToggleRow() card without running its action
void showToggleState(QWidget *row, bool on)
{
    if (row->property("userToggled").toBool())
        return; // clicked while the state was being read
    if (auto *sw = row->findChild<QAbstractButton *>()) {
        const QSignalBlocker blocker(sw);
        sw->setChecked(on);
        sw->update();
    }
    if (auto *state = row->findChild<QLabel *>(QStringLiteral("cardSub")))
        state->setText(on ? "Aan" : "Uit");
}

// Grey out a toggle that cannot work on this system and explain why (instead of a fake switch)
QWidget *disableToggleRow(QWidget *row, const QString &why)
{
    for (auto *sw : row->findChildren<QAbstractButton *>())
        sw->setEnabled(false);
    row->setToolTip(why);
    for (auto *lbl : row->findChildren<QLabel *>())
        lbl->setToolTip(why);
    return row;
}

// Real "Arento Update" status: counts APT + Flatpak updates asynchronously ("Controleren…" first)
void startUpdateStatusCheck(QLabel *lbl)
{
    lbl->setText("<b>Arento Update</b><br><span style='color:#71717a;'>Controleren…</span>");
    struct State { int pending = 2; int apt = -1; int flatpak = -1; };
    auto st = std::make_shared<State>();
    QPointer<QLabel> guard(lbl);
    auto finish = [guard, st] {
        if (--st->pending > 0 || !guard)
            return;
        if (st->apt < 0 && st->flatpak < 0) {
            guard->setText("<b>Arento Update</b><br><span style='color:#71717a;'>Status onbekend</span>");
            guard->setToolTip("Arento Update kan op dit moment niet controleren op updates.");
            return;
        }
        const int total = qMax(0, st->apt) + qMax(0, st->flatpak);
        QSettings saved("Arento", "ArentoOS");
        saved.setValue("update/lastCheck", QDateTime::currentDateTime().toString("dd-MM-yyyy HH:mm"));
        saved.setValue("update/pendingCount", total); // Arento Update opens with the same answer
        if (total == 0)
            guard->setText("<b>Arento Update</b><br><span style='color:#16a34a;'>Up-to-date</span>");
        else
            guard->setText(QString("<b>Arento Update</b><br><span style='color:#d97706;'>%1 update(s) beschikbaar</span>").arg(total));
        guard->setToolTip(QString("Systeemupdates: %1 • App-updates: %2")
            .arg(st->apt < 0 ? QString("n.v.t.") : QString::number(st->apt),
                 st->flatpak < 0 ? QString("n.v.t.") : QString::number(st->flatpak)));
    };
    // C locale: apt translates the "[upgradable from: ...]" marker counted below
    AsyncProc::run("env", {"LC_ALL=C", "apt", "list", "--upgradable"}, lbl, [st, finish](int code, const QString &out, const QString &) {
        if (code == 0) {
            int cnt = 0;
            for (const QString &line : out.split('\n', Qt::SkipEmptyParts))
                if (line.contains("[upgradable")) ++cnt;
            st->apt = cnt;
        }
        finish();
    });
    AsyncProc::run("flatpak", {"remote-ls", "--updates", "--columns=application"}, lbl, [st, finish](int code, const QString &out, const QString &) {
        if (code == 0)
            st->flatpak = int(out.split('\n', Qt::SkipEmptyParts).size());
        finish();
    });
}

// picom arguments; fade animations follow the "Visuele effecten" switch (ui/animations)
QStringList picomArgs()
{
    QStringList args = {"--config", "/etc/xdg/arento/picom.conf", "--backend", "xrender", "--blur-method", "none", "-b"};
    if (!QSettings("Arento", "ArentoOS").value("ui/animations", true).toBool())
        args << "--no-fading-openclose" << "--no-fading-destroyed-argb";
    return args;
}

void applyVisualEffects(bool on)
{
    QSettings("Arento", "ArentoOS").setValue("ui/animations", on);
    for (auto eff : {Qt::UI_AnimateMenu, Qt::UI_FadeMenu, Qt::UI_AnimateCombo, Qt::UI_AnimateTooltip, Qt::UI_FadeTooltip, Qt::UI_AnimateToolBox})
        QApplication::setEffectEnabled(eff, on);
    // Restart a running picom so window fade animations follow the new setting
    if (QSettings("Arento", "ArentoOS").value("theme/transparency", true).toBool())
        QProcess::startDetached("/bin/sh", {"-c", "pgrep -x picom >/dev/null || exit 0; pkill -x picom; sleep 0.5; exec picom " + picomArgs().join(' ')});
}

// Mono audio: PulseAudio/PipeWire remap-sink with 1 channel on top of the current default sink
void setMonoAudio(bool on)
{
    Accessibility::setMonoAudio(on);
}

// Re-read the taskbar behaviour settings (badges, show-desktop corner) in the shell
void applyTaskbarBehaviour()
{
    if (AppProcess::isAppProcess()) {
        ShellIpc::sendSetting("taskbarBehaviour", {QStringLiteral("1")});
        return;
    }
    for (QWidget *w : QApplication::allWidgets())
        if (auto *tb = qobject_cast<Taskbar *>(w))
            tb->applyBehaviourSettings();
}

// Show/hide a taskbar tray icon live (Taskbar names them trayNetIcon / trayVolIcon)
void applyTrayIconVisibility(const QString &objectName, bool on)
{
    // Settings in its own process: the taskbar lives in the shell
    if (AppProcess::isAppProcess()) {
        ShellIpc::sendSetting("trayIcon", {objectName, on ? QStringLiteral("1") : QStringLiteral("0")});
        return;
    }
    for (QWidget *w : QApplication::allWidgets())
        if (w->objectName() == objectName)
            w->setVisible(on);
}

// Hardware video decoding for the mpv-based video playback (~/.config/mpv/mpv.conf hwdec=)
QString mpvConfPath() { return QDir::homePath() + "/.config/mpv/mpv.conf"; }

bool mpvHwdecEnabled()
{
    QFile f(mpvConfPath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    return SettingsApp::mpvConfHwdec(QString::fromUtf8(f.readAll()));
}

// False when mpv.conf could not be read or written; an unreadable file is never overwritten
bool setMpvHwdec(bool on)
{
    QString conf;
    QFile in(mpvConfPath());
    if (in.exists()) {
        if (!in.open(QIODevice::ReadOnly | QIODevice::Text))
            return false;
        conf = QString::fromUtf8(in.readAll());
        in.close();
    }
    QDir().mkpath(QFileInfo(mpvConfPath()).absolutePath());
    QSaveFile out(mpvConfPath());
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;
    out.write(SettingsApp::mpvConfWithHwdec(conf, on).toUtf8());
    if (!out.commit())
        return false;
    QSettings("Arento", "ArentoOS").setValue("video/hwDecode", on);
    return true;
}

// Firefox as default web browser (xdg-settings); remembers the previous browser to restore it
QString firefoxDesktopId()
{
    for (const QString &id : {QStringLiteral("firefox.desktop"), QStringLiteral("firefox-esr.desktop"), QStringLiteral("org.mozilla.firefox.desktop")})
        if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, id).isEmpty())
            return id;
    return {};
}

// Show the real state on a makeToggleRow() without running its change handler
void setToggleSilently(QWidget *row, bool on)
{
    if (auto *sw = row->findChild<QAbstractButton *>()) {
        const QSignalBlocker block(sw);
        sw->setChecked(on);
        sw->update();
    }
    if (auto *st = row->findChild<QLabel *>("cardSub"))
        st->setText(on ? "Aan" : "Uit");
}

QWidget *makeComboRow(const QString &iconKey, const QString &title, const QString &sub,
                      const QStringList &items, int currentIdx, bool dark, QWidget *parent,
                      std::function<void(const QString &)> onChange = nullptr)
{
    auto *card = new QWidget(parent);
    card->setObjectName("card");
    card->setMinimumHeight(sub.isEmpty() ? 48 : 68); // Win11 SettingsCard heights
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(16, 12, 16, 12);
    hl->setSpacing(14);

    if (!iconKey.isEmpty()) {
        auto *ic = new QLabel(card);
        ic->setFixedSize(22, 22);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(WinIcons::fluentGlyph(iconKey, 18, dark ? QColor("#f3f3f3") : QColor("#1a1a1a")).pixmap(18, 18));
        ic->setStyleSheet("background: transparent;");
        hl->addWidget(ic);
    }

    auto *vl = new QVBoxLayout();
    vl->setSpacing(1);
    auto *t = new QLabel(title, card);
    t->setObjectName("cardTitle");
    vl->addWidget(t);
    if (!sub.isEmpty()) {
        auto *s = new QLabel(sub, card);
        s->setObjectName("cardMuted");
        vl->addWidget(s);
    }

    auto *cb = new QComboBox(card);
    cb->addItems(items);
    if (currentIdx >= 0 && currentIdx < items.size())
        cb->setCurrentIndex(currentIdx);
    cb->setMinimumWidth(160);
    cb->setFixedHeight(32);
    if (onChange)
        QObject::connect(cb, &QComboBox::currentTextChanged, card, onChange);

    hl->addLayout(vl, 1);
    hl->addWidget(cb);
    return card;
}

// Chevron-down glyph for the Win11 combo box, written once per theme so QSS can reference it
QString winComboChevronPath(bool dark)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/arento");
    QDir().mkpath(dir);
    const QString path = dir + (dark ? QStringLiteral("/settings-chevron-down-dark.png")
                                     : QStringLiteral("/settings-chevron-down-light.png"));
    if (!QFileInfo::exists(path)) {
        const QPixmap pm = WinIcons::fluentGlyph(QStringLiteral("chevron_down"), 12,
                                                 dark ? QColor("#cfcfcf") : QColor("#5f5f5f")).pixmap(12, 12);
        if (!pm.save(path, "PNG"))
            return {};
    }
    return path;
}

// Windows 11 ComboBox: 4 px radius, subtle stroke with a darker bottom edge, chevron-down
// glyph on the right and a rounded flyout list (8 px radius, 4 px inset rows)
QString winComboQss(bool dark)
{
    const QString chevron = winComboChevronPath(dark);
    const QString arrow = chevron.isEmpty()
        ? QStringLiteral("QComboBox::down-arrow { image: none; }")
        : QStringLiteral("QComboBox::down-arrow { image: url(%1); width: 12px; height: 12px; }").arg(chevron);
    if (dark) {
        return QStringLiteral(
            "QComboBox { background: #2d2d2d; color: #ffffff; border: 1px solid rgba(255,255,255,18);"
            " border-top-color: rgba(255,255,255,24); border-radius: 4px; padding: 0 32px 0 11px;"
            " min-height: 30px; min-width: 96px; font-size: 14px; combobox-popup: 0; }"
            "QComboBox:hover { background: #323232; }"
            "QComboBox:on { background: #272727; color: #cfcfcf; }"
            "QComboBox:disabled { background: #2a2a2a; color: #787878; }"
            "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right;"
            " width: 32px; border: none; background: transparent; }"
            "QComboBoxPrivateContainer { background: transparent; border: none; }"
            "QComboBox QAbstractItemView { background: #2c2c2c; color: #ffffff; border: 1px solid #454545;"
            " border-radius: 8px; padding: 4px; outline: none; selection-background-color: rgba(255,255,255,15);"
            " selection-color: #ffffff; }"
            "QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 10px; border-radius: 4px; }"
            "QComboBox QAbstractItemView::item:hover { background: rgba(255,255,255,15); }"
            "QComboBox QAbstractItemView::item:selected { background: rgba(255,255,255,15); color: #ffffff; }")
            + arrow;
    }
    return QStringLiteral(
        "QComboBox { background: #fbfbfb; color: #1a1a1a; border: 1px solid rgba(0,0,0,15);"
        " border-bottom-color: rgba(0,0,0,41); border-radius: 4px; padding: 0 32px 0 11px;"
        " min-height: 30px; min-width: 96px; font-size: 14px; combobox-popup: 0; }"
        "QComboBox:hover { background: #f6f6f6; }"
        "QComboBox:on { background: #f5f5f5; color: #5f5f5f; }"
        "QComboBox:disabled { background: #f5f5f5; color: #a0a0a0; }"
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right;"
        " width: 32px; border: none; background: transparent; }"
        "QComboBoxPrivateContainer { background: transparent; border: none; }"
        "QComboBox QAbstractItemView { background: #f9f9f9; color: #1a1a1a; border: 1px solid #e0e0e0;"
        " border-radius: 8px; padding: 4px; outline: none; selection-background-color: rgba(0,0,0,10);"
        " selection-color: #1a1a1a; }"
        "QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 10px; border-radius: 4px; }"
        "QComboBox QAbstractItemView::item:hover { background: rgba(0,0,0,10); }"
        "QComboBox QAbstractItemView::item:selected { background: rgba(0,0,0,10); color: #1a1a1a; }")
        + arrow;
}

// Per-combo part of the Win11 look: QSS ::item rules need a styled delegate and the
// rounded flyout needs a translucent popup window behind it
void polishWinCombos(QWidget *root)
{
    if (!root)
        return;
    for (QComboBox *cb : root->findChildren<QComboBox *>()) {
        if (cb->property("winCombo").toBool())
            continue;
        cb->setProperty("winCombo", true);
        cb->setItemDelegate(new QStyledItemDelegate(cb));
        if (QWidget *popup = cb->view() ? cb->view()->window() : nullptr; popup && popup != cb->window()) {
            popup->setWindowFlag(Qt::NoDropShadowWindowHint);
            popup->setAttribute(Qt::WA_TranslucentBackground);
        }
    }
}
} // namespace

void SettingsApp::restoreMonoAudio()
{
    // The routing step itself waits for the audio server, which may still be starting after sign-in
    if (Accessibility::monoAudioEnabled())
        Accessibility::setMonoAudio(true);
}

// A line is global until the first [profile] header; [default] returns to the global options
static bool mpvHeaderIsGlobal(const QString &line)
{
    // mpv profile names are case sensitive: [DEFAULT] is an ordinary profile
    return line == QLatin1String("[default]");
}

QString SettingsApp::mpvConfWithHwdec(const QString &conf, bool on)
{
    const QString setting = QString("hwdec=%1").arg(on ? "auto-safe" : "no");
    QStringList lines;
    bool global = true, hasDefault = false;
    int firstHeader = -1;
    for (const QString &raw : conf.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('[')) {
            global = mpvHeaderIsGlobal(line);
            hasDefault = hasDefault || global;
            if (firstHeader < 0)
                firstHeader = int(lines.size());
        } else if (global && line.startsWith("hwdec=")) {
            continue;
        }
        lines << raw;
    }
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
    if (!hasDefault && firstHeader >= 0) {
        // Without a [default] section the global options end at the first profile
        int at = qMin(firstHeader, int(lines.size()));
        while (at > 0 && lines.at(at - 1).trimmed().isEmpty())
            --at;
        lines.insert(at, setting);
    } else {
        // The last assignment wins, so it goes at the very end, in a global section
        if (!global)
            lines << "[default]";
        lines << setting;
    }
    return lines.join('\n') + '\n';
}

bool SettingsApp::mpvConfHwdec(const QString &conf)
{
    bool on = false, global = true;
    for (const QString &raw : conf.split('\n')) {
        const QString line = raw.trimmed();
        if (line.startsWith('['))
            global = mpvHeaderIsGlobal(line);
        else if (global && line.startsWith("hwdec="))
            on = line.mid(6).trimmed() != "no";
    }
    return on;
}

// ---------------------------------------------------------------------------
// ThemeTile: painted Windows 11 style theme thumbnail
// ---------------------------------------------------------------------------
ThemeTile::ThemeTile(const QString &name, const QColor &wallpaper, bool darkWindow, QWidget *parent)
    : QAbstractButton(parent), m_color(wallpaper), m_dark(darkWindow)
{
    setText(name);
    setAccessibleName(name);
    setToolTip(name);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(88);
    setProperty("selectedTheme", false);
}

void ThemeTile::setSelectedTheme(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    setProperty("selectedTheme", selected);
    setAccessibleDescription(selected ? QStringLiteral("Geselecteerd") : QString());
    update();
}

QSize ThemeTile::sizeHint() const { return QSize(112, 88); }
QSize ThemeTile::minimumSizeHint() const { return QSize(72, 88); }

void ThemeTile::enterEvent(QEnterEvent *event)
{
    m_hover = true;
    update();
    QAbstractButton::enterEvent(event);
}

void ThemeTile::leaveEvent(QEvent *event)
{
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(event);
}

void ThemeTile::showEvent(QShowEvent *event)
{
    // Settings may have changed while this page was hidden (e.g. on the Achtergrond subpage)
    QSettings cfg("Arento", "ArentoOS");
    const QColor active(cfg.value("desktop/color").toString());
    const bool hasWallpaper = !cfg.value("desktop/wallpaper").toString().isEmpty();
    setSelectedTheme(!hasWallpaper && active.isValid() && m_color == active);
    QAbstractButton::showEvent(event);
}

void ThemeTile::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        click();
        event->accept();
        return;
    }
    QAbstractButton::keyPressEvent(event);
}

void ThemeTile::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const int labelH = 18;
    const QRectF thumb(3, 3, width() - 6, height() - labelH - 6);

    // Selection / hover / focus border around the thumbnail
    QColor border(0, 0, 0, 40);
    qreal bw = 1.0;
    if (m_selected) { border = QColor("#0067c0"); bw = 2.5; }
    else if (m_hover) { border = QColor("#0067c0"); bw = 1.5; }

    QPainterPath clip;
    clip.addRoundedRect(thumb, 6, 6);
    p.save();
    p.setClipPath(clip);

    // Wallpaper gradient
    QLinearGradient bg(thumb.topLeft(), thumb.bottomRight());
    bg.setColorAt(0.0, m_color.lighter(150));
    bg.setColorAt(0.55, m_color);
    bg.setColorAt(1.0, m_color.darker(150));
    p.fillRect(thumb, bg);

    // Miniature app window
    const QRectF win(thumb.left() + thumb.width() * 0.16, thumb.top() + thumb.height() * 0.14,
                     thumb.width() * 0.68, thumb.height() * 0.56);
    const QColor titleBar = m_dark ? QColor("#2b2b2b") : QColor("#f3f3f3");
    const QColor body = m_dark ? QColor("#1f1f1f") : QColor("#ffffff");
    const QColor lines = m_dark ? QColor(255, 255, 255, 60) : QColor(0, 0, 0, 45);
    p.setPen(Qt::NoPen);
    p.setBrush(body);
    p.drawRoundedRect(win, 3, 3);
    p.setBrush(titleBar);
    const QRectF tb(win.left(), win.top(), win.width(), win.height() * 0.24);
    QPainterPath tbPath;
    tbPath.addRoundedRect(win, 3, 3);
    QPainterPath tbClip;
    tbClip.addRect(tb);
    p.drawPath(tbPath.intersected(tbClip));
    p.setBrush(lines);
    p.drawRoundedRect(QRectF(win.left() + 4, win.top() + win.height() * 0.40, win.width() * 0.55, 2.5), 1, 1);
    p.drawRoundedRect(QRectF(win.left() + 4, win.top() + win.height() * 0.58, win.width() * 0.40, 2.5), 1, 1);
    p.setBrush(QColor("#0067c0"));
    p.drawEllipse(QPointF(win.left() + 5, tb.center().y()), 1.6, 1.6);

    // Thin taskbar with a few tiny rounded icons
    const qreal tbH = qMax<qreal>(7.0, thumb.height() * 0.17);
    const QRectF bar(thumb.left(), thumb.bottom() - tbH, thumb.width(), tbH);
    p.setBrush(m_dark ? QColor(32, 32, 32, 235) : QColor(243, 243, 243, 235));
    p.drawRect(bar);
    const qreal icon = tbH * 0.46;
    const int n = 4;
    const qreal gap = icon * 0.7;
    const qreal total = n * icon + (n - 1) * gap;
    qreal x = bar.center().x() - total / 2.0;
    const QColor iconColors[n] = {QColor("#0067c0"), QColor("#8a8a8a"), QColor("#e8a020"), QColor("#8a8a8a")};
    for (int i = 0; i < n; ++i) {
        p.setBrush(iconColors[i]);
        p.drawRoundedRect(QRectF(x, bar.center().y() - icon / 2.0, icon, icon), 1.6, 1.6);
        x += icon + gap;
    }
    p.restore();

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(border, bw));
    p.drawRoundedRect(thumb.adjusted(bw / 2, bw / 2, -bw / 2, -bw / 2), 6, 6);

    // Keyboard focus ring, independent of the selection border
    if (hasFocus()) {
        p.setPen(QPen(QColor("#6b6b6b"), 1.5, Qt::DashLine));
        p.drawRoundedRect(thumb.adjusted(-1.5, -1.5, 1.5, 1.5), 7, 7);
    }

    // Theme name below the thumbnail
    p.setPen(palette().color(QPalette::WindowText));
    QFont f = font();
    f.setPixelSize(12);
    f.setBold(m_selected);
    p.setFont(f);
    p.drawText(QRectF(0, height() - labelH, width(), labelH), Qt::AlignCenter,
               fontMetrics().elidedText(text(), Qt::ElideRight, width() - 4));
}

namespace {
// Marks the tile whose wallpaper colour is the active desktop colour as selected.
void refreshThemeTiles(QWidget *root)
{
    QSettings cfg("Arento", "ArentoOS");
    const QColor active(cfg.value("desktop/color").toString());
    const bool hasWallpaper = !cfg.value("desktop/wallpaper").toString().isEmpty();
    for (auto *tile : root->findChildren<ThemeTile *>())
        tile->setSelectedTheme(!hasWallpaper && active.isValid() && tile->wallpaperColor() == active);
}
}

SettingsApp::SettingsApp(QWidget *parent)
    : QWidget(parent)
    , m_search(new QLineEdit(this))
    , m_backBtn(new QPushButton(this))
    , m_nav(new QListWidget(this))
    , m_pageStack(new QStackedWidget(this))
{
    setWindowTitle("Instellingen");
    resize(1060, 680);

    // Windows 11 title bar content (embedded into the WinWindow title bar):
    // a back arrow at the far left, then the app title "Instellingen"
    m_headerBar = new QWidget(this);
    m_headerBar->setObjectName("topBar");
    m_headerBar->setFixedHeight(48);
    auto *tbl = new QHBoxLayout(m_headerBar);
    tbl->setContentsMargins(4, 6, 12, 6);
    tbl->setSpacing(8);
    m_backBtn->setParent(m_headerBar);
    m_backBtn->setObjectName("backBtn");
    m_backBtn->setFocusPolicy(Qt::NoFocus);
    m_backBtn->setFixedSize(40, 36);
    m_backBtn->setIconSize(QSize(16, 16));
    m_backBtn->setToolTip("Terug");
    m_backBtn->setAccessibleName("Terug");
    connect(m_backBtn.data(), &QPushButton::clicked, this, &SettingsApp::goBack);
    m_titleLabel = new QLabel(windowTitle(), m_headerBar);
    m_titleLabel->setObjectName("settingsTitle");
    tbl->addWidget(m_backBtn);
    tbl->addWidget(m_titleLabel);
    tbl->addStretch();

    // Left pane: account card, search box below it, then the 12 Windows 11 sections
    auto *leftCol = new QWidget(this);
    leftCol->setObjectName("leftCol");
    leftCol->setFixedWidth(292);
    auto *ll = new QVBoxLayout(leftCol);
    ll->setContentsMargins(16, 8, 12, 12);
    ll->setSpacing(0);

    auto *accountCard = new QWidget(leftCol);
    accountCard->setObjectName("settingsAccountCard");
    auto *userRow = new QHBoxLayout(accountCard);
    userRow->setContentsMargins(4, 4, 4, 4);
    userRow->setSpacing(12);
    auto *av = new QLabel(accountCard);
    av->setObjectName("settingsAccountPicture");
    av->setFixedSize(64, 64);
    av->setAlignment(Qt::AlignCenter);
    av->setStyleSheet("background: transparent; border: none;");
    m_accountPicture = av;
    refreshAccountPicture();
    // Windows: full name, then the account kind (text set by setDarkTheme: secondary colour)
    auto *ut = new QLabel(accountCard);
    ut->setObjectName("settingsAccountName");
    ut->setTextFormat(Qt::RichText);
    ut->setStyleSheet("border: none; background: transparent;");
    userRow->addWidget(av);
    userRow->addWidget(ut, 1);
    ll->addWidget(accountCard);
    ll->addSpacing(12);

    m_search->setParent(leftCol);
    m_search->setObjectName("searchBox");
    m_search->setFixedHeight(32);
    m_search->setPlaceholderText("Een instelling zoeken");
    m_searchIcon = m_search->addAction(WinIcons::fluentGlyph("search", 14, QColor("#5f5f5f")), QLineEdit::TrailingPosition);
    ll->addWidget(m_search);
    ll->addSpacing(8);

    for (const char *name : {"Startpagina", "Systeem", "Bluetooth en apparaten", "Netwerk en internet",
                             "Persoonlijke instellingen", "Apps", "Accounts", "Tijd en taal", "Gaming",
                             "Toegankelijkheid", "Privacy en beveiliging", "Arento Update"})
        new QListWidgetItem(QString::fromUtf8(name), m_nav);

    m_nav->setObjectName("settingsNav");
    m_nav->setIconSize(QSize(18, 18));
    auto *del = new WinNavDelegate(m_nav);
    m_navDelegate = del;
    m_nav->setItemDelegate(del);
    ll->addWidget(m_nav, 1);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(m_headerBar);

    auto *bodyRow = new QHBoxLayout;
    bodyRow->setContentsMargins(0, 0, 0, 0);
    bodyRow->setSpacing(0);
    bodyRow->addWidget(leftCol);
    m_pageStack->setObjectName("settingsPages");
    bodyRow->addWidget(m_pageStack, 1);
    outer->addLayout(bodyRow, 1);

    connect(m_nav, &QListWidget::currentRowChanged, this, &SettingsApp::openSection);
    // Clicking the section you are already in goes back to its start page (like Windows)
    connect(m_nav, &QListWidget::itemClicked, this, [this](QListWidgetItem *) {
        if (m_navStack.size() > 1 && m_nav->currentRow() >= 0)
            openSection(m_nav->currentRow());
    });
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &t) {
        const QString q = t.trimmed();
        if (q.isEmpty()) {
            for (int i = 0; i < m_nav->count(); ++i) m_nav->item(i)->setHidden(false);
            openSection(m_currentSection);
        } else {
            showSearchResults(q);
        }
    });

    setDarkTheme(QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool());
    m_nav->setCurrentRow(0);
}

void SettingsApp::refreshNavIcons()
{
    // Windows 11 Settings: one coloured Fluent glyph per category, same family and size
    struct NavIcon { const char *key; const char *light; const char *dark; };
    static const NavIcon icons[] = {
        {"home",          "#0067c0", "#60cdff"}, // Startpagina
        {"display",       "#0067c0", "#60cdff"}, // Systeem
        {"bluetooth",     "#0078d4", "#4cc2ff"}, // Bluetooth en apparaten
        {"wifi",          "#2f6f9f", "#6cb8e6"}, // Netwerk en internet
        {"brush",         "#ca5010", "#f7894a"}, // Persoonlijke instellingen
        {"apps",          "#6b69d6", "#a19ff0"}, // Apps
        {"user",          "#107c10", "#6ccb5f"}, // Accounts
        {"globe",         "#00838f", "#4dd0e1"}, // Tijd en taal
        {"game",          "#5c5c5c", "#c8c8c8"}, // Gaming
        {"accessibility", "#0067c0", "#60cdff"}, // Toegankelijkheid
        {"shield",        "#5c5c5c", "#c8c8c8"}, // Privacy en beveiliging
        {"refresh",       "#0067c0", "#60cdff"}, // Arento Update
    };
    const int n = qMin(m_nav->count(), int(sizeof(icons) / sizeof(icons[0])));
    for (int i = 0; i < n; ++i) {
        const NavIcon &ni = icons[i];
        m_nav->item(i)->setIcon(WinIcons::fluentGlyph(QString::fromLatin1(ni.key), 18,
                                                      QColor(m_dark ? ni.dark : ni.light)));
    }
}

void SettingsApp::updateBackButton()
{
    if (m_backBtn)
        m_backBtn->setEnabled(m_navStack.size() > 1 || m_currentSection != 0);
}

void SettingsApp::showSection(int row)
{
    // currentRowChanged does not fire for the row that is already current: reset by hand
    if (m_nav->currentRow() == row)
        openSection(row);
    else
        m_nav->setCurrentRow(row);
}

QStringList SettingsApp::breadcrumb() const
{
    QStringList out;
    for (const auto &e : m_navStack)
        out << e.title;
    return out;
}

void SettingsApp::openPage(const QString &page)
{
    const QString key = page.trimmed().toLower();
    if (key == QLatin1String("display")) {
        showSection(1);
        pushSubpage("Beeldscherm", createDisplaySubpage());
    } else if (key == QLatin1String("sound")) {
        showSection(1);
        pushSubpage("Geluid", createSoundSubpage());
    } else if (key == QLatin1String("network")) {
        showSection(3);
    } else if (key == QLatin1String("personalization")) {
        showSection(4);
    } else if (key == QLatin1String("taskbar")) {
        showSection(4);
        pushSubpage("Taakbalk", createTaskbarSubpage());
    } else if (key == QLatin1String("accounts")) {
        showSection(6);
    } else if (key == QLatin1String("accessibility")) {
        showSection(9);
    } else if (key == QLatin1String("about")) {
        showSection(1);
        pushSubpage("Info", createAboutSubpage());
    } else if (key == QLatin1String("yourinfo")) {
        showSection(6);
        pushSubpage("Uw info", createUserInfoSubpage());
    } else if (key == QLatin1String("app-permissions")) {
        showSection(10);
        openAppPermissions();
    }
}

QWidget *SettingsApp::takeHeaderBar()
{
    if (m_headerBar) {
        if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
            vl->removeWidget(m_headerBar);
        m_headerBar->setParent(nullptr);
        m_headerInTitleBar = true;
    }
    return m_headerBar;
}

bool SettingsApp::event(QEvent *event)
{
    // "Samenvoegen als tabblad" moves Settings into another window (or gives its own window tabs)
    // and may delete the old WinWindow together with its title bar: take the header back first
    if (event->type() == QEvent::ParentAboutToChange || event->type() == QEvent::ParentChange)
        reclaimHeaderBar();
    return QWidget::event(event);
}

void SettingsApp::reclaimHeaderBar()
{
    if (!m_headerInTitleBar)
        return;
    m_headerInTitleBar = false;
    if (!m_headerBar)
        return;
    if (QWidget *oldHost = m_headerBar->parentWidget()) {
        if (QLayout *hostLayout = oldHost->layout())
            hostLayout->removeWidget(m_headerBar);
        // setTitleBarContent() hid the title and icon and enlarged the bar: restore the title bar left behind
        if (oldHost->objectName() == QLatin1String("titleBar")) {
            if (auto *frame = qobject_cast<WinWindow *>(oldHost->parentWidget()))
                frame->clearTitleBarContent();
        }
    }
    m_headerBar->setParent(this);
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_headerBar);
    m_headerBar->show();
}

void SettingsApp::refreshAccountPicture()
{
    if (m_accountPicture)
        m_accountPicture->setPixmap(UserAccount::avatar(m_accountPicture->width(), m_dark));
    for (QLabel *pic : findChildren<QLabel *>("accountHeaderPicture"))
        pic->setPixmap(UserAccount::avatar(pic->width(), m_dark));
}

void SettingsApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    refreshAccountPicture();
    refreshNavIcons();
    if (auto *del = static_cast<WinNavDelegate *>(m_navDelegate))
        del->setDark(dark);
    m_nav->viewport()->update();
    const QColor ink = dark ? QColor("#ffffff") : QColor("#1a1a1a");
    if (auto *acct = findChild<QLabel *>("settingsAccountName"))
        acct->setText(QString("<span style='font-size:14px;font-weight:600;'>%1</span><br>"
                              "<span style='font-size:12px;color:%3;'>%2</span>")
                          .arg(UserAccount::displayName().toHtmlEscaped(), UserAccount::accountTypeLabel(),
                               dark ? QStringLiteral("#cfcfcf") : QStringLiteral("#5f5f5f")));
    if (m_backBtn)
        m_backBtn->setIcon(WinIcons::fluentGlyph("back", 16, ink));
    if (m_searchIcon)
        m_searchIcon->setIcon(WinIcons::fluentGlyph("search", 14, dark ? QColor("#cfcfcf") : QColor("#5f5f5f")));
    if (m_headerBar) {
        // Styled on its own: the header usually lives in the WinWindow title bar, outside SettingsApp
        m_headerBar->setStyleSheet(QString(
            "QWidget#topBar { background: transparent; border: none; }"
            "QLabel#settingsTitle { background: transparent; color: %1; font-size: 12px; }"
            "QPushButton#backBtn { background: transparent; border: none; border-radius: 4px; }"
            "QPushButton#backBtn:hover { background: %2; }"
            "QPushButton#backBtn:pressed { background: %3; }")
            .arg(ink.name(),
                 dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,10)",
                 dark ? "rgba(255,255,255,11)" : "rgba(0,0,0,6)"));
    }
    const QString common = winComboQss(dark);
    if (dark) {
        setStyleSheet(
            "SettingsApp, QScrollArea, QWidget#scrollHolder, QStackedWidget { background: #202020; }"
            "QWidget { color: #f3f3f3; background: transparent; }"
            "QWidget#topBar { background: transparent; border: none; }"
            "QLabel#settingsTitle { color: #ffffff; font-size: 12px; }"
            "QWidget#leftCol { background: #202020; border: none; }"
            "QLabel#settingsAccountName { color: #ffffff; }"
            "QWidget#card { background: #2b2b2b; border: 1px solid rgba(255,255,255,14); border-radius: 4px; }"
            "QPushButton#navRow { background: #2b2b2b; border: 1px solid rgba(255,255,255,14); border-radius: 4px; text-align: left; }"
            "QPushButton#navRow:hover { background: #323232; border-color: rgba(255,255,255,22); }"
            "QPushButton#navRow:focus { border: 2px solid #ffffff; }"
            "QPushButton#crumbBtn { background: transparent; border: none; font-size: 28px; font-weight: 600; color: #a1a1a1; padding: 0; }"
            "QPushButton#crumbBtn:hover { color: #ffffff; }"
            "QLabel#crumbCurrent { font-size: 28px; font-weight: 600; color: #ffffff; }"
            "QLabel#secLabel { font-size: 14px; font-weight: 600; color: #ffffff; margin-top: 12px; margin-bottom: 2px; }"
            "QLabel#cardTitle { font-size: 14px; color: #ffffff; }"
            "QLabel#cardSub { font-size: 14px; color: #d0d0d0; }"
            "QLabel#cardVal { font-size: 14px; color: #ffffff; }"
            "QLabel#cardMuted { font-size: 12px; color: #cfcfcf; }"
            "QLineEdit#searchBox { background: #2d2d2d; color: #ffffff; border: 1px solid rgba(255,255,255,18); border-bottom: 1px solid rgba(255,255,255,139); border-radius: 4px; padding: 0 8px 0 11px; font-size: 14px; }"
            "QLineEdit#searchBox:hover { background: #323232; }"
            "QLineEdit#searchBox:focus { background: #1f1f1f; border-bottom: 2px solid #60cdff; }"
            "QLineEdit#inlineSearch { background: #2d2d2d; color: #ffffff; border: 1px solid rgba(255,255,255,18); border-bottom-color: rgba(255,255,255,139); border-radius: 4px; padding: 6px 10px; font-size: 13px; }"
            "QPushButton#actionBtn { background: #60cdff; color: #000000; border: 1px solid rgba(255,255,255,20); border-radius: 4px; padding: 6px 16px; font-size: 14px; }"
            "QPushButton#actionBtn:hover { background: #5bbce9; }"
            "QPushButton#secondaryBtn { background: #2d2d2d; color: #ffffff; border: 1px solid rgba(255,255,255,18); border-top-color: rgba(255,255,255,24); border-radius: 4px; padding: 6px 14px; font-size: 14px; }"
            "QPushButton#secondaryBtn:hover { background: #323232; }"
            "QListWidget#settingsNav { background: transparent; border: none; outline: none; }"
            "QListWidget#settingsNav::item { padding: 8px 10px; border-radius: 4px; margin-bottom: 4px; font-size: 14px; color: #ffffff; }"
            "QListWidget#settingsNav::item:selected { background: rgba(255,255,255,15); color: #ffffff; }"
            "QListWidget#settingsNav::item:hover:!selected { background: rgba(255,255,255,10); }"
            "QProgressBar { background: #3a3a3a; border: none; border-radius: 4px; height: 8px; }"
            "QProgressBar::chunk { background: #60cdff; border-radius: 4px; }"
            + common);
    } else {
        setStyleSheet(
            "SettingsApp, QScrollArea, QWidget#scrollHolder, QStackedWidget { background: #f3f3f3; }"
            "QWidget { color: #1a1a1a; background: transparent; }"
            "QWidget#topBar { background: transparent; border: none; }"
            "QLabel#settingsTitle { color: #1a1a1a; font-size: 12px; }"
            "QWidget#leftCol { background: #f3f3f3; border: none; }"
            "QLabel#settingsAccountName { color: #1a1a1a; }"
            "QWidget#card { background: #fbfbfb; border: 1px solid rgba(0,0,0,15); border-radius: 4px; }"
            "QPushButton#navRow { background: #fbfbfb; border: 1px solid rgba(0,0,0,15); border-radius: 4px; text-align: left; }"
            "QPushButton#navRow:hover { background: #f6f6f6; border-color: rgba(0,0,0,22); }"
            "QPushButton#navRow:focus { border: 2px solid #1a1a1a; }"
            "QPushButton#crumbBtn { background: transparent; border: none; font-size: 28px; font-weight: 600; color: #5f5f5f; padding: 0; }"
            "QPushButton#crumbBtn:hover { color: #1a1a1a; }"
            "QLabel#crumbCurrent { font-size: 28px; font-weight: 600; color: #1a1a1a; }"
            "QLabel#secLabel { font-size: 14px; font-weight: 600; color: #1a1a1a; margin-top: 12px; margin-bottom: 2px; }"
            "QLabel#cardTitle { font-size: 14px; color: #1a1a1a; }"
            "QLabel#cardSub { font-size: 14px; color: #3f3f3f; }"
            "QLabel#cardVal { font-size: 14px; color: #1a1a1a; }"
            "QLabel#cardMuted { font-size: 12px; color: #5f5f5f; }"
            "QLineEdit#searchBox { background: #fbfbfb; color: #1a1a1a; border: 1px solid rgba(0,0,0,15); border-bottom: 1px solid rgba(0,0,0,115); border-radius: 4px; padding: 0 8px 0 11px; font-size: 14px; }"
            "QLineEdit#searchBox:hover { background: #f6f6f6; }"
            "QLineEdit#searchBox:focus { background: #ffffff; border-bottom: 2px solid #0067c0; }"
            "QLineEdit#inlineSearch { background: #fbfbfb; color: #1a1a1a; border: 1px solid rgba(0,0,0,15); border-bottom-color: rgba(0,0,0,115); border-radius: 4px; padding: 6px 10px; font-size: 13px; }"
            "QPushButton#actionBtn { background: #0067c0; color: #ffffff; border: 1px solid rgba(0,0,0,20); border-radius: 4px; padding: 6px 16px; font-size: 14px; }"
            "QPushButton#actionBtn:hover { background: #1975c5; }"
            "QPushButton#secondaryBtn { background: #fbfbfb; color: #1a1a1a; border: 1px solid rgba(0,0,0,15); border-bottom-color: rgba(0,0,0,41); border-radius: 4px; padding: 6px 14px; font-size: 14px; }"
            "QPushButton#secondaryBtn:hover { background: #f6f6f6; }"
            "QListWidget#settingsNav { background: transparent; border: none; outline: none; }"
            "QListWidget#settingsNav::item { padding: 8px 10px; border-radius: 4px; margin-bottom: 4px; font-size: 14px; color: #1a1a1a; }"
            "QListWidget#settingsNav::item:selected { background: rgba(0,0,0,10); color: #1a1a1a; }"
            "QListWidget#settingsNav::item:hover:!selected { background: rgba(0,0,0,6); }"
            "QProgressBar { background: #e5e5e5; border: none; border-radius: 4px; height: 8px; }"
            "QProgressBar::chunk { background: #0067c0; border-radius: 4px; }"
            + common);
    }
}

QWidget *SettingsApp::makeNavRow(const QString &iconKey, const QString &title, const QString &subtitle,
                                 QWidget *parent, std::function<void()> onClick)
{
    auto *btn = new QPushButton(parent);
    btn->setObjectName("navRow");
    btn->setFocusPolicy(Qt::TabFocus);
    btn->setAccessibleName(title);
    btn->setAccessibleDescription(subtitle);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setMinimumHeight(subtitle.isEmpty() ? 48 : 68); // Win11 SettingsCard heights

    auto *hl = new QHBoxLayout(btn);
    hl->setContentsMargins(16, 10, 16, 10);
    hl->setSpacing(14);

    if (!iconKey.isEmpty()) {
        auto *ic = new QLabel(btn);
        ic->setFixedSize(22, 22);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(WinIcons::fluentGlyph(iconKey, 18, m_dark ? QColor("#f3f3f3") : QColor("#1a1a1a")).pixmap(18, 18));
        ic->setStyleSheet("background: transparent;");
        ic->setAttribute(Qt::WA_TransparentForMouseEvents);
        hl->addWidget(ic);
    }

    auto *vl = new QVBoxLayout();
    vl->setSpacing(1);
    auto *t = new QLabel(title, btn);
    t->setObjectName("cardTitle");
    t->setAttribute(Qt::WA_TransparentForMouseEvents);
    vl->addWidget(t);
    if (!subtitle.isEmpty()) {
        auto *s = new QLabel(subtitle, btn);
        s->setObjectName("cardMuted");
        s->setAttribute(Qt::WA_TransparentForMouseEvents);
        vl->addWidget(s);
    }
    hl->addLayout(vl, 1);

    auto *chev = new QLabel(btn);
    chev->setFixedSize(16, 16);
    chev->setPixmap(WinIcons::fluentGlyph("chevron_right", 16, m_dark ? QColor("#cfcfcf") : QColor("#5f5f5f")).pixmap(16, 16));
    chev->setStyleSheet("background: transparent;");
    chev->setAttribute(Qt::WA_TransparentForMouseEvents);
    hl->addWidget(chev);

    if (onClick)
        connect(btn, &QPushButton::clicked, this, onClick);
    return btn;
}

QWidget *SettingsApp::wrapSubpage(const QStringList &breadcrumbs, QWidget *content)
{
    auto *sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);

    auto *holder = new QWidget(sc);
    holder->setObjectName("scrollHolder");
    holder->setAttribute(Qt::WA_StyledBackground, true);
    auto *vl = new QVBoxLayout(holder);
    vl->setContentsMargins(36, 16, 36, 28);
    vl->setSpacing(14);
    content->setMaximumWidth(960);
    new PageWidthKeeper(content);

    // Windows 11 clickable breadcrumb heading, 28 px Semibold (e.g. Systeem  >  Beeldscherm)
    auto *crumbRow = new QHBoxLayout();
    crumbRow->setSpacing(12);
    for (int i = 0; i < breadcrumbs.size(); ++i) {
        if (i > 0) {
            auto *sep = new QLabel(holder);
            sep->setObjectName("crumbSeparator");
            sep->setFixedSize(16, 16);
            sep->setPixmap(WinIcons::fluentGlyph("chevron_right", 16, m_dark ? QColor("#a1a1a1") : QColor("#5f5f5f")).pixmap(16, 16));
            crumbRow->addWidget(sep, 0, Qt::AlignVCenter);
        }
        if (i < breadcrumbs.size() - 1) {
            auto *b = new QPushButton(breadcrumbs[i], holder);
            b->setObjectName("crumbBtn");
            b->setFocusPolicy(Qt::NoFocus);
            b->setCursor(Qt::PointingHandCursor);
            const int depth = i + 1;
            connect(b, &QPushButton::clicked, this, [this, depth] { popToDepth(depth); });
            crumbRow->addWidget(b);
        } else {
            auto *cur = new QLabel(breadcrumbs[i], holder);
            cur->setObjectName("crumbCurrent");
            crumbRow->addWidget(cur);
        }
    }
    crumbRow->addStretch();
    vl->addLayout(crumbRow);
    vl->addWidget(content, 1);
    polishWinCombos(content);
    sc->setWidget(holder);
    return sc;
}

void SettingsApp::openSection(int sectionIdx)
{
    if (sectionIdx < 0) return;
    m_currentSection = sectionIdx;
    while (!m_navStack.isEmpty()) {
        auto e = m_navStack.takeLast();
        m_pageStack->removeWidget(e.page);
        e.page->deleteLater();
    }

    QString title = m_nav->item(sectionIdx)->text();
    QWidget *content = nullptr;
    switch (sectionIdx) {
    case 0:  content = createHomePage(); break;
    case 1:  content = createSystemPage(); break;
    case 2:  content = createBluetoothPage(); break;
    case 3:  content = createNetworkPage(); break;
    case 4:  content = createPersonalizationPage(); break;
    case 5:  content = createAppsPage(); break;
    case 6:  content = createAccountsPage(); break;
    case 7:  content = createTimeLanguagePage(); break;
    case 8:  content = createGamingPage(); break;
    case 9:  content = createAccessibilityPage(); break;
    case 10: content = createPrivacyPage(); break;
    default: content = createUpdatePage(); break;
    }
    QWidget *wrapped = wrapSubpage({title}, content);
    m_navStack << NavEntry{title, wrapped};
    m_pageStack->addWidget(wrapped);
    m_pageStack->setCurrentWidget(wrapped);
    updateBackButton();
}

void SettingsApp::pushSubpage(const QString &title, QWidget *content)
{
    QStringList crumbs;
    for (const auto &e : m_navStack)
        crumbs << e.title;
    crumbs << title;

    QWidget *wrapped = wrapSubpage(crumbs, content);
    m_navStack << NavEntry{title, wrapped};
    m_pageStack->addWidget(wrapped);
    m_pageStack->setCurrentWidget(wrapped);
    updateBackButton();
}

void SettingsApp::popToDepth(int depth)
{
    while (m_navStack.size() > depth && m_navStack.size() > 1) {
        auto e = m_navStack.takeLast();
        m_pageStack->removeWidget(e.page);
        e.page->deleteLater();
    }
    if (!m_navStack.isEmpty())
        m_pageStack->setCurrentWidget(m_navStack.last().page);
    updateBackButton();
}

void SettingsApp::goBack()
{
    if (m_navStack.size() > 1)
        popToDepth(m_navStack.size() - 1);
    else if (m_currentSection != 0)
        m_nav->setCurrentRow(0);
}

// ============================================================================
// 0. Startpagina (exact Windows 11 Home layout)
// ============================================================================
QWidget *SettingsApp::createHomePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(14);

    // Top PC summary header
    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(16);
    auto *thumb = new QLabel(page);
    thumb->setFixedSize(112, 68);
    thumb->setStyleSheet("background: #0b5cad; border: 3px solid #1a1a1a; border-radius: 6px;");
    if (QFile::exists("/usr/local/share/arento/wallpaper.jpg"))
        thumb->setPixmap(QPixmap("/usr/local/share/arento/wallpaper.jpg").scaled(106, 62, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));

    auto *pcCol = new QVBoxLayout();
    pcCol->setSpacing(2);
    auto *pcNameLbl = new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(QSysInfo::machineHostName()), page);
    auto *pcSubLbl = new QLabel("<span style='color:#71717a;'>Arento OS v" ARENTO_VERSION " • Gratis geactiveerd</span>", page);
    auto *renameBtn = new QPushButton("Naam wijzigen", page);
    renameBtn->setFocusPolicy(Qt::NoFocus);
    renameBtn->setCursor(Qt::PointingHandCursor);
    renameBtn->setStyleSheet("QPushButton { background: transparent; border: none; color: #0067c0; text-align: left; padding: 0; font-size: 12px; }"
                             "QPushButton:hover { text-decoration: underline; }");
    connect(renameBtn, &QPushButton::clicked, this, [this, pcNameLbl] {
        bool ok = false;
        const QString newName = QInputDialog::getText(this, "Pc-naam wijzigen",
            "Nieuwe apparaatnaam:", QLineEdit::Normal, QSysInfo::machineHostName(), &ok).trimmed();
        if (ok && !newName.isEmpty()) {
            if (!SysBackends::isValidHostName(newName)) {
                QMessageBox::warning(this, "Ongeldige apparaatnaam",
                                     "Gebruik alleen letters, cijfers, koppeltekens en punten (max. 64 tekens). "
                                     "Elk deel tussen punten bevat max. 63 tekens en mag niet beginnen of eindigen met '-'.");
                return;
            }
            QProcess::startDetached("pkexec", {"hostnamectl", "set-hostname", "--", newName});
            pcNameLbl->setText(QString("<b style='font-size:15px;'>%1</b>").arg(newName.toHtmlEscaped()));
        }
    });
    pcCol->addWidget(pcNameLbl);
    pcCol->addWidget(pcSubLbl);
    pcCol->addWidget(renameBtn);

    auto *wifiInfo = new QLabel("<b>Netwerk</b><br><span style='color:#71717a;'>Controleren\u2026</span>", page);
    runBackground<SysBackends::ConnectivityState>(wifiInfo, [] { return SysBackends::queryNmConnectivity(); },
        [wifiInfo](const SysBackends::ConnectivityState &conn) {
        const bool unknown = conn == SysBackends::ConnectivityState::Unknown;
        const bool up = !unknown && conn != SysBackends::ConnectivityState::None;
        wifiInfo->setText(QString("<b>Netwerk</b><br><span style='color:%1;'>%2</span>")
            .arg(up ? "#16a34a" : (unknown ? "#71717a" : "#dc2626"),
                 up ? "Verbonden" : (unknown ? "Onbekend" : "Niet verbonden")));
    });
    auto *updInfo = new QLabel(page);
    startUpdateStatusCheck(updInfo);
    topRow->addWidget(thumb);
    topRow->addLayout(pcCol, 2);
    topRow->addWidget(wifiInfo, 1);
    topRow->addWidget(updInfo, 1);
    layout->addLayout(topRow);

    // Aanbevolen instellingen card
    auto *recCard = new QWidget(page);
    recCard->setObjectName("card");
    auto *rl = new QVBoxLayout(recCard);
    rl->setContentsMargins(16, 14, 16, 14);
    rl->setSpacing(6);
    rl->addWidget(new QLabel("<b style='font-size:14px;'>Aanbevolen instellingen</b><br><span style='color:#71717a;font-size:11px;'>Recente en veelgebruikte instellingen</span>", recCard));
    rl->addWidget(makeNavRow("apps", "Geïnstalleerde apps", "", recCard, [this] {
        m_nav->setCurrentRow(5);
        pushSubpage("Geïnstalleerde apps", createInstalledAppsSubpage());
    }));
    rl->addWidget(makeNavRow("taskbar", "Taakbalk", "", recCard, [this] {
        m_nav->setCurrentRow(4);
        pushSubpage("Taakbalk", createTaskbarSubpage());
    }));
    rl->addWidget(makeNavRow("display", "Beeldscherm", "", recCard, [this] {
        m_nav->setCurrentRow(1);
        pushSubpage("Beeldscherm", createDisplaySubpage());
    }));
    layout->addWidget(recCard);

    // Uw apparaat personaliseren card (6 swatches + Kleurmodus dropdown, exact like video 03:49!)
    auto *persCard = new QWidget(page);
    persCard->setObjectName("card");
    auto *pl = new QVBoxLayout(persCard);
    pl->setContentsMargins(16, 14, 16, 14);
    pl->setSpacing(10);
    pl->addWidget(new QLabel("<b style='font-size:14px;'>Uw apparaat personaliseren</b>", persCard));
    auto *swRow = new QHBoxLayout();
    swRow->setSpacing(8);
    const QList<QPair<QString, QString>> themes = {
        {"Bloom", "#0b5cad"}, {"Nacht", "#101828"}, {"Bos", "#14453d"},
        {"Paars", "#3b1d5e"}, {"Antraciet", "#24292f"}, {"Bordeaux", "#5c1a24"}
    };
    for (int ti = 0; ti < themes.size(); ++ti) {
        const auto &th = themes[ti];
        auto *b = new ThemeTile(th.first, QColor(th.second), ti == 1 || ti == 4, persCard);
        const QString hex = th.second;
        connect(b, &QAbstractButton::clicked, this, [this, hex] {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/color", hex);
            cfg.remove("desktop/wallpaper");
            emit backgroundColorChanged(hex);
        });
        connect(b, &QAbstractButton::clicked, persCard, [persCard] { refreshThemeTiles(persCard); });
        swRow->addWidget(b);
    }
    refreshThemeTiles(persCard);
    pl->addLayout(swRow);
    pl->addWidget(makeComboRow("", "Kleurmodus", "Kies Licht of Donker voor het hele systeem",
        {"Licht", "Donker"}, m_dark ? 1 : 0, m_dark, persCard, [this](const QString &val) {
            const bool dark = (val == "Donker");
            QSettings("Arento", "ArentoOS").setValue("theme/dark", dark);
            setDarkTheme(dark);
            emit themeChanged(dark);
        }));
    layout->addWidget(persCard);

    QWidget *homeBtRow = makeToggleRow("bluetooth", "Bluetooth", "Apparaten detecteren en verbinden",
        false, m_dark, page, [](bool on) {
        QProcess::startDetached("bluetoothctl", {"power", on ? "on" : "off"});
    });
    layout->addWidget(homeBtRow);
    runQuickCmdAsync("env", {"LC_ALL=C", "bluetoothctl", "show"}, page, [homeBtRow](const QString &out) {
        if (!out.isEmpty())
            showToggleState(homeBtRow, out.contains("Powered: yes"));
    });
    layout->addStretch();
    return page;
}

// ============================================================================
// 1. Systeem (exact Windows 11 hierarchical list)
// ============================================================================
static QWidget *makeNotificationsPage(bool dark)
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);
    const QSettings cfg("Arento", "ArentoOS");
    auto save = [](const QString &key, const QVariant &value) { QSettings("Arento", "ArentoOS").setValue(key, value); };
    vl->addWidget(makeToggleRow("", "Meldingen", "Meldingen ontvangen van apps en andere afzenders",
        cfg.value("notifications/enabled", true).toBool(), dark, page, [save](bool on) { save("notifications/enabled", on); }));
    vl->addWidget(makeToggleRow("", "Niet storen", "Meldingen stil ontvangen zonder popups",
        cfg.value("notifications/dnd", false).toBool(), dark, page, [save](bool on) { save("notifications/dnd", on); }));

    vl->addWidget(makeSectionLabel("Niet storen automatisch inschakelen", page));
    vl->addWidget(makeToggleRow("night", "Tijdens deze uren", "Elke dag tussen de tijden hieronder",
        cfg.value("notifications/dndSchedule", false).toBool(), dark, page, [save](bool on) { save("notifications/dndSchedule", on); }));
    QStringList hours;
    for (int h = 0; h < 24; ++h)
        hours << QString("%1:00").arg(h, 2, 10, QLatin1Char('0'));
    vl->addWidget(makeComboRow("", "Begintijd", "", hours, cfg.value("notifications/dndStartHour", 23).toInt(), dark, page,
        [save](const QString &v) { save("notifications/dndStartHour", v.left(2).toInt()); }));
    vl->addWidget(makeComboRow("", "Eindtijd", "", hours, cfg.value("notifications/dndEndHour", 7).toInt(), dark, page,
        [save](const QString &v) { save("notifications/dndEndHour", v.left(2).toInt()); }));

    const auto rules = SettingsPro::loadDndAutoRules();
    vl->addWidget(makeToggleRow("display", "Bij een app op volledig scherm", "Een film, game of presentatie", rules.onFullscreenVideo, dark, page, [](bool on) {
        auto r = SettingsPro::loadDndAutoRules();
        r.onFullscreenVideo = r.onGaming = r.onPresentation = on;
        SettingsPro::saveDndAutoRules(r);
    }));
    vl->addWidget(makeToggleRow("project", "Als je je scherm deelt", "", rules.onScreenShare, dark, page, [](bool on) {
        auto r = SettingsPro::loadDndAutoRules();
        r.onScreenShare = on;
        SettingsPro::saveDndAutoRules(r);
    }));
    vl->addWidget(ShellExtras::osdCard(page));
    vl->addWidget(makeSectionLabel("Meldingen van apps", page));
    QStringList apps = DbusNotificationServer::seenApps();
    apps.sort(Qt::CaseInsensitive);
    if (apps.isEmpty())
        vl->addWidget(makeInfoCard("Apps", "Een app staat hier zodra die een melding heeft gestuurd", page));
    for (const QString &app : apps) {
        QWidget *row = makeToggleRow("", app, "", !DbusNotificationServer::isAppMuted(app), dark, page,
                                     [app](bool on) { DbusNotificationServer::setAppMuted(app, !on); });
        if (auto *name = row->findChild<QLabel *>("cardTitle"))
            name->setTextFormat(Qt::PlainText); // the app chose this text
        vl->addWidget(row);
    }
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createSystemPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(6);

    // Windows 11 System PC Summary Header (matches video 04:34)
    auto *sysHdr = new QHBoxLayout();
    sysHdr->setSpacing(16);
    auto *thumb = new QLabel(page);
    thumb->setFixedSize(112, 68);
    thumb->setStyleSheet("background: #0b5cad; border: 3px solid #1a1a1a; border-radius: 6px;");
    if (QFile::exists("/usr/local/share/arento/wallpaper.jpg"))
        thumb->setPixmap(QPixmap("/usr/local/share/arento/wallpaper.jpg").scaled(106, 62, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
    auto *pcLbl = new QLabel(QString("<b style='font-size:15px;'>%1</b><br><span style='color:#71717a;'>Arento OS v" ARENTO_VERSION " • %2</span>")
                                 .arg(QSysInfo::machineHostName(), readTotalRam()), page);
    auto *updLbl = new QLabel(page);
    startUpdateStatusCheck(updLbl);
    sysHdr->addWidget(thumb);
    sysHdr->addWidget(pcLbl, 2);
    sysHdr->addWidget(updLbl, 1);
    layout->addLayout(sysHdr);
    layout->addSpacing(8);

    layout->addWidget(makeNavRow("display", "Beeldscherm", "Monitoren, helderheid, nachtlamp, weergaveprofiel", page,
        [this] { pushSubpage("Beeldscherm", createDisplaySubpage()); }));
    layout->addWidget(makeNavRow("sound", "Geluid", "Volumeniveaus, uitvoer, invoer, geluidsapparaten", page,
        [this] { pushSubpage("Geluid", createSoundSubpage()); }));
    layout->addWidget(makeNavRow("bell", "Meldingen", "Waarschuwingen van apps en systeem, niet storen", page, [this] {
        pushSubpage("Meldingen", makeNotificationsPage(m_dark));
    }));
    layout->addWidget(makeNavRow("focus", "Focus", "Afleiding verminderen", page, [this] {
        auto *sub = new QWidget;
        auto *vl = new QVBoxLayout(sub);
        vl->setContentsMargins(0, 4, 0, 0);
        vl->addWidget(makeInfoCard("Focussessies", "Gebruik de Klok-app of de Kalender op de taakbalk om een focussessie te starten.", sub));
        vl->addWidget(makeToggleRow("", "Niet storen inschakelen tijdens focussessie", "Meldingen dempen zolang een focussessie in de Kalender loopt",
            QSettings("Arento", "ArentoOS").value("focus/dnd", true).toBool(), m_dark, sub, [](bool on) {
                QSettings("Arento", "ArentoOS").setValue("focus/dnd", on);
            }));
        vl->addStretch();
        pushSubpage("Focus", sub);
    }));
    layout->addWidget(makeNavRow("power", "Aan/uit", "Slaapstand, batterijverbruik, energiebesparing", page, [this] {
        auto *sub = new QWidget;
        auto *vl = new QVBoxLayout(sub);
        vl->setContentsMargins(0, 4, 0, 0);
        QSettings cfg("Arento", "ArentoOS");
        vl->addWidget(makeComboRow("", "Energiemodus", "Optimaliseer uw apparaat op basis van energieverbruik en prestaties",
            {"Beste energiebesparing", "Gebalanceerd", "Beste prestaties"},
            cfg.value("power/mode", 1).toInt(), m_dark, sub, [](const QString &m) {
                const int idx = (m == "Beste energiebesparing") ? 0 : (m == "Beste prestaties" ? 2 : 1);
                QSettings("Arento", "ArentoOS").setValue("power/mode", idx);
                const QString prof = (idx == 0) ? "power-saver" : (idx == 2 ? "performance" : "balanced");
                QProcess::startDetached("powerprofilesctl", {"set", prof});
            }));
        // Applied by IdleWatcher (idlelock.cpp), which re-reads these keys.
        static const QList<int> idleMins = {1, 2, 3, 5, 10, 15, 20, 30, 60, 0};
        QStringList idleLabels;
        for (int m : idleMins)
            idleLabels << (m == 0 ? QString("Nooit") : m == 1 ? QString("1 minuut") : QString("%1 minuten").arg(m));
        auto minsOf = [](const QString &v) { return v == "Nooit" ? 0 : v.section(' ', 0, 0).toInt(); };
        vl->addWidget(makeComboRow("", "Scherm uitschakelen na", "Zet het beeldscherm uit na deze periode van inactiviteit",
            idleLabels, idleMins.indexOf(cfg.value("power/screenOffMinutes", 10).toInt()), m_dark, sub,
            [minsOf](const QString &v) { QSettings("Arento", "ArentoOS").setValue("power/screenOffMinutes", minsOf(v)); }));
        vl->addWidget(makeComboRow("", "Vergrendelen na inactiviteit", "Niet tijdens volledig scherm-video, games of andere blokkeringen",
            idleLabels, idleMins.indexOf(cfg.value("security/lockAfterMinutes", 15).toInt()), m_dark, sub,
            [minsOf](const QString &v) { QSettings("Arento", "ArentoOS").setValue("security/lockAfterMinutes", minsOf(v)); }));
        vl->addWidget(SettingsExtra::powerCards(sub));
        vl->addWidget(SystemTools::batteryCards(sub));
        vl->addWidget(DeviceSettings::wakeCards(sub));
        vl->addWidget(makeToggleRow("power", "Energiebesparing",
            "Schakelt UI-animaties uit en activeert het energiebesparingsprofiel voor langere accuduur",
            cfg.value("power/saverMode", false).toBool(), m_dark, sub, [](bool on) {
                QSettings c("Arento", "ArentoOS");
                c.setValue("power/saverMode", on);
                c.setValue("ui/animations", !on);
                QProcess::startDetached("powerprofilesctl", {"set", on ? "power-saver" : "balanced"});
            }));
        vl->addWidget(makeToggleRow("power", "Accubescherming (laadlimiet op 80%)",
            Hardware::hasBatteryChargeLimit() ? "Beperkt opladen tot 80% voor een langere levensduur van de laptopaccu"
                                              : "Hardware-laadlimiet niet gedetecteerd (alleen ondersteunde laptops)",
            cfg.contains("power/chargeLimit80")
                ? cfg.value("power/chargeLimit80", false).toBool()
                : cfg.value("power/battery80", false).toBool(),
            m_dark, sub, [](bool on) {
                QSettings s("Arento", "ArentoOS");
                s.setValue("power/chargeLimit80", on);
                s.setValue("power/hwChargeLimit", on ? 80 : 100);
                if (Hardware::hasBatteryChargeLimit())
                    Hardware::setBatteryChargeLimit(on ? 80 : 100);
            }));
        auto *pwrRow = new QHBoxLayout();
        auto *suspBtn = new QPushButton("Nu in slaapstand", sub);
        suspBtn->setObjectName("secondaryBtn");
        auto *hibBtn = new QPushButton("Nu in sluimerstand", sub);
        hibBtn->setObjectName("secondaryBtn");
        hibBtn->setEnabled(ShellExtras::canHibernate());
        if (!hibBtn->isEnabled())
            hibBtn->setToolTip("Hiervoor is een wisselbestand of wisselpartitie op de schijf nodig");
        connect(suspBtn, &QPushButton::clicked, sub, [] { QProcess::startDetached("systemctl", {"suspend"}); });
        connect(hibBtn, &QPushButton::clicked, sub, [] { QProcess::startDetached("systemctl", {"hibernate"}); });
        pwrRow->addWidget(suspBtn);
        pwrRow->addWidget(hibBtn);
        pwrRow->addStretch();
        vl->addLayout(pwrRow);
        vl->addStretch();
        pushSubpage("Aan/uit", sub);
    }));
    layout->addWidget(makeNavRow("gear", "Stuurprogrammabeheer (Drivers)", "NVIDIA, AMD, Intel, Wi-Fi, audio, printers en scanners", page, [this] {
        auto *drv = new DriverManagerApp;
        drv->setDarkTheme(m_dark);
        pushSubpage("Stuurprogrammabeheer", drv);
    }));
    layout->addWidget(makeNavRow("check", "Systeemherstel & Back-up", "Herstelpunten, back-up van je bestanden en deze pc opnieuw instellen", page, [this] {
        pushSubpage("Systeemherstel & Back-up", new RecoveryCenterWidget(m_dark));
    }));
    layout->addWidget(makeNavRow("gear", "Systeembeheer", "Schijfopruiming, taakplanner, probleemoplossers en optionele onderdelen", page, [this] {
        pushSubpage("Systeembeheer", SystemTools::toolsPage([this](const QString &title, QWidget *tool) { pushSubpage(title, tool); }));
    }));
    layout->addWidget(makeNavRow("storage", "Opslag", "Opslagruimte, stations, configuratieregels", page,
        [this] { pushSubpage("Opslag", createStorageSubpage()); }));
    layout->addWidget(makeNavRow("multitask", "Multitasking", "Vensters uitlijnen, bureaubladen, taakwisseling", page, [this] {
        auto *sub = new QWidget;
        auto *vl = new QVBoxLayout(sub);
        vl->setContentsMargins(0, 4, 0, 0);
        const auto addSwitch = [this, sub, vl](const QString &title, const QString &text, const QString &key) {
            vl->addWidget(makeToggleRow("", title, text, QSettings("Arento", "ArentoOS").value(key, true).toBool(), m_dark, sub,
                                        [key](bool on) { QSettings("Arento", "ArentoOS").setValue(key, on); }));
        };
        vl->setSpacing(6);
        vl->addWidget(makeSectionLabel("Vensters uitlijnen", sub));
        addSwitch("Indelingen weergeven", "Bij de knop Maximaliseren, bovenaan het scherm en met Win + Z", "multitasking/snapLayouts");
        addSwitch("Uitlijnen aan de schermranden", "Sleep een venster naar een rand of hoek om het een deel van het scherm te geven", "multitasking/snapEdges");
        addSwitch("Voorstellen wat ernaast kan", "Na het uitlijnen kies je een ander venster voor de vrije ruimte", "multitasking/snapAssist");
        vl->addWidget(makeSectionLabel("Bureaubladen en titelbalk", sub));
        addSwitch("Virtuele bureaubladen", "Meerdere bureaubladen beheren via Taakweergave (Win + Tab)", "multitasking/virtualDesktops");
        addSwitch("Schudden met de titelbalk", "Schud een venster om alle andere vensters te minimaliseren", "multitasking/titleShake");
        vl->addStretch();
        pushSubpage("Multitasking", sub);
    }));
    layout->addWidget(makeInfoCard("Activering", "Arento OS is geactiveerd: gratis en open source", page));
    layout->addWidget(makeNavRow("clipboard", "Klembord", "Knip- en kopieergeschiedenis (Win + V)", page, [this] {
        auto *sub = new QWidget;
        auto *vl = new QVBoxLayout(sub);
        vl->setContentsMargins(0, 4, 0, 0);
        vl->setSpacing(8);
        vl->addWidget(makeToggleRow("", "Klembordgeschiedenis", "Meerdere items opslaan en openen met Win + V",
            QSettings("Arento", "ArentoOS").value("clipboard/historyEnabled", true).toBool(), m_dark, sub, [](bool on) {
                QSettings("Arento", "ArentoOS").setValue("clipboard/historyEnabled", on);
            }));
        const bool phone = !QStandardPaths::findExecutable("kdeconnect-cli").isEmpty();
        auto *share = makeToggleRow("", "Klembord delen met je telefoon",
            phone ? "Wat je kopieert, staat ook op je gekoppelde telefoon. Wachtwoorden uit een wachtwoordbeheerder niet." : "Hiervoor is KDE Connect nodig (Telefoonkoppeling)",
            QSettings("Arento", "ArentoOS").value("clipboard/shareWithPhone", false).toBool(), m_dark, sub, [](bool on) {
                QSettings("Arento", "ArentoOS").setValue("clipboard/shareWithPhone", on);
            });
        share->setEnabled(phone);
        vl->addWidget(share);
        static const QStringList keep{"10 items", "25 items", "50 items"};
        vl->addWidget(makeComboRow("", "Aantal items bewaren", "Vastgemaakte items blijven altijd staan", keep,
            qMax(0, int(keep.indexOf(QString("%1 items").arg(QSettings("Arento", "ArentoOS").value("clipboard/maxItems", 25).toInt())))), m_dark, sub,
            [](const QString &v) { QSettings("Arento", "ArentoOS").setValue("clipboard/maxItems", v.section(' ', 0, 0).toInt()); }));
        auto *clearCard = new QWidget(sub);
        clearCard->setObjectName("card");
        auto *ccl = new QHBoxLayout(clearCard);
        ccl->setContentsMargins(16, 12, 16, 12);
        auto *clearText = new QLabel("Wis wat nu gekopieerd is en alles wat niet is vastgemaakt", clearCard);
        clearText->setObjectName("cardTitle");
        auto *clearBtn = new QPushButton("Wissen", clearCard);
        clearBtn->setObjectName("secondaryBtn");
        connect(clearBtn, &QPushButton::clicked, sub, [clearText] {
            // The shell keeps the history, also when Instellingen runs as its own program
            QGuiApplication::clipboard()->clear();
            QSettings("Arento", "ArentoOS").setValue("clipboard/clearedAt", QDateTime::currentMSecsSinceEpoch());
            clearText->setText("Het klembord is leeg");
        });
        ccl->addWidget(clearText, 1);
        ccl->addWidget(clearBtn);
        vl->addWidget(clearCard);
        vl->addStretch();
        pushSubpage("Klembord", sub);
    }));
    layout->addWidget(makeNavRow("gear", "Lokale AI-modellen",
        "Een taalmodel downloaden om Arento AI te gebruiken",
        page, [this] {
        auto *sub = new QWidget;
        auto *vl = new QVBoxLayout(sub);
        vl->setContentsMargins(0, 4, 0, 0);
        vl->setSpacing(8);
        vl->addWidget(makeSectionLabel("Arento AI — Taalmodellen op deze pc", sub));
        auto *aiRow = new QGridLayout();
        int aiIndex = 0;
        for (const QString &m : AiEnterprise::recommendedOllamaModels()) {
            auto *b = new QPushButton("Download " + m, sub);
            b->setObjectName("secondaryBtn");
            connect(b, &QPushButton::clicked, sub, [m] {
                const auto cmd = AiEnterprise::buildOllamaPullCommand(m);
                QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", cmd.join(' ') + "; read -p 'Klaar...'"});
            });
            aiRow->addWidget(b, aiIndex / 3, aiIndex % 3);
            ++aiIndex;
        }
        vl->addLayout(aiRow);

        vl->addStretch();
        pushSubpage("Lokale AI-modellen", sub);
    }));
    layout->addWidget(makeNavRow("info", "Info", "Apparaatspecificaties, naam van uw pc wijzigen, Arento OS-specificaties", page,
        [this] { pushSubpage("Info", createAboutSubpage()); }));
    layout->addStretch();
    return page;
}

QWidget *SettingsApp::createDisplaySubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    // Interactive Multi-Monitor Arrangement Canvas (Windows 11 style)
    const QList<QScreen *> screens = QGuiApplication::screens();
    auto *monCard = new QWidget(page);
    monCard->setObjectName("card");
    auto *mcl = new QVBoxLayout(monCard);
    mcl->setContentsMargins(18, 16, 18, 16);
    mcl->setSpacing(12);

    auto *canvas = new QWidget(monCard);
    canvas->setFixedHeight(130);
    canvas->setStyleSheet(m_dark
        ? "background: #141418; border: 1px solid #303038; border-radius: 8px;"
        : "background: #eef1f5; border: 1px solid #d4d4d8; border-radius: 8px;");
    auto *cRow = new QHBoxLayout(canvas);
    cRow->setContentsMargins(20, 16, 20, 16);
    cRow->setSpacing(10);
    cRow->addStretch();
    for (int i = 0; i < screens.size(); ++i) {
        const QScreen *scr = screens[i];
        auto *tile = new QPushButton(QString("%1").arg(i + 1), canvas);
        tile->setFocusPolicy(Qt::NoFocus);
        tile->setFixedSize(136, 86);
        tile->setToolTip(QString("Beeldscherm %1 • %2 • %3×%4 @ %5 Hz")
            .arg(i + 1).arg(scr->name())
            .arg(scr->geometry().width()).arg(scr->geometry().height())
            .arg(qRound(scr->refreshRate() > 1 ? scr->refreshRate() : 60)));
        const bool isPrimary = (scr == QGuiApplication::primaryScreen());
        tile->setStyleSheet(isPrimary
            ? "QPushButton { background: #0067c0; color: white; border: 2px solid #60cdff; border-radius: 8px; font-size: 26px; font-weight: bold; }"
            : "QPushButton { background: #3f3f46; color: white; border: 2px solid #71717a; border-radius: 8px; font-size: 24px; font-weight: bold; }");
        cRow->addWidget(tile);
    }
    cRow->addStretch();
    mcl->addWidget(canvas);

    auto *monActions = new QHBoxLayout();
    auto *monSummary = new QLabel(
        screens.size() == 1
            ? QString("Beeldscherm 1 (%1) — Hoofdscherm").arg(screens.first()->name())
            : QString("%1 beeldschermen gedetecteerd").arg(screens.size()), monCard);
    monSummary->setObjectName("cardMuted");
    auto *idBtn = new QPushButton("Identificeren", monCard);
    idBtn->setFocusPolicy(Qt::NoFocus);
    idBtn->setStyleSheet(m_dark
        ? "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #45454f; border-radius: 5px; padding: 5px 14px; font-size: 12px; }"
          "QPushButton:hover { background: #3a3a44; }"
        : "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 5px; padding: 5px 14px; font-size: 12px; }"
          "QPushButton:hover { background: #f3f3f3; }");
    connect(idBtn, &QPushButton::clicked, this, [] {
        const auto allScr = QGuiApplication::screens();
        for (int i = 0; i < allScr.size(); ++i) {
            auto *badge = new QLabel(QString::number(i + 1));
            badge->setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
            badge->setAlignment(Qt::AlignCenter);
            badge->setFixedSize(110, 90);
            badge->setStyleSheet("background: #0067c0; color: white; border: 2px solid #60cdff; border-radius: 10px; font-size: 42px; font-weight: bold;");
            const QRect g = allScr[i]->geometry();
            badge->move(g.x() + 36, g.y() + g.height() - 160);
            badge->show();
            QTimer::singleShot(2500, badge, &QWidget::deleteLater);
        }
    });
    monActions->addWidget(monSummary);
    monActions->addStretch();
    monActions->addWidget(idBtn);
    mcl->addLayout(monActions);
    vl->addWidget(monCard);

    vl->addWidget(makeSectionLabel("Kleur en helderheid", page));
    vl->addWidget(makeNavRow("night", "Nachtlamp", "Warmere kleuren gebruiken om u te helpen slapen", page,
        [this] { pushSubpage("Nachtlamp", createNightLightSubpage()); }));
    // The display's HDR capability is not probed: the limit is the current desktop session
    vl->addWidget(makeInfoCard("HDR", "HDR is niet beschikbaar in de huidige bureaubladsessie", page));

    vl->addWidget(makeSectionLabel("Schaal en indeling", page));
    const QStringList scales = {"100% (aanbevolen)", "125%", "150%", "175%", "200%"};
    const int savedScaleIdx = qBound(0, QSettings("Arento", "ArentoOS").value("display/scaleIdx", 0).toInt(), scales.size() - 1);
    vl->addWidget(makeComboRow("scale", "Schaal", "De grootte van tekst, apps en andere items wijzigen",
        scales, savedScaleIdx, m_dark, page, [scales](const QString &val) {
            const int idx = qMax(0, scales.indexOf(val));
            QSettings("Arento", "ArentoOS").setValue("display/scaleIdx", idx);
            static const double factors[] = {1.0, 1.25, 1.5, 1.75, 2.0};
            const double inv = 1.0 / factors[idx];
            if (auto *scr = QGuiApplication::primaryScreen()) {
                QProcess::startDetached("xrandr", {"--output", scr->name(), "--scale",
                    QString("%1x%1").arg(inv, 0, 'f', 2)});
            }
        }));

    // xrandr answers later: the row appears when it has
    vl->addWidget(makeAsyncRows(page, "xrandr", {"--query"}, [this, page](QVBoxLayout *rows, const QString &xrandrOut) {
        const QStringList modes = parseXrandrModes(xrandrOut);
        int curIdx = 0;
        if (auto *scr = QGuiApplication::primaryScreen()) {
            const QString cur = QString("%1x%2").arg(scr->geometry().width()).arg(scr->geometry().height());
            curIdx = qMax(0, modes.indexOf(cur));
        }
        rows->addWidget(makeComboRow("display", "Beeldschermresolutie", "Pas de schermresolutie aan (met 15s terugdraai-beveiliging)",
            modes, curIdx, m_dark, page, [this](const QString &m) {
                QString prevMode;
                if (auto *scr = QGuiApplication::primaryScreen())
                    prevMode = QString("%1x%2").arg(scr->geometry().width()).arg(scr->geometry().height());
                if (m == prevMode || m.isEmpty()) return;
                QProcess::startDetached("xrandr", {"-s", m});
                QSettings("Arento", "ArentoOS").setValue("display/resolution", m);

                // Windows 11 15-second keep/revert confirmation dialog
                QDialog dlg(this);
                dlg.setWindowTitle("Beeldscherminstellingen behouden?");
                dlg.setFixedWidth(400);
                auto *dl = new QVBoxLayout(&dlg);
                dl->setContentsMargins(18, 16, 18, 16);
                int secs = 15;
                auto *msg = new QLabel(QString("<b>Wil je de resolutie %1 behouden?</b><br>"
                    "Herstelt automatisch naar %2 over %3 seconden.").arg(m, prevMode).arg(secs), &dlg);
                msg->setWordWrap(true);
                dl->addWidget(msg);
                auto *btns = new QHBoxLayout();
                auto *keepBtn = new QPushButton("Wijzigingen behouden", &dlg);
                keepBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:7px 14px; font-weight:bold;");
                auto *revBtn = new QPushButton("Terugdraaien", &dlg);
                btns->addStretch();
                btns->addWidget(keepBtn);
                btns->addWidget(revBtn);
                dl->addLayout(btns);
                QTimer cd(&dlg);
                connect(&cd, &QTimer::timeout, &dlg, [&] {
                    if (--secs <= 0) { cd.stop(); dlg.reject(); }
                    else msg->setText(QString("<b>Wil je de resolutie %1 behouden?</b><br>"
                        "Herstelt automatisch naar %2 over %3 seconden.").arg(m, prevMode).arg(secs));
                });
                connect(keepBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
                connect(revBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
                cd.start(1000);
                if (dlg.exec() != QDialog::Accepted && !prevMode.isEmpty()) {
                    QProcess::startDetached("xrandr", {"-s", prevMode});
                    QSettings("Arento", "ArentoOS").setValue("display/resolution", prevMode);
                }
            }));
    }));

    vl->addWidget(makeComboRow("rotate", "Beeldschermstand", "Schermoriëntatie wijzigen",
        {"Liggend", "Staand", "Liggend (gespiegeld)", "Staand (gespiegeld)"}, 0, m_dark, page, [](const QString &ori) {
            QString arg = "normal";
            if (ori == "Staand") arg = "left";
            else if (ori == "Liggend (gespiegeld)") arg = "inverted";
            else if (ori == "Staand (gespiegeld)") arg = "right";
            QProcess::startDetached("xrandr", {"-o", arg});
        }));

    vl->addWidget(makeSectionLabel("Verwante instellingen", page));
    vl->addWidget(makeNavRow("gear", "Geavanceerd beeldscherm", "Beeldscherminformatie, vernieuwingsfrequentie", page,
        [this] { pushSubpage("Geavanceerd beeldscherm", createAdvancedDisplaySubpage()); }));
    {
        const QString primOut = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->name() : QStringLiteral("default");
        QSettings cfg("Arento", "ArentoOS");
        const QString key = "display/color/" + primOut;
        auto *iccCard = new QWidget(page);
        iccCard->setObjectName("card");
        auto *il = new QHBoxLayout(iccCard);
        il->setContentsMargins(16, 12, 16, 12);
        const QString curIcc = cfg.value(key + "/iccProfilePath").toString();
        auto *iccLbl = new QLabel(QString("<b>Kleurprofiel • %1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
                                      .arg(primOut, curIcc.isEmpty() ? "Standaard sRGB" : curIcc), iccCard);
        auto *iccBtn = new QPushButton("Profiel kiezen...", iccCard);
        iccBtn->setObjectName("secondaryBtn");
        connect(iccBtn, &QPushButton::clicked, this, [this, primOut, key, iccLbl] {
            const QString p = QFileDialog::getOpenFileName(this, "ICC-kleurprofiel kiezen",
                "/usr/share/color/icc", "ICC-profielen (*.icc *.icm)");
            if (p.isEmpty()) return;
            QSettings c("Arento", "ArentoOS");
            DisplayBackend::ColorProfileConfig cp;
            cp.outputName = primOut;
            cp.hdr10Bit = c.value(key + "/hdr10Bit", false).toBool();
            cp.autoHdrForSdr = c.value(key + "/autoHdrForSdr", false).toBool();
            cp.iccProfilePath = p;
            DisplayBackend::applyColorProfile(cp);
            iccLbl->setText(QString("<b>Kleurprofiel • %1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
                                .arg(primOut, p));
        });
        il->addWidget(iccLbl, 1);
        il->addWidget(iccBtn);
        vl->addWidget(iccCard);
    }
    vl->addWidget(makeNavRow("display", "Meerdere beeldschermen",
        "Schermen schikken, uitbreiden of dupliceren, en het hoofdbeeldscherm kiezen",
        page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        sl->setSpacing(10);

        auto *mons = new QList<SystemDepth::MonitorConfig>(SystemDepth::detectMonitors());
        auto *arrWidget = new SystemDepth::MonitorArrangementWidget(*mons, sub);
        sl->addWidget(arrWidget);

        auto *ctrlCard = new QWidget(sub);
        ctrlCard->setObjectName("card");
        auto *cl = new QVBoxLayout(ctrlCard);
        cl->setContentsMargins(16, 12, 16, 12);
        cl->setSpacing(8);

        auto *selLbl = new QLabel(QString("<b>Geselecteerd scherm: %1</b>").arg(mons->first().name), ctrlCard);
        auto *topRow = new QHBoxLayout();
        auto *idBtn = new QPushButton("Identificeren (1 / 2)", ctrlCard);
        idBtn->setObjectName("secondaryBtn");
        auto *primBtn = new QPushButton("Als hoofdbeeldscherm instellen", ctrlCard);
        primBtn->setObjectName("secondaryBtn");
        topRow->addWidget(selLbl, 1);
        topRow->addWidget(idBtn);
        topRow->addWidget(primBtn);
        cl->addLayout(topRow);

        auto *optRow = new QGridLayout();
        auto *modeBox = new QComboBox(ctrlCard);
        modeBox->addItems({"Uitbreiden", "Dupliceren"});
        auto *rotBox = new QComboBox(ctrlCard);
        rotBox->addItems({"0\u00B0 (Liggend)", "90\u00B0 (Staand)", "180\u00B0 (Omgekeerd)", "270\u00B0 (Staand omgekeerd)"});
        auto *hzBox = new QComboBox(ctrlCard);
        for (double hz : mons->first().availableHz) hzBox->addItem(QString("%1 Hz").arg(hz, 0, 'f', 0), hz);
        auto *applyBtn = new QPushButton("Opstelling toepassen", ctrlCard);
        applyBtn->setObjectName("actionBtn");
        optRow->addWidget(new QLabel("Modus", ctrlCard), 0, 0);
        optRow->addWidget(modeBox, 1, 0);
        optRow->addWidget(new QLabel("Oriëntatie", ctrlCard), 0, 1);
        optRow->addWidget(rotBox, 1, 1);
        optRow->addWidget(new QLabel("Vernieuwingssnelheid", ctrlCard), 0, 2);
        optRow->addWidget(hzBox, 1, 2);
        optRow->addWidget(applyBtn, 2, 0, Qt::AlignLeft);
        cl->addLayout(optRow);
        sl->addWidget(ctrlCard);

        connect(arrWidget, &SystemDepth::MonitorArrangementWidget::monitorSelected, sub, [mons, selLbl, rotBox, hzBox](int idx) {
            if (idx < 0 || idx >= mons->size()) return;
            const auto &m = (*mons)[idx];
            selLbl->setText(QString("<b>Geselecteerd scherm: %1</b> (%2x%3 @ %4,%5)")
                .arg(m.name).arg(m.width).arg(m.height).arg(m.x).arg(m.y));
            rotBox->setCurrentIndex((m.rotation / 90) % 4);
            hzBox->clear();
            for (double hz : m.availableHz) hzBox->addItem(QString("%1 Hz").arg(hz, 0, 'f', 0), hz);
        });
        connect(arrWidget, &SystemDepth::MonitorArrangementWidget::arrangementChanged, sub, [mons](const QList<SystemDepth::MonitorConfig> &updated) {
            *mons = updated;
        });
        connect(idBtn, &QPushButton::clicked, sub, [mons] { SystemDepth::showMonitorIdentifyOverlays(*mons); });
        connect(primBtn, &QPushButton::clicked, sub, [mons, arrWidget] {
            const int sel = arrWidget->selectedIndex();
            for (int i = 0; i < mons->size(); ++i) (*mons)[i].primary = (i == sel);
            arrWidget->setMonitors(*mons);
        });
        connect(rotBox, QOverload<int>::of(&QComboBox::currentIndexChanged), sub, [mons, arrWidget](int idx) {
            const int sel = arrWidget->selectedIndex();
            if (sel >= 0 && sel < mons->size()) {
                (*mons)[sel].rotation = idx * 90;
                arrWidget->setMonitors(*mons);
            }
        });
        connect(hzBox, QOverload<int>::of(&QComboBox::currentIndexChanged), sub, [mons, arrWidget, hzBox](int idx) {
            const int sel = arrWidget->selectedIndex();
            if (sel >= 0 && sel < mons->size() && idx >= 0)
                (*mons)[sel].refreshHz = hzBox->itemData(idx).toDouble();
        });
        connect(applyBtn, &QPushButton::clicked, sub, [mons, modeBox] {
            SystemDepth::applyMonitorConfigs(*mons, modeBox->currentIndex() == 1);
        });
        connect(sub, &QObject::destroyed, [mons] { delete mons; });
        sl->addStretch();
        pushSubpage("Multi-Monitor-opstelling", sub);
    }));
    vl->addWidget(DeviceSettings::sensorCards(page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createNightLightSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QSettings cfg("Arento", "ArentoOS");
    const bool initOn = cfg.value("display/nightlight", false).toBool();
    const int initStr = cfg.value("display/nightlightStrength", 50).toInt();

    auto *strCard = new QWidget(page);
    strCard->setObjectName("card");
    auto *sl = new QVBoxLayout(strCard);
    sl->setContentsMargins(16, 12, 16, 12);
    auto *strLbl = new QLabel(QString("Sterkte: %1%").arg(initStr), strCard);
    strLbl->setObjectName("cardTitle");
    auto *slider = new QSlider(Qt::Horizontal, strCard);
    slider->setRange(10, 90);
    slider->setValue(initStr);
    sl->addWidget(strLbl);
    sl->addWidget(slider);

    QWidget *nightRow = makeToggleRow("night", "Nachtlamp nu inschakelen", "Warmere kleuren op uw beeldscherm gebruiken", initOn, m_dark, page, [slider](bool on) {
        QSettings("Arento", "ArentoOS").setValue("display/nightlight", on);
        applyNightLightGamma(on, slider->value());
    });
    vl->addWidget(nightRow);
    // Quick Settings (or another process) can change the same setting: follow it while this page is open
    auto *nightSync = new QTimer(page);
    nightSync->setInterval(1500);
    connect(nightSync, &QTimer::timeout, page, [nightRow, slider, strLbl] {
        if (!nightRow->isVisible()) return;
        QSettings s("Arento", "ArentoOS");
        s.sync();
        const bool on = s.value("display/nightlight", false).toBool();
        const int str = qBound(10, s.value("display/nightlightStrength", 50).toInt(), 90);
        if (slider->value() != str) {
            QSignalBlocker b(slider);
            slider->setValue(str);
            strLbl->setText(QString("Sterkte: %1%").arg(str));
        }
        if (auto *sw = nightRow->findChild<QAbstractButton *>(); sw && sw->isChecked() != on)
            sw->setChecked(on);
    });
    nightSync->start();
    connect(slider, &QSlider::valueChanged, this, [strLbl](int v) {
        strLbl->setText(QString("Sterkte: %1%").arg(v));
        QSettings cfg2("Arento", "ArentoOS");
        cfg2.setValue("display/nightlightStrength", v);
        if (cfg2.value("display/nightlight", false).toBool())
            applyNightLightGamma(true, v);
    });
    vl->addWidget(strCard);
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createAdvancedDisplaySubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    QString res = "1280 x 800";
    QString outName = "Virtual1";
    double hz = 60.0;
    if (auto *scr = QGuiApplication::primaryScreen()) {
        res = QString("%1 x %2").arg(scr->geometry().width()).arg(scr->geometry().height());
        outName = scr->name();
        if (scr->refreshRate() > 1.0) hz = scr->refreshRate();
    }

    vl->addWidget(makeInfoCard("Beeldscherm", outName, page));
    vl->addWidget(makeInfoCard("Bureaubladmodus", QString("%1, %2 Hz").arg(res).arg(hz, 0, 'f', 0), page));
    // Live xrandr refresh rates & VRR capability: the two rows appear when xrandr has answered
    vl->addWidget(makeAsyncRows(page, "xrandr", {"--prop"}, [this, page, outName](QVBoxLayout *rows, const QString &out) {
        QStringList rates = {"60 Hz"};
        const bool vrrSupported = out.contains("vrr_capable: 1");
        const QString curMode = QString("%1x%2").arg(
            QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().width() : 1280).arg(
            QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().height() : 800);
        for (const QString &line : out.split('\n')) {
            if (line.trimmed().startsWith(curMode + " ")) {
                rates.clear();
                const QStringList toks = line.trimmed().split(QRegularExpression("\\s+"));
                for (int i = 1; i < toks.size(); ++i) {
                    QString r = toks[i];
                    r.remove('*').remove('+');
                    bool ok = false;
                    const double rv = r.toDouble(&ok);
                    if (ok && rv >= 24.0)
                        rates << QString("%1 Hz").arg(rv, 0, 'f', 0);
                }
                rates.removeDuplicates();
                if (rates.isEmpty()) rates << "60 Hz";
                break;
            }
        }
        rows->addWidget(makeComboRow("display", "Kies een vernieuwingsfrequentie", "Een hogere frequentie zorgt voor vloeiendere bewegingen",
            rates, 0, m_dark, page, [outName](const QString &val) {
                const QString num = val.section(' ', 0, 0);
                QProcess::startDetached("xrandr", {"--output", outName, "--rate", num});
            }));
        rows->addWidget(makeToggleRow("hdr", "Variabele vernieuwingsfrequentie",
            vrrSupported ? "Ondersteund door uw beeldscherm en GPU-stuurprogramma"
                         : "Niet ondersteund door het huidige beeldscherm",
            vrrSupported, m_dark, page, [outName, vrrSupported](bool on) {
                if (vrrSupported)
                    QProcess::startDetached("xrandr", {"--output", outName, "--set", "vrr_capable", on ? "1" : "0"});
            }));
    }));
    vl->addWidget(makeInfoCard("Bitdiepte", "8-bits (24-bits RGB)", page));
    vl->addWidget(makeInfoCard("Kleurindeling", "RGB", page));
    vl->addWidget(makeInfoCard("Kleurruimte", "Standaard dynamisch bereik (SDR)", page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createSoundSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    vl->addWidget(makeSectionLabel("Uitvoer", page));
    vl->addWidget(makeAsyncRows(page, "env", {"LC_ALL=C", "pactl", "list", "sinks"}, [this, page](QVBoxLayout *rows, const QString &out) {
        const auto sinks = SystemDepth::parseAudioDevices(out, false);
        if (sinks.isEmpty() || sinks.first().id == QLatin1String("auto_null")) {
            rows->addWidget(makeInfoCard("Kies waar u geluid wilt afspelen", "Geen geluidsapparaat gevonden", page));
            return;
        }
        QStringList names;
        for (const auto &sink : sinks) // two of the same speakers stay apart
            names << (names.contains(sink.description) ? QString("%1 (%2)").arg(sink.description).arg(names.size() + 1) : sink.description);
        rows->addWidget(makeComboRow("sound", "Kies waar u geluid wilt afspelen", "Standaarduitvoerapparaat",
            names, 0, m_dark, page, [names, sinks](const QString &name) {
                const int index = int(names.indexOf(name));
                if (index >= 0)
                    Accessibility::selectOutputSink(sinks.at(index).id);
            }));
    }));

    auto *volCard = new QWidget(page);
    volCard->setObjectName("card");
    auto *vcl = new QVBoxLayout(volCard);
    vcl->setContentsMargins(16, 12, 16, 12);
    auto *vLbl = new QLabel("<b>Volume: 75%</b>", volCard);
    auto *vSl = new QSlider(Qt::Horizontal, volCard);
    vSl->setRange(0, 100);
    vSl->setEnabled(false); // until the real volume is known
    vLbl->setText("<b>Volume</b>");
    {
        QPointer<QSlider> sg(vSl);
        QPointer<QLabel> lg(vLbl);
        SystemVolume::query(vSl, [sg, lg](int pct) {
            if (!sg || pct < 0) return;
            const QSignalBlocker block(sg);
            sg->setValue(qMin(pct, 100));
            sg->setEnabled(true);
            if (lg) lg->setText(QString("<b>Volume: %1%</b>").arg(sg->value()));
        });
    }
    connect(vSl, &QSlider::valueChanged, this, [vLbl](int v) {
        vLbl->setText(QString("<b>Volume: %1%</b>").arg(v));
        QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@", QString("%1%").arg(v)});
    });
    vcl->addWidget(vLbl);
    vcl->addWidget(vSl);
    vl->addWidget(volCard);

    vl->addWidget(makeToggleRow("sound", "Arento-systeemgeluiden", "Speel subtiele Fluent-geluiden bij meldingen, fouten en screenshots",
        SoundEffects::isEnabled(), m_dark, page, [](bool on) {
            SoundEffects::setEnabled(on);
            if (on) SoundEffects::play(SoundEffects::Event::Notify);
        }));

    vl->addWidget(makeSectionLabel("Invoer & Microfoontest", page));
    auto *micCard = new QWidget(page);
    micCard->setObjectName("card");
    auto *mcl = new QHBoxLayout(micCard);
    mcl->setContentsMargins(16, 12, 16, 12);
    auto *micStatus = new QLabel("<b>Microfoon testen</b><br><span style='color:#71717a;font-size:11px;'>Neemt 3 seconden op en speelt het terug</span>", micCard);
    auto *micTestBtn = new QPushButton("Microfoon testen (3s)", micCard);
    micTestBtn->setObjectName("actionBtn");
    QPointer<QLabel> safeMicLbl(micStatus);
    QPointer<QPushButton> safeMicBtn(micTestBtn);
    connect(micTestBtn, &QPushButton::clicked, this, [this, safeMicLbl, safeMicBtn] {
        if (safeMicBtn) safeMicBtn->setEnabled(false);
        SysBackends::runMicrophoneTestAsync(this, [safeMicLbl, safeMicBtn](const QString &st) {
            if (safeMicLbl) safeMicLbl->setText(QString("<b>Microfoon testen</b><br><span style='color:#71717a;font-size:11px;'>%1</span>").arg(st.toHtmlEscaped()));
            if (safeMicBtn && (st.contains("voltooid") || st.contains("mislukt") || st.contains("vereist")))
                safeMicBtn->setEnabled(true);
        });
    });
    mcl->addWidget(micStatus, 1);
    mcl->addWidget(micTestBtn);
    vl->addWidget(micCard);

    vl->addWidget(makeSectionLabel("Volumemixer", page));
    auto *mixerCard = new QWidget(page);
    mixerCard->setObjectName("card");
    auto *mxl = new QVBoxLayout(mixerCard);
    mxl->setContentsMargins(16, 12, 16, 12);
    mxl->setSpacing(6);
    auto *mxHint = new QLabel("Actieve audiostreams ophalen...", mixerCard);
    mxHint->setStyleSheet("font-size: 11px; color: #71717a;");
    mxHint->setWordWrap(true);
    mxl->addWidget(mxHint);
    QPointer<QWidget> safeMxCard(mixerCard);
    QPointer<QLabel> safeMxHint(mxHint);
    SysBackends::listAppAudioStreamsAsync(this, [safeMxCard, safeMxHint, mxl](const QList<SysBackends::AppAudioStream> &streams) {
        if (!safeMxCard) return;
        if (streams.isEmpty()) {
            if (safeMxHint) safeMxHint->setText("Momenteel spelen geen apps geluid af. Start muziek of een video om per-app volume te regelen.");
            return;
        }
        if (safeMxHint) safeMxHint->hide();
        for (const auto &s : streams) {
            auto *row = new QHBoxLayout();
            row->addWidget(new QLabel(QString("<b>%1</b>").arg(s.appName.toHtmlEscaped()), safeMxCard), 1);
            auto *sl = new QSlider(Qt::Horizontal, safeMxCard);
            sl->setRange(0, 150);
            sl->setValue(s.volumePct);
            sl->setFixedWidth(160);
            auto *muteBtn = new QPushButton(s.muted ? "Gedempt" : "Dempen", safeMxCard);
            muteBtn->setCheckable(true);
            muteBtn->setChecked(s.muted);
            muteBtn->setObjectName("secondaryBtn");
            QObject::connect(sl, &QSlider::valueChanged, safeMxCard, [idx = s.index](int v) {
                SysBackends::setAppStreamVolume(idx, v);
            });
            QObject::connect(muteBtn, &QPushButton::toggled, safeMxCard, [idx = s.index, muteBtn](bool on) {
                muteBtn->setText(on ? "Gedempt" : "Dempen");
                SysBackends::setAppStreamMuted(idx, on);
            });
            row->addWidget(sl);
            row->addWidget(muteBtn);
            mxl->addLayout(row);
        }
    });
    vl->addWidget(mixerCard);

    // PipeWire RNNoise + Voice Clarity Echo Cancellation
    vl->addWidget(makeSectionLabel("Microfoonverbetering (Voice Clarity)", page));
    vl->addWidget(makeToggleRow("mic", "Ruisonderdrukking",
        "Filtert achtergrondgeluid zoals ventilatoren en getyp weg",
        SystemDepth::isRnnoiseEnabled(), m_dark, page, [](bool on) {
            SystemDepth::applyPipeWireVoiceClarity(on, SystemDepth::isEchoCancelEnabled());
        }));
    vl->addWidget(makeToggleRow("mic", "Akoestische echo-onderdrukking (Voice Clarity)",
        "Haalt echo weg en houdt je stem even luid tijdens gesprekken",
        SystemDepth::isEchoCancelEnabled(), m_dark, page, [](bool on) {
            SystemDepth::applyPipeWireVoiceClarity(SystemDepth::isRnnoiseEnabled(), on);
        }));

    vl->addWidget(makeSectionLabel("Ruimtelijk geluid en delen", page));
    vl->addWidget(DeviceSettings::soundCards(page));

    vl->addWidget(makeSectionLabel("Balans & luidsprekertest", page));
    auto *balCard = new QWidget(page);
    balCard->setObjectName("card");
    auto *bl = new QVBoxLayout(balCard);
    bl->setContentsMargins(16, 12, 16, 12);
    bl->setSpacing(8);
    auto *balRow = new QHBoxLayout();
    auto *balLbl = new QLabel(QString("<b>Links / Rechts balans</b> (%1)").arg(SystemDepth::audioBalance()), balCard);
    auto *balSl = new QSlider(Qt::Horizontal, balCard);
    balSl->setRange(-100, 100);
    balSl->setValue(SystemDepth::audioBalance());
    balSl->setFixedWidth(200);
    connect(balSl, &QSlider::valueChanged, balCard, [balLbl](int v) {
        balLbl->setText(QString("<b>Links / Rechts balans</b> (%1)").arg(v));
        SystemDepth::setAudioBalance(v);
    });
    balRow->addWidget(balLbl, 1);
    balRow->addWidget(new QLabel("L", balCard));
    balRow->addWidget(balSl);
    balRow->addWidget(new QLabel("R", balCard));
    bl->addLayout(balRow);

    bl->addWidget(new QLabel("Luidsprekertest per kanaal:", balCard));
    auto *testRow = new QGridLayout();
    const QList<QPair<QString, QString>> speakers{{"Left", "Links"}, {"Right", "Rechts"}, {"Center", "Midden"},
                                                  {"LFE", "Subwoofer"}, {"RearLeft", "Linksachter"}, {"RearRight", "Rechtsachter"}};
    for (int i = 0; i < speakers.size(); ++i) {
        auto *tb = new QPushButton(speakers.at(i).second, balCard);
        tb->setObjectName("secondaryBtn");
        connect(tb, &QPushButton::clicked, balCard, [ch = speakers.at(i).first] { SystemDepth::testSpeakerChannel(ch); });
        testRow->addWidget(tb, i / 3, i % 3);
    }
    bl->addLayout(testRow);
    vl->addWidget(balCard);

    // Per-App Audio Routing (Output & Input device per app)
    vl->addWidget(makeSectionLabel("Per-app Audio-routing (uitvoer & invoer per app)", page));
    auto *routeCard = new QWidget(page);
    routeCard->setObjectName("card");
    auto *rl = new QVBoxLayout(routeCard);
    rl->setContentsMargins(16, 12, 16, 12);
    rl->setSpacing(6);
    // pactl runs three times: on a worker thread, the card fills in when they are done
    struct AudioRouting {
        QList<SystemDepth::AudioDeviceInfo> outDevs, inDevs;
        QList<SystemDepth::AudioAppStream> appStreams;
    };
    auto *routeHint = new QLabel("Audio-apparaten zoeken…", routeCard);
    rl->addWidget(routeHint);
    runBackground<AudioRouting>(routeCard, [] {
        return AudioRouting{SystemDepth::listAudioDevices(false), SystemDepth::listAudioDevices(true),
                            SystemDepth::listPerAppAudioStreams()};
    }, [routeCard, rl, routeHint](const AudioRouting &audio) {
        routeHint->deleteLater();
        const auto &outDevs = audio.outDevs;
        const auto &inDevs = audio.inDevs;
        const auto &appStreams = audio.appStreams;
        if (appStreams.isEmpty()) {
            auto *none = new QLabel("Er speelt nu geen app geluid af. Start een game of muziek om per app een apparaat te kiezen.", routeCard);
            none->setWordWrap(true);
            rl->addWidget(none);
        } else {
            for (const auto &st : appStreams) {
                auto *row = new QHBoxLayout();
                row->addWidget(new QLabel(QString("<b>%1</b> (%2)").arg(st.appName.toHtmlEscaped(), st.isInput ? "Invoer" : "Uitvoer"), routeCard), 1);
                auto *devBox = new QComboBox(routeCard);
                const auto &devs = st.isInput ? inDevs : outDevs;
                for (const auto &d : devs) devBox->addItem(d.description, d.id);
                QObject::connect(devBox, QOverload<int>::of(&QComboBox::currentIndexChanged), routeCard, [devBox, id = st.id, isIn = st.isInput](int idx) {
                    if (idx >= 0) SystemDepth::routeAppAudioStream(id, devBox->itemData(idx).toString(), isIn);
                });
                row->addWidget(devBox);
                rl->addLayout(row);
            }
        }
    });
    vl->addWidget(routeCard);
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createStorageSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QStorageInfo st = QStorageInfo::root();
    const double totGb = st.bytesTotal() / (1024.0 * 1024.0 * 1024.0);
    const double usedGb = (st.bytesTotal() - st.bytesAvailable()) / (1024.0 * 1024.0 * 1024.0);
    const double freeGb = st.bytesAvailable() / (1024.0 * 1024.0 * 1024.0);
    const int pct = totGb > 0 ? int(100.0 * usedGb / totGb) : 0;

    auto *card = new QWidget(page);
    card->setObjectName("card");
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->addWidget(new QLabel(QString("<b>Lokale schijf (C:) — %1 GB</b>").arg(totGb, 0, 'f', 1), card));
    auto *bar = new QProgressBar(card);
    bar->setRange(0, 100);
    bar->setValue(pct);
    bar->setTextVisible(false);
    cl->addWidget(bar);
    cl->addWidget(new QLabel(QString("%1 GB gebruikt   •   %2 GB beschikbaar (%3%)").arg(usedGb, 0, 'f', 1).arg(freeGb, 0, 'f', 1).arg(pct), card));
    vl->addWidget(card);

    vl->addWidget(makeInfoCard("Bestandssysteem", QString::fromUtf8(st.fileSystemType()), page));

    // Opslaggevoel (Storage Sense) — calculate & clean thumbnail cache + Trash
    auto *senseCard = new QWidget(page);
    senseCard->setObjectName("card");
    auto *scl = new QVBoxLayout(senseCard);
    scl->setContentsMargins(16, 12, 16, 12);
    scl->setSpacing(6);
    scl->addWidget(new QLabel("<b>Opslaggevoel (Storage Sense)</b>", senseCard));
    auto calcReclaimMb = []() -> double { // scans directories: only on a worker thread
        qint64 bytes = 0;
        for (const QString &d : QStringList{QDir::homePath() + "/.cache/thumbnails",
                                            QDir::homePath() + "/.local/share/Trash/files"}) {
            QDirIterator it(d, QDir::Files, QDirIterator::Subdirectories);
            while (it.hasNext()) { it.next(); bytes += it.fileInfo().size(); }
        }
        return bytes / (1024.0 * 1024.0);
    };
    auto *senseLbl = new QLabel("Op te ruimen (miniatuurcache + Prullenbak): berekenen…", senseCard);
    auto senseGeneration = std::make_shared<int>(0); // a scan from before a clean-up is out of date
    runBackground<double>(senseLbl, calcReclaimMb, [senseLbl, senseGeneration](const double &mb) {
        if (*senseGeneration == 0)
            senseLbl->setText(QString("Op te ruimen (miniatuurcache + Prullenbak): %1 MB").arg(mb, 0, 'f', 1));
    });
    senseLbl->setStyleSheet("font-size: 11px; color: #71717a;");
    auto *cleanBtn = new QPushButton("Tijdelijke bestanden en Prullenbak nu opschonen", senseCard);
    cleanBtn->setObjectName("actionBtn");
    connect(cleanBtn, &QPushButton::clicked, this, [this, senseLbl, calcReclaimMb, senseGeneration] {
        if (QMessageBox::warning(this, "Prullenbak & cache legen",
                "Weet u zeker dat u alle tijdelijke miniatuurcaches en de volledige Prullenbak definitief wilt verwijderen?",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        QDir(QDir::homePath() + "/.cache/thumbnails").removeRecursively();
        QDir(QDir::homePath() + "/.local/share/Trash/files").removeRecursively();
        QDir(QDir::homePath() + "/.local/share/Trash/info").removeRecursively();
        QDir().mkpath(QDir::homePath() + "/.local/share/Trash/files");
        QDir().mkpath(QDir::homePath() + "/.local/share/Trash/info");
        const int generation = ++*senseGeneration;
        runBackground<double>(senseLbl, calcReclaimMb, [senseLbl, senseGeneration, generation](const double &mb) {
            if (generation == *senseGeneration)
                senseLbl->setText(QString("Opgeschoond! Resterend: %1 MB").arg(mb, 0, 'f', 1));
        });
    });
    scl->addWidget(senseLbl);
    scl->addWidget(cleanBtn, 0, Qt::AlignLeft);
    vl->addWidget(senseCard);

    // Automatic Storage Sense schedule, carried out by BackgroundMaintenance in the shell
    const auto ssCfg = SettingsPro::loadStorageSenseConfig();
    vl->addWidget(makeComboRow("storage", "Automatisch Opslaggevoel-schema",
        "Ruimt op de achtergrond op volgens de keuzes hieronder, zolang je bent aangemeld",
        {"Uit", "Elke dag", "Elke week", "Elke maand"}, static_cast<int>(ssCfg.schedule), m_dark, page, [](const QString &v) {
            auto c = SettingsPro::loadStorageSenseConfig();
            c.schedule = v.contains("dag") ? SettingsPro::StorageSchedule::Daily
                       : v.contains("week") ? SettingsPro::StorageSchedule::Weekly
                       : v.contains("maand") ? SettingsPro::StorageSchedule::Monthly
                       : SettingsPro::StorageSchedule::Off;
            SettingsPro::saveStorageSenseConfig(c);
        }));
    const auto daysIndex = [](const QList<int> &days, int value) { return qMax(0, int(days.indexOf(value))); };
    // "30 dagen" -> 30, "Nooit" -> 0
    const auto daysOf = [](const QString &v) { return v.section(' ', 0, 0).toInt(); };
    vl->addWidget(makeComboRow("delete", "Prullenbak", "Verwijdert items definitief als ze langer dan dit in de Prullenbak staan",
        {"Nooit", "14 dagen", "30 dagen", "60 dagen"}, daysIndex({0, 14, 30, 60}, ssCfg.trashMaxDays), m_dark, page,
        [daysOf](const QString &v) {
            auto c = SettingsPro::loadStorageSenseConfig();
            c.trashMaxDays = daysOf(v);
            SettingsPro::saveStorageSenseConfig(c);
        }));
    vl->addWidget(makeComboRow("folder", "Downloads", "Verplaatst losse bestanden die zo lang niet zijn gebruikt naar de Prullenbak",
        {"Nooit", "30 dagen", "60 dagen"}, daysIndex({0, 30, 60}, ssCfg.downloadsMaxDays), m_dark, page,
        [daysOf](const QString &v) {
            auto c = SettingsPro::loadStorageSenseConfig();
            c.downloadsMaxDays = daysOf(v);
            SettingsPro::saveStorageSenseConfig(c);
        }));

    vl->addWidget(makeNavRow("storage", "Stations controleren en optimaliseren", "Gezondheid van schijven en onderhoud van SSD's", page,
        [this] { pushSubpage("Stations", SettingsExtra::driveHealthPage()); }));
    vl->addWidget(makeInfoCard("Een usb-station versleutelen", "Klik in Verkenner met rechts op het station, kies Formatteren en dan Versleuteld met een wachtwoord", page));
    // Disk Usage by Category (Apps, Documenten, Afbeeldingen, Video's, Tijdelijke bestanden, Systeem)
    vl->addWidget(makeSectionLabel("Schijfgebruik per categorie", page));
    // Scans the home folder: on a worker thread, the bar and cards appear when it is done
    auto *catBox = new QWidget(page);
    auto *catLay = new QVBoxLayout(catBox);
    catLay->setContentsMargins(0, 0, 0, 0);
    catLay->setSpacing(10);
    auto *catHint = new QLabel("Schijfgebruik berekenen…", catBox);
    catHint->setStyleSheet("font-size: 11px; color: #71717a;");
    catLay->addWidget(catHint);
    vl->addWidget(catBox);
    runBackground<QList<SettingsPro::DiskCategoryUsage>>(catBox, [] { return SettingsPro::scanDiskUsageByCategory(); },
        [catBox, catLay, catHint](const QList<SettingsPro::DiskCategoryUsage> &cats) {
        catHint->deleteLater();
        catLay->addWidget(new SettingsPro::DiskCategoryBarWidget(cats, catBox));
        for (const auto &c : cats) {
            auto *row = makeInfoCard(c.name, c.bytes > 0 ? QLocale().formattedDataSize(c.bytes, 1, QLocale::DataSizeTraditionalFormat) : QString("Leeg"), catBox);
            if (auto *rowLay = qobject_cast<QBoxLayout *>(row->layout())) { // the colour of this part of the bar
                auto *dot = new QLabel(row);
                dot->setFixedSize(12, 12);
                dot->setStyleSheet(QString("background: %1; border-radius: 6px;").arg(c.colorHex));
                rowLay->insertWidget(0, dot);
            }
            catLay->addWidget(row);
        }
    });
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createAboutSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    vl->addWidget(makeSectionLabel("Apparaatspecificaties", page));
    vl->addWidget(makeInfoCard("Apparaatnaam", QSysInfo::machineHostName(), page));
    vl->addWidget(makeInfoCard("Processor", readCpuModel(), page));
    vl->addWidget(makeInfoCard("Geïnstalleerd RAM-geheugen", readTotalRam(), page));
    vl->addWidget(makeInfoCard("Systeemtype", QString("%1 (%2 kernen)").arg(QSysInfo::currentCpuArchitecture()).arg(QThread::idealThreadCount()), page));

    vl->addWidget(makeSectionLabel("Arento OS-specificaties", page));
    vl->addWidget(makeInfoCard("Editie", QStringLiteral("Arento OS"), page));
    vl->addWidget(makeInfoCard("Versie", QStringLiteral(ARENTO_VERSION), page));
    // No separate Arento OS build number exists: show the full kernel release under its own name
    vl->addWidget(makeInfoCard("Systeemversie", QSysInfo::kernelVersion(), page));
    vl->addWidget(makeInfoCard("Auteur & Licentie", "Yorre Saerens — GNU GPLv3", page));
    vl->addStretch();
    return page;
}

// ============================================================================
// 2. Bluetooth en apparaten (exact video 04:40–04:45)
// ============================================================================
QWidget *SettingsApp::createAddDeviceSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);
    auto *status = new QLabel(page);
    status->setObjectName("cardSub");
    vl->addWidget(status);
    auto *listHost = new QWidget(page);
    auto *ll = new QVBoxLayout(listHost);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(6);
    vl->addWidget(listHost);
    auto *again = new QPushButton("Opnieuw zoeken", page);
    again->setObjectName("secondaryBtn");
    vl->addWidget(again, 0, Qt::AlignLeft);
    vl->addStretch();
    if (!SysBackends::radioHardwarePresent("bluetooth")) {
        status->setText("Deze computer heeft geen Bluetooth. Sluit een Bluetooth-adapter aan op een usb-poort en probeer het opnieuw.");
        connect(again, &QPushButton::clicked, this, [this] {
            popToDepth(int(m_navStack.size()) - 1);
            pushSubpage("Apparaat toevoegen", createAddDeviceSubpage());
        });
        return page;
    }
    auto *poll = new QTimer(page);
    poll->setInterval(1500);
    auto left = std::make_shared<int>(0);
    const auto show = [this, listHost, ll, status, left](const QList<SysBackends::BluetoothDevice> &devices) {
        QStringList found;
        for (const auto &d : devices)
            if (!d.paired)
                found << d.address + d.name;
        if (*left <= 0)
            status->setText(found.isEmpty() ? "Geen nieuwe apparaten gevonden. Zet het apparaat in de koppelstand en zoek opnieuw."
                                            : "Kies het apparaat dat je wilt koppelen.");
        if (listHost->property("found").toStringList() == found)
            return;
        listHost->setProperty("found", found);
        while (QLayoutItem *it = ll->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        for (const auto &d : devices) {
            if (d.paired)
                continue;
            auto *card = new QWidget(listHost);
            card->setObjectName("card");
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(16, 10, 16, 10);
            auto *name = new QLabel(card);
            name->setObjectName("cardTitle");
            name->setTextFormat(Qt::PlainText); // the device chose this name
            name->setText(d.name.isEmpty() ? d.address : d.name);
            cl->addWidget(name, 1);
            auto *pair = new QPushButton("Koppelen", card);
            pair->setObjectName("actionBtn");
            connect(pair, &QPushButton::clicked, this, [this, d] { SysBackends::bluezPairWithPinConfirm(d, this); });
            cl->addWidget(pair);
            ll->addWidget(card);
        }
    };
    connect(poll, &QTimer::timeout, page, [page, poll, left, again, show] {
        if (--*left <= 0) {
            poll->stop();
            again->setEnabled(true);
        }
        SysBackends::listBluezDevicesAsync(page, show);
    });
    const auto search = [status, again, poll, left] {
        status->setText("Zoeken naar apparaten in de buurt. Zet je apparaat in de koppelstand.");
        again->setEnabled(false);
        *left = 8;
        QProcess::startDetached("bluetoothctl", {"--timeout", "12", "scan", "on"});
        poll->start();
    };
    connect(again, &QPushButton::clicked, page, search);
    search();
    return page;
}

QWidget *SettingsApp::createBluetoothPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    // Windows 11 Bluetooth Quick Device Tiles (matches video 04:40)
    auto *tileRow = new QHBoxLayout();
    tileRow->setSpacing(10);
    auto makeBtTile = [&](const QString &iconKey, const QString &name, const QString &sub, std::function<void()> onClick) {
        auto *card = new QPushButton(page);
        card->setObjectName("navRow");
        card->setFixedHeight(104);
        card->setFocusPolicy(Qt::NoFocus);
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(4);
        auto *ic = new QLabel(card);
        ic->setAlignment(Qt::AlignCenter);
        ic->setPixmap(WinIcons::fluentGlyph(iconKey, 24, m_dark ? QColor("#f3f3f3") : QColor("#1a1a1a")).pixmap(24, 24));
        ic->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *nm = new QLabel(name, card);
        nm->setObjectName("cardTitle");
        nm->setAlignment(Qt::AlignCenter);
        nm->setAttribute(Qt::WA_TransparentForMouseEvents);
        auto *sb = new QLabel(sub, card);
        sb->setObjectName("cardMuted");
        sb->setAlignment(Qt::AlignCenter);
        sb->setAttribute(Qt::WA_TransparentForMouseEvents);
        cl->addWidget(ic);
        cl->addWidget(nm);
        cl->addWidget(sb);
        if (onClick) connect(card, &QPushButton::clicked, this, onClick);
        return card;
    };
    tileRow->addWidget(makeBtTile("sound", "Audio-apparaten", "Uitvoer & volume beheren", [this] { pushSubpage("Geluid", createSoundSubpage()); }), 1);
    tileRow->addWidget(makeBtTile("keyboard", "Invoerapparaten", "Muis & toetsenbord", [this] { pushSubpage("Muis", createMouseSubpage()); }), 1);
    tileRow->addWidget(makeBtTile("bluetooth", "Apparaat toevoegen", "Scannen naar apparaten", [this] {
        pushSubpage("Apparaat toevoegen", createAddDeviceSubpage());
    }), 1);
    vl->addLayout(tileRow);
    vl->addSpacing(6);

    QWidget *btRow = makeToggleRow("bluetooth", "Bluetooth", UiTranslate::text("Zichtbaar voor andere apparaten als") + " " + QSysInfo::machineHostName(),
        false, m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("bt/enabled", on);
            SysBackends::bluezSetPowered(on);
        });
    vl->addWidget(btRow);
    runQuickCmdAsync("env", {"LC_ALL=C", "bluetoothctl", "show"}, page, [btRow](const QString &out) {
        if (!out.isEmpty())
            showToggleState(btRow, out.contains("Powered: yes"));
    });

    // Live BlueZ D-Bus device list with Battery1 % & PIN Pairing; follows scans, pairing and connecting
    auto *btHost = new QWidget(page);
    auto *btLayout = new QVBoxLayout(btHost);
    btLayout->setContentsMargins(0, 0, 0, 0);
    btLayout->setSpacing(6);
    vl->addWidget(btHost);
    auto fillBt = [this, btHost, btLayout](const QList<SysBackends::BluetoothDevice> &devs) {
        QStringList sig;
        for (const auto &d : devs)
            sig << QStringLiteral("%1|%2|%3|%4|%5").arg(d.address, d.name).arg(d.paired).arg(d.connected).arg(d.batteryPct);
        btHost->setProperty("deviceSignature", sig.join('\n'));
        while (QLayoutItem *it = btLayout->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        if (devs.isEmpty())
            return;
        btLayout->addWidget(makeSectionLabel("Gekoppelde en gevonden apparaten", btHost));
        for (const auto &d : devs) {
            auto *card = new QWidget(btHost);
            card->setObjectName("card");
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(14, 10, 14, 10);
            const QString batTxt = d.batteryPct >= 0 ? QString("  •  Batterij: %1%").arg(d.batteryPct) : QString();
            const QString stTxt = d.connected ? "Verbonden" : (d.paired ? "Gekoppeld" : "Niet gekoppeld");
            cl->addWidget(new QLabel(QString("<b>%1</b><br><span style='color:#71717a;font-size:11px;'>%2  •  %3%4</span>")
                .arg(d.name.toHtmlEscaped(), d.address, stTxt, batTxt), card), 1);
            if (!d.paired) {
                auto *pairBtn = new QPushButton("Koppelen (PIN)", card);
                pairBtn->setObjectName("actionBtn");
                connect(pairBtn, &QPushButton::clicked, this, [this, d] { SysBackends::bluezPairWithPinConfirm(d, this); });
                cl->addWidget(pairBtn);
            } else {
                auto *connBtn = new QPushButton(d.connected ? "Verbreken" : "Verbinden", card);
                connBtn->setObjectName(d.connected ? "secondaryBtn" : "actionBtn");
                connect(connBtn, &QPushButton::clicked, this, [d] { SysBackends::bluezConnect(d.objectPath, !d.connected); });
                cl->addWidget(connBtn);
            }
            btLayout->addWidget(card);
        }
    };
    SysBackends::listBluezDevicesAsync(btHost, fillBt);
    auto *btPoll = new QTimer(btHost);
    btPoll->setInterval(3000);
    connect(btPoll, &QTimer::timeout, btHost, [btHost, fillBt] {
        if (!btHost->isVisible()) return;
        SysBackends::listBluezDevicesAsync(btHost, [btHost, fillBt](const QList<SysBackends::BluetoothDevice> &devs) {
            QStringList sig;
            for (const auto &d : devs)
                sig << QStringLiteral("%1|%2|%3|%4|%5").arg(d.address, d.name).arg(d.paired).arg(d.connected).arg(d.batteryPct);
            if (sig.join('\n') != btHost->property("deviceSignature").toString())
                fillBt(devs);
        });
    });
    btPoll->start();

    // Bluetooth Audio Codecs, LE Audio / Hearing Aid (24H2) & Swift Pair
    vl->addWidget(makeSectionLabel("Bluetooth-audio", page));
    const QStringList btCodecs = SystemDepth::supportedBluetoothCodecs();
    const int curCodecIdx = qMax(0, btCodecs.indexOf(SystemDepth::preferredBluetoothCodec()));
    vl->addWidget(makeComboRow("bluetooth", "Bluetooth-audiocodec",
        "Kies voorkeurscodec voor A2DP/BAP koptelefoons (SBC, AAC, aptX, aptX HD, LDAC, LC3)",
        btCodecs, curCodecIdx, m_dark, page, [](const QString &codec) {
            SystemDepth::setPreferredBluetoothCodec(codec);
        }));
    vl->addWidget(DeviceSettings::bluetoothCards(page));
    vl->addWidget(makeNavRow("printer", "Printers en scanners", "Voorkeuren en problemen oplossen", page,
        [this] { pushSubpage("Printers en scanners", createPrintersSubpage()); }));
    vl->addWidget(makeNavRow("camera", "Camera's", "Verbonden camera's en privacy", page,
        [this] { pushSubpage("Camera's", createCamerasSubpage()); }));
    vl->addWidget(makeNavRow("mouse", "Muis", "Knoppen, muisaanwijzersnelheid, linkshandige modus", page,
        [this] { pushSubpage("Muis", createMouseSubpage()); }));
    vl->addWidget(makeNavRow("keyboard", "Toetsenbord", "Toetsenbordindelingen en typsnelheid", page,
        [this] { pushSubpage("Typen", createTypingSubpage()); }));
    vl->addWidget(makeNavRow("usb", "USB", "Verbonden USB-apparaten weergeven", page,
        [this] { pushSubpage("USB", createUsbSubpage()); }));
    vl->addWidget(makeNavRow("usb", "Docks en firmware", "Thunderbolt, externe grafische kaart en updates voor hardware", page,
        [this] { pushSubpage("Docks en firmware", DeviceSettings::connectedPage()); }));
    vl->addWidget(makeNavRow("mouse", "Pen en tekentablet", "Pendruk, penknoppen en het scherm waar het tablet bij hoort", page,
        [this] { pushSubpage("Pen en tekentablet", DeviceSettings::penPage()); }));
    vl->addWidget(makeNavRow("mouse", "Touchpad", "Tikken om te klikken, tweevinger-rechterklik, natuurlijk scrollen & muisdetectie", page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        sl->setSpacing(8);
        const auto tp = HardwarePro::loadTouchpadConfig();
        sl->addWidget(makeToggleRow("mouse", "Tikken om te klikken", "Enkele tik als linker muisklik", tp.tapToClick, m_dark, sub, [](bool on) {
            auto c = HardwarePro::loadTouchpadConfig(); c.tapToClick = on; HardwarePro::saveTouchpadConfig(c); HardwarePro::applyTouchpadConfig(c);
        }));
        sl->addWidget(makeToggleRow("mouse", "Tweevinger-rechterklik", "Klik met twee vingers op het touchpad voor het contextmenu (tikken regelt u met Tikken om te klikken)", tp.twoFingerRightClick, m_dark, sub, [](bool on) {
            auto c = HardwarePro::loadTouchpadConfig(); c.twoFingerRightClick = on; HardwarePro::saveTouchpadConfig(c); HardwarePro::applyTouchpadConfig(c);
        }));
        sl->addWidget(makeToggleRow("mouse", "Natuurlijk scrollen", "Scrollrichting zoals op een touchscreen", tp.naturalScroll, m_dark, sub, [](bool on) {
            auto c = HardwarePro::loadTouchpadConfig(); c.naturalScroll = on; HardwarePro::saveTouchpadConfig(c); HardwarePro::applyTouchpadConfig(c);
        }));
        sl->addWidget(makeToggleRow("keyboard", "Uitschakelen tijdens typen", "Voorkom onbedoelde klikken bij typen", tp.disableWhileTyping, m_dark, sub, [](bool on) {
            auto c = HardwarePro::loadTouchpadConfig(); c.disableWhileTyping = on; HardwarePro::saveTouchpadConfig(c); HardwarePro::applyTouchpadConfig(c);
        }));
        sl->addWidget(makeToggleRow("mouse", "Uitschakelen bij aangesloten externe muis", "Schakel touchpad automatisch uit zodra een USB/BT-muis actief is", tp.disableWhenMouseConnected, m_dark, sub, [](bool on) {
            auto c = HardwarePro::loadTouchpadConfig(); c.disableWhenMouseConnected = on; HardwarePro::saveTouchpadConfig(c); HardwarePro::applyTouchpadConfig(c);
        }));
        sl->addStretch();
        pushSubpage("Touchpad", sub);
    }));
    {
        auto *kbdCard = new QWidget(page);
        kbdCard->setObjectName("card");
        auto *kl = new QHBoxLayout(kbdCard);
        kl->setContentsMargins(16, 12, 16, 12);
        auto *kbdLbl = new QLabel(QString("<b>Toetsenbordverlichting</b> (%1%)").arg(HardwarePro::keyboardBacklightPercent()), kbdCard);
        auto *kbdSl = new QSlider(Qt::Horizontal, kbdCard);
        kbdSl->setRange(0, 100);
        kbdSl->setValue(HardwarePro::keyboardBacklightPercent());
        kbdSl->setFixedWidth(180);
        connect(kbdSl, &QSlider::valueChanged, kbdCard, [kbdLbl](int v) {
            kbdLbl->setText(QString("<b>Toetsenbordverlichting</b> (%1%)").arg(v));
            HardwarePro::setKeyboardBacklightPercent(v);
        });
        kl->addWidget(kbdLbl, 1);
        kl->addWidget(kbdSl);
        vl->addWidget(kbdCard);
    }
    vl->addStretch();
    return page;
}

// ============================================================================
// 3. Netwerk en internet (exact video 04:46–04:48)
// ============================================================================
QWidget *SettingsApp::createNetworkPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    // Windows 11 Network Header (matches video 04:46)
    auto *netHdr = new QWidget(page);
    netHdr->setObjectName("card");
    auto *nhl = new QHBoxLayout(netHdr);
    nhl->setContentsMargins(18, 16, 18, 16);
    nhl->setSpacing(16);
    auto *netIc = new QLabel(netHdr);
    netIc->setPixmap(WinIcons::network(36, QColor("#0067c0")).pixmap(36, 36));
    auto *netTxt = new QLabel("<b style='font-size:15px;'>Ethernet / Wi-Fi</b><br><span style='color:#71717a;font-size:12px;'>\u25CF Controleren\u2026</span>", netHdr);
    nhl->addWidget(netIc);
    nhl->addWidget(netTxt, 1);
    vl->addWidget(netHdr);
    vl->addSpacing(6);

    // NetworkManager is asked on a worker thread: the status appears when it has answered
    auto *connHost = new QWidget(page);
    auto *connBox = new QVBoxLayout(connHost);
    connBox->setContentsMargins(0, 0, 0, 0);
    connBox->setSpacing(8);
    vl->addWidget(connHost);
    runBackground<SysBackends::ConnectivityState>(connHost, [] { return SysBackends::queryNmConnectivity(); },
        [this, connHost, connBox, netTxt](const SysBackends::ConnectivityState &nmConn) {
        QString connStr = "Verbonden met internet";
        QString connColor = "#16a34a";
        if (nmConn == SysBackends::ConnectivityState::Portal) {
            connStr = "Captive Portal gedetecteerd — aanmelden vereist";
            connColor = "#d97706";
        } else if (nmConn == SysBackends::ConnectivityState::Limited) {
            connStr = "Beperkte verbinding (geen internettoegang)";
            connColor = "#d97706";
        } else if (nmConn == SysBackends::ConnectivityState::None) {
            connStr = "Niet verbonden";
            connColor = "#dc2626";
        } else if (nmConn == SysBackends::ConnectivityState::Unknown) {
            connStr = "Verbindingsstatus onbekend";
            connColor = "#71717a";
        }
        netTxt->setText(QString("<b style='font-size:15px;'>Ethernet / Wi-Fi</b><br><span style='color:%1;font-size:12px;'>\u25CF %2</span>")
                            .arg(connColor, connStr));
        connBox->addWidget(makeInfoCard("Verbindingsstatus", connStr, connHost));
        if (nmConn == SysBackends::ConnectivityState::Portal) {
            auto *portalBtn = new QPushButton("Captive Portal openen in browser", connHost);
            portalBtn->setObjectName("actionBtn");
            connect(portalBtn, &QPushButton::clicked, this, [] {
                QProcess::startDetached("xdg-open", {"http://nmcheck.gnome.org/"});
            });
            connBox->addWidget(portalBtn);
        }
    });
    QWidget *wifiRow = makeToggleRow("wifi", "Wi-Fi", "Verbinding maken met draadloze netwerken", true, m_dark, page, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "wifi", on ? "on" : "off"});
    });
    vl->addWidget(wifiRow);
    vl->addWidget(makeNavRow("wifi", "Wi-Fi, Datalimiet & Privé-DNS", "Netwerken zoeken, verborgen netwerken en privé-DNS", page,
        [this] { pushSubpage("Wi-Fi & DNS", Network::createWifiAdvancedSubpage(m_dark)); }));
    QWidget *airplaneRow = makeToggleRow("airplane", "Vliegtuigstand", "Alle draadloze communicatie stoppen", false, m_dark, page, [](bool on) {
        QProcess::startDetached("nmcli", {"radio", "all", on ? "off" : "on"});
    });
    vl->addWidget(airplaneRow);
    // Wi-Fi and airplane mode change each other: a click on one outdates the reading of both
    for (QWidget *row : {wifiRow, airplaneRow}) {
        if (auto *sw = row->findChild<QAbstractButton *>()) {
            connect(sw, &QAbstractButton::toggled, page, [wifiRow, airplaneRow] {
                wifiRow->setProperty("userToggled", true);
                airplaneRow->setProperty("userToggled", true);
            });
        }
    }
    runQuickCmdAsync("env", {"LC_ALL=C", "nmcli", "-t", "-f", "WIFI,WWAN", "radio"}, page,
                     [wifiRow, airplaneRow](const QString &radios) {
        if (radios.isEmpty())
            return;
        showToggleState(wifiRow, radios.startsWith("enabled"));
        showToggleState(airplaneRow, radios.startsWith("disabled:disabled"));
    });
    vl->addWidget(makeNavRow("globe", "Ethernet", "IP-adres, interface en verbindingsdetails", page,
        [this] { pushSubpage("Ethernet", createEthernetSubpage()); }));
    vl->addWidget(makeNavRow("globe", "IP-adres en DNS", "Vast IP-adres, DNS-servers, datalimiet en netwerk opnieuw instellen", page,
        [this] { pushSubpage("IP-adres en DNS", SettingsExtra::connectionsPage()); }));
    vl->addWidget(makeNavRow("wifi", "Bedrijfs- en schoolnetwerk", "Wi-Fi met gebruikersnaam en wachtwoord, zoals eduroam", page,
        [this] { pushSubpage("Bedrijfs- en schoolnetwerk", SettingsExtra::enterpriseWifiPage()); }));
    vl->addWidget(makeNavRow("lock", "VPN", "WireGuard, OpenVPN, IKEv2, L2TP en SSTP", page,
        [this] { pushSubpage("VPN", Network::createVpnSubpage(m_dark)); }));
    vl->addWidget(makeNavRow("hotspot", "Mobiele hotspot & QR-code", "Deel je internetverbinding met scanbare Wi-Fi QR-code", page,
        [this] { pushSubpage("Mobiele hotspot", Network::createHotspotSubpage(m_dark)); }));
    vl->addWidget(makeNavRow("monitor", "Extern bureaublad", "Verbind met Windows-pc's of deel je Arento-scherm", page,
        [this] { pushSubpage("Extern Bureaublad", Network::createRemoteDesktopSubpage(m_dark)); }));
    vl->addWidget(makeNavRow("proxy", "Proxy", "Proxyserver voor Wi-Fi- en Ethernet-verbindingen", page,
        [this] { pushSubpage("Proxy", createProxySubpage()); }));
    vl->addWidget(AccessSettings::mobileCard(page));
    vl->addWidget(AccessSettings::trustCards(page));
    vl->addStretch();
    return page;
}

// ============================================================================
// 4. Persoonlijke instellingen (exact video 03:04–03:36 & 04:49–04:51)
// ============================================================================
QWidget *SettingsApp::createPersonalizationPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    // Windows 11 Personalization Wallpaper Preview + 3x2 Theme Grid (matches video 04:49)
    auto *heroRow = new QHBoxLayout();
    heroRow->setSpacing(18);
    auto *preview = new QLabel(page);
    preview->setFixedSize(220, 128);
    preview->setStyleSheet("background: #0b5cad; border: 4px solid #1a1a1a; border-radius: 10px;");
    if (QFile::exists("/usr/local/share/arento/wallpaper.jpg"))
        preview->setPixmap(QPixmap("/usr/local/share/arento/wallpaper.jpg").scaled(212, 120, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));

    auto *rightHero = new QVBoxLayout();
    rightHero->setSpacing(6);
    rightHero->addWidget(new QLabel("Selecteer een thema dat u wilt toepassen", page));
    auto *tGrid = new QGridLayout();
    tGrid->setSpacing(6);
    const QList<QPair<QString, QString>> pThemes = {
        {"Arento Licht", "#0b5cad"}, {"Arento Donker", "#101828"}, {"Bosgroen", "#14453d"},
        {"Dieppaars",    "#3b1d5e"}, {"Antraciet",     "#24292f"}, {"Bordeaux", "#5c1a24"}
    };
    for (int i = 0; i < pThemes.size(); ++i) {
        const bool isDarkTheme = (i == 1 || i == 4);
        auto *tb = new ThemeTile(pThemes[i].first, QColor(pThemes[i].second), isDarkTheme, page);
        const QString hex = pThemes[i].second;
        connect(tb, &QAbstractButton::clicked, this, [this, hex, isDarkTheme] {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/color", hex);
            cfg.remove("desktop/wallpaper");
            cfg.setValue("theme/dark", isDarkTheme);
            emit backgroundColorChanged(hex);
            setDarkTheme(isDarkTheme);
            emit themeChanged(isDarkTheme);
        });
        connect(tb, &QAbstractButton::clicked, page, [page] { refreshThemeTiles(page); });
        tGrid->addWidget(tb, i / 3, i % 3);
    }
    rightHero->addLayout(tGrid);
    refreshThemeTiles(page);
    heroRow->addWidget(preview);
    heroRow->addLayout(rightHero, 1);
    vl->addLayout(heroRow);
    vl->addSpacing(10);

    vl->addWidget(makeNavRow("image", "Achtergrond", "Achtergrondafbeelding, kleur, Bloom-wallpaper", page,
        [this] { pushSubpage("Achtergrond", createBackgroundSubpage()); }));
    vl->addWidget(makeNavRow("palette", "Themapakketten",
        "Wissel met 1 klik van achtergrond, accentkleur en lichte of donkere modus",
        page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        sl->setSpacing(8);
        sl->addWidget(makeSectionLabel("1-klik Themapakketten", sub));
        for (const auto &tp : UxOobe::builtinThemePacks()) {
            auto *card = new QWidget(sub);
            card->setObjectName("card");
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(14, 10, 14, 10);
            cl->addWidget(new QLabel(QString("<b>%1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
                .arg(tp.name, tp.darkMode ? QStringLiteral("Donkere modus") : QStringLiteral("Lichte modus")), card), 1);
            auto *btn = new QPushButton("Toepassen", card);
            btn->setObjectName("actionBtn");
            connect(btn, &QPushButton::clicked, this, [this, tp] {
                UxOobe::applyThemePack(tp);
                if (tp.backgroundHex.isEmpty())
                    emit wallpaperChanged("/usr/local/share/arento/wallpaper.jpg");
                else
                    emit backgroundColorChanged(tp.backgroundHex);
                ArentoTheme::applyAppTheme(qApp, tp.darkMode);
                setDarkTheme(tp.darkMode);
                emit themeChanged(tp.darkMode);
            });
            cl->addWidget(btn);
            sl->addWidget(card);
        }
        sl->addStretch();
        pushSubpage("Themapakketten", sub);
    }));
    vl->addWidget(makeNavRow("palette", "Kleuren", "Licht of Donker modus voor het hele systeem", page,
        [this] { pushSubpage("Kleuren", createColorsSubpage()); }));
    vl->addWidget(makeNavRow("display", "Bureaubladpictogrammen", "Kies welke pictogrammen op het bureaublad staan", page,
        [this] { pushSubpage("Pictogrammen", SettingsExtra::desktopIconsPage()); }));
    vl->addWidget(makeNavRow("lock", "Vergrendelingsscherm", "Afbeeldingen op vergrendelingsscherm, klok en status (Win+L)", page,
        [this] { pushSubpage("Vergrendelingsscherm", createLockScreenSubpage()); }));
    vl->addWidget(makeNavRow("start", "Start", "Recente apps en items, mappen", page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        QSettings cfg("Arento", "ArentoOS");
        static const QStringList sizes{"auto", "small", "large"};
        static const QStringList sizeNames{"Automatisch", "Klein", "Groot"};
        sl->addWidget(makeComboRow("start", "Grootte van Start", "", sizeNames, qMax(0, int(sizes.indexOf(cfg.value("startmenu/size").toString()))),
                                   m_dark, sub, [](const QString &name) {
            QSettings("Arento", "ArentoOS").setValue("startmenu/size", sizes.value(int(sizeNames.indexOf(name)), "auto"));
        }));
        sl->addWidget(makeToggleRow("apps", "Meest gebruikte apps weergeven", "Bovenaan in Alle apps", cfg.value("startmenu/showMostUsed", true).toBool(), m_dark, sub, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("startmenu/showMostUsed", on);
        }));
        sl->addWidget(makeToggleRow("apps", "Recent geopende items weergeven in Start", "", cfg.value("startmenu/showRecent", true).toBool(), m_dark, sub, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("startmenu/showRecent", on);
        }));
        sl->addWidget(makeToggleRow("phone", "Mobiel apparaat-paneel weergeven naast Start", "Toont een paneel met koppelingen naar KDE Connect en LocalSend",
            cfg.value("startmenu/showPhoneLink", false).toBool(), m_dark, sub, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("startmenu/showPhoneLink", on);
        }));
        sl->addWidget(makeToggleRow("user", "Accountnaam weergeven in Start", "", cfg.value("startmenu/showAccountName", true).toBool(), m_dark, sub, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("startmenu/showAccountName", on);
        }));
        sl->addWidget(makeSectionLabel("Mappen naast de aan/uit-knop", sub));
        sl->addWidget(ShellExtras::startFolderCards(sub));
        sl->addStretch();
        pushSubpage("Start", sub);
    }));
    vl->addWidget(makeNavRow("taskbar", "Taakbalk", "Taakbalkgedrag, uitlijning (Gecentreerd / Links), systeemvak", page,
        [this] { pushSubpage("Taakbalk", createTaskbarSubpage()); }));
    vl->addWidget(makeNavRow("font", "Lettertypen", "Geïnstalleerde systeemlettertypen bekijken", page,
        [this] { pushSubpage("Lettertypen", createFontsSubpage()); }));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createBackgroundSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(12);

    struct Swatch { const char *name; const char *hex; };
    const Swatch swatches[] = {
        {"Arento Blauw", "#0b5cad"}, {"Nachtblauw", "#101828"}, {"Bosgroen", "#14453d"},
        {"Dieppaars",    "#3b1d5e"}, {"Antraciet",  "#24292f"}, {"Bordeaux", "#5c1a24"},
    };
    auto *grid = new QGridLayout;
    grid->setSpacing(10);
    int idx = 0;
    for (const auto &s : swatches) {
        auto *btn = new QPushButton(s.name, page);
        btn->setFixedHeight(54);
        btn->setStyleSheet(QString(
            "QPushButton { background-color: %1; color: white; border: 2px solid #d4d4d8; border-radius: 8px; font-size: 13px; font-weight: bold; }"
            "QPushButton:hover { border: 2px solid #0067c0; }").arg(s.hex));
        const QString hex = s.hex;
        connect(btn, &QPushButton::clicked, this, [this, hex] {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/color", hex);
            cfg.remove("desktop/wallpaper");
            emit backgroundColorChanged(hex);
        });
        grid->addWidget(btn, idx / 3, idx % 3);
        ++idx;
    }
    vl->addLayout(grid);

    auto *row = new QHBoxLayout;
    auto *resetBloom = new QPushButton("Standaard Bloom-wallpaper", page);
    resetBloom->setObjectName("secondaryBtn");
    connect(resetBloom, &QPushButton::clicked, this, [this] {
        const QString def = "/usr/local/share/arento/wallpaper.jpg";
        QSettings cfg("Arento", "ArentoOS");
        cfg.remove("desktop/color");
        cfg.setValue("desktop/wallpaper", def);
        emit wallpaperChanged(def);
    });
    auto *chooseWp = new QPushButton("Eigen afbeelding kiezen...", page);
    chooseWp->setObjectName("actionBtn");
    connect(chooseWp, &QPushButton::clicked, this, [this] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString path = QFileDialog::getOpenFileName(this, "Kies een afbeelding", dir, "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (!path.isEmpty()) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaper", path);
            emit wallpaperChanged(path);
        }
    });
    auto *spotBtn = new QPushButton("Arento Spotlight (Dagelijkse HD-foto)", page);
    spotBtn->setObjectName("secondaryBtn");
    connect(spotBtn, &QPushButton::clicked, this, [this, spotBtn] {
        spotBtn->setEnabled(false);
        spotBtn->setText("Spotlight-foto ophalen...");
        const QString outImg = QDir::homePath() + "/.cache/arento/spotlight-today.jpg";
        QDir().mkpath(QFileInfo(outImg).absolutePath());
        QPointer<SettingsApp> self(this);
        QPointer<QPushButton> safeBtn(spotBtn);
        AsyncProc::run("curl", {"-fsSL", "--max-time", "15", "-o", outImg, "https://picsum.photos/1920/1080"}, this,
                       [self, safeBtn, outImg](int code, const QString &, const QString &) {
            if (safeBtn) {
                safeBtn->setEnabled(true);
                safeBtn->setText("Arento Spotlight (Dagelijkse HD-foto)");
            }
            if (self && code == 0 && QFileInfo(outImg).size() > 4096) {
                QSettings("Arento", "ArentoOS").setValue("desktop/wallpaper", outImg);
                emit self->wallpaperChanged(outImg);
            }
        });
    });
    row->addWidget(resetBloom);
    row->addWidget(chooseWp);
    row->addWidget(spotBtn);
    row->addStretch();
    vl->addLayout(row);
    static const QStringList fits{"fill", "fit", "stretch", "tile", "center", "span"};
    static const QStringList fitNames{"Vullen", "Passend", "Uitrekken", "Naast elkaar", "Centreren", "Over alle schermen"};
    vl->addWidget(makeComboRow("", "Een passende grootte kiezen voor je bureaubladafbeelding", "", fitNames,
        qMax(0, int(fits.indexOf(QSettings("Arento", "ArentoOS").value("desktop/wallpaperFit").toString()))), m_dark, page, [this](const QString &name) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaperFit", fits.value(int(fitNames.indexOf(name)), "fill"));
            cfg.sync();
            emit wallpaperChanged(cfg.value("desktop/wallpaper", "/usr/local/share/arento/wallpaper.jpg").toString());
        }));
    if (auto *perScreen = SettingsExtra::screenWallpaperCard(page))
        vl->addWidget(perScreen);
    vl->addWidget(SettingsExtra::slideshowCard(page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createColorsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    vl->addWidget(makeComboRow("palette", "Kies uw modus", "Pas de kleuren aan die worden weergegeven in Arento OS en uw apps",
        {"Licht", "Donker"}, m_dark ? 1 : 0, m_dark, page, [this](const QString &val) {
            const bool dark = (val == "Donker");
            QSettings("Arento", "ArentoOS").setValue("theme/dark", dark);
            setDarkTheme(dark);
            emit themeChanged(dark);
        }));
    vl->addWidget(SettingsExtra::themeScheduleCard(page));
    vl->addWidget(makeToggleRow("hdr", "Transparantie-effecten", "Vensters en oppervlakken worden doorschijnend weergegeven",
        QSettings("Arento", "ArentoOS").value("theme/transparency", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("theme/transparency", on);
            if (on) QProcess::startDetached("picom", picomArgs());
            else QProcess::startDetached("pkill", {"-x", "picom"});
        }));
    vl->addWidget(makeComboRow("hdr", "Doorzichtigheid van vensters", "Vensters laten iets van het bureaublad doorschijnen zolang je ze gebruikt",
        {"Mica (Standaard)", "Mica Alt (Diepere tint)", "Vlak (Geen Mica)"},
        QSettings("Arento", "ArentoOS").value("theme/micaMode", 0).toInt(), m_dark, page, [this](const QString &val) {
            int mode = 0;
            if (val.startsWith("Mica Alt")) mode = 1;
            else if (val.startsWith("Vlak")) mode = 2;
            QSettings("Arento", "ArentoOS").setValue("theme/micaMode", mode);
            emit micaMaterialChanged(mode);
        }));

    // Dynamic Accent Color Swatches (Design System theme.h)
    auto *accCard = new QWidget(page);
    accCard->setObjectName("card");
    auto *acl = new QHBoxLayout(accCard);
    acl->setContentsMargins(16, 12, 16, 12);
    acl->addWidget(new QLabel("<b>Accentkleur</b><br><span style='color:#71717a;font-size:11px;'>Live toegepast op alle vensters & dialogen</span>", accCard), 1);
    const QList<QPair<QString, QString>> accents = {
        {"Blauw", "#0067c0"}, {"Paars", "#7c3aed"}, {"Groen", "#16a34a"},
        {"Oranje", "#ea580c"}, {"Rood", "#dc2626"}, {"Roze", "#db2777"}
    };
    for (const auto &ac : accents) {
        auto *sw = new QPushButton(accCard);
        sw->setFixedSize(26, 26);
        sw->setToolTip(ac.first);
        sw->setStyleSheet(QString("QPushButton { background: %1; border: 2px solid white; border-radius: 13px; }").arg(ac.second));
        connect(sw, &QPushButton::clicked, this, [this, hex = ac.second] {
            QSettings s("Arento", "ArentoOS");
            s.setValue("ui/accent", hex);
            s.setValue("theme/accent", hex);
            ArentoTheme::applyAppTheme(qApp, m_dark);
            FluentChrome::setDarkTheme(m_dark); // the buttons take the new colour
            if (s.value("ui/accentBorders", false).toBool())
                AppConnect::applyWindowTheme(m_dark);
        });
        acl->addWidget(sw);
    }
    auto *ownAccent = new QPushButton("Aangepast", accCard);
    ownAccent->setObjectName("secondaryBtn");
    connect(ownAccent, &QPushButton::clicked, this, [this] {
        QSettings s("Arento", "ArentoOS");
        const QColor c = QColorDialog::getColor(QColor(s.value("ui/accent", "#0067c0").toString()), this, "Accentkleur");
        if (!c.isValid())
            return;
        s.setValue("ui/accent", c.name());
        s.setValue("theme/accent", c.name());
        ArentoTheme::applyAppTheme(qApp, m_dark);
        FluentChrome::setDarkTheme(m_dark);
        if (s.value("ui/accentBorders", false).toBool())
            AppConnect::applyWindowTheme(m_dark);
    });
    acl->addWidget(ownAccent);
    vl->addWidget(accCard);
    vl->addWidget(AppConnect::windowBorderCard(page, m_dark));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createTaskbarSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeSectionLabel("Taakbalkitems", page));
    QSettings tbCfg("Arento", "ArentoOS");
    auto emitTbItems = [this]() {
        QSettings c("Arento", "ArentoOS");
        emit taskbarItemsChanged(c.value("taskbar/showSearch", true).toBool(),
                                 c.value("taskbar/showTaskView", true).toBool(),
                                 c.value("taskbar/showWidgets", true).toBool());
    };
    vl->addWidget(makeToggleRow("scale", "Zoeken", "Zoekvak op de taakbalk weergeven",
        tbCfg.value("taskbar/showSearch", true).toBool(), m_dark, page, [emitTbItems](bool on) {
            QSettings("Arento", "ArentoOS").setValue("taskbar/showSearch", on);
            emitTbItems();
        }));
    vl->addWidget(makeComboRow("taskbar", "Taakbalkknoppen combineren", "Kies of app-knoppen altijd gegroepeerd worden weergegeven",
        {"Altijd (alleen iconen)", "Nooit (met labels)", "Als de taakbalk vol is"},
        tbCfg.value("taskbar/combineMode", 0).toInt(), m_dark, page, [this](const QString &v) {
            const int mode = v.startsWith("Nooit") ? 1 : v.startsWith("Als") ? 2 : 0;
            QSettings("Arento", "ArentoOS").setValue("taskbar/combineMode", mode);
            emit taskbarCombineModeChanged(mode);
        }));
    vl->addWidget(makeToggleRow("apps", "Taak beëindigen", "Toont in het menu van een app op de taakbalk een knop om de app geforceerd te stoppen",
        tbCfg.value("taskbar/endTask", false).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("taskbar/endTask", on);
        }));
    vl->addWidget(makeToggleRow("multitask", "Taakweergave", "Knop voor virtuele bureaubladen weergeven",
        tbCfg.value("taskbar/showTaskView", true).toBool(), m_dark, page, [emitTbItems](bool on) {
            QSettings("Arento", "ArentoOS").setValue("taskbar/showTaskView", on);
            emitTbItems();
        }));
    vl->addWidget(makeToggleRow("hdr", "Widgets", "Weer- en widgetsknop op de taakbalk weergeven",
        tbCfg.value("taskbar/showWidgets", true).toBool(), m_dark, page, [emitTbItems](bool on) {
            QSettings("Arento", "ArentoOS").setValue("taskbar/showWidgets", on);
            emitTbItems();
        }));

    auto *trayExp = new WinExpanderCard("apps", "Andere systeemvakpictogrammen", "Kies welke systeemvakpictogrammen op de taakbalk worden weergegeven", m_dark, false, page);
    trayExp->addChild(makeToggleRow("", "Netwerk & Wi-Fi", "", tbCfg.value("tray/showNetwork", true).toBool(), m_dark, trayExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("tray/showNetwork", on);
        applyTrayIconVisibility("trayNetIcon", on);
    }));
    trayExp->addChild(makeToggleRow("", "Volume & Geluid", "", tbCfg.value("tray/showVolume", true).toBool(), m_dark, trayExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("tray/showVolume", on);
        applyTrayIconVisibility("trayVolIcon", on);
    }));
    vl->addWidget(trayExp);

    const bool isCentered = QSettings("Arento", "ArentoOS").value("taskbar/centered", true).toBool();
    auto *behExp = new WinExpanderCard("taskbar", "Gedrag van taakbalk", "Taakbalkuitlijning en badges, automatisch verbergen en meerdere beeldschermen", m_dark, true, page);
    behExp->addChild(makeComboRow("", "Uitlijning van taakbalkpictogrammen", "Kies Centreren (standaard Arento) of Links",
        {"Centreren", "Links"}, isCentered ? 0 : 1, m_dark, behExp, [this](const QString &val) {
            const bool centered = (val == "Centreren");
            QSettings("Arento", "ArentoOS").setValue("taskbar/centered", centered);
            emit taskbarAlignmentChanged(centered);
        }));
    behExp->addChild(makeToggleRow("", "Badges weergeven in taakbalk-apps", "", tbCfg.value("taskbar/showBadges", true).toBool(), m_dark, behExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("taskbar/showBadges", on);
        applyTaskbarBehaviour();
    }));
    behExp->addChild(makeToggleRow("", "Selecteer de uiterste hoek van de taakbalk om het bureaublad weer te geven", "",
        tbCfg.value("taskbar/showDesktopCorner", true).toBool(), m_dark, behExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("taskbar/showDesktopCorner", on);
        applyTaskbarBehaviour();
    }));
    // The clock reads its two settings again every second
    behExp->addChild(makeComboRow("", "Klok op de taakbalk", "", {"Tijd en datum", "Alleen tijd"},
        tbCfg.value("taskbar/clockDate", true).toBool() ? 0 : 1, m_dark, behExp, [](const QString &val) {
        QSettings("Arento", "ArentoOS").setValue("taskbar/clockDate", val != "Alleen tijd");
    }));
    behExp->addChild(makeToggleRow("", "Klok op alle beeldschermen weergeven", "",
        tbCfg.value("taskbar/clockOnAllMonitors", true).toBool(), m_dark, behExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("taskbar/clockOnAllMonitors", on);
    }));
    behExp->addChild(makeToggleRow("", "Accupercentage weergeven", "",
        tbCfg.value("taskbar/batteryPercent", false).toBool(), m_dark, behExp, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("taskbar/batteryPercent", on);
        applyTaskbarBehaviour();
    }));
    const bool showAllMon = tbCfg.value("taskbar/showOnAllMonitors", true).toBool();
    const int monFilter = tbCfg.value("taskbar/monitorWindowFilter", 0).toInt();
    behExp->addChild(makeToggleRow("", "Mijn taakbalk op alle beeldschermen weergeven",
        "Toont een eigen taakbalk op elk aangesloten beeldscherm",
        showAllMon, m_dark, behExp, [this](bool on) {
            QSettings c("Arento", "ArentoOS");
            c.setValue("taskbar/showOnAllMonitors", on);
            emit taskbarMultiMonitorChanged(on, c.value("taskbar/monitorWindowFilter", 0).toInt() == 1);
        }));
    behExp->addChild(makeComboRow("", "Bij meerdere beeldschermen taakbalk-apps weergeven op",
        "Kies of elke taakbalk alle vensters toont of alleen vensters op dat scherm",
        {"Alle schermen", "Alleen vensters op dat scherm"}, monFilter, m_dark, behExp, [this](const QString &val) {
            const bool onlyThis = val.startsWith("Alleen");
            QSettings c("Arento", "ArentoOS");
            c.setValue("taskbar/monitorWindowFilter", onlyThis ? 1 : 0);
            emit taskbarMultiMonitorChanged(c.value("taskbar/showOnAllMonitors", true).toBool(), onlyThis);
        }));
    vl->addWidget(behExp);
    vl->addStretch();
    return page;
}

// ============================================================================
// 5. Apps (exact video 00:09–01:48 & 04:52–04:54)
// ============================================================================
QWidget *SettingsApp::createAppsPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeNavRow("apps", "Geïnstalleerde apps", "Apps op uw pc weergeven en beheren", page,
        [this] { pushSubpage("Geïnstalleerde apps", createInstalledAppsSubpage()); }));
    vl->addWidget(makeNavRow("check", "Standaard-apps", "Standaardinstellingen op basis van bestandstype en koppelingstype", page,
        [this] { pushSubpage("Standaard-apps", createDefaultAppsSubpage()); }));
    vl->addWidget(makeToggleRow("image", "Foto's", "Afbeeldingen uit Verkenner openen in Foto's (uit: standaard systeemviewer)",
        QSettings("Arento", "ArentoOS").value("apps/photosOpensImages", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("apps/photosOpensImages", on);
        }));
    vl->addWidget(makeNavRow("globe", "Apps voor websites", "Koppelingen openen in apps in plaats van de browser", page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        const QString ffId = firefoxDesktopId();
        auto rowRef = std::make_shared<QPointer<QWidget>>();
        auto gen = std::make_shared<int>(0); // a later toggle makes an older query obsolete
        auto pending = std::make_shared<bool>(false); // switched on, but Firefox not set yet
        auto *ffRow = makeToggleRow("globe", "Firefox Browser", "Webkoppelingen openen in deze browser",
            false, m_dark, sub, [ffId, rowRef, gen, pending](bool on) {
                const int mine = ++*gen;
                if (on) {
                    *pending = true;
                    // qApp as context: the change must happen even if the page is left meanwhile
                    AsyncProc::run("xdg-settings", {"get", "default-web-browser"}, qApp,
                                   [ffId, gen, mine, pending](int code, const QString &prev, const QString &) {
                        if (*gen != mine)
                            return;
                        *pending = false;
                        if (code == 0 && !prev.isEmpty() && prev != ffId)
                            QSettings("Arento", "ArentoOS").setValue("apps/previousWebBrowser", prev);
                        QProcess::startDetached("xdg-settings", {"set", "default-web-browser", ffId});
                    }, 5000);
                    return;
                }
                if (*pending) {
                    // Switched off before Firefox was set: the default never changed, leave it off
                    *pending = false;
                    return;
                }
                const QString prev = QSettings("Arento", "ArentoOS").value("apps/previousWebBrowser").toString();
                if (!prev.isEmpty()) {
                    QProcess::startDetached("xdg-settings", {"set", "default-web-browser", prev});
                } else if (*rowRef) {
                    // Nothing to go back to: Firefox stays the default, so say so
                    setToggleSilently(*rowRef, true);
                    QMessageBox::information(rowRef->data(), "Standaardbrowser",
                        "Firefox blijft de standaardbrowser. Kies eerst een andere browser via Standaard-apps.");
                }
            });
        *rowRef = ffRow;
        if (ffId.isEmpty()) {
            disableToggleRow(ffRow, "Firefox is niet geïnstalleerd.");
        } else {
            if (auto *sw = ffRow->findChild<QAbstractButton *>())
                sw->setEnabled(false); // until the current default is known
            AsyncProc::run("xdg-settings", {"get", "default-web-browser"}, ffRow,
                           [ffRow, ffId](int code, const QString &current, const QString &) {
                setToggleSilently(ffRow, code == 0 && current == ffId);
                if (auto *sw = ffRow->findChild<QAbstractButton *>())
                    sw->setEnabled(true);
            }, 5000);
        }
        sl->addWidget(ffRow);
        sl->addWidget(disableToggleRow(makeToggleRow("apps", "Arento Store", "Pakketkoppelingen openen", false, m_dark, sub),
            "Nog niet beschikbaar: Arento Store kan zulke koppelingen nog niet openen."));
        sl->addStretch();
        pushSubpage("Apps voor websites", sub);
    }));
    {
        auto rowRef = std::make_shared<QPointer<QWidget>>();
        auto *hwRow = makeToggleRow("video", "Video automatisch optimaliseren", "De grafische kaart gebruiken om video af te spelen, als dat kan",
            mpvHwdecEnabled(), m_dark, page, [rowRef](bool on) {
                if (setMpvHwdec(on) || !*rowRef)
                    return;
                setToggleSilently(*rowRef, !on);
                QMessageBox::warning(rowRef->data(), "Video afspelen",
                    "De instelling kon niet worden opgeslagen.");
            });
        *rowRef = hwRow;
        vl->addWidget(hwRow);
    }
    vl->addWidget(SettingsExtra::webAppCard(page));
    vl->addWidget(SettingsExtra::appListCard(page));
    vl->addWidget(makeNavRow("power", "Opstarten", "Apps die automatisch worden gestart wanneer u zich aanmeldt", page,
        [this] { pushSubpage("Opstarten", createStartupAppsSubpage()); }));
    vl->addStretch();
    return page;
}

QHash<QString, InstalledAppFacts> parseInstalledAppFacts(const QString &out, const QList<DesktopAppEntry> &apps)
{
    QHash<QString, InstalledAppFacts> facts;
    const QStringList parts = (out + '\n').split("==\n"); // without Flatpak apps the output ends in a trimmed "=="
    if (parts.size() < 3)
        return facts;
    QHash<QString, qint64> sizes;
    for (const QString &line : parts.at(1).split('\n', Qt::SkipEmptyParts))
        sizes.insert(line.section('\t', 0, 0), line.section('\t', 1).toLongLong() * 1024);
    for (const QString &line : parts.at(0).split('\n', Qt::SkipEmptyParts)) { // "firefox-esr:amd64: /usr/share/..."
        const QString file = line.section(": ", 1), owner = line.section(": ", 0, 0).section(", ", 0, 0);
        QFileInfo list("/var/lib/dpkg/info/" + owner + ".list");
        facts.insert(file, {sizes.value(owner.section(':', 0, 0)), list.lastModified()});
    }
    for (const QString &line : parts.at(2).split('\n', Qt::SkipEmptyParts)) { // "org.gimp.GIMP\t1.2 GB"
        const QString id = line.section('\t', 0, 0);
        const QStringList size = line.section('\t', 1).replace(QChar(0xa0), ' ').replace(',', '.').split(' ', Qt::SkipEmptyParts);
        const qint64 unit = size.value(1) == "GB" ? 1000000000 : size.value(1) == "MB" ? 1000000 : size.value(1).toLower() == "kb" ? 1000 : 1;
        for (const DesktopAppEntry &app : apps) {
            const int at = app.desktopFile.indexOf("/exports/share/applications/" + id + '.');
            if (at > 0)
                facts.insert(app.desktopFile, {qint64(size.value(0).toDouble() * unit),
                                               QFileInfo(app.desktopFile.left(at) + "/app/" + id).lastModified()});
        }
    }
    return facts;
}

void SettingsApp::openAppPermissions()
{
    auto *sub = new QWidget;
    auto *sl = new QVBoxLayout(sub);
    sl->setContentsMargins(0, 4, 0, 0);
    sl->setSpacing(8);
    // flatpak list may be slow: the page opens at once and the apps are added when it has answered
    auto *hint = new QLabel("Apps zoeken...", sub);
    sl->addWidget(hint);
    sl->addStretch();
    pushSubpage("App-machtigingen", sub);
    runBackground<QList<SystemDepth::AppPermissionEntry>>(sub, [] { return SystemDepth::listInstalledPermissionApps(); },
        [sub, sl, hint](const QList<SystemDepth::AppPermissionEntry> &apps) {
        if (apps.isEmpty()) {
            hint->setText("Er zijn nog geen apps uit de Arento Store. Apps die je daar installeert, kun je hier toegang geven tot je camera, microfoon, locatie en bestanden.");
            return;
        }
        hint->deleteLater();
        for (const auto &app : apps) {
            auto *card = new QWidget(sub);
            card->setObjectName("card");
            auto *cl = new QVBoxLayout(card);
            cl->setContentsMargins(14, 10, 14, 10);
            cl->setSpacing(6);
            cl->addWidget(new QLabel(QString("<b>%1</b>  <span style='color:#71717a;font-size:11px;'>(%2)</span>")
                .arg(app.displayName.toHtmlEscaped(), app.appId.toHtmlEscaped()), card));
            auto *grid = new QGridLayout();
            grid->setSpacing(6);
            for (int p = 0; p <= static_cast<int>(SystemDepth::AppPermission::Network); ++p) {
                const auto perm = static_cast<SystemDepth::AppPermission>(p);
                auto *cb = new QCheckBox(SystemDepth::permissionLabel(perm), card);
                cb->setChecked(app.grants.value(perm, false));
                QObject::connect(cb, &QCheckBox::toggled, card, [id = app.appId, perm](bool on) {
                    SystemDepth::setAppPermission(id, perm, on);
                });
                grid->addWidget(cb, p / 4, p % 4);
            }
            cl->addLayout(grid);
            sl->insertWidget(sl->count() - 1, card); // before the stretch
        }
    });
}

QWidget *SettingsApp::createInstalledAppsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    auto *ctrlRow = new QHBoxLayout();
    auto *search = new QLineEdit(page);
    search->setObjectName("inlineSearch");
    search->setPlaceholderText("Apps zoeken...");
    auto *sortBox = new QComboBox(page);
    sortBox->addItems({"Naam (A tot Z)", "Naam (Z tot A)", "Laatst geïnstalleerd", "Grootste eerst"});
    ctrlRow->addWidget(search, 1);
    ctrlRow->addWidget(sortBox);
    vl->addLayout(ctrlRow);

    auto *listHost = new QWidget(page);
    auto *listLayout = new QVBoxLayout(listHost);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(6);
    vl->addWidget(listHost);

    // Size and date come from the package managers and follow a moment later
    auto facts = std::make_shared<QHash<QString, InstalledAppFacts>>();

    // Shared so that a finished uninstall can rebuild the list
    auto rebuildSlot = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weakRebuild = rebuildSlot;
    *rebuildSlot = [this, search, sortBox, listHost, listLayout, weakRebuild, facts]() {
        const std::function<void()> refresh = [weakRebuild, guard = QPointer<QWidget>(listHost)] {
            AppIndex::allApps(true); // drop the removed app from the cache
            if (auto fn = weakRebuild.lock(); fn && guard)
                (*fn)();
        };
        while (QLayoutItem *it = listLayout->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        // Every installed app (system, Flatpak and user entries), not just the first few
        QList<DesktopAppEntry> apps = AppIndex::allApps();
        std::sort(apps.begin(), apps.end(), [](const DesktopAppEntry &x, const DesktopAppEntry &y) {
            return x.name.localeAwareCompare(y.name) < 0;
        });
        if (sortBox->currentIndex() == 1)
            std::reverse(apps.begin(), apps.end());
        else if (sortBox->currentIndex() == 2)
            std::stable_sort(apps.begin(), apps.end(), [&](const DesktopAppEntry &x, const DesktopAppEntry &y) {
                return facts->value(x.desktopFile).installed > facts->value(y.desktopFile).installed;
            });
        else if (sortBox->currentIndex() == 3)
            std::stable_sort(apps.begin(), apps.end(), [&](const DesktopAppEntry &x, const DesktopAppEntry &y) {
                return facts->value(x.desktopFile).bytes > facts->value(y.desktopFile).bytes;
            });
        const QString q = search->text().trimmed().toLower();
        constexpr int kMaxRows = 300; // widgets are heavy: refine with the search box beyond this
        int shown = 0;
        int matching = 0;
        for (const DesktopAppEntry &app : apps) {
            if (!q.isEmpty() && !app.name.toLower().contains(q)) continue;
            ++matching;
            if (shown >= kMaxRows) continue;
            auto *card = new QWidget(listHost);
            card->setObjectName("card");
            auto *hl = new QHBoxLayout(card);
            hl->setContentsMargins(16, 10, 16, 10);
            QString id = QFileInfo(app.desktopFile).completeBaseName();
            const bool isFlatpak = app.desktopFile.contains("/flatpak/exports/");
            hl->setSpacing(12);
            const InstalledAppFacts fact = facts->value(app.desktopFile);
            auto *icon = new QLabel(card);
            icon->setFixedSize(32, 32);
            icon->setPixmap(AppIndex::iconForApp(app, 32).pixmap(32, 32));
            hl->addWidget(icon);
            auto *texts = new QVBoxLayout();
            texts->setSpacing(1);
            auto *name = new QLabel(app.name, card);
            name->setTextFormat(Qt::PlainText);
            texts->addWidget(name);
            if (fact.installed.isValid()) {
                auto *date = new QLabel(UiTranslate::locale().toString(fact.installed.date(), QLocale::ShortFormat), card);
                date->setObjectName("cardSub");
                texts->addWidget(date);
            }
            hl->addLayout(texts, 1);
            if (fact.bytes > 0) {
                auto *size = new QLabel(UiTranslate::locale().formattedDataSize(fact.bytes, 1, QLocale::DataSizeTraditionalFormat), card);
                size->setObjectName("cardSub");
                hl->addWidget(size);
            }
            auto *more = new QPushButton(QString(QChar(0x2026)), card);
            more->setObjectName("secondaryBtn");
            more->setFixedWidth(40);
            more->setAccessibleName(UiTranslate::text("Meer opties") + ": " + app.name);
            hl->addWidget(more);
            auto *menu = new QMenu(more);
            connect(menu->addAction("Openen"), &QAction::triggered, this, [app] { AppIndex::launchApp(app); });
            auto *rm = menu->addAction("Verwijderen");
            connect(more, &QPushButton::clicked, menu, [more, menu] { menu->popup(more->mapToGlobal(QPoint(0, more->height() + 2))); });
            const QString desktopFile = app.desktopFile;
            const QString appName = app.name;
            connect(rm, &QAction::triggered, this, [this, id, desktopFile, appName, isFlatpak, refresh] {
                if (QMessageBox::question(this, "App verwijderen",
                        QString("Wilt u %1 verwijderen?").arg(appName)) != QMessageBox::Yes)
                    return;
                if (isFlatpak) {
                    // One Flatpak can export several desktop files: uninstall needs the application id
                    QString appId = id;
                    QFile df(desktopFile);
                    if (df.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        for (const QString &ln : QString::fromUtf8(df.readAll()).split('\n'))
                            if (ln.startsWith(QLatin1String("X-Flatpak=")))
                                appId = ln.mid(10).trimmed();
                    }
                    // Name the installation: the same app may be installed per user and system-wide
                    const QString scope = desktopFile.startsWith(QDir::homePath() + "/") ? "--user" : "--system";
                    AsyncProc::run("flatpak", {"uninstall", "-y", scope, appId}, this, [this, appName, refresh](int code, const QString &, const QString &err) {
                        if (code == 0) refresh();
                        QMessageBox::information(this, "App verwijderen", code == 0
                            ? appName + " is verwijderd." : "Verwijderen mislukt: " + err.left(200));
                    }, 300000);
                    return;
                }
                // Distribution packages: find the owning package, then remove it with administrator rights
                AsyncProc::run("dpkg", {"-S", desktopFile}, this, [this, appName, refresh](int code, const QString &out, const QString &) {
                    const QString pkg = out.section(':', 0, 0).trimmed();
                    if (code != 0 || pkg.isEmpty() || pkg.contains(' ') || pkg.contains(',')) {
                        QMessageBox::warning(this, "App verwijderen",
                            appName + " is niet via een pakket geïnstalleerd en kan hier niet worden verwijderd.");
                        return;
                    }
                    AsyncProc::run("pkexec", {"apt-get", "remove", "-y", pkg}, this, [this, appName, refresh](int c, const QString &, const QString &err) {
                        if (c == 0) refresh();
                        QMessageBox::information(this, "App verwijderen", c == 0
                            ? appName + " is verwijderd." : "Verwijderen mislukt: " + err.left(200));
                    }, 600000);
                }, 10000);
            });
            listLayout->addWidget(card);
            ++shown;
        }
        if (matching > shown)
            listLayout->addWidget(new QLabel(QString("%1 van %2 apps getoond. Gebruik het zoekveld om verder te zoeken.").arg(shown).arg(matching), listHost));
    };
    connect(search, &QLineEdit::textChanged, page, [rebuildSlot] { (*rebuildSlot)(); });
    connect(sortBox, &QComboBox::currentIndexChanged, page, [rebuildSlot] { (*rebuildSlot)(); });
    (*rebuildSlot)();
    QStringList query{"-c", "dpkg-query -S -- \"$@\" 2>/dev/null; echo ==; dpkg-query -W -f='${Package}\\t${Installed-Size}\\n' 2>/dev/null; "
                            "echo ==; flatpak list --app --columns=application,size 2>/dev/null", "sh"};
    for (const DesktopAppEntry &app : AppIndex::allApps())
        query << app.desktopFile;
    AsyncProc::run("sh", query, page, [facts, rebuildSlot](int, const QString &out, const QString &) {
        *facts = parseInstalledAppFacts(out, AppIndex::allApps());
        (*rebuildSlot)();
    }, 15000);
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createDefaultAppsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    auto *search = new QLineEdit(page);
    search->setPlaceholderText("Zoek een bestandstype of koppeling, zoals .pdf of https:");
    vl->addWidget(search);

    auto *listBox = new QWidget(page);
    auto *ll = new QVBoxLayout(listBox);
    ll->setContentsMargins(0, 0, 0, 0);
    ll->setSpacing(6);
    vl->addWidget(listBox);

    auto rebuild = [this, search, listBox, ll]() {
        while (QLayoutItem *it = ll->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        const auto rows = SettingsPro::searchDefaultAppMappings(search->text());
        const QList<DesktopAppEntry> installed = AppIndex::allApps();
        for (auto m : rows) {
            m.desktopId = SettingsPro::installedAppFor(m, installed);
            QString appName = SettingsPro::builtinDesktopName(m.desktopId);
            if (appName.isEmpty())
                appName = "Geen app geïnstalleerd";
            for (const DesktopAppEntry &app : installed)
                if (!m.desktopId.isEmpty() && QFileInfo(app.desktopFile).fileName() == m.desktopId)
                    appName = app.name;
            // Links for one particular app stay out of the list until there is an app for them
            if (m.desktopId.isEmpty() && search->text().trimmed().isEmpty() && (m.key == "steam:" || m.key == "magnet:"))
                continue;
            auto *card = new QWidget(listBox);
            card->setObjectName("card");
            auto *rl = new QHBoxLayout(card);
            rl->setContentsMargins(14, 10, 14, 10);
            rl->addWidget(new QLabel(QString("<b>%1</b> — %2<br><span style='color:#71717a;font-size:11px;'>%3</span>")
                .arg(m.key.toHtmlEscaped(), m.description.toHtmlEscaped(), appName.toHtmlEscaped()), card), 1);
            auto *chgBtn = new QPushButton("Wijzigen...", card);
            chgBtn->setObjectName("secondaryBtn");
            connect(chgBtn, &QPushButton::clicked, this, [this, key = m.key, cur = m.desktopId, search] {
                bool ok = false;
                // Apps that say they open this type; all apps when none does
                const QList<DesktopAppEntry> all = AppIndex::allApps();
                QList<DesktopAppEntry> apps = AppIndex::appsForMimeType(SettingsPro::mimeTypeForDefaultAppKey(key), all);
                if (apps.isEmpty())
                    apps = all;
                QStringList names;
                int current = 0;
                for (const DesktopAppEntry &app : std::as_const(apps)) {
                    const QString id = QFileInfo(app.desktopFile).fileName();
                    if (id == cur)
                        current = int(names.size());
                    names << QString("%1 (%2)").arg(app.name, id);
                }
                const QString choice = QInputDialog::getItem(this, "Standaard-app voor " + key, "Openen met:", names, current, false, &ok);
                const int index = int(names.indexOf(choice));
                if (ok && index >= 0) {
                    SettingsPro::setDefaultAppForKey(key, QFileInfo(apps.at(index).desktopFile).fileName());
                    emit search->textChanged(search->text());
                }
            });
            rl->addWidget(chgBtn);
            ll->addWidget(card);
        }
    };
    connect(search, &QLineEdit::textChanged, page, [rebuild](const QString &) { rebuild(); });
    rebuild();
    vl->addStretch();
    return page;
}

// ============================================================================
// 6. Accounts (exact video 04:55–04:58 + real PIN for Win+L LockScreen!)
// ============================================================================
QWidget *SettingsApp::createAccountsPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeAccountHeader(page, 80));
    vl->addWidget(makeNavRow("user", "Uw info", "Accountfoto, accountdetails, thuismap en wachtwoord", page,
        [this] { pushSubpage("Uw info", createUserInfoSubpage()); }));
    vl->addWidget(makeNavRow("key", "Aanmeldingsopties", "Pincode voor vergrendelingsscherm (Win + L)", page,
        [this] { pushSubpage("Aanmeldingsopties", createSignInOptionsSubpage()); }));
    vl->addWidget(makeNavRow("user", "Andere gebruikers", "Gebruikers, schermtijd voor kinderen, gastaccount en kioskmodus", page,
        [this] { pushSubpage("Andere gebruikers", createOtherUsersSubpage()); }));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createSignInOptionsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    auto *pinCard = new QWidget(page);
    pinCard->setObjectName("card");
    auto *pl = new QHBoxLayout(pinCard);
    pl->setContentsMargins(16, 12, 16, 12);
    {
        // Migrate a legacy plain-text PIN to a salted, iterated SHA-256 hash (security/pinHash)
        QSettings cfg("Arento", "ArentoOS");
        const QString legacyPin = cfg.value("security/pin").toString();
        if (!legacyPin.isEmpty()) {
            if (!Security::hasPinConfigured())
                Security::setPin(legacyPin);
            cfg.remove("security/pin");
        }
    }
    const bool hasPin = Security::hasPinConfigured();
    auto *stLbl = new QLabel(QString("<b>Pincode (Vergrendelingsscherm Win + L)</b><br><span style='color:#71717a;font-size:11px;'>%1</span>")
        .arg(hasPin ? "Pincode is ingesteld" : "Geen pincode ingesteld (direct ontgrendelen)"), pinCard);
    auto *setPinBtn = new QPushButton("Pincode instellen", pinCard);
    setPinBtn->setObjectName("actionBtn");
    auto *clrPinBtn = new QPushButton("Wissen", pinCard);
    clrPinBtn->setObjectName("secondaryBtn");
    auto verifyCurrentPin = [this](const QString &title) -> bool {
        if (!Security::hasPinConfigured()) return true;
        bool ok = false;
        const QString curPin = QInputDialog::getText(this, title,
            "Voer eerst je huidige pincode in ter bevestiging:", QLineEdit::Password, "", &ok);
        if (!ok) return false;
        if (!Security::verifyPin(curPin)) {
            QMessageBox::warning(this, title, "Onjuiste huidige pincode.");
            return false;
        }
        return true;
    };
    connect(setPinBtn, &QPushButton::clicked, this, [this, stLbl, verifyCurrentPin] {
        if (!verifyCurrentPin("Pincode wijzigen")) return;
        bool ok = false;
        const QString pin = QInputDialog::getText(this, "Pincode instellen",
            "Kies een pincode (min. 4 tekens) voor het Arento-vergrendelingsscherm (Win + L).\n"
            "Deze pincode geldt niet voor het aanmeldscherm of beheerdersbevoegdheden.\n"
            "Ze wordt alleen als gezouten hash opgeslagen, nooit als leesbare tekst.",
            QLineEdit::Password, "", &ok);
        if (ok && pin.size() < 4) {
            QMessageBox::warning(this, "Pincode instellen", "De pincode moet minstens 4 tekens lang zijn.");
            return;
        }
        if (ok && !pin.isEmpty()) {
            Security::setPin(pin);
            QSettings("Arento", "ArentoOS").remove("security/pin");
            stLbl->setText("<b>Pincode (Vergrendelingsscherm Win + L)</b><br><span style='color:#16a34a;font-size:11px;'>Pincode is ingesteld</span>");
        }
    });
    connect(clrPinBtn, &QPushButton::clicked, this, [stLbl, verifyCurrentPin] {
        if (!verifyCurrentPin("Pincode wissen")) return;
        Security::clearPin();
        QSettings("Arento", "ArentoOS").remove("security/pin");
        stLbl->setText("<b>Pincode (Vergrendelingsscherm Win + L)</b><br><span style='color:#71717a;font-size:11px;'>Geen pincode ingesteld</span>");
    });
    pl->addWidget(stLbl, 1);
    pl->addWidget(setPinBtn);
    pl->addWidget(clrPinBtn);
    vl->addWidget(pinCard);
    vl->addWidget(AccessSettings::signInPinCard(page));

    // Fingerprint Enrollment (fprintd)
    auto *fpCard = new QWidget(page);
    fpCard->setObjectName("card");
    auto *fpl = new QHBoxLayout(fpCard);
    fpl->setContentsMargins(16, 12, 16, 12);
    const bool hasFprint = !QStandardPaths::findExecutable("fprintd-enroll").isEmpty();
    auto *fpLbl = new QLabel(QString("<b>Vingerafdrukherkenning (Windows Hello)</b><br><span style='color:#71717a;font-size:11px;'>%1</span>")
        .arg(hasFprint ? "Aanmelden met de vingerafdruklezer van uw apparaat (vereist een compatibele lezer)"
                       : "Niet beschikbaar: installeer de vingerafdrukondersteuning (pakket fprintd) en open Instellingen opnieuw"), fpCard);
    auto *fpBtn = new QPushButton("Vingerafdruk registreren", fpCard);
    fpBtn->setObjectName("actionBtn");
    // Only the enrolment software is detected, not a reader: without it there is nothing to start
    fpBtn->setEnabled(hasFprint);
    connect(fpBtn, &QPushButton::clicked, this, [] {
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", "fprintd-enroll; read -p 'Klaar. Druk op Enter...'"});
    });
    fpl->addWidget(fpLbl, 1);
    fpl->addWidget(fpBtn);
    vl->addWidget(fpCard);

    // FIDO2 / WebAuthn / YubiKey (pam_u2f) Registratie-wizard
    auto *fidoCard = new QWidget(page);
    fidoCard->setObjectName("card");
    auto *fl = new QHBoxLayout(fidoCard);
    fl->setContentsMargins(16, 12, 16, 12);
    auto *fidoLbl = new QLabel(QString("<b>FIDO2 / WebAuthn / YubiKey (pam_u2f)</b><br>"
        "<span style='color:#71717a;font-size:11px;'>%1</span>")
        .arg(SystemDepth::isFido2KeyEnrolled() ? "Hardware-sleutel geregistreerd" : "Registreer een USB/NFC beveiligingssleutel"), fidoCard);
    auto *fidoBtn = new QPushButton("Registratie-wizard openen", fidoCard);
    fidoBtn->setObjectName("actionBtn");
    connect(fidoBtn, &QPushButton::clicked, this, [this] {
        SystemDepth::Fido2EnrollDialog dlg(m_dark, this);
        dlg.exec();
    });
    fl->addWidget(fidoLbl, 1);
    fl->addWidget(fidoBtn);
    vl->addWidget(fidoCard);

    vl->addStretch();
    return page;
}

// ============================================================================
// 7. Tijd en taal (exact video 03:38–03:42 & 04:59)
// ============================================================================
QWidget *SettingsApp::createTimeLanguagePage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    const QDateTime now = QDateTime::currentDateTime();
    auto *hdr = new QLabel(QString("<b style='font-size:28px;'>%1</b>  <span style='color:#71717a;font-size:13px;'>%2  •  %3</span>")
        .arg(now.toString("HH:mm"), UiTranslate::locale().toString(now, "dddd d MMMM yyyy"), QString::fromUtf8(QTimeZone::systemTimeZoneId())), page);
    vl->addWidget(hdr);

    vl->addWidget(makeNavRow("clock", "Datum en tijd", "Tijdzones, automatische klok, synchronisatie", page,
        [this] { pushSubpage("Datum en tijd", createDateTimeSubpage()); }));
    vl->addWidget(makeNavRow("globe", "Taal en regio", "Weergavetaal en notatie van datum en getallen", page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        sl->setSpacing(8);
        const QStringList langs = {
            "Nederlands (België)", "Nederlands (Nederland)",
            "English (United States)", "Français (Belgique)", "Deutsch (Deutschland)", "Español (España)"
        };
        const QStringList langCodes = {"nl_NL", "nl_NL", "en_US", "fr_FR", "de_DE", "es_ES"};
        const int curIdx = qMax(0, langs.indexOf(Accessibility::currentSystemLanguage()));
        sl->addWidget(makeComboRow("globe", "Weergavetaal",
            "Menu's en vensters verschijnen meteen in deze taal",
            langs, curIdx, m_dark, sub, [langs, langCodes](const QString &choice) {
                Accessibility::setSystemLanguage(choice);
                const int idx = langs.indexOf(choice);
                SystemDepth::LanguageManager::instance().setLanguage(idx >= 0 ? langCodes[idx] : "nl_NL");
            }));

        sl->addWidget(SettingsExtra::regionCard(sub));
        sl->addWidget(makeInfoCard("Actieve taalinstelling", qEnvironmentVariable("LANG", "nl_BE.UTF-8"), sub));
        sl->addStretch();
        pushSubpage("Taal en regio", sub);
    }));
    vl->addWidget(makeNavRow("keyboard", "Typen", "Toetsenbordindeling (België AZERTY / Nederland / VS)", page,
        [this] { pushSubpage("Typen", createTypingSubpage()); }));
    vl->addWidget(makeAsyncRows(page, "env", {"LC_ALL=C", "pactl", "list", "sources"}, [page](QVBoxLayout *rows, const QString &out) {
        QStringList names;
        for (const auto &source : SystemDepth::parseAudioDevices(out, true))
            names << source.description;
        rows->addWidget(makeInfoCard("Microfoon voor spraakherkenning", names.isEmpty() ? QString("Geen microfoon gevonden") : names.join(", "), page));
    }));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createDateTimeSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);
    vl->addWidget(makeToggleRow("", "Tijd automatisch instellen", "Synchroniseren met internet-tijdservers (timedatectl NTP)",
        QSettings("Arento", "ArentoOS").value("time/ntp", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("time/ntp", on);
            QProcess::startDetached("pkexec", {"timedatectl", "set-ntp", on ? "true" : "false"});
        }));
    vl->addWidget(SettingsExtra::timeServerCard(page));
    vl->addWidget(SettingsExtra::extraClocksCard(page));
    vl->addWidget(makeToggleRow("", "Weeknummers weergeven in de kalender", "",
        QSettings("Arento", "ArentoOS").value("calendar/weekNumbers", false).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("calendar/weekNumbers", on);
        }));
    vl->addWidget(makeSectionLabel("Tijdzone", page));
    const QString currentZone = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    auto *tzMap = new SystemDepth::WorldTimezoneMapWidget(currentZone, page);
    QStringList zones;
    for (const QByteArray &id : QTimeZone::availableTimeZoneIds())
        if (id.contains('/') && !id.startsWith("Etc/") && !id.startsWith("SystemV/") && !id.startsWith("US/"))
            zones << QString::fromUtf8(id);
    if (!zones.contains(currentZone))
        zones.prepend(currentZone);
    QWidget *zoneRow = makeComboRow("globe", "Tijdzone", "Kies uit de lijst of klik op de kaart", zones, int(zones.indexOf(currentZone)), m_dark, page);
    auto *zoneBox = zoneRow->findChild<QComboBox *>();
    zoneBox->setAccessibleName("Tijdzone");
    connect(zoneBox, &QComboBox::activated, tzMap, [zoneBox, tzMap](int) {
        tzMap->setSelectedTimezone(zoneBox->currentText());
        QProcess::startDetached("pkexec", {"timedatectl", "set-timezone", zoneBox->currentText()});
    });
    connect(tzMap, &SystemDepth::WorldTimezoneMapWidget::timezoneSelected, zoneBox, [zoneBox](const QString &tz) {
        zoneBox->setCurrentText(tz);
        QProcess::startDetached("pkexec", {"timedatectl", "set-timezone", tz});
    });
    vl->addWidget(zoneRow);
    vl->addWidget(tzMap);

    vl->addWidget(makeInfoCard("Huidige datum en tijd", UiTranslate::locale().toString(QDateTime::currentDateTime(), "dddd d MMMM yyyy — HH:mm:ss"), page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createTypingSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);
    vl->addWidget(makeSectionLabel("Kies uw toetsenbordindeling", page));
    auto *kbRow = new QHBoxLayout;
    for (const auto &p : QList<QPair<QString, QString>>{{"België (AZERTY)", "be"}, {"Nederland (QWERTY)", "nl"}, {"VS Internationaal", "us"}}) {
        auto *b = new QPushButton(p.first, page);
        b->setObjectName("secondaryBtn");
        const QString code = p.second;
        connect(b, &QPushButton::clicked, this, [code] {
            SysBackends::applyKeyboardLayout(code);
        });
        kbRow->addWidget(b);
    }
    kbRow->addStretch();
    vl->addLayout(kbRow);

    // Input Methods (IBus / Fcitx5): CJK, Arabic, Hebrew, Compose
    vl->addWidget(makeSectionLabel("Invoermethoden voor andere schriften", page));
    vl->addWidget(makeComboRow("keyboard", "Invoermethode-framework", "Kies tussen IBus en Fcitx5 voor meertalige invoer",
        {"IBus", "Fcitx5"}, SystemDepth::inputMethodFramework() == "fcitx5" ? 1 : 0, m_dark, page, [](const QString &fw) {
            SystemDepth::setInputMethodFramework(fw.toLower());
        }));
    const QStringList curIm = SystemDepth::enabledInputMethods();
    for (const auto &im : SystemDepth::availableInputMethods()) {
        vl->addWidget(makeToggleRow("keyboard", im.label,
            QString("IBus: %1  •  Fcitx5: %2").arg(im.ibusEngine, im.fcitxEngine),
            curIm.contains(im.id), m_dark, page, [id = im.id](bool on) {
                QStringList list = SystemDepth::enabledInputMethods();
                if (on && !list.contains(id)) list << id;
                else if (!on) list.removeAll(id);
                SystemDepth::setEnabledInputMethods(list);
            }));
    }
    vl->addWidget(ShellExtras::keyboardCards(page));
    vl->addStretch();
    return page;
}

// ============================================================================
// 8. Gaming, 9. Toegankelijkheid, 10. Privacy, 11. Update
// ============================================================================
QWidget *SettingsApp::createGamingPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    QSettings cfg("Arento", "ArentoOS");
    const auto st = Gaming::probeGamingStack();
    const QStringList ctrls = Gaming::detectControllers();

    vl->addWidget(makeSectionLabel("Game Mode & Overlay", page));
    vl->addWidget(makeToggleRow("game", "Game-modus", "Geeft games voorrang en houdt meldingen tegen",
        cfg.value("gaming/gamemode", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("gaming/gamemode", on);
        }));
    vl->addWidget(makeToggleRow("hdr", "Prestaties tonen tijdens het spelen", "Beelden per seconde en de temperatuur van processor en grafische kaart",
        cfg.value("gaming/mangohud", false).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("gaming/mangohud", on);
        }));
    vl->addWidget(makeToggleRow("game", "DXVK / VKD3D-Proton (DirectX \u2192 Vulkan)", "Automatisch DirectX 9/10/11/12 vertalen voor Windows .exe games",
        cfg.value("gaming/dxvk", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("gaming/dxvk", on);
        }));

    vl->addWidget(makeSectionLabel("Opnamen", page));
    vl->addWidget(Gaming::captureCards(page));
    vl->addWidget(makeSectionLabel("Meten, controller en volledig scherm", page));
    vl->addWidget(AppConnect::gamingCards(page));

    vl->addWidget(makeSectionLabel("Gaming-stack & Hardware", page));
    auto *gpuCard = makeInfoCard("Grafische kaart", st.gpuName, page);
    vl->addWidget(gpuCard);
    if (auto *gpuVal = gpuCard->findChild<QLabel *>("cardVal"))
        Gaming::queryGpuName(gpuVal, [gpuVal](const QString &gpu) { gpuVal->setText(gpu); });
    vl->addWidget(makeInfoCard("Windows .exe / .msi compatibiliteit",
        QString("%1 • %2").arg(st.hasWine ? "Klaar om Windows-apps te openen" : "Windows-apps openen is nog niet geïnstalleerd",
                               st.hasVulkan ? "Grafische versnelling werkt" : "Geen grafische versnelling voor spellen"), page));
    vl->addWidget(makeInfoCard("Aangesloten controllers (Xbox / DualSense / Switch)",
        ctrls.isEmpty() ? "Er is geen gamecontroller verbonden"
                        : ctrls.join(", "), page));
    vl->addWidget(makeInfoCard("Arento Game Bar sneltoets", "Druk op Win + G op elk moment voor de Game Bar HUD (prestaties, opnemen & .exe launcher)", page));

    auto *instBtn = new QPushButton("Gamingonderdelen installeren", page);
    instBtn->setFixedHeight(38);
    instBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 16px; font-weight: bold; }");
    connect(instBtn, &QPushButton::clicked, this, [] {
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c",
            "sudo apt-get update && sudo apt-get install -y gamemode mangohud mesa-vulkan-drivers vulkan-tools winetricks; read -p 'Klaar. Druk op Enter...'"});
    });
    vl->addWidget(instBtn, 0, Qt::AlignLeft);

    vl->addWidget(makeSectionLabel("Gaming Pro Hub (Gamescope, GE-Proton & Controllers)", page));
    vl->addWidget(makeInfoCard("Ondersteunde Game-launchers (8)", GamingPro::supportedGameLaunchers().join("  •  "), page));
    vl->addWidget(makeInfoCard("Spelen op volledig scherm, zoals op een console",
        "Resolutie, opschalen, limiet en HDR per Windows-game: kies Spelprofiel bij het starten van een .exe", page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createAccessibilityPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeSectionLabel("Zichtvermogen", page));
    vl->addWidget(makeNavRow("font", "Tekstgrootte", "Tekstgrootte aanpassen in Arento OS en apps (100% - 150%)", page,
        [this] { pushSubpage("Tekstgrootte", createTextSizeSubpage()); }));
    vl->addWidget(makeToggleRow("hdr", "Visuele effecten", "Animaties en vervagingseffecten in Arento OS",
        QSettings("Arento", "ArentoOS").value("ui/animations", true).toBool(), m_dark, page, [](bool on) { applyVisualEffects(on); }));
    vl->addWidget(makeToggleRow("scale", "Vergrootglas", "Woorden en afbeeldingen op het scherm vergroten", false, m_dark, page, [this](bool on) {
        static QPointer<MagnifierOverlay> s_mag;
        if (!s_mag) s_mag = new MagnifierOverlay(window());
        if (on && !s_mag->isVisible()) s_mag->toggleOpen();
        else if (!on && s_mag->isVisible()) s_mag->toggleOpen();
    }));
    vl->addWidget(makeComboRow("palette", "Kleurfilters (Kleurenblindheid)", "Pas de schermkleuren aan",
        {"Uit", "Deuteranopie", "Protanopie", "Tritanopie", "Grijswaarden"},
        qMax(0, QStringList({"Uit", "Deuteranopie", "Protanopie", "Tritanopie", "Grijswaarden"}).indexOf(Accessibility::currentColorFilter())), m_dark, page, [](const QString &mode) {
            Accessibility::applyColorFilter(mode);
        }));
    static const QList<int> cursorSizes = {24, 32, 48, 64};
    vl->addWidget(makeComboRow("mouse", "Grootte van de muisaanwijzer", "Geldt nadat je je opnieuw hebt aangemeld",
        {"Standaard", "Groot", "Groter", "Extra groot"}, qMax(0, int(cursorSizes.indexOf(A11yI18n::cursorSizePx()))), m_dark, page,
        [](const QString &v) {
            const int index = int(QStringList{"Standaard", "Groot", "Groter", "Extra groot"}.indexOf(v));
            A11yI18n::setCursorSize(cursorSizes.value(index, 24));
        }));
    vl->addWidget(makeNavRow("contrast", "Contrastthema's", "Kleurthema's voor slechtzienden, lichtgevoeligheid", page,
        [this] { pushSubpage("Contrastthema's", createContrastThemesSubpage()); }));
    QWidget *narratorRow = makeToggleRow("mic", "Verteller", "Schermlezer voor gesproken feedback", Accessibility::screenReaderEnabled(), m_dark, page, [](bool on) {
        Accessibility::setScreenReader(on);
    });
    if (!Accessibility::screenReaderAvailable())
        disableToggleRow(narratorRow, "Verteller heeft het pakket 'orca' nodig.");
    vl->addWidget(narratorRow);
    vl->addWidget(Assist::visionCards(page));

    vl->addWidget(makeSectionLabel("Gehoor & Interactie", page));
    vl->addWidget(makeToggleRow("keyboard", "Schermtoetsenbord (Win + Ctrl + O)", "Virtueel toetsenbord voor touchscreens en 2-in-1 laptops", false, m_dark, page, [this](bool on) {
        static QPointer<OnScreenKeyboard> s_osk;
        if (!s_osk) s_osk = new OnScreenKeyboard(window());
        const QSize scrSz = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().size() : QSize(1280, 800);
        if (on && !s_osk->isVisible()) s_osk->toggleOpen(scrSz);
        else if (!on && s_osk->isVisible()) s_osk->hide();
    }));
    vl->addWidget(makeToggleRow("sound", "Mono-audio", "Linker- en rechterkanaal samenvoegen",
        QSettings("Arento", "ArentoOS").value("accessibility/monoAudio", false).toBool(), m_dark, page, [](bool on) { setMonoAudio(on); }));
    vl->addWidget(makeToggleRow("captions", "Liveondertitels (Win + Ctrl + L)", "Spraak in realtime ondertitelen", false, m_dark, page, [this](bool on) {
        static QPointer<LiveCaptionsBar> s_cap;
        if (!s_cap) s_cap = new LiveCaptionsBar(window());
        const QSize scrSz = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->geometry().size() : QSize(1280, 800);
        if (on && !s_cap->isVisible()) s_cap->toggleOpen(scrSz);
        else if (!on && s_cap->isVisible()) s_cap->toggleOpen(scrSz);
    }));
    vl->addWidget(makeToggleRow("keyboard", "Plaktoetsen", "Toetscombinaties één voor één indrukken",
        x11StickyKeysEnabled(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("accessibility/stickyKeys", on);
            x11SetStickyKeys(on);
        }));
    vl->addWidget(Assist::keyboardCards(page));
    vl->addWidget(Assist::hearingCards(page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createContrastThemesSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(12);

    // 4 visual Aa contrast theme preview cards (matches video 02:39!)
    auto *grid = new QHBoxLayout();
    grid->setSpacing(10);
    struct CTheme { const char *name; const char *bg; const char *fg; const char *acc; };
    const CTheme cthemes[] = {
        {"Water",      "#202020", "#ffffff", "#8ee3f0"},
        {"Woestijn",   "#fffaf0", "#3d3d3d", "#903909"},
        {"Schemering", "#2d3236", "#ffffff", "#a1bfde"},
        {"Nachthemel", "#000000", "#ffffff", "#d6b4fc"},
    };
    for (const auto &ct : cthemes) {
        auto *card = new QWidget(page);
        card->setFixedHeight(88);
        card->setStyleSheet(QString("background: %1; border: 2px solid %2; border-radius: 8px;").arg(ct.bg, ct.acc));
        auto *cl = new QVBoxLayout(card);
        auto *aa = new QLabel("Aa", card);
        aa->setStyleSheet(QString("color: %1; font-size: 24px; font-weight: bold; border: none;").arg(ct.fg));
        auto *nm = new QLabel(ct.name, card);
        nm->setStyleSheet(QString("color: %1; font-size: 11px; border: none;").arg(ct.acc));
        cl->addWidget(aa);
        cl->addWidget(nm);
        grid->addWidget(card);
    }
    vl->addLayout(grid);

    vl->addWidget(makeComboRow("contrast", "Contrastthema's", "Kies een kleurthema met hoog contrast",
        {"Geen", "Water", "Woestijn", "Schemering", "Nachthemel"}, 0, m_dark, page, [](const QString &choice) {
            Accessibility::applyHighContrast(choice);
        }));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createPrivacyPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);
    vl->addWidget(makeInfoCard("Arento-beveiliging", "Er worden geen gebruiksgegevens verzameld of verzonden", page));
    vl->addWidget(makeNavRow("check", "Arento Beveiliging openen", "Virus- en bedreigingsbeveiliging, firewall, app-beheer en apparaatversleuteling", page, [this] {
        auto *sec = new SecurityCenterApp;
        sec->setDarkTheme(m_dark);
        pushSubpage("Arento Beveiliging", sec);
    }));
    vl->addWidget(AccessSettings::vaultCard(page));

    auto *fwCard = new QWidget(page);
    fwCard->setObjectName("card");
    auto *fwl = new QHBoxLayout(fwCard);
    fwl->setContentsMargins(16, 12, 16, 12);
    auto *fwLbl = new QLabel("<b>Firewall</b><br><span style='color:#71717a;font-size:11px;'>Status controleren...</span>", fwCard);
    auto *fwBtn = new QPushButton("Inschakelen", fwCard);
    fwBtn->setObjectName("secondaryBtn");
    QPointer<QLabel> safeFwLbl(fwLbl);
    QPointer<QPushButton> safeFwBtn(fwBtn);
    auto refreshUfw = [safeFwLbl, safeFwBtn]() {
        if (!safeFwLbl || !safeFwBtn) return;
        // 'ufw status' requires root on Debian; read /etc/ufw/ufw.conf directly.
        QFile conf("/etc/ufw/ufw.conf");
        if (conf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            bool active = false;
            for (const QString &ln : QString::fromUtf8(conf.readAll()).split('\n')) {
                const QString t = ln.trimmed();
                if (t.startsWith("ENABLED=")) {
                    QString val = t.mid(8).trimmed();
                    if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith('\'') && val.endsWith('\'')))
                        val = val.mid(1, val.size() - 2).trimmed();
                    active = val.compare("yes", Qt::CaseInsensitive) == 0;
                    break;
                }
            }
            safeFwLbl->setText(QString("<b>Firewall</b><br><span style='color:%1;font-size:11px;'>%2</span>")
                               .arg(active ? "#16a34a" : "#71717a",
                                    active ? "Ingeschakeld" : "Uitgeschakeld"));
            safeFwBtn->setText(active ? "Uitschakelen" : "Inschakelen");
            safeFwBtn->setProperty("ufwActive", active);
        } else {
            safeFwLbl->setText("<b>Firewall</b><br><span style='color:#71717a;font-size:11px;'>Niet geïnstalleerd</span>");
            safeFwBtn->setText("Inschakelen");
            safeFwBtn->setProperty("ufwActive", false);
        }
    };
    refreshUfw();
    connect(fwBtn, &QPushButton::clicked, fwCard, [fwCard, safeFwBtn, refreshUfw] {
        if (!safeFwBtn) return;
        const bool active = safeFwBtn->property("ufwActive").toBool();
        AsyncProc::run("pkexec", active ? QStringList{"ufw", "disable"} : QStringList{"ufw", "--force", "enable"}, fwCard,
                       [refreshUfw](int, const QString &, const QString &) {
            refreshUfw();
        });
    });
    fwl->addWidget(fwLbl, 1);
    fwl->addWidget(fwBtn);
    vl->addWidget(fwCard);

    vl->addWidget(makeNavRow("shield", "Firewallregels", "Poorten toestaan of blokkeren", page,
        [this] { pushSubpage("Firewallregels", SettingsExtra::firewallRulesPage()); }));
    vl->addWidget(makeToggleRow("location", "Locatietoegang",
        "Apps mogen je locatie gebruiken. Arento zelf doet dat niet: Weer gebruikt de stad die je invult.",
        QSettings("Arento", "ArentoOS").value("privacy/location", false).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("privacy/location", on);
            QProcess::startDetached("gsettings", {"set", "org.gnome.system.location", "enabled", on ? "true" : "false"});
        }));
    vl->addWidget(makeToggleRow("camera", "Camera", "De Camera-app toegang geven tot de webcam",
        QSettings("Arento", "ArentoOS").value("privacy/camera", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("privacy/camera", on);
        }));
    vl->addWidget(makeToggleRow("mic", "Microfoon", "Je standaardmicrofoon dempen of weer aanzetten",
        QSettings("Arento", "ArentoOS").value("privacy/mic", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("privacy/mic", on);
            QProcess::startDetached("pactl", {"set-source-mute", "@DEFAULT_SOURCE@", on ? "0" : "1"});
        }));
    vl->addWidget(SystemTools::cameraBlockCard(page));
    vl->addWidget(makeNavRow("clock", "Recent gebruik", "Welke apps de camera of microfoon hebben gebruikt", page,
        [this] { pushSubpage("Recent gebruik", SystemTools::privacyLogPage()); }));
    vl->addWidget(SystemTools::virusCards(page));

    // Granular Per-App Permissions (24H2/25H2: xdg-desktop-portal + flatpak override)
    vl->addWidget(makeNavRow("shield", "App-machtigingen",
        "Camera, microfoon, locatie, meldingen en bestanden per app",
        page, [this] { openAppPermissions(); }));
    vl->addWidget(makeNavRow("lock", "Malware-quarantaine",
        "Bestanden die je na een virusscan in quarantaine hebt geplaatst",
        page, [this] {
        auto *sub = new QWidget;
        auto *sl = new QVBoxLayout(sub);
        sl->setContentsMargins(0, 4, 0, 0);
        sl->setSpacing(8);
        const auto items = PowerSecurity::QuarantineManager::entries();
        auto *count = new QLabel(sub);
        count->setObjectName("secLabel");
        const auto showCount = [count] {
            const auto n = PowerSecurity::QuarantineManager::entries().size();
            count->setText(n == 0 ? QStringLiteral("Er staan geen bestanden in quarantaine")
                                  : QString("%1 bestand(en) in quarantaine").arg(n));
        };
        showCount();
        sl->addWidget(count);
        for (const auto &item : items) {
            auto *card = new QWidget(sub);
            card->setObjectName("card");
            auto *cl = new QHBoxLayout(card);
            cl->setContentsMargins(14, 10, 14, 10);
            const QString name = QFileInfo(item.originalPath).fileName();
            auto *info = new QLabel(QString("<b>%1</b><br><span style='color:#71717a;font-size:11px;'>%2  •  %3<br>%4</span>")
                .arg(name.toHtmlEscaped(), item.threatName.toHtmlEscaped(),
                     item.detectedAt.toString("dd-MM-yyyy HH:mm"), item.originalPath.toHtmlEscaped()), card);
            info->setWordWrap(true);
            cl->addWidget(info, 1);
            auto *restore = new QPushButton("Terugzetten", card);
            restore->setAccessibleName("Terugzetten: " + name);
            auto *remove = new QPushButton("Verwijderen", card);
            remove->setAccessibleName("Definitief verwijderen: " + name);
            const auto act = [this, card, showCount](const QString &question, const QString &error, const std::function<bool()> &action) {
                if (QMessageBox::warning(this, "Malware-quarantaine", question, QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
                    != QMessageBox::Yes)
                    return;
                if (!action()) {
                    QMessageBox::warning(this, "Malware-quarantaine", error);
                    return;
                }
                card->hide();
                card->deleteLater();
                showCount();
            };
            connect(restore, &QPushButton::clicked, card, [act, name, id = item.id] {
                act(QString("'%1' is als bedreiging herkend. Toch terugzetten op de oude plaats?").arg(name),
                    "Terugzetten is mislukt. Misschien staat er al een bestand met deze naam.",
                    [id] { return PowerSecurity::QuarantineManager::restoreFile(id); });
            });
            connect(remove, &QPushButton::clicked, card, [act, name, id = item.id] {
                act(QString("'%1' definitief verwijderen? Dit kan niet ongedaan worden gemaakt.").arg(name),
                    "Verwijderen is mislukt.",
                    [id] { return PowerSecurity::QuarantineManager::deletePermanently(id); });
            });
            cl->addWidget(restore);
            cl->addWidget(remove);
            sl->addWidget(card);
        }
        sl->addStretch();
        pushSubpage("Malware-quarantaine", sub);
    }));
    vl->addStretch();
    return page;
}

static QWidget *makeUpdateHistoryPage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);
    // The log of apt and its older, compressed parts; readable for every user
    vl->addWidget(makeAsyncRows(page, "sh", {"-c", "zcat -f /var/log/apt/history.log* 2>/dev/null"},
                                [page](QVBoxLayout *rows, const QString &out) {
        const QList<RecoveryNetwork::AptHistoryEntry> history = RecoveryNetwork::parseAptHistory(out);
        if (history.isEmpty())
            rows->addWidget(makeInfoCard("Updategeschiedenis", "Er zijn nog geen updates geïnstalleerd", page));
        for (const auto &entry : history.mid(0, 40)) {
            QStringList what;
            if (!entry.upgraded.isEmpty()) what << QString("%1 bijgewerkt").arg(entry.upgraded.size());
            if (!entry.installed.isEmpty()) what << QString("%1 geïnstalleerd").arg(entry.installed.size());
            if (!entry.removed.isEmpty()) what << QString("%1 verwijderd").arg(entry.removed.size());
            if (entry.failed) what << QString("niet gelukt");
            const QStringList packages = entry.upgraded + entry.installed + entry.removed;
            QString names = packages.mid(0, 5).join(", ");
            if (packages.size() > 5)
                names += QString(" en %1 andere").arg(packages.size() - 5);
            auto *card = new QWidget(page);
            card->setObjectName("card");
            auto *cl = new QVBoxLayout(card);
            cl->setContentsMargins(16, 10, 16, 10);
            cl->setSpacing(1);
            auto *title = new QLabel(QString("%1 • %2").arg(UiTranslate::locale().toString(entry.when, QLocale::ShortFormat),
                                                           what.isEmpty() ? QString("geen wijzigingen") : what.join(" • ")), card);
            title->setObjectName("cardTitle");
            auto *detail = new QLabel(names, card);
            detail->setObjectName("cardMuted");
            detail->setWordWrap(true);
            detail->setToolTip(packages.mid(0, 60).join('\n'));
            cl->addWidget(title);
            cl->addWidget(detail);
            rows->addWidget(card);
        }
    }, 6));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createUpdatePage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);
    vl->addWidget(new UpdateCenterWidget(m_dark, page));
    vl->addWidget(SystemTools::updatePauseCard(page));
    vl->addWidget(makeNavRow("check", "Updates apart kiezen", "Zelf bepalen welke systeemonderdelen je bijwerkt", page,
        [this] { pushSubpage("Updates apart kiezen", SystemTools::optionalUpdatesPage()); }));
    vl->addWidget(makeNavRow("clock", "Updategeschiedenis", "Welke systeemonderdelen wanneer zijn bijgewerkt", page,
        [this] { pushSubpage("Updategeschiedenis", makeUpdateHistoryPage()); }));
    vl->addWidget(makeNavRow("check", "Systeemherstel, Snapshots & Back-up", "Herstelpunten, een back-up op USB of netwerkschijf en deze pc opnieuw instellen", page, [this] {
        pushSubpage("Systeemherstel & Back-up", new RecoveryCenterWidget(m_dark));
    }));
    vl->addWidget(makeNavRow("clock", "Herstelpunten", "Terug naar een eerdere toestand van het systeem", page,
        [this] { pushSubpage("Herstelpunten", SystemTools::restorePointsPage()); }));
    vl->addWidget(SystemTools::fileHistoryCard(page));
    vl->addWidget(SystemTools::transferCard(page));
    vl->addWidget(SystemTools::advancedStartCard(page));
    vl->addWidget(AccessSettings::safeModeCards(page));
    vl->addWidget(makeNavRow("info", "Naast Windows installeren", "Wat je eerst doet als Windows BitLocker gebruikt", page,
        [this] { pushSubpage("Naast Windows installeren", AccessSettings::windowsNextDoorPage()); }));
    vl->addStretch();
    return page;
}

// ============================================================================
// Global Settings Search (finds ANY subpage across all 12 sections!)
// ============================================================================
void SettingsApp::showSearchResults(const QString &query)
{
    const QString q = query.trimmed().toLower();
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    struct SearchTarget {
        QString title;
        QString keywords;
        QString iconKey;
        std::function<void()> open;
    };
    const QList<SearchTarget> index = {
        {"Beeldscherm & resolutie", "beeldscherm resolutie scherm display monitor xrandr hdr schaal scaling", "display", [this] { showSection(1); pushSubpage("Beeldscherm", createDisplaySubpage()); }},
        {"Nachtlamp", "nachtlamp nacht licht night light blauw gamma", "night", [this] { showSection(1); pushSubpage("Beeldscherm", createDisplaySubpage()); pushSubpage("Nachtlamp", createNightLightSubpage()); }},
        {"Geluid & volume", "geluid audio sound volume speaker microfoon mic uitvoer pactl pipewire", "sound", [this] { showSection(1); pushSubpage("Geluid", createSoundSubpage()); }},
        {"Meldingen & niet storen", "meldingen notifications melding niet storen dnd stille uren tijdschema dempen", "bell", [this] { showSection(1); pushSubpage("Meldingen", makeNotificationsPage(m_dark)); }},
        {"Updategeschiedenis", "update geschiedenis history bijgewerkt apt log", "clock", [this] { showSection(11); pushSubpage("Updategeschiedenis", makeUpdateHistoryPage()); }},
        {"Energie & batterij", "energie batterij battery power slaapstand sleep profiel besparing", "power", [this] { showSection(1); }},
        {"Opslag & schijven", "opslag storage schijf ruimte gb disk", "storage", [this] { showSection(1); pushSubpage("Opslag", createStorageSubpage()); }},
        {"Info & specificaties", "info about over cpu ram kernel naam versie", "info", [this] { showSection(1); pushSubpage("Info", createAboutSubpage()); }},
        {"Bluetooth", "bluetooth draadloos wireless oordopjes scannen", "bluetooth", [this] { showSection(2); }},
        {"Muis & touchpad", "muis mouse touchpad trackpad snelheid linkshandig aanwijzer", "mouse", [this] { showSection(2); pushSubpage("Muis", createMouseSubpage()); }},
        {"Printers en scanners", "printer scanner cups afdrukken print", "printer", [this] { showSection(2); pushSubpage("Printers en scanners", createPrintersSubpage()); }},
        {"USB-apparaten", "usb apparaat device lsusb", "usb", [this] { showSection(2); pushSubpage("USB", createUsbSubpage()); }},
        {"Camera's", "camera webcam video", "camera", [this] { showSection(2); pushSubpage("Camera's", createCamerasSubpage()); }},
        {"Ethernet, Wi-Fi & IP-adres", "ethernet ip netwerk network wifi vpn internet", "globe", [this] { showSection(3); pushSubpage("Ethernet", createEthernetSubpage()); }},
        {"IP-adres en DNS", "ip adres dns vast statisch gateway dhcp netwerk opnieuw instellen", "globe", [this] { showSection(3); pushSubpage("IP-adres en DNS", SettingsExtra::connectionsPage()); }},
        {"Bedrijfs- en schoolnetwerk", "eduroam 802.1x bedrijf school wifi wpa enterprise", "wifi", [this] { showSection(3); pushSubpage("Bedrijfs- en schoolnetwerk", SettingsExtra::enterpriseWifiPage()); }},
        {"Firewallregels", "firewall regel poort ufw blokkeren toestaan", "shield", [this] { showSection(10); pushSubpage("Firewallregels", SettingsExtra::firewallRulesPage()); }},
        {"Pincode bij het aanmelden", "pincode aanmeldscherm inloggen beheerder pam", "key", [this] { showSection(6); pushSubpage("Aanmeldingsopties", createSignInOptionsSubpage()); }},
        {"Schermtijd, gastaccount en kioskmodus", "kind gezin schermtijd ouderlijk toezicht gast kiosk gebruikers", "user", [this] { showSection(6); pushSubpage("Andere gebruikers", createOtherUsersSubpage()); }},
        {"Kluis", "kluis map versleutelen wachtwoord efs", "lock", [this] { showSection(10); }},
        {"Veilige modus", "veilige modus herstel opstarten grub safe mode", "power", [this] { showSection(11); }},
        {"Docks en firmware", "thunderbolt usb4 dock firmware uefi bios bijwerken egpu", "usb", [this] { showSection(2); pushSubpage("Docks en firmware", DeviceSettings::connectedPage()); }},
        {"Pen en tekentablet", "pen stylus wacom tekentablet druk", "mouse", [this] { showSection(2); pushSubpage("Pen en tekentablet", DeviceSettings::penPage()); }},
        {"Scannen", "scanner scannen document sane", "printer", [this] { showSection(2); pushSubpage("Scannen", SettingsExtra::scannerPage()); }},
        {"Stations controleren", "schijf gezondheid smart trim ssd optimaliseren defragmenteren", "storage", [this] { showSection(1); pushSubpage("Stations", SettingsExtra::driveHealthPage()); }},
        {"Proxy", "proxy http server", "proxy", [this] { showSection(3); pushSubpage("Proxy", createProxySubpage()); }},
        {"Achtergrond & wallpaper", "achtergrond wallpaper background kleur bloom", "image", [this] { showSection(4); pushSubpage("Achtergrond", createBackgroundSubpage()); }},
        {"Kleuren (Licht / Donker)", "kleur color licht light donker dark mode thema theme transparantie", "palette", [this] { showSection(4); pushSubpage("Kleuren", createColorsSubpage()); }},
        {"Taakbalk", "taakbalk taskbar centreren links zoeken widgets taakweergave", "taskbar", [this] { showSection(4); pushSubpage("Taakbalk", createTaskbarSubpage()); }},
        {"Vergrendelingsscherm", "vergrendelen lock screen win+l scherm", "lock", [this] { showSection(4); pushSubpage("Vergrendelingsscherm", createLockScreenSubpage()); }},
        {"Lettertypen", "lettertype font tekst typography", "font", [this] { showSection(4); pushSubpage("Lettertypen", createFontsSubpage()); }},
        {"Geïnstalleerde apps", "apps programma installed verwijderen openen", "apps", [this] { showSection(5); pushSubpage("Geïnstalleerde apps", createInstalledAppsSubpage()); }},
        {"Standaard-apps", "standaard default browser fotos wine mailto", "check", [this] { showSection(5); pushSubpage("Standaard-apps", createDefaultAppsSubpage()); }},
        {"Opstart-apps", "opstarten startup autostart boot", "power", [this] { showSection(5); pushSubpage("Opstarten", createStartupAppsSubpage()); }},
        {"Pincode & Aanmeldingsopties", "pincode pin wachtwoord password aanmelden login win+l account", "key", [this] { showSection(6); pushSubpage("Aanmeldingsopties", createSignInOptionsSubpage()); }},
        {"Datum en tijd", "datum date tijd time klok clock tijdzone timezone ntp", "clock", [this] { showSection(7); pushSubpage("Datum en tijd", createDateTimeSubpage()); }},
        {"Toetsenbordindeling (Typen)", "toetsenbord keyboard azerty qwerty belgie nederland typen taal language", "keyboard", [this] { showSection(7); pushSubpage("Typen", createTypingSubpage()); }},
        {"Tekstgrootte", "tekstgrootte text size schaal lettergrootte toegankelijkheid accessibility", "font", [this] { showSection(9); pushSubpage("Tekstgrootte", createTextSizeSubpage()); }},
        {"Contrastthema's", "contrast thema water woestijn nachthemel kleurenblind", "contrast", [this] { showSection(9); pushSubpage("Contrastthema's", createContrastThemesSubpage()); }},
        {"Firewall & Privacy", "firewall ufw privacy microfoon camera machtigingen permissions beveiliging security", "lock", [this] { showSection(10); }},
        {"Schijfopruiming", "opruimen schoonmaken ruimte cache logboek schijf", "storage", [this] { showSection(1); pushSubpage("Schijfopruiming", SystemTools::cleanupPage()); }},
        {"Taakplanner", "taak planner scheduler automatisch timer opdracht", "clock", [this] { showSection(1); pushSubpage("Taakplanner", SystemTools::taskSchedulerPage()); }},
        {"Probleemoplossers", "probleem oplossen herstellen troubleshoot netwerk geluid printer", "check", [this] { showSection(1); pushSubpage("Probleemoplossers", SystemTools::troubleshootPage()); }},
        {"Optionele onderdelen", "optioneel onderdeel functie installeren features", "apps", [this] { showSection(1); pushSubpage("Optionele onderdelen", SystemTools::optionalPartsPage()); }},
        {"Configuratie-editor", "register regedit dconf gsettings configuratie", "gear", [this] { showSection(1); pushSubpage("Configuratie-editor", SystemTools::configEditorPage()); }},
        {"Herstelpunten", "herstel herstelpunt timeshift snapshot terugzetten", "clock", [this] { showSection(11); pushSubpage("Herstelpunten", SystemTools::restorePointsPage()); }},
        {"Bestandsgeschiedenis", "back-up backup versies geschiedenis bestand", "clock", [this] { showSection(11); }},
        {"Recent gebruik van camera en microfoon", "privacy logboek camera microfoon gebruik", "camera", [this] { showSection(10); pushSubpage("Recent gebruik", SystemTools::privacyLogPage()); }},
        {"Arento Update", "update bijwerken apt firmware flatpak versie", "gear", [this] { showSection(11); }},
    };

    int found = 0;
    for (const auto &item : index) {
        if (item.title.toLower().contains(q) || item.keywords.contains(q)) {
            vl->addWidget(makeNavRow(item.iconKey, item.title, "Klik om direct te openen", page, [this, fn = item.open] {
                m_search->blockSignals(true);
                m_search->clear();
                m_search->blockSignals(false);
                fn();
            }));
            ++found;
        }
    }
    if (found == 0)
        vl->addWidget(makeInfoCard("Geen resultaten", QString("Geen instellingen gevonden voor '%1'").arg(query), page));
    vl->addStretch();

    while (!m_navStack.isEmpty()) {
        auto e = m_navStack.takeLast();
        m_pageStack->removeWidget(e.page);
        e.page->deleteLater();
    }
    QWidget *wrapped = wrapSubpage({QString("Zoekresultaten voor \"%1\"").arg(query)}, page);
    m_navStack << NavEntry{"Zoeken", wrapped};
    m_pageStack->addWidget(wrapped);
    m_pageStack->setCurrentWidget(wrapped);
    updateBackButton();
}

// ============================================================================
// Real Interactive Subpages for ALL 12 formerly empty rows
// ============================================================================
QWidget *SettingsApp::createMouseSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QSettings cfg("Arento", "ArentoOS");
    const int initSpd = cfg.value("mouse/speed", 3).toInt();
    auto *spdCard = new QWidget(page);
    spdCard->setObjectName("card");
    auto *sl = new QVBoxLayout(spdCard);
    sl->setContentsMargins(16, 12, 16, 12);
    auto *lbl = new QLabel(QString("Muisaanwijzersnelheid: %1 / 10").arg(initSpd), spdCard);
    lbl->setObjectName("cardTitle");
    auto *slider = new QSlider(Qt::Horizontal, spdCard);
    slider->setRange(1, 10);
    slider->setValue(initSpd);
    connect(slider, &QSlider::valueChanged, this, [lbl](int v) {
        lbl->setText(QString("Muisaanwijzersnelheid: %1 / 10").arg(v));
        QSettings("Arento", "ArentoOS").setValue("mouse/speed", v);
        ShellExtras::applyPointerSpeed();
    });
    sl->addWidget(lbl);
    sl->addWidget(slider);
    vl->addWidget(spdCard);
    vl->addWidget(makeToggleRow("mouse", "Precisie van de aanwijzer verbeteren", "De aanwijzer gaat verder als je de muis sneller beweegt",
        cfg.value("mouse/acceleration", true).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("mouse/acceleration", on);
            ShellExtras::applyPointerSpeed();
        }));

    vl->addWidget(makeToggleRow("mouse", "Linkshandige muis", "Linker- en rechtermuisknop omwisselen",
        cfg.value("mouse/leftHanded", false).toBool(), m_dark, page, [](bool on) {
            QSettings("Arento", "ArentoOS").setValue("mouse/leftHanded", on);
            QProcess::startDetached("xmodmap", {"-e", on ? "pointer = 3 2 1" : "pointer = 1 2 3"});
        }));
    vl->addWidget(ShellExtras::mouseCards(page));
    vl->addWidget(makeSectionLabel("Verwante instellingen", page));
    vl->addWidget(makeNavRow("mouse", "Grootte van de muisaanwijzer", "Bij Toegankelijkheid", page, [this] { showSection(9); }));
    vl->addStretch();
    return page;
}

// Print jobs that are waiting or printing, each with a cancel button
static void showPrintQueue(QWidget *box)
{
    AsyncProc::run("env", {"LC_ALL=C", "lpstat", "-o"}, box, [box](int, const QString &out, const QString &) {
        auto *rows = static_cast<QVBoxLayout *>(box->layout());
        while (QLayoutItem *item = rows->takeAt(0)) {
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }
        const QList<HardwarePro::PrintJobInfo> jobs = HardwarePro::parseLpstatJobs(out);
        if (jobs.isEmpty())
            rows->addWidget(makeInfoCard("Afdrukwachtrij", "Er wacht niets op afdrukken", box));
        for (const HardwarePro::PrintJobInfo &job : jobs) {
            auto *row = new QWidget(box);
            row->setObjectName("card");
            auto *rl = new QHBoxLayout(row);
            rl->setContentsMargins(14, 10, 14, 10);
            auto *info = new QLabel(QString("Taak %1 op %2 (%3, %4)").arg(job.jobId.section('-', -1), job.printer, job.owner,
                                                                          QLocale().formattedDataSize(job.sizeBytes)), row);
            info->setObjectName("cardTitle");
            auto *cancelBtn = new QPushButton("Annuleren", row);
            cancelBtn->setObjectName("secondaryBtn");
            cancelBtn->setAccessibleName("Afdruktaak " + job.jobId + " annuleren");
            QObject::connect(cancelBtn, &QPushButton::clicked, box, [box, info, cancelBtn, id = job.jobId] {
                cancelBtn->setEnabled(false);
                const QStringList cmd = HardwarePro::buildCancelPrintJobCommand(id);
                AsyncProc::run(cmd.first(), cmd.mid(1), info, [box, info](int code, const QString &, const QString &) {
                    if (code == 0)
                        showPrintQueue(box);
                    else
                        info->setText("Annuleren is niet gelukt. Je kunt alleen je eigen taken annuleren.");
                });
            });
            rl->addWidget(info, 1);
            rl->addWidget(cancelBtn);
            rows->addWidget(row);
        }
    });
}

QWidget *SettingsApp::createPrintersSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    vl->addWidget(SettingsExtra::addPrinterCard(page, {}));
    vl->addWidget(makeNavRow("printer", "Scannen", "Een document scannen naar Afbeeldingen", page,
        [this] { pushSubpage("Scannen", SettingsExtra::scannerPage()); }));
    // C locale: the "printer " header prefix checked below is translated otherwise
    vl->addWidget(makeAsyncRows(page, "env", {"LC_ALL=C", "lpstat", "-p"}, [page](QVBoxLayout *rows, const QString &out) {
        if (out.isEmpty()) {
            rows->addWidget(makeInfoCard("Printers", "Er is nog geen printer toegevoegd", page));
        } else {
            for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
                if (!ln.startsWith(QLatin1String("printer ")))
                    continue;
                const QString pname = ln.section(' ', 1, 1);
                if (pname.isEmpty())
                    continue;
                auto *row = new QWidget(page);
                row->setObjectName("card");
                auto *rl = new QHBoxLayout(row);
                rl->setContentsMargins(14, 10, 14, 10);
                rl->addWidget(new QLabel("<b>" + pname + "</b><br><span style='color:#71717a;font-size:11px;'>" + ln.left(70) + "</span>", row), 1);
                auto *defBtn = new QPushButton("Standaard", row);
                defBtn->setObjectName("secondaryBtn");
                auto *tstBtn = new QPushButton("Testpagina", row);
                tstBtn->setObjectName("secondaryBtn");
                QObject::connect(defBtn, &QPushButton::clicked, page, [pname] { QProcess::startDetached("lpoptions", {"-d", pname}); });
                QObject::connect(tstBtn, &QPushButton::clicked, page, [pname] { QProcess::startDetached("lp", {"-d", pname, "/usr/share/cups/data/testprint"}); });
                rl->addWidget(defBtn);
                rl->addWidget(tstBtn);
                rows->addWidget(row);
            }
        }
    }));
    vl->addWidget(makeSectionLabel("Afdrukwachtrij", page));
    auto *queue = new QWidget(page);
    auto *queueRows = new QVBoxLayout(queue);
    queueRows->setContentsMargins(0, 0, 0, 0);
    queueRows->setSpacing(6);
    vl->addWidget(queue);
    showPrintQueue(queue);
    auto *refreshBtn = new QPushButton("Wachtrij vernieuwen", page);
    refreshBtn->setObjectName("secondaryBtn");
    connect(refreshBtn, &QPushButton::clicked, queue, [queue] { showPrintQueue(queue); });
    vl->addWidget(refreshBtn, 0, Qt::AlignLeft);
    auto *cupsBtn = new QPushButton("Geavanceerd printerbeheer openen in de browser", page);
    cupsBtn->setObjectName("actionBtn");
    cupsBtn->setFixedWidth(280);
    connect(cupsBtn, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl("http://localhost:631"));
    });
    vl->addWidget(cupsBtn);
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createUsbSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeNavRow("usb", "Apparaten in- of uitschakelen", "Een aangesloten apparaat tijdelijk blokkeren", page,
        [this] { pushSubpage("USB-apparaten", SystemTools::usbDevicesPage()); }));
    vl->addWidget(makeAsyncRows(page, "lsusb", {}, [page](QVBoxLayout *rows, const QString &out) {
        if (out.isEmpty()) {
            rows->addWidget(makeInfoCard("USB-apparaten", "Er is geen USB-apparaat aangesloten", page));
        } else {
            int cnt = 0;
            for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
                if (cnt++ >= 14) break;
                const int idIdx = ln.indexOf("ID ");
                const QString desc = (idIdx >= 0 && ln.size() > idIdx + 13) ? ln.mid(idIdx + 13).trimmed() : ln;
                rows->addWidget(makeInfoCard(QString("USB %1").arg(cnt), desc.left(70), page));
            }
        }
    }, 6));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createCamerasSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    const QStringList cams = QDir("/dev").entryList({"video*"}, QDir::System | QDir::Files);
    if (cams.isEmpty()) {
        vl->addWidget(makeInfoCard("Verbonden camera's", "Geen camera gevonden", page));
    } else {
        QStringList shown;
        for (const QString &c : cams) {
            QFile nameFile("/sys/class/video4linux/" + c + "/name");
            QString name = nameFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(nameFile.readAll()).trimmed() : QString();
            if (name.isEmpty())
                name = "Camera";
            if (shown.contains(name))
                continue; // one webcam often has several video nodes
            shown << name;
            vl->addWidget(makeInfoCard(name, "Verbonden", page));
        }
    }
    vl->addWidget(makeNavRow("camera", "Camera testen", "Opent de app Camera met een voorbeeld", page, [] {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {"--app=camera", "--standalone"});
    }));
    vl->addWidget(makeSectionLabel("Privacy", page));
    vl->addWidget(SystemTools::cameraBlockCard(page));
    vl->addWidget(makeNavRow("clock", "Recent gebruik", "Welke apps de camera of microfoon hebben gebruikt", page,
        [this] { pushSubpage("Recent gebruik", SystemTools::privacyLogPage()); }));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createEthernetSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(makeAsyncRows(page, "ip", {"-4", "-o", "addr", "show"}, [page](QVBoxLayout *rows, const QString &out) {
        if (out.isEmpty()) {
            rows->addWidget(makeInfoCard("Ethernet", "Niet verbonden", page));
        } else {
            int wired = 0;
            for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
                const auto parts = ln.simplified().split(' ');
                if (parts.size() < 4 || (!parts[1].startsWith('e') && !parts[1].startsWith("wl")))
                    continue; // loopback, VPN and the networks of virtual machines
                const QString name = parts[1].startsWith("wl") ? QString("Wifi") : ++wired == 1 ? QString("Ethernet") : QString("Ethernet %1").arg(wired);
                auto *card = makeInfoCard(name, "IP-adres " + parts[3].section('/', 0, 0), page);
                card->setToolTip(parts[1]);
                rows->addWidget(card);
            }
        }
    }, 6));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createProxySubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QSettings cfg("Arento", "ArentoOS");
    auto *card = new QWidget(page);
    card->setObjectName("card");
    auto *cl = new QHBoxLayout(card);
    cl->setContentsMargins(16, 12, 16, 12);
    auto *ed = new QLineEdit(cfg.value("network/proxy").toString(), card);
    ed->setObjectName("inlineSearch");
    ed->setPlaceholderText("proxy.voorbeeld.be:8080");
    auto *saveBtn = new QPushButton("Opslaan", card);
    saveBtn->setObjectName("actionBtn");
    auto *status = new QLabel(card);
    status->setObjectName("cardMuted");
    connect(saveBtn, &QPushButton::clicked, this, [ed, status] {
        if (SysBackends::applySystemProxy(ed->text())) {
            // The shell launches new apps: update its environment too when Settings is a separate process
            status->setText(ed->text().trimmed().isEmpty()
                ? "Proxy uitgeschakeld. Open apps moeten opnieuw worden gestart."
                : "Proxy ingesteld voor nieuwe apps en bij de volgende aanmelding.");
            if (AppProcess::isAppProcess()) {
                ShellIpc::sendSetting("proxyApply", {QStringLiteral("1")}, status, [status](bool accepted) {
                    if (!accepted)
                        status->setText("Proxy opgeslagen, maar niet direct toegepast in de shell. Meld u opnieuw aan.");
                });
            }
        } else
            status->setText("Ongeldig adres. Gebruik host:poort, bijvoorbeeld proxy.voorbeeld.be:8080.");
    });
    cl->addWidget(new QLabel("HTTP Proxy:", card));
    cl->addWidget(ed, 1);
    cl->addWidget(saveBtn);
    vl->addWidget(card);
    vl->addWidget(status);
    vl->addWidget(AccessSettings::proxyScriptCard(page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createFontsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    vl->addWidget(SettingsExtra::fontInstallCard(page));
    const QStringList fams = QFontDatabase::families();
    vl->addWidget(makeInfoCard("Aantal geïnstalleerde lettertypen", QString::number(fams.size()), page));
    for (int i = 0; i < qMin(20, fams.size()); ++i) {
        auto *card = new QWidget(page);
        card->setObjectName("card");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(16, 10, 16, 10);
        auto *nm = new QLabel(fams[i], card);
        nm->setObjectName("cardTitle");
        auto *sample = new QLabel("Arento OS — 1234567890", card);
        QFont f(fams[i], 11);
        sample->setFont(f);
        hl->addWidget(nm);
        hl->addStretch();
        hl->addWidget(sample);
        vl->addWidget(card);
    }
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createStartupAppsSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(6);

    const QList<Autostart::Entry> items = Autostart::entries();
    if (items.isEmpty())
        vl->addWidget(makeInfoCard("Opstart-apps", "Geen opstart-apps gevonden", page));
    for (const Autostart::Entry &item : items) {
        vl->addWidget(makeToggleRow("power", item.name, "Start automatisch als je je aanmeldt", item.enabled, m_dark, page,
                                    [id = item.id](bool enable) { Autostart::setEnabled(id, enable); }));
    }
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createTextSizeSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QSettings cfg("Arento", "ArentoOS");
    const int initPct = cfg.value("accessibility/textPct", 100).toInt();
    auto *card = new QWidget(page);
    card->setObjectName("card");
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    auto *preview = new QLabel("Voorbeeldtekst — Arento OS tekstgrootte", card);
    auto *lbl = new QLabel(QString("Tekstgrootte: %1%").arg(initPct), card);
    lbl->setObjectName("cardTitle");
    auto *slider = new QSlider(Qt::Horizontal, card);
    slider->setRange(100, 150);
    slider->setSingleStep(10);
    slider->setValue(initPct);
    auto *applyBtn = new QPushButton("Toepassen", card);
    applyBtn->setObjectName("actionBtn");
    applyBtn->setFixedWidth(130);
    connect(slider, &QSlider::valueChanged, this, [lbl, preview](int v) {
        lbl->setText(QString("Tekstgrootte: %1%").arg(v));
        QFont f = preview->font();
        f.setPointSizeF(10.0 * v / 100.0);
        preview->setFont(f);
    });
    connect(applyBtn, &QPushButton::clicked, this, [slider] {
        const int v = slider->value();
        QSettings("Arento", "ArentoOS").setValue("accessibility/textPct", v);
        QFont f = QApplication::font();
        f.setPointSizeF(10.0 * v / 100.0);
        QApplication::setFont(f);
        // Settings in its own process: also resize the text in the shell
        if (AppProcess::isAppProcess())
            ShellIpc::sendSetting("textScale", {QString::number(v)});
    });
    cl->addWidget(preview);
    cl->addWidget(lbl);
    cl->addWidget(slider);
    cl->addWidget(applyBtn);
    vl->addWidget(card);
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::makeAccountHeader(QWidget *parent, int pictureSize)
{
    // Big account picture, full name, account kind (and Beheerder), as on Windows' Accounts pages
    auto *w = new QWidget(parent);
    w->setObjectName("accountHeader");
    auto *hl = new QHBoxLayout(w);
    hl->setContentsMargins(4, 8, 4, 12);
    hl->setSpacing(18);
    auto *pic = new QLabel(w);
    pic->setObjectName("accountHeaderPicture");
    pic->setFixedSize(pictureSize, pictureSize);
    pic->setPixmap(UserAccount::avatar(pictureSize, m_dark));
    pic->setStyleSheet("background: transparent; border: none;");
    QString kinds = UserAccount::accountTypeLabel();
    if (UserAccount::isAdministrator())
        kinds += QStringLiteral("<br>Beheerder");
    auto *txt = new QLabel(QString("<span style='font-size:18px;font-weight:600;'>%1</span><br>"
                                   "<span style='color:#71717a;'>%2</span>")
                               .arg(UserAccount::displayName().toHtmlEscaped(), kinds), w);
    txt->setObjectName("accountHeaderName");
    txt->setStyleSheet("background: transparent; border: none;");
    hl->addWidget(pic);
    hl->addWidget(txt, 1);
    return w;
}

QWidget *SettingsApp::createUserInfoSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    vl->addWidget(makeAccountHeader(page, 120));

    // "Uw foto aanpassen" like Windows: pick a picture from files
    auto *photoCard = new QWidget(page);
    photoCard->setObjectName("card");
    auto *phl = new QHBoxLayout(photoCard);
    phl->setContentsMargins(16, 12, 16, 12);
    auto *photoLbl = new QLabel("<b>Een foto kiezen</b>", photoCard);
    auto *browseBtn = new QPushButton("Bladeren naar bestanden", photoCard);
    browseBtn->setObjectName("secondaryBtn");
    browseBtn->setAccessibleName("Bladeren naar bestanden");
    connect(browseBtn, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, "Een foto kiezen",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
            "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.gif *.webp)");
        if (file.isEmpty()) return;
        QString err;
        if (!UserAccount::setPicture(file, &err))
            QMessageBox::warning(this, "Accountfoto", err);
        refreshAccountPicture(); // sidebar and the big pictures on this page, in place
    });
    phl->addWidget(photoLbl, 1);
    phl->addWidget(browseBtn);
    vl->addWidget(makeSectionLabel("Uw foto aanpassen", page));
    vl->addWidget(photoCard);

    vl->addWidget(makeSectionLabel("Accountgegevens", page));
    vl->addWidget(makeInfoCard("Gebruikersnaam", UserAccount::userName(), page));
    vl->addWidget(makeInfoCard("Gebruikersmap", QDir::homePath(), page));
    // Same account data as the account header (not the possibly stale groups of this session)
    const bool isAdmin = UserAccount::isAdministrator();
    vl->addWidget(makeInfoCard("Accounttype", isAdmin ? QStringLiteral("Administrator") : QStringLiteral("Standaardgebruiker"), page));
    vl->addWidget(SettingsExtra::passwordCard(page));
    vl->addWidget(SettingsExtra::dynamicLockCard(page));
    vl->addStretch();
    return page;
}

QWidget *SettingsApp::createOtherUsersSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(8);

    auto *addBtn = new QPushButton("+ Nieuwe gebruiker toevoegen", page);
    addBtn->setObjectName("actionBtn");
    addBtn->setFixedWidth(320);
    connect(addBtn, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString uname = QInputDialog::getText(this, "Gebruiker aanmaken", "Gebruikersnaam (kleine letters):", QLineEdit::Normal, "", &ok);
        if (!ok || uname.trimmed().isEmpty()) return;
        if (!SysBackends::isValidUserName(uname.trimmed())) {
            QMessageBox::warning(this, "Ongeldige gebruikersnaam",
                                 "Begin met een kleine letter of '_' en gebruik daarna alleen kleine letters, cijfers, '_' en '-' (max. 32 tekens).");
            return;
        }
        SysBackends::createSystemUser(uname.trimmed(), uname.trimmed(), false, this);
    });
    vl->addWidget(addBtn);


    // AccountsService is asked on a worker thread: the user list appears when it has answered
    auto *accHost = new QWidget(page);
    auto *accBox = new QVBoxLayout(accHost);
    accBox->setContentsMargins(0, 0, 0, 0);
    accBox->setSpacing(8);
    vl->addWidget(accHost);
    vl->addWidget(AccessSettings::otherPeopleCards(page));
    runBackground<QList<SysBackends::SystemUser>>(accHost, [] { return SysBackends::listAccountsServiceUsers(); },
        [this, accHost, accBox](const QList<SysBackends::SystemUser> &accUsers) {
        if (!accUsers.isEmpty()) {
            for (const auto &u : accUsers) {
                auto *card = new QWidget(accHost);
                card->setObjectName("card");
                auto *cl = new QHBoxLayout(card);
                cl->setContentsMargins(14, 10, 14, 10);
                cl->addWidget(new QLabel(QString("<b>%1</b> (%2)<br><span style='color:#71717a;font-size:11px;'>%3</span>")
                    .arg(u.realName.toHtmlEscaped(), u.userName.toHtmlEscaped(), u.isAdmin ? "Beheerder" : "Standaardgebruiker"), card), 1);
                auto *picBtn = new QPushButton("Profielfoto...", card);
                picBtn->setObjectName("secondaryBtn");
                connect(picBtn, &QPushButton::clicked, this, [this, obj = u.objectPath] {
                    const QString f = QFileDialog::getOpenFileName(this, "Profielfoto kiezen", QDir::homePath(), "Afbeeldingen (*.png *.jpg *.jpeg)");
                    if (!f.isEmpty()) SysBackends::setUserProfileIcon(obj, f);
                });
                cl->addWidget(picBtn);
                accBox->addWidget(card);
            }
        } else {
            QFile f("/etc/passwd");
            if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                for (const QString &ln : QString::fromUtf8(f.readAll()).split('\n', Qt::SkipEmptyParts)) {
                    const auto cols = ln.split(':');
                    if (cols.size() >= 6) {
                        const int uid = cols[2].toInt();
                        if (uid >= 1000 && uid < 65534)
                            accBox->addWidget(makeInfoCard(cols[0], QString("UID %1  •  %2").arg(uid).arg(cols[5]), accHost));
                    }
                }
            }
        }
    });
    vl->addStretch();
    return page;
}

void SettingsApp::changeEvent(QEvent *event)
{
    if (event && event->type() == QEvent::LanguageChange) {
        const auto &lm = SystemDepth::LanguageManager::instance();
        setWindowTitle(lm.translate("settings.title"));
        if (m_titleLabel)
            m_titleLabel->setText(windowTitle());
        if (m_search)
            m_search->setPlaceholderText(lm.translate("settings.search"));
        if (m_nav && m_nav->count() >= 12) {
            static const char *const keys[] = {"nav.home", "nav.system", "nav.bluetooth", "nav.network",
                                               "nav.personalization", "nav.apps", "nav.accounts", "nav.time",
                                               "nav.gaming", "nav.accessibility", "nav.privacy", "nav.update"};
            for (int i = 0; i < 12; ++i)
                m_nav->item(i)->setText(lm.translate(QString::fromLatin1(keys[i])));
        }
    }
    QWidget::changeEvent(event);
}

QWidget *SettingsApp::createLockScreenSubpage()
{
    auto *page = new QWidget;
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    QWidget *background = makeInfoCard("Achtergrond", "", page);
    auto *backgroundName = background->findChild<QLabel *>("cardVal");
    auto showBackground = [backgroundName] {
        const QString own = QSettings("Arento", "ArentoOS").value("lockscreen/wallpaper").toString();
        backgroundName->setTextFormat(Qt::PlainText);
        backgroundName->setText(own.isEmpty() ? QString("Zelfde als het bureaublad")
                                : QFileInfo::exists(own) ? QFileInfo(own).fileName()
                                                         : QString("Afbeelding niet gevonden, bureaubladachtergrond wordt gebruikt"));
    };
    showBackground();
    vl->addWidget(background);
    auto *backgroundRow = new QHBoxLayout();
    auto *pictureBtn = new QPushButton("Afbeelding kiezen...", page);
    pictureBtn->setObjectName("actionBtn");
    connect(pictureBtn, &QPushButton::clicked, this, [this, showBackground] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString path = QFileDialog::getOpenFileName(this, "Kies een afbeelding", dir, "Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp)");
        if (path.isEmpty())
            return;
        QSettings("Arento", "ArentoOS").setValue("lockscreen/wallpaper", path);
        showBackground();
    });
    auto *sameBtn = new QPushButton("Zelfde als het bureaublad", page);
    sameBtn->setObjectName("secondaryBtn");
    connect(sameBtn, &QPushButton::clicked, page, [showBackground] {
        QSettings("Arento", "ArentoOS").remove("lockscreen/wallpaper");
        showBackground();
    });
    backgroundRow->addWidget(pictureBtn);
    backgroundRow->addWidget(sameBtn);
    backgroundRow->addStretch();
    vl->addLayout(backgroundRow);
    vl->addWidget(ShellExtras::lockScreenCards(page));
    vl->addWidget(ShellExtras::screenSaverCard(page));
    auto *btnRow = new QHBoxLayout();
    auto *lockBtn = new QPushButton("Nu vergrendelen (Win + L)", page);
    lockBtn->setObjectName("actionBtn");
    connect(lockBtn, &QPushButton::clicked, this, &SettingsApp::lockRequested);
    auto *pinBtn = new QPushButton("Pincode beheren...", page);
    pinBtn->setObjectName("secondaryBtn");
    connect(pinBtn, &QPushButton::clicked, this, [this] { pushSubpage("Aanmeldingsopties", createSignInOptionsSubpage()); });
    btnRow->addWidget(lockBtn);
    btnRow->addWidget(pinBtn);
    btnRow->addStretch();
    vl->addLayout(btnRow);
    vl->addStretch();
    return page;
}

// ============================================================================
// Sticky keys (Plaktoetsen) via the XKB extension. Kept at the very end of the
// file so the X11 macros (None, Bool, Status, Success...) cannot clash with Qt.
// ============================================================================
#include <X11/XKBlib.h>

static bool x11StickyKeysEnabled()
{
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return QSettings("Arento", "ArentoOS").value("accessibility/stickyKeys", false).toBool();
    bool on = false;
    XkbDescPtr desc = XkbGetMap(dpy, 0, XkbUseCoreKbd);
    if (desc) {
        if (XkbGetControls(dpy, XkbAllControlsMask, desc) == Success && desc->ctrls)
            on = (desc->ctrls->enabled_ctrls & XkbStickyKeysMask) != 0;
        XkbFreeKeyboard(desc, 0, True);
    }
    XCloseDisplay(dpy);
    return on;
}

static bool x11SetStickyKeys(bool on)
{
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return false;
    const bool ok = XkbChangeEnabledControls(dpy, XkbUseCoreKbd, XkbStickyKeysMask, on ? XkbStickyKeysMask : 0);
    XFlush(dpy);
    XCloseDisplay(dpy);
    return ok;
}
