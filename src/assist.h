#pragma once
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <memory>

class QLabel;
class QProcess;
class QPushButton;
class QTemporaryDir;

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
