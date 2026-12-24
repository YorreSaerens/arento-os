#include "accessibility.h"
#include "assist.h"
#include <QTemporaryDir>
#include <memory>
#include "theme.h"
#include "asyncproc.h"
#include "icons.h"
#include "sysbackends.h"
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QTabWidget>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QTimer>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QCoreApplication>
#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QApplication>
#include <QClipboard>
#include <QProcess>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <QSaveFile>

// ============================================================================
// 1. MagnifierOverlay (Windows 11 Vergrootglas — Win + '+' / '-')
// ============================================================================
MagnifierOverlay::MagnifierOverlay(QWidget *parent)
    : QWidget(parent)
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setFixedSize(400, 260);
    setStyleSheet(
        "MagnifierOverlay { background: #1c1f26; border: 2px solid #0067c0; border-radius: 12px; }"
        "QPushButton { background: #2d323e; color: #f8fafc; border: 1px solid #3f4656; border-radius: 6px; padding: 3px 10px; font-size: 13px; font-weight: bold; }"
        "QPushButton:hover { background: #0067c0; }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(8, 6, 8, 8);
    vl->setSpacing(6);

    auto *bar = new QHBoxLayout();
    auto *title = new QLabel("<b>Vergrootglas</b>", this);
    title->setStyleSheet("color: #f8fafc; font-size: 12px;");
    m_zoomLbl = new QLabel("200%", this);
    m_zoomLbl->setStyleSheet("color: #38bdf8; font-size: 12px; font-weight: bold;");

    auto *outBtn = new QPushButton("−", this);
    outBtn->setFixedSize(28, 24);
    auto *inBtn = new QPushButton("+", this);
    inBtn->setFixedSize(28, 24);
    auto *closeBtn = new QPushButton("×", this);
    closeBtn->setFixedSize(28, 24);

    connect(outBtn, &QPushButton::clicked, this, &MagnifierOverlay::zoomOut);
    connect(inBtn, &QPushButton::clicked, this, &MagnifierOverlay::zoomIn);
    connect(closeBtn, &QPushButton::clicked, this, [this] {
        m_timer->stop();
        hide();
    });

    bar->addWidget(title);
    bar->addSpacing(8);
    bar->addWidget(m_zoomLbl);
    bar->addStretch();
    bar->addWidget(outBtn);
    bar->addWidget(inBtn);
    bar->addWidget(closeBtn);
    vl->addLayout(bar);

    m_canvas = new QLabel(this);
    m_canvas->setFixedSize(384, 212);
    m_canvas->setStyleSheet("background: #0f172a; border: 1px solid #334155; border-radius: 6px;");
    m_canvas->setAlignment(Qt::AlignCenter);
    vl->addWidget(m_canvas);

    m_timer = new QTimer(this);
    m_timer->setInterval(55);
    connect(m_timer, &QTimer::timeout, this, &MagnifierOverlay::captureFrame);
}

void MagnifierOverlay::setZoom(double factor)
{
    m_zoom = qBound(1.25, factor, 5.0);
    m_zoomLbl->setText(QString("%1%").arg(qRound(m_zoom * 100)));
}

void MagnifierOverlay::toggleOpen()
{
    if (isVisible()) {
        m_timer->stop();
        hide();
    } else {
        const QSettings cfg("Arento", "ArentoOS");
        m_docked = cfg.value("a11y/magnifierDocked", 0).toInt() == 1;
        m_invert = cfg.value("a11y/magnifierInvert", 0).toInt() == 1;
        QScreen *scr = QGuiApplication::primaryScreen();
        const QRect sg = scr ? scr->geometry() : QRect(0, 0, 1280, 800);
        if (m_docked)
            setFixedSize(sg.width(), qMax(200, sg.height() / 3));
        else
            setFixedSize(400, 260);
        m_canvas->setFixedSize(width() - 16, height() - 48);
        move(m_docked ? sg.topLeft() : QPoint(440, 40));
        show();
        raise();
        m_timer->start();
        captureFrame();
    }
}

void MagnifierOverlay::zoomIn()
{
    setZoom(m_zoom + 0.5);
    if (!isVisible()) toggleOpen();
}

void MagnifierOverlay::zoomOut()
{
    if (m_zoom <= 1.5) {
        m_timer->stop();
        hide();
        return;
    }
    setZoom(m_zoom - 0.5);
}

