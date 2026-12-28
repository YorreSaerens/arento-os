#pragma once
#include <QWidget>
#include <QDialog>
#include <QPixmap>
#include <QStringList>
#include <QElapsedTimer>
#include <QTime>
#include <QList>
#include <functional>

class QLabel;
class QScrollArea;
class QListWidget;
class QSpinBox;
class QPushButton;
class QLineEdit;
class QComboBox;
class QCheckBox;
class QTimer;
class QToolButton;
class QPropertyAnimation;
class QSlider;
class QGridLayout;
class QVBoxLayout;
class PaintCanvas;
class MagnifierOverlay;
class OnScreenKeyboard;
class PhotoGallery;

class PhotoViewer : public QWidget
{
    Q_OBJECT
public:
    explicit PhotoViewer(const QString &initialPath = QString(), QWidget *parent = nullptr);
    // Returns false (and keeps the current photo) when the file cannot be decoded.
    bool openImage(const QString &path);
    void setDarkTheme(bool dark);
    void printImage(bool preview);
    // Short status text in the info line (e.g. a failed "Openen met").
    void showInfo(const QString &text);

    static QImage applyFilter(const QImage &src, int filterIdx);
    static QImage cropAspect(const QImage &src, double aspectRatio);

signals:
    void wallpaperSelected(const QString &path);
    // "Openen met" when the app cannot start in its own process (ARENTO_INPROCESS_APPS=1).
    void openWithRequested(const QString &appId, const QStringList &files);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void renderImage();
    void showPhoto(const QString &path, const QPixmap &pm);
    void editBackground(int backdrop); // AppConnect::Backdrop
    void stepImage(int delta);
    void deleteCurrent();
    void showEmptyState();
    void toggleFavorite();
    // Icon, tooltip and accessible name of the favourite button, always together.
    void setFavoriteState(bool on);
    void updateInfoPanel();
    void layoutOverlays();
    void updateFilmStrip();
    void showGallery(bool on);
    void startSlideshow();
    QPixmap buildProcessedPixmap() const;

    QScrollArea *m_scroll = nullptr;
    QLabel *m_imgLabel = nullptr;
    QLabel *m_infoLabel = nullptr;
    QLabel *m_titleLabel = nullptr;
    QToolButton *m_zoomLabel = nullptr;
    QToolButton *m_favBtn = nullptr;
    QToolButton *m_infoBtn = nullptr;
    QToolButton *m_prevBtn = nullptr;
    QToolButton *m_nextBtn = nullptr;
    QWidget *m_infoPanel = nullptr;
    QListWidget *m_film = nullptr; // small pictures of the folder
    QStringList m_filmPaths;
    PhotoGallery *m_gallery = nullptr; // start page
    QList<QWidget *> m_viewerParts;    // everything the start page hides
    QLabel *m_infoText = nullptr;
    QString m_currentPath;
    QStringList m_siblings;
    QPixmap m_origPixmap;
    double m_zoom = 1.0;
    int m_rotation = 0;
    int m_filterIdx = 0;
    bool m_flipH = false;
    bool m_dark = false;
};

class PaintApp : public QWidget
{
    Q_OBJECT
public:
    explicit PaintApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    bool openImage(const QString &path);
    void printCanvas(bool preview);

private:
    void selectTool(int tool);
    void setZoomPercent(int pct);
    void refreshStatus();
    void refreshColorSwatches();
    void refreshLayers();
    QWidget *buildLayerPanel(QWidget *parent);

    PaintCanvas *m_canvas = nullptr;
    QLabel *m_status = nullptr;
    QString m_currentPath;
    QLabel *m_cursorLabel = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QSlider *m_zoomSlider = nullptr;
    QPushButton *m_color1Btn = nullptr;
    QPushButton *m_color2Btn = nullptr;
    QListWidget *m_layerList = nullptr;
    int m_activeColor = 0;
    bool m_dark = false;
};

class ClockApp : public QWidget
{
    Q_OBJECT
public:
    explicit ClockApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    // dayMask: bit 0 = maandag ... bit 6 = zondag; all or none set means every day.
    static QStringList buildSystemdAlarmArgs(const QString &hhmm, const QString &label, int dayMask = 0x7f,
                                             int snoozeMinutes = 9, const QString &soundFile = QString());
    // "Vandaag" / "Morgen" / "Gisteren", or the real number of days for larger differences.
    static QString dayDiffLabel(qint64 dayDiff);

signals:
    void notificationRequested(const QString &title, const QString &body);

private:
    QWidget *buildFocusPage();
    QWidget *buildTimerPage();
    QWidget *buildAlarmPage();
    QWidget *buildStopwatchPage();
    QWidget *buildWorldClockPage();
    void addTimerCard(const QString &name, int seconds);
    // A non-empty unit restores a saved card: its state is read from systemd, no new timer is made.
    void addAlarmCard(const QTime &time, const QString &name, int dayMask, bool enabled,
                      const QString &existingUnit = QString(), int snoozeMinutes = 9, const QString &sound = QString());
    void addWorldClockCard(const QString &city, const QByteArray &tz);
    void refreshNavIcons();

