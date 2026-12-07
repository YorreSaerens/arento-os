#pragma once
#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QList>
#include <QMap>
#include <QPair>
#include <QPointF>
#include <QRect>
#include <QSplitter>
#include <QString>
#include <QStringList>
#include <QWidget>

namespace ProApps2 {

// 1. VT100/ANSI Terminal Emulator (real PTY, split-panes, profiles, clickable URLs, color schemes)
struct TerminalProfile {
    QString name;      // Bash, Zsh, Fish, SSH, Distrobox
    QString command;
    QString colorScheme; // Arento Dark, Solarized, Nord, One Dark
};

QList<TerminalProfile> defaultTerminalProfiles();
QStringList terminalColorSchemes();
QString stripAnsiEscapeSequences(const QString &vt100Text);
QStringList extractClickableUrls(const QString &text);

class ProTerminalWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ProTerminalWidget(const TerminalProfile &profile = {}, QWidget *parent = nullptr);
    void splitPane(Qt::Orientation orientation);
    int paneCount() const { return m_paneCount; }
    void setColorScheme(const QString &scheme);
    QString colorScheme() const { return m_scheme; }

private:
    QSplitter *m_rootSplitter = nullptr;
    QString m_scheme = "Arento Dark";
    int m_paneCount = 1;
};

// 2. Full Mail & Calendar Client (IMAP/SMTP/JMAP/CalDAV + offline cache, folders, search, attachments, reminders)
struct MailAccountConfig {
    QString email;
    QString protocol; // "IMAP", "JMAP"
    QString imapHost;
    int imapPort = 993;
    QString smtpHost;
    int smtpPort = 587;
    QString calDavUrl;
};

struct MailMessage {
    QString id;
    QString folder; // Postvak IN, Verzonden, Concepten, Archief, Prullenbak
    QString from;
    QString subject;
    QString body;
    QStringList attachments;
    QDateTime date;
    bool unread = true;
};

struct CalendarReminder {
    QString id;
    QString title;
    QDateTime start;
    int remindMinutesBefore = 15;
};

class OfflineMailCalendarStore {
public:
    static void saveMessage(const MailMessage &msg);
    static QList<MailMessage> messagesInFolder(const QString &folder);
    static QList<MailMessage> searchMessages(const QString &query);
    static void addReminder(const CalendarReminder &rem);
    static QList<CalendarReminder> upcomingReminders();
    static void clearForTests();
};

// 3. Contacts CardDAV Sync (Nextcloud / Google Contacts / Fastmail vCard)
struct ContactCard {
    QString uid;
    QString fullName;
    QString email;
    QString phone;
    QString org;
};

QString serializeVCard(const ContactCard &c);
ContactCard parseVCard(const QString &vcardText);
QStringList supportedCardDavProviders();

// 4. Interactive OSM Maps App (slippy tiles, pan/zoom, OSRM/Valhalla routing, favorites, offline cache)
struct OsmTileCoord { int x = 0; int y = 0; int z = 12; };
struct GeoPoint { double lat = 50.8503; double lon = 4.3517; QString label; };

OsmTileCoord lonLatToTile(double lon, double lat, int zoom);
QString buildOsrmRouteUrl(const GeoPoint &from, const GeoPoint &to, const QString &mode); // driving, cycling, foot
double haversineDistanceKm(const GeoPoint &a, const GeoPoint &b);

class ProMapsWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ProMapsWidget(QWidget *parent = nullptr);
    void setCenter(double lat, double lon, int zoom);
    int zoomLevel() const { return m_zoom; }
    void addFavorite(const GeoPoint &pt);
    QList<GeoPoint> favorites() const { return m_favorites; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    double m_lat = 50.8503;
    double m_lon = 4.3517;
    int m_zoom = 12;
    QList<GeoPoint> m_favorites;
};

// 5. Extended Weather Pro (hourly temp graph, radar, UV, AQI, sunrise/sunset, multi-city)
struct WeatherCityData {
    QString city;
    double currentTempC = 18.0;
    QList<double> hourlyTempsC;
    int uvIndex = 3;
    int aqi = 24;
    QString sunrise = "06:42";
    QString sunset = "20:15";
    int rainChancePct = 20;
};

class ProWeatherWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ProWeatherWidget(const QList<WeatherCityData> &cities, QWidget *parent = nullptr);
    int cityCount() const { return m_cities.size(); }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QList<WeatherCityData> m_cities;
    int m_activeCity = 0;
};

