#pragma once
#include <QColor>
#include <QImage>
#include <QList>
#include <QMap>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QStringList>

namespace ProApps3 {

// 1. Geluidsrecorder Pro (waveform trim, noise filter, MP3/FLAC/OGG export, Whisper STT)
QStringList buildAudioExportCommand(const QString &inputWav, const QString &outputPath,
                                    const QString &format, double trimStartSec, double trimEndSec, bool noiseFilter);
QStringList buildWhisperTranscribeCommand(const QString &audioPath, const QString &modelName = "base");

// 2. Camera Pro (1080p/60fps record + audio, timer, Rule of Thirds, QR/barcode, Studio background blur)
QStringList buildCameraRecordCommand(const QString &videoDev, const QString &outputMp4, int fps = 60, bool withAudio = true);
QList<QLine> computeRuleOfThirdsGrid(const QRect &frameRect);
QStringList buildQrScanCommand(const QString &imagePath);
QImage applyStudioBackgroundBlur(const QImage &frame, const QRect &foregroundSubject);

// 3. Mediaspeler Pro (library scanner + album art, 10-band EQ, VA-API/NVDEC, chapters, mpv JSON-IPC)
struct MediaLibraryItem {
    QString filePath;
    QString title;
    QString albumArtPath;
    bool isVideo = false;
};

QList<MediaLibraryItem> scanMediaLibrary(const QStringList &dirs);
QString buildMpvEqualizerFilter(const QList<double> &tenBandDb); // 31Hz..16kHz
QStringList buildMpvHwDecodeArgs(const QString &backend, const QString &mediaPath, const QString &ipcSocket);
QByteArray buildMpvIpcSeekJson(double targetSeconds);

// 4. Taakbeheer Pro (per-core CPU, GPU 3D/Video/VRAM, disk latency & IOPS, startup impact, app history, affinity/ionice)
struct GpuEngineStats {
    int engine3dPct = 0;
    int videoDecodePct = 0;
    int vramUsedMb = 0;
    int vramTotalMb = 0;
};

struct DiskIoMetrics {
    QString device;
    double readIops = 0.0;
    double writeIops = 0.0;
    double avgLatencyMs = 0.0;
};

struct AppHistoryRecord {
    QString appName;
    double totalCpuSeconds = 0.0;
    qint64 totalNetworkBytes = 0;
};

GpuEngineStats parseNvidiaSmiStats(const QString &csvLine);
QString classifyStartupImpact(int bootDelayMs); // "Hoog", "Middel", "Laag"
QStringList buildAffinityCommand(qint64 pid, const QString &cpuList);
QStringList buildIoPriorityCommand(qint64 pid, int ioClass, int level);

// 5. Schijfbeheer Pro (UDisks2: parted/resize2fs, mkfs, label, LUKS2, SMART smartctl)
struct SmartHealthReport {
    bool passed = true;
    int temperatureC = 35;
    int reallocatedSectors = 0;
    int powerOnHours = 0;
};

QStringList buildPartitionResizeCommand(const QString &device, int partNum, const QString &newEnd);
QStringList buildFormatFilesystemCommand(const QString &partDev, const QString &fsType, const QString &label);
QStringList buildLuks2FormatCommand(const QString &partDev);
SmartHealthReport parseSmartctlOutput(const QString &smartOutput);

// 6. Configuratie-editor (dconf / QSettings / sysctl safe viewer + search + JSON export/import)
struct ConfigEntry {
    QString backend; // "dconf", "qsettings", "sysctl"
    QString key;
    QString value;
};

QList<ConfigEntry> searchConfigEntries(const QList<ConfigEntry> &all, const QString &query);
QByteArray exportConfigEntriesJson(const QList<ConfigEntry> &entries);
QList<ConfigEntry> importConfigEntriesJson(const QByteArray &json);

// 7. Snelle hulp (Remote Assistance: 6-digit one-time session code, zero port forwarding)
QString generateQuickAssistCode();
bool isValidQuickAssistCode(const QString &code);
QString buildQuickAssistRelayUri(const QString &code);

// 8. Plaknotities Pro (rich HTML formatting, desktop pin geometry & sync JSON)
struct StickyNotePro {
    QString id;
    QString htmlContent;
    QColor color = QColor("#fef08a");
    QRect desktopGeometry = QRect(120, 120, 260, 220);
    bool pinnedToDesktop = true;
};

QByteArray serializeStickyNotes(const QList<StickyNotePro> &notes);
QList<StickyNotePro> deserializeStickyNotes(const QByteArray &json);

// 9. Schermloep & Liniaal (PowerToys: pixel ruler, Win+Shift+T OCR, always-on-top border, Awake)
double measurePixelDistance(const QPoint &a, const QPoint &b);
QStringList buildAwakeInhibitCommand(int durationHours);
void setAlwaysOnTopBorderColor(const QColor &color);
QColor alwaysOnTopBorderColor();

} // namespace ProApps3
