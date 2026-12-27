#include "appconnect.h"
#include "assist.h"
#include "asyncproc.h"
#include "gamingpro.h"
#include "proapps2.h"
#include "proapps3.h"
#include "settingsui.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QRubberBand>
#include <QSaveFile>
#include <QSettings>
#include <QSlider>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QVBoxLayout>
#include <QXmlStreamReader>
#include <cmath>
#include <memory>

namespace AppConnect {

// ---------------------------------------------------------------------------
// Foto's
// ---------------------------------------------------------------------------
namespace {
class RegionLabel : public QLabel
{
public:
    explicit RegionLabel(QWidget *parent) : QLabel(parent), m_band(QRubberBand::Rectangle, this) { setCursor(Qt::CrossCursor); }
    QRect region() const { return m_region; }

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        m_start = e->position().toPoint();
        m_region = QRect();
        m_band.setGeometry(QRect(m_start, QSize()));
        m_band.show();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        m_region = QRect(m_start, e->position().toPoint()).normalized().intersected(rect());
        m_band.setGeometry(m_region);
    }

private:
    QRubberBand m_band;
    QPoint m_start;
    QRect m_region;
};
} // namespace

QRect pickRegion(const QImage &image, const QString &title, const QString &hint, QWidget *parent)
{
    if (image.isNull())
        return {};
    QDialog dlg(parent);
    dlg.setWindowTitle(title);
    auto *vl = new QVBoxLayout(&dlg);
    vl->addWidget(new QLabel(hint, &dlg));
    const QImage shown = image.width() > 900 || image.height() > 560 ? image.scaled(900, 560, Qt::KeepAspectRatio, Qt::SmoothTransformation) : image;
    auto *picture = new RegionLabel(&dlg);
    picture->setPixmap(QPixmap::fromImage(shown));
    picture->setFixedSize(shown.size());
    vl->addWidget(picture);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    vl->addWidget(buttons);
    if (dlg.exec() != QDialog::Accepted || picture->region().isEmpty())
        return {};
    const double scale = double(image.width()) / shown.width();
    const QRect r = picture->region();
    return QRect(qRound(r.x() * scale), qRound(r.y() * scale), qRound(r.width() * scale), qRound(r.height() * scale)).intersected(image.rect());
}

