#include "winparity.h"
#include <QDir>
#include <QMap>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>

namespace WinParity {

QRect wallpaperRect(const QSize &image, const QSize &area, const QString &fit)
{
    QSize size = image;
    if (fit == QLatin1String("stretch"))
        size = area;
    else if (fit == QLatin1String("fit"))
        size = image.scaled(area, Qt::KeepAspectRatio);
    else if (fit == QLatin1String("tile"))
        return QRect(QPoint(0, 0), image);
    else if (fit != QLatin1String("center"))
        size = image.scaled(area, Qt::KeepAspectRatioByExpanding);
    return QRect(QPoint((area.width() - size.width()) / 2, (area.height() - size.height()) / 2), size);
}

void paintWallpaper(QPainter &p, const QPixmap &image, const QSize &area, const QString &fit, const QColor &back)
{
    const QRect all(QPoint(0, 0), area);
    if (fit == QLatin1String("tile")) {
        p.drawTiledPixmap(all, image);
        return;
    }
    const QRect target = wallpaperRect(image.size(), area, fit);
    if (!target.contains(all))
        p.fillRect(all, back);
    p.drawPixmap(target.topLeft(), target.size() == image.size() ? image : image.scaled(target.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

int nextIcon(int current, int count, int rows, int key)
{
    if (count <= 0 || rows <= 0)
        return -1;
    if (current < 0 || current >= count || key == Qt::Key_Home)
        return 0;
    if (key == Qt::Key_End)
        return count - 1;
    int next = current;
    if (key == Qt::Key_Up)
        next = current % rows > 0 ? current - 1 : current;
    else if (key == Qt::Key_Down)
        next = current % rows < rows - 1 ? current + 1 : current;
    else if (key == Qt::Key_Left)
        next = current - rows;
    else if (key == Qt::Key_Right)
        next = current / rows < (count - 1) / rows ? qMin(current + rows, count - 1) : current;
    return next < 0 || next >= count ? current : next;
}

int findByPrefix(const QStringList &names, int current, const QString &typed)
{
    const int n = int(names.size());
    // One letter steps on to the next match, more letters may stay on the current one
    const int first = typed.size() > 1 ? qMax(0, current) : current + 1;
    for (int i = 0; i < n && !typed.isEmpty(); ++i) {
        const int at = (first + i) % n;
        if (names.at(at).startsWith(typed, Qt::CaseInsensitive))
            return at;
    }
    return -1;
}

QString expandVariables(const QString &typed, const QString &home)
{
    static const QRegularExpression variable(QStringLiteral("^%([A-Za-z]+)%"));
    const auto match = variable.match(typed);
    if (!match.hasMatch())
        return typed;
    const QMap<QString, QString> folders{
        {"appdata", home + "/.config"}, {"localappdata", home + "/.local/share"}, {"userprofile", home},
        {"homepath", home}, {"temp", "/tmp"}, {"tmp", "/tmp"}, {"windir", "/"}, {"systemroot", "/"},
        {"systemdrive", "/"}, {"programfiles", "/usr/share/applications"}, {"public", "/usr/share"}};
    const QString folder = folders.value(match.captured(1).toLower());
    if (folder.isEmpty())
        return typed;
    QString rest = typed.mid(match.capturedLength());
    return QDir::cleanPath(folder + QLatin1Char('/') + rest.replace(QLatin1Char('\\'), QLatin1Char('/')));
}

bool isTerminalCommand(const QString &typed)
{
    static const QStringList names{"cmd", "cmd.exe", "powershell", "powershell.exe", "pwsh", "wt", "wt.exe", "bash"};
    return names.contains(typed.trimmed(), Qt::CaseInsensitive);
}

QString windowsNameProblem(const QString &name)
{
    static const QRegularExpression sign(QStringLiteral("[\\\\:*?\"<>|\\x01-\\x1f]"));
    static const QRegularExpression reserved(QStringLiteral("^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\..*)?$"),
                                             QRegularExpression::CaseInsensitiveOption);
    const auto bad = sign.match(name);
    if (bad.hasMatch())
        return bad.captured().at(0) < QLatin1Char(' ') ? QStringLiteral("een onzichtbaar teken")
                                                       : QStringLiteral("het teken %1").arg(bad.captured());
    if (reserved.match(name).hasMatch())
        return QStringLiteral("een naam die Windows zelf gebruikt");
    if (name.endsWith(QLatin1Char(' ')) || name.endsWith(QLatin1Char('.')))
        return QStringLiteral("een punt of spatie aan het einde");
    return {};
}

QStringList withRecent(QStringList list, const QString &item, int max)
{
    list.removeAll(item);
    if (!item.isEmpty())
        list.prepend(item);
    return list.mid(0, max);
}

QString randomPicture(QStringList pictures, const QString &current, quint32 random)
{
    if (pictures.size() > 1)
        pictures.removeAll(current);
    return pictures.isEmpty() ? QString() : pictures.at(int(random % quint32(pictures.size())));
}

} // namespace WinParity
