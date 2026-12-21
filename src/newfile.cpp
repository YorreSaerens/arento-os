#include "newfile.h"
#include "fileops.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QStandardPaths>

namespace NewFile {

namespace {

QByteArray emptyDocument(const QString &id)
{
    if (id == QLatin1String("rtf"))
        return QByteArrayLiteral("{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0 Calibri;}}\\f0\\fs22\\par}\n");
    if (id == QLatin1String("zip")) // only the "end of central directory" record
        return QByteArrayLiteral("PK\x05\x06") + QByteArray(18, '\0');
    if (id == QLatin1String("bitmap")) {
        QImage image(640, 480, QImage::Format_RGB888);
        image.fill(Qt::white);
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "BMP");
        return data;
    }
    return QByteArray();
}

} // namespace

QList<Kind> kinds()
{
    return kinds(QStandardPaths::writableLocation(QStandardPaths::TemplatesLocation));
}

QList<Kind> kinds(const QString &templatesDir)
{
    QList<Kind> out{
        {QStringLiteral("bitmap"), QStringLiteral("Bitmapafbeelding"), QStringLiteral("image"),
         QStringLiteral("Nieuwe bitmapafbeelding.bmp"), QString()},
        {QStringLiteral("rtf"), QStringLiteral("RTF-document"), QStringLiteral("document"),
         QStringLiteral("Nieuw RTF-document.rtf"), QString()},
        {QStringLiteral("text"), QStringLiteral("Tekstdocument"), QStringLiteral("document"),
         QStringLiteral("Nieuw tekstdocument.txt"), QString()},
        {QStringLiteral("zip"), QStringLiteral("Gecomprimeerde (gezipte) map"), QStringLiteral("zip"),
         QStringLiteral("Nieuwe gecomprimeerde map.zip"), QString()},
    };
    // Without a templates folder XDG falls back to the home folder: its files are no templates
    const QDir dir(templatesDir);
    if (templatesDir.isEmpty() || !dir.exists() || dir == QDir::home())
        return out;
    int added = 0;
    for (const QFileInfo &fi : dir.entryInfoList(QDir::Files, QDir::Name | QDir::LocaleAware)) {
        if (++added > 12)
            break;
        Kind k;
        k.id = QStringLiteral("template");
        k.label = fi.completeBaseName();
        k.icon = QStringLiteral("document");
        k.defaultName = fi.fileName();
        k.templatePath = fi.absoluteFilePath();
        out << k;
    }
    return out;
}

bool create(const Kind &kind, const QString &path)
{
    if (path.isEmpty())
        return false;
    if (kind.id == QLatin1String("template"))
        return QFile::copy(kind.templatePath, path); // refuses an existing target
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return false;
    const QByteArray data = emptyDocument(kind.id);
    const bool ok = f.write(data) == data.size() && f.flush();
    f.close();
    if (!ok)
        f.remove();
    return ok;
}

QString createShortcut(const QString &target, const QString &dir)
{
    const QFileInfo fi(target);
    if (!fi.isAbsolute() || !fi.exists() || !QFileInfo(dir).isDir())
        return QString();
    const QString name = fi.fileName().isEmpty() ? QStringLiteral("Computer") : fi.fileName();
    auto taken = [](const QString &p) { return QFileInfo(p).isSymLink() || QFileInfo::exists(p); };
    QString link = QDir(dir).filePath(name + QStringLiteral(" - Snelkoppeling"));
    if (taken(link)) // counts as a folder for the numbering: there is no extension of its own to keep
        link = FileOps::uniqueConflictName(link, true, taken);
    return QFile::link(QDir::cleanPath(target), link) ? link : QString();
}

} // namespace NewFile
