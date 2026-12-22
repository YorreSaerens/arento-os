#include "assist.h"
#include "a11yi18n.h"
#include "accessibility.h"
#include "appconnect.h"
#include "displaybackend.h"
#include "gaming.h"
#include "settingsui.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPainter>
#include <QPaintEvent>
#include <QCursor>
#include <QGuiApplication>
#include <QHash>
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

namespace {
class PointerRings : public QWidget
{
public:
    PointerRings() : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TranslucentBackground);
        resize(200, 200);
        move(QCursor::pos() - QPoint(100, 100));
        auto *t = new QTimer(this);
        connect(t, &QTimer::timeout, this, [this] {
            m_radius -= 8;
            if (m_radius <= 8)
                close();
            else
                update();
        });
        t->start(30);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        for (const auto &ring : {qMakePair(QColor(0, 0, 0, 160), 6), qMakePair(QColor(255, 255, 255, 230), 3)}) { // visible on every background
            p.setPen(QPen(ring.first, ring.second));
            p.drawEllipse(rect().center(), m_radius, m_radius);
        }
    }

private:
    int m_radius = 94;
};

class VoiceGrid : public QWidget
{
public:
    explicit VoiceGrid(const QRect &area)
        : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TranslucentBackground);
        setGeometry(area);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QFont f = font();
        f.setPixelSize(qBound(10, height() / 8, 40));
        f.setBold(true);
        p.setFont(f);
        for (int n = 1; n <= 9; ++n) {
            const QRect part = gridPart(rect(), n);
            p.setPen(QPen(QColor(0, 103, 192), 2));
            p.drawRect(part);
            const QRect label(part.center() - QPoint(f.pixelSize() * 3 / 5, f.pixelSize() * 3 / 5), QSize(f.pixelSize() * 6 / 5, f.pixelSize() * 6 / 5));
            p.fillRect(label, QColor(0, 0, 0, 190));
            p.setPen(Qt::white);
            p.drawText(label, Qt::AlignCenter, QString::number(n));
        }
    }
};
} // namespace

void locatePointer()
{
    (new PointerRings)->show();
}

QRect gridPart(const QRect &area, int number)
{
    const int i = qBound(1, number, 9) - 1, col = i % 3, row = i / 3;
    const int left = area.width() * col / 3, right = area.width() * (col + 1) / 3;
    const int top = area.height() * row / 3, bottom = area.height() * (row + 1) / 3;
    return QRect(area.x() + left, area.y() + top, right - left, bottom - top);
}

VoiceAction voiceAction(const QString &spoken)
{
    QString s = spoken.trimmed();
    while (!s.isEmpty() && QStringLiteral(".,!?").contains(s.back()))
        s.chop(1);
    const QString low = s.toLower();
    static const QStringList numbers{"een", "twee", "drie", "vier", "vijf", "zes", "zeven", "acht", "negen"};
    static const QHash<QString, QString> keys{{"enter", "Return"}, {"escape", "Escape"}, {"tab", "Tab"}, {"spatie", "space"}, {"backspace", "BackSpace"}, {"delete", "Delete"},
                                              {"omhoog", "Up"}, {"omlaag", "Down"}, {"links", "Left"}, {"rechts", "Right"}};
    static const QHash<QString, VoiceAction::Kind> plain{{"klik", VoiceAction::Click}, {"klikken", VoiceAction::Click}, {"dubbelklik", VoiceAction::DoubleClick},
                                                         {"rechtsklik", VoiceAction::RightClick}, {"klik rechts", VoiceAction::RightClick}, {"raster", VoiceAction::Grid},
                                                         {"stop met luisteren", VoiceAction::Stop}};
    if (const auto it = plain.constFind(low); it != plain.cend())
        return {it.value(), 0, {}};
    if (low.startsWith(QLatin1String("typ ")))
        return {VoiceAction::Type, 0, s.mid(4)};
    if (low.startsWith(QLatin1String("druk op "))) {
        const QString key = keys.value(low.mid(8));
        return {key.isEmpty() ? VoiceAction::None : VoiceAction::Key, 0, key};
    }
    const A11yI18n::VoiceCommandMatch m = A11yI18n::parseVoiceAccessCommand(s);
    if (m.action == QLatin1String("scroll_down"))
        return {VoiceAction::ScrollDown, 0, {}};
    if (m.action == QLatin1String("scroll_up"))
        return {VoiceAction::ScrollUp, 0, {}};
    if (m.action == QLatin1String("show_numbers"))
        return {VoiceAction::Grid, 0, {}};
    const QString number = m.action == QLatin1String("click") ? m.target.toLower() : low;
    bool ok = false;
    const int digit = number.toInt(&ok);
    const int n = ok ? digit : int(numbers.indexOf(QString(number).replace("één", "een"))) + 1;
    if (n < 1 || n > 9)
        return {};
    return {VoiceAction::Part, n, m.action == QLatin1String("click") ? QString("click") : QString()};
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

    addChoice(box, "Muisaanwijzer zoeken met Ctrl", "Druk kort op Ctrl om te zien waar de aanwijzer staat", "a11y/mouseLocatorCtrl", {"Uit", "Aan"}, {0, 1}, 0);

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

    addChoice(box, "Spraaktoegang", "De pc met je stem bedienen: 'toon nummers', een cijfer, 'klik', 'scroll omlaag', 'typ ...', 'druk op enter', 'stop met luisteren'. "
                                       "Alles blijft op deze pc.", "a11y/voiceAccess", {"Uit", "Aan"}, {0, 1}, 0);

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

// ---------------------------------------------------------------------------
// VoiceAccessBar
// ---------------------------------------------------------------------------
VoiceAccessBar::VoiceAccessBar(QWidget *parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_StyledBackground);
    setFixedSize(420, 44);
    setStyleSheet("VoiceAccessBar { background: #12141a; border: 1px solid #334155; } QLabel { color: #f8fafc; font-size: 13px; }");
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(16, 4, 16, 4);
    m_text = new QLabel(this);
    row->addWidget(m_text);
}