void MagnifierOverlay::captureFrame()
{
    const QPoint cur = QCursor::pos();
    auto *scr = QGuiApplication::screenAt(cur);
    if (!scr) scr = QGuiApplication::primaryScreen();
    if (!scr || !isVisible()) return;
    const QRect sg = scr->geometry();
    const int srcW = qMin(sg.width(), qMax(32, qRound(m_canvas->width() / m_zoom)));
    const int srcH = qMin(sg.height(), qMax(24, qRound(m_canvas->height() / m_zoom)));
    const int sx = qBound(sg.left(), cur.x() - srcW / 2, qMax(sg.left(), sg.right() - srcW));
    // The docked view starts below itself, or it would show its own picture
    const int top = m_docked && geometry().intersects(sg) ? qMin(geometry().bottom() + 1, sg.bottom() - srcH) : sg.top();
    const int sy = qBound(top, cur.y() - srcH / 2, qMax(top, sg.bottom() - srcH));
    QPixmap shot = scr->grabWindow(0, sx - sg.x(), sy - sg.y(), srcW, srcH);
    if (m_invert && !shot.isNull()) {
        QImage image = shot.toImage();
        image.invertPixels();
        shot = QPixmap::fromImage(image);
    }
    if (!shot.isNull())
        m_canvas->setPixmap(shot.scaled(m_canvas->size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
}

void MagnifierOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        m_dragOffset = e->globalPosition().toPoint() - frameGeometry().topLeft();
}

void MagnifierOverlay::mouseMoveEvent(QMouseEvent *e)
{
    if ((e->buttons() & Qt::LeftButton) && !m_docked)
        move(e->globalPosition().toPoint() - m_dragOffset);
}

// ============================================================================
// 2. OnScreenKeyboard (Windows 11 Schermtoetsenbord — Touch & 2-in-1)
// ============================================================================
OnScreenKeyboard::OnScreenKeyboard(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("osk");
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool | Qt::WindowDoesNotAcceptFocus);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAccessibleName("Schermtoetsenbord");
    setFixedSize(820, 306);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(10, 4, 10, 10);
    vl->setSpacing(5);
    auto *hdr = new QHBoxLayout();
    hdr->addStretch();
    m_close = new QPushButton(this);
    m_close->setObjectName("oskClose");
    m_close->setFocusPolicy(Qt::NoFocus);
    m_close->setAccessibleName("Schermtoetsenbord sluiten");
    m_close->setFixedSize(36, 26);
    connect(m_close, &QPushButton::clicked, this, &QWidget::hide);
    hdr->addWidget(m_close);
    vl->addLayout(hdr);
    m_rows = new QVBoxLayout();
    m_rows->setSpacing(5);
    vl->addLayout(m_rows, 1);
    buildKeys();
}

QList<QStringList> OnScreenKeyboard::letterRows(const QString &layout, bool symbols)
{
    if (symbols)
        return {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                {"@", "#", "€", "$", "&", "%", "(", ")", "=", "+"},
                {"-", "_", "/", "\\", "*", "\"", "'", ":", ";", "~"},
                {"!", "?", "<", ">", "[", "]", "{", "}"}};
    const QString kind = layout.section('(', 0, 0).section(' ', 0, 0);
    if (kind == "be" || kind == "fr")
        return {{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                {"a", "z", "e", "r", "t", "y", "u", "i", "o", "p"},
                {"q", "s", "d", "f", "g", "h", "j", "k", "l", "m"},
                {"w", "x", "c", "v", "b", "n", "é", "è", "ç", "à"}};
    const QString y = kind == "de" ? "z" : "y", z = kind == "de" ? "y" : "z";
    QList<QStringList> rows{{"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
                            {"q", "w", "e", "r", "t", y, "u", "i", "o", "p"},
                            {"a", "s", "d", "f", "g", "h", "j", "k", "l"},
                            {z, "x", "c", "v", "b", "n", "m"}};
    if (kind == "de") {
        rows[1] << "ü";
        rows[2] << "ö" << "ä";
        rows[3] << "ß";
    }
    return rows;
}

void OnScreenKeyboard::buildKeys()
{
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        delete item; // the row, not its keys
    }
    // A key can ask for this rebuild from its own click
    for (QPushButton *key : std::as_const(m_keys)) {
        key->hide();
        key->deleteLater();
    }
    m_keys.clear();
    m_letters.clear();

    const auto key = [this](QHBoxLayout *row, const QString &text, int stretch, const QString &name = QString()) {
        auto *b = new QPushButton(text == "&" ? QString("&&") : text, this);
        b->setFocusPolicy(Qt::NoFocus);
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding);
        if (!name.isEmpty())
            b->setAccessibleName(name);
        row->addWidget(b, stretch);
        m_keys << b;
        return b;
    };
    const auto special = [this, key](QHBoxLayout *row, const QString &text, int stretch, const QString &send, const QString &name) {
        auto *b = key(row, text, stretch, name);
        b->setProperty("control", true);
        connect(b, &QPushButton::clicked, this, [this, send] { sendKey(send, true); });
        return b;
    };
    const auto rows = letterRows(m_layout, m_symbols);
    for (int r = 0; r < rows.size(); ++r) {
        auto *rl = new QHBoxLayout();
        rl->setSpacing(5);
        if (r == 1)
            special(rl, "Tab", 12, "Tab", "Tab");
        if (r == 3) {
            m_shiftKey = key(rl, "⇧", 18, "Shift");
            m_shiftKey->setProperty("control", true);
            m_shiftKey->setCheckable(true);
            m_shiftKey->setChecked(m_shift);
            connect(m_shiftKey, &QPushButton::toggled, this, [this](bool on) {
                m_shift = on;
                for (QPushButton *letter : std::as_const(m_letters)) {
                    const QString text = letter->property("key").toString();
                    letter->setText(on ? text.toUpper() : text);
                }
            });
        }
        for (const QString &k : rows.at(r)) {
            auto *b = key(rl, k, 10);
            if (k.at(0).isLetter()) {
                b->setProperty("key", k);
                m_letters << b;
                if (m_shift)
                    b->setText(k.toUpper());
            }
            connect(b, &QPushButton::clicked, this, [this, k] {
                const bool upper = m_shift;
                if (upper)
                    m_shiftKey->setChecked(false); // one capital, like on a phone
                sendKey(upper ? k.toUpper() : k, false);
            });
        }
        if (r == 0)
            special(rl, "⌫", 16, "BackSpace", "Backspace");
        else if (r == 2)
            special(rl, "Enter", 18, "Return", "Enter")->setObjectName("accentKey");
        m_rows->addLayout(rl, 1);
    }
    auto *bottom = new QHBoxLayout();
    bottom->setSpacing(5);
    auto *symbols = key(bottom, m_symbols ? "abc" : "&&123", 14, m_symbols ? "Letters" : "Cijfers en symbolen");
    symbols->setProperty("control", true);
    connect(symbols, &QPushButton::clicked, this, [this] {
        m_symbols = !m_symbols;
        m_shift = false;
        buildKeys();
    });
    connect(key(bottom, ",", 9), &QPushButton::clicked, this, [this] { sendKey(",", false); });
    connect(key(bottom, QString(), 60, "Spatiebalk"), &QPushButton::clicked, this, [this] { sendKey("space", true); });
    connect(key(bottom, ".", 9), &QPushButton::clicked, this, [this] { sendKey(".", false); });
    special(bottom, "←", 10, "Left", "Pijl-links");
    special(bottom, "→", 10, "Right", "Pijl-rechts");
    m_rows->addLayout(bottom, 1);
    applyLook();
}

