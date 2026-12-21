#pragma once
#include <QColor>
#include <QList>
#include <QMap>
#include <QSize>
#include <QString>
#include <QStringList>

namespace GamingPro {

// 1. Fullscreen Game Bar Overlay (gamescope / zwlr_layer_shell_v1)
QStringList buildGamescopeOverlayArgs(int width, int height, int fpsLimit, const QString &upscaler, bool hdr);

// 2. GE-Proton / Wine-GE 1-Click Downloader (GitHub Releases JSON)
struct ProtonRelease {
    QString tagName;
    QString tarballUrl;
    qint64 sizeBytes = 0;
};

QList<ProtonRelease> parseGeProtonReleasesJson(const QByteArray &githubJson);

// 3. Per-Game Launch Profiles
struct GameLaunchProfile {
    QString gameId;
    QString protonVersion = "GE-Proton9-20";
    bool useDxvk = true;
    bool useVkd3d = true;
    int gamescopeWidth = 1920;
    int gamescopeHeight = 1080;
    QString upscaler = "fsr"; // "none", "fsr", "nis"
    int fpsLimit = 0;
    bool hdrEnabled = false;
    QMap<QString, QString> customEnv;
};

void saveGameLaunchProfile(const GameLaunchProfile &prof);
GameLaunchProfile loadGameLaunchProfile(const QString &gameId);
bool hasGameLaunchProfile(const QString &gameId);
void removeGameLaunchProfile(const QString &gameId);
// gamescope around a game: its resolution, upscaling to the screen, frame limit and HDR
QStringList gamescopeArgs(const GameLaunchProfile &prof, const QSize &screen);
QStringList buildGameLaunchEnv(const GameLaunchProfile &prof);

// 4. Live Game Bar Performance HUD (FPS, 1% lows, frametimes, GPU/CPU/VRAM)
struct PerfHudSnapshot {
    double avgFps = 0.0;
    double onePercentLowFps = 0.0;
    int gpuTempC = 0;
    int cpuTempC = 0;
    int vramUsedMb = 0;
};

double computeOnePercentLowFps(const QList<double> &frameTimesMs);

// 5. Controller Hub (Xbox/DualSense/Switch, deadzone, rumble, DualSense lightbar, gyro)
struct ControllerProfile {
    QString deviceType = "DualSense"; // Xbox, DualSense, SwitchPro
    double leftDeadzone = 0.08;
    double rightDeadzone = 0.08;
    bool gyroEnabled = false;
    QColor lightbarColor = QColor("#0067c0");
};

double applyStickDeadzone(double rawAxis, double deadzone);
QString buildDualSenseLedPath(const QString &deviceId);

// 6. Complete Game Library (Steam, Heroic, Wine, Lutris, Bottles, Prism/Minecraft, RetroArch, Itch.io)
struct LibraryGame {
    QString id;
    QString title;
    QString launcher; // Steam, Heroic, Wine, Lutris, Bottles, Prism, RetroArch, Itch
    QString coverArtUrl;
    double hoursPlayed = 0.0;
};

QStringList supportedGameLaunchers();
QString buildSteamGridDbSearchUrl(const QString &gameTitle);

// 7. Gamescope "Big Picture / Console" Session
QString generateGamescopeConsoleSessionDesktop();

// 8. Shader Pre-Caching & Wine Prefix Disk-Space Manager
struct WinePrefixUsage {
    QString name;
    QString path;
    qint64 bytes = 0;
};

QList<WinePrefixUsage> scanWinePrefixes(const QString &prefixesRootDir);

// 9. Anti-Cheat Auto-Detection (areweanticheatyet.com API)
struct AntiCheatStatus {
    QString gameName;
    QString status; // "Supported", "Running", "Broken", "Denied", "Unknown"
    QString antiCheatEngine;
};

AntiCheatStatus parseAreWeAntiCheatYetJson(const QByteArray &json, const QString &gameName);

// 10. Real .exe Icon Extraction (wrestool / icotool)
QStringList buildExeIconExtractCommand(const QString &exePath, const QString &outIcoPath);
QStringList buildIcoToPngCommand(const QString &icoPath, const QString &outDir);

} // namespace GamingPro
