#pragma once
#include <QWidget>
#include <QString>
#include <QStringList>
#include <QPointer>
#include <functional>

class QLabel;
class QPushButton;
class QSlider;
class QTimer;
class QProcess;

namespace Gaming {

// Launch any Windows .exe or .msi with an isolated per-app Wine prefix, DXVK/Esync/Fsync, GameMode & MangoHud
void launchWindowsBinary(const QString &filePath, QWidget *parent = nullptr);

// Detect connected game controllers (/dev/input/js* + sysfs names) & wireless battery %
QStringList detectControllers();
// ffmpeg input and quality for a recording, from the choices in Instellingen, Gaming
struct CaptureOptions {
    int fps = 60;
    int crf = 23;          // lower is better and larger
    bool systemSound = true;
    bool microphone = false;
    int replaySeconds = 30;
};
CaptureOptions captureOptions();
QStringList captureArgs(const CaptureOptions &options, const QString &size, const QString &display);
QWidget *captureCards(QWidget *parent);
void editGameProfile(const QString &gameId, const QString &name, QWidget *parent);
QMap<QString, int> readControllerBatteries();
bool launchWithHybridGpu(const QString &program, const QStringList &args);

// Query live gaming stack status (Wine, Proton/UMU, Vulkan, GameMode, MangoHud, Gamescope)
struct StackStatus {
    bool hasWine = false;
    bool hasProton = false;
    bool hasUmu = false;
    bool hasVulkan = false;
    bool hasGameMode = false;
    bool hasMangoHud = false;
    bool hasWinetricks = false;
    bool hasGamescope = false;
    QString protonPath;
    QString gpuName; // filled once queryGpuName() has run; a generic name until then
};
StackStatus probeGamingStack(); // no subprocesses: safe on the GUI thread

// Runs lspci in the background (once) and reports the graphics adapter name
void queryGpuName(QObject *context, std::function<void(const QString &)> onName);
QString gpuNameFromLspci(const QString &lspciOutput);

// Asks a recorder to finish ('q' for ffmpeg, SIGINT for wf-recorder) without blocking;
// terminates it after graceMs and kills it after another graceMs. onDone runs when it exited.
void stopRecorderAsync(QProcess *proc, int graceMs, std::function<void()> onDone);

// Unified game library entry across Steam, Heroic (Epic/GOG), and Arento Wine prefixes
struct GameEntry {
    QString id;
    QString name;
    QString source;      // "Steam", "Heroic", "Wine"
    QString launchCmd;
    QStringList launchArgs;
    QString prefixPath;
};
QList<GameEntry> scanInstalledGames();
QPair<QString, QString> parseSteamManifest(const QString &acfText); // returns {appid, name}

} // namespace Gaming

// Authentic Windows 11 Xbox Game Bar-style Overlay (Win + G)
class GameBarOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit GameBarOverlay(QWidget *parent = nullptr);
    ~GameBarOverlay() override;
    void setDarkTheme(bool dark);
    void toggleVisible(const QSize &desktopSize);

signals:
    void screenshotRequested();
    void toastRequested(const QString &title, const QString &message);
    void openStoreGamingRequested();

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    void refreshLiveStats();
    void toggleRecording();
    void toggleReplayBuffer();
    void saveReplayClip();

    QLabel *m_cpuLbl = nullptr;
    QLabel *m_ramLbl = nullptr;
    QLabel *m_ctrlLbl = nullptr;
    QPushButton *m_gmBtn = nullptr;
    QPushButton *m_mhBtn = nullptr;
    QPushButton *m_recBtn = nullptr;
    QPushButton *m_replayBtn = nullptr;
    QTimer *m_timer = nullptr;
    QProcess *m_recProc = nullptr;
    QProcess *m_replayProc = nullptr;
    QPointer<QProcess> m_replayStopping; // still writing its last segment
    QString m_recPath;
    qint64 m_prevIdle = 0;
    qint64 m_prevTotal = 0;
    bool m_dark = true;
};