void OnScreenKeyboard::applyLook()
{
    m_dark = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
    const auto t = ArentoTheme::tokens(m_dark);
    m_close->setIcon(WinIcons::fluentGlyph("close", 14, t.textPrimary));
    const QString accent = t.accent.name(), onAccent = t.accent.lightness() > 150 ? "#000000" : "#ffffff";
    setStyleSheet(QString(
        "QPushButton { background: %1; color: %2; border: none; border-radius: 4px; font-size: 16px; padding: 0; }"
        "QPushButton[control=\"true\"] { background: %3; font-size: 14px; }"
        "QPushButton:hover { background: %4; } QPushButton:pressed, QPushButton:checked { background: %5; color: %6; }"
        "QPushButton#accentKey { background: %5; color: %6; } QPushButton#oskClose { background: transparent; } QPushButton#oskClose:hover { background: %4; }")
        .arg(m_dark ? "#3b3b3b" : "#ffffff", t.textPrimary.name(), m_dark ? "#2d2d2d" : "#eaeaea", m_dark ? "#4a4a4a" : "#dcdcdc", accent, onAccent));
    update();
}

void OnScreenKeyboard::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(m_dark ? QColor("#454545") : QColor("#c8c8c8"), 1));
    p.setBrush(m_dark ? QColor("#202020") : QColor("#f3f3f3"));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
}

void OnScreenKeyboard::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    const QString layout = SysBackends::activeKeyboardLayout();
    if (layout != m_layout || m_symbols) {
        m_layout = layout;
        m_symbols = false;
        buildKeys();
    } else {
        applyLook();
    }
}

void OnScreenKeyboard::toggleOpen(const QSize &desktopSize)
{
    if (isVisible()) {
        hide();
    } else {
        move((desktopSize.width() - width()) / 2, desktopSize.height() - height() - 62);
        show();
        raise();
    }
}

void OnScreenKeyboard::sendKey(const QString &text, bool isSpecial)
{
    if (m_target) {
        if (!m_target->isVisible() || !m_target->isEnabled())
            return;
        int key = Qt::Key_unknown;
        QString chars = text;
        if (isSpecial) {
            if (text == QLatin1String("BackSpace")) {
                key = Qt::Key_Backspace;
                chars.clear();
            } else if (text == QLatin1String("Return")) {
                key = Qt::Key_Return;
                chars = QStringLiteral("\r");
            } else if (text == QLatin1String("Tab")) {
                key = Qt::Key_Tab;
                chars = QStringLiteral("\t");
            } else if (text == QLatin1String("space")) {
                key = Qt::Key_Space;
                chars = QStringLiteral(" ");
            } else if (text == QLatin1String("Left")) {
                key = Qt::Key_Left;
                chars.clear();
            } else if (text == QLatin1String("Right")) {
                key = Qt::Key_Right;
                chars.clear();
            } else {
                return;
            }
        } else if (text.size() == 1) {
            // Qt key codes of printable ASCII are the upper-case characters
            key = text.at(0).toUpper().unicode();
        }
        QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, chars);
        QCoreApplication::sendEvent(m_target, &press);
        if (m_target) {
            QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, chars);
            QCoreApplication::sendEvent(m_target, &release);
        }
        return;
    }
    if (isSpecial)
        QProcess::startDetached("xdotool", {"key", "--clearmodifiers", "--", text});
    else
        QProcess::startDetached("xdotool", {"type", "--clearmodifiers", "--", text});
}

void OnScreenKeyboard::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton)
        m_dragOffset = e->globalPosition().toPoint() - frameGeometry().topLeft();
}

void OnScreenKeyboard::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton)
        move(e->globalPosition().toPoint() - m_dragOffset);
}

// ============================================================================
// 3. LiveCaptionsBar (PipeWire monitor + local whisper.cpp / Vosk)
// ============================================================================
LiveCaptionsBar::LiveCaptionsBar(QWidget *parent)
    : QWidget(parent)
    , m_pulse(new QTimer(this))
{
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setFixedSize(660, 76);
    setStyleSheet("LiveCaptionsBar { background: rgba(18, 20, 26, 235); border: 1px solid #334155; border-radius: 12px; }");

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(16, 10, 14, 10);
    auto *badge = new QLabel("CC", this);
    badge->setFixedSize(32, 24);
    badge->setAlignment(Qt::AlignCenter);
    badge->setStyleSheet("background:#0067c0; color:white; font-weight:bold; font-size:12px; border-radius:5px;");

    m_text = new QLabel(tr("Liveondertiteling gereed — detecteert lokale spraakengine (whisper.cpp / Vosk)..."), this);
    m_text->setStyleSheet("color: #f8fafc; font-size: 13px;");
    m_text->setWordWrap(true);
    m_text->setAccessibleName("Live ondertiteling tekst");

    auto *closeBtn = new QPushButton("\u00D7", this);
    closeBtn->setFixedSize(26, 26);
    closeBtn->setAccessibleName("Live ondertiteling sluiten");
    closeBtn->setStyleSheet("QPushButton { background:transparent; color:#cbd5e1; border:none; font-size:16px; } QPushButton:hover { color:white; }");
    connect(closeBtn, &QPushButton::clicked, this, [this] {
        stopCaptureLoop();
        hide();
    });

    hl->addWidget(badge);
    hl->addSpacing(10);
    hl->addWidget(m_text, 1);
    hl->addWidget(closeBtn);

    m_pulse->setInterval(4500);
    connect(m_pulse, &QTimer::timeout, this, &LiveCaptionsBar::captureAndTranscribeChunk);
}

