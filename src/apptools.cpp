#include "apptools.h"
#include "displaybackend.h"
#include "proapps2.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QWidget>
#include <algorithm>
#include <cmath>
#include <functional>

namespace AppTools {

// ---------------------------------------------------------------------------
// Grafieken
// ---------------------------------------------------------------------------
QString tidyFormula(const QString &typed)
{
    QString f = typed.trimmed().toLower();
    f.replace(',', '.').replace(QStringLiteral("²"), "^2").replace(QStringLiteral("³"), "^3").replace(QStringLiteral("√"), "sqrt")
        .replace(QStringLiteral("π"), "pi").replace(QStringLiteral("×"), "*").replace(QStringLiteral("÷"), "/").replace(QStringLiteral("−"), "-");
    static const QRegularExpression ownName("^y\\s*=\\s*");
    f.remove(ownName);
    // 2x, 3sin(x), 2(x+1), (x+1)(x-1) and (x+1)x; not the e of 1e5
    static const QRegularExpression afterNumber("(?<=\\d)(?=\\s*(?!e[+-]?\\d)[a-z(])");
    static const QRegularExpression afterBracket("(?<=\\))(?=\\s*[a-z0-9(])");
    static const QRegularExpression letterBracket("(?<![a-z])([a-z])(?=\\()");
    f.replace(afterNumber, "*").replace(afterBracket, "*").replace(letterBracket, "\\1*");
    return f;
}

static const QRegularExpression &variablePattern()
{
    static const QRegularExpression one("(?<![a-z])([a-df-wz])(?![a-z(])");
    return one;
}

QStringList formulaVariables(const QString &formula)
{
    QStringList found;
    auto it = variablePattern().globalMatch(formula);
    while (it.hasNext())
        found << it.next().captured(1);
    found.removeDuplicates();
    found.sort();
    return found;
}

QString fillVariables(const QString &formula, const QHash<QString, double> &values)
{
    QString out;
    qsizetype at = 0;
    auto it = variablePattern().globalMatch(formula);
    while (it.hasNext()) {
        const auto m = it.next();
        out += formula.mid(at, m.capturedStart() - at) + '(' + QString::number(values.value(m.captured(1), 1.0), 'f', 6) + ')';
        at = m.capturedEnd();
    }
    return out + formula.mid(at);
}

namespace {
constexpr int kSteps = 2000;

struct Sample {
    double x = 0, y = 0;
    bool ok = false;
};

Sample sample(const QString &f, double x)
{
    Sample s;
    s.x = x;
    s.y = ProApps2::ProMathParser::evaluate(f, x, &s.ok);
    s.ok = s.ok && std::isfinite(s.y);
    return s;
}

QList<Sample> samples(const QString &f, double from, double to)
{
    QList<Sample> all;
    all.reserve(kSteps + 1);
    for (int i = 0; i <= kSteps; ++i)
        all << sample(f, from + (to - from) * i / kSteps);
    return all;
}

double tidy(double v)
{
    const double rounded = std::round(v * 1e6) / 1e6;
    return rounded == 0 ? 0.0 : rounded; // no "-0"
}
} // namespace

QList<QPointF> extremes(const QString &formula, double from, double to)
{
    QList<QPointF> found;
    const QList<Sample> s = samples(formula, from, to);
    for (int i = 1; i + 1 < s.size(); ++i) {
        const Sample &a = s.at(i - 1), &b = s.at(i), &c = s.at(i + 1);
        if (!a.ok || !b.ok || !c.ok)
            continue;
        const bool top = b.y > a.y && b.y >= c.y, bottom = b.y < a.y && b.y <= c.y;
        if (!top && !bottom)
            continue;
        double left = a.x, right = c.x;
        for (int n = 0; n < 80; ++n) {
            const double m1 = left + (right - left) / 3, m2 = right - (right - left) / 3;
            const double y1 = sample(formula, m1).y, y2 = sample(formula, m2).y;
            ((y1 < y2) == top ? left : right) = (y1 < y2) == top ? m1 : m2;
        }
        const Sample best = sample(formula, (left + right) / 2);
        // At a pole such as in 1/x^2 or tan(x) the value keeps growing: not a top
        if (best.ok && std::abs(best.y) < 1e6)
            found << QPointF(tidy(best.x), tidy(best.y));
    }
    return found;
}

QList<double> zeros(const QString &formula, double from, double to)
{
    QList<double> found;
    const QList<Sample> s = samples(formula, from, to);
    if (std::count_if(s.cbegin(), s.cend(), [](const Sample &p) { return p.ok && p.y == 0; }) > 200)
        return found; // zero everywhere (or nearly): there are no separate points
    for (int i = 0; i < s.size(); ++i) {
        if (s.at(i).ok && s.at(i).y == 0) {
            found << tidy(s.at(i).x);
        } else if (i > 0 && s.at(i).ok && s.at(i - 1).ok && s.at(i - 1).y * s.at(i).y < 0) {
            double left = s.at(i - 1).x, right = s.at(i).x;
            const bool rising = s.at(i).y > 0;
            for (int n = 0; n < 80; ++n) {
                const double middle = (left + right) / 2;
                ((sample(formula, middle).y > 0) == rising ? right : left) = middle;
            }
            const Sample root = sample(formula, (left + right) / 2);
            if (root.ok && std::abs(root.y) < 1e-4) // not the jump of 1/x
                found << tidy(root.x);
        }
    }
    // x^2 only touches the axis
    for (const QPointF &p : extremes(formula, from, to)) {
        if (std::abs(p.y()) < 1e-6)
            found << p.x();
    }
    std::sort(found.begin(), found.end());
    found.erase(std::unique(found.begin(), found.end(), [](double a, double b) { return std::abs(a - b) < 1e-5; }), found.end());
    return found;
}

QList<double> solveEquation(const QString &equation, double from, double to, bool *ok)
{
    const QStringList sides = equation.split('=');
    const QString formula = sides.size() == 2 ? '(' + sides.at(0) + ")-(" + sides.at(1) + ')' : QString();
    bool valid = false;
    if (sides.size() == 2 && !sides.at(0).trimmed().isEmpty() && !sides.at(1).trimmed().isEmpty()) {
        for (double x : {0.0, 1.0, -1.0, 0.5, 2.0, 10.0})
            valid = valid || sample(formula, x).ok;
    }
    if (ok)
        *ok = valid;
    return valid ? zeros(formula, from, to) : QList<double>();
}

// ---------------------------------------------------------------------------
// Geluid
// ---------------------------------------------------------------------------
QList<float> wavePeaks(const QByteArray &pcm16, int count)
{
    QList<float> peaks;
    const qsizetype total = pcm16.size() / 2;
    if (total == 0 || count < 1)
        return peaks;
    const auto *bytes = reinterpret_cast<const uchar *>(pcm16.constData());
    for (int i = 0; i < count; ++i) {
        const qsizetype start = total * i / count, end = qMax(start + 1, total * (i + 1) / count);
        int loudest = 0;
        for (qsizetype n = start; n < end && n < total; ++n)
            loudest = qMax(loudest, qAbs(int(qint16(bytes[2 * n] | (bytes[2 * n + 1] << 8)))));
        peaks << qMin(1.0f, float(loudest) / 32767.0f);
    }
    return peaks;
}

// ---------------------------------------------------------------------------
// Afspeellijsten
// ---------------------------------------------------------------------------
QByteArray writePlaylist(const QStringList &files)
{
    return ("#EXTM3U\n" + files.join('\n') + '\n').toUtf8();
}

QStringList readPlaylist(const QByteArray &m3u, const QString &folder)
{
    QStringList files;
    const QStringList lines = QString::fromUtf8(m3u).split('\n');
    for (QString line : lines) {
        line = line.trimmed();
        if (line.startsWith(QChar(0xfeff)))
            line.remove(0, 1);
        if (line.isEmpty() || line.startsWith('#') || line.contains("://")) // files only, no internet streams
            continue;
        files << QDir::cleanPath(QFileInfo(line).isAbsolute() ? line : folder + '/' + line);
    }
    return files;
}

MediaTags parseMediaTags(const QByteArray &ffprobeJson)
{
    const QJsonObject root = QJsonDocument::fromJson(ffprobeJson).object();
    QList<QJsonObject> places{root["format"].toObject()["tags"].toObject()};
    for (const auto &stream : root["streams"].toArray()) // Ogg keeps them here
        places << stream.toObject()["tags"].toObject();
    MediaTags tags;
    for (const QJsonObject &place : std::as_const(places)) {
        for (auto it = place.begin(); it != place.end(); ++it) {
            const QString key = it.key().toLower(), value = it.value().toString().trimmed();
            QString *field = key == "artist" ? &tags.artist : key == "album" ? &tags.album : key == "title" ? &tags.title : nullptr;
            if (field && field->isEmpty())
                *field = value;
        }
    }
    return tags;
}

// ---------------------------------------------------------------------------
// Knipprogramma
// ---------------------------------------------------------------------------
QImage cutOut(const QImage &image, const QPainterPath &outline)
{
    const QRect area = outline.boundingRect().toAlignedRect().intersected(image.rect());
    if (area.isEmpty())
        return {};
    QImage out(area.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setClipPath(outline.translated(-area.topLeft()));
    p.drawImage(QPoint(0, 0), image, area);
    return out;
}

QImage withBorder(const QImage &image, const QColor &color, int width)
{
    if (image.isNull() || width < 1)
        return image;
    QImage out(image.size() + QSize(2 * width, 2 * width), QImage::Format_ARGB32_Premultiplied);
    out.fill(color);
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_Source); // see-through parts stay see-through
    p.drawImage(width, width, image);
    return out;
}

void removeOldFiles(const QString &folder)
{
    const auto files = QDir(folder).entryInfoList({"Knipsel-*.png"}, QDir::Files);
    for (const QFileInfo &file : files) {
        if (file.lastModified().secsTo(QDateTime::currentDateTime()) > 3600)
            QFile::remove(file.absoluteFilePath());
    }
}

// ---------------------------------------------------------------------------
// Terminal
// ---------------------------------------------------------------------------
QList<int> matchCommands(const QStringList &names, const QString &typed)
{
    const QStringList words = typed.toLower().split(' ', Qt::SkipEmptyParts);
    QList<int> front, rest;
    for (int i = 0; i < names.size(); ++i) {
        const QString name = names.at(i).toLower();
        if (!std::all_of(words.cbegin(), words.cend(), [&name](const QString &w) { return name.contains(w); }))
            continue;
        (!words.isEmpty() && name.startsWith(words.first()) ? front : rest) << i;
    }
    return front + rest;
}

// ---------------------------------------------------------------------------
// Vensters
// ---------------------------------------------------------------------------
bool keepOnTop(QWidget *inside, bool on)
{
    QWidget *top = inside ? inside->window() : nullptr;
    // An app inside the shell shares its window with the desktop, and Wayland has no such request
    if (!top || top->inherits("Desktop") || !DisplayBackend::isX11() || QStandardPaths::findExecutable("wmctrl").isEmpty())
        return false;
    return QProcess::startDetached("wmctrl", {"-i", "-r", QString("0x%1").arg(quint64(top->winId()), 0, 16),
                                              "-b", on ? "add,above" : "remove,above"});
}

} // namespace AppTools
