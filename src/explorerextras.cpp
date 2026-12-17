#include "explorerextras.h"
#include "asynctask.h"
#include <QCryptographicHash>
#include <QFile>
#include <QTimer>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QDateTime>
#include <QImageReader>
#include <QLocale>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <algorithm>

namespace ExplorerExtras {

RichMetadata probeRichMetadata(const QString &filePath)
{
    RichMetadata m;
    const QFileInfo fi(filePath);
    if (!fi.exists())
        return m;

    const QString ext = fi.suffix().toLower();
    static const QStringList imgExts = {"jpg", "jpeg", "png", "webp", "bmp", "gif", "tiff"};
    static const QStringList audExts = {"mp3", "flac", "ogg", "opus", "wav", "m4a"};
    static const QStringList vidExts = {"mp4", "mkv", "webm", "mov", "avi"};

    if (imgExts.contains(ext)) {
        QImageReader reader(filePath);
        const QSize sz = reader.size();
        if (sz.isValid())
            m.dimensions = QString("%1 × %2 px").arg(sz.width()).arg(sz.height());

        if (!QStandardPaths::findExecutable("exiftool").isEmpty()) {
            QProcess p;
            p.start("exiftool", {"-s3", "-ISO", "-FNumber", "-ExposureTime", "-GPSPosition", filePath});
            if (p.waitForFinished(800)) {
                const QStringList lines = QString::fromUtf8(p.readAllStandardOutput()).split('\n');
                QStringList parts;
                if (lines.size() >= 1 && !lines[0].trimmed().isEmpty()) parts << ("ISO " + lines[0].trimmed());
                if (lines.size() >= 2 && !lines[1].trimmed().isEmpty()) parts << ("f/" + lines[1].trimmed());
                if (lines.size() >= 3 && !lines[2].trimmed().isEmpty()) parts << (lines[2].trimmed() + "s");
                if (lines.size() >= 4 && !lines[3].trimmed().isEmpty()) parts << ("GPS: " + lines[3].trimmed());
                m.exifSummary = parts.join(" • ");
            }
        }
    } else if ((audExts.contains(ext) || vidExts.contains(ext)) &&
               !QStandardPaths::findExecutable("ffprobe").isEmpty()) {
        QProcess p;
        p.start("ffprobe", {"-v", "error", "-show_entries",
                            "stream=codec_name,r_frame_rate,bit_rate:format_tags=artist,album",
                            "-of", "default=noprint_wrappers=1", filePath});
        if (p.waitForFinished(900)) {
            const QString out = QString::fromUtf8(p.readAllStandardOutput());
            QString codec, fps, artist, album, br;
            for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
                if (ln.startsWith("codec_name=") && codec.isEmpty()) codec = ln.mid(11).trimmed();
                else if (ln.startsWith("r_frame_rate=") && fps.isEmpty()) fps = ln.mid(13).trimmed();
                else if (ln.startsWith("bit_rate=") && br.isEmpty()) br = ln.mid(9).trimmed();
                else if (ln.startsWith("TAG:artist=")) artist = ln.mid(11).trimmed();
                else if (ln.startsWith("TAG:album=")) album = ln.mid(10).trimmed();
            }
            if (audExts.contains(ext)) {
                QStringList ap;
                if (!artist.isEmpty()) ap << artist;
                if (!album.isEmpty()) ap << album;
                if (!br.isEmpty()) ap << QString("%1 kbps").arg(br.toInt() / 1000);
                m.audioSummary = ap.join(" • ");
            } else {
                QStringList vp;
                if (!codec.isEmpty()) vp << codec.toUpper();
                if (!fps.isEmpty() && fps != "0/0") vp << (fps + " fps");
                m.videoSummary = vp.join(" • ");
            }
        }
    }

    // Samba share status
    m.shareStatus = QStringLiteral("Privé");
    if (fi.isDir() && !QStandardPaths::findExecutable("net").isEmpty()) {
        QProcess p;
        p.start("net", {"usershare", "info"});
        if (p.waitForFinished(500) && QString::fromUtf8(p.readAllStandardOutput()).contains(fi.absoluteFilePath()))
            m.shareStatus = QStringLiteral("Gedeeld via netwerk (SMB)");
    }
    return m;
}