QImage composeBackdrop(const QImage &original, const QImage &cutOut, Backdrop backdrop)
{
    if (cutOut.isNull() || backdrop == Backdrop::Transparent)
        return cutOut;
    QImage out(cutOut.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::white);
    QPainter p(&out);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (backdrop == Backdrop::Blurred) {
        // Shrinking and enlarging is a cheap, smooth blur
        const QSize small(qMax(1, original.width() / 24), qMax(1, original.height() / 24));
        const QImage soft = original.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                                .scaled(small * 4, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        p.drawImage(out.rect(), soft);
    }
    p.drawImage(0, 0, cutOut);
    return out;
}

void replaceBackground(const QImage &original, Backdrop backdrop, QWidget *context, const std::function<void(const QImage &, const QString &)> &done)
{
    if (QStandardPaths::findExecutable("rembg").isEmpty()) {
        done({}, "Hiervoor is rembg nodig. Installeer het in Terminal met: pipx install \"rembg[cpu,cli]\"");
        return;
    }
    auto dir = std::make_shared<QTemporaryDir>();
    if (!dir->isValid() || !original.save(dir->filePath("in.png"))) {
        done({}, "De foto kan niet worden klaargezet.");
        return;
    }
    QStringList cmd = ProApps2::buildRembgCommand(dir->filePath("in.png"), dir->filePath("uit.png"));
    const QString program = cmd.takeFirst();
    // The first time it downloads its model, so there is a long deadline
    AsyncProc::run(program, cmd, context, [dir, original, backdrop, done](int code, const QString &, const QString &) {
        const QImage cut(dir->filePath("uit.png"));
        if (code != 0 || cut.isNull())
            done({}, "De achtergrond kon niet worden verwijderd.");
        else
            done(composeBackdrop(original, cut, backdrop), QString());
    }, 600000);
}

QStringList rawPhotoFilters()
{
    return {"*.cr2", "*.cr3", "*.nef", "*.arw", "*.dng", "*.orf", "*.rw2", "*.raf", "*.pef", "*.srw"};
}

bool isRawPhoto(const QString &path)
{
    return rawPhotoFilters().contains("*." + QFileInfo(path).suffix().toLower());
}

void decodeRawPhoto(const QString &path, QWidget *context, const std::function<void(const QImage &)> &done)
{
    // The decoder writes next to the file it reads: give it a link in a folder of our own
    auto dir = std::make_shared<QTemporaryDir>();
    const QString link = dir->filePath("foto." + QFileInfo(path).suffix());
    if (QStandardPaths::findExecutable("dcraw_emu").isEmpty() || !dir->isValid() || !QFile::link(QFileInfo(path).absoluteFilePath(), link)) {
        done({});
        return;
    }
    AsyncProc::run("dcraw_emu", {"-w", link}, context, [dir, link, done](int, const QString &, const QString &) { done(QImage(link + ".ppm")); }, 60000);
}

// ---------------------------------------------------------------------------
// Knipprogramma
// ---------------------------------------------------------------------------
QList<QRect> sensitiveRects(const QString &tsv)
{
    struct Word {
        int start, length;
        QRect rect;
    };
    static const QList<QRegularExpression> patterns{
        QRegularExpression(QStringLiteral("[\\w.+-]+@[\\w-]+(?:\\.[\\w-]+)+")),
        QRegularExpression(QStringLiteral("\\b[A-Z]{2}\\d{2}(?: ?[A-Z0-9]{4}){2,7}(?: ?[A-Z0-9]{1,3})?\\b")), // IBAN
        QRegularExpression(QStringLiteral("\\b\\d{4}(?:[ -]?\\d{4}){3}\\b")),                                  // card number
        QRegularExpression(QStringLiteral("(?:\\+|\\b0)\\d(?:[ ./-]?\\d){7,12}\\b")),                          // phone number
    };
    QList<QRect> out;
    QString text, key;
    QList<Word> words;
    const auto finishLine = [&] {
        for (const QRegularExpression &re : patterns) {
            for (auto it = re.globalMatch(text); it.hasNext();) {
                const auto m = it.next();
                for (const Word &w : std::as_const(words)) {
                    if (w.start < m.capturedEnd() && w.start + w.length > m.capturedStart() && !out.contains(w.rect))
                        out << w.rect;
                }
            }
        }
        text.clear();
        words.clear();
    };
    // level page block paragraph line word left top width height confidence text
    for (const QString &row : tsv.split('\n')) {
        const QStringList f = row.split('\t');
        if (f.size() < 12 || f.at(0) != QLatin1String("5") || f.at(11).trimmed().isEmpty())
            continue;
        const QString line = f.mid(1, 4).join('.');
        if (line != key) {
            finishLine();
            key = line;
        }
        if (!text.isEmpty())
            text += ' ';
        const QString word = f.at(11).trimmed();
        words << Word{int(text.size()), int(word.size()), QRect(f.at(6).toInt(), f.at(7).toInt(), f.at(8).toInt(), f.at(9).toInt()).adjusted(-3, -3, 3, 3)};
        text += word;
    }
    finishLine();
    return out;
}

static void trimMedia(const QString &path, bool sound, QWidget *parent, const std::function<void(const QString &)> &report)
{
    const QPointer<QWidget> window(parent);
    AsyncProc::run("ffprobe", {"-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", "file:" + path}, parent, [window, path, sound, report](int code, const QString &out, const QString &) {
        const double length = out.trimmed().toDouble();
        if (code != 0 || length <= 0 || !window) {
            report("De opname kan niet worden gelezen (ffmpeg nodig).");
            return;
        }
        QDialog dlg(window);
        dlg.setWindowTitle("Opname inkorten");
        auto *form = new QFormLayout(&dlg);
        auto *from = new QDoubleSpinBox(&dlg), *to = new QDoubleSpinBox(&dlg);
        for (QDoubleSpinBox *s : {from, to}) {
            s->setRange(0, length);
            s->setDecimals(1);
            s->setSuffix(" s");
        }
        to->setValue(length);
        form->addRow(new QLabel(QFileInfo(path).fileName(), &dlg));
        form->addRow("Begin", from);
        form->addRow("Einde", to);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dlg);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        const auto check = [=] { buttons->button(QDialogButtonBox::Save)->setEnabled(to->value() - from->value() >= 0.1); };
        QObject::connect(from, &QDoubleSpinBox::valueChanged, &dlg, check);
        QObject::connect(to, &QDoubleSpinBox::valueChanged, &dlg, check);
        form->addRow(buttons);
        if (dlg.exec() != QDialog::Accepted || !window)
            return;
        // The original stays
        const QFileInfo fi(path);
        const QString stem = fi.absolutePath() + '/' + fi.completeBaseName() + "-ingekort";
        const QString ending = sound ? '.' + fi.suffix() : QString(".mp4");
        QString target = stem + ending;
        for (int n = 2; QFileInfo::exists(target); ++n)
            target = stem + QString("-%1").arg(n) + ending;
        QStringList cmd = sound ? ProApps3::buildAudioExportCommand("file:" + path, "file:" + target, fi.suffix(), from->value(), to->value(), false)
                                : ProApps2::buildVideoTrimCommand("file:" + path, "file:" + target, from->value(), to->value());
        const QString program = cmd.takeFirst();
        report("Opname wordt ingekort...");
        AsyncProc::run(program, QStringList{"-nostdin"} + cmd, window, [report, target](int result, const QString &, const QString &) {
            report(result == 0 ? "Ingekorte opname opgeslagen: " + target : QString("Inkorten is niet gelukt."));
        }, 300000);
    }, 15000);
}

