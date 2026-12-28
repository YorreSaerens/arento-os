#include "fluentchrome.h"
#include "acrylic.h"
#include "theme.h"
#include <QApplication>
#include <QDialog>
#include <QMessageBox>
#include <QMenu>
#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QEvent>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleOption>
#include <QAction>
#include <QSettings>
#include <QAbstractButton>
#include <QPixmap>
#include <QPolygonF>
#include <QIcon>
#include <QRegularExpression>
#include <utility>

namespace {

bool g_darkTheme = false;

// Text colours that were chosen for a light window, and the same colour for a dark one
struct InkPair { const char *light; const char *dark; };
constexpr InkPair kInks[] = {
    {"#71717a", "#a9a9b1"}, {"#52525b", "#b9b9c1"}, {"#64748b", "#a3b1c5"},
    {"#0067c0", "#62cbfe"}, {"#16a34a", "#5fd08a"}, {"#dc2626", "#ff9a98"},
};

QString inkFor(QString text, bool dark)
{
    for (const InkPair &ink : kInks) {
        const QString from = QLatin1String(dark ? ink.light : ink.dark), to = QLatin1String(dark ? ink.dark : ink.light);
        if (text.contains(from)) // "color:", not "background-color:"
            text.replace(QRegularExpression("(?<![-\\w])color:\\s*" + from), "color: " + to);
    }
    return text;
}

// Qt draws the icons of a message box in the style of Windows 95
QPixmap messageIcon(QMessageBox::Icon icon, const QColor &accent)
{
    const ArentoTheme::Tokens theme = ArentoTheme::tokens(false); // the same amber and red in both themes
    QPixmap pm(64, 64);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    const bool warning = icon == QMessageBox::Warning;
    const QColor fill = warning ? theme.warning : icon == QMessageBox::Critical ? theme.danger : accent;
    const QColor ink = fill.lightness() > 140 || warning ? QColor(Qt::black) : QColor(Qt::white);
    p.setPen(QPen(fill, 4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(fill);
    if (warning)
        p.drawPolygon(QPolygonF() << QPointF(16, 5) << QPointF(28, 26) << QPointF(4, 26));
    else
        p.drawEllipse(QRectF(4, 4, 24, 24));
    p.setPen(QPen(ink, 2.4, Qt::SolidLine, Qt::RoundCap));
    if (warning) {
        p.drawLine(QPointF(16, 11), QPointF(16, 18));
        p.drawPoint(QPointF(16, 23));
    } else if (icon == QMessageBox::Critical) {
        p.drawLine(QPointF(12, 12), QPointF(20, 20));
        p.drawLine(QPointF(20, 12), QPointF(12, 20));
    } else if (icon == QMessageBox::Information) {
        p.drawPoint(QPointF(16, 10));
        p.drawLine(QPointF(16, 15), QPointF(16, 22));
    } else {
        QFont f = QApplication::font();
        f.setPixelSize(18);
        f.setBold(true);
        p.setFont(f);
        p.drawText(QRectF(4, 4, 24, 24), Qt::AlignCenter, QStringLiteral("?"));
    }
    return pm;
}

// The media symbols are missing in the interface font, and an emoji font draws them in colour
QIcon mediaIcon(QChar symbol, const QColor &ink)
{
    QPixmap pm(32, 32);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    const auto triangle = [&p](qreal x, qreal w) { p.drawPolygon(QPolygonF() << QPointF(x, 3) << QPointF(x + w, 8) << QPointF(x, 13)); };
    switch (symbol.unicode()) {
    case 0x23EE: // previous
        p.translate(16, 0);
        p.scale(-1, 1);
        [[fallthrough]];
    case 0x23ED: // next
        triangle(3, 8);
        p.drawRect(QRectF(11.5, 3, 1.7, 10));
        break;
    case 0x23EF: // play or pause
        triangle(1.5, 6.5);
        p.drawRect(QRectF(10, 3, 1.7, 10));
        p.drawRect(QRectF(13, 3, 1.7, 10));
        break;
    case 0x23F9: // stop
        p.drawRoundedRect(QRectF(3.5, 3.5, 9, 9), 1, 1);
        break;
    default:
        return {};
    }
    p.end();
    return QIcon(pm);
}

// "Netwerk & internet" on a button: Qt would read the & as "underline the next character"
QString plainAmpersand(QString text)
{
    return text.replace(QLatin1String(" & "), QLatin1String(" && "));
}

// Keeps the original next to the changed sheet, so that a new theme or accent starts from it
void adaptAccent(QWidget *w, bool dark)
{
    QString sheet = w->styleSheet();
    if (sheet.isEmpty())
        return;
    if (w->property("arentoSheetMade").toString() == sheet)
        sheet = w->property("arentoSheetSource").toString();
    else if (!sheet.contains(QLatin1String("#0067c0")) && !sheet.contains(QLatin1String("#60cdff")))
        return;
    const QString made = FluentChrome::accentSheet(sheet, dark, ArentoTheme::tokens(dark).accent);
    if (made == w->styleSheet())
        return;
    w->setProperty("arentoSheetSource", sheet);
    w->setProperty("arentoSheetMade", made);
    w->setStyleSheet(made);
}

void adaptInk(QWidget *w, bool dark)
{
    auto *label = qobject_cast<QLabel *>(w);
    auto *button = qobject_cast<QAbstractButton *>(w);
    if (!label && !button)
        return;
    static const QRegularExpression ownBackground(QStringLiteral("background(-color)?:\\s*+(?!transparent|none|rgba)"));
    const QString sheet = w->styleSheet();
    if (!sheet.isEmpty() && !sheet.contains(ownBackground)) {
        const QString fixed = inkFor(sheet, dark);
        if (fixed != sheet)
            w->setStyleSheet(fixed);
    }
    if (button && button->text().contains(QLatin1String(" & ")))
        button->setText(plainAmpersand(button->text()));
    if (label && label->textFormat() != Qt::PlainText && label->text().contains(QLatin1String("color:"))) {
        const QString fixed = inkFor(label->text(), dark);
        if (fixed != label->text())
            label->setText(fixed);
    }
    if (!button)
        return;
    QChar symbol(button->property("arentoMediaSymbol").toUInt());
    if (symbol.isNull() && button->text().size() == 1) {
        const QChar first = button->text().at(0);
        if (mediaIcon(first, Qt::black).isNull())
            return;
        symbol = first;
        button->setProperty("arentoMediaSymbol", uint(first.unicode()));
        if (button->accessibleName().isEmpty())
            button->setAccessibleName(button->toolTip());
        button->setText(QString());
    }
    if (!symbol.isNull()) {
        const bool onDark = dark || sheet.contains(QLatin1String("color: white"));
        button->setIcon(mediaIcon(symbol, onDark ? QColor("#f3f3f3") : QColor("#1a1a1a")));
        button->setIconSize(QSize(16, 16));
    }
}

void paintSheetBackground(QPainter &p, QWidget *w)
{
    QStyleOption opt;
    opt.initFrom(w);
    w->style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, w);
}

class FluentDialogTitleBar : public QWidget
{
public:
    explicit FluentDialogTitleBar(QDialog *owner, bool dark)
        : QWidget(owner)
        , m_owner(owner)
    {
        setObjectName("arentoFluentTitleBar");
        setFixedHeight(34);

        auto *hl = new QHBoxLayout(this);
        hl->setContentsMargins(12, 0, 0, 0);
        hl->setSpacing(6);

        m_title = new QLabel(owner->windowTitle().isEmpty() ? QStringLiteral("Arento OS") : owner->windowTitle(), this);
        m_title->setObjectName("arentoFluentDlgTitle");
        hl->addWidget(m_title, 1);

        m_closeBtn = new QPushButton(QStringLiteral("\u2715"), this);
        m_closeBtn->setObjectName("arentoFluentDlgClose");
        m_closeBtn->setFixedSize(44, 34);
        m_closeBtn->setFocusPolicy(Qt::NoFocus);
        connect(m_closeBtn, &QPushButton::clicked, owner, &QDialog::reject);
        hl->addWidget(m_closeBtn);

        connect(owner, &QWidget::windowTitleChanged, m_title, &QLabel::setText);
        applyTheme(dark);
    }

    void applyTheme(bool dark)
    {
        // Neutral Windows 11 Mica title bar (same colours as WinWindow), regular 12 px title
        const QString bg = dark ? "#202020" : "#f3f3f3";
        const QString fg = dark ? "#ffffff" : "#1a1a1a";
        const QString border = dark ? "#2b2b2b" : "#e5e5e5";
        setStyleSheet(QString(
            "QWidget#arentoFluentTitleBar { background: %1; border-bottom: 1px solid %2;"
            "  border-top-left-radius: 8px; border-top-right-radius: 8px; }"
            "QLabel#arentoFluentDlgTitle { color: %3; font-size: 12px; font-weight: normal; background: transparent; }"
            "QPushButton#arentoFluentDlgClose { color: %3; background: transparent; border: none;"
            "  border-top-right-radius: 8px; font-size: 12px; }"
            "QPushButton#arentoFluentDlgClose:hover { background: #c42b1c; color: white; }")
            .arg(bg, border, fg));
    }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && m_owner) {
            m_dragging = true;
            m_dragOffset = e->globalPosition().toPoint() - m_owner->frameGeometry().topLeft();
            e->accept();
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_dragging && m_owner && (e->buttons() & Qt::LeftButton)) {
            m_owner->move(e->globalPosition().toPoint() - m_dragOffset);
            e->accept();
        }
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton)
            m_dragging = false;
    }

