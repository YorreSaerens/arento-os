#pragma once
#include <QObject>
#include <QPoint>
#include <QSize>

class QEvent;

// Touchpad & Touchscreen Gesture Engine for Arento OS:
//  - 4-finger horizontal swipe with 1:1 finger-following translation between virtual desktops
//  - 3-finger touchpad swipes: Up = Task View, Down = Show Desktop, Left/Right = Alt+Tab
//  - Touchscreen edge swipes: Right = Notification Center, Left = Widgets, Bottom = Reveal Taskbar
class GestureEngine : public QObject
{
    Q_OBJECT
public:
    enum class ThreeFingerAction {
        None,
        TaskView,
        ShowDesktop,
        AltTabNext,
        AltTabPrev
    };

    enum class EdgeSwipeAction {
        None,
        OpenNotificationCenter, // Swipe inward from right edge
        OpenWidgets,            // Swipe inward from left edge
        RevealTaskbar           // Swipe upward from bottom edge (in fullscreen / auto-hide)
    };

    explicit GestureEngine(QObject *parent = nullptr);

    // Pure classification helpers (100% unit-testable headless)
    static ThreeFingerAction classifyThreeFingerSwipe(qreal dx, qreal dy, qreal threshold = 36.0);
    static EdgeSwipeAction classifyEdgeSwipe(const QPoint &startPos, const QPoint &endPos,
                                             const QSize &screenSize, int edgeZonePx = 24);

    // Feed live 4-finger swipe delta (px) for 1:1 finger-following virtual desktop animation
    // Returns -1 (prev desktop), +1 (next desktop), or 0 (stay / still dragging)
    int feedFourFingerSwipe(qreal deltaX, bool finished, int desktopWidth);

    // Process Qt QTouchEvent / QNativeGestureEvent from Desktop::eventFilter
    bool processEvent(QEvent *event, const QSize &screenSize);

signals:
    void desktopSwipeOffsetChanged(qreal offsetPx);
    void desktopSwipeCommitted(int direction); // -1 = previous, +1 = next, 0 = cancel/snap back
    void threeFingerActionTriggered(GestureEngine::ThreeFingerAction action);
    void edgeSwipeTriggered(GestureEngine::EdgeSwipeAction action);

private:
    QPoint m_touchStartPos;
    int m_touchFingerCount = 0;
    bool m_touchActive = false;
    qreal m_accumFourFingerX = 0.0;
};
