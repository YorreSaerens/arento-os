#pragma once
#include <QColor>
#include <QList>
#include <QMap>
#include <QPointF>
#include <QRect>
#include <QString>
#include <QStringList>

class QPainter;
class QPixmap;

// Small rules that Arento takes over from Windows 11, without widgets so they can be tested
namespace WinParity {

// Desktop background: "fill" (default), "fit", "stretch", "tile" or "center"
QRect wallpaperRect(const QSize &image, const QSize &area, const QString &fit);
void paintWallpaper(QPainter &p, const QPixmap &image, const QSize &area, const QString &fit, const QColor &back);

// Icon reached with an arrow key, from the places of all icons. -1: none chosen yet.
int nextIcon(const QList<QPoint> &places, int current, int key);

// Desktop icons in free places. `saved` holds places in cells (2.5 is halfway the third column).
struct IconGrid {
    QPoint origin;
    QSize pitch;
    int rows = 1;
    int columns = 1;
};
// Pixel place of every key: saved icons on theirs (with `align` on the nearest free cell), the
// others in the first free cells from top to bottom. An earlier key wins a contested cell.
QList<QPoint> placeIcons(const QStringList &keys, const QMap<QString, QPointF> &saved, const IconGrid &grid, bool align);
// First name after `current` that starts with the typed text, or -1
int findByPrefix(const QStringList &names, int current, const QString &typed);

// "%appdata%\Code" -> the folder that plays that part here; other text is returned unchanged
QString expandVariables(const QString &typed, const QString &home);
// cmd, powershell, pwsh, wt or bash typed in the address bar
bool isTerminalCommand(const QString &typed);
// Why Windows would refuse this file name; empty when it is fine
QString windowsNameProblem(const QString &name);

// The newest item first, without doubles
QStringList withRecent(QStringList list, const QString &item, int max);
// Another picture than the current one; `random` is any number
QString randomPicture(QStringList pictures, const QString &current, quint32 random);

// `item` moved right before or after `target`; unchanged when one of them is missing
QStringList movedNextTo(QStringList list, const QString &item, const QString &target, bool after);
// Most used first, only what was opened at least `least` times
QStringList mostUsed(const QMap<QString, int> &counts, int max, int least);

// Search box of Explorer: "verslag grootte:>10mb datum:week soort:document"
struct SearchWords {
    QString text; // what is left to look for
    int minMb = 0;
    int maxDays = 0;
    QStringList types; // "*.ext"
    bool hasFilters = false;
};
SearchWords parseSearch(const QString &typed);

} // namespace WinParity
