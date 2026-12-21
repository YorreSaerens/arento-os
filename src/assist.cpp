#include "assist.h"
#include "a11yi18n.h"
#include "accessibility.h"
#include "displaybackend.h"
#include "gaming.h"
#include "settingsui.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

namespace Assist {

using namespace SettingsUi;

SpeechEngine speechEngine()
{
    SpeechEngine e;
    for (const QString &name : QStringList{"whisper-cli", "whisper-cpp", "vosk-transcriber"}) {
        if (!QStandardPaths::findExecutable(name).isEmpty()) {
            e.program = name;
            break;
        }
    }
    // The larger model is the better one
    const QString home = QDir::homePath() + "/.local/share/arento/";
    for (const QString &size : QStringList{"medium", "small", "base", "tiny"}) {
        for (const QString &folder : QStringList{home + "whisper", home + "models", QString("/usr/share/whisper")}) {
            const QString path = folder + "/ggml-" + size + ".bin";
            if (e.model.isEmpty() && QFile::exists(path))
                e.model = path;
        }
    }
    return e;
}

QStringList transcribeArgs(const SpeechEngine &engine, const QString &wav, const QString &language)
{
    if (engine.program.contains(QLatin1String("vosk")))
        return {"-i", wav};
    return {"-m", engine.model, "-l", language.isEmpty() ? QString("auto") : language, "-nt", "-f", wav};
}

QStringList cursorThemes(const QStringList &iconFolders)
{
    static const QRegularExpression safe(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9 ._-]*$")); // it goes into a shell file
    QStringList out;
    for (const QString &folder : iconFolders) {
        for (const QString &name : QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (name != QLatin1String("default") && safe.match(name).hasMatch() && !out.contains(name) && QDir(folder + '/' + name + "/cursors").exists())
                out << name;
        }
    }
    out.sort(Qt::CaseInsensitive);
    return out;
}

QStringList cursorThemes()
{
    return cursorThemes({QDir::homePath() + "/.icons", QDir::homePath() + "/.local/share/icons", "/usr/share/icons"});
}

QString captionStyleSheet(const QString &style, int fontPx)
{
    const bool light = style == QLatin1String("Zwart op wit");
    return QStringLiteral("color: %1; background: transparent; font-size: %2px;")
        .arg(light ? "#000000" : style == QLatin1String("Geel op zwart") ? "#ffe600" : "#f8fafc").arg(qBound(10, fontPx, 48));
}

void flashScreen()
{
    // At most once a second: faster flashing can cause a seizure
    static qint64 last = 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - last < 1000)
        return;
    last = now;
    for (QScreen *screen : QGuiApplication::screens()) {
        auto *w = new QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput);
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->setAttribute(Qt::WA_ShowWithoutActivating);
        w->setStyleSheet("background: white;");
        w->setWindowOpacity(0.7);
        w->setGeometry(screen->geometry());
        w->show();
        QTimer::singleShot(180, w, &QWidget::close);
    }
}

// A card with a choice that is kept as a number in the settings
static QComboBox *addChoice(QWidget *box, const QString &title, const QString &sub, const QString &key, const QStringList &labels,
                            const QList<int> &values, int fallback, const std::function<void()> &changed = {})
{
    auto *cb = addCombo(addCard(box, title, sub), labels, qMax(0, int(values.indexOf(settings().value(key, fallback).toInt()))), title);
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [key, values, changed](int i) {
        settings().setValue(key, values.value(i));
        if (changed)
            changed();
    });
    return cb;
}

QWidget *visionCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    addChoice(box, "Weergave van Vergrootglas", "Geldt als je Vergrootglas opnieuw opent", "a11y/magnifierDocked", {"Venster", "Gedokt bovenaan"}, {0, 1}, 0);
    addChoice(box, "Kleuren omkeren in Vergrootglas", "Lichte tekst op een donkere achtergrond", "a11y/magnifierInvert", {"Uit", "Aan"}, {0, 1}, 0);

    const QStringList themes = cursorThemes();
    auto *cb = addCombo(addCard(box, "Stijl van de muisaanwijzer", "Geldt nadat je je opnieuw hebt aangemeld. Meer stijlen: pakket xcursor-themes."),
                        QStringList{"Standaard"} + themes, int(themes.indexOf(settings().value("a11y/cursorTheme").toString())) + 1, "Stijl van de muisaanwijzer");
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [themes](int i) { A11yI18n::setCursorTheme(i > 0 ? themes.value(i - 1) : QString()); });
    return box;
}