void FileTagStore::addTag(const QString &filePath, const QString &tag)
{
    if (filePath.isEmpty() || tag.trimmed().isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QVariantMap m = s.value("explorer/filetagsMap").toMap();
    QStringList cur = m.value(filePath).toStringList();
    if (!cur.contains(tag.trimmed())) cur << tag.trimmed();
    m.insert(filePath, cur);
    s.setValue("explorer/filetagsMap", m);
}

void FileTagStore::removeTag(const QString &filePath, const QString &tag)
{
    QSettings s("Arento", "ArentoOS");
    QVariantMap m = s.value("explorer/filetagsMap").toMap();
    QStringList cur = m.value(filePath).toStringList();
    cur.removeAll(tag);
    if (cur.isEmpty()) m.remove(filePath);
    else m.insert(filePath, cur);
    s.setValue("explorer/filetagsMap", m);
}

QStringList FileTagStore::tagsForFile(const QString &filePath)
{
    const QVariantMap m = QSettings("Arento", "ArentoOS").value("explorer/filetagsMap").toMap();
    return m.value(filePath).toStringList();
}

QStringList FileTagStore::filesWithTag(const QString &tag)
{
    QStringList out;
    const QVariantMap m = QSettings("Arento", "ArentoOS").value("explorer/filetagsMap").toMap();
    for (auto it = m.cbegin(); it != m.cend(); ++it) {
        if (it.value().toStringList().contains(tag))
            out << it.key();
    }
    return out;
}

QStringList FileTagStore::presetColorLabels()
{
    return {"Rood", "Oranje", "Geel", "Groen", "Blauw", "Paars", "Werk", "Belangrijk"};
}

QStringList supportedGvfsSchemes()
{
    return {"smb://", "sftp://", "ftp://", "mtp://", "gphoto2://", "davs://", "google-drive://"};
}

bool mountGvfsUri(const QString &uri, const QString &user, const QString &password)
{
    const QString cleanUri = uri.trimmed();
    if (cleanUri.isEmpty()) return false;
    bool allowedScheme = false;
    for (const QString &scheme : supportedGvfsSchemes()) {
        if (cleanUri.startsWith(scheme, Qt::CaseInsensitive)) {
            allowedScheme = true;
            break;
        }
    }
    if (!allowedScheme || cleanUri.contains('\n') || cleanUri.contains('\r') || cleanUri.contains(QChar(0)))
        return false;
    // Persist password in GNOME Keyring / libsecret via secret-tool when provided
    if (!user.isEmpty() && !password.isEmpty() && !QStandardPaths::findExecutable("secret-tool").isEmpty()) {
        // Asynchronous: an unlock prompt of the keyring must not freeze the caller
        auto *sp = new QProcess(QCoreApplication::instance());
        QObject::connect(sp, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), sp, &QObject::deleteLater);
        QObject::connect(sp, &QProcess::errorOccurred, sp, [sp] {
            if (sp->state() == QProcess::NotRunning)
                sp->deleteLater();
        });
        QTimer::singleShot(60000, sp, &QProcess::kill);
        sp->start("secret-tool", {"store", "--label=Arento GVFS " + cleanUri, "--", "uri", cleanUri, "user", user});
        sp->write(password.toUtf8());
        sp->closeWriteChannel();
    }
    if (QStandardPaths::findExecutable("gio").isEmpty())
        return false;
    return QProcess::startDetached("gio", {"mount", "--", cleanUri});
}

QList<GvfsMountInfo> parseGvfsMounts(const QString &gioMountOutput)
{
    QList<GvfsMountInfo> res;
    static const QRegularExpression re("Mount\\(\\d+\\):\\s*(.+)\\s*->\\s*([a-zA-Z0-9+\\-.]+://\\S+)");
    for (const QString &ln : gioMountOutput.split('\n', Qt::SkipEmptyParts)) {
        const auto m = re.match(ln.trimmed());
        if (m.hasMatch()) {
            const QString uri = m.captured(2);
            res.append({m.captured(1).trimmed(), uri, uri.section("://", 0, 0) + "://"});
        }
    }
    return res;
}

QByteArray sha256OfFile(const QString &path, const std::atomic_bool *cancel)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (;;) {
        if (cancel && cancel->load())
            return {};
        const QByteArray chunk = f.read(1024 * 1024);
        if (chunk.isEmpty())
            break;
        hash.addData(chunk);
    }
    if (f.error() != QFileDevice::NoError)
        return {};
    return hash.result().toHex();
}

QList<FolderUsage> scanLargestFolders(const QString &rootDir, int maxFolders, const std::atomic_bool *cancel)
{
    QList<FolderUsage> list;
    QDir root(rootDir);
    if (!root.exists()) return list;

    // Hidden folders (.cache, .local, .var) count; symlinks would count data that lives elsewhere
    const QDir::Filters hiddenNoLinks = QDir::Hidden | QDir::NoSymLinks;
    for (const QFileInfo &sub : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | hiddenNoLinks)) {
        if (cancel && cancel->load())
            break; // constructing the iterator already walks the tree
        qint64 total = 0;
        QDirIterator it(sub.absoluteFilePath(), QDir::Files | hiddenNoLinks, QDirIterator::Subdirectories);
        int cap = 0;
        while (it.hasNext() && cap < 4000 && !(cancel && cancel->load())) {
            it.next();
            total += it.fileInfo().size();
            ++cap;
        }
        list.append({sub.absoluteFilePath(), sub.fileName(), total});
    }
    std::sort(list.begin(), list.end(), [](const FolderUsage &a, const FolderUsage &b) {
        return a.bytes > b.bytes;
    });
    if (list.size() > maxFolders)
        list = list.mid(0, maxFolders);
    return list;
}

bool isContextExtensionEnabled(const QString &extId)
{
    return QSettings("Arento", "ArentoOS").value("explorer/ctxExt/" + extId, true).toBool();
}

void setContextExtensionEnabled(const QString &extId, bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("explorer/ctxExt/" + extId, enabled);
}