private:
    QDialog *m_owner = nullptr;
    QLabel *m_title = nullptr;
    QPushButton *m_closeBtn = nullptr;
    bool m_dragging = false;
    QPoint m_dragOffset;
};

class FluentMenuPaintFilter : public QObject
{
public:
    explicit FluentMenuPaintFilter(QMenu *menu) : QObject(menu), m_menu(menu) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_menu && event->type() == QEvent::Paint) {
            QPainter p(m_menu);
            if (!m_menu->testAttribute(Qt::WA_TranslucentBackground)) {
                // Window was created opaque (decorated too late for an ARGB
                // visual): paint the flat Fluent menu colour edge to edge, so
                // the square corners don't show the palette colour.
                p.fillRect(m_menu->rect(), g_darkTheme ? QColor(44, 44, 48) : QColor(249, 249, 251));
            }
            Acrylic::SurfaceOptions opts;
            opts.material = Acrylic::Material::Acrylic;
            opts.radius = 8;
            opts.dark = g_darkTheme;
            opts.active = true;
            opts.tintAlpha = g_darkTheme ? 232 : 240; // Windows 11 menus read as (almost) solid
            Acrylic::paintMaterial(p, m_menu, m_menu->rect(), opts);
            // Let QMenu draw its items & separators on top of the Acrylic glass
            return false;
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QMenu *m_menu = nullptr;
};