void trimVideo(const QString &path, QWidget *parent, const std::function<void(const QString &)> &report)
{
    trimMedia(path, false, parent, report);
}

void trimRecording(const QString &path, QWidget *parent, const std::function<void(const QString &)> &report)
{
    trimMedia(path, true, parent, report);
}

// ---------------------------------------------------------------------------
// Geluidsrecorder
// ---------------------------------------------------------------------------
void exportRecording(const QString &path, const QString &format, QWidget *context, const std::function<void(const QString &)> &report)
{
    const QFileInfo fi(path);
    const QString target = fi.absolutePath() + '/' + fi.completeBaseName() + '.' + format;
    if (QFileInfo::exists(target)) {
        report(QFileInfo(target).fileName() + " bestaat al.");
        return;
    }
    QStringList cmd = ProApps3::buildAudioExportCommand(path, target, format, 0, 0, false);
    const QString program = cmd.takeFirst();
    report("Omzetten naar " + format.toUpper() + "...");
    AsyncProc::run(program, QStringList{"-nostdin"} + cmd, context, [report, target](int code, const QString &, const QString &) {
        if (code != 0)
            QFile::remove(target);
        report(code == 0 ? "Opgeslagen: " + QFileInfo(target).fileName() : QString("Omzetten is niet gelukt (ffmpeg nodig)."));
    }, 600000);
}

