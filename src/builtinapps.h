#pragma once
#include <QVariant>
#include <functional>
#include <QWidget>
#include <QString>
#include <QStringList>
#include <QList>
#include <QSize>

class QListWidget;
class QTableWidget;
class QLineEdit;
class QTextEdit;
class QComboBox;
class QCheckBox;
class QSlider;
class QLabel;
class QPushButton;
class QProcess;

// ============================================================================
// 1. Mediaspeler (mpv embedded playback + playlist + subtitles + speed/volume)
// ============================================================================
class MediaPlayerApp : public QWidget
{
    Q_OBJECT
public:
    explicit MediaPlayerApp(const QString &initialFile = QString(), QWidget *parent = nullptr);
    ~MediaPlayerApp() override;
    void setDarkTheme(bool dark);
    void openMediaFile(const QString &path);

private:
    void playIndex(int idx);
    void stopPlayback();
    void togglePause();
    void addFiles();
    void addFolder();
    void selectSubtitle();
    void sendMpvIpc(const QByteArray &jsonLine);
    void addPath(const QString &path, const QString &title = QString(), const QString &cover = QString());
    void savePlaylist();
    void openPlaylist(const QString &file);
    void showLibrary(); // by artist and album
    void setMini(bool on);

    QList<QWidget *> m_fullOnly; // not in the mini player
    QSize m_fullSize;
    QWidget *m_videoSurface = nullptr;
    QLabel *m_videoOverlay = nullptr;
    QListWidget *m_playlist = nullptr;
    QLabel *m_nowPlaying = nullptr;
    QLabel *m_subLbl = nullptr;
    QPushButton *m_playPauseBtn = nullptr;
    QSlider *m_volSlider = nullptr;
    QComboBox *m_speedCombo = nullptr;
    QCheckBox *m_loopChk = nullptr;
    QProcess *m_playerProc = nullptr;
    QString m_ipcSocket;
    QStringList m_files;
    QString m_subFile;
    int m_curIdx = -1;
    bool m_paused = false;
    bool m_dark = false;
};

// ============================================================================
// 2. Services-beheer (services.msc equivalent for systemd)
// ============================================================================
class ServicesApp : public QWidget
{
    Q_OBJECT
public:
    explicit ServicesApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct ServiceUnit {
        QString name;
        QString loadState;
        QString activeState;
        QString subState;
        QString description;
        QString startType; // `systemctl list-unit-files`: enabled, disabled, static, ...
    };
    static QList<ServiceUnit> parseSystemctlUnits(const QString &output);
    static QString startTypeLabel(const QString &unitFileState);

private:
    void refreshServices();
    void applyFilter();
    void runServiceAction(const QString &action, const QString &label);
    QString selectedUnit() const;

    QLineEdit *m_search = nullptr;
    QComboBox *m_stateFilter = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_status = nullptr;
    QList<ServiceUnit> m_units;
    bool m_dark = false;
};

// ============================================================================
// 3. Externe bureaubladverbinding (mstsc / xfreerdp UI with saved profiles)
// ============================================================================
class RdpClientApp : public QWidget
{
    Q_OBJECT
public:
    explicit RdpClientApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct RdpProfile {
        QString name;
        QString host;
        int port = 3389;
        QString user;
        QString domain;
        QString resolution = "1280x720";
        bool audio = true;
        bool clipboard = true;
    };
    static QStringList buildFreerdpArgs(const RdpProfile &p);

private:
    void loadProfiles();
    void saveProfiles();
    void connectCurrent();
    RdpProfile currentFormProfile() const;

    QListWidget *m_profileList = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QLineEdit *m_hostEdit = nullptr;
    QLineEdit *m_portEdit = nullptr;
    QLineEdit *m_userEdit = nullptr;
    QLineEdit *m_domainEdit = nullptr;
    QComboBox *m_resCombo = nullptr;
    QCheckBox *m_audioChk = nullptr;
    QCheckBox *m_clipChk = nullptr;
    QLabel *m_status = nullptr;
    QList<RdpProfile> m_profiles;
    bool m_dark = false;
};

// ============================================================================
// 4. Telefoonkoppeling (KDE Connect UI for ping, share, SMS, ring, clipboard)
// ============================================================================
class PhoneLinkApp : public QWidget
{
    Q_OBJECT
public:
    explicit PhoneLinkApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    struct PhoneDevice {
        QString id;
        QString name;
    };
    static QList<PhoneDevice> parseKdeConnectDevices(const QString &output);

private:
    void refreshDevices();
    QString selectedDeviceId() const;
    // Asks the KDE Connect service about the selected phone; answer is not called after an error
    void askPhone(const QString &plugin, const QString &method, const QVariantList &args, std::function<void(const QVariant &)> answer);
    void loadNotifications();
    void addNotification(const QString &device, const QString &id);

    QListWidget *m_devList = nullptr;
    QListWidget *m_notifications = nullptr;
    QLineEdit *m_smsNumber = nullptr;
    QLineEdit *m_smsBody = nullptr;
    QLabel *m_status = nullptr;
    QList<PhoneDevice> m_devices;
    bool m_dark = false;
};

// ============================================================================
// 5. Feedback-hub (Pre-filled GitHub Issues with optional system/journal logs)
// ============================================================================
class FeedbackHubApp : public QWidget
{
    Q_OBJECT
public:
    explicit FeedbackHubApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

    static QString buildIssueUrl(const QString &category, const QString &title, const QString &body);

private:
    void submitFeedback(bool openBrowser);

    QComboBox *m_catCombo = nullptr;
    QLineEdit *m_titleEdit = nullptr;
    QTextEdit *m_descEdit = nullptr;
    QCheckBox *m_attachLogs = nullptr;
    QLabel *m_status = nullptr;
    bool m_dark = false;
};

// ============================================================================
// 6. Tips / Aan de slag (Interactive Arento OS onboarding & shortcut guide)
// ============================================================================
class TipsApp : public QWidget
{
    Q_OBJECT
public:
    explicit TipsApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void actionRequested(const QString &actionId);

private:
    bool m_dark = false;
};
