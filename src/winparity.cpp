#include "winparity.h"
#include <QDir>
#include <QMap>
#include <QPainter>
#include <QPixmap>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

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

int nextIcon(const QList<QPoint> &places, int current, int key)
{
    if (places.isEmpty())
        return -1;
    const auto before = [](const QPoint &a, const QPoint &b) { return a.x() != b.x() ? a.x() < b.x() : a.y() < b.y(); };
    if (current < 0 || current >= places.size() || key == Qt::Key_Home)
        return int(std::min_element(places.begin(), places.end(), before) - places.begin());
    if (key == Qt::Key_End)
        return int(std::max_element(places.begin(), places.end(), before) - places.begin());
    const QPoint from = places.at(current);
    int best = current;
    int bestCost = 0;
    for (int i = 0; i < places.size(); ++i) {
        const QPoint d = places.at(i) - from;
        const int along = key == Qt::Key_Up ? -d.y() : key == Qt::Key_Down ? d.y() : key == Qt::Key_Left ? -d.x() : d.x();
        const int aside = key == Qt::Key_Up || key == Qt::Key_Down ? qAbs(d.x()) : qAbs(d.y());
        // Straight on goes before nearby but to the side
        const int cost = along + 3 * aside;
        if (along <= 0 || aside > 2 * along || (best != current && cost >= bestCost))
            continue;
        best = i;
        bestCost = cost;
    }
    return best;
}

QList<QPoint> placeIcons(const QStringList &keys, const QMap<QString, QPointF> &saved, const IconGrid &grid, bool align)
{
    const int rows = qMax(1, grid.rows);
    const int columns = qMax(1, grid.columns);
    QList<QPoint> out(keys.size());
    QSet<int> used;
    const auto pixels = [&grid](const QPointF &cell) {
        return grid.origin + QPoint(qRound(cell.x() * grid.pitch.width()), qRound(cell.y() * grid.pitch.height()));
    };
    for (int i = 0; i < keys.size(); ++i) {
        const auto it = saved.constFind(keys.at(i));
        if (it == saved.constEnd())
            continue;
        const QPointF want(qBound(0.0, it->x(), columns - 1.0), qBound(0.0, it->y(), rows - 1.0));
        if (!align) {
            out[i] = pixels(want);
            for (int c = 0; c < columns; ++c) {
                for (int r = 0; r < rows; ++r) {
                    if (qAbs(want.x() - c) < 0.99 && qAbs(want.y() - r) < 0.99)
                        used.insert(c * rows + r);
                }
            }
            continue;
        }
        int best = -1;
        double bestDistance = 0;
        for (int cell = 0; cell < rows * columns; ++cell) {
            const double dx = cell / rows - want.x();
            const double dy = cell % rows - want.y();
            const double distance = dx * dx + dy * dy;
            if (!used.contains(cell) && (best < 0 || distance < bestDistance)) {
                best = cell;
                bestDistance = distance;
            }
        }
        best = qMax(0, best);
        used.insert(best);
        out[i] = pixels(QPointF(best / rows, best % rows));
    }
    int next = 0;
    for (int i = 0; i < keys.size(); ++i) {
        if (saved.contains(keys.at(i)))
            continue;
        while (used.contains(next) && next < rows * columns - 1)
            ++next;
        used.insert(next);
        out[i] = pixels(QPointF(next / rows, next % rows));
    }
    return out;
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

QStringList movedNextTo(QStringList list, const QString &item, const QString &target, bool after)
{
    if (item == target || !list.contains(item) || !list.contains(target))
        return list;
    list.removeAll(item);
    list.insert(list.indexOf(target) + (after ? 1 : 0), item);
    return list;
}

QStringList mostUsed(const QMap<QString, int> &counts, int max, int least)
{
    QStringList ids;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        if (it.value() >= least)
            ids << it.key();
    }
    std::stable_sort(ids.begin(), ids.end(), [&counts](const QString &a, const QString &b) { return counts.value(a) > counts.value(b); });
    return ids.mid(0, max);
}

SearchWords parseSearch(const QString &typed)
{
    static const QRegularExpression word(QStringLiteral("(?:^|\\s)(grootte|size|datum|date|soort|type|kind):(\\S+)"),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression amount(QStringLiteral("^>?(\\d+)(mb|gb)$"));
    static const QMap<QString, int> sizes{{"groot", 100}, {"large", 100}, {"enorm", 1024}, {"huge", 1024}};
    static const QMap<QString, int> days{{"vandaag", 1}, {"today", 1}, {"week", 7}, {"maand", 31}, {"month", 31}, {"jaar", 366}, {"year", 366}};
    static const QMap<QString, QStringList> kinds{
        {"afbeelding", {"*.png", "*.jpg", "*.jpeg", "*.webp", "*.gif", "*.bmp"}},
        {"video", {"*.mp4", "*.mkv", "*.webm", "*.avi", "*.mov"}},
        {"muziek", {"*.mp3", "*.flac", "*.ogg", "*.wav", "*.m4a"}},
        {"document", {"*.pdf", "*.docx", "*.doc", "*.odt", "*.xlsx", "*.ods", "*.pptx", "*.txt", "*.md"}},
        {"archief", {"*.zip", "*.7z", "*.rar", "*.tar", "*.gz", "*.xz"}}};
    static const QMap<QString, QString> english{{"picture", "afbeelding"}, {"image", "afbeelding"}, {"foto", "afbeelding"},
                                                {"music", "muziek"}, {"archive", "archief"}, {"zip", "archief"}};
    SearchWords out;
    QString rest = typed;
    auto matches = word.globalMatch(typed);
    while (matches.hasNext()) {
        const auto m = matches.next();
        const QString name = m.captured(1).toLower();
        const QString value = m.captured(2).toLower();
        bool known = false;
        if (name == QLatin1String("grootte") || name == QLatin1String("size")) {
            const auto number = amount.match(value);
            const int mb = number.hasMatch() ? qMin(number.captured(1).toInt(), 1000000) * (number.captured(2) == QLatin1String("gb") ? 1024 : 1)
                                             : sizes.value(value);
            known = mb > 0;
            if (known)
                out.minMb = mb;
        } else if (name == QLatin1String("datum") || name == QLatin1String("date")) {
            known = days.contains(value);
            if (known)
                out.maxDays = days.value(value);
        } else {
            const QStringList patterns = kinds.value(english.value(value, value));
            known = !patterns.isEmpty();
            if (known)
                out.types = patterns;
        }
        if (known) { // an unknown value stays ordinary text
            out.hasFilters = true;
            rest.remove(m.captured(0).trimmed());
        }
    }
    out.text = rest.simplified();
    if (!out.hasFilters)
        out.text = typed.trimmed();
    return out;
}

} // namespace WinParity
