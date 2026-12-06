#pragma once
#include <QWidget>
#include <QPixmap>
#include <QStringList>
#include <QElapsedTimer>

class QLabel;
class QScrollArea;
class QListWidget;
class QSpinBox;
class QPushButton;
class QLineEdit;
class QTimer;
class PaintCanvas;

class PhotoViewer : public QWidget
{
    Q_OBJECT
public:
    explicit PhotoViewer(const QString &initialPath = QString(), QWidget *parent = nullptr);
    void openImage(const QString &path);
    void setDarkTheme(bool dark);

    static QImage applyFilter(const QImage &src, int filterIdx);
    static QImage cropAspect(const QImage &src, double aspectRatio);

signals:
    void wallpaperSelected(const QString &path);

private:
    void renderImage();
    void stepImage(int delta);
    QPixmap buildProcessedPixmap() const;

    QScrollArea *m_scroll = nullptr;
    QLabel *m_imgLabel = nullptr;
    QLabel *m_infoLabel = nullptr;
    QString m_currentPath;
    QStringList m_siblings;
    QPixmap m_origPixmap;
    double m_zoom = 1.0;
    int m_rotation = 0;
    int m_filterIdx = 0;
    bool m_flipH = false;
};

class PaintApp : public QWidget
{
    Q_OBJECT
public:
    explicit PaintApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    PaintCanvas *m_canvas = nullptr;
    QLabel *m_status = nullptr;
};

class ClockApp : public QWidget
{
    Q_OBJECT
public:
    explicit ClockApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    static QStringList buildSystemdAlarmArgs(const QString &hhmm, const QString &label);

signals:
    void notificationRequested(const QString &title, const QString &body);

private:
    QWidget *buildFocusPage();
    QWidget *buildTimerPage();
    QWidget *buildStopwatchPage();
    QWidget *buildWorldClockPage();

    // Focus
    QLabel *m_focusDisp = nullptr;
    QPushButton *m_focusBtn = nullptr;
    QTimer *m_focusTimer = nullptr;
    int m_focusSecs = 25 * 60;
    bool m_focusRunning = false;

    // Timer
    QSpinBox *m_timerMin = nullptr;
    QSpinBox *m_timerSec = nullptr;
    QLabel *m_timerDisp = nullptr;
    QPushButton *m_timerBtn = nullptr;
    QTimer *m_countdownTimer = nullptr;
    int m_timerSecs = 300;
    bool m_timerRunning = false;

    // Stopwatch
    QLabel *m_swDisp = nullptr;
    QPushButton *m_swBtn = nullptr;
    QListWidget *m_laps = nullptr;
    QTimer *m_swTimer = nullptr;
    QElapsedTimer m_swElapsed;
    qint64 m_swAccumMs = 0;
    bool m_swRunning = false;

    // World clock
    QList<QPair<QLabel *, QByteArray>> m_worldClocks;
};

class StoreApp : public QWidget
{
    Q_OBJECT
public:
    explicit StoreApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

signals:
    void installStarted(const QString &appName);

private:
    void rebuildCards();

    QLineEdit *m_search = nullptr;
    QWidget *m_cardsHost = nullptr;
    QString m_category = "Alles";
    bool m_dark = false;
};

class LockScreen : public QWidget
{
    Q_OBJECT
public:
    explicit LockScreen(QWidget *parent = nullptr);
    void setWallpaper(const QPixmap &wp, const QString &bgHex);
    void resetToClock();

signals:
    void unlocked();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void showSignIn();
    void tryUnlock();

    QPixmap m_wallpaper;
    QString m_bgHex = "#0b5cad";
    QWidget *m_clockLayer = nullptr;
    QWidget *m_loginLayer = nullptr;
    QLabel *m_bigTime = nullptr;
    QLabel *m_bigDate = nullptr;
    QLineEdit *m_passEdit = nullptr;
    QLabel *m_errLbl = nullptr;
    bool m_inLogin = false;
};

class OobeWizard : public QWidget
{
    Q_OBJECT
public:
    explicit OobeWizard(QWidget *parent = nullptr);

signals:
    void themeSelected(bool dark);
    void alignmentSelected(bool centered);
    void finishedWizard();

private:
    int m_step = 0;
};
