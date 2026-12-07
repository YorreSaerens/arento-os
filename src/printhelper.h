#pragma once
#include <QString>
#include <QRect>
#include <QSize>

class QWidget;
class QImage;
class QFont;

// Gedeelde afdrukhulp (Qt6::PrintSupport) voor Kladblok, Foto's en Paint.
// preview == false  -> QPrintDialog (Ctrl+P)
// preview == true   -> QPrintPreviewDialog (Ctrl+Shift+P)
namespace ArentoPrint {

// Drukt platte tekst af met het opgegeven (editor)lettertype.
// Geeft true terug als er daadwerkelijk iets naar de printer is gestuurd.
bool printText(QWidget *parent, const QString &text, const QFont &font,
               const QString &docName, bool preview);

// Drukt een afbeelding af, geschaald (met behoud van verhouding) naar de pagina.
bool printImage(QWidget *parent, const QImage &image, const QString &docName, bool preview);

// Rechthoek (in printerpixels, relatief t.o.v. de afdrukbare zone) waarin een
// afbeelding van grootte imageSize gecentreerd en passend getekend wordt.
// Publiek gemaakt zodat het zonder printer getest kan worden.
QRect fitRect(const QSize &imageSize, const QSize &pageSize);

} // namespace ArentoPrint
