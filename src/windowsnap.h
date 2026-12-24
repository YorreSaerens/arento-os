#pragma once
#include "winwindow.h"
#include <QRect>

// The rules behind Win+arrow and Win+Shift+arrow, the same for built-in and external windows
namespace WindowSnap {

enum class Direction { Left, Right, Up, Down };
enum class Action { Nothing, Snap, Maximize, Restore, Minimize };

struct Step {
    Action action = Action::Nothing;
    WinWindow::SnapZone zone = WinWindow::SnapNone; // Action::Snap only
};

// What Win+arrow does with a window in this state. Left half, then Up = top left quarter;
// a quarter and Down = the half again, and so on.
Step next(WinWindow::SnapZone zone, bool maximized, Direction direction);

// The zones that are still free after a window went to `zone`, in the order Snap Assist fills them
QList<WinWindow::SnapZone> remaining(WinWindow::SnapZone zone);
QRect zoneRect(const QRect &workArea, WinWindow::SnapZone zone);
// The half or quarter that rect fills, give or take `tolerance` pixels per edge (title bars, borders)
WinWindow::SnapZone zoneOf(const QRect &rect, const QRect &workArea, int tolerance);
// The zone for a window that is dragged to the edge of a screen: a side is half the screen, a corner
// a quarter. SnapNone away from the left and right edge.
WinWindow::SnapZone edgeZone(const QPoint &cursor, const QRect &screen);
bool fills(const QRect &rect, const QRect &workArea, int tolerance);

// The same relative place in another work area; a window that is too large is made to fit
QRect moveToArea(const QRect &rect, const QRect &from, const QRect &to);

} // namespace WindowSnap
