#include "gestures.h"
#include <QEvent>
#include <QTouchEvent>
#include <QNativeGestureEvent>
#include <QtMath>

GestureEngine::GestureEngine(QObject *parent)
    : QObject(parent)
{
}

GestureEngine::ThreeFingerAction GestureEngine::classifyThreeFingerSwipe(qreal dx, qreal dy, qreal threshold)
{
    const qreal adx = qAbs(dx);
    const qreal ady = qAbs(dy);
    if (qMax(adx, ady) < threshold)
        return ThreeFingerAction::None;

    if (ady >= adx) {
        return (dy < 0.0) ? ThreeFingerAction::TaskView : ThreeFingerAction::ShowDesktop;
    }
    return (dx > 0.0) ? ThreeFingerAction::AltTabNext : ThreeFingerAction::AltTabPrev;
}

GestureEngine::EdgeSwipeAction GestureEngine::classifyEdgeSwipe(const QPoint &startPos, const QPoint &endPos,
                                                                const QSize &screenSize, int edgeZonePx)
{
    if (!screenSize.isValid())
        return EdgeSwipeAction::None;

    const int dx = endPos.x() - startPos.x();
    const int dy = endPos.y() - startPos.y();

    // Right edge inward swipe -> Notification Center
    if (startPos.x() >= screenSize.width() - edgeZonePx && dx <= -48 && qAbs(dx) > qAbs(dy))
        return EdgeSwipeAction::OpenNotificationCenter;

    // Left edge inward swipe -> Widgets panel
    if (startPos.x() <= edgeZonePx && dx >= 48 && qAbs(dx) > qAbs(dy))
        return EdgeSwipeAction::OpenWidgets;

    // Bottom edge upward swipe -> Reveal Taskbar in fullscreen / auto-hide
    if (startPos.y() >= screenSize.height() - edgeZonePx && dy <= -36 && qAbs(dy) > qAbs(dx))
        return EdgeSwipeAction::RevealTaskbar;

    return EdgeSwipeAction::None;
}

int GestureEngine::feedFourFingerSwipe(qreal deltaX, bool finished, int desktopWidth)
{
    const qreal w = qMax<qreal>(320.0, desktopWidth);
    if (!finished) {
        m_accumFourFingerX = qBound(-w * 0.85, deltaX, w * 0.85);
        emit desktopSwipeOffsetChanged(m_accumFourFingerX);
        return 0;
    }

    const qreal finalDelta = (qAbs(deltaX) > 0.1) ? deltaX : m_accumFourFingerX;
    m_accumFourFingerX = 0.0;
    int dir = 0;
    if (finalDelta <= -w * 0.22)
        dir = 1;  // Swipe left -> next virtual desktop
    else if (finalDelta >= w * 0.22)
        dir = -1; // Swipe right -> previous virtual desktop

    emit desktopSwipeOffsetChanged(0.0);
    emit desktopSwipeCommitted(dir);
    return dir;
}

bool GestureEngine::processEvent(QEvent *event, const QSize &screenSize)
{
    if (!event)
        return false;

    auto avgDeltaOf = [](const QList<QEventPoint> &pts) -> QPointF {
        if (pts.isEmpty()) return {};
        QPointF sum;
        for (const auto &pt : pts) sum += (pt.position() - pt.pressPosition());
        return sum / pts.size();
    };

    if (event->type() == QEvent::TouchCancel) {
        if (m_touchActive) {
            m_touchActive = false;
            m_touchFingerCount = 0;
            m_accumFourFingerX = 0.0;
            emit desktopSwipeOffsetChanged(0.0);
            emit desktopSwipeCommitted(0);
        }
        return false;
    }

    if (event->type() == QEvent::TouchBegin) {
        auto *te = static_cast<QTouchEvent *>(event);
        const auto &pts = te->points();
        if (!pts.isEmpty()) {
            m_touchActive = true;
            m_touchFingerCount = pts.size();
            m_touchStartPos = pts.first().pressPosition().toPoint();
            m_accumFourFingerX = 0.0;
        }
        return false;
    }

    if (event->type() == QEvent::TouchUpdate && m_touchActive) {
        auto *te = static_cast<QTouchEvent *>(event);
        const auto &pts = te->points();
        m_touchFingerCount = qMax(m_touchFingerCount, int(pts.size()));
        if (m_touchFingerCount >= 4 && !pts.isEmpty()) {
            const qreal dx = avgDeltaOf(pts).x();
            feedFourFingerSwipe(dx, false, screenSize.width());
            return true;
        }
        return false;
    }

    if (event->type() == QEvent::TouchEnd && m_touchActive) {
        auto *te = static_cast<QTouchEvent *>(event);
        const auto &pts = te->points();
        m_touchActive = false;
        if (pts.isEmpty())
            return false;

        const QPointF delta = avgDeltaOf(pts);
        const QPoint endPos = pts.first().position().toPoint();
        const qreal dx = delta.x();
        const qreal dy = delta.y();

        if (m_touchFingerCount >= 4) {
            feedFourFingerSwipe(dx, true, screenSize.width());
            return true;
        }
        if (m_touchFingerCount == 3) {
            const auto act = classifyThreeFingerSwipe(dx, dy);
            if (act != ThreeFingerAction::None) {
                emit threeFingerActionTriggered(act);
                return true;
            }
        }
        if (m_touchFingerCount == 1) {
            const auto edge = classifyEdgeSwipe(m_touchStartPos, endPos, screenSize);
            if (edge != EdgeSwipeAction::None) {
                emit edgeSwipeTriggered(edge);
                return true;
            }
        }
        return false;
    }

    if (event->type() == QEvent::NativeGesture) {
        auto *nge = static_cast<QNativeGestureEvent *>(event);
        if (nge->gestureType() == Qt::PanNativeGesture) {
            if (nge->fingerCount() >= 4) {
                m_accumFourFingerX += nge->delta().x();
                feedFourFingerSwipe(m_accumFourFingerX, false, screenSize.width());
                return true;
            }
        } else if (nge->gestureType() == Qt::EndNativeGesture) {
            if (qAbs(m_accumFourFingerX) > 1.0) {
                feedFourFingerSwipe(m_accumFourFingerX, true, screenSize.width());
                return true;
            }
        } else if (nge->gestureType() == Qt::SwipeNativeGesture && nge->fingerCount() == 3) {
            const qreal angle = nge->value();
            ThreeFingerAction act = ThreeFingerAction::None;
            if (angle >= 45.0 && angle <= 135.0) act = ThreeFingerAction::TaskView;
            else if (angle >= 225.0 && angle <= 315.0) act = ThreeFingerAction::ShowDesktop;
            else if (angle > 135.0 && angle < 225.0) act = ThreeFingerAction::AltTabPrev;
            else act = ThreeFingerAction::AltTabNext;
            emit threeFingerActionTriggered(act);
            return true;
        }
    }

    return false;
}