void VoiceAccessBar::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    ++m_round;
    if (!on) {
        hide();
        if (m_grid)
            m_grid->close();
        return;
    }
    if (const QScreen *s = QGuiApplication::primaryScreen())
        move(s->geometry().center().x() - width() / 2, s->geometry().top() + 8);
    m_text->setText("Luisteren...");
    show();
    listen();
}

void VoiceAccessBar::listen()
{
    // A piece of four seconds, written out on this pc; then the next one
    const int round = m_round;
    auto dir = std::make_shared<QTemporaryDir>();
    const QString wav = dir->filePath("spraak.wav");
    AsyncProc::run("ffmpeg", {"-nostdin", "-y", "-loglevel", "error", "-f", "pulse", "-i", "default", "-t", "4", "-ar", "16000", "-ac", "1", wav}, this,
                   [this, dir, wav, round](int code, const QString &, const QString &) {
        if (round != m_round)
            return;
        const auto engine = Assist::speechEngine();
        if (code != 0 || !engine.ready()) {
            QSettings("Arento", "ArentoOS").setValue("a11y/voiceAccess", 0);
            setActive(false);
            emit toastRequested("Spraaktoegang", "Gestopt: de microfoon werkt niet of spraakherkenning ontbreekt.");
            return;
        }
        m_text->setText("Verwerken...");
        const QString language = QSettings("Arento", "ArentoOS").value("a11y/speechLanguage", QLocale().name().left(2)).toString();
        AsyncProc::run(engine.program, Assist::transcribeArgs(engine, wav, language), this, [this, dir, round](int result, const QString &out, const QString &) {
            if (round != m_round)
                return;
            m_text->setText("Luisteren...");
            if (result == 0)
                carryOut(LiveCaptionsBar::cleanTranscriptLine(out));
            if (round == m_round)
                listen();
        }, 60000);
    }, 10000);
}

void VoiceAccessBar::showGrid(const QRect &area)
{
    if (m_grid)
        m_grid->close();
    m_area = area;
    m_grid = new Assist::VoiceGrid(area);
    m_grid->show();
}