class FluentDialogChromeFilter : public QObject
{
public:
    FluentDialogChromeFilter(QDialog *dlg, FluentDialogTitleBar *bar)
        : QObject(dlg), m_dlg(dlg), m_bar(bar) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_dlg && event->type() == QEvent::Paint && m_dlg->testAttribute(Qt::WA_TranslucentBackground)) {
            // Qt skips the style sheet background of a see-through window
            QPainter p(m_dlg);
            paintSheetBackground(p, m_dlg);
        }
        if (watched == m_dlg && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
            if (m_bar) {
                m_bar->setGeometry(1, 1, qMax(100, m_dlg->width() - 2), 34);
                m_bar->raise();
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    QDialog *m_dlg = nullptr;
    FluentDialogTitleBar *m_bar = nullptr;
};

class GlobalFluentChromeFilter : public QObject
{
public:
    explicit GlobalFluentChromeFilter(QObject *parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::ChildAdded) {
            // QDialog::exec() can create the window before the dialog is polished, so choose its
            // kind as soon as the first control is put in it
            if (auto *dlg = qobject_cast<QDialog *>(watched); dlg && dlg->isWindow() && !dlg->testAttribute(Qt::WA_WState_Created)
                && !dlg->testAttribute(Qt::WA_TranslucentBackground)) {
                dlg->overrideWindowFlags(dlg->windowFlags() | Qt::FramelessWindowHint);
                dlg->setAttribute(Qt::WA_TranslucentBackground, true);
            }
        } else if (event->type() == QEvent::Polish) {
            // QMenu::popup()/exec(), QDialog::exec() and sizeHint() polish the widget before its
            // native window exists: the only moment window flags and
            // WA_TranslucentBackground (ARGB visual on X11) can still be set.
            if (auto *menu = qobject_cast<QMenu *>(watched))
                FluentChrome::decorateMenu(menu, g_darkTheme);
            else if (auto *dlg = qobject_cast<QDialog *>(watched))
                FluentChrome::decorateDialog(dlg, g_darkTheme);
            if (auto *w = qobject_cast<QWidget *>(watched))
                adaptAccent(w, g_darkTheme);
        } else if (event->type() == QEvent::StyleChange) {
            // A new sheet on a visible widget, for example after a theme change. Not inside the
            // event: Qt is still walking through the children.
            auto *w = qobject_cast<QWidget *>(watched);
            if (w && !w->styleSheet().isEmpty() && w->property("arentoSheetMade").toString() != w->styleSheet())
                QMetaObject::invokeMethod(w, [w] { adaptAccent(w, g_darkTheme); }, Qt::QueuedConnection);
        } else if (event->type() == QEvent::FocusIn) {
            // The focus ring is for people who use the keyboard. Windows does not draw it for a
            // click or for the first button of a window that just opened.
            if (auto *button = qobject_cast<QAbstractButton *>(watched)) {
                const auto reason = static_cast<QFocusEvent *>(event)->reason();
                const bool quiet = reason != Qt::TabFocusReason && reason != Qt::BacktabFocusReason
                                   && reason != Qt::ShortcutFocusReason;
                if (button->property("quietFocus").toBool() != quiet) {
                    button->setProperty("quietFocus", quiet);
                    button->style()->unpolish(button);
                    button->style()->polish(button);
                }
            }
        } else if (event->type() == QEvent::Show) {
            if (auto *menu = qobject_cast<QMenu *>(watched)) {
                for (QAction *action : menu->actions()) {
                    if (action->text().contains(QLatin1String(" & ")))
                        action->setText(plainAmpersand(action->text()));
                }
                // Safe this late: decorateMenu() never touches the flags of a
                // menu whose window already exists.
                FluentChrome::decorateMenu(menu, g_darkTheme);
                // The X window exists now: (re)publish the blur hints with the
                // menu's current size.
                if (menu->testAttribute(Qt::WA_TranslucentBackground))
                    Acrylic::enableCompositorBlur(menu, 8);
            } else if (auto *dlg = qobject_cast<QDialog *>(watched)) {
                FluentChrome::decorateDialog(dlg, g_darkTheme);
            } else if (auto *w = qobject_cast<QWidget *>(watched)) {
                adaptInk(w, g_darkTheme);
            }
        }
        return QObject::eventFilter(watched, event);
    }
};

