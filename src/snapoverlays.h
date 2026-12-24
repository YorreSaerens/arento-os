#pragma once
#include <QWidget>
#include <QList>
#include <QPair>
#include <QRect>
#include <QPixmap>
#include <QPointer>
#include <QPropertyAnimation>
#include <QRectF>
#include "winwindow.h"

class QScrollArea;

// One zone of a snap layout, as a fraction (0..1) of the layout tile.
struct SnapLayoutZone {
    QRectF frac;
    WinWindow::SnapZone zone;
};

// The six Windows 11 snap layouts shown by the maximise-button flyout and the drag-to-top
// snap bar: 50/50, 66/33, 33/33/33, 50 + 25/25, four quadrants, 25/25 + 50.
const QList<QList<SnapLayoutZone>> &snapLayoutTemplates();

// Zone rects of every template laid into the given tile rects (one per template), with a
// gap of `gap` px between neighbouring zones.
struct SnapLayoutTile {
    QRect rect;
    WinWindow::SnapZone zone;
    int group;
};
QList<SnapLayoutTile> layoutSnapZones(const QList<QRect> &groupRects, int gap);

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
    Q_PROPERTY(qreal reveal READ reveal WRITE setReveal)
public:
    explicit SnapPreviewOverlay(QWidget *parent = nullptr);
    void showAt(const QRect &targetRect);
    void hidePreview();
    qreal reveal() const { return m_reveal; }
    void setReveal(qreal r) { m_reveal = r; update(); }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    qreal m_reveal = 1.0;
    QPointer<QPropertyAnimation> m_revealAnim;
};

// Windows 11 top-of-screen snap bar with the six layouts (slides down when dragging near the top edge)
class SnapBarOverlay : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(qreal reveal READ reveal WRITE setReveal)
public:
    explicit SnapBarOverlay(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showAnimated(int desktopWidth);
    void showInteractive(int desktopWidth);
    void hideAnimated();
    WinWindow::SnapZone hitTest(const QPoint &desktopPos);
    WinWindow::SnapZone hoveredZone() const { return m_hoveredZone; }
    int layoutGroupCount() const { return int(m_groups.size()); }
    QList<SnapLayoutTile> tiles() const { return m_tiles; }
    qreal reveal() const { return m_reveal; }
    void setReveal(qreal r) { m_reveal = r; update(); }

signals:
    void zoneClicked(WinWindow::SnapZone zone);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    // Win+Z: a digit picks the layout, a second one the place in it
    void keyPressEvent(QKeyEvent *e) override;
    void hideEvent(QHideEvent *e) override;

private:
    void rebuildTiles();

    bool m_numbers = false;
    int m_pickedGroup = -1;
    QList<QRect> m_groups;
    QList<SnapLayoutTile> m_tiles;
    WinWindow::SnapZone m_hoveredZone = WinWindow::SnapNone;
    int m_hoveredGroup = -1;
    bool m_dark = false;
    bool m_visibleState = false;
    qreal m_reveal = 1.0;
    QPointer<QPropertyAnimation> m_revealAnim;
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

    int cardCount() const;

signals:
    void candidateChosen(int winId, WinWindow::SnapZone targetZone);
    void externalCandidateChosen(unsigned long xid, WinWindow::SnapZone targetZone);
    void dismissed();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void choose(int index);
    void moveSelection(int delta);

    QList<SnapAssistCandidate> m_candidates;
    QList<QWidget *> m_cards;
    // Cards live in a transparent scroll area: on a small zone they do not all fit
    QScrollArea *m_scroll = nullptr;
    int m_sel = 0;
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
    Q_PROPERTY(qreal reveal READ reveal WRITE setReveal)
public:
    explicit ExternalSnapFlyout(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void showForWindow(unsigned long targetXid, const QRect &windowGeom);
    unsigned long targetXid() const { return m_targetXid; }
    static QRect maximizeButtonHitRect(const QRect &windowGeom);
    int layoutGroupCount() const { return int(m_groups.size()); }
    QList<SnapLayoutTile> tiles() const { return m_tiles; }
    WinWindow::SnapZone hoveredZone() const { return m_hovered; }
    qreal reveal() const { return m_reveal; }
    void setReveal(qreal r) { m_reveal = r; update(); }

signals:
    void zoneSelected(unsigned long targetXid, WinWindow::SnapZone zone);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    void rebuildTiles();

    QList<QRect> m_groups;
    QList<SnapLayoutTile> m_tiles;
    unsigned long m_targetXid = 0;
    WinWindow::SnapZone m_hovered = WinWindow::SnapNone;
    int m_hoveredGroup = -1;
    bool m_dark = false;
    qreal m_reveal = 1.0;
};

// A visible window as the floating snap divider sees it
struct SnapStackWindow {
    QRect geometry; // same coordinates as the split line
    int side = 0;   // -1 left member of the pair, +1 right member, 0 unrelated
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
    bool isDragging() const { return m_dragging; }
    // Whether a handle floating above app windows may show: both members of the pair are the
    // two front-most windows and still meet at splitX. topToBottom lists the visible windows.
    static bool pairIsFrontmost(const QList<SnapStackWindow> &topToBottom, int splitX);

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
