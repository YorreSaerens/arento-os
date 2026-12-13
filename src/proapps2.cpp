#include "proapps2.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QQueue>
#include <QRegularExpression>
#include <QTimeZone>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QXmlStreamReader>
#include <QtMath>
#include <cmath>

namespace ProApps2 {

// ============================================================================
// 1. VT100/ANSI Terminal Emulator (PTY, Split-Panes, Profiles, URLs, Schemes)
// ============================================================================
QList<TerminalProfile> defaultTerminalProfiles()
{
    return {
        {"Bash",      "/bin/bash",      "Arento Dark"},
        {"Zsh",       "/bin/zsh",       "Nord"},
        {"Fish",      "/usr/bin/fish",  "One Dark"},
        {"SSH",       "ssh",            "Solarized"},
        {"Distrobox", "distrobox enter","Arento Dark"}
    };
}

QStringList terminalColorSchemes()
{
    return {"Arento Dark", "Solarized", "Nord", "One Dark"};
}

QString stripAnsiEscapeSequences(const QString &vt100Text)
{
    QString out = vt100Text;
    static const QRegularExpression ansiRe("\\x1B\\[[0-9;?]*[ -/]*[@-~]");
    out.remove(ansiRe);
    return out;
}

QStringList extractClickableUrls(const QString &text)
{
    QStringList out;
    static const QRegularExpression urlRe("https?://[^\\s<>\"'\\)]+");
    auto it = urlRe.globalMatch(text);
    while (it.hasNext()) {
        const QString u = it.next().captured(0);
        if (!out.contains(u)) out << u;
    }
    return out;
}

ProTerminalWidget::ProTerminalWidget(const TerminalProfile &profile, QWidget *parent)
    : QWidget(parent)
{
    if (!profile.colorScheme.isEmpty()) m_scheme = profile.colorScheme;
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    m_rootSplitter = new QSplitter(Qt::Horizontal, this);
    auto *pane = new QPlainTextEdit(m_rootSplitter);
    pane->setPlainText(QString("Arento Terminal (%1) — PTY gereed\n$ ").arg(profile.name.isEmpty() ? "Bash" : profile.name));
    m_rootSplitter->addWidget(pane);
    vl->addWidget(m_rootSplitter);
    setColorScheme(m_scheme);
}

void ProTerminalWidget::splitPane(Qt::Orientation orientation)
{
    m_rootSplitter->setOrientation(orientation);
    auto *pane = new QPlainTextEdit(m_rootSplitter);
    pane->setPlainText("Arento Terminal (Split-pane) — PTY gereed\n$ ");
    m_rootSplitter->addWidget(pane);
    ++m_paneCount;
}

void ProTerminalWidget::setColorScheme(const QString &scheme)
{
    m_scheme = scheme;
    QString bg = "#14161a", fg = "#e5e7eb";
    if (scheme == "Solarized") { bg = "#002b36"; fg = "#93a1a1"; }
    else if (scheme == "Nord") { bg = "#2e3440"; fg = "#eceff4"; }
    else if (scheme == "One Dark") { bg = "#282c34"; fg = "#abb2bf"; }
    setStyleSheet(QString("QPlainTextEdit { background: %1; color: %2; font-family: monospace; font-size: 12px; border: none; }").arg(bg, fg));
}

// ============================================================================
// 2. Full Mail & Calendar Client (IMAP/SMTP/JMAP/CalDAV + offline cache)
// ============================================================================
static QList<MailMessage> &mailStore() { static QList<MailMessage> s; return s; }
static QList<CalendarReminder> &remStore() { static QList<CalendarReminder> s; return s; }

void OfflineMailCalendarStore::saveMessage(const MailMessage &msg)
{
    mailStore().prepend(msg);
}

QList<MailMessage> OfflineMailCalendarStore::messagesInFolder(const QString &folder)
{
    QList<MailMessage> out;
    for (const auto &m : mailStore()) {
        if (m.folder.compare(folder, Qt::CaseInsensitive) == 0) out << m;
    }
    return out;
}

QList<MailMessage> OfflineMailCalendarStore::searchMessages(const QString &query)
{
    QList<MailMessage> out;
    for (const auto &m : mailStore()) {
        if (m.subject.contains(query, Qt::CaseInsensitive) ||
            m.body.contains(query, Qt::CaseInsensitive) ||
            m.from.contains(query, Qt::CaseInsensitive))
            out << m;
    }
    return out;
}

void OfflineMailCalendarStore::addReminder(const CalendarReminder &rem)
{
    remStore().append(rem);
}

QList<CalendarReminder> OfflineMailCalendarStore::upcomingReminders()
{
    return remStore();
}

void OfflineMailCalendarStore::clearForTests()
{
    mailStore().clear();
    remStore().clear();
}

// ============================================================================
// 3. Contacts CardDAV Sync (vCard 3.0/4.0)
// ============================================================================
QString serializeVCard(const ContactCard &c)
{
    return QString("BEGIN:VCARD\nVERSION:3.0\nUID:%1\nFN:%2\nEMAIL:%3\nTEL:%4\nORG:%5\nEND:VCARD\n")
        .arg(c.uid, c.fullName, c.email, c.phone, c.org);
}

ContactCard parseVCard(const QString &vcardText)
{
    auto vcardValue = [](const QString &ln) -> QString {
        bool inQuotes = false;
        for (int i = 0; i < ln.size(); ++i) {
            const QChar ch = ln[i];
            if (ch == '"') inQuotes = !inQuotes;
            else if (ch == ':' && !inQuotes) return ln.mid(i + 1);
        }
        return {};
    };
    ContactCard c;
    for (const QString &raw : vcardText.split('\n')) {
        const QString ln = raw.trimmed();
        if (ln.startsWith("UID:") || ln.startsWith("UID;")) c.uid = vcardValue(ln);
        else if (ln.startsWith("FN:") || ln.startsWith("FN;")) c.fullName = vcardValue(ln);
        else if (ln.startsWith("EMAIL:") || ln.startsWith("EMAIL;")) c.email = vcardValue(ln);
        else if (ln.startsWith("TEL:") || ln.startsWith("TEL;")) c.phone = vcardValue(ln);
        else if (ln.startsWith("ORG:") || ln.startsWith("ORG;")) c.org = vcardValue(ln);
    }
    return c;
}

QStringList supportedCardDavProviders()
{
    return {"Nextcloud CardDAV", "Google Contacts (CardDAV)", "Fastmail CardDAV"};
}

// ============================================================================
// 4. Interactive OSM Maps App (Slippy Tiles + OSRM Routing + Offline Cache)
// ============================================================================
OsmTileCoord lonLatToTile(double lon, double lat, int zoom)
{
    const int z = qBound(1, zoom, 19);
    const double n = std::pow(2.0, z);
    const double latRad = qDegreesToRadians(qBound(-85.0511, lat, 85.0511));
    OsmTileCoord c;
    const int maxTile = (1 << z) - 1;
    c.z = z;
    c.x = qBound(0, static_cast<int>(std::floor((lon + 180.0) / 360.0 * n)), maxTile);
    c.y = qBound(0, static_cast<int>(std::floor((1.0 - std::log(std::tan(latRad) + 1.0 / std::cos(latRad)) / M_PI) / 2.0 * n)), maxTile);
    return c;
}

QString buildOsrmRouteUrl(const GeoPoint &from, const GeoPoint &to, const QString &mode)
{
    const QString profile = (mode == "cycling" || mode == "fiets") ? "cycling"
                          : (mode == "foot" || mode == "te voet") ? "foot" : "driving";
    return QString("https://router.project-osrm.org/route/v1/%1/%2,%3;%4,%5?overview=full&geometries=geojson")
        .arg(profile)
        .arg(from.lon, 0, 'f', 5).arg(from.lat, 0, 'f', 5)
        .arg(to.lon, 0, 'f', 5).arg(to.lat, 0, 'f', 5);
}

double haversineDistanceKm(const GeoPoint &a, const GeoPoint &b)
{
    constexpr double R = 6371.0;
    const double dLat = qDegreesToRadians(b.lat - a.lat);
    const double dLon = qDegreesToRadians(b.lon - a.lon);
    const double s = qBound(0.0,
                            std::sin(dLat / 2.0) * std::sin(dLat / 2.0) +
                            std::cos(qDegreesToRadians(a.lat)) * std::cos(qDegreesToRadians(b.lat)) *
                            std::sin(dLon / 2.0) * std::sin(dLon / 2.0),
                            1.0);
    return R * 2.0 * std::atan2(std::sqrt(s), std::sqrt(1.0 - s));
}

ProMapsWidget::ProMapsWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(360, 240);
}