GlobalFluentChromeFilter *&globalFilter()
{
    static GlobalFluentChromeFilter *f = nullptr;
    return f;
}

} // namespace

namespace FluentChrome {

void install(QApplication *app)
{
    if (!app) return;
    g_darkTheme = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
    if (!globalFilter()) {
        globalFilter() = new GlobalFluentChromeFilter(app);
        app->installEventFilter(globalFilter());
    }
}

void setDarkTheme(bool dark)
{
    const bool changed = g_darkTheme != dark;
    g_darkTheme = dark;
    if (changed && qApp && globalFilter()) {
        for (QWidget *w : QApplication::allWidgets())
            adaptInk(w, dark);
    }
    // Also without a change of theme: the accent colour can be new
    if (qApp && globalFilter()) {
        for (QWidget *w : QApplication::allWidgets())
            adaptAccent(w, dark);
    }
}

QString accentSheet(const QString &sheet, bool dark, const QColor &accent)
{
    static const QRegularExpression rule("([^{}]*)\\{([^{}]*)\\}");
    // In a light theme, the light blue belongs to a part that is always dark
    static const QRegularExpression lightFill("background(?:-color)?:\\s*#0067c0\\b"), darkFill("background(?:-color)?:\\s*(?:#0067c0|#60cdff)\\b");
    const QRegularExpression &fill = dark ? darkFill : lightFill;
    static const QRegularExpression hoverFill("background(?:-color)?:\\s*(?:#1975c5|#3183ca|#5bbce9|#5ab9e6|#52a6cf)\\b");
    static const QRegularExpression ink("(?<![-\\w])color:\\s*(?:white|black|#ffffff|#000000)\\b");
    static const QRegularExpression lightBorder("(border[-a-z]*:[^;}]*)#0067c0\\b"), darkBorder("(border[-a-z]*:[^;}]*)(?:#0067c0|#60cdff)\\b");
    const QRegularExpression &border = dark ? darkBorder : lightBorder;
    static const QRegularExpression plainHover("^\\s*Q(?:Push|Tool)Button:(?:hover|pressed)\\s*$");
    const QString textOnAccent = accent.lightness() > 140 ? QStringLiteral("#000000") : QStringLiteral("#ffffff");
    const QColor over = dark ? accent.darker(110) : accent.lighter(110);

    const auto body = [&](const QString &selector, QString text) {
        const bool filled = fill.match(text).hasMatch();
        if (plainHover.match(selector).hasMatch() && filled) {
            text.replace(fill, QStringLiteral("background: rgba(128,128,128,50)")).remove(ink);
            return text.remove(QRegularExpression("border(-color)?:[^;]*(?:#0067c0|#60cdff|#38bdf8)\\s*;?"));
        }
        // A coloured banner has texts and buttons of its own in it
        if (selector.contains(QLatin1String("QWidget")) && !selector.contains(QLatin1String("Button")))
            return text;
        // A blue button without text is a colour to pick: that one stays blue
        if (filled && !ink.match(text).hasMatch() && !selector.contains(':'))
            return text;
        if (filled)
            text.replace(fill, "background: " + accent.name()).replace(ink, "color: " + textOnAccent);
        text.replace(hoverFill, "background: " + over.name());
        return text.replace(border, "\\1" + accent.name());
    };
    if (!sheet.contains('{'))
        return body({}, sheet);
    QString out;
    qsizetype at = 0;
    auto it = rule.globalMatch(sheet);
    while (it.hasNext()) {
        const auto m = it.next();
        out += sheet.mid(at, m.capturedStart() - at) + m.captured(1) + '{' + body(m.captured(1), m.captured(2)) + '}';
        at = m.capturedEnd();
    }
    return out + sheet.mid(at);
}

QString dialogButtonQss(bool dark, const QColor &accent)
{
    return QStringLiteral(
        "QDialogButtonBox QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 6px 16px; min-width: 76px; min-height: 18px; }"
        "QDialogButtonBox QPushButton:hover { background: %4; }"
        "QDialogButtonBox QPushButton:default { background: %5; color: %6; border-color: %5; }"
        "QDialogButtonBox QPushButton:disabled { color: %7; }")
        .arg(dark ? "#2d2d2d" : "#fbfbfb", dark ? "#ffffff" : "#1a1a1a", dark ? "#404040" : "#d6d6d6", dark ? "#383838" : "#f3f3f3",
             accent.name(), accent.lightness() > 140 ? "#000000" : "#ffffff", dark ? "#8a8a8a" : "#9a9a9a");
}

QString controlQss(bool dark, const QColor &accent)
{
    // The arrow and the check mark are small pictures: a style sheet can only point at a file
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/arento");
    const auto picture = [&dir](const QString &name, const QPolygonF &line, const QColor &ink) {
        const QString path = dir + '/' + name + ink.name().mid(1) + QStringLiteral(".png");
        if (!QFile::exists(path)) {
            QDir().mkpath(dir);
            QPixmap pm(24, 24);
            pm.fill(Qt::transparent);
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(ink, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(line);
            p.end();
            if (!pm.save(path, "PNG"))
                return QString();
        }
        return path;
    };
    const QString arrow = picture("control-arrow-", QPolygonF() << QPointF(5, 9) << QPointF(12, 16) << QPointF(19, 9), dark ? QColor("#cfcfcf") : QColor("#5f5f5f"));
    const QString check = picture("control-check-", QPolygonF() << QPointF(5, 12) << QPointF(10, 17) << QPointF(19, 7), accent.lightness() > 140 ? QColor("#000000") : QColor("#ffffff"));
    QString qss = QStringLiteral(
        "QSlider:horizontal { min-height: 22px; }"
        "QSlider:vertical { min-width: 22px; }"
        "QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: %2; }"
        "QSlider::groove:vertical { width: 4px; border-radius: 2px; background: %2; }"
        "QSlider::sub-page:horizontal, QSlider::add-page:vertical { border-radius: 2px; background: %1; }"
        "QSlider::sub-page:disabled, QSlider::add-page:vertical:disabled { background: %2; }"
        "QSlider::handle { background: %1; border: 4px solid %3; border-radius: 9px; width: 10px; height: 10px; }"
        "QSlider::handle:horizontal { margin: -7px 0; }"
        "QSlider::handle:vertical { margin: 0 -7px; }"
        "QSlider::handle:disabled { background: %2; }"
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 22px; border: none; background: transparent; }"
        "QCheckBox::indicator, QListView::indicator { width: 16px; height: 16px; border: 1px solid %4; border-radius: 4px; background: %5; }"
        "QCheckBox::indicator:checked, QListView::indicator:checked { background: %1; border-color: %1; }"
        "QCheckBox::indicator:disabled { border-color: %2; }"
        "QCheckBox::indicator:unchecked:hover { border-color: %1; }"
        "QComboBox { background: %6; color: %8; border: 1px solid %7; border-radius: 4px; padding: 5px 8px; min-height: 18px; }"
        "QComboBox:hover { background: %9; }"
        "QComboBox:disabled { color: %2; }"
        "QComboBox:editable { background: %5; }"
        "QComboBox QAbstractItemView { background: %5; color: %8; border: 1px solid %7; outline: none; }"
        "QDialogButtonBox { dialogbuttonbox-buttons-have-icons: 0; }"
        "QPushButton[quietFocus=\"true\"], QToolButton[quietFocus=\"true\"] { outline: none; }"
        "QPushButton#secondaryBtn { background: %6; border: 1px solid %7; border-radius: 4px; padding: 6px 12px; }")
        .arg(accent.name(), dark ? "#8a8a8a" : "#9a9a9a", dark ? "#454545" : "#ffffff", dark ? "#9a9a9a" : "#868686",
             dark ? "#272727" : "#f6f6f6", dark ? "#2d2d2d" : "#fbfbfb", dark ? "#404040" : "#d6d6d6")
        .arg(dark ? "#ffffff" : "#1a1a1a", dark ? "#383838" : "#f3f3f3");
    if (!arrow.isEmpty())
        qss += QStringLiteral("QComboBox::down-arrow { image: url(\"%1\"); width: 12px; height: 12px; }"
                              "QPushButton::menu-indicator { image: url(\"%1\"); width: 12px; height: 12px;"
                              " subcontrol-origin: border; subcontrol-position: center right; right: 6px; }").arg(arrow);
    if (!check.isEmpty())
        qss += QStringLiteral("QCheckBox::indicator:checked, QListView::indicator:checked { image: url(\"%1\"); }").arg(check);
    for (const auto &[icon, name] : {std::pair(QMessageBox::Warning, "warning"), std::pair(QMessageBox::Critical, "critical"),
                                     std::pair(QMessageBox::Information, "information"), std::pair(QMessageBox::Question, "question")}) {
        const QString path = dir + QStringLiteral("/message-%1-%2.png").arg(QLatin1String(name), accent.name().mid(1));
        if (QFile::exists(path) || messageIcon(icon, accent).save(path, "PNG"))
            qss += QStringLiteral("QMessageBox { messagebox-%1-icon: url(\"%2\"); }").arg(QLatin1String(name), path);
    }
    return qss + dialogButtonQss(dark, accent);
}

bool isDarkTheme()
{
    return g_darkTheme;
}

bool isDecorated(const QWidget *w)
{
    return w && w->property("_arento_fluent_decorated").toBool();
}

bool decorateDialog(QDialog *dlg, bool dark)
{
    if (!dlg) return false;
    if (isDecorated(dlg))
        return true;

    dlg->setProperty("_arento_fluent_decorated", true);
    // Strip Openbox / WM server-side titlebar only before native window creation;
    // calling setWindowFlags() on an already-created window hides the dialog mid-Show.
    if (!dlg->testAttribute(Qt::WA_WState_Created) && !(dlg->windowFlags() & Qt::FramelessWindowHint)) {
        dlg->setWindowFlags(dlg->windowFlags() | Qt::FramelessWindowHint);
    }
    if (!dlg->testAttribute(Qt::WA_WState_Created))
        dlg->setAttribute(Qt::WA_TranslucentBackground, true); // or the rounded corners would be black

    // Reserve 34px at the top of the dialog for our Fluent titlebar without breaking QMessageBox/QFileDialog layouts
    QMargins curMargins = dlg->contentsMargins();
    dlg->setContentsMargins(curMargins.left() + 1, curMargins.top() + 35,
                            curMargins.right() + 1, curMargins.bottom() + 1);

    auto *bar = new FluentDialogTitleBar(dlg, dark);
    bar->setGeometry(1, 1, qMax(200, dlg->width() - 2), 34);
    bar->show();
    bar->raise();

    auto *resizeFilter = new FluentDialogChromeFilter(dlg, bar);
    dlg->installEventFilter(resizeFilter);

    const QString border = dark ? "#3f3f48" : "#d0d0d8";
    const QString bg = dark ? "#1c1c20" : "#f5f6f9";
    if (dlg->styleSheet().isEmpty()) {
        dlg->setStyleSheet(QString("QDialog { background: %1; border: 1px solid %2; border-radius: 8px; }")
                               .arg(bg, border));
    } else if (dlg->styleSheet().contains('{')) {
        dlg->setStyleSheet(dlg->styleSheet() + QString("QDialog { border: 1px solid %1; border-radius: 8px; }").arg(border));
    }
    // A style sheet of the window behind it (flat toolbar buttons) also reaches this dialog
    const ArentoTheme::Tokens theme = ArentoTheme::tokens(dark);
    if (dlg->styleSheet().contains('{'))
        dlg->setStyleSheet(dlg->styleSheet() + dialogButtonQss(dark, theme.accent));
    return true;
}

bool decorateMenu(QMenu *menu, bool dark)
{
    if (!menu) return false;
    if (isDecorated(menu))
        return true;

    menu->setProperty("_arento_fluent_decorated", true);

    // Window flags and the ARGB visual can only be chosen before the native
    // window is created. setWindowFlags() on a created window calls
    // setParent(), which hides the widget and recreates its window; done from
    // the menu's Show event (as this used to be) the X window still got mapped
    // while Qt treated the menu as hidden and never painted it: a fully
    // transparent popup under picom (only its shadow), black without it.
    if (!menu->testAttribute(Qt::WA_WState_Created)) {
        const Qt::WindowFlags wanted = menu->windowFlags() | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
        if (wanted != menu->windowFlags())
            menu->setWindowFlags(wanted);
        menu->setAttribute(Qt::WA_TranslucentBackground, true);
        menu->setProperty("_arento_acrylic_blur", true);
        menu->setProperty("_arento_acrylic_radius", 8);
        // The X blur hints need the window: published on Show
        // (GlobalFluentChromeFilter) rather than forcing winId() here.
    } else if (menu->testAttribute(Qt::WA_TranslucentBackground)) {
        Acrylic::enableCompositorBlur(menu, 8);
    }

    const auto t = ArentoTheme::tokens(dark);
    menu->setStyleSheet(QString(
        "QMenu { background: transparent; color: %1; border: none; border-radius: 8px; padding: 6px; }"
        // Windows 11: 32px rows, 16px icons, subtle grey hover (no accent fill), shortcut hint right
        "QMenu::item { padding: 7px 28px 7px 12px; border-radius: 4px; background: transparent; margin: 0 2px; }"
        "QMenu::item:selected { background: %2; color: %1; }"
        "QMenu::item:disabled { color: %3; }"
        "QMenu::icon { padding-left: 12px; }"
        "QMenu::separator { height: 1px; background: %4; margin: 4px 0; }")
        .arg(t.textPrimary.name(), dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,10)",
             dark ? "#8a8a8a" : "#a0a0a0", t.borderSubtle.name()));

