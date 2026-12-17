#include "proapps3.h"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QtMath>
#include <cmath>

namespace ProApps3 {

// 1. Geluidsrecorder Pro
QStringList buildAudioExportCommand(const QString &inputWav, const QString &outputPath,
                                    const QString &format, double trimStartSec, double trimEndSec, bool noiseFilter)
{
    QStringList args = {"ffmpeg", "-y", "-ss", QString::number(qMax(0.0, trimStartSec), 'f', 2)};
    if (trimEndSec > trimStartSec)
        args << "-to" << QString::number(trimEndSec, 'f', 2);
    args << "-i" << inputWav;
    if (noiseFilter)
        args << "-af" << "afftdn=nf=-25";
    const QString fmt = format.toLower();
    if (fmt == "mp3") args << "-c:a" << "libmp3lame" << "-b:a" << "192k";
    else if (fmt == "flac") args << "-c:a" << "flac";
    else if (fmt == "ogg") args << "-c:a" << "libvorbis" << "-q:a" << "5";
    const QString safeOut = outputPath.startsWith('-') ? (QStringLiteral("./") + outputPath) : outputPath;
    args << safeOut;
    return args;
}

QStringList buildWhisperTranscribeCommand(const QString &audioPath, const QString &modelName)
{
    static const QRegularExpression validModelRe(QStringLiteral("^[a-z0-9._-]+$"));
    const QString safeModel = (!modelName.isEmpty() && !modelName.contains(QStringLiteral(".."))
                               && validModelRe.match(modelName).hasMatch())
                                  ? modelName
                                  : QStringLiteral("base");
    return {"whisper-cli", "-m", QString("/usr/share/whisper/ggml-%1.bin").arg(safeModel), "-f", audioPath, "-otxt"};
}

// 2. Camera Pro
QStringList buildCameraRecordCommand(const QString &videoDev, const QString &outputMp4, int fps, bool withAudio)
{
    QStringList args = {"ffmpeg", "-y", "-f", "v4l2", "-video_size", "1920x1080",
                        "-framerate", QString::number(qBound(15, fps, 60)), "-i", videoDev};
    if (withAudio) args << "-f" << "pulse" << "-i" << "default";
    const QString safeOut = outputMp4.startsWith('-') ? (QStringLiteral("./") + outputMp4) : outputMp4;
    args << "-c:v" << "libx264" << "-preset" << "veryfast" << safeOut;
    return args;
}

QList<QLine> computeRuleOfThirdsGrid(const QRect &frameRect)
{
    const int x1 = frameRect.left() + frameRect.width() / 3;
    const int x2 = frameRect.left() + (frameRect.width() * 2) / 3;
    const int y1 = frameRect.top() + frameRect.height() / 3;
    const int y2 = frameRect.top() + (frameRect.height() * 2) / 3;
    return {
        QLine(x1, frameRect.top(), x1, frameRect.bottom()),
        QLine(x2, frameRect.top(), x2, frameRect.bottom()),
        QLine(frameRect.left(), y1, frameRect.right(), y1),
        QLine(frameRect.left(), y2, frameRect.right(), y2)
    };
}

QStringList buildQrScanCommand(const QString &imagePath)
{
    return {"zbarimg", "--quiet", "--raw", "--", imagePath};
}

QImage applyStudioBackgroundBlur(const QImage &frame, const QRect &foregroundSubject)
{
    if (frame.isNull()) return {};
    const QImage small = frame.scaled(qMax(1, frame.width() / 8), qMax(1, frame.height() / 8),
                                      Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QImage blurred = small.scaled(frame.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPainter p(&blurred);
    const QRect fg = foregroundSubject.intersected(frame.rect());
    if (!fg.isEmpty())
        p.drawImage(fg, frame, fg);
    return blurred;
}

// 3. Mediaspeler Pro
QList<MediaLibraryItem> scanMediaLibrary(const QStringList &dirs)
{
    static const QStringList audioExts = {"mp3", "flac", "ogg", "opus", "wav", "m4a"};
    static const QStringList videoExts = {"mp4", "mkv", "webm", "mov", "avi"};
    QList<MediaLibraryItem> out;
    for (const QString &d : dirs) {
        if (d.isEmpty() || !QDir(d).exists()) continue;
        QDirIterator it(d, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        int count = 0;
        while (it.hasNext() && count < 500) {
            it.next();
            const QFileInfo fi = it.fileInfo();
            const QString ext = fi.suffix().toLower();
            const bool isAud = audioExts.contains(ext);
            const bool isVid = videoExts.contains(ext);
            if (!isAud && !isVid) continue;
            MediaLibraryItem item;
            item.filePath = fi.absoluteFilePath();
            item.title = fi.completeBaseName();
            item.isVideo = isVid;
            const QString cover = fi.dir().filePath("cover.jpg");
            if (QFileInfo::exists(cover)) item.albumArtPath = cover;
            out << item;
            ++count;
        }
    }
    return out;
}

QString buildMpvEqualizerFilter(const QList<double> &tenBandDb)
{
    static const int freqs[10] = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    QStringList parts;
    for (int i = 0; i < 10; ++i) {
        const double g = (i < tenBandDb.size()) ? qBound(-12.0, tenBandDb[i], 12.0) : 0.0;
        parts << QString("equalizer=f=%1:t=q:w=1:g=%2").arg(freqs[i]).arg(g, 0, 'f', 1);
    }
    return "lavfi=[" + parts.join(',') + "]";
}

QStringList buildMpvHwDecodeArgs(const QString &backend, const QString &mediaPath, const QString &ipcSocket)
{
    const QString hw = (backend.compare("nvdec", Qt::CaseInsensitive) == 0) ? "nvdec" : "vaapi";
    return {"mpv", "--hwdec=" + hw, "--input-ipc-server=" + ipcSocket, "--", mediaPath};
}

QByteArray buildMpvIpcSeekJson(double targetSeconds)
{
    QJsonObject o;
    o["command"] = QJsonArray{"seek", targetSeconds, "absolute"};
    return QJsonDocument(o).toJson(QJsonDocument::Compact) + "\n";
}

// 4. Taakbeheer Pro
GpuEngineStats parseNvidiaSmiStats(const QString &csvLine)
{
    GpuEngineStats st;
    const QStringList cols = csvLine.split(',');
    if (cols.size() >= 4) {
        st.engine3dPct = cols[0].trimmed().toInt();
        st.videoDecodePct = cols[1].trimmed().toInt();
        st.vramUsedMb = cols[2].trimmed().toInt();
        st.vramTotalMb = cols[3].trimmed().toInt();
    }
    return st;
}

QString classifyStartupImpact(int bootDelayMs)
{
    if (bootDelayMs >= 1000) return "Hoog";
    if (bootDelayMs >= 300) return "Middel";
    return "Laag";
}

QStringList buildAffinityCommand(qint64 pid, const QString &cpuList)
{
    return {"taskset", "-cp", cpuList, QString::number(pid)};
}

QStringList buildIoPriorityCommand(qint64 pid, int ioClass, int level)
{
    return {"ionice", "-c", QString::number(qBound(1, ioClass, 3)),
            "-n", QString::number(qBound(0, level, 7)), "-p", QString::number(pid)};
}

// 5. Schijfbeheer Pro
namespace {
bool isValidBlockDevicePath(const QString &dev)
{
    static const QRegularExpression devRe(QStringLiteral("^/dev/[A-Za-z0-9_./-]+$"));
    return devRe.match(dev).hasMatch() && !dev.contains(QStringLiteral(".."));
}
} // namespace

QStringList buildPartitionResizeCommand(const QString &device, int partNum, const QString &newEnd)
{
    static const QRegularExpression endRe(QStringLiteral("^[0-9]+(\\.[0-9]+)?(%|[KMGT]i?B|s)?$"));
    if (!isValidBlockDevicePath(device) || partNum <= 0 || !endRe.match(newEnd).hasMatch())
        return {};
    return {"parted", "-s", "--", device, "resizepart", QString::number(partNum), newEnd};
}

QStringList buildFormatFilesystemCommand(const QString &partDev, const QString &fsType, const QString &label)
{
    if (!isValidBlockDevicePath(partDev))
        return {};
    QString safeLabel = label;
    safeLabel.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
    if (safeLabel.startsWith('-'))
        safeLabel.clear();

    const QString fs = fsType.trimmed().toLower();
    if (fs == "ext4")  return {"mkfs.ext4", "-F", "-L", safeLabel, "--", partDev};
    if (fs == "btrfs") return {"mkfs.btrfs", "-f", "-L", safeLabel, "--", partDev};
    if (fs == "exfat") return {"mkfs.exfat", "-L", safeLabel, "--", partDev};
    if (fs == "ntfs")  return {"mkfs.ntfs", "-f", "-L", safeLabel, "--", partDev};
    if (fs == "fat32") return {"mkfs.vfat", "-F", "32", "-n", safeLabel.left(11), "--", partDev};
    // Reject unknown or empty filesystem types instead of silently formatting as ext4.
    return {};
}

QStringList buildLuks2FormatCommand(const QString &partDev)
{
    if (!isValidBlockDevicePath(partDev))
        return {};
    return {"cryptsetup", "luksFormat", "--batch-mode", "--type", "luks2", "--", partDev};
}

SmartHealthReport parseSmartctlOutput(const QString &smartOutput)
{
    SmartHealthReport r;
    const QRegularExpression healthPassRe("(?:overall-health|SMART Health Status).*?(?:PASSED|OK)", QRegularExpression::CaseInsensitiveOption);
    const QRegularExpression healthFailRe("(?:overall-health|SMART Health Status).*?FAILED", QRegularExpression::CaseInsensitiveOption);
    const bool hasPass = healthPassRe.match(smartOutput).hasMatch();
    const bool hasFail = healthFailRe.match(smartOutput).hasMatch();
    r.passed = hasPass && !hasFail;

    // SATA SMART table (handles '-', 'FAILING_NOW', 'In_the_past', trailing '(Min/Max ...)') and NVMe
    const QRegularExpression tempSataRe("Temperature_Celsius\\s+\\S+\\s+\\d+\\s+\\d+\\s+\\d+\\s+\\S+\\s+\\S+\\s+\\S+\\s+(\\d+)");
    const QRegularExpression tempLegacyRe("Temperature_Celsius.*?\\s(?:-|FAILING_NOW|In_the_past)\\s+(\\d+)");
    const QRegularExpression tempNvmeRe("Temperature:\\s*(\\d+)\\s*Celsius", QRegularExpression::CaseInsensitiveOption);
    if (const auto m = tempSataRe.match(smartOutput); m.hasMatch()) r.temperatureC = m.captured(1).toInt();
    else if (const auto m2 = tempLegacyRe.match(smartOutput); m2.hasMatch()) r.temperatureC = m2.captured(1).toInt();
    else if (const auto m3 = tempNvmeRe.match(smartOutput); m3.hasMatch()) r.temperatureC = m3.captured(1).toInt();

    const QRegularExpression reallocRe("Reallocated_Sector_Ct.*?\\s(?:-|FAILING_NOW|In_the_past)\\s+(\\d+)");
    if (const auto m = reallocRe.match(smartOutput); m.hasMatch()) r.reallocatedSectors = m.captured(1).toInt();

    const QRegularExpression pohSataRe("Power_On_Hours.*?\\s(?:-|FAILING_NOW|In_the_past)\\s+(\\d+)");
    const QRegularExpression pohNvmeRe("Power On Hours:\\s*([\\d,]+)", QRegularExpression::CaseInsensitiveOption);
    if (const auto m = pohSataRe.match(smartOutput); m.hasMatch()) r.powerOnHours = m.captured(1).toInt();
    else if (const auto m2 = pohNvmeRe.match(smartOutput); m2.hasMatch()) r.powerOnHours = m2.captured(1).remove(',').toInt();

    return r;
}

// 6. Configuratie-editor
QList<ConfigEntry> searchConfigEntries(const QList<ConfigEntry> &all, const QString &query)
{
    if (query.trimmed().isEmpty()) return all;
    QList<ConfigEntry> out;
    for (const auto &e : all) {
        if (e.key.contains(query, Qt::CaseInsensitive) || e.value.contains(query, Qt::CaseInsensitive))
            out << e;
    }
    return out;
}

QByteArray exportConfigEntriesJson(const QList<ConfigEntry> &entries)
{
    QJsonArray arr;
    for (const auto &e : entries) {
        QJsonObject o;
        o["backend"] = e.backend;
        o["key"] = e.key;
        o["value"] = e.value;
        arr << o;
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Indented);
}

QList<ConfigEntry> importConfigEntriesJson(const QByteArray &json)
{
    QList<ConfigEntry> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        out << ConfigEntry{o["backend"].toString(), o["key"].toString(), o["value"].toString()};
    }
    return out;
}

// 7. Snelle hulp
QString generateQuickAssistCode()
{
    const quint32 n = QRandomGenerator::system()->bounded(100000u, 1000000u);
    return QString::number(n);
}

bool isValidQuickAssistCode(const QString &code)
{
    static const QRegularExpression re("^\\d{6}$");
    return re.match(code.trimmed()).hasMatch();
}

QString buildQuickAssistRelayUri(const QString &code)
{
    return QString("arento-assist://relay.arento-os.org/session/%1").arg(code.trimmed());
}

// 8. Plaknotities Pro
QByteArray serializeStickyNotes(const QList<StickyNotePro> &notes)
{
    QJsonArray arr;
    for (const auto &n : notes) {
        QJsonObject o;
        o["id"] = n.id;
        o["html"] = n.htmlContent;
        o["color"] = n.color.name();
        o["x"] = n.desktopGeometry.x();
        o["y"] = n.desktopGeometry.y();
        o["w"] = n.desktopGeometry.width();
        o["h"] = n.desktopGeometry.height();
        o["pinned"] = n.pinnedToDesktop;
        arr << o;
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}

QList<StickyNotePro> deserializeStickyNotes(const QByteArray &json)
{
    QList<StickyNotePro> out;
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return out;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        StickyNotePro n;
        n.id = o["id"].toString();
        n.htmlContent = o["html"].toString();
        n.color = QColor(o["color"].toString("#fef08a"));
        n.desktopGeometry = QRect(o["x"].toInt(120), o["y"].toInt(120), o["w"].toInt(260), o["h"].toInt(220));
        n.pinnedToDesktop = o["pinned"].toBool(true);
        out << n;
    }
    return out;
}

// 9. Schermloep & Liniaal + Awake
double measurePixelDistance(const QPoint &a, const QPoint &b)
{
    return std::hypot(double(b.x() - a.x()), double(b.y() - a.y()));
}

QStringList buildAwakeInhibitCommand(int durationHours)
{
    const int secs = qBound(1, durationHours, 72) * 3600;
    return {"systemd-inhibit", "--what=idle:sleep", "--who=Arento Awake",
            "--why=Slaapstand tijdelijk voorkomen", "sleep", QString::number(secs)};
}

void setAlwaysOnTopBorderColor(const QColor &color)
{
    QSettings("Arento", "ArentoOS").setValue("powertoys/alwaysOnTopBorder", color.name());
}

QColor alwaysOnTopBorderColor()
{
    return QColor(QSettings("Arento", "ArentoOS").value("powertoys/alwaysOnTopBorder", "#0067c0").toString());
}

} // namespace ProApps3