QWidget *keyboardCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const auto apply = [] { Accessibility::applyKeyControls(); };
    addChoice(box, "Filtertoetsen", "Een toets telt pas als je die even ingedrukt houdt", "accessibility/slowKeysMs",
              {"Uit", "0,3 seconde", "0,5 seconde", "1 seconde"}, {0, 300, 500, 1000}, 0, apply);
    addChoice(box, "Herhaalde aanslagen negeren", "Dezelfde toets snel na elkaar telt één keer", "accessibility/bounceKeysMs",
              {"Uit", "0,3 seconde", "0,5 seconde", "1 seconde"}, {0, 300, 500, 1000}, 0, apply);
    addChoice(box, "Muistoetsen", "De muisaanwijzer bewegen met het numerieke toetsenblok, met Num Lock uit", "accessibility/mouseKeys",
              {"Uit", "Aan"}, {0, 1}, 0, apply);
    if (DisplayBackend::isWayland())
        box->setEnabled(false); // these are controls of the X server
    return box;
}

QWidget *hearingCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    auto *flash = addCombo(addCard(box, "Scherm laten knipperen bij een melding", "Een korte lichtflits als je geluiden niet hoort"),
                           {"Uit", "Aan"}, A11yI18n::isVisualSoundFlashEnabled() ? 1 : 0, "Scherm laten knipperen bij een melding");
    QObject::connect(flash, &QComboBox::currentIndexChanged, box, [](int i) {
        A11yI18n::setVisualSoundFlashEnabled(i == 1);
        if (i == 1)
            flashScreen();
    });
    addChoice(box, "Tekstgrootte van liveondertitels", "Geldt als je de ondertitels opnieuw opent", "a11y/captionSize",
              {"Klein", "Normaal", "Groot", "Extra groot"}, {13, 16, 22, 30}, 16);
    const QStringList styles{"Wit op zwart", "Zwart op wit", "Geel op zwart"};
    auto *style = addCombo(addCard(box, "Kleur van liveondertitels", ""), styles,
                           qMax(0, int(styles.indexOf(settings().value("a11y/captionStyle").toString()))), "Kleur van liveondertitels");
    QObject::connect(style, &QComboBox::currentIndexChanged, box, [styles](int i) { settings().setValue("a11y/captionStyle", styles.value(i)); });
    addChoice(box, "Plaats van liveondertitels", "", "a11y/captionBottom", {"Bovenaan", "Onderaan"}, {0, 1}, 0);
    addChoice(box, "Microfoon ook ondertitelen", "Ook wat jij zelf zegt", "a11y/captionMic", {"Uit", "Aan"}, {0, 1}, 0);

    // The model is downloaded only when the user asks for it
    const SpeechEngine engine = speechEngine();
    QLabel *status = nullptr;
    auto *row = addCard(box, "Spraakherkenning op deze pc",
                        engine.program.isEmpty() ? QString("Er is nog geen spraakherkenning (whisper-cli of vosk-transcriber) geïnstalleerd. Debian 12 en 13 hebben er geen pakket voor.")
                        : engine.ready() ? QString("Gereed. Voor liveondertitels en spraakgestuurd typen (Win + H).") : QString("Kies een taalmodel om te downloaden"),
                        &status);
    const QStringList models{"ggml-tiny", "ggml-base", "ggml-small"};
    auto *model = addCombo(row, {"Klein (75 MB)", "Normaal (142 MB)", "Nauwkeurig (466 MB)"}, 1, "Taalmodel");
    auto *get = addButton(row, "Downloaden");
    QObject::connect(get, &QPushButton::clicked, box, [get, status, model, models] {
        QStringList cmd = A11yI18n::buildWhisperModelDownloadCommand(models.value(model->currentIndex()));
        // Under another name until it is complete: half a model does not work
        const QString target = cmd.last(), part = target + ".part";
        cmd.last() = part;
        get->setEnabled(false);
        status->setText("Bezig met downloaden...");
        AsyncProc::run(cmd.takeFirst(), cmd, status, [get, status, target, part](int code, const QString &, const QString &err) {
            get->setEnabled(true);
            if (code == 0) {
                QFile::remove(target);
                QFile::rename(part, target);
                status->setText("Het taalmodel is gedownload");
            } else {
                QFile::remove(part);
                status->setText(firstLine(err, "Downloaden is mislukt"));
            }
        }, 3600000);
    });
    return box;
}

} // namespace Assist