    menu->installEventFilter(new FluentMenuPaintFilter(menu));
    return true;
}

QString generateGtkCss(bool dark)
{
    const QString bg      = dark ? "#202024" : "#f3f4f7";
    const QString barBg   = dark ? "#24242a" : "#eceef3";
    const QString fg      = dark ? "#f3f3f3" : "#1a1a1a";
    const QString border  = dark ? "#3a3a44" : "#d2d4dc";
    const QString hover   = dark ? "rgba(255,255,255,0.09)" : "rgba(0,0,0,0.07)";
    const QString accent  = dark ? "#60cdff" : "#0067c0";

    return QString(
        "/* Arento OS Fluent CSD Theme for GTK3 & GTK4 */\n"
        "window.csd, dialog.csd {\n"
        "  border-radius: 8px;\n"
        "  background-color: %1;\n"
        "  color: %3;\n"
        "  border: 1px solid %4;\n"
        "  box-shadow: 0 12px 32px rgba(0, 0, 0, 0.28);\n"
        "}\n"
        "window.csd.maximized, window.csd.tiled, window.csd.fullscreen {\n"
        "  border-radius: 0px;\n"
        "  border: none;\n"
        "  box-shadow: none;\n"
        "}\n"
        "headerbar, .titlebar {\n"
        "  min-height: 36px;\n"
        "  background: %2;\n"
        "  color: %3;\n"
        "  border-bottom: 1px solid %4;\n"
        "  border-top-left-radius: 8px;\n"
        "  border-top-right-radius: 8px;\n"
        "  box-shadow: none;\n"
        "}\n"
        "window.maximized headerbar, window.tiled headerbar {\n"
        "  border-radius: 0px;\n"
        "}\n"
        "headerbar button.titlebutton {\n"
        "  min-width: 32px; min-height: 28px; border-radius: 5px;\n"
        "  background: transparent; border: none;\n"
        "}\n"
        "headerbar button.titlebutton:hover { background: %5; }\n"
        "headerbar button.titlebutton.close:hover { background: #c42b1c; color: #ffffff; }\n"
        "popover.background, menu, .context-menu {\n"
        "  border-radius: 8px;\n"
        "  border: 1px solid %4;\n"
        "  background-color: %2;\n"
        "}\n"
        "selection, *:selected { background-color: %6; }\n")
        .arg(bg, barBg, fg, border, hover, accent);
}

