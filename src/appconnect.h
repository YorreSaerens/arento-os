#pragma once
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QPair>
#include <QRect>
#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

// Dialogs and logic that several apps use for their extra functions
namespace AppConnect {

// ---- Foto's ----
// The user draws a rectangle on the picture; empty when cancelled
QRect pickRegion(const QImage &image, const QString &title, const QString &hint, QWidget *parent);
enum class Backdrop { Transparent, White, Blurred };
QImage composeBackdrop(const QImage &original, const QImage &cutOut, Backdrop backdrop);
// Cuts the subject out with rembg; an empty image and a message when that is not possible
void replaceBackground(const QImage &original, Backdrop backdrop, QWidget *context, const std::function<void(const QImage &, const QString &)> &done);
bool isRawPhoto(const QString &path);
QStringList rawPhotoFilters(); // "*.cr2", ...
void decodeRawPhoto(const QString &path, QWidget *context, const std::function<void(const QImage &)> &done);

// ---- Knipprogramma ----
// Places of e-mail addresses, phone numbers and account numbers in the output of "tesseract ... tsv"
QList<QRect> sensitiveRects(const QString &tesseractTsv);
void trimVideo(const QString &path, QWidget *parent, const std::function<void(const QString &)> &report);
void trimRecording(const QString &path, QWidget *parent, const std::function<void(const QString &)> &report); // sound

// ---- Geluidsrecorder ----
void exportRecording(const QString &path, const QString &format, QWidget *context, const std::function<void(const QString &)> &report);
void transcribeRecording(const QString &path, QWidget *context, const std::function<void(const QString &)> &report);

// ---- Klok ----
void compareTimes(const QList<QPair<QString, QByteArray>> &cities, QWidget *parent);

// ---- Weer ----
QString airQualityText(const QByteArray &openMeteoJson);
QString uvText(int index);

// ---- Contacten ----
struct Card {
    QString name, email, phone;
};
QList<Card> parseVCards(const QString &text);
QString cardDavText(const QByteArray &multistatusXml); // the vCards inside the answer of a CardDAV server

// ---- Terminal ----
QString urlAt(const QString &text, int position); // the web address at that place; empty when there is none

// ---- Store ----
// Strongest level (none, mild, moderate, intense) in the answer of Flathub; null when there is no rating
QString strongestContent(const QByteArray &appstreamJson);

// ---- Vensters ----
// Name of the window theme; with the accent colour around the active window when that is chosen
QString windowThemeName(bool dark);
void applyWindowTheme(bool dark); // uses it at once (Openbox)
QWidget *windowBorderCard(QWidget *parent, bool dark);

// ---- Games ----
struct FrameLog {
    double average = 0, low = 0; // frames per second
};
FrameLog parseMangoHudLog(const QString &csv);
QString steamCover(const QString &steamAppsDir, const QString &appId);
void applyDeadZone(int percent); // 0 = the value of the driver
QString frameLogFolder();
QWidget *gamingCards(QWidget *parent);

} // namespace AppConnect