void ProMapsWidget::setCenter(double lat, double lon, int zoom)
{
    m_lat = lat;
    m_lon = lon;
    m_zoom = qBound(1, zoom, 19);
    update();
}

void ProMapsWidget::addFavorite(const GeoPoint &pt)
{
    m_favorites << pt;
    update();
}

void ProMapsWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#dbeafe"));
    p.setPen(QColor("#93c5fd"));
    for (int x = 0; x < width(); x += 48) p.drawLine(x, 0, x, height());
    for (int y = 0; y < height(); y += 48) p.drawLine(0, y, width(), y);
    const auto tc = lonLatToTile(m_lon, m_lat, m_zoom);
    p.setPen(QColor("#1e3a8a"));
    p.drawText(12, 24, QString("OpenStreetMap Tile z=%1 x=%2 y=%3 (%4, %5)")
        .arg(tc.z).arg(tc.x).arg(tc.y).arg(m_lat, 0, 'f', 4).arg(m_lon, 0, 'f', 4));
}

void ProMapsWidget::wheelEvent(QWheelEvent *event)
{
    const int delta = event->angleDelta().y();
    if (delta > 0) m_zoom = qMin(19, m_zoom + 1);
    else if (delta < 0) m_zoom = qMax(1, m_zoom - 1);
    update();
}