QString generateOpenboxAppRules()
{
    return QStringLiteral(
        "  <!-- Arento Fluent CSD: strip Openbox server-side titlebars on Arento, dialogs & Wine -->\n"
        "  <application class=\"arento\"><decor>no</decor></application>\n"
        "  <application class=\"Arento\"><decor>no</decor></application>\n"
        "  <application type=\"dialog\"><decor>no</decor></application>\n"
        "  <application class=\"*wine*\"><decor>no</decor></application>\n"
        "  <application name=\"*.exe\"><decor>no</decor></application>\n");
}

bool applyWineDecorations(const QString &winePrefix, bool dark)
{
    // An explicit prefix wins, then the WINEPREFIX the desktop itself runs with, then ~/.wine
    const QString envPrefix = qEnvironmentVariable("WINEPREFIX");
    const QString prefix = !winePrefix.isEmpty() ? winePrefix
                         : (!envPrefix.isEmpty() ? envPrefix : (QDir::homePath() + "/.wine"));
    if (!QDir(prefix).exists())
        return false;

    const QString regPath = prefix + "/arento-fluent-csd.reg";
    QSaveFile f(regPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return false;

    const QString winBg = dark ? "32 32 36" : "243 244 247";
    const QString winFg = dark ? "243 243 243" : "26 26 26";
    const QString regContent = QString(
        "Windows Registry Editor Version 5.00\n\n"
        "[HKEY_CURRENT_USER\\Software\\Wine\\X11 Driver]\n"
        "\"Decorated\"=\"N\"\n"
        "\"Managed\"=\"Y\"\n\n"
        "[HKEY_CURRENT_USER\\Control Panel\\Colors]\n"
        "\"Window\"=\"%1\"\n"
        "\"WindowText\"=\"%2\"\n"
        "\"Menu\"=\"%1\"\n"
        "\"MenuText\"=\"%2\"\n")
        .arg(winBg, winFg);
    f.write(regContent.toUtf8());
    if (!f.commit())
        return false;

    if (!QStandardPaths::findExecutable("wine").isEmpty()) {
        // The registry belongs to this prefix, not to the default ~/.wine
        QProcess::startDetached("env", {"WINEPREFIX=" + prefix, "wine", "regedit", "/S", regPath});
    }
    return true;
}

} // namespace FluentChrome
