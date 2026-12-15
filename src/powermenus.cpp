#include "powermenus.h"

#include "fluentchrome.h"
#include "fluentfont.h"
#include "taskview.h"
#include "icons.h"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QSettings>
#include <QToolButton>
#include <QAbstractButton>
#include <QVBoxLayout>

// ---------------------------------------------------------------- Win+X

namespace WinXMenu {

QList<Entry> entries()
{
    return {
        {QStringLiteral("Geïnstalleerde a&pps"),       QStringLiteral("installedapps")},
        {QStringLiteral("&Energiebeheer"),             QStringLiteral("power")},
        {QStringLiteral("&Logboeken"),                 QStringLiteral("eventviewer")},
        {QStringLiteral("S&ysteem"),                   QStringLiteral("system")},
        {QStringLiteral("Appa&raatbeheer"),            QStringLiteral("devicemanager")},
        {QStringLiteral("&Netwerkverbindingen"),       QStringLiteral("network")},
        {QStringLiteral("Schij&fbeheer"),              QStringLiteral("disks")},
        {QStringLiteral("&Computerbeheer"),            QStringLiteral("computermgmt")},
        {QStringLiteral("&Terminal"),                  QStringLiteral("terminal"), true},
        {QStringLiteral("Terminal (&Admin)"),          QStringLiteral("terminaladmin")},
        {QStringLiteral("Taa&kbeheer"),                QStringLiteral("taskmgr"), true},
        {QStringLiteral("&Instellingen"),              QStringLiteral("settings")},
        {QStringLiteral("&Verkenner"),                 QStringLiteral("explorer")},
        {QStringLiteral("&Zoeken"),                    QStringLiteral("search")},
        {QStringLiteral("&Uitvoeren"),                 QStringLiteral("run")},
        {QStringLiteral("Afsluiten of af&melden"),     QStringLiteral("powermenu"), true},
        {QStringLiteral("&Bureaublad"),                QStringLiteral("desktop")},
    };
}

QList<Entry> powerEntries()
{
    return {
        {QStringLiteral("Af&melden"),          QStringLiteral("signout")},
        {QStringLiteral("&Slaapstand"),        QStringLiteral("sleep")},
        {QStringLiteral("&Afsluiten"),         QStringLiteral("shutdown")},
        {QStringLiteral("&Opnieuw opstarten"), QStringLiteral("restart")},
    };
}

QMenu *build(QWidget *parent, bool dark, const std::function<void(const QString &)> &onAction)
{
    auto *menu = new QMenu(parent);
    menu->setObjectName(QStringLiteral("winXMenu"));
    // Windows 11 context-menu look: rounded card, roomy rows, accent-free hover
    menu->setStyleSheet(QString(
        "QMenu { background: %1; color: %2; border: 1px solid %3; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 6px 28px 6px 14px; border-radius: 4px; margin: 0 2px; }"
        "QMenu::item:selected { background: %4; color: %2; }"
        "QMenu::separator { height: 1px; background: %3; margin: 4px 0; }"
        "QMenu::right-arrow { width: 10px; height: 10px; }")
        .arg(dark ? "#2c2c2c" : "#f9f9f9", dark ? "#ffffff" : "#1a1a1a",
             dark ? "#3d3d3d" : "#e5e5e5", dark ? "#383838" : "#ececec"));

    for (const Entry &e : entries()) {
        if (e.separatorBefore)
            menu->addSeparator();
        if (e.action == QLatin1String("powermenu")) {
            QMenu *sub = menu->addMenu(e.label);
            sub->setObjectName(QStringLiteral("winXPowerMenu"));
            sub->setStyleSheet(menu->styleSheet());
            for (const Entry &p : powerEntries())
                sub->addAction(p.label, menu, [onAction, a = p.action] { onAction(a); });
            continue;
        }
        QAction *act = menu->addAction(e.label, menu, [onAction, a = e.action] { onAction(a); });
        act->setData(e.action);
    }
    return menu;
}

QPoint popupPosition(const QRect &startButton, const QSize &menuSize, const QRect &screen)
{
    int x = startButton.left();
    int y = startButton.top() - menuSize.height() - 4;
    x = qBound(screen.left(), x, qMax(screen.left(), screen.right() + 1 - menuSize.width()));
    y = qBound(screen.top(), y, qMax(screen.top(), screen.bottom() + 1 - menuSize.height()));
    return {x, y};
}

} // namespace WinXMenu

