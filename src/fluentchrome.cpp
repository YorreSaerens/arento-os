#include "fluentchrome.h"
#include "acrylic.h"
#include "theme.h"
#include <QApplication>
#include <QDialog>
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
#include <QSettings>

namespace {

bool g_darkTheme = false;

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
        if (event->type() == QEvent::Polish) {
            // QMenu::popup()/exec(), QDialog::exec() and sizeHint() polish the widget before its
            // native window exists: the only moment window flags and
            // WA_TranslucentBackground (ARGB visual on X11) can still be set.
            if (auto *menu = qobject_cast<QMenu *>(watched))
                FluentChrome::decorateMenu(menu, g_darkTheme);
            else if (auto *dlg = qobject_cast<QDialog *>(watched))
                FluentChrome::decorateDialog(dlg, g_darkTheme);
        } else if (event->type() == QEvent::Show) {
            if (auto *menu = qobject_cast<QMenu *>(watched)) {
                // Safe this late: decorateMenu() never touches the flags of a
                // menu whose window already exists.
                FluentChrome::decorateMenu(menu, g_darkTheme);
                // The X window exists now: (re)publish the blur hints with the
                // menu's current size.
                if (menu->testAttribute(Qt::WA_TranslucentBackground))
                    Acrylic::enableCompositorBlur(menu, 8);
            } else if (auto *dlg = qobject_cast<QDialog *>(watched)) {
                FluentChrome::decorateDialog(dlg, g_darkTheme);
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
    g_darkTheme = dark;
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
    }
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