// 6. Photos Pro (free crop, exposure/contrast/saturation/warmth/vignette, red-eye, RAW, local search, albums, video trim)
struct PhotoAdjustments {
    double exposure = 0.0;    // -1.0 .. +1.0
    double contrast = 0.0;    // -1.0 .. +1.0
    double saturation = 0.0;  // -1.0 .. +1.0
    double warmth = 0.0;      // -1.0 .. +1.0
    double vignette = 0.0;    //  0.0 .. +1.0
};

QImage applyPhotoAdjustments(const QImage &src, const PhotoAdjustments &adj);
QImage applyRedEyeReduction(const QImage &src, const QRect &eyeRegion);
QStringList buildRawDecodeCommand(const QString &rawFilePath);
QStringList buildVideoTrimCommand(const QString &inputPath, const QString &outputPath, double startSec, double endSec);

// 7. Video Editor (Clipchamp-equivalent: timeline cuts, transitions, text titles, music track, HW export)
struct VideoClipItem {
    QString sourcePath;
    double inSec = 0.0;
    double outSec = 5.0;
    QString transition = "fade"; // none, fade, wipe
    QString titleOverlay;
};

struct VideoTimelineProject {
    QList<VideoClipItem> clips;
    QString musicTrackPath;
    bool hardwareAccel = true;
};

QStringList buildVideoExportCommand(const VideoTimelineProject &proj, const QString &outputMp4);

// 8. Paint Pro (unlimited layers + opacity + blend modes, lasso/rect selection, flood fill, eyedropper, shapes, rembg)
enum class BlendMode { Normal = 0, Multiply = 1, Screen = 2, Overlay = 3 };

struct PaintLayer {
    QString name;
    QImage canvas;
    double opacity = 1.0;
    BlendMode blend = BlendMode::Normal;
    bool visible = true;
};

QImage compositePaintLayers(const QList<PaintLayer> &layers, const QSize &size);
int floodFillImage(QImage &img, const QPoint &seed, const QColor &fillColor);
QStringList buildRembgCommand(const QString &inputPath, const QString &outputPath);

// 9. Notepad Pro (hunspell spellcheck, UTF-8/UTF-16/ISO-8859-1 encoding, regex find/replace, syntax, 100MB+ chunked load)
QString regexFindAndReplace(const QString &text, const QString &pattern, const QString &replacement, int *matchCountOut = nullptr);
QByteArray encodeTextWithCharset(const QString &text, const QString &encodingName); // "UTF-8", "UTF-16", "ISO-8859-1"
QString readLargeLogChunk(const QString &filePath, qint64 byteOffset, qint64 maxBytes = 65536);

// 10. Snipping Tool Pro (PipeWire screen recording + mic/system audio, 3/5/10s timer, redaction, clickable OCR actions)
struct OcrAction {
    QString kind;  // "url", "email", "phone"
    QString value;
};

QStringList buildScreenRecordCommand(const QString &outputMp4, bool withMic, bool withSystemAudio, int delaySec);
QImage applyRedactionBars(const QImage &src, const QList<QRect> &rects);
QList<OcrAction> extractClickableOcrActions(const QString &ocrText);

// 11. Calculator Pro (arbitrary math formula parser, multi-function graphing, intersections, ECB XML currency)
class ProMathParser {
public:
    static double evaluate(const QString &expr, double xValue, bool *okOut = nullptr);
    static QList<QPointF> findIntersections(const QString &exprA, const QString &exprB,
                                            double xMin, double xMax, int samples = 400);
};

QMap<QString, double> parseEcbCurrencyXml(const QByteArray &xmlData);

// 12. Clock Pro (weekday alarms Ma-Zo, custom sound, snooze, graphical world-time comparator)
struct ProAlarm {
    QString id;
    int hour = 7;
    int minute = 0;
    int weekdayMask = 0x1F; // bit 0=Mon .. bit 6=Sun (0x1F = Mon-Fri)
    QString soundPath;
    bool enabled = true;
    int snoozeMinutes = 9;
};

bool alarmMatchesWeekday(const ProAlarm &alarm, int qtDayOfWeek); // Qt::DayOfWeek 1=Mon..7=Sun

class WorldTimeCompareWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WorldTimeCompareWidget(const QStringList &tzIds, QWidget *parent = nullptr);
    int timezoneCount() const { return m_tzIds.size(); }
protected:
    void paintEvent(QPaintEvent *event) override;
private:
    QStringList m_tzIds;
};

} // namespace ProApps2
