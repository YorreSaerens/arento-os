#include "gamingpro.h"
#include <QUrl>
#include <QRegularExpression>
#include <QDir>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QUrl>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>

namespace GamingPro {

// 1. Fullscreen Game Bar Overlay (gamescope)
QStringList buildGamescopeOverlayArgs(int width, int height, int fpsLimit, const QString &upscaler, bool hdr)
{
    QStringList args = {"gamescope", "-W", QString::number(width), "-H", QString::number(height), "-f"};
    if (fpsLimit > 0) args << "-r" << QString::number(fpsLimit);
    if (upscaler.compare("fsr", Qt::CaseInsensitive) == 0) args << "-F" << "fsr";
    else if (upscaler.compare("nis", Qt::CaseInsensitive) == 0) args << "-F" << "nis";
    if (hdr) args << "--hdr-enabled";
    args << "--";
    return args;
}

// 2. GE-Proton / Wine-GE Releases JSON
QList<ProtonRelease> parseGeProtonReleasesJson(const QByteArray &githubJson)
{
    QList<ProtonRelease> out;
    const auto doc = QJsonDocument::fromJson(githubJson);
    if (!doc.isArray()) return out;
    for (const auto &v : doc.array()) {
        const auto rel = v.toObject();
        ProtonRelease pr;
        pr.tagName = rel.value("tag_name").toString();
        for (const auto &av : rel.value("assets").toArray()) {
            const auto a = av.toObject();
            const QString url = a.value("browser_download_url").toString();
            const QUrl parsed(url);
            if (parsed.scheme() == QLatin1String("https")
                && parsed.host().compare(QLatin1String("github.com"), Qt::CaseInsensitive) == 0
                && parsed.path().endsWith(QLatin1String(".tar.gz"))) {
                pr.tarballUrl = url;
                pr.sizeBytes = a.value("size").toInteger();
                break;
            }
        }
        if (!pr.tagName.isEmpty() && !pr.tarballUrl.isEmpty()) out << pr;
    }
    return out;
}

// 3. Per-Game Launch Profiles
void saveGameLaunchProfile(const GameLaunchProfile &prof)
{
    if (prof.gameId.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QVariantMap m;
    m["proton"] = prof.protonVersion;
    m["dxvk"] = prof.useDxvk;
    m["vkd3d"] = prof.useVkd3d;
    m["w"] = prof.gamescopeWidth;
    m["h"] = prof.gamescopeHeight;
    m["upscaler"] = prof.upscaler;
    m["fps"] = prof.fpsLimit;
    m["hdr"] = prof.hdrEnabled;
    QVariantMap envMap;
    for (auto it = prof.customEnv.cbegin(); it != prof.customEnv.cend(); ++it)
        envMap.insert(it.key(), it.value());
    m["customEnv"] = envMap;
    QVariantMap all = s.value("gaming/launchProfilesMap").toMap();
    all.insert(prof.gameId, m);
    s.setValue("gaming/launchProfilesMap", all);
}

GameLaunchProfile loadGameLaunchProfile(const QString &gameId)
{
    QSettings s("Arento", "ArentoOS");
    const QVariantMap all = s.value("gaming/launchProfilesMap").toMap();
    GameLaunchProfile p;
    p.gameId = gameId;
    if (!all.contains(gameId)) return p;
    const QVariantMap m = all.value(gameId).toMap();
    p.protonVersion = m.value("proton", p.protonVersion).toString();
    p.useDxvk = m.value("dxvk", true).toBool();
    p.useVkd3d = m.value("vkd3d", true).toBool();
    p.gamescopeWidth = m.value("w", 1920).toInt();
    p.gamescopeHeight = m.value("h", 1080).toInt();
    p.upscaler = m.value("upscaler", "fsr").toString();
    p.fpsLimit = m.value("fps", 0).toInt();
    p.hdrEnabled = m.value("hdr", false).toBool();
    const QVariantMap envMap = m.value("customEnv").toMap();
    for (auto it = envMap.cbegin(); it != envMap.cend(); ++it)
        p.customEnv.insert(it.key(), it.value().toString());
    return p;
}

bool hasGameLaunchProfile(const QString &gameId)
{
    return QSettings("Arento", "ArentoOS").value("gaming/launchProfilesMap").toMap().contains(gameId);
}

void removeGameLaunchProfile(const QString &gameId)
{
    QSettings s("Arento", "ArentoOS");
    QVariantMap all = s.value("gaming/launchProfilesMap").toMap();
    all.remove(gameId);
    s.setValue("gaming/launchProfilesMap", all);
}

QStringList gamescopeArgs(const GameLaunchProfile &prof, const QSize &screen)
{
    QStringList args{"-w", QString::number(prof.gamescopeWidth), "-h", QString::number(prof.gamescopeHeight),
                     "-W", QString::number(screen.width()), "-H", QString::number(screen.height()), "-f"};
    if (prof.upscaler == QLatin1String("fsr") || prof.upscaler == QLatin1String("nis"))
        args << "-F" << prof.upscaler;
    if (prof.fpsLimit > 0)
        args << "-r" << QString::number(prof.fpsLimit);
    if (prof.hdrEnabled)
        args << "--hdr-enabled";
    return args << "--";
}

QStringList buildGameLaunchEnv(const GameLaunchProfile &prof)
{
    QStringList env;
    env << QString("PROTON_VERSION=%1").arg(prof.protonVersion);
    if (!prof.useDxvk) env << "PROTON_USE_WINED3D=1";
    if (!prof.useVkd3d) env << "PROTON_NO_D3D12=1";
    if (prof.hdrEnabled) env << "ENABLE_HDR_WSI=1" << "DXVK_HDR=1";
    if (prof.fpsLimit > 0) env << QString("DXVK_FRAME_RATE=%1").arg(prof.fpsLimit);
    for (auto it = prof.customEnv.cbegin(); it != prof.customEnv.cend(); ++it) {
        if (!it.key().isEmpty() && !it.key().contains('=') && !it.key().contains('\n'))
            env << QString("%1=%2").arg(it.key(), it.value());
    }
    return env;
}

// 4. 1% Low FPS from Frametimes
double computeOnePercentLowFps(const QList<double> &frameTimesMs)
{
    QList<double> sorted;
    sorted.reserve(frameTimesMs.size());
    for (double ft : frameTimesMs) {
        if (std::isfinite(ft) && ft > 0.0)
            sorted.append(ft);
    }
    if (sorted.isEmpty()) return 0.0;
    std::sort(sorted.begin(), sorted.end(), std::greater<double>()); // slowest frametimes first
    const int n = qMax(1, static_cast<int>(std::ceil(sorted.size() * 0.01)));
    double sum = 0.0;
    for (int i = 0; i < n; ++i) sum += sorted[i];
    const double avgSlowMs = sum / n;
    return avgSlowMs > 0.01 ? (1000.0 / avgSlowMs) : 0.0;
}

// 5. Controller Hub
double applyStickDeadzone(double rawAxis, double deadzone)
{
    const double dz = qBound(0.0, deadzone, 0.9);
    if (std::fabs(rawAxis) <= dz) return 0.0;
    const double sign = rawAxis >= 0.0 ? 1.0 : -1.0;
    return sign * qMin(1.0, (std::fabs(rawAxis) - dz) / (1.0 - dz));
}

QString buildDualSenseLedPath(const QString &deviceId)
{
    static const QRegularExpression validIdRe(QStringLiteral("^[A-Za-z0-9:_.-]+$"));
    if (deviceId.isEmpty() || deviceId.contains(QStringLiteral("..")) || !validIdRe.match(deviceId).hasMatch())
        return QString();
    return QString("/sys/class/leds/%1:rgb:indicator/multi_intensity").arg(deviceId);
}

// 6. Complete Game Library
QStringList supportedGameLaunchers()
{
    return {"Steam", "Heroic", "Wine", "Lutris", "Bottles", "Prism/Minecraft", "RetroArch", "Itch.io"};
}

QString buildSteamGridDbSearchUrl(const QString &gameTitle)
{
    return "https://www.steamgriddb.com/api/v2/search/autocomplete/" + QString::fromUtf8(QUrl::toPercentEncoding(gameTitle));
}

// 7. Gamescope Console Session
QString generateGamescopeConsoleSessionDesktop()
{
    return "[Desktop Entry]\n"
           "Name=Arento Console (Gamescope Big Picture)\n"
           "Comment=Controller-bestuurbare TV- en handheld-gamingsessie\n"
           "Exec=gamescope -e -f -- steam -gamepadui\n"
           "Type=Application\n"
           "DesktopNames=gamescope\n";
}

// 8. Wine Prefix Disk-Space Manager
QList<WinePrefixUsage> scanWinePrefixes(const QString &prefixesRootDir)
{
    QList<WinePrefixUsage> out;
    if (prefixesRootDir.isEmpty() || !QDir(prefixesRootDir).exists()) return out;
    for (const QFileInfo &sub : QDir(prefixesRootDir).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        qint64 bytes = 0;
        QDirIterator it(sub.absoluteFilePath(),
                        QDir::Files | QDir::Hidden | QDir::NoSymLinks | QDir::NoDotAndDotDot,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) { it.next(); bytes += it.fileInfo().size(); }
        out << WinePrefixUsage{sub.fileName(), sub.absoluteFilePath(), bytes};
    }
    std::sort(out.begin(), out.end(), [](const WinePrefixUsage &a, const WinePrefixUsage &b) {
        return a.bytes > b.bytes;
    });
    return out;
}

// 9. Anti-Cheat Auto-Detection
AntiCheatStatus parseAreWeAntiCheatYetJson(const QByteArray &json, const QString &gameName)
{
    AntiCheatStatus st{gameName, "Unknown", ""};
    const auto doc = QJsonDocument::fromJson(json);
    if (!doc.isArray()) return st;
    for (const auto &v : doc.array()) {
        const auto o = v.toObject();
        if (o.value("name").toString().compare(gameName, Qt::CaseInsensitive) == 0) {
            st.status = o.value("status").toString("Unknown");
            const auto acs = o.value("anticheats").toArray();
            if (!acs.isEmpty()) st.antiCheatEngine = acs.first().toString();
            return st;
        }
    }
    return st;
}

// 10. Real .exe Icon Extraction
QStringList buildExeIconExtractCommand(const QString &exePath, const QString &outIcoPath)
{
    return {"wrestool", "-x", "--type=14", "-o", outIcoPath, "--", exePath};
}

QStringList buildIcoToPngCommand(const QString &icoPath, const QString &outDir)
{
    return {"icotool", "-x", "-o", outDir, "--", icoPath};
}

} // namespace GamingPro
