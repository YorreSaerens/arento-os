#pragma once
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <memory>

class QLabel;
class QProcess;
class QPushButton;
class QTemporaryDir;
class QTimer;

// Accessibility extras: speech to text, caption style, pointer themes and a visual sound signal
namespace Assist {

struct SpeechEngine {
    QString program; // empty when none is installed
    QString model;   // whisper needs a model file
    bool ready() const { return !program.isEmpty() && (!model.isEmpty() || program.contains(QLatin1String("vosk"))); }
};
SpeechEngine speechEngine();
QStringList transcribeArgs(const SpeechEngine &engine, const QString &wav, const QString &language);

// Pointer themes with a "cursors" folder; "" is the standard one
QStringList cursorThemes(const QStringList &iconFolders);
QStringList cursorThemes();

QString captionStyleSheet(const QString &style, int fontPx);
void flashScreen(); // short white flash on every screen, for people who do not hear the sound

void locatePointer(); // rings around the pointer

// Commands of Spraaktoegang. The grid divides an area in nine numbered parts.
struct VoiceAction {
    enum Kind { None, Grid, Part, Click, DoubleClick, RightClick, ScrollDown, ScrollUp, Key, Type, Stop } kind = None;
    int number = 0; // 1 to 9 for Part
    QString text;   // for Key (name for xdotool) and Type
};
VoiceAction voiceAction(const QString &spoken);
QRect gridPart(const QRect &area, int number);

QWidget *visionCards(QWidget *parent);   // magnifier and pointer theme
QWidget *keyboardCards(QWidget *parent); // filter, bounce and mouse keys
QWidget *hearingCards(QWidget *parent);  // flash, captions, speech model

} // namespace Assist

// Spraakgestuurd typen (Win + H): records until it is stopped, then types what was said
class VoiceTypingBar : public QWidget
{
    Q_OBJECT
public:
    explicit VoiceTypingBar(QWidget *parent = nullptr);
    void toggle();

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void start();
    void finish();
    void insert(const QString &text);

    QLabel *m_text = nullptr;
    QPushButton *m_stop = nullptr;
    QPointer<QProcess> m_recorder;
    std::shared_ptr<QTemporaryDir> m_dir;
    bool m_busy = false;
};

// Spraaktoegang: listens in short pieces and carries out what is asked
class VoiceAccessBar : public QWidget
{
    Q_OBJECT
public:
    explicit VoiceAccessBar(QWidget *parent = nullptr);
    void setActive(bool on);

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void listen();
    void carryOut(const QString &spoken);
    void showGrid(const QRect &area);

    QLabel *m_text = nullptr;
    QPointer<QWidget> m_grid;
    QRect m_area;
    bool m_active = false;
    int m_round = 0; // a new number stops the pieces that are still being handled
};

// Runs in the desktop: Spraaktoegang, locating the pointer with Ctrl, and the controller settings
class AccessWatcher : public QObject
{
    Q_OBJECT
public:
    explicit AccessWatcher(QObject *parent = nullptr);

signals:
    void toastRequested(const QString &title, const QString &message);

private:
    void check();
    void pollControlKey();

    QTimer *m_keys = nullptr;
    QPointer<VoiceAccessBar> m_voice;
    bool m_controlDown = false;
    bool m_controlAlone = false;
};