QMap<int, int> remapDesktopsAfterClose(const QMap<int, int> &windowDesktop, int closed)
{
    QMap<int, int> out;
    for (auto it = windowDesktop.cbegin(); it != windowDesktop.cend(); ++it) {
        int d = it.value();
        if (d == closed)
            d = qMax(0, closed - 1);
        else if (d > closed)
            d -= 1;
        out.insert(it.key(), d);
    }
    return out;
}

// ---------------------------------------------------------------- Shutdown dialog

QList<ShutdownDialog::Option> ShutdownDialog::options()
{
    return {
        {QStringLiteral("switchuser"), QStringLiteral("Gebruiker wisselen"),
         QStringLiteral("Uw apps blijven open terwijl iemand anders zich aanmeldt.")},
        {QStringLiteral("signout"), QStringLiteral("Afmelden"),
         QStringLiteral("Sluit al uw apps en meldt u af.")},
        {QStringLiteral("sleep"), QStringLiteral("Slaapstand"),
         QStringLiteral("De computer blijft aan, maar gebruikt weinig energie. Apps blijven open, zodat u "
                        "meteen verder kunt waar u was gebleven.")},
        {QStringLiteral("shutdown"), QStringLiteral("Afsluiten"),
         QStringLiteral("Sluit alle apps en zet de computer uit.")},
        {QStringLiteral("restart"), QStringLiteral("Opnieuw opstarten"),
         QStringLiteral("Sluit alle apps, zet de computer uit en start hem daarna weer op.")},
    };
}

QString ShutdownDialog::defaultAction()
{
    const QString last = QSettings("Arento", "ArentoOS").value("power/lastShutdownChoice").toString();
    for (const Option &o : options()) {
        if (o.action == last)
            return last;
    }
    return QStringLiteral("shutdown");
}

ShutdownDialog::ShutdownDialog(QWidget *parent)
    : QDialog(parent)
{
    setObjectName(QStringLiteral("shutdownDialog"));
    setWindowTitle(QStringLiteral("Arento OS afsluiten"));
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setWindowFlag(Qt::WindowStaysOnTopHint, true);
    setFixedWidth(420);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // Banner: logo + product name, like the classic dialog's header strip
    auto *banner = new QWidget(this);
    banner->setObjectName(QStringLiteral("shutdownBanner"));
    banner->setFixedHeight(76);
    banner->setStyleSheet(QStringLiteral("#shutdownBanner { background: qlineargradient(x1:0, y1:0, x2:1, y2:0, "
                                         "stop:0 #003e92, stop:1 #0067c0); }"));
    auto *bl = new QHBoxLayout(banner);
    bl->setContentsMargins(24, 0, 24, 0);
    bl->setSpacing(14);
    auto *logo = new QLabel(banner);
    logo->setPixmap(WinIcons::startLogo(34).pixmap(34, 34));
    auto *brand = new QLabel(QStringLiteral("Arento OS"), banner);
    brand->setStyleSheet(QStringLiteral("color: white; font-size: 24px; font-weight: 300;"));
    bl->addWidget(logo);
    bl->addWidget(brand);
    bl->addStretch();
    root->addWidget(banner);

    auto *body = new QWidget(this);
    auto *vl = new QVBoxLayout(body);
    vl->setContentsMargins(24, 20, 24, 16);
    vl->setSpacing(10);
    auto *q = new QLabel(QStringLiteral("Wat wilt u dat de computer doet?"), body);
    vl->addWidget(q);

    m_combo = new QComboBox(body);
    m_combo->setObjectName(QStringLiteral("shutdownChoice"));
    for (const Option &o : options())
        m_combo->addItem(o.label, o.action);
    q->setBuddy(m_combo);
    vl->addWidget(m_combo);

    m_desc = new QLabel(body);
    m_desc->setObjectName(QStringLiteral("shutdownDescription"));
    m_desc->setWordWrap(true);
    m_desc->setMinimumHeight(40);
    m_desc->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    vl->addWidget(m_desc);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, body);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("Annuleren"));
    for (QAbstractButton *b : buttons->buttons()) {
        b->setIcon(QIcon()); // Windows dialog buttons are text-only (no theme stock icons)
        b->setMinimumWidth(88);
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    vl->addSpacing(6);
    vl->addWidget(buttons);
    root->addWidget(body);

    connect(m_combo, &QComboBox::currentIndexChanged, this, [this] { updateDescription(); });
    setSelectedAction(defaultAction());
    updateDescription();
    m_combo->setFocus();
    // Fluent title bar now, while there is no native window yet: decorating on the first Show
    // changes the window flags of a created window, which leaves it mapped but never painted.
    FluentChrome::decorateDialog(this, FluentChrome::isDarkTheme());
}