LiveCaptionsBar::~LiveCaptionsBar()
{
    stopCaptureLoop();
}

QString LiveCaptionsBar::cleanTranscriptLine(const QString &raw)
{
    QString s = raw;
    // Strip whisper.cpp timestamps: [00:00:00.000 --> 00:00:04.000]
    s.remove(QRegularExpression("\\[\\d{2}:\\d{2}:\\d{2}\\.\\d{3}\\s*-->\\s*\\d{2}:\\d{2}:\\d{2}\\.\\d{3}\\]"));
    s.remove(QRegularExpression("\\[BLANK_AUDIO\\]", QRegularExpression::CaseInsensitiveOption));
    s.remove(QRegularExpression("\\([^\\)]{1,24}\\)"));
    return s.simplified();
}

void LiveCaptionsBar::startCaptureLoop()
{
    const Assist::SpeechEngine found = Assist::speechEngine();
    m_engine = found.ready() ? found.program : QString();
    m_modelPath = found.model;
    if (m_engine.isEmpty()) {
        m_text->setText(found.program.isEmpty()
            ? tr("Voor liveondertitels is 'whisper-cli' of 'vosk-transcriber' nodig. Er is nog geen van beide geïnstalleerd.")
            : tr("Download eerst een taalmodel bij Instellingen, Toegankelijkheid."));
        return;
    }
    m_text->setText(tr("Luistert live naar PipeWire-systeemaudio (%1)...").arg(QFileInfo(m_engine).fileName()));
    m_pulse->start();
    captureAndTranscribeChunk();
}

void LiveCaptionsBar::stopCaptureLoop()
{
    if (m_pulse) m_pulse->stop();
    m_busy = false;
}

void LiveCaptionsBar::captureAndTranscribeChunk()
{
    if (m_busy || !isVisible() || m_engine.isEmpty()) return;
    auto tmpDir = std::make_shared<QTemporaryDir>();
    if (!tmpDir->isValid()) return;
    m_busy = true;
    const QString wav = tmpDir->filePath("caption-chunk.wav");
    QPointer<LiveCaptionsBar> self(this);

    // Capture 4s of PipeWire/PulseAudio monitor source (16kHz mono PCM); pass wav via $1 (no shell interpolation)
    const QString recScript = QStringLiteral(
        "MON=$(pactl get-default-sink 2>/dev/null).monitor; "
        "if [ \"$2\" = 1 ] && command -v ffmpeg >/dev/null 2>&1; then "
        "  ffmpeg -y -f pulse -i \"$MON\" -f pulse -i default -filter_complex amix=inputs=2:duration=first -t 4 -ar 16000 -ac 1 -- \"$1\" >/dev/null 2>&1; "
        "elif command -v ffmpeg >/dev/null 2>&1; then "
        "  ffmpeg -y -f pulse -i \"$MON\" -t 4 -ar 16000 -ac 1 -- \"$1\" >/dev/null 2>&1; "
        "elif command -v arecord >/dev/null 2>&1; then "
        "  arecord -d 4 -r 16000 -c 1 -f S16_LE -q -- \"$1\"; "
        "fi");

    AsyncProc::run("sh", {"-c", recScript, "arento-captions", wav, QSettings("Arento", "ArentoOS").value("a11y/captionMic", 0).toInt() == 1 ? "1" : "0"}, this, [self, tmpDir, wav](int code, const QString &, const QString &) {
        if (!self || !self->isVisible()) return;
        if (code != 0 || !QFile::exists(wav)) {
            self->m_busy = false;
            return;
        }
        const QStringList args = Assist::transcribeArgs({self->m_engine, self->m_modelPath}, wav, QString());
        AsyncProc::run(self->m_engine, args, self, [self, tmpDir](int, const QString &out, const QString &) {
            if (!self) return;
            self->m_busy = false;
            const QString clean = cleanTranscriptLine(out);
            if (!clean.isEmpty())
                self->m_text->setText(clean);
        });
    });
}

void LiveCaptionsBar::toggleOpen(const QSize &desktopSize)
{
    if (isVisible()) {
        stopCaptureLoop();
        hide();
    } else {
        const QSettings cfg("Arento", "ArentoOS");
        const int px = cfg.value("a11y/captionSize", 16).toInt();
        const QString style = cfg.value("a11y/captionStyle").toString();
        setFixedSize(qMin(desktopSize.width() - 40, 560 + px * 12), 44 + px * 3);
        setStyleSheet(QString("LiveCaptionsBar { background: %1; border: 1px solid #334155; border-radius: 12px; }")
                          .arg(style == QLatin1String("Zwart op wit") ? "#ffffff" : "rgba(18, 20, 26, 235)"));
        m_text->setStyleSheet(Assist::captionStyleSheet(style, px));
        const bool bottom = cfg.value("a11y/captionBottom", 0).toInt() == 1;
        move((desktopSize.width() - width()) / 2, bottom ? desktopSize.height() - height() - 70 : 18);
        show();
        raise();
        startCaptureLoop();
    }
}

