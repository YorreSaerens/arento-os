#include "printhelper.h"
#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPrintDialog>
#include <QPrintPreviewDialog>
#include <QPrinter>
#include <QPageLayout>
#include <QRect>
#include <QTextDocument>
#include <QWidget>
#include <functional>

namespace ArentoPrint {

QRect fitRect(const QSize &imageSize, const QSize &pageSize)
{
    if (imageSize.isEmpty() || pageSize.isEmpty())
        return QRect();
    const QSize target = imageSize.scaled(pageSize, Qt::KeepAspectRatio);
    return QRect(QPoint((pageSize.width() - target.width()) / 2,
                        (pageSize.height() - target.height()) / 2),
                 target);
}

static bool runPrintJob(QWidget *parent, QPrinter &printer, bool preview,
                        const std::function<void(QPrinter *)> &render)
{
    if (preview) {
        QPrintPreviewDialog dlg(&printer, parent);
        dlg.setWindowTitle(QStringLiteral("Afdrukvoorbeeld"));
        QObject::connect(&dlg, &QPrintPreviewDialog::paintRequested, &dlg,
                         [&render](QPrinter *p) { render(p); });
        return dlg.exec() == QDialog::Accepted;
    }
    QPrintDialog dlg(&printer, parent);
    dlg.setWindowTitle(QStringLiteral("Afdrukken"));
    if (dlg.exec() != QDialog::Accepted)
        return false;
    render(&printer);
    return true;
}

bool printText(QWidget *parent, const QString &text, const QFont &font,
               const QString &docName, bool preview)
{
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(docName.isEmpty() ? QStringLiteral("Kladblok") : docName);

    QFont printFont = font;
    // Stylesheets zetten vaak een pixelgrootte; die is op een 1200-dpi printer
    // piepklein. Omzetten naar punten (96 dpi scherm -> 72 pt/inch).
    if (printFont.pixelSize() > 0)
        printFont.setPointSizeF(printFont.pixelSize() * 72.0 / 96.0);
    if (printFont.pointSizeF() <= 0)
        printFont.setPointSizeF(10.0);

    return runPrintJob(parent, printer, preview, [&](QPrinter *p) {
        QTextDocument doc;
        doc.setDefaultFont(printFont);
        doc.setPlainText(text);
        doc.print(p);
    });
}

bool printImage(QWidget *parent, const QImage &image, const QString &docName, bool preview)
{
    if (image.isNull())
        return false;
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(docName.isEmpty() ? QStringLiteral("Afbeelding") : docName);
    printer.setPageOrientation(image.width() > image.height() ? QPageLayout::Landscape
                                                              : QPageLayout::Portrait);

    return runPrintJob(parent, printer, preview, [&image](QPrinter *p) {
        QPainter painter(p);
        if (!painter.isActive())
            return;
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRect page = p->pageLayout().paintRectPixels(p->resolution());
        const QRect target = fitRect(image.size(), page.size());
        if (target.isValid())
            painter.drawImage(target, image);
    });
}

} // namespace ArentoPrint
