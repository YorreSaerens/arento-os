#include "aiassistant.h"
#include "uitranslate.h"
#include <QRegularExpression>
#include "asyncproc.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTextBrowser>
#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QClipboard>
#include <QGuiApplication>
#include "aienterprise.h"

ArentoAiApp::ArentoAiApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento AI");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:16px;'>Arento AI</b>  <span style='font-size:11px; color:#71717a;'>100% Lokaal • Privacy-first</span>", this));
    hdr->addStretch();
    m_modelCombo = new QComboBox(this);
    m_modelCombo->addItems({"llama3.2", "mistral", "qwen2.5:3b", "gemma2:2b"});
    m_modelCombo->setEditable(true);
    m_modelCombo->setFixedWidth(140);
    m_modelCombo->setAccessibleName("Lokaal LLM-model");
    hdr->addWidget(m_modelCombo);
    vl->addLayout(hdr);

    // Quick local action chips
    auto *chips = new QHBoxLayout();
    struct Chip { const char *label; const char *prompt; };
    static const Chip kChips[] = {
        {"Donkere modus", "zet donkere modus aan"},
        {"Logboeken", "open logboeken"},
        {"Apparaatbeheer", "open apparaatbeheer"},
        {"Taakbeheer", "open taakbeheer"},
    };
    for (const auto &c : kChips) {
        auto *b = new QPushButton(QString::fromUtf8(c.label), this);
        b->setAccessibleName(QString::fromUtf8(c.label));
        connect(b, &QPushButton::clicked, this, [this, p = QString::fromUtf8(c.prompt)] {
            m_input->setText(p);
            sendPrompt();
        });
        chips->addWidget(b);
    }
    chips->addStretch();
    vl->addLayout(chips);

    // Something with the text that was copied
    auto *actions = new QHBoxLayout();
    actions->addWidget(new QLabel("Gekopieerde tekst:", this));
    for (const auto &action : QList<QPair<QString, QString>>{{"summarize", "Samenvatten"}, {"translate", "Vertalen"}, {"rewrite", "Herschrijven"}}) {
        auto *b = new QPushButton(action.second, this);
        connect(b, &QPushButton::clicked, this, [this, action] {
            const QString text = QGuiApplication::clipboard()->text().trimmed().left(20000);
            if (text.isEmpty()) {
                m_status->setText("Kopieer eerst een stuk tekst.");
                return;
            }
            appendBubble("Jij", action.second + ": " + text.left(300) + (text.size() > 300 ? "..." : ""), true);
            ask(AiEnterprise::buildContextActionPrompt(action.first, text));
        });
        actions->addWidget(b);
    }
    actions->addStretch();
    auto *fresh = new QPushButton("Nieuw gesprek", this);
    connect(fresh, &QPushButton::clicked, this, [this] {
        m_history = {};
        m_chat->clear();
    });
    actions->addWidget(fresh);
    vl->addLayout(actions);

    m_chat = new QTextBrowser(this);
    m_chat->setOpenExternalLinks(false);
    m_chat->setAccessibleName("Gespreksgeschiedenis Arento AI");
    vl->addWidget(m_chat, 1);

    auto *inRow = new QHBoxLayout();
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText("Stel een vraag of geef een commando (bijv. 'zet donkere modus aan')...");
    m_input->setAccessibleName("Vraag of commando invoeren");
    auto *sendBtn = new QPushButton("Versturen", this);
    sendBtn->setAccessibleName("Bericht versturen");
    inRow->addWidget(m_input, 1);
    inRow->addWidget(sendBtn);
    m_stop = new QPushButton("Stoppen", this);
    m_stop->setEnabled(false);
    connect(m_stop, &QPushButton::clicked, this, [this] {
        if (m_request) {
            m_request->setProperty("stopped", true);
            m_request->kill();
        }
    });
    inRow->addWidget(m_stop);
    vl->addLayout(inRow);

    m_status = new QLabel("Klaar — lokale systeemacties werken altijd; installeer Ollama voor volledig lokaal taalmodel.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(sendBtn, &QPushButton::clicked, this, &ArentoAiApp::sendPrompt);
    connect(m_input, &QLineEdit::returnPressed, this, &ArentoAiApp::sendPrompt);

    setDarkTheme(false);
    loadModels();
    appendBubble("Arento AI", UiTranslate::text("Hallo! Ik draai 100% lokaal op jouw pc zonder telemetrie. Vraag mij om een systeemactie (zoals donkere modus, logboeken, apparaatbeheer of vergrendelen) of stel een vraag via Ollama."), false);
}