void transcribeRecording(const QString &path, QWidget *context, const std::function<void(const QString &)> &report)
{
    const auto engine = Assist::speechEngine();
    if (!engine.ready()) {
        report("Spraakherkenning is nog niet klaar. Kijk bij Instellingen, Toegankelijkheid.");
        return;
    }
    auto dir = std::make_shared<QTemporaryDir>();
    const QString wav = dir->filePath("spraak.wav");
    const QPointer<QWidget> window(context);
    report("Opname uitschrijven... Dit kan even duren.");
    AsyncProc::run("ffmpeg", {"-nostdin", "-v", "error", "-i", "file:" + path, "-ar", "16000", "-ac", "1", wav}, context, [=](int code, const QString &, const QString &) {
        if (code != 0 || !window) {
            report("De opname kan niet worden gelezen (ffmpeg nodig).");
            return;
        }
        const QString language = QSettings("Arento", "ArentoOS").value("a11y/speechLanguage", QLocale().name().left(2)).toString();
        AsyncProc::run(engine.program, Assist::transcribeArgs(engine, wav, language), window, [dir, window, report, path](int result, const QString &text, const QString &) {
            if (result != 0 || text.trimmed().isEmpty()) {
                report("Er is geen spraak herkend.");
                return;
            }
            report("Klaar met uitschrijven.");
            auto *dlg = new QDialog(window);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            dlg->setWindowTitle("Tekst van " + QFileInfo(path).fileName());
            dlg->resize(520, 380);
            auto *vl = new QVBoxLayout(dlg);
            auto *edit = new QPlainTextEdit(text.trimmed(), dlg);
            vl->addWidget(edit);
            auto *copy = new QPushButton("Alles kopiëren", dlg);
            QObject::connect(copy, &QPushButton::clicked, dlg, [edit] { QApplication::clipboard()->setText(edit->toPlainText()); });
            vl->addWidget(copy, 0, Qt::AlignRight);
            dlg->ensurePolished(); // the title bar and round corners come before the window
            dlg->show();
        }, 1800000);
    }, 120000);
}

// ---------------------------------------------------------------------------
// Klok
// ---------------------------------------------------------------------------
void compareTimes(const QList<QPair<QString, QByteArray>> &cities, QWidget *parent)
{
    auto *dlg = new QDialog(parent);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("Tijden vergelijken");
    dlg->setMinimumWidth(420);
    auto *vl = new QVBoxLayout(dlg);
    auto *slider = new QSlider(Qt::Horizontal, dlg);
    slider->setRange(0, 95); // steps of a quarter
    slider->setPageStep(4);
    slider->setAccessibleName("Lokale tijd");
    auto *form = new QFormLayout;
    QList<QPair<QLabel *, QByteArray>> labels;
    for (const auto &city : cities) {
        auto *time = new QLabel(dlg);
        time->setAlignment(Qt::AlignRight);
        form->addRow(city.first, time);
        labels.append({time, city.second});
    }
    const auto show = [labels](int quarter) {
        const QDateTime local(QDate::currentDate(), QTime(quarter / 4, quarter % 4 * 15));
        for (const auto &l : labels) {
            const QDateTime there = l.second.isEmpty() ? local : local.toTimeZone(QTimeZone(l.second));
            const qint64 days = local.date().daysTo(there.date());
            l.first->setText(there.toString("HH:mm") + (days > 0 ? "  morgen" : days < 0 ? "  gisteren" : ""));
        }
    };
    QObject::connect(slider, &QSlider::valueChanged, dlg, show);
    vl->addWidget(new QLabel("Schuif naar een lokaal tijdstip:", dlg));
    vl->addWidget(slider);
    vl->addLayout(form);
    const QTime now = QTime::currentTime();
    slider->setValue(now.hour() * 4 + now.minute() / 15);
    show(slider->value());
    dlg->ensurePolished(); // the title bar and round corners come before the window
    dlg->show();
}

// ---------------------------------------------------------------------------
// Weer
// ---------------------------------------------------------------------------
QString uvText(int index)
{
    const char *word = index >= 11 ? "extreem" : index >= 8 ? "zeer hoog" : index >= 6 ? "hoog" : index >= 3 ? "matig" : "laag";
    return QString("Uv-index: %1 (%2)").arg(qMax(0, index)).arg(QLatin1String(word));
}

