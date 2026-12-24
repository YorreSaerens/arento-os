#pragma once
#include <QWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QDialog>
#include <QPointer>
#include <QString>
#include <QStringList>

class QLabel;
class QTimer;
class QLineEdit;
class QTabWidget;

// Floating Windows 11-style live screen magnifier (Win + Plus / Minus)
class MagnifierOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit MagnifierOverlay(QWidget *parent = nullptr);
    void setZoom(double factor);
    double zoom() const { return m_zoom; }
    void toggleOpen();
    void zoomIn();
    void zoomOut();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    void captureFrame();

    double m_zoom = 2.0;
    QLabel *m_zoomLbl = nullptr;
    QLabel *m_canvas = nullptr;
    QTimer *m_timer = nullptr;
    QPoint m_dragOffset;
    bool m_docked = false;
    bool m_invert = false;
};

// Floating Windows 11-style Touch / On-Screen Keyboard
class OnScreenKeyboard : public QWidget
{
    Q_OBJECT
public:
    explicit OnScreenKeyboard(QWidget *parent = nullptr);
    void toggleOpen(const QSize &desktopSize);
    // Deliver keys straight to this widget as Qt key events instead of via xdotool
    // (lock screen: xdotool/XTEST cannot type into a native Wayland window). Keys are
    // dropped while the widget is hidden or disabled. nullptr restores xdotool.
    static QList<QStringList> letterRows(const QString &layout, bool symbols);
    void setDirectTarget(QWidget *target) { m_target = target; }

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void paintEvent(QPaintEvent *e) override;
    void showEvent(QShowEvent *e) override;

private:
    void sendKey(const QString &text, bool isSpecial = false);
    void buildKeys();
    void applyLook();
    QVBoxLayout *m_rows = nullptr;
    QPushButton *m_close = nullptr;
    QPushButton *m_shiftKey = nullptr;
    QList<QPushButton *> m_keys, m_letters;
    QString m_layout; // of the real keyboard, so the keys are where you expect them
    bool m_symbols = false;
    bool m_shift = false;
    bool m_dark = false;
    QPoint m_dragOffset;
    QPointer<QWidget> m_target;
};

// Floating Arento Live Captions bar (PipeWire monitor + local whisper.cpp / Vosk)
class LiveCaptionsBar : public QWidget
{
    Q_OBJECT
public:
    explicit LiveCaptionsBar(QWidget *parent = nullptr);
    ~LiveCaptionsBar() override;
    void toggleOpen(const QSize &desktopSize);
    static QString cleanTranscriptLine(const QString &raw);

private:
    void startCaptureLoop();
    void stopCaptureLoop();
    void captureAndTranscribeChunk();

    QLabel *m_text = nullptr;
    QTimer *m_pulse = nullptr;
    bool m_busy = false;
    QString m_engine;    // "whisper", "vosk", or ""
    QString m_modelPath;
};

// Windows 11 Emoji, Kaomoji & Symbols Picker (Win + .)
class EmojiPickerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit EmojiPickerDialog(bool dark, QWidget *parent = nullptr);
    QString selectedText() const { return m_selected; }

private:
    void populateGrid(QWidget *container, const QString &filter, int mode);

    bool m_dark = false;
    QString m_selected;
    QLineEdit *m_search = nullptr;
    QWidget *m_emojiHost = nullptr;
    QWidget *m_kaomojiHost = nullptr;
    QWidget *m_symbolHost = nullptr;
};

namespace Accessibility {

void applyColorFilter(const QString &mode);
QString currentColorFilter(); // "Uit" when no filter is active
bool colorFilterEnabled();
// On restores the last used filter (grayscale the first time, like Windows)
void setColorFilterEnabled(bool on);
bool screenReaderAvailable(); // Orca installed
void setScreenReader(bool enabled);
bool screenReaderEnabled();
// Mono audio: remap-sink with one channel on top of the default sink
void setMonoAudio(bool on);
bool monoAudioEnabled();
void selectOutputSink(const QString &sink); // default output; keeps mono audio on the new device
// Sticky keys through the XKB extension
void setStickyKeys(bool on);
bool stickyKeysEnabled();
// Puts the saved sticky, slow, bounce and mouse keys on the X server; it forgets them at sign-out
// Which keys are down right now (X11)
struct KeyState {
    bool control = false;
    bool other = false;
};
KeyState keyState();
void applyKeyControls();
void applyHighContrast(const QString &themeName);
void setSystemLanguage(const QString &langLabel);
QString currentSystemLanguage();
// Where arento_<locale>.qm is looked up, in order of priority, for a binary in `appDir`.
QStringList translationSearchDirs(const QString &appDir);

} // namespace Accessibility