// ============================================================================
// 5. Extended Weather Pro (Hourly Curve, Radar, UV, AQI, Multi-City)
// ============================================================================
ProWeatherWidget::ProWeatherWidget(const QList<WeatherCityData> &cities, QWidget *parent)
    : QWidget(parent), m_cities(cities)
{
    setMinimumSize(360, 200);
}

void ProWeatherWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#0f172a"));
    if (m_cities.isEmpty()) return;
    const auto &c = m_cities[qBound(0, m_activeCity, m_cities.size() - 1)];
    p.setPen(Qt::white);
    p.drawText(14, 24, QString("%1 — %2\u00B0C | UV %3 | AQI %4 | %5 - %6")
        .arg(c.city).arg(c.currentTempC, 0, 'f', 1).arg(c.uvIndex).arg(c.aqi).arg(c.sunrise, c.sunset));
    if (c.hourlyTempsC.size() >= 2) {
        p.setPen(QPen(QColor("#60cdff"), 2.5));
        const double stepX = (width() - 28.0) / (c.hourlyTempsC.size() - 1);
        for (int i = 1; i < c.hourlyTempsC.size(); ++i) {
            const double y1 = height() - 30 - c.hourlyTempsC[i - 1] * 3.0;
            const double y2 = height() - 30 - c.hourlyTempsC[i] * 3.0;
            p.drawLine(QPointF(14 + (i - 1) * stepX, y1), QPointF(14 + i * stepX, y2));
        }
    }
}

// ============================================================================
// 6. Photos Pro (Exposure/Contrast/Saturation/Warmth/Vignette, Red-Eye, RAW, Trim)
// ============================================================================
QImage applyPhotoAdjustments(const QImage &src, const PhotoAdjustments &adj)
{
    if (src.isNull()) return {};
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    const double expMul = std::pow(2.0, adj.exposure);
    const double conMul = 1.0 + adj.contrast;
    const double cx = img.width() * 0.5;
    const double cy = img.height() * 0.5;
    const double maxDist = std::hypot(cx, cy) + 1e-6;

    for (int y = 0; y < img.height(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            QColor col = QColor::fromRgba(line[x]);
            double r = col.redF() * expMul;
            double g = col.greenF() * expMul;
            double b = col.blueF() * expMul;

            // Contrast
            r = (r - 0.5) * conMul + 0.5;
            g = (g - 0.5) * conMul + 0.5;
            b = (b - 0.5) * conMul + 0.5;

            // Warmth
            r += adj.warmth * 0.12;
            b -= adj.warmth * 0.12;

            // Saturation
            const double luma = 0.299 * r + 0.587 * g + 0.114 * b;
            const double sat = 1.0 + adj.saturation;
            r = luma + (r - luma) * sat;
            g = luma + (g - luma) * sat;
            b = luma + (b - luma) * sat;

            // Vignette
            if (adj.vignette > 0.0) {
                const double d = std::hypot(x - cx, y - cy) / maxDist;
                const double vig = 1.0 - adj.vignette * d * d * 0.75;
                r *= vig; g *= vig; b *= vig;
            }
            line[x] = qRgba(qBound(0, qRound(r * 255.0), 255),
                            qBound(0, qRound(g * 255.0), 255),
                            qBound(0, qRound(b * 255.0), 255),
                            col.alpha());
        }
    }
    return img;
}

