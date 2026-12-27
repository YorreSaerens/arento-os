#pragma once
class QCheckBox;
class TerminalView;
#include <QRegularExpression>
#include <QWidget>
#include <QImage>
#include <QPixmap>
#include <functional>
#include <QPainterPath>
#include <QPoint>
#include <QRect>
#include <QColor>
#include <QElapsedTimer>
#include <QVector>
#include <QFont>
#include <QPointer>
#include <QTabBar>

class QTabWidget;
class QLineEdit;
class QLabel;
class QPushButton;
class QAbstractButton;
class QToolButton;
class QTextEdit;
class QStackedWidget;
class QComboBox;
class QTimer;
class QDateTime;
class QProcess;
class QListWidget;
class QTabBar;
class QMenuBar;
class QPlainTextEdit;
class QShowEvent;
class QEvent;

// 1. Fullscreen Snipping Region Overlay (Win+Shift+S)
class SnipOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit SnipOverlay(const QPixmap &screenCapture, QWidget *parent = nullptr);
    // A selection in overlay (logical) coordinates as a rectangle in capture pixels: a
    // capture at scale 2 has twice the pixels of the overlay that shows it
    static QRect selectionToCapture(const QRect &sel, const QSize &overlaySize, const QSize &captureSize);

signals:
    void regionCaptured(const QPixmap &cropped);
    void cancelled();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    QPixmap m_full;
    bool m_dragging = false;
    QPoint m_origin;
    QRect m_sel;
    bool m_freeForm = false;
    QPainterPath m_outline; // drawn by hand
    QWidget *m_modes = nullptr;
};

// 2. Knipprogramma v2 (Windows 11 Snipping Tool: compact command bar with "Nieuw",
// snip mode, delay and photo/video toggle; annotation bar once a snip is loaded)
class SnippingToolApp : public QWidget
{
    Q_OBJECT
public:
    explicit SnippingToolApp(const QPixmap &initialSnip = QPixmap(), QWidget *parent = nullptr);
    ~SnippingToolApp() override;
    void setDarkTheme(bool dark);
    void setSnip(const QPixmap &pm);
    // The capture asked for with newSnipRequested() ended: shows the window again (it hides
    // itself before the grab) and reports a cancellation or error. Ignored without a request.
    void snipRequestFinished(bool captured, const QString &error = QString());
    bool snipRequestPending() const { return m_snipPending; }
    // "Knipsel-<yyyyMMdd-HHmmss>.png" in dir, with "-2", "-3", ... when that file exists already
    static QString uniqueSnipPath(const QString &dir, const QDateTime &when);
    // Writes the PNG through QSaveFile: true only when the file is complete on disk
    static bool saveSnipPng(const QPixmap &snip, const QString &path);
    // Text in a picture through tesseract, without waiting. ok is false when tesseract is
    // missing, fails or takes too long; not called once context is gone.
    static void recognizeText(const QImage &image, QObject *context,
                              const std::function<void(bool ok, const QString &text)> &done);

signals:
    // fullScreen: capture the whole screen at once instead of a rectangle selection
    void newSnipRequested(bool fullScreen);
    // The request timed out here: the shell cancels its selection overlay as well
    void snipRequestCancelled();
    void toastRequested(const QString &title, const QString &message);

private:
    void requestSnip(bool fullScreen);
    QWidget *snipHostWindow();
    void startNew();
    void toggleScreenRecording();
    void coverSensitiveText();
    void readCode();
    void shareSnip();
    QImage finishedImage() const; // with the border, when that is on
    void setSnipMode(int mode);
    void updateNewButton();