void VoiceAccessBar::carryOut(const QString &spoken)
{
    using Assist::VoiceAction;
    const VoiceAction a = Assist::voiceAction(spoken);
    const auto xdotool = [](const QStringList &args) { AsyncProc::run("xdotool", args, nullptr, {}, 10000); };
    if (!spoken.isEmpty())
        m_text->setText(a.kind == VoiceAction::None ? "Niet begrepen: " + spoken.left(40) : spoken.left(50));
    switch (a.kind) {
    case VoiceAction::None:
        return;
    case VoiceAction::Grid:
        if (const QScreen *s = QGuiApplication::primaryScreen())
            showGrid(s->geometry());
        return;
    case VoiceAction::Part: {
        if (!m_grid)
            return;
        const QRect part = Assist::gridPart(m_area, a.number);
        QCursor::setPos(part.center());
        if (a.text.isEmpty() && part.width() > 60 && part.height() > 60) {
            showGrid(part);
            return;
        }
        m_grid->close();
        if (!a.text.isEmpty())
            xdotool({"click", "1"});
        return;
    }
    case VoiceAction::Click:
    case VoiceAction::DoubleClick:
    case VoiceAction::RightClick:
        if (m_grid)
            m_grid->close();
        xdotool(a.kind == VoiceAction::DoubleClick ? QStringList{"click", "--repeat", "2", "--delay", "80", "1"}
                                                   : QStringList{"click", a.kind == VoiceAction::RightClick ? "3" : "1"});
        return;
    case VoiceAction::ScrollDown:
    case VoiceAction::ScrollUp:
        xdotool({"click", "--repeat", "6", "--delay", "20", a.kind == VoiceAction::ScrollDown ? "5" : "4"});
        return;
    case VoiceAction::Key:
        xdotool({"key", "--clearmodifiers", a.text});
        return;
    case VoiceAction::Type:
        xdotool({"type", "--clearmodifiers", "--delay", "8", "--", a.text});
        return;
    case VoiceAction::Stop:
        QSettings("Arento", "ArentoOS").setValue("a11y/voiceAccess", 0);
        setActive(false);
        return;
    }
}

// ---------------------------------------------------------------------------
// AccessWatcher
// ---------------------------------------------------------------------------
AccessWatcher::AccessWatcher(QObject *parent)
    : QObject(parent)
    , m_keys(new QTimer(this))
{
    m_keys->setInterval(40);
    connect(m_keys, &QTimer::timeout, this, &AccessWatcher::pollControlKey);
    auto *t = new QTimer(this);
    connect(t, &QTimer::timeout, this, &AccessWatcher::check);
    t->start(3000);

    // A controller that is connected gets the chosen dead zone
    auto *zone = new QTimer(this);
    zone->setSingleShot(true);
    zone->setInterval(1500);
    connect(zone, &QTimer::timeout, this, [] { AppConnect::applyDeadZone(QSettings("Arento", "ArentoOS").value("gaming/deadZone", 0).toInt()); });
    auto *devices = new QFileSystemWatcher(this);
    if (QFileInfo::exists("/dev/input"))
        devices->addPath("/dev/input");
    connect(devices, &QFileSystemWatcher::directoryChanged, zone, qOverload<>(&QTimer::start));
    zone->start();
}

void AccessWatcher::check()
{
    const QSettings cfg("Arento", "ArentoOS");
    // Both need the X server: a Wayland session does not let one app see keys or click elsewhere
    const bool x11 = QGuiApplication::platformName() == QLatin1String("xcb");
    if (x11 && A11yI18n::isMousePointerLocatorEnabled())
        m_keys->start();
    else
        m_keys->stop();

    const bool voice = cfg.value("a11y/voiceAccess", 0).toInt() == 1;
    if (voice && (!x11 || QStandardPaths::findExecutable("xdotool").isEmpty() || !Assist::speechEngine().ready())) {
        QSettings("Arento", "ArentoOS").setValue("a11y/voiceAccess", 0);
        emit toastRequested("Spraaktoegang", x11 ? "Hiervoor zijn xdotool en spraakherkenning met een taalmodel nodig. Kijk bij Instellingen, Toegankelijkheid."
                                                 : "Spraaktoegang werkt alleen in de gewone sessie, niet in Wayland.");
        return;
    }
    if (voice && !m_voice) {
        m_voice = new VoiceAccessBar(qobject_cast<QWidget *>(parent()));
        connect(m_voice, &VoiceAccessBar::toastRequested, this, &AccessWatcher::toastRequested);
    }
    if (m_voice)
        m_voice->setActive(voice);
}

void AccessWatcher::pollControlKey()
{
    const Accessibility::KeyState keys = Accessibility::keyState();
    if (keys.control && !m_controlDown)
        m_controlAlone = true;
    if (keys.other || QGuiApplication::mouseButtons() != Qt::NoButton)
        m_controlAlone = false; // a shortcut such as Ctrl + C
    if (!keys.control && m_controlDown && m_controlAlone)
        Assist::locatePointer();
    m_controlDown = keys.control;
}
