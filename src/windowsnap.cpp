#include "windowsnap.h"

namespace WindowSnap {

Step next(WinWindow::SnapZone zone, bool maximized, Direction direction)
{
    auto snap = [](WinWindow::SnapZone z) { return Step{Action::Snap, z}; };
    if (maximized) {
        switch (direction) {
        case Direction::Left:  return snap(WinWindow::SnapLeft);
        case Direction::Right: return snap(WinWindow::SnapRight);
        case Direction::Up:    return Step{};
        case Direction::Down:  return Step{Action::Restore, WinWindow::SnapNone};
        }
    }
    switch (zone) {
    case WinWindow::SnapLeft:
        switch (direction) {
        case Direction::Left:  return snap(WinWindow::SnapRight);
        case Direction::Right: return Step{Action::Restore, WinWindow::SnapNone};
        case Direction::Up:    return snap(WinWindow::SnapTopLeft);
        case Direction::Down:  return snap(WinWindow::SnapBottomLeft);
        }
        break;
    case WinWindow::SnapRight:
        switch (direction) {
        case Direction::Left:  return Step{Action::Restore, WinWindow::SnapNone};
        case Direction::Right: return snap(WinWindow::SnapLeft);
        case Direction::Up:    return snap(WinWindow::SnapTopRight);
        case Direction::Down:  return snap(WinWindow::SnapBottomRight);
        }
        break;
    case WinWindow::SnapTopLeft:
    case WinWindow::SnapTopRight:
        switch (direction) {
        case Direction::Left:
        case Direction::Right:
            return snap(zone == WinWindow::SnapTopLeft ? WinWindow::SnapTopRight : WinWindow::SnapTopLeft);
        case Direction::Up:    return Step{Action::Maximize, WinWindow::SnapNone};
        case Direction::Down:
            return snap(zone == WinWindow::SnapTopLeft ? WinWindow::SnapLeft : WinWindow::SnapRight);
        }
        break;
    case WinWindow::SnapBottomLeft:
    case WinWindow::SnapBottomRight:
        switch (direction) {
        case Direction::Left:
        case Direction::Right:
            return snap(zone == WinWindow::SnapBottomLeft ? WinWindow::SnapBottomRight : WinWindow::SnapBottomLeft);
        case Direction::Up:
            return snap(zone == WinWindow::SnapBottomLeft ? WinWindow::SnapLeft : WinWindow::SnapRight);
        case Direction::Down:  return Step{Action::Minimize, WinWindow::SnapNone};
        }
        break;
    default:
        break;
    }
    // A free window, or one in a column of a snap layout
    switch (direction) {
    case Direction::Left:  return snap(WinWindow::SnapLeft);
    case Direction::Right: return snap(WinWindow::SnapRight);
    case Direction::Up:    return Step{Action::Maximize, WinWindow::SnapNone};
    case Direction::Down:  return Step{Action::Minimize, WinWindow::SnapNone};
    }
    return Step{};
}

QList<WinWindow::SnapZone> remaining(WinWindow::SnapZone zone)
{
    using W = WinWindow;
    static const QList<QList<W::SnapZone>> layouts{
        {W::SnapLeft, W::SnapRight},
        {W::SnapLeftTwoThirds, W::SnapRightOneThird},
        {W::SnapLeftThird, W::SnapCenterThird, W::SnapRightThird},
        {W::SnapTopLeft, W::SnapTopRight, W::SnapBottomRight, W::SnapBottomLeft}, // clockwise
    };
    for (const auto &layout : layouts) {
        const qsizetype at = layout.indexOf(zone);
        if (at >= 0)
            return layout.mid(at + 1) + layout.mid(0, at);
    }
    return {};
}

QRect zoneRect(const QRect &workArea, WinWindow::SnapZone zone)
{
    const int x = workArea.x();
    const int y = workArea.y();
    const int w = workArea.width();
    const int h = workArea.height();
    switch (zone) {
    case WinWindow::SnapLeft:          return QRect(x, y, w / 2, h);
    case WinWindow::SnapRight:         return QRect(x + w / 2, y, w - w / 2, h);
    case WinWindow::SnapLeftTwoThirds: return QRect(x, y, (w * 2) / 3, h);
    case WinWindow::SnapRightOneThird: return QRect(x + (w * 2) / 3, y, w - (w * 2) / 3, h);
    case WinWindow::SnapTopLeft:       return QRect(x, y, w / 2, h / 2);
    case WinWindow::SnapTopRight:      return QRect(x + w / 2, y, w - w / 2, h / 2);
    case WinWindow::SnapBottomLeft:    return QRect(x, y + h / 2, w / 2, h - h / 2);
    case WinWindow::SnapBottomRight:   return QRect(x + w / 2, y + h / 2, w - w / 2, h - h / 2);
    case WinWindow::SnapLeftThird:     return QRect(x, y, w / 3, h);
    case WinWindow::SnapCenterThird:   return QRect(x + w / 3, y, w / 3, h);
    case WinWindow::SnapRightThird:    return QRect(x + (w * 2) / 3, y, w - (w * 2) / 3, h);
    case WinWindow::SnapNone:          break;
    }
    return QRect();
}

WinWindow::SnapZone edgeZone(const QPoint &cursor, const QRect &screen)
{
    const bool left = cursor.x() <= screen.left() + 1;
    if (!left && cursor.x() < screen.right() - 1)
        return WinWindow::SnapNone;
    const int corner = screen.height() / 6;
    if (cursor.y() < screen.top() + corner)
        return left ? WinWindow::SnapTopLeft : WinWindow::SnapTopRight;
    if (cursor.y() > screen.bottom() - corner)
        return left ? WinWindow::SnapBottomLeft : WinWindow::SnapBottomRight;
    return left ? WinWindow::SnapLeft : WinWindow::SnapRight;
}

bool fills(const QRect &rect, const QRect &workArea, int tolerance)
{
    return rect.isValid() && workArea.isValid()
        && qAbs(rect.left() - workArea.left()) <= tolerance && qAbs(rect.top() - workArea.top()) <= tolerance
        && qAbs(rect.right() - workArea.right()) <= tolerance && qAbs(rect.bottom() - workArea.bottom()) <= tolerance;
}

WinWindow::SnapZone zoneOf(const QRect &rect, const QRect &workArea, int tolerance)
{
    for (WinWindow::SnapZone zone : {WinWindow::SnapLeft, WinWindow::SnapRight, WinWindow::SnapTopLeft,
                                     WinWindow::SnapTopRight, WinWindow::SnapBottomLeft, WinWindow::SnapBottomRight}) {
        if (fills(rect, zoneRect(workArea, zone), tolerance))
            return zone;
    }
    return WinWindow::SnapNone;
}

QRect moveToArea(const QRect &rect, const QRect &from, const QRect &to)
{
    const int w = qMin(rect.width(), to.width());
    const int h = qMin(rect.height(), to.height());
    // Share of the free space left of and above the window, so it keeps its place
    auto place = [](int offset, int freeFrom, int freeTo) {
        if (freeFrom <= 0 || freeTo <= 0)
            return 0;
        return qBound(0, qRound(double(offset) * freeTo / freeFrom), freeTo);
    };
    return QRect(to.x() + place(rect.x() - from.x(), from.width() - rect.width(), to.width() - w),
                 to.y() + place(rect.y() - from.y(), from.height() - rect.height(), to.height() - h), w, h);
}

} // namespace WindowSnap
