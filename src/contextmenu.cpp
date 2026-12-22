#include "contextmenu.h"

#include "fluentchrome.h"
#include "fluentfont.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QMenu>
#include <QPointer>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>

namespace {

QColor inkColor()
{
    return FluentChrome::isDarkTheme() ? QColor("#ffffff") : QColor("#1a1a1a");
}

QIcon glyphIcon(const QString &glyph)
{
    return glyph.isEmpty() ? QIcon() : FluentFont::icon(glyph, 16, inkColor());
}

// Shift+F10 inside a Windows 11 menu opens "Meer opties weergeven"
class ShowMoreKeyFilter : public QObject
{
public:
    ShowMoreKeyFilter(QMenu *menu, QAction *more) : QObject(menu), m_more(more) {}

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(e);
            if (ke->key() == Qt::Key_F10 && ke->modifiers().testFlag(Qt::ShiftModifier) && m_more) {
                m_more->trigger();
                return true;
            }
        }
        return false;
    }

private:
    QPointer<QAction> m_more;
};

// Keyboard access to the command bar: arrow onto the bar (or Tab), then Left/Right picks a
// button and Enter/Space runs it, like the icon row in Windows 11's menu.
class CommandBarKeys : public QObject
{
public:
    CommandBarKeys(QMenu *menu, QWidgetAction *bar, const QList<QToolButton *> &buttons)
        : QObject(menu), m_menu(menu), m_bar(bar), m_buttons(buttons)
    {
        QObject::connect(menu, &QMenu::hovered, this, [this](QAction *a) {
            if (a == m_bar) {
                if (m_current < 0)
                    move(+1);
                else
                    focusCurrent();
            } else if (m_current >= 0) {
                m_current = -1;
                if (m_menu)
                    m_menu->setFocus();
                refresh();
            }
        });
    }

    int current() const { return m_current; }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() != QEvent::KeyPress || !m_menu || m_menu->activeAction() != m_bar)
            return false;
        auto *ke = static_cast<QKeyEvent *>(e);
        switch (ke->key()) {
        case Qt::Key_Left:
            move(-1);
            return true;
        case Qt::Key_Right:
            move(+1);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Space:
            if (m_current >= 0 && m_current < m_buttons.size() && m_buttons.at(m_current)
                && m_buttons.at(m_current)->isEnabled())
                m_buttons.at(m_current)->click();
            return true;
        default:
            return false;
        }
    }

private:
    void move(int step)
    {
        const int n = int(m_buttons.size());
        if (n == 0)
            return;
        int i = m_current;
        for (int tries = 0; tries < n; ++tries) {
            i = (i < 0) ? (step > 0 ? 0 : n - 1) : (i + step + n) % n;
            if (m_buttons.at(i) && m_buttons.at(i)->isEnabled()) {
                m_current = i;
                break;
            }
        }
        focusCurrent();
    }
    void focusCurrent()
    {
        if (m_current >= 0 && m_current < m_buttons.size() && m_buttons.at(m_current))
            m_buttons.at(m_current)->setFocus(Qt::TabFocusReason);
        refresh();
    }
    void refresh()
    {
        for (int i = 0; i < m_buttons.size(); ++i) {
            if (!m_buttons.at(i))
                continue;
            m_buttons.at(i)->setProperty("kbCurrent", i == m_current);
            m_buttons.at(i)->style()->unpolish(m_buttons.at(i));
            m_buttons.at(i)->style()->polish(m_buttons.at(i));
        }
    }

    QPointer<QMenu> m_menu;
    QWidgetAction *m_bar;
    QList<QToolButton *> m_buttons;
    int m_current = -1;
};

} // namespace