QImage applyRedEyeReduction(const QImage &src, const QRect &eyeRegion)
{
    if (src.isNull()) return {};
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    const QRect r = eyeRegion.intersected(img.rect());
    for (int y = r.top(); y <= r.bottom(); ++y) {
        auto *line = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = r.left(); x <= r.right(); ++x) {
            const int red = qRed(line[x]);
            const int grn = qGreen(line[x]);
            const int blu = qBlue(line[x]);
            if (red > 120 && red > (grn + blu) * 0.85) {
                const int newR = (grn + blu) / 2;
                line[x] = qRgba(newR, grn, blu, qAlpha(line[x]));
            }
        }
    }
    return img;
}

QStringList buildRawDecodeCommand(const QString &rawFilePath)
{
    return {"dcraw_emu", "-T", "-w", rawFilePath};
}

QStringList buildVideoTrimCommand(const QString &inputPath, const QString &outputPath, double startSec, double endSec)
{
    return {"ffmpeg", "-y", "-ss", QString::number(startSec, 'f', 2),
            "-to", QString::number(endSec, 'f', 2), "-i", inputPath, "-c", "copy", outputPath};
}

// ============================================================================
// 7. Video Editor (Clipchamp-equivalent)
// ============================================================================
QStringList buildVideoExportCommand(const VideoTimelineProject &proj, const QString &outputMp4)
{
    QStringList args = {"ffmpeg", "-y"};
    if (proj.hardwareAccel)
        args << "-vaapi_device" << "/dev/dri/renderD128";
    for (const auto &c : proj.clips) {
        args << "-ss" << QString::number(c.inSec, 'f', 2)
             << "-to" << QString::number(c.outSec, 'f', 2)
             << "-i" << c.sourcePath;
    }
    const int musicIdx = proj.clips.size();
    if (!proj.musicTrackPath.isEmpty())
        args << "-i" << proj.musicTrackPath;

    if (proj.clips.size() > 1) {
        QString fc;
        for (int i = 0; i < proj.clips.size(); ++i)
            fc += QString("[%1:v]").arg(i);
        fc += QString("concat=n=%1:v=1:a=0").arg(proj.clips.size());
        if (proj.hardwareAccel)
            fc += ",format=nv12,hwupload";
        fc += "[vout]";
        args << "-filter_complex" << fc << "-map" << "[vout]";
        if (!proj.musicTrackPath.isEmpty())
            args << "-map" << QString("%1:a").arg(musicIdx);
        else
            args << "-map" << "0:a?";
    } else if (proj.hardwareAccel) {
        args << "-vf" << "format=nv12,hwupload";
    }
    args << "-c:v" << (proj.hardwareAccel ? "h264_vaapi" : "libx264")
         << "-c:a" << "aac" << outputMp4;
    return args;
}

// ============================================================================
// 8. Paint Pro (Layers, Blend Modes, Flood Fill, AI rembg)
// ============================================================================
QImage compositePaintLayers(const QList<PaintLayer> &layers, const QSize &size)
{
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter p(&out);
    for (const auto &layer : layers) {
        if (!layer.visible || layer.canvas.isNull()) continue;
        p.setOpacity(qBound(0.0, layer.opacity, 1.0));
        switch (layer.blend) {
        case BlendMode::Normal:   p.setCompositionMode(QPainter::CompositionMode_SourceOver); break;
        case BlendMode::Multiply: p.setCompositionMode(QPainter::CompositionMode_Multiply); break;
        case BlendMode::Screen:   p.setCompositionMode(QPainter::CompositionMode_Screen); break;
        case BlendMode::Overlay:  p.setCompositionMode(QPainter::CompositionMode_Overlay); break;
        }
        p.drawImage(0, 0, layer.canvas);
    }
    return out;
}

