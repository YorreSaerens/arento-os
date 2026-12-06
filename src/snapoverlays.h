#pragma once
#include <QWidget>
#include <QList>
#include <QPair>
#include <QRect>
#include <QPixmap>
#include "winwindow.h"

struct SnapAssistCandidate {
    int winId = -1;
    QString title;
    QPixmap thumbnail;
    unsigned long externalXid = 0; // Non-zero for external X11 apps (Firefox, Steam, VS Code, etc.)
};

// Translucent blue Fluent glass preview showing where a dragged window will snap
class SnapPreviewOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapPreviewOverlay(QWidget *parent = nullptr);
    void showAt(const QRect &targetRect);
    void hidePreview();

protected:
    void paintEvent(QPaintEvent *e) override;
};

// Windows 11 Top-of-Screen 5-layout Snap Bar (slides down when dragging near top edge)
class SnapBarOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapBarOverlay(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showAnimated(int desktopWidth);
    void showInteractive(int desktopWidth);
    void hideAnimated();
    WinWindow::SnapZone hitTest(const QPoint &desktopPos);
    WinWindow::SnapZone hoveredZone() const { return m_hoveredZone; }

signals:
    void zoneClicked(WinWindow::SnapZone zone);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    struct ZoneTile {
        QRect rect;
        WinWindow::SnapZone zone;
    };
    void rebuildTiles();

    QList<ZoneTile> m_tiles;
    WinWindow::SnapZone m_hoveredZone = WinWindow::SnapNone;
    bool m_dark = false;
    bool m_visibleState = false;
};

// Windows 11 Snap Assist: thumbnail picker in the remaining screen zone after snapping
class SnapAssistOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnapAssistOverlay(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void present(const QRect &zoneRect, WinWindow::SnapZone targetZone,
                 const QList<SnapAssistCandidate> &candidates);

signals:
    void candidateChosen(int winId, WinWindow::SnapZone targetZone);
    void externalCandidateChosen(unsigned long xid, WinWindow::SnapZone targetZone);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    WinWindow::SnapZone m_targetZone = WinWindow::SnapNone;
    bool m_dark = false;
};

// Sleek Virtual Desktop indicator HUD pill during horizontal desktop transitions
class DesktopSwitchHud : public QWidget
{
    Q_OBJECT
public:
    explicit DesktopSwitchHud(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showDesktopIndex(int current, int total, const QSize &desktopSize);

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    int m_current = 0;
    int m_total = 2;
    bool m_dark = false;
    QTimer *m_hideTimer = nullptr;
};

// Windows 11 Maximize-Button Hover Snap Layouts Flyout for external X11 apps (Firefox, Steam, VS Code, Electron)
class ExternalSnapFlyout : public QWidget
{
    Q_OBJECT
public:
    explicit ExternalSnapFlyout(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showForWindow(unsigned long targetXid, const QRect &windowGeom);
    unsigned long targetXid() const { return m_targetXid; }
    static QRect maximizeButtonHitRect(const QRect &windowGeom);

signals:
    void zoneSelected(unsigned long targetXid, WinWindow::SnapZone zone);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    struct Tile { QRect rect; WinWindow::SnapZone zone; };
    void rebuildTiles();

    QList<Tile> m_tiles;
    unsigned long m_targetXid = 0;
    WinWindow::SnapZone m_hovered = WinWindow::SnapNone;
    bool m_dark = false;
};

// Draggable shared vertical edge handle between 2 side-by-side snapped windows (e.g. 60/40 -> 70/30)
class SnapDividerHandle : public QWidget
{
    Q_OBJECT
public:
    explicit SnapDividerHandle(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void attachToSplit(const QRect &workArea, double initialRatio = 0.5);
    void detach();
    double splitRatio() const { return m_ratio; }
    static QPair<QRect, QRect> computeSplitRects(const QRect &workArea, double ratio);

signals:
    void splitRatioChanged(double ratio);

protected:
    void paintEvent(QPaintEvent *e) override;
    void enterEvent(QEnterEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    void repositionHandle();

    QRect m_workArea;
    double m_ratio = 0.5;
    bool m_dark = false;
    bool m_hovered = false;
    bool m_dragging = false;
};