namespace ContextMenu {

QMenu *create(QWidget *parent)
{
    auto *menu = new QMenu(parent);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->setObjectName(QStringLiteral("win11ContextMenu"));
    menu->setToolTipsVisible(true);
    return menu;
}

QWidget *addCommandBar(QMenu *menu, const QList<Command> &commands)
{
    auto *bar = new QWidget(menu);
    bar->setObjectName(QStringLiteral("contextCommandBar"));
    bar->setAttribute(Qt::WA_TranslucentBackground);
    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(4, 2, 4, 2);
    hl->setSpacing(2);
    const bool dark = FluentChrome::isDarkTheme();
    const QString qss = QString(
        "QToolButton { background: transparent; border: none; border-radius: 4px; }"
        "QToolButton:hover, QToolButton[kbCurrent=\"true\"] { background: %1; }"
        "QToolButton:pressed { background: %2; }"
        "QToolButton:disabled { background: transparent; }")
        .arg(dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,14)", dark ? "rgba(255,255,255,12)" : "rgba(0,0,0,8)");
    QPointer<QMenu> guard(menu);
    QList<QToolButton *> buttons;
    for (const Command &c : commands) {
        auto *b = new QToolButton(bar);
        b->setIcon(glyphIcon(c.glyph));
        b->setIconSize(QSize(16, 16));
        b->setFixedSize(36, 32);
        b->setToolTip(c.tip);
        b->setAccessibleName(c.tip);
        b->setStyleSheet(qss);
        b->setEnabled(c.enabled);
        b->setFocusPolicy(Qt::TabFocus);
        QObject::connect(b, &QToolButton::clicked, bar, [guard, run = c.run] {
            if (guard)
                guard->close();
            if (run)
                QTimer::singleShot(0, qApp, run);
        });
        hl->addWidget(b);
        buttons << b;
    }
    hl->addStretch();
    auto *wa = new QWidgetAction(menu);
    wa->setDefaultWidget(bar);
    wa->setObjectName(QStringLiteral("contextCommandBarAction"));
    auto *keys = new CommandBarKeys(menu, wa, buttons);
    menu->installEventFilter(keys);
    for (QToolButton *b : buttons)
        b->installEventFilter(keys);
    // Bar first, then a separator, then whatever the menu already had
    const QList<QAction *> existing = menu->actions();
    QAction *first = existing.isEmpty() ? nullptr : existing.first();
    menu->insertAction(first, wa);
    menu->insertSeparator(first);
    return bar;
}

QAction *addItem(QMenu *menu, const QString &glyph, const QString &text, std::function<void()> run,
                 const QString &shortcut)
{
    const QString label = shortcut.isEmpty() ? text : text + QLatin1Char('\t') + shortcut;
    QAction *a = menu->addAction(glyphIcon(glyph), label);
    if (run)
        QObject::connect(a, &QAction::triggered, menu, [run] { run(); });
    return a;
}

QMenu *addSubmenu(QMenu *menu, const QString &glyph, const QString &text)
{
    QMenu *sub = menu->addMenu(glyphIcon(glyph), text);
    sub->setObjectName(QStringLiteral("win11ContextSubmenu"));
    return sub;
}

QAction *addChoice(QMenu *menu, const QString &text, bool checked, std::function<void()> run)
{
    auto *group = menu->findChild<QActionGroup *>(QStringLiteral("choiceGroup"), Qt::FindDirectChildrenOnly);
    if (!group) {
        group = new QActionGroup(menu);
        group->setObjectName(QStringLiteral("choiceGroup"));
        group->setExclusive(true);
    }
    QAction *a = menu->addAction(text);
    a->setCheckable(true);
    a->setChecked(checked);
    group->addAction(a);
    if (run)
        QObject::connect(a, &QAction::triggered, menu, [run] { run(); });
    return a;
}

QMenu *showClassic(QWidget *parent, const QPoint &globalPos, const std::function<void(QMenu *)> &fillClassic)
{
    auto *classic = new QMenu(parent);
    classic->setAttribute(Qt::WA_DeleteOnClose);
    classic->setObjectName(QStringLiteral("classicContextMenu"));
    if (fillClassic)
        fillClassic(classic);
    classic->popup(globalPos);
    return classic;
}

QAction *addShowMoreOptions(QMenu *menu, std::function<void(QMenu *)> fillClassic)
{
    QAction *more = addItem(menu, QStringLiteral("more"), QStringLiteral("Meer opties weergeven"), nullptr,
                            QStringLiteral("Shift+F10"));
    more->setObjectName(QStringLiteral("showMoreOptions"));
    QPointer<QMenu> guard(menu);
    QWidget *parent = menu->parentWidget();
    QObject::connect(more, &QAction::triggered, menu, [guard, parent, fillClassic] {
        const QPoint at = guard ? guard->pos() : QPoint();
        if (guard)
            guard->close();
        QPointer<QWidget> p(parent);
        QTimer::singleShot(0, qApp, [p, at, fillClassic] { showClassic(p.data(), at, fillClassic); });
    });
    // Also from submenus (Beeld, Sorteren op, ...): a focused submenu gets the key itself
    auto *keys = new ShowMoreKeyFilter(menu, more);
    menu->installEventFilter(keys);
    for (QMenu *sub : menu->findChildren<QMenu *>())
        sub->installEventFilter(keys);
    return more;
}

bool classicRequested()
{
    return QApplication::keyboardModifiers().testFlag(Qt::ShiftModifier);
}

QString shortcutOf(const QAction *action)
{
    if (!action)
        return {};
    const QString t = action->text();
    const int tab = t.indexOf(QLatin1Char('\t'));
    return tab < 0 ? QString() : t.mid(tab + 1);
}

QString labelOf(const QAction *action)
{
    if (!action)
        return {};
    QString t = action->text();
    const int tab = t.indexOf(QLatin1Char('\t'));
    if (tab >= 0)
        t.truncate(tab);
    return t.remove(QLatin1Char('&'));
}

QWidget *commandBarOf(const QMenu *menu)
{
    if (!menu)
        return nullptr;
    for (QAction *a : menu->actions()) {
        if (auto *wa = qobject_cast<QWidgetAction *>(a)) {
            if (wa->defaultWidget() && wa->defaultWidget()->objectName() == QLatin1String("contextCommandBar"))
                return wa->defaultWidget();
        }
    }
    return nullptr;
}

} // namespace ContextMenu