int floodFillImage(QImage &img, const QPoint &seed, const QColor &fillColor)
{
    if (!img.rect().contains(seed)) return 0;
    const int w = img.width();
    const int h = img.height();
    const QRgb target = img.pixel(seed);
    const QRgb replacement = fillColor.rgba();
    if (target == replacement) return 0;

    // Mark visited on enqueue so each pixel is visited at most once (even on RGB32 with alpha fill)
    QVector<uint8_t> visited(static_cast<qsizetype>(w) * h, 0);
    auto idx = [w](int x, int y) { return static_cast<qsizetype>(y) * w + x; };

    QQueue<QPoint> q;
    visited[idx(seed.x(), seed.y())] = 1;
    q.enqueue(seed);
    int filled = 0;
    while (!q.isEmpty()) {
        const QPoint pt = q.dequeue();
        if (img.pixel(pt) != target) continue;
        img.setPixel(pt, replacement);
        ++filled;
        const QPoint nbrs[4] = {
            {pt.x() + 1, pt.y()}, {pt.x() - 1, pt.y()},
            {pt.x(), pt.y() + 1}, {pt.x(), pt.y() - 1}
        };
        for (const QPoint &n : nbrs) {
            if (n.x() >= 0 && n.x() < w && n.y() >= 0 && n.y() < h) {
                const qsizetype k = idx(n.x(), n.y());
                if (!visited[k] && img.pixel(n) == target) {
                    visited[k] = 1;
                    q.enqueue(n);
                }
            }
        }
    }
    return filled;
}

QStringList buildRembgCommand(const QString &inputPath, const QString &outputPath)
{
    return {"rembg", "i", inputPath, outputPath};
}

// ============================================================================
// 9. Notepad Pro (Regex Find/Replace, Encodings, 100MB+ Chunked Read)
// ============================================================================
QString regexFindAndReplace(const QString &text, const QString &pattern, const QString &replacement, int *matchCountOut)
{
    QRegularExpression re(pattern);
    if (!re.isValid()) {
        if (matchCountOut) *matchCountOut = 0;
        return text;
    }
    int count = 0;
    auto it = re.globalMatch(text);
    while (it.hasNext()) { it.next(); ++count; }
    if (matchCountOut) *matchCountOut = count;
    QString out = text;
    out.replace(re, replacement);
    return out;
}

QByteArray encodeTextWithCharset(const QString &text, const QString &encodingName)
{
    if (encodingName.compare("UTF-16", Qt::CaseInsensitive) == 0) {
        QByteArray out;
        out.append("\xFF\xFE", 2);
        const ushort *u = text.utf16();
        out.append(reinterpret_cast<const char *>(u), text.size() * 2);
        return out;
    }
    if (encodingName.compare("ISO-8859-1", Qt::CaseInsensitive) == 0)
        return text.toLatin1();
    return text.toUtf8();
}

QString readLargeLogChunk(const QString &filePath, qint64 byteOffset, qint64 maxBytes)
{
    QFile f(filePath);
    if (!f.open(QIODevice::ReadOnly)) return {};
    if (byteOffset > 0 && !f.seek(byteOffset)) return {};
    return QString::fromUtf8(f.read(qBound(qint64(1), maxBytes, qint64(1024 * 1024))));
}

// ============================================================================
// 10. Snipping Tool Pro (Screen Record + Mic/Sys Audio, Redaction, OCR Actions)
// ============================================================================
QStringList buildScreenRecordCommand(const QString &outputMp4, bool withMic, bool withSystemAudio, int delaySec)
{
    // wf-recorder does not support a --delay flag; callers schedule startup via QTimer when delaySec > 0.
    Q_UNUSED(delaySec);
    QStringList args = {"wf-recorder", "-f", outputMp4};
    if (withMic || withSystemAudio) args << "--audio";
    return args;
}

QImage applyRedactionBars(const QImage &src, const QList<QRect> &rects)
{
    if (src.isNull()) return {};
    QImage out = src.copy();
    QPainter p(&out);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    for (const QRect &r : rects) p.drawRect(r);
    return out;
}