QString airQualityText(const QByteArray &json)
{
    const QJsonObject now = QJsonDocument::fromJson(json).object().value("current").toObject();
    if (!now.value("european_aqi").isDouble())
        return {};
    const int aqi = qRound(now.value("european_aqi").toDouble());
    const char *word = aqi > 100 ? "extreem slecht" : aqi > 80 ? "zeer slecht" : aqi > 60 ? "slecht" : aqi > 40 ? "matig" : aqi > 20 ? "redelijk" : "goed";
    QStringList pollen;
    const QList<QPair<QString, QString>> kinds{{"grass_pollen", "gras"}, {"birch_pollen", "berk"}, {"alder_pollen", "els"}, {"mugwort_pollen", "bijvoet"}};
    for (const auto &k : kinds) {
        const double grains = now.value(k.first).toDouble();
        if (grains >= 10)
            pollen << QString("%1 (%2)").arg(k.second, grains >= 50 ? "veel" : "matig");
    }
    return QString("Luchtkwaliteit: %1 (%2)").arg(aqi).arg(QLatin1String(word)) + (pollen.isEmpty() ? QString() : "  •  Pollen: " + pollen.join(", "));
}

// ---------------------------------------------------------------------------
// Contacten
// ---------------------------------------------------------------------------
QList<Card> parseVCards(const QString &text)
{
    QString flat = text;
    flat.replace("\r\n", "\n").replace('\r', '\n');
    flat.replace(QRegularExpression(QStringLiteral("\n[ \t]")), QString()); // folded lines
    const auto plain = [](QString v) { return v.replace("\\n", " ").replace("\\,", ",").replace("\\;", ";").replace("\\\\", "\\").trimmed(); };
    QList<Card> out;
    Card c;
    for (const QString &line : flat.split('\n')) {
        const int colon = int(line.indexOf(':'));
        if (colon < 0)
            continue;
        // "item1.EMAIL;TYPE=home:jan@voorbeeld.be"
        const QString key = line.left(colon).section(';', 0, 0).section('.', -1).toUpper(), value = line.mid(colon + 1);
        if (key == QLatin1String("BEGIN"))
            c = Card();
        else if (key == QLatin1String("FN"))
            c.name = plain(value);
        else if (key == QLatin1String("EMAIL") && c.email.isEmpty())
            c.email = plain(value);
        else if (key == QLatin1String("TEL") && c.phone.isEmpty())
            c.phone = plain(value).remove("tel:");
        else if (key == QLatin1String("END") && !c.name.isEmpty())
            out << c;
    }
    return out;
}

QString cardDavText(const QByteArray &xml)
{
    QString out;
    QXmlStreamReader r(xml);
    while (!r.atEnd()) {
        if (r.readNext() == QXmlStreamReader::StartElement && r.name() == QLatin1String("address-data"))
            out += r.readElementText(QXmlStreamReader::SkipChildElements) + '\n';
    }
    return out;
}

// ---------------------------------------------------------------------------
// Terminal en Store
// ---------------------------------------------------------------------------
QString urlAt(const QString &text, int position)
{
    static const QRegularExpression re(QStringLiteral("https?://[^\\s<>\"'\\)]+"));
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const auto m = it.next();
        QString url = m.captured(0);
        while (!url.isEmpty() && QStringLiteral(".,;:!?").contains(url.back()))
            url.chop(1); // the end of the sentence, not of the address
        if (position >= m.capturedStart() && position < m.capturedStart() + url.size())
            return url;
    }
    return {};
}

QString strongestContent(const QByteArray &json)
{
    // {"content_rating_details": {"en_US": {"categories": [{"id": "drugs", "level": "none"}, ...]}}}
    static const QStringList levels{"none", "mild", "moderate", "intense"};
    const QJsonObject details = QJsonDocument::fromJson(json).object().value("content_rating_details").toObject();
    int strongest = -1;
    for (const auto &language : details) {
        for (const auto &c : language.toObject().value("categories").toArray()) {
            const QString id = c.toObject().value("id").toString();
            if (id != QLatin1String("social") && id != QLatin1String("money")) // no ages: chat and payments
                strongest = qMax(strongest, int(levels.indexOf(c.toObject().value("level").toString())));
        }
    }
    return strongest < 0 ? QString() : levels.at(strongest);
}