namespace DesktopView {

QDir::SortFlags sortFlags(const QString &key)
{
    QDir::SortFlags f = QDir::DirsFirst | QDir::IgnoreCase;
    if (key == QLatin1String("size"))
        return f | QDir::Size;
    if (key == QLatin1String("type"))
        return f | QDir::Type;
    if (key == QLatin1String("date"))
        return f | QDir::Time;
    return f | QDir::Name;
}

int iconSize(const QString &key)
{
    if (key == QLatin1String("large"))
        return 64;
    if (key == QLatin1String("small"))
        return 32;
    return 48;
}

QMenu *buildMenu(QWidget *parent, const QString &sizeKey, const QString &sortKey, bool iconsShown,
                 const MenuHandlers &h)
{
    QMenu *menu = ContextMenu::create(parent);
    QMenu *view = ContextMenu::addSubmenu(menu, QStringLiteral("view"), QStringLiteral("Weergave"));
    auto size = [h](const QString &k) { return [h, k] { if (h.setIconSize) h.setIconSize(k); }; };
    ContextMenu::addChoice(view, QStringLiteral("Grote pictogrammen"), sizeKey == QLatin1String("large"), size(QStringLiteral("large")));
    ContextMenu::addChoice(view, QStringLiteral("Normale pictogrammen"), sizeKey == QLatin1String("medium"), size(QStringLiteral("medium")));
    ContextMenu::addChoice(view, QStringLiteral("Kleine pictogrammen"), sizeKey == QLatin1String("small"), size(QStringLiteral("small")));
    view->addSeparator();
    const auto toggle = [view](const QString &text, bool on, const std::function<void(bool)> &changed) {
        if (!changed)
            return;
        QAction *a = view->addAction(text);
        a->setCheckable(true);
        a->setChecked(on);
        QObject::connect(a, &QAction::toggled, view, changed);
    };
    toggle(QStringLiteral("Pictogrammen automatisch schikken"), h.autoArrange, h.setAutoArrange);
    toggle(QStringLiteral("Pictogrammen uitlijnen op raster"), h.alignToGrid, h.setAlignToGrid);
    view->addSeparator();
    QAction *showIcons = view->addAction(QStringLiteral("Bureaubladpictogrammen weergeven"));
    showIcons->setCheckable(true);
    showIcons->setChecked(iconsShown);
    QObject::connect(showIcons, &QAction::toggled, view, [h](bool on) { if (h.showIcons) h.showIcons(on); });

    QMenu *sort = ContextMenu::addSubmenu(menu, QStringLiteral("sort"), QStringLiteral("Sorteren op"));
    auto sortBy = [h](const QString &k) { return [h, k] { if (h.setSort) h.setSort(k); }; };
    ContextMenu::addChoice(sort, QStringLiteral("Naam"), sortKey == QLatin1String("name"), sortBy(QStringLiteral("name")));
    ContextMenu::addChoice(sort, QStringLiteral("Grootte"), sortKey == QLatin1String("size"), sortBy(QStringLiteral("size")));
    ContextMenu::addChoice(sort, QStringLiteral("Itemtype"), sortKey == QLatin1String("type"), sortBy(QStringLiteral("type")));
    ContextMenu::addChoice(sort, QStringLiteral("Datum gewijzigd"), sortKey == QLatin1String("date"), sortBy(QStringLiteral("date")));

    ContextMenu::addItem(menu, QStringLiteral("refresh"), QStringLiteral("Vernieuwen"), h.refresh);
    if (h.paste)
        ContextMenu::addItem(menu, QStringLiteral("paste"), QStringLiteral("Plakken"), h.paste, QStringLiteral("Ctrl+V"));
    if (h.nextBackground)
        ContextMenu::addItem(menu, QStringLiteral("next"), QStringLiteral("Volgende bureaubladachtergrond"), h.nextBackground);
    menu->addSeparator();
    QMenu *nw = ContextMenu::addSubmenu(menu, QStringLiteral("add"), QStringLiteral("Nieuw"));
    ContextMenu::addItem(nw, QStringLiteral("folder"), QStringLiteral("Map"), h.newFolder);
    ContextMenu::addItem(nw, QStringLiteral("link"), QStringLiteral("Snelkoppeling"), h.newShortcut);
    nw->addSeparator();
    for (const NewFile::Kind &kind : NewFile::kinds())
        ContextMenu::addItem(nw, kind.icon, kind.label, [h, kind] { if (h.newFile) h.newFile(kind); });
    menu->addSeparator();
    ContextMenu::addItem(menu, QStringLiteral("display"), QStringLiteral("Beeldscherminstellingen"), h.displaySettings);
    ContextMenu::addItem(menu, QStringLiteral("brush"), QStringLiteral("Persoonlijke instellingen"), h.personalization);
    menu->addSeparator();
    ContextMenu::addItem(menu, QStringLiteral("terminal"), QStringLiteral("Openen in Terminal"), h.openTerminal);
    menu->addSeparator();
    ContextMenu::addShowMoreOptions(menu, h.fillClassic);
    return menu;
}

} // namespace DesktopView