// ---------------------------------------------------------------------------
// VoiceTypingBar
// ---------------------------------------------------------------------------
VoiceTypingBar::VoiceTypingBar(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating); // the text goes to the window that has the focus
    setAttribute(Qt::WA_StyledBackground);
    setFixedSize(380, 60);
    setStyleSheet("VoiceTypingBar { background: #12141a; border: 1px solid #334155; }"
                  "QLabel { color: #f8fafc; font-size: 13px; }"
                  "QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 14px; }");
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(16, 8, 12, 8);
    m_text = new QLabel(this);
    m_text->setWordWrap(true);
    m_stop = new QPushButton("Klaar", this);
    m_stop->setFocusPolicy(Qt::NoFocus);
    connect(m_stop, &QPushButton::clicked, this, &VoiceTypingBar::toggle);
    row->addWidget(m_text, 1);
    row->addWidget(m_stop);
}

void VoiceTypingBar::toggle()
{
    if (m_busy)
        return;
    if (m_recorder)
        finish();
    else
        start();
}

void VoiceTypingBar::start()
{
    if (!Assist::speechEngine().ready()) {
        emit toastRequested("Spraakgestuurd typen", "Spraakherkenning is nog niet klaar. Kijk bij Instellingen, Toegankelijkheid.");
        return;
    }
    m_dir = std::make_shared<QTemporaryDir>();
    if (!m_dir->isValid() || QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
        emit toastRequested("Spraakgestuurd typen", "Opnemen kan niet: ffmpeg ontbreekt.");
        return;
    }
    m_recorder = new QProcess(this);
    m_recorder->start("ffmpeg", {"-y", "-loglevel", "error", "-f", "pulse", "-i", "default", "-t", "120", "-ar", "16000", "-ac", "1", m_dir->filePath("spraak.wav")});
    m_text->setText("Luisteren... Druk opnieuw op Win + H als je klaar bent.");
    m_stop->setEnabled(true);
    if (QScreen *s = QGuiApplication::primaryScreen())
        move(s->geometry().center().x() - width() / 2, s->geometry().bottom() - height() - 90);
    show();
    raise();
}

void VoiceTypingBar::finish()
{
    m_busy = true;
    m_stop->setEnabled(false);
    m_text->setText("Bezig met uitschrijven...");
    QProcess *proc = m_recorder;
    m_recorder = nullptr;
    Gaming::stopRecorderAsync(proc, 3000, [this, proc] {
        proc->deleteLater();
        const auto engine = Assist::speechEngine();
        const QString language = QSettings("Arento", "ArentoOS").value("a11y/speechLanguage", QLocale().name().left(2)).toString();
        AsyncProc::run(engine.program, Assist::transcribeArgs(engine, m_dir->filePath("spraak.wav"), language), this, [this](int code, const QString &out, const QString &) {
            m_busy = false;
            m_dir.reset(); // the recording is not kept
            hide();
            const QString text = LiveCaptionsBar::cleanTranscriptLine(out);
            if (code != 0 || text.isEmpty())
                emit toastRequested("Spraakgestuurd typen", "Er is geen spraak herkend.");
            else
                insert(text);
        }, 300000);
    });
}

void VoiceTypingBar::insert(const QString &text)
{
    if (!DisplayBackend::isWayland() && !QStandardPaths::findExecutable("xdotool").isEmpty()) {
        QProcess::startDetached("xdotool", {"type", "--clearmodifiers", "--delay", "8", "--", text + ' '});
        return;
    }
    QGuiApplication::clipboard()->setText(text);
    emit toastRequested("Spraakgestuurd typen", "De tekst staat op het klembord.");
}