    class AnnotateCanvas;
    AnnotateCanvas *m_canvas = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_newBtn = nullptr;
    QToolButton *m_modeBtn = nullptr;
    QToolButton *m_videoBtn = nullptr;
    QComboBox *m_delayCombo = nullptr;
    QTimer *m_delayTimer = nullptr;
    QTimer *m_snipWatchdog = nullptr; // shows the window again when no answer ever comes
    bool m_pendingFullScreen = false;
    bool m_snipPending = false;
    QPointer<QWidget> m_hiddenHost;
    QWidget *m_editBar = nullptr;
    QProcess *m_recProc = nullptr;
    QString m_recPath;
    int m_snipMode = 0;
    bool m_dark = false;
};

// 3. Kladblok v2 (Windows 11 Tabbed Notepad + Auto-Save + Find/Replace + Markdown Preview)
// Layout like Windows 11 Notepad: tabs in the title bar (when hosted in a WinWindow),
// a classic menu bar (Bestand / Bewerken / Weergeven + Instellingen), a borderless
// editor and a status bar "Rg 1, Kol 1 | n tekens | 100% | Unix (LF) | UTF-8".
class NotepadAppV2 : public QWidget
{
    Q_OBJECT
public:
    explicit NotepadAppV2(QWidget *parent = nullptr);
    ~NotepadAppV2() override;
    void setDarkTheme(bool dark);
    void openFile(const QString &path);

    int tabCount() const;
    int zoomPercent() const { return m_zoom; }

    // Text of a file by its byte order mark, else UTF-8, else Windows-1252 as ISO-8859-1
    static QString decodeText(const QByteArray &bytes, QString *encoding);
    static QByteArray encodeText(const QString &text, const QString &encoding);

    // Test hook: anything but Ask answers the "save changes?" prompt without a dialog and
    // suppresses all modal dialogs (error boxes, the save-as file dialog counts as cancelled).
    enum class UnsavedAnswer { Ask, Save, Discard, Cancel };
    static void setUnsavedAnswerForTests(UnsavedAnswer answer);

protected:
    void showEvent(QShowEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    bool event(QEvent *e) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void buildMenuBar();
    void addNewTab(const QString &title = "Naamloos", const QString &content = QString(),
                   const QString &filePath = QString(), bool crlf = false,
                   const QString &encoding = QStringLiteral("UTF-8"));
    void closeTab(int index);
    bool maybeSaveTab(int index);
    void syncPageOrder();
    void restoreTabStrip();
    bool closeTabs(bool onlyModified);
    void closeWindow(bool quit);
    bool saveTab(int index, bool saveAs);
    void saveCurrentTab(bool saveAs = false);
    void saveAllTabs();
    void printCurrentTab(bool preview);
    void saveSession();
    int highlightMatches();
    void loadSession();
    static void rememberFile(const QString &path); // Bestand > Recent
    void updateStatusBar();
    void updateTabIndicator(int index);
    void toggleMarkdownPreview();
    void showFindBar(bool withReplace);
    void findInCurrent(bool backward);
    void goToLine();
    void insertTimeDate();
    void chooseEncoding();
    // Needle of the find bar; invalid when the regular expression is wrong
    QRegularExpression findExpression() const;
    void chooseFont();
    void setZoom(int percent);
    void applyEditorFont();
    void setWordWrap(bool on);
    void embedTabStripInTitleBar();
    QWidget *pageAt(int index) const;
    QPlainTextEdit *editorAt(int index) const;
    QPlainTextEdit *currentEditor() const;
    int indexOfEditor(const QPlainTextEdit *ed) const;

    QPointer<QWidget> m_tabStrip; // moved into the WinWindow title bar when hosted there
    QPointer<QTabBar> m_tabBar; // may live in the WinWindow title bar, which is destroyed first
    QStackedWidget *m_pages = nullptr;
    QMenuBar *m_menuBar = nullptr;
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLineEdit *m_replaceEdit = nullptr;
    QCheckBox *m_findRegex = nullptr;
    QCheckBox *m_findCase = nullptr;
    QWidget *m_statusBar = nullptr;
    QLabel *m_posLabel = nullptr;
    QLabel *m_countLabel = nullptr;
    QLabel *m_zoomLabel = nullptr;
    QLabel *m_eolLabel = nullptr;
    QLabel *m_encLabel = nullptr;
    QFont m_baseFont;
    int m_zoom = 100;
    bool m_wordWrap = true;
    bool m_dark = false;
    bool m_mdPreview = false;
    bool m_tabStripEmbedded = false;
    QTimer *m_autoSave = nullptr;
    static UnsavedAnswer s_unsavedAnswer;
};

// 4. Rekenmachine v2 (Windows 11 Calculator: navigation menu + mode title, history pane,
// Standaard, Wetenschappelijk, Programmeur HEX/DEC/OCT/BIN, Eenheden & Datum, Grafieken)
class CalculatorAppV2 : public QWidget
{
    Q_OBJECT
public:
    explicit CalculatorAppV2(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    void setMode(int page, const QString &title);

private:
    QWidget *buildStandardPage(bool scientific);
    QWidget *buildProgrammerPage();
    QWidget *buildConverterPage();
    QWidget *buildGraphPage();

    QLabel *m_modeTitle = nullptr;
    QStackedWidget *m_stack = nullptr;
    QWidget *m_historyPanel = nullptr;
    QListWidget *m_historyList = nullptr;
    QLabel *m_historyEmpty = nullptr;
    QSize m_fullSize; // before "Altijd op voorgrond" made the window small
    bool m_dark = false;
};

// 5. Plaknotities (Windows 11 Sticky Notes persisted in QSettings): coloured notes with a
// thin top bar (+, ..., close) and a formatting bar (B, I, U, doorhalen, opsomming, afbeelding)
class StickyNotesApp : public QWidget
{
    Q_OBJECT
public:
    explicit StickyNotesApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void addNoteCard(const QString &text, const QString &colorHex, bool save, bool isHtml = false);
    void applyNoteStyle(QWidget *card);
    void saveAllNotes();
    void filterNotes(); // only the notes with the text of the search box