QString ShutdownDialog::selectedAction() const
{
    return m_combo->currentData().toString();
}

void ShutdownDialog::setSelectedAction(const QString &action)
{
    const int idx = m_combo->findData(action);
    if (idx >= 0)
        m_combo->setCurrentIndex(idx);
}

QString ShutdownDialog::descriptionText() const
{
    return m_desc->text();
}

void ShutdownDialog::updateDescription()
{
    const QString act = selectedAction();
    for (const Option &o : options()) {
        if (o.action == act) {
            m_desc->setText(o.description);
            return;
        }
    }
    m_desc->clear();
}

void ShutdownDialog::accept()
{
    const QString act = selectedAction();
    QSettings("Arento", "ArentoOS").setValue("power/lastShutdownChoice", act);
    QDialog::accept();
    emit actionChosen(act);
}

// ---------------------------------------------------------------- Ctrl+Alt+Del

QList<SecurityScreen::Option> SecurityScreen::options()
{
    return {
        {QStringLiteral("lock"),       QStringLiteral("Vergrendelen")},
        {QStringLiteral("switchuser"), QStringLiteral("Gebruiker wisselen")},
        {QStringLiteral("signout"),    QStringLiteral("Afmelden")},
        {QStringLiteral("password"),   QStringLiteral("Wachtwoord wijzigen")},
        {QStringLiteral("taskmgr"),    QStringLiteral("Taakbeheer")},
    };
}

SecurityScreen::SecurityScreen(QWidget *parent)
    : QWidget(parent, Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                          | Qt::X11BypassWindowManagerHint)
{
    setObjectName(QStringLiteral("securityScreen"));
    setAttribute(Qt::WA_TranslucentBackground, false);
    setFocusPolicy(Qt::StrongFocus);

    const QString linkQss = QStringLiteral(
        "QPushButton { color: white; background: transparent; border: 2px solid transparent; border-radius: 4px; "
        "  font-size: 17px; padding: 6px 10px; text-align: left; }"
        "QPushButton:hover { background: rgba(255,255,255,24); }"
        "QPushButton:pressed { background: rgba(255,255,255,14); }"
        "QPushButton:focus { border-color: white; }");

    m_column = new QWidget(this);
    auto *vl = new QVBoxLayout(m_column);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(4);
    for (const Option &o : options()) {
        auto *b = new QPushButton(o.label, m_column);
        b->setObjectName(QStringLiteral("secOption_") + o.action);
        b->setStyleSheet(linkQss);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::StrongFocus);
        connect(b, &QPushButton::clicked, this, [this, a = o.action] { choose(a); });
        vl->addWidget(b);
        m_buttons << b;
    }
    vl->addSpacing(28);
    m_cancel = new QPushButton(QStringLiteral("Annuleren"), m_column);
    m_cancel->setObjectName(QStringLiteral("secCancel"));
    m_cancel->setFixedSize(120, 34);
    m_cancel->setCursor(Qt::PointingHandCursor);
    m_cancel->setStyleSheet(QStringLiteral(
        "QPushButton { color: white; background: rgba(255,255,255,36); border: 2px solid transparent; "
        "  border-radius: 4px; font-size: 14px; }"
        "QPushButton:hover { background: rgba(255,255,255,56); }"
        "QPushButton:focus { border-color: white; }"));
    connect(m_cancel, &QPushButton::clicked, this, [this] { dismiss(); emit cancelled(); });
    vl->addWidget(m_cancel, 0, Qt::AlignLeft);
    m_column->adjustSize();

    auto makeCorner = [this](const QString &glyph, const QString &tip) {
        auto *t = new QToolButton(this);
        t->setIcon(FluentFont::icon(glyph, 22, Qt::white));
        t->setIconSize(QSize(22, 22));
        t->setFixedSize(44, 44);
        t->setToolTip(tip);
        t->setAccessibleName(tip);
        t->setCursor(Qt::PointingHandCursor);
        t->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; border: 2px solid transparent; border-radius: 4px; }"
            "QToolButton:hover { background: rgba(255,255,255,28); }"
            "QToolButton:focus { border-color: white; }"
            "QToolButton::menu-indicator { image: none; }"));
        return t;
    };
    m_network = makeCorner(QStringLiteral("wifi"), QStringLiteral("Netwerk"));
    m_access = makeCorner(QStringLiteral("accessibility"), QStringLiteral("Toegankelijkheid"));
    m_power = makeCorner(QStringLiteral("power"), QStringLiteral("Energie"));
    m_network->setEnabled(false); // status only, like Windows when offline settings are unavailable here
    connect(m_access, &QToolButton::clicked, this, [this] { choose(QStringLiteral("accessibility")); });

    auto *powerMenu = new QMenu(m_power);
    powerMenu->setStyleSheet(QStringLiteral(
        "QMenu { background: #2c2c2c; color: white; border: 1px solid #3d3d3d; border-radius: 8px; padding: 4px; }"
        "QMenu::item { padding: 7px 22px; border-radius: 4px; }"
        "QMenu::item:selected { background: #3d3d3d; }"));
    powerMenu->addAction(QStringLiteral("Slaapstand"), this, [this] { choose(QStringLiteral("sleep")); });
    powerMenu->addAction(QStringLiteral("Afsluiten"), this, [this] { choose(QStringLiteral("shutdown")); });
    powerMenu->addAction(QStringLiteral("Opnieuw opstarten"), this, [this] { choose(QStringLiteral("restart")); });
    m_power->setMenu(powerMenu);
    m_power->setPopupMode(QToolButton::InstantPopup);
}

