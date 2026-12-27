#pragma once
#include <QByteArray>
#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QString>
#include <QStringList>

class QWidget;

// Logic behind the built-in apps that needs no window, so that it can be tested
namespace AppTools {

// ---- Rekenmachine: grafieken ----
// "2x(x+1)" -> "2*x*(x+1)", comma to dot, ² to ^2, and "y = " taken off
QString tidyFormula(const QString &typed);
// The single letters that are not x, y or e, in alphabetical order
QStringList formulaVariables(const QString &formula);
QString fillVariables(const QString &formula, const QHash<QString, double> &values);
QList<double> zeros(const QString &formula, double from, double to);
// Highest and lowest points between two others (not the ends of the range)
QList<QPointF> extremes(const QString &formula, double from, double to);
// "x^2 = 4" -> -2 and 2; *ok is false when it is not an equation in x
QList<double> solveEquation(const QString &equation, double from, double to, bool *ok);

// ---- Geluidsrecorder ----
// The loudest value (0 to 1) of each of count equal parts of 16-bit mono sound
QList<float> wavePeaks(const QByteArray &pcm16, int count);

// ---- Mediaspeler ----
QByteArray writePlaylist(const QStringList &files);
struct MediaTags {
    QString artist, album, title;
};
MediaTags parseMediaTags(const QByteArray &ffprobeJson);
QStringList readPlaylist(const QByteArray &m3u, const QString &folder); // relative paths start in folder

// ---- Knipprogramma ----
// The part inside the outline, cut to its size; the rest is transparent
QImage cutOut(const QImage &image, const QPainterPath &outline);
QImage withBorder(const QImage &image, const QColor &color, int width);
// Clears our own temporary folder of files older than an hour
void removeOldFiles(const QString &folder);

// ---- Terminal ----
// Positions of the commands that have every typed word, best matches first
QList<int> matchCommands(const QStringList &names, const QString &typed);

// ---- Windows ----
// Keeps the window around this widget above the others. False when that is not possible here.
bool keepOnTop(QWidget *inside, bool on);

} // namespace AppTools