    QListWidget *m_nav = nullptr;
    bool m_dark = false;

    // Focus
    QLabel *m_focusDisp = nullptr;
    QPushButton *m_focusBtn = nullptr;
    QTimer *m_focusTimer = nullptr;
    int m_focusSecs = 25 * 60;
    bool m_focusRunning = false;

    // Timer cards
    QGridLayout *m_timerGrid = nullptr;
    int m_timerCount = 0;

    // Alarm cards
    QVBoxLayout *m_alarmList = nullptr;
    int m_alarmCount = 0;
    QList<std::function<void()>> m_alarmRefresh; // re-reads one card's state from systemd

    // Stopwatch
    QLabel *m_swDisp = nullptr;
    QPushButton *m_swBtn = nullptr;
    QListWidget *m_laps = nullptr;
    QTimer *m_swTimer = nullptr;
    QElapsedTimer m_swElapsed;
    qint64 m_swAccumMs = 0;
    bool m_swRunning = false;

    // World clock
    QVBoxLayout *m_worldList = nullptr;
    QList<QPair<QLabel *, QByteArray>> m_worldClocks;
};

class LockInfoPanel;
class LockScreen : public QWidget
{
    Q_OBJECT
public:
    explicit LockScreen(QWidget *parent = nullptr);
    ~LockScreen() override;
    void setWallpaper(const QPixmap &wp, const QString &bgHex);
    void resetToClock();
    bool isSignInStage() const { return m_inLogin; }

    // Windows 11 wording for a rejected sign-in attempt.
    static QString incorrectMessage(bool pin);

    // Locks the session: full-screen top-level window above every other
    // window, with keyboard and mouse grabbed, and a marker file in
    // $XDG_RUNTIME_DIR so a restarted shell comes back locked.
    void engage(const QRect &geometry);
    void setNotifications(const QStringList &apps);
    bool isEngaged() const { return m_engaged; }
    // logind Session.Unlock (loginctl unlock-session, polkit-authorised).
    void unlockFromSession();
    static QString lockStatePath();
    static bool lockStatePending();

signals:
    void unlocked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void showSignIn();
    void tryUnlock();
    void finishUnlock();
    void rejectAttempt(const QString &message);
    void clearError();
    void setPinMode(bool pin);
    void keepOnTop();
    void refreshStatusIcons();
    void ensureBackdrops();
    void clearWaylandShields();
    bool accessibilityToolOpen() const;

    QPixmap m_wallpaper;
    QString m_bgHex = "#0b5cad";
    // Scaled wallpaper (lock stage) and its blurred variant (sign-in stage)
    QPixmap m_sharpBackdrop;
    QPixmap m_blurBackdrop;
    QSize m_backdropSize;
    QWidget *m_clockLayer = nullptr;
    QWidget *m_loginLayer = nullptr;
    QLabel *m_bigTime = nullptr;
    QLabel *m_bigDate = nullptr;
    LockInfoPanel *m_info = nullptr;
    QLabel *m_lockNetIcon = nullptr;
    QLabel *m_lockBatIcon = nullptr;
    QLineEdit *m_passEdit = nullptr;
    QToolButton *m_submitBtn = nullptr;
    QToolButton *m_revealBtn = nullptr;
    QPushButton *m_optionsLink = nullptr;
    QWidget *m_optionsRow = nullptr;
    QToolButton *m_optPassword = nullptr;
    QToolButton *m_optPin = nullptr;
    QWidget *m_errorPanel = nullptr;
    QLabel *m_errLbl = nullptr;
    QPushButton *m_errOk = nullptr;
    QLabel *m_busyLbl = nullptr;
    QLabel *m_accountPicture = nullptr;
    QToolButton *m_netBtn = nullptr;
    QPropertyAnimation *m_slideAnim = nullptr;
    MagnifierOverlay *m_magnifier = nullptr;
    OnScreenKeyboard *m_osk = nullptr;
    bool m_inLogin = false;
    bool m_pinMode = false;
    bool m_engaged = false;
    bool m_checking = false;
    int m_failedAttempts = 0;
    QTimer *m_guardTimer = nullptr;
    QVector<QWidget *> m_waylandShields;
};

// Modern Windows 11 25H2 Fluent Acrylic Win+R Run Dialog (path autocomplete, history & Run as Admin)
class FluentRunDialog : public QDialog
{
    Q_OBJECT
public:
    explicit FluentRunDialog(bool dark, QWidget *parent = nullptr);
    QString command() const;
    bool runAsAdmin() const;
    void setCommandText(const QString &cmd);
    static void recordHistory(const QString &cmd);
    static QStringList history();

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    QComboBox *m_cmdBox = nullptr;
    QCheckBox *m_adminCheck = nullptr;
    bool m_dark = false;
};