// ============================================================================
// 4. EmojiPickerDialog v2 (Win + . — Zoekbalk, Emoji, Kaomoji & Symbolen)
// ============================================================================
struct PickerEntry { const char *glyph; const char *keywords; };

static const PickerEntry kEmojis[] = {
    {"😀", "smile blij lach happy"}, {"😂", "lach tranen lol funny"}, {"😍", "liefde hartjes love"},
    {"😎", "cool zonnebril"}, {"🤔", "denk think hmm"}, {"🥳", "feest party"},
    {"😭", "huilen sad cry"}, {"😡", "boos angry"}, {"🤯", "mindblown wow"},
    {"👍", "duim ok goed like"}, {"👎", "duim omlaag"}, {"👏", "applaus klappen"},
    {"🙏", "bedankt please thanks"}, {"💪", "sterk spierballen strong"}, {"🤝", "handdruk deal"},
    {"❤️", "hart liefde love red"}, {"💙", "blauw hart arento"}, {"🔥", "vuur fire lit hot"},
    {"✨", "sterren sparkle nieuw"}, {"🎉", "feest confetti party"}, {"🚀", "raket snel launch rocket"},
    {"✅", "vinkje klaar check ok"}, {"❌", "kruis fout cancel"}, {"⚠️", "waarschuwing alert"},
    {"💻", "laptop pc computer"}, {"🖥️", "desktop monitor scherm"}, {"📱", "telefoon mobiel phone"},
    {"📁", "map folder verkenner"}, {"🔒", "slot veilig lock security"}, {"🔑", "sleutel key"},
    {"🎮", "game gaming controller"}, {"🎵", "muziek music audio"}, {"📷", "camera foto photo"},
    {"☀️", "zon weer sun"}, {"🌙", "maan nacht donker moon"}, {"⚡", "bliksem snel stroom"},
    {"🌍", "wereld aarde taal globe"}, {"🇧🇪", "belgie vlag be"}, {"🇳🇱", "nederland vlag nl"},
    {"☕", "koffie coffee"}, {"🍕", "pizza eten food"}, {"🏆", "trofee winnen win"}
};

static const PickerEntry kKaomojis[] = {
    {"(•‿•)", "blij smile happy"}, {"(✿◠‿◠)", "lief cute happy"}, {"¯\\_(ツ)_/¯", "shrug weet niet"},
    {"(╯°□°)╯︵ ┻━┻", "tafel boos flip table"}, {"┬─┬ノ( º _ ºノ)", "tafel terug calm"},
    {"(☞ﾟヮﾟ)☞", "wijs cool hey"}, {"༼ つ ◕_◕ ༽つ", "knuffel hug give"}, {"(ಥ﹏ಥ)", "huilen sad cry"},
    {"(¬‿¬)", "slim smirk"}, {"(ง'̀-'́)ง", "vecht fight ready"}, {"♥‿♥", "liefde love"},
    {"(づ｡◕‿‿◕｡)づ", "knuffel hug"}, {"(•_•) ( •_•)>⌐■-■ (⌐■_■)", "cool sunglasses"},
    {"(☉_☉)", "verrast shock"}, {"(^_^)/", "zwaai hallo hi"}, {"(T_T)", "verdrietig sad"}
};

static const PickerEntry kSymbols[] = {
    {"€", "euro geld currency"}, {"£", "pond pound currency"}, {"$", "dollar geld currency"},
    {"¥", "yen currency"}, {"©", "copyright"}, {"®", "registered"},
    {"™", "trademark merk"}, {"°", "graden degree temp"}, {"±", "plus min math"},
    {"×", "maal keer multiply"}, {"÷", "delen divide"}, {"≠", "niet gelijk"},
    {"≤", "kleiner gelijk"}, {"≥", "groter gelijk"}, {"∞", "oneindig infinity"},
    {"√", "wortel sqrt"}, {"π", "pi wiskunde"}, {"∑", "som sum"},
    {"→", "pijl rechts arrow"}, {"←", "pijl links arrow"}, {"↑", "pijl omhoog arrow"},
    {"↓", "pijl omlaag arrow"}, {"↔", "pijl beide"}, {"•", "punt bullet"},
    {"…", "puntjes ellipsis"}, {"—", "streep dash"}, {"§", "paragraaf"},
    {"★", "ster star"}, {"✓", "vinkje check"}, {"♪", "muziek note"}
};