void SecurityScreen::open(const QRect &screen)
{
    if (!isVisible())
        m_backdrop = blurredScreenBackdrop(screen);
    setGeometry(screen);
    show();
    raise();
    activateWindow();
    grabKeyboard();
    if (!m_buttons.isEmpty())
        m_buttons.first()->setFocus(Qt::OtherFocusReason);
}

void SecurityScreen::dismiss()
{
    releaseKeyboard();
    hide();
    m_backdrop = QPixmap();
}

int SecurityScreen::focusedIndex() const
{
    QWidget *f = focusWidget();
    for (int i = 0; i < m_buttons.size(); ++i) {
        if (m_buttons.at(i) == f)
            return i;
    }
    if (f == m_cancel)
        return m_buttons.size();
    return -1;
}

void SecurityScreen::choose(const QString &action)
{
    dismiss();
    emit actionRequested(action);
}

void SecurityScreen::moveFocus(int delta, bool withCorners)
{
    QList<QWidget *> order;
    for (auto *b : m_buttons)
        order << b;
    order << m_cancel;
    // Tab also reaches the corner buttons (network is disabled: status only)
    if (withCorners && m_access)
        order << m_access;
    if (withCorners && m_power)
        order << m_power;
    int idx = int(order.indexOf(focusWidget()));
    idx = idx < 0 ? 0 : (idx + delta + order.size()) % order.size();
    order.at(idx)->setFocus(Qt::TabFocusReason);
}

void SecurityScreen::keyPressEvent(QKeyEvent *e)
{
    switch (e->key()) {
    case Qt::Key_Escape:
        dismiss();
        emit cancelled();
        return;
    case Qt::Key_Up:
    case Qt::Key_Backtab:
        moveFocus(-1, e->key() == Qt::Key_Backtab);
        return;
    case Qt::Key_Down:
    case Qt::Key_Tab:
        moveFocus(+1, e->key() == Qt::Key_Tab);
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (m_power && focusWidget() == m_power) {
            releaseKeyboard(); // otherwise the arrow keys never reach the menu
            m_power->showMenu();
            if (isVisible())
                grabKeyboard();
            return;
        }
        if (auto *b = qobject_cast<QAbstractButton *>(focusWidget())) {
            b->click();
            return;
        }
        break;
    default:
        break;
    }
    QWidget::keyPressEvent(e);
}

void SecurityScreen::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_column->adjustSize();
    // Option column sits slightly left of center, vertically centered (Windows 11 layout)
    const QSize cs = m_column->sizeHint();
    m_column->setGeometry((width() - cs.width()) / 2, (height() - cs.height()) / 2, cs.width(), cs.height());
    const int y = height() - 44 - 24;
    m_power->move(width() - 44 - 24, y);
    m_access->move(width() - 2 * 44 - 32, y);
    m_network->move(width() - 3 * 44 - 40, y);
}

void SecurityScreen::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (!m_backdrop.isNull())
        p.drawPixmap(rect(), m_backdrop);
    else
        p.fillRect(rect(), QColor(0, 62, 146));
    // Deep blue-grey wash, like the secure-desktop backdrop
    p.fillRect(rect(), QColor(12, 28, 52, 200));
}
