#pragma once
#include <QWidget>
#include <QString>
#include <QStringList>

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
    QString gpuName;
};
StackStatus probeGamingStack();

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
    QString m_recPath;
    qint64 m_prevIdle = 0;
    qint64 m_prevTotal = 0;
    bool m_dark = true;
};