EmojiPickerDialog::EmojiPickerDialog(bool dark, QWidget *parent)
    : QDialog(parent), m_dark(dark)
{
    setWindowTitle("Emoji en meer");
    setFixedSize(410, 420);
    setStyleSheet(dark
        ? "QDialog { background:#20232a; color:#f4f4f5; }"
          "QLineEdit { background:#2b2f38; color:#f4f4f5; border:1px solid #3f4656; border-radius:8px; padding:7px 12px; font-size:13px; }"
          "QTabWidget::pane { border:1px solid #3f4656; border-radius:8px; background:#252830; }"
          "QTabBar::tab { background:#2b2f38; color:#cbd5e1; padding:7px 14px; border-radius:6px; margin-right:4px; }"
          "QTabBar::tab:selected { background:#0067c0; color:white; font-weight:bold; }"
        : "QDialog { background:#f3f6fb; color:#18181b; }"
          "QLineEdit { background:#ffffff; color:#18181b; border:1px solid #cbd5e1; border-radius:8px; padding:7px 12px; font-size:13px; }"
          "QTabWidget::pane { border:1px solid #dcdfe6; border-radius:8px; background:#ffffff; }"
          "QTabBar::tab { background:#e2e8f0; color:#334155; padding:7px 14px; border-radius:6px; margin-right:4px; }"
          "QTabBar::tab:selected { background:#0067c0; color:white; font-weight:bold; }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Zoeken naar emoji of symbool");
    vl->addWidget(m_search);

    auto *tabs = new QTabWidget(this);
    auto makeScrollHost = [&](QWidget *&hostOut) {
        auto *sa = new QScrollArea(tabs);
        sa->setWidgetResizable(true);
        sa->setFrameShape(QFrame::NoFrame);
        hostOut = new QWidget(sa);
        sa->setWidget(hostOut);
        return sa;
    };

    tabs->addTab(makeScrollHost(m_emojiHost),   "Emoji");
    tabs->addTab(makeScrollHost(m_kaomojiHost), "¯\\_(ツ)_/¯ Kaomoji");
    tabs->addTab(makeScrollHost(m_symbolHost),  "€£© Symbolen");
    vl->addWidget(tabs, 1);

    auto refreshAll = [this](const QString &q) {
        populateGrid(m_emojiHost, q, 0);
        populateGrid(m_kaomojiHost, q, 1);
        populateGrid(m_symbolHost, q, 2);
    };
    connect(m_search, &QLineEdit::textChanged, this, refreshAll);
    refreshAll("");
    m_search->setFocus();
}

void EmojiPickerDialog::populateGrid(QWidget *container, const QString &filter, int mode)
{
    if (container->layout()) {
        QLayoutItem *it;
        while ((it = container->layout()->takeAt(0))) {
            delete it->widget();
            delete it;
        }
        delete container->layout();
    }
    auto *grid = new QGridLayout(container);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(6);

    const QString q = filter.trimmed().toLower();
    const int cols = (mode == 1) ? 2 : 6;
    const PickerEntry *list = (mode == 0) ? kEmojis : (mode == 1 ? kKaomojis : kSymbols);
    const int count = (mode == 0) ? int(std::size(kEmojis))
                    : (mode == 1 ? int(std::size(kKaomojis)) : int(std::size(kSymbols)));

    const QString btnStyle = m_dark
        ? "QPushButton { background:#2f333e; color:#f8fafc; border:1px solid #3f4656; border-radius:8px; font-size:%1px; padding:6px; }"
          "QPushButton:hover { background:#0067c0; border-color:#38bdf8; }"
        : "QPushButton { background:#f8fafc; color:#18181b; border:1px solid #e2e8f0; border-radius:8px; font-size:%1px; padding:6px; }"
          "QPushButton:hover { background:#e5f1fb; border-color:#0067c0; }";

    int idx = 0;
    for (int i = 0; i < count; ++i) {
        const QString glyph = QString::fromUtf8(list[i].glyph);
        const QString kw = QString::fromUtf8(list[i].keywords);
        if (!q.isEmpty() && !kw.contains(q) && !glyph.contains(q))
            continue;
        auto *b = new QPushButton(glyph, container);
        b->setStyleSheet(btnStyle.arg(mode == 1 ? 12 : (mode == 0 ? 20 : 16)));
        b->setMinimumHeight(mode == 1 ? 38 : 44);
        b->setToolTip(kw);
        connect(b, &QPushButton::clicked, this, [this, glyph] {
            m_selected = glyph;
            QApplication::clipboard()->setText(glyph);
            accept();
        });
        grid->addWidget(b, idx / cols, idx % cols);
        ++idx;
    }
    grid->setRowStretch(idx / cols + 1, 1);
}

// ============================================================================
// 5. System Accessibility & i18n Helpers
// ============================================================================
namespace Accessibility {

// Name of the first connected output in the text of `xrandr --query`
static QString primaryOutputName(const QString &xrandrOutput)
{
    for (const QString &ln : xrandrOutput.split('\n')) {
        if (ln.contains(" connected"))
            return ln.split(' ').first();
    }
    return {};
}

void applyColorFilter(const QString &mode)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("accessibility/colorFilter", mode);
    if (mode != QLatin1String("Uit"))
        cfg.setValue("accessibility/lastColorFilter", mode);
    // Color-blindness / visual comfort gamma profiles via xrandr
    QString gamma = "1.0:1.0:1.0";
    if (mode == "Deuteranopie")     gamma = "1.05:0.82:1.0";
    else if (mode == "Protanopie")  gamma = "0.80:1.02:1.0";
    else if (mode == "Tritanopie")  gamma = "1.0:0.96:0.78";
    else if (mode == "Grijswaarden") gamma = "0.92:0.92:0.92";

    // Asynchronous: the output name comes from xrandr, the filter follows when it has answered
    const int request = ++AsyncProc::screenGammaRequest();
    AsyncProc::run("xrandr", {"--query"}, qApp, [gamma, request](int, const QString &xrandrOut, const QString &) {
        if (request != AsyncProc::screenGammaRequest())
            return;
        const QString out = primaryOutputName(xrandrOut);
        if (!out.isEmpty())
            QProcess::startDetached("xrandr", {"--output", out, "--gamma", gamma});
    }, 3000);
}

QString currentColorFilter()
{
    const QString mode = QSettings("Arento", "ArentoOS").value("accessibility/colorFilter").toString();
    return mode.isEmpty() ? QStringLiteral("Uit") : mode;
}

bool colorFilterEnabled()
{
    return currentColorFilter() != QLatin1String("Uit");
}

