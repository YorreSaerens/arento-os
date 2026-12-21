#pragma once
#include <QWidget>
#include <QColor>
#include <QIcon>
#include <QPoint>
#include <QRect>
#include <QElapsedTimer>
#include <QPointer>
#include <functional>
#include "acrylic.h"

class QLabel;
class QPushButton;
class QTimer;
class QTabWidget;

class WinWindow : public QWidget
{
    Q_OBJECT
public:
    enum SnapZone {
        SnapNone,
        SnapLeft,
        SnapRight,
        SnapLeftTwoThirds,
        SnapRightOneThird,
        SnapTopLeft,
        SnapTopRight,
        SnapBottomLeft,
        SnapBottomRight,
        SnapLeftThird,
        SnapCenterThird,
        SnapRightThird
    };

    explicit WinWindow(int id, const QString &title, QWidget *content, QWidget *parent = nullptr);
    ~WinWindow() override;

    int id() const { return m_id; }
    QString title() const;
    QWidget *contentWidget() const { return m_content; }
    void setTitleBarContent(QWidget *customWidget);
    // Undo setTitleBarContent() after its widget was taken back (title, icon, bar and button sizes)
    void clearTitleBarContent();
    void setTitle(const QString &title);
    // 16 px app icon left of the title (Windows 11). Windows opened by the shell pick it up
    // automatically from their "arentoAppId" property, standalone apps from the app icon.
    void setTitleIcon(const QIcon &icon);
    QIcon titleIcon() const { return m_titleIcon; }
    // Neutral Windows 11 Mica colours of the title bar and the client area (light/dark, active/inactive)
    QColor titleBarColor() const;
    QColor clientAreaColor() const;
    static constexpr int kTitleBarHeight = 32;
    static constexpr int kCaptionButtonWidth = 46;
    void setActive(bool active);
    // Keyboard focus: give the content (preferably its text editor/input) focus, restoring the last
    // focused child when the window is re-activated.
    void focusContent();
    void rememberFocus();
    bool isActiveWindowState() const { return m_active; }
    void setDarkTheme(bool dark);
    void setMaterial(Acrylic::Material mat);
    Acrylic::Material material() const { return m_material; }
    bool isMaximizedState() const { return m_maximized; }
    SnapZone snapZone() const { return m_snapZone; }
    int effectiveCornerRadius() const { return (m_maximized || m_snapZone != SnapNone) ? 0 : 8; }
    bool shouldShowShadow() const { return !m_maximized && !m_standalone; }
    // Top-level window of an app in its own process (`arento --app=<id>`): same Windows 11
    // title bar, but moving/resizing/maximizing goes through the window manager.
    void setStandalone(bool on);
    bool isStandalone() const { return m_standalone; }
    void toggleMaximize();
    // Back to the free size from a maximized or snapped window
    void restoreNormal();
    void snapTo(SnapZone zone, bool emitSignal = true);
    QRect snapRectFor(SnapZone zone) const;
    void updateWorkArea(const QRect &workArea);

    // 60fps smooth window animations (150ms scale 0.96 -> 1.0 + fade & exact taskbar-icon minimize)
    static QRect computeScaleRect(const QRect &base, qreal factor);
    static QRect computeDpiRescaledRect(const QRect &currentGeom, qreal fromScale, qreal toScale);
    void animateOpen();
    void animateClose(std::function<void()> onFinished);
    void animateMinimizeTo(const QRect &taskbarRect);
    void animateRestoreFrom(const QRect &taskbarRect);
    void animateDpiTransition(qreal fromScale, qreal toScale);

    // Compositor-level Picture-in-Picture (PiP) & Window-to-Window Tabbing
    void togglePictureInPicture(const QRect &workArea);
    bool isPictureInPicture() const { return m_pipMode; }
    void addTabbedContent(const QString &tabTitle, QWidget *otherContent);
    int tabCount() const;
    bool canCloseAllContent();
    // Closes the merged tab that holds child; false when the window is not merged
    bool closeHostTab(QWidget *child);
    void setOnAllDesktops(bool sticky) { m_onAllDesktops = sticky; }
    bool isOnAllDesktops() const { return m_onAllDesktops; }

signals:
    void activated(int id);
    void minimizeRequested(int id);
    void closeRequested(int id);
    void titleChanged(int id, const QString &title);
    void snapped(int id, WinWindow::SnapZone zone);
    void dragMoved(int id, const QPoint &desktopPos);
    void dragFinished(int id, const QPoint &desktopPos, bool *handled);
    void aeroShakeTriggered(int id);
    void pipToggled(int id, bool enabled);
    void allDesktopsToggled(int id);
    void tabMergeRequested(int id);

protected:
    bool event(QEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *e) override;
    void moveEvent(QMoveEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void closeEvent(QCloseEvent *e) override;

private:
    enum ResizeEdge {
        EdgeNone   = 0,
        EdgeLeft   = 1,
        EdgeRight  = 2,
        EdgeTop    = 4,
        EdgeBottom = 8
    };

    void applyStyle();
    void applyTitleIcon(const QIcon &icon);
    void paintCaptionButton(QPushButton *btn);
    QColor titleTextColor() const;
    void syncElevationShadow();
    void settleOpaque();
    int hitTestEdges(const QPoint &localPos) const;
    void updateCursorForEdges(int edges);
    void showSnapFlyout();
    void hideSnapFlyout();

    int m_id;
    QWidget *m_titleBar;
    QLabel *m_titleLabel;
    QPushButton *m_minBtn;
    QPushButton *m_maxBtn;
    QPushButton *m_closeBtn;
    QWidget *m_content;
    QWidget *m_snapFlyout = nullptr;
    QTimer *m_snapHideTimer = nullptr;

    bool m_active = true;
    bool m_dark = false;
    Acrylic::Material m_material = Acrylic::Material::Mica;
    bool m_maximized = false;
    bool m_dragging = false;
    int m_resizeEdges = EdgeNone;
    QPoint m_dragOffset;
    QPoint m_resizeStartGlobal;
    QRect m_resizeStartGeom;
    QRect m_normalGeometry;
    QRect m_preMinimizeGeom;
    QRect m_prePipGeom;
    QRect m_workArea;
    SnapZone m_snapZone = SnapNone;
    QTabWidget *m_tabContainer = nullptr;
    qreal m_lastDpr = 0.0;
    bool m_pipMode = false;
    bool m_onAllDesktops = false;

    // Aero Shake detector
    int m_lastDragX = 0;
    int m_lastShakeDir = 0;
    int m_shakeReversals = 0;
    QElapsedTimer m_shakeTimer;
    bool m_closing = false;
    quint64 m_animSeq = 0; // bumped by every open/close/minimize/restore animation
    bool m_standalone = false;
    bool m_pendingSystemMove = false;
    QPointer<QWidget> m_lastFocus;
    QLabel *m_iconLabel = nullptr;
    QIcon m_titleIcon;
    bool m_explicitIcon = false;      // set via setTitleIcon(): never replaced automatically
    bool m_customTitleContent = false; // setTitleBarContent() (Explorer tabs, Settings header)
};
