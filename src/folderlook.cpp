#include "folderlook.h"
#include "icons.h"
#include <QColor>
#include <QDir>
#include <QHash>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmap>
#include <QSettings>

namespace FolderLook {
namespace {
struct Store {
    bool loaded = false;
    QJsonObject looks;
    QHash<QString, QIcon> icons;
};

Store &store()
{
    static Store s;
    if (!s.loaded) {
        s.loaded = true;
        s.looks = QJsonDocument::fromJson(QSettings("Arento", "ArentoOS").value("explorer/folderLooks").toString().toUtf8()).object();
        s.icons.clear();
    }
    return s;
}

QPixmap tintedFolder(const QColor &color, int size)
{
    QImage img = WinIcons::folder(size).pixmap(size, size).toImage().convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            if (qAlpha(line[x]) == 0 || QColor(line[x]).hslSaturation() < 40)
                continue; // the paper in the folder stays white
            // Keep the light and shade of the drawing, change only its colour
            const QColor tint = QColor::fromHsl(qMax(0, color.hslHue()), color.hslSaturation(), QColor(line[x]).lightness());
            line[x] = qRgba(tint.red(), tint.green(), tint.blue(), qAlpha(line[x]));
        }
    }
    return QPixmap::fromImage(img);
}
} // namespace

QString look(const QString &folder)
{
    const Store &s = store();
    return s.looks.isEmpty() ? QString() : s.looks.value(QDir::cleanPath(folder)).toString();
}

void setLook(const QString &folder, const QString &look)
{
    reload(); // keep what another window chose meanwhile
    Store &s = store();
    if (look.isEmpty())
        s.looks.remove(QDir::cleanPath(folder));
    else
        s.looks.insert(QDir::cleanPath(folder), look);
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("explorer/folderLooks", QString::fromUtf8(QJsonDocument(s.looks).toJson(QJsonDocument::Compact)));
    cfg.sync();
}

void reload()
{
    store().loaded = false;
}

QIcon icon(const QString &folder, int size)
{
    const QString chosen = look(folder);
    if (chosen.isEmpty())
        return {};
    Store &s = store();
    const QString key = chosen + QLatin1Char('|') + QString::number(size);
    if (const auto known = s.icons.constFind(key); known != s.icons.constEnd())
        return *known;
    QIcon made;
    if (chosen.startsWith(QLatin1Char('#'))) {
        made = QIcon(tintedFolder(QColor(chosen), size));
    } else {
        const QPixmap picture(chosen);
        if (!picture.isNull())
            made = QIcon(picture.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    s.icons.insert(key, made); // also a picture that is gone: do not read it again for every paint
    return made;
}

} // namespace FolderLook