void setColorFilterEnabled(bool on)
{
    applyColorFilter(on ? QSettings("Arento", "ArentoOS")
                              .value("accessibility/lastColorFilter", "Grijswaarden").toString()
                        : QStringLiteral("Uit"));
}

bool screenReaderEnabled()
{
    // Only "on" when a screen reader can really run
    return QSettings("Arento", "ArentoOS").value("accessibility/screenReader", false).toBool()
           && !QStandardPaths::findExecutable("orca").isEmpty();
}

// Mono audio and output choice share one routing step. It runs under a lock (also across the shell
// and a separate Settings process) and reads the wanted state when it runs, so an older request
// can never undo a newer one.
static void applyAudioRouting(bool mono, const QString &sink)
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/arento-audio";
    QDir().mkpath(dir);
    auto put = [&dir](const char *name, const QString &value) {
        // Atomic replace: a running worker never sees a half-written choice
        QSaveFile f(dir + '/' + name);
        if (f.open(QIODevice::WriteOnly)) {
            f.write(value.toUtf8() + '\n');
            f.commit();
        }
    };
    // An output choice leaves the wanted mono state alone (it may be newer than what the caller read)
    if (sink.isEmpty() || !QFile::exists(dir + "/mono"))
        put("mono", mono ? QStringLiteral("1") : QStringLiteral("0"));
    if (!sink.isEmpty())
        put("sink", sink);
    static const char *script =
        "d=$1; for i in $(seq 1 30); do pactl get-default-sink >/dev/null 2>&1 && break; sleep 1; done; "
        // Renaming takes the choice over atomically: one written afterwards stays for its own worker
        "mono=$(cat \"$d/mono\"); s=; mv -f \"$d/sink\" \"$d/sink.use\" 2>/dev/null && s=$(cat \"$d/sink.use\"); rm -f \"$d/sink.use\"; "
        "old=$(pactl list short modules | sed -n '/sink_name=arento_mono/ s/.*master=\\([^ \\t]*\\).*/\\1/p' | head -n 1); "
        "[ -n \"$s\" ] || s=$(pactl get-default-sink); [ \"$s\" = arento_mono ] && s=$old; "
        "for id in $(pactl list short modules | awk '/sink_name=arento_mono/ {print $1}'); do pactl unload-module \"$id\"; done; "
        "[ -n \"$s\" ] || exit 0; "
        "[ \"$mono\" = 1 ] && pactl load-module module-remap-sink sink_name=arento_mono master=\"$s\" channels=1 channel_map=mono "
        "sink_properties=device.description=Arento-Mono-audio && exec pactl set-default-sink arento_mono; "
        "pactl set-default-sink \"$s\"";
    QProcess::startDetached("flock", {dir + "/lock", "/bin/sh", "-c", QString::fromLatin1(script), "sh", dir});
}

void setMonoAudio(bool on)
{
    QSettings("Arento", "ArentoOS").setValue("accessibility/monoAudio", on);
    applyAudioRouting(on, QString());
}

void selectOutputSink(const QString &sink)
{
    // Choosing the remap sink itself keeps the current physical output underneath
    applyAudioRouting(monoAudioEnabled(), sink);
}

bool monoAudioEnabled()
{
    return QSettings("Arento", "ArentoOS").value("accessibility/monoAudio", false).toBool();
}

bool screenReaderAvailable()
{
    return !QStandardPaths::findExecutable("orca").isEmpty();
}

void setScreenReader(bool enabled)
{
    // Without Orca "on" cannot succeed: change nothing (toolkit-accessibility also serves other AT tools)
    if (enabled && !screenReaderAvailable())
        return;
    QSettings("Arento", "ArentoOS").setValue("accessibility/screenReader", enabled);
    QProcess::startDetached("gsettings", {"set", "org.gnome.desktop.interface", "toolkit-accessibility", enabled ? "true" : "false"});
    if (enabled)
        QProcess::startDetached("orca", {"--replace"});
    else
        QProcess::startDetached("pkill", {"-x", "orca"});
}

void applyHighContrast(const QString &themeName)
{
    QSettings("Arento", "ArentoOS").setValue("accessibility/highContrast", themeName);
    if (themeName == "Geen" || themeName.isEmpty()) {
        const bool dark = QSettings("Arento", "ArentoOS").value("theme/dark", false).toBool();
        ArentoTheme::applyAppTheme(qApp, dark);
        return;
    }
    if (themeName == "Nachthemel") {
        qApp->setStyleSheet("QWidget { background-color: #000000; color: #ffffff; } QPushButton { border: 2px solid #d6b4fc; color: #ffffff; background: #111111; }");
    } else if (themeName == "Water") {
        qApp->setStyleSheet("QWidget { background-color: #161b22; color: #ffffff; } QPushButton { border: 2px solid #8ee3f0; color: #ffffff; background: #1f2937; }");
    } else if (themeName == "Woestijn") {
        qApp->setStyleSheet("QWidget { background-color: #fffaf0; color: #2b2118; } QPushButton { border: 2px solid #903909; color: #2b2118; background: #fef3c7; }");
    } else if (themeName == "Schemering") {
        qApp->setStyleSheet("QWidget { background-color: #2d3236; color: #ffffff; } QPushButton { border: 2px solid #a1bfde; color: #ffffff; background: #374151; }");
    }
}