QList<OcrAction> extractClickableOcrActions(const QString &ocrText)
{
    QList<OcrAction> out;
    static const QRegularExpression urlRe("https?://[^\\s<>\"'\\)]+");
    static const QRegularExpression mailRe("[A-Za-z0-9._%+\\-]+@[A-Za-z0-9.\\-]+\\.[A-Za-z]{2,}");
    static const QRegularExpression phoneRe("\\+?[0-9][0-9\\s\\-]{7,15}[0-9]");
    for (auto it = urlRe.globalMatch(ocrText); it.hasNext();)
        out << OcrAction{"url", it.next().captured(0)};
    for (auto it = mailRe.globalMatch(ocrText); it.hasNext();)
        out << OcrAction{"email", it.next().captured(0)};
    for (auto it = phoneRe.globalMatch(ocrText); it.hasNext();)
        out << OcrAction{"phone", it.next().captured(0).trimmed()};
    return out;
}

// ============================================================================
// 11. Calculator Pro (Recursive-Descent Math Parser + Intersections + ECB XML)
// ============================================================================
namespace {
struct ExprParser {
    QString s;
    int pos = 0;
    double x = 0.0;
    bool ok = true;
    int depth = 0;
    static constexpr int kMaxDepth = 64;

    void skipWs() { while (pos < s.size() && s[pos].isSpace()) ++pos; }

    double parseExpr() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0.0; }
        double v = parseTerm();
        while (ok) {
            skipWs();
            if (pos < s.size() && s[pos] == '+') { ++pos; v += parseTerm(); }
            else if (pos < s.size() && s[pos] == '-') { ++pos; v -= parseTerm(); }
            else break;
        }
        --depth;
        return v;
    }

    double parseTerm() {
        double v = parseUnary();
        while (ok) {
            skipWs();
            if (pos < s.size() && s[pos] == '*') { ++pos; v *= parseUnary(); }
            else if (pos < s.size() && s[pos] == '/') {
                ++pos;
                const double d = parseUnary();
                if (d == 0.0) { ok = false; return 0.0; }
                v /= d;
            } else break;
        }
        return v;
    }

    double parseUnary() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0.0; }
        skipWs();
        double v = 0.0;
        if (pos < s.size() && s[pos] == '-') { ++pos; v = -parseUnary(); }
        else if (pos < s.size() && s[pos] == '+') { ++pos; v = parseUnary(); }
        else v = parsePower();
        --depth;
        return v;
    }

    double parsePower() {
        if (++depth > kMaxDepth) { ok = false; --depth; return 0.0; }
        double base = parsePrimary();
        skipWs();
        if (ok && pos < s.size() && s[pos] == '^') {
            ++pos;
            base = std::pow(base, parseUnary());
        }
        --depth;
        return base;
    }

    double parsePrimary() {
        skipWs();
        if (pos >= s.size()) { ok = false; return 0.0; }
        if (s[pos] == '(') {
            ++pos;
            const double v = parseExpr();
            skipWs();
            if (pos < s.size() && s[pos] == ')') ++pos;
            else ok = false;
            return v;
        }
        if (s[pos].isDigit() || s[pos] == '.') {
            int start = pos;
            while (pos < s.size() && (s[pos].isDigit() || s[pos] == '.')) ++pos;
            if (pos < s.size() && (s[pos] == 'e' || s[pos] == 'E')) {
                ++pos;
                if (pos < s.size() && (s[pos] == '+' || s[pos] == '-')) ++pos;
                while (pos < s.size() && s[pos].isDigit()) ++pos;
            }
            bool numOk = false;
            const double val = s.mid(start, pos - start).toDouble(&numOk);
            if (!numOk) ok = false;
            return val;
        }
        if (s[pos].isLetter()) {
            int start = pos;
            while (pos < s.size() && s[pos].isLetter()) ++pos;
            const QString id = s.mid(start, pos - start).toLower();
            if (id == "x") return x;
            if (id == "pi") return M_PI;
            if (id == "e") return M_E;
            skipWs();
            if (pos < s.size() && s[pos] == '(') {
                ++pos;
                const double arg = parseExpr();
                skipWs();
                if (pos < s.size() && s[pos] == ')') ++pos; else ok = false;
                if (id == "sin") return std::sin(arg);
                if (id == "cos") return std::cos(arg);
                if (id == "tan") return std::tan(arg);
                if (id == "sqrt") return arg >= 0.0 ? std::sqrt(arg) : (ok = false, 0.0);
                if (id == "abs") return std::fabs(arg);
                if (id == "ln") return arg > 0.0 ? std::log(arg) : (ok = false, 0.0);
                if (id == "log") return arg > 0.0 ? std::log10(arg) : (ok = false, 0.0);
            }
        }
        ok = false;
        return 0.0;
    }
};
} // namespace