void ArentoAiApp::setDarkTheme(bool dark)
{
    if (m_dark != dark && m_chat && !m_chat->document()->isEmpty()) {
        // The bubbles carry their own colours: the same pairs as in appendBubble()
        static const char *const pairs[][2] = {{"#dbeafe", "#005a9e"}, {"#ececf0", "#2f2f38"}, {"#0f172a", "#ffffff"}, {"#1a1a1a", "#f3f3f3"}};
        QString html = m_chat->toHtml();
        for (const auto &pair : pairs)
            html.replace(QLatin1String(pair[dark ? 0 : 1]), QLatin1String(pair[dark ? 1 : 0]), Qt::CaseInsensitive);
        m_chat->setHtml(html);
        m_chat->moveCursor(QTextCursor::End);
    }
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "ArentoAiApp { background: #1c1c20; color: #f3f3f3; }"
            "QTextBrowser, QLineEdit, QComboBox { background: #26262c; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 8px; padding: 6px; }"
            "QPushButton { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    } else {
        setStyleSheet(
            "ArentoAiApp { background: #f3f3f6; color: #1a1a1a; }"
            "QTextBrowser, QLineEdit, QComboBox { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 6px; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    }
}

QString ArentoAiApp::matchLocalAction(const QString &prompt)
{
    const QString p = prompt.trimmed().toLower();
    // A question that merely mentions "firewall" or "licht" is for the model, not a command:
    // only a short phrase or one that starts with a command verb runs an action
    static const QRegularExpression verbRe(
        "^(open|start|toon|zet|schakel|activeer|maak|ga|vergrendel|launch|show|turn|switch|enable|disable|lock)\\b");
    const bool command = p.split(' ', Qt::SkipEmptyParts).size() <= 4 || verbRe.match(p).hasMatch();
    if (!command) return QString();
    // "Is het thema licht?" is a question for the model, not a command
    static const QRegularExpression questionRe("^(is|staat|werkt|wat|waarom|hoe|welke|wanneer|heb|zijn|what|why|how|does|are)\\b");
    if (p.endsWith(QLatin1Char('?')) || questionRe.match(p).hasMatch()) return QString();

    // A negated request ("zet donkere modus niet uit", "vergrendel niet") must not run any action
    // Whole words only: "niet-werkende apparaten" describes something and is not a negation
    static const QRegularExpression notRe("(?<![\\w-])(niet|nooit|geen|not|never|don't)(?![\\w-])");
    if (notRe.match(p).hasMatch()) return QString();

    static const QRegularExpression offRe("\\b(uit|uitzetten|uitschakelen|off|disable)\\b");
    const bool off = offRe.match(p).hasMatch();
    static const QRegularExpression darkRe("donker|dark mode|nachtmodus");
    static const QRegularExpression lightRe("\\blicht(e)? (modus|thema)|thema (op )?licht|light mode|dagmodus");
    if (darkRe.match(p).hasMatch()) return off ? "dark_off" : "dark_on";
    if (lightRe.match(p).hasMatch()) return off ? "dark_on" : "dark_off";
    if (p.contains("vergrendel") || p.contains("lock screen")) return "lock";
    if (p.contains("logboek") || p.contains("event viewer")) return "eventviewer";
    if (p.contains("apparaatbeheer") || p.contains("device manager")) return "devicemanager";
    if (p.contains("taakbeheer") || p.contains("task manager")) return "taskmgr";
    if (p.contains("beveiliging") || p.contains("security") || p.contains("firewall")) return "security";
    if (p.contains("driver") || p.contains("stuurprogramma")) return "drivers";
    if (p.contains("knipprogramma") || p.contains("screenshot") || p.contains("schermfoto")) return "snip";
    if (p.contains("kleurkiezer") || p.contains("color picker")) return "colorpicker";
    return QString();
}

void ArentoAiApp::appendBubble(const QString &who, const QString &text, bool isUser)
{
    const QString bg = isUser ? (m_dark ? "#005a9e" : "#dbeafe") : (m_dark ? "#2f2f38" : "#ececf0");
    const QString fg = isUser ? (m_dark ? "#ffffff" : "#0f172a") : (m_dark ? "#f3f3f3" : "#1a1a1a");
    m_chat->append(QString(
        "<div style='background:%1; color:%2; padding:8px 10px; border-radius:8px; margin:4px 0;'>"
        "<b>%3:</b> %4</div>")
        .arg(bg, fg, who.toHtmlEscaped(), isUser ? text.toHtmlEscaped().replace('\n', "<br>") : AiEnterprise::renderAiMarkdownToHtml(text)));
}

void ArentoAiApp::sendPrompt()
{
    const QString prompt = m_input->text().trimmed();
    if (prompt.isEmpty()) return;
    m_input->clear();
    appendBubble("Jij", prompt, true);

    // 1. Instant local system action execution (works 100% offline)
    const QString act = matchLocalAction(prompt);
    if (!act.isEmpty()) {
        emit systemActionRequested(act);
        appendBubble("Arento AI", QString("Systeemactie '%1' is direct lokaal uitgevoerd.").arg(act), false);
        m_status->setText("Lokale systeemactie uitgevoerd.");
        return;
    }

    ask(prompt);
}

void ArentoAiApp::loadModels()
{
    AsyncProc::run("curl", {"-sS", "--max-time", "5", "http://127.0.0.1:11434/api/tags"}, this, [this](int code, const QString &out, const QString &) {
        QStringList names;
        for (const auto &m : QJsonDocument::fromJson(out.toUtf8()).object().value("models").toArray())
            names << m.toObject().value("name").toString();
        if (code != 0 || names.isEmpty())
            return;
        m_modelCombo->clear(); // only what is really there
        m_modelCombo->addItems(names);
    });
}

void ArentoAiApp::ask(const QString &prompt)
{
    if (m_request) {
        m_status->setText("Wacht op het vorige antwoord, of stop het.");
        return;
    }
    // Query local Ollama server asynchronously, with the conversation so far
    m_status->setText("Bezig met nadenken...");
    QJsonArray messages = m_history;
    messages.append(QJsonObject{{"role", "user"}, {"content", prompt}});
    const QJsonObject body{{"model", m_modelCombo->currentText().trimmed()}, {"messages", messages}, {"stream", false}};
    const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);

    // Send prompt JSON via stdin (--data-binary @-) so private prompts never appear in /proc/<pid>/cmdline
    auto *proc = new QProcess(this);
    m_request = proc;
    m_stop->setEnabled(true);
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart) return;
        proc->deleteLater();
        m_request = nullptr;
        m_stop->setEnabled(false);
        m_status->setText("curl niet gevonden (kan Ollama niet bereiken).");
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc, messages](int code, QProcess::ExitStatus st) {
        const QJsonObject obj = QJsonDocument::fromJson(proc->readAllStandardOutput()).object();
        const bool stopped = proc->property("stopped").toBool();
        proc->deleteLater();
        m_request = nullptr;
        m_stop->setEnabled(false);
        if (stopped) {
            m_status->setText("Gestopt.");
            return;
        }
        if (st != QProcess::NormalExit || code != 0) {
            appendBubble("Arento AI",
                "Ollama draait momenteel niet op 127.0.0.1:11434. Installeer Ollama (https://ollama.com) en start 'ollama serve' voor volledige lokale AI-antwoorden, of gebruik directe systeemcommando's.",
                false);
            m_status->setText("Ollama niet bereikbaar (alleen lokale acties actief).");
            return;
        }
        const QString answer = obj.value("message").toObject().value("content").toString().trimmed();
        if (answer.isEmpty()) {
            appendBubble("Arento AI", "Geen antwoord: " + obj.value("error").toString("onbekende fout"), false);
            m_status->setText("Het model gaf geen antwoord.");
            return;
        }
        m_history = messages;
        m_history.append(QJsonObject{{"role", "assistant"}, {"content", answer}});
        while (m_history.size() > 20) // a small model has a short memory
            m_history.removeFirst();
        appendBubble("Arento AI", answer, false);
        m_status->setText("Antwoord ontvangen van lokaal Ollama-model.");
    });
    proc->start("curl", {"-sS", "--max-time", "600", "-X", "POST",
                         "http://127.0.0.1:11434/api/chat",
                         "-H", "Content-Type: application/json",
                         "--data-binary", "@-"});
    proc->write(payload);
    proc->closeWriteChannel();
}