    QLineEdit *m_search = nullptr;
    QLabel *m_noMatch = nullptr;
    QWidget *m_notesBox = nullptr;
    bool m_dark = false;
};

// 6. Geluidsrecorder (Windows 11 Sound Recorder: recordings list on the left, large timer and
// round record button, microphone picker; arecord/pw-record backend)
class SoundRecorderApp : public QWidget
{
    Q_OBJECT
public:
    explicit SoundRecorderApp(QWidget *parent = nullptr);
    ~SoundRecorderApp() override;
    void setDarkTheme(bool dark);

private:
    void toggleRecording();
    // Timer, record button and waveform back in the stopped state
    void resetRecordingUi();
    void refreshRecordings();
    void loadMicrophones();
    // Playing in the app itself: the chosen recording with its waveform and marks
    void selectRecording(const QString &path);
    void togglePlaying();
    void stopPlaying();
    double playPosition() const; // seconds
    void showPosition();
    void addMark();
    void saveMarks(const QString &path) const;

    class WaveWidget;
    WaveWidget *m_wave = nullptr;
    QLabel *m_timerLbl = nullptr;
    QLabel *m_statusLbl = nullptr;
    QAbstractButton *m_recBtn = nullptr;
    QComboBox *m_micCombo = nullptr;
    QListWidget *m_list = nullptr;
    QTimer *m_tick = nullptr;
    QProcess *m_proc = nullptr;
    int m_seconds = 0;
    QTimer *m_level = nullptr;    // the real volume while recording, the position while playing
    qint64 m_levelAt = 0;         // how far the file was read
    QElapsedTimer m_clock;        // since the recording or the playing started
    QProcess *m_player = nullptr;
    QToolButton *m_playBtn = nullptr;
    QToolButton *m_markBtn = nullptr;
    QString m_selected;
    double m_length = 0;
    double m_playFrom = 0;
    QList<double> m_marks;
    QString m_currentFile;
    bool m_dark = false;
};

// 7. Schijfbeheer (lsblk live partitions + visual bars + USB format)
struct DiskPart {
    enum Kind { System, Data, Swap, Free };
    QString name;
    qint64 bytes = 0;
    Kind kind = Free;
};
// One disk of `lsblk -J -b` -> its partitions and the unallocated space, in order
QList<DiskPart> diskParts(const QJsonObject &disk);

class DiskManagerApp : public QWidget
{
    Q_OBJECT
public:
    explicit DiskManagerApp(QWidget *parent = nullptr);
    void setDarkTheme(bool dark);

private:
    void refreshDisks();
    QWidget *m_listBox = nullptr;
    QLabel *m_status = nullptr;
    bool m_dark = false;
};

// 8. Arento Terminal (Windows Terminal: tabs in the title bar when hosted in a WinWindow,
// "+" new tab, profile dropdown, Campbell colours on #0c0c0c)
class ArentoTerminalApp : public QWidget
{
    Q_OBJECT
public:
    explicit ArentoTerminalApp(const QString &startDir = QString(), QWidget *parent = nullptr);
    void setDarkTheme(bool dark);
    int tabCount() const;
    void addProfileTab(const QString &profile);

protected:
    void showEvent(QShowEvent *e) override;
    bool event(QEvent *e) override;

private:
    void addTerminalTab(const QString &profile, const QString &dir);
    void closeTerminalTab(int index);
    void buildFindBar();
    void findInTerminal(bool backward);
    void showTabMenu(const QPoint &pos);
    TerminalView *activeTerminal() const;
    TerminalView *createTerminal(const QString &profile, const QString &dir, QWidget *parent);
    void splitActivePane(Qt::Orientation orientation);
    void paneFinished(TerminalView *view, int exitCode);
    void showColorSchemes();
    void showCommandPalette();
    void saveTabs();
    bool restoreTabs();
    void applyOpacity();
    void closeHostWindow();
    void embedTabStripInTitleBar();
    void restoreTabStrip();