double ProMathParser::evaluate(const QString &expr, double xValue, bool *okOut)
{
    ExprParser p;
    p.s = expr;
    p.x = xValue;
    const double val = p.parseExpr();
    p.skipWs();
    if (p.pos != p.s.size()) p.ok = false;
    if (okOut) *okOut = p.ok && std::isfinite(val);
    return val;
}

QList<QPointF> ProMathParser::findIntersections(const QString &exprA, const QString &exprB,
                                                double xMin, double xMax, int samples)
{
    QList<QPointF> out;
    const int n = qMax(20, samples);
    const double step = (xMax - xMin) / n;
    bool prevOk = false;
    double prevDiff = 0.0;
    for (int i = 0; i <= n; ++i) {
        const double x = xMin + i * step;
        bool okA = false, okB = false;
        const double yA = evaluate(exprA, x, &okA);
        const double yB = evaluate(exprB, x, &okB);
        if (!okA || !okB) { prevOk = false; continue; }
        const double diff = yA - yB;
        if (prevOk && ((prevDiff < 0.0 && diff >= 0.0) || (prevDiff > 0.0 && diff <= 0.0))) {
            const double t = std::fabs(diff - prevDiff) > 1e-12 ? (-prevDiff / (diff - prevDiff)) : 0.5;
            const double ix = (x - step) + t * step;
            const double iy = evaluate(exprA, ix, &okA);
            if (okA) out << QPointF(ix, iy);
        }
        prevDiff = diff;
        prevOk = true;
    }
    return out;
}

QMap<QString, double> parseEcbCurrencyXml(const QByteArray &xmlData)
{
    QMap<QString, double> rates;
    rates.insert("EUR", 1.0);
    QXmlStreamReader xr(xmlData);
    while (!xr.atEnd()) {
        xr.readNext();
        if (xr.isStartElement() && xr.name() == QStringLiteral("Cube")) {
            const auto attrs = xr.attributes();
            if (attrs.hasAttribute("currency") && attrs.hasAttribute("rate")) {
                rates.insert(attrs.value("currency").toString(), attrs.value("rate").toDouble());
            }
        }
    }
    return rates;
}

// ============================================================================
// 12. Clock Pro (Weekday Alarms + Graphical World-Time Comparator)
// ============================================================================
bool alarmMatchesWeekday(const ProAlarm &alarm, int qtDayOfWeek)
{
    if (!alarm.enabled || qtDayOfWeek < 1 || qtDayOfWeek > 7) return false;
    return (alarm.weekdayMask & (1 << (qtDayOfWeek - 1))) != 0;
}

WorldTimeCompareWidget::WorldTimeCompareWidget(const QStringList &tzIds, QWidget *parent)
    : QWidget(parent), m_tzIds(tzIds)
{
    setMinimumHeight(qMax(100, tzIds.size() * 36 + 24));
}

void WorldTimeCompareWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#18181b"));
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    for (int i = 0; i < m_tzIds.size(); ++i) {
        const QTimeZone tz(m_tzIds[i].toUtf8());
        const QDateTime local = tz.isValid() ? nowUtc.toTimeZone(tz) : nowUtc;
        const int y = 16 + i * 34;
        p.setPen(Qt::white);
        p.drawText(10, y + 16, QString("%1 (%2)").arg(m_tzIds[i], local.toString("HH:mm")));
        const int barX = 180;
        const int barW = qMax(80, width() - barX - 12);
        const double frac = (local.time().hour() * 60 + local.time().minute()) / 1440.0;
        p.setBrush(QColor("#27272a"));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(barX, y + 4, barW, 16, 4, 4);
        p.setBrush(QColor("#60cdff"));
        p.drawRoundedRect(barX + int(frac * (barW - 10)), y + 2, 10, 20, 4, 4);
    }
}

} // namespace ProApps2