void setSystemLanguage(const QString &langLabel)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("locale/language", langLabel);
    QString code = "nl_BE.UTF-8";
    QString qmLocale = "nl";
    QString regionLang = "nl_NL";
    if (langLabel.contains("België") || langLabel.contains("Belgium")) { code = "nl_BE.UTF-8"; qmLocale = "nl"; regionLang = "nl_NL"; }
    else if (langLabel.contains("Nederland")) { code = "nl_NL.UTF-8"; qmLocale = "nl"; regionLang = "nl_NL"; }
    else if (langLabel.contains("English"))   { code = "en_US.UTF-8"; qmLocale = "en"; regionLang = "en_US"; }
    else if (langLabel.contains("Français"))  { code = "fr_BE.UTF-8"; qmLocale = "fr"; regionLang = "fr_FR"; }
    else if (langLabel.contains("Deutsch"))   { code = "de_DE.UTF-8"; qmLocale = "de"; regionLang = "de_DE"; }
    else if (langLabel.contains("Español"))   { code = "es_ES.UTF-8"; qmLocale = "es"; regionLang = "es_ES"; }
    cfg.setValue("i18n/locale", qmLocale);
    cfg.setValue("region/language", regionLang);

    const QString cfgDir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(cfgDir);
    QFile f(cfgDir + "/locale.env");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        f.write(QString("export LANG=%1\nexport LC_ALL=%1\n").arg(code).toUtf8());
        f.close();
    }
}

QString currentSystemLanguage()
{
    return QSettings("Arento", "ArentoOS").value("locale/language", "Nederlands (België)").toString();
}

QStringList translationSearchDirs(const QString &appDir)
{
    // The build tree and the binary's own prefix come first, so a catalogue left behind in
    // /usr/share by an older install cannot shadow the one installed with this binary.
    QStringList dirs{appDir + "/translations",
                     QDir::cleanPath(appDir + "/../share/arento/translations")};
#ifdef ARENTO_INSTALL_PREFIX
    dirs << QDir::cleanPath(QStringLiteral(ARENTO_INSTALL_PREFIX) + "/share/arento/translations");
#endif
    dirs << "/usr/local/share/arento/translations" << "/usr/share/arento/translations";
    dirs.removeDuplicates();
    return dirs;
}

} // namespace Accessibility

// ============================================================================
// Sticky keys (Plaktoetsen) via the XKB extension. Kept at the very end of the
// file so the X11 macros (None, Bool, Status, Success...) cannot clash with Qt.
// ============================================================================
#include <X11/XKBlib.h>
#include <X11/keysym.h>

namespace Accessibility {

bool stickyKeysEnabled()
{
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return QSettings("Arento", "ArentoOS").value("accessibility/stickyKeys", false).toBool();
    bool on = false;
    XkbDescPtr desc = XkbGetMap(dpy, 0, XkbUseCoreKbd);
    if (desc) {
        if (XkbGetControls(dpy, XkbAllControlsMask, desc) == Success && desc->ctrls)
            on = (desc->ctrls->enabled_ctrls & XkbStickyKeysMask) != 0;
        XkbFreeKeyboard(desc, 0, True);
    }
    XCloseDisplay(dpy);
    return on;
}

KeyState keyState()
{
    static Display *dpy = XOpenDisplay(nullptr); // kept: this is asked many times a second
    KeyState s;
    if (!dpy)
        return s;
    char keys[32] = {0};
    XQueryKeymap(dpy, keys);
    const int left = XKeysymToKeycode(dpy, XK_Control_L), right = XKeysymToKeycode(dpy, XK_Control_R);
    for (int code = 0; code < 256; ++code) {
        if (!(keys[code / 8] & (1 << (code % 8))))
            continue;
        if (code != 0 && (code == left || code == right))
            s.control = true;
        else
            s.other = true;
    }
    return s;
}

void setStickyKeys(bool on)
{
    QSettings("Arento", "ArentoOS").setValue("accessibility/stickyKeys", on);
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return;
    XkbChangeEnabledControls(dpy, XkbUseCoreKbd, XkbStickyKeysMask, on ? XkbStickyKeysMask : 0);
    XFlush(dpy);
    XCloseDisplay(dpy);
}

void applyKeyControls()
{
    const QSettings cfg("Arento", "ArentoOS");
    const int slow = qBound(0, cfg.value("accessibility/slowKeysMs", 0).toInt(), 5000);
    const int bounce = qBound(0, cfg.value("accessibility/bounceKeysMs", 0).toInt(), 5000);
    Display *dpy = XOpenDisplay(nullptr);
    if (!dpy)
        return;
    if (XkbDescPtr desc = XkbGetMap(dpy, 0, XkbUseCoreKbd)) {
        if (XkbGetControls(dpy, XkbAllControlsMask, desc) == Success && desc->ctrls) {
            const auto set = [desc](unsigned int mask, bool on) {
                if (on)
                    desc->ctrls->enabled_ctrls |= mask;
                else
                    desc->ctrls->enabled_ctrls &= ~mask;
            };
            set(XkbStickyKeysMask, cfg.value("accessibility/stickyKeys", false).toBool());
            set(XkbSlowKeysMask, slow > 0);
            set(XkbBounceKeysMask, bounce > 0);
            set(XkbMouseKeysMask | XkbMouseKeysAccelMask, cfg.value("accessibility/mouseKeys", false).toBool());
            unsigned long changed = XkbControlsEnabledMask;
            if (slow > 0) {
                desc->ctrls->slow_keys_delay = static_cast<unsigned short>(slow);
                changed |= XkbSlowKeysMask;
            }
            if (bounce > 0) {
                desc->ctrls->debounce_delay = static_cast<unsigned short>(bounce);
                changed |= XkbBounceKeysMask;
            }
            XkbSetControls(dpy, changed, desc);
        }
        XkbFreeKeyboard(desc, 0, True);
    }
    XSync(dpy, False);
    XCloseDisplay(dpy);
}

} // namespace Accessibility