// ---------------------------------------------------------------------------
// Vensters
// ---------------------------------------------------------------------------
QString windowThemeName(bool dark)
{
    const QString base = dark ? "Arento-Dark" : "Arento-Light";
    const QSettings cfg("Arento", "ArentoOS");
    const QColor accent(cfg.value("ui/accent", "#0067c0").toString());
    const QDir from("/usr/share/themes/" + base + "/openbox-3");
    if (!cfg.value("ui/accentBorders", false).toBool() || !accent.isValid() || !from.exists("themerc"))
        return base;
    // A copy of the theme in the home folder, with another border colour
    const QString name = base + "-Accent";
    const QDir to(QDir::homePath() + "/.themes/" + name + "/openbox-3");
    if (!to.mkpath("."))
        return base;
    for (const QString &file : from.entryList(QDir::Files)) {
        QFile in(from.filePath(file));
        if (!in.open(QIODevice::ReadOnly))
            return base;
        QByteArray data = in.readAll();
        if (file == QLatin1String("themerc")) {
            QString text = QString::fromUtf8(data);
            text.remove(QRegularExpression(QStringLiteral("^window\\.active\\.border\\.color:.*\\n?"), QRegularExpression::MultilineOption));
            data = (text.trimmed() + "\nwindow.active.border.color: " + accent.name() + '\n').toUtf8();
        }
        QSaveFile out(to.filePath(file));
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit())
            return base;
    }
    return name;
}

void applyWindowTheme(bool dark)
{
    const QString rc = QDir::homePath() + "/.config/openbox/rc.xml";
    QFile in(rc);
    if (!in.open(QIODevice::ReadOnly))
        return;
    QString xml = QString::fromUtf8(in.readAll());
    in.close();
    xml.replace(QRegularExpression(QStringLiteral("<theme>\\s*<name>[^<]*</name>")), "<theme>\n    <name>" + windowThemeName(dark) + "</name>");
    QSaveFile out(rc);
    if (out.open(QIODevice::WriteOnly) && out.write(xml.toUtf8()) > 0 && out.commit())
        AsyncProc::run("openbox", {"--reconfigure"}, nullptr, {}, 5000);
}

QWidget *windowBorderCard(QWidget *parent, bool dark)
{
    using namespace SettingsUi;
    auto *box = new QWidget(parent);
    stack(box);
    auto *cb = addCombo(addCard(box, "Accentkleur op vensterranden", "De rand van het actieve venster krijgt je accentkleur. Geldt voor vensters met een gewone titelbalk."),
                        {"Uit", "Aan"}, settings().value("ui/accentBorders", false).toBool() ? 1 : 0, "Accentkleur op vensterranden");
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [dark](int i) {
        settings().setValue("ui/accentBorders", i == 1);
        applyWindowTheme(dark);
    });
    return box;
}

// ---------------------------------------------------------------------------
// Games
// ---------------------------------------------------------------------------
QString frameLogFolder()
{
    return QDir::homePath() + "/.local/share/arento/fps";
}