    QPointer<QWidget> m_tabStrip; // moved into the WinWindow title bar when hosted there
    QPointer<QTabBar> m_tabBar;   // may be destroyed together with that title bar
    QStackedWidget *m_pages = nullptr;
    QString m_startDir;
    bool m_broadcast = false; // typing goes to every pane of the tab
    QByteArray m_savedTabs;
    QWidget *m_findBar = nullptr;
    QLineEdit *m_findEdit = nullptr;
    QLabel *m_findStatus = nullptr;
    bool m_dark = true;
    bool m_tabStripEmbedded = false;
};

// 9. Camera App (Windows 11 Camera: preview with a vertical control strip on the right,
// photo/video mode and a round shutter; V4L2 detection + ffmpeg capture)
class CameraApp : public QWidget
{
    Q_OBJECT
public:
    explicit CameraApp(QWidget *parent = nullptr);
    ~CameraApp() override;
    void setDarkTheme(bool dark);
    // True when the MP4 has a movie index (moov) with a video track: ffmpeg stopped with
    // SIGTERM exits with 255 both with a finished file and with an unreadable one
    static bool mp4HasVideoTrack(const QString &path);

private:
    void detectCameras();
    void capturePhoto();
    void toggleVideo();
    void stopVideo();
    void videoEnded(int exitCode, bool normalExit);
    void setRecordingUi(bool recording);
    void setVideoMode(bool video);
    QComboBox *m_devCombo = nullptr;
    QLabel *m_preview = nullptr;
    QLabel *m_status = nullptr;
    QAbstractButton *m_shutter = nullptr;
    QToolButton *m_photoModeBtn = nullptr;
    QToolButton *m_videoModeBtn = nullptr;
    QWidget *m_grid = nullptr; // lines over the picture
    bool m_blurBackground = false;
    QProcess *m_videoProc = nullptr;
    QString m_videoPath;
    bool m_videoStopping = false;
    QTimer *m_privacyWatch = nullptr; // stops a recording when camera access is turned off
    bool m_videoMode = false;
    bool m_dark = false;
};
