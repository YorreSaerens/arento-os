#pragma once
#include <QColor>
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

// Icon reached with an arrow key; icons fill the columns from top to bottom. -1: none chosen yet.
int nextIcon(int current, int count, int rows, int key);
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

} // namespace WinParity