QWidget *gamingCards(QWidget *parent)
{
    using namespace SettingsUi;
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *result = nullptr;
    auto *log = addCombo(addCard(box, "Beelden per seconde meten", "", &result), {"Uit", "Aan"}, settings().value("gaming/fpsLog", false).toBool() ? 1 : 0, "Beelden per seconde meten");
    QObject::connect(log, &QComboBox::currentIndexChanged, box, [](int i) { settings().setValue("gaming/fpsLog", i == 1); });
    result->setText("Voor Windows-spellen. Na het spelen staan het gemiddelde en de laagste 1 procent hier.");
    QStringList files = QDir(frameLogFolder()).entryList({"*.csv"}, QDir::Files, QDir::Time);
    files.removeIf([](const QString &f) { return f.contains(QLatin1String("summary")); });
    QFile f(files.isEmpty() ? QString() : frameLogFolder() + '/' + files.first());
    if (!files.isEmpty() && f.size() < 64 * 1024 * 1024 && f.open(QIODevice::ReadOnly)) {
        const FrameLog last = parseMangoHudLog(QString::fromUtf8(f.readAll()));
        if (last.average > 0)
            result->setText(QString("Laatste meting (%1): gemiddeld %2, laagste 1 procent %3 beelden per seconde")
                                .arg(files.first().section('_', 0, 0)).arg(last.average, 0, 'f', 0).arg(last.low, 0, 'f', 0));
    }

    const bool tool = !QStandardPaths::findExecutable("evdev-joystick").isEmpty();
    const QList<int> zones{0, 5, 10, 15, 20, 30};
    auto *zone = addCombo(addCard(box, "Dode zone van de controller", tool ? "Hoe ver je een stick moet bewegen voor er iets gebeurt. 'Standaard' geldt nadat je de controller opnieuw aansluit."
                                                                             : "Kalibreren is op deze pc nog niet geïnstalleerd"),
                          {"Standaard", "5 %", "10 %", "15 %", "20 %", "30 %"}, qMax(0, int(zones.indexOf(settings().value("gaming/deadZone", 0).toInt()))), "Dode zone van de controller");
    zone->setEnabled(tool);
    QObject::connect(zone, &QComboBox::currentIndexChanged, box, [zones](int i) {
        settings().setValue("gaming/deadZone", zones.value(i));
        applyDeadZone(zones.value(i));
    });
    addCard(box, "Volledig scherm, zoals een spelcomputer", QStandardPaths::findExecutable("gamescope").isEmpty()
                ? "Installeer gamescope en Steam. Kies daarna 'Arento Gaming' op het aanmeldscherm."
                : "Meld je af en kies 'Arento Gaming' op het aanmeldscherm. Steam opent dan op het hele scherm.");
    return box;
}

FrameLog parseMangoHudLog(const QString &csv)
{
    // Lines with the system first, then a header with "fps,frametime,..." and the measurements
    FrameLog out;
    int column = -1;
    QList<double> times;
    for (const QString &line : csv.split('\n')) {
        const QStringList f = line.trimmed().split(',');
        if (column < 0) {
            column = int(f.indexOf(QStringLiteral("frametime")));
            continue;
        }
        bool ok = false;
        const double ms = f.value(column).toDouble(&ok);
        if (ok && ms > 0 && std::isfinite(ms))
            times << ms;
    }
    if (times.isEmpty())
        return out;
    double sum = 0;
    for (double ms : std::as_const(times))
        sum += ms;
    out.average = 1000.0 * double(times.size()) / sum;
    out.low = GamingPro::computeOnePercentLowFps(times);
    return out;
}

QString steamCover(const QString &steamAppsDir, const QString &appId)
{
    static const QRegularExpression digits(QStringLiteral("^\\d+$"));
    if (!digits.match(appId).hasMatch())
        return {};
    const QString cache = QDir::cleanPath(steamAppsDir + "/../appcache/librarycache") + '/';
    for (const QString &name : {appId + "_library_600x900.jpg", appId + "/library_600x900.jpg", appId + "/library_capsule.jpg"}) {
        if (QFile::exists(cache + name))
            return cache + name;
    }
    return {};
}

void applyDeadZone(int percent)
{
    if (percent <= 0 || QStandardPaths::findExecutable("evdev-joystick").isEmpty())
        return;
    const QDir input("/sys/class/input");
    for (const QString &js : input.entryList({"js*"}, QDir::Dirs)) {
        for (const QString &event : QDir(input.filePath(js + "/device")).entryList({"event*"}, QDir::Dirs)) {
            // Only the sticks (axes 0, 1, 3 and 4); the range differs for each controller
            const QString script = QStringLiteral(
                "for a in 0 1 3 4; do r=$(evdev-joystick --s \"$1\" 2>/dev/null | grep -A1 \"Absolute axis 0x0$a\" | grep -oE '(min|max): -?[0-9]+' | grep -oE -- '-?[0-9]+'); "
                "set -- \"$1\" \"$2\" $r; [ $# -ge 4 ] && evdev-joystick --e \"$1\" --d $((($4 - $3) * $2 / 200)) --a $a >/dev/null 2>&1; set -- \"$1\" \"$2\"; done");
            AsyncProc::run("sh", {"-c", script, "sh", "/dev/input/" + event, QString::number(qBound(1, percent, 50))}, nullptr, {}, 10000);
        }
    }
}

} // namespace AppConnect