QList<QPair<QString, QString>> availableContextExtensions()
{
    return {
        {"terminal", "Openen in Terminal"},
        {"compress", "Comprimeren (7-Zip / TAR / ZIP)"},
        {"clamav",   "Scannen met Arento Beveiliging (ClamAV)"},
        {"smbshare", "Delen in netwerk (Samba)"},
        {"tags",     "Bestandstags & Kleurlabels"}
    };
}

QList<TimelineBucket> groupPhotosByYearMonth(const QFileInfoList &photos)
{
    QMap<QString, QStringList> grouped;
    for (const QFileInfo &fi : photos) {
        const QDate dt = fi.lastModified().date();
        const QString key = dt.toString("yyyy-MM");
        grouped[key] << fi.absoluteFilePath();
    }
    QList<TimelineBucket> out;
    QLocale nl(QLocale::Dutch, QLocale::Netherlands);
    QStringList keys = grouped.keys();
    std::sort(keys.begin(), keys.end(), std::greater<QString>());
    for (const QString &k : keys) {
        const QDate d = QDate::fromString(k + "-01", "yyyy-MM-dd");
        out.append({k, nl.toString(d, "MMMM yyyy"), grouped.value(k)});
    }
    return out;
}

} // namespace ExplorerExtras

namespace {
class TreemapCanvas : public QWidget
{
public:
    explicit TreemapCanvas(const QList<ExplorerExtras::FolderUsage> &usages, QWidget *parent = nullptr)
        : QWidget(parent), m_usages(usages)
    {
        setMinimumSize(560, 320);
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor("#18181b"));
        qint64 total = 0;
        for (const auto &u : m_usages) total += qMax<qint64>(1, u.bytes);
        if (total <= 0 || m_usages.isEmpty()) {
            p.setPen(Qt::white);
            p.drawText(rect(), Qt::AlignCenter, "Geen submappen gevonden");
            return;
        }
        static const QColor kPalette[] = {
            QColor("#0067c0"), QColor("#7c3aed"), QColor("#059669"), QColor("#d97706"),
            QColor("#dc2626"), QColor("#0891b2"), QColor("#db2777"), QColor("#4f46e5")
        };
        QRect avail = rect().adjusted(8, 8, -8, -8);
        for (int i = 0; i < m_usages.size() && avail.width() > 20 && avail.height() > 20; ++i) {
            const qint64 remBytes = [&] {
                qint64 s = 0;
                for (int j = i; j < m_usages.size(); ++j) s += qMax<qint64>(1, m_usages[j].bytes);
                return qMax<qint64>(1, s);
            }();
            const double frac = double(qMax<qint64>(1, m_usages[i].bytes)) / double(remBytes);
            QRect cell;
            if (avail.width() >= avail.height()) {
                const int w = qMax(24, qRound(avail.width() * frac));
                cell = QRect(avail.left(), avail.top(), qMin(w, avail.width()), avail.height());
                avail.setLeft(cell.right() + 3);
            } else {
                const int h = qMax(24, qRound(avail.height() * frac));
                cell = QRect(avail.left(), avail.top(), avail.width(), qMin(h, avail.height()));
                avail.setTop(cell.bottom() + 3);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(kPalette[i % 8]);
            p.drawRoundedRect(cell, 6, 6);
            p.setPen(Qt::white);
            const double mb = m_usages[i].bytes / (1024.0 * 1024.0);
            p.drawText(cell.adjusted(6, 4, -6, -4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       QString("%1\n%2 MB").arg(m_usages[i].name).arg(mb, 0, 'f', 1));
        }
    }
private:
    QList<ExplorerExtras::FolderUsage> m_usages;
};
} // namespace

DiskTreemapDialog::DiskTreemapDialog(const QString &rootDir, bool dark, QWidget *parent)
    : QDialog(parent)
{
    Q_UNUSED(dark);
    setWindowTitle("Schijfruimte-analyser (Grootste mappen) — " + rootDir);
    resize(640, 420);
    m_cancel = std::make_shared<std::atomic_bool>(false);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);
    vl->addWidget(new QLabel(QString("<b>Grootste mappen in %1</b>").arg(rootDir), this));
    auto *busy = new QLabel("Schijfruimte wordt geanalyseerd...", this);
    busy->setAlignment(Qt::AlignCenter);
    busy->setMinimumSize(560, 320);
    vl->addWidget(busy, 1);

    auto *closeBtn = new QPushButton("Sluiten", this);
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    vl->addWidget(closeBtn, 0, Qt::AlignRight);

    AsyncTask::run(this,
        [rootDir, cancel = m_cancel] {
            return ExplorerExtras::scanLargestFolders(rootDir, 12, cancel.get());
        },
        [this, vl, busy](const QList<ExplorerExtras::FolderUsage> &usages) {
            m_usages = usages;
            m_scanning = false;
            delete vl->replaceWidget(busy, new TreemapCanvas(m_usages, this));
            delete busy;
        });
}

DiskTreemapDialog::~DiskTreemapDialog()
{
    m_cancel->store(true);
}
