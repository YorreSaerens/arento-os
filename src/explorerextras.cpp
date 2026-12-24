#include "explorerextras.h"
#include "uitranslate.h"
#include "asyncproc.h"
#include "asynctask.h"
#include "appextras.h"
#include "folderlook.h"
#include <QSaveFile>
#include <QTemporaryDir>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QTimer>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QUrl>
#include <memory>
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

QString knownFolderName(const QString &path)
{
    static const QHash<QString, QString> names = [] {
        const QList<QPair<QStandardPaths::StandardLocation, QString>> known = {
            {QStandardPaths::DesktopLocation, QStringLiteral("Bureaublad")},
            {QStandardPaths::DownloadLocation, QStringLiteral("Downloads")},
            {QStandardPaths::DocumentsLocation, QStringLiteral("Documenten")},
            {QStandardPaths::PicturesLocation, QStringLiteral("Afbeeldingen")},
            {QStandardPaths::MusicLocation, QStringLiteral("Muziek")},
            {QStandardPaths::MoviesLocation, QStringLiteral("Video's")},
            {QStandardPaths::PublicShareLocation, QStringLiteral("Openbaar")},
            {QStandardPaths::TemplatesLocation, QStringLiteral("Sjablonen")}};
        QHash<QString, QString> out;
        const QString home = QDir::cleanPath(QDir::homePath());
        for (const auto &k : known) {
            const QString dir = QDir::cleanPath(QStandardPaths::writableLocation(k.first));
            if (!dir.isEmpty() && dir != home) // a folder that is switched off points at the home folder
                out.insert(dir, k.second);
        }
        return out;
    }();
    return names.value(path);
}

QString parseExifJson(const QByteArray &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json).array().at(0).toObject();
    const auto value = [&o](const char *key) { return o.value(QLatin1String(key)).toVariant().toString().trimmed(); };
    QStringList parts;
    if (!value("ISO").isEmpty()) parts << ("ISO " + value("ISO"));
    if (!value("FNumber").isEmpty()) parts << ("f/" + value("FNumber"));
    if (!value("ExposureTime").isEmpty()) parts << (value("ExposureTime") + "s");
    if (!value("GPSPosition").isEmpty()) parts << ("GPS: " + value("GPSPosition"));
    return parts.join(QString::fromUtf8(" \u2022 "));
}

QStringList ffprobeArguments(const QString &filePath)
{
    return {"-v", "error", "-of", "json", "-show_entries",
            "stream=codec_type,codec_name,r_frame_rate,bit_rate:stream_disposition=attached_pic:stream_tags:"
            "format=duration,bit_rate:format_tags",
            filePath};
}

MediaInfo parseFfprobeJson(const QByteArray &json)
{
    MediaInfo info;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonObject format = root.value("format").toObject();

    // FLAC and OGG write their tags in capitals, and OGG/Opus on the stream instead of the file
    const auto tag = [](const QJsonObject &owner, const QString &name) {
        const QJsonObject tags = owner.value("tags").toObject();
        for (auto it = tags.begin(); it != tags.end(); ++it) {
            if (it.key().compare(name, Qt::CaseInsensitive) == 0)
                return it.value().toString().trimmed();
        }
        return QString();
    };
    info.artist = tag(format, "artist");
    info.album = tag(format, "album");

    QJsonObject video, audio;
    for (const QJsonValue &v : root.value("streams").toArray()) {
        const QJsonObject st = v.toObject();
        const QString type = st.value("codec_type").toString();
        const bool cover = st.value("disposition").toObject().value("attached_pic").toInt() == 1;
        if (type == "video" && !cover && video.isEmpty()) video = st;
        else if (type == "audio" && audio.isEmpty()) audio = st;
    }
    if (info.artist.isEmpty()) info.artist = tag(audio, "artist");
    if (info.album.isEmpty()) info.album = tag(audio, "album");

    const QJsonObject main = video.isEmpty() ? audio : video;
    info.codec = main.value("codec_name").toString();
    const QString fps = video.value("r_frame_rate").toString();
    if (!fps.startsWith("0/") && !fps.isEmpty()) {
        const double den = fps.section('/', 1).toDouble();
        info.fps = den > 0 ? QString::number(fps.section('/', 0, 0).toDouble() / den, 'g', 4) : fps;
    }
    // "N/A" converts to 0; FLAC and OGG only report the bit rate of the whole file
    info.bitRate = main.value("bit_rate").toString().toLongLong();
    if (info.bitRate <= 0) info.bitRate = format.value("bit_rate").toString().toLongLong();
    info.duration = format.value("duration").toString().toDouble();
    return info;
}

bool usershareContains(const QString &usershareInfo, const QString &dirPath)
{
    const QString wanted = QDir::cleanPath(dirPath);
    for (const QString &line : usershareInfo.split('\n', Qt::SkipEmptyParts)) {
        const QString l = line.trimmed();
        if (l.startsWith("path=") && QDir::cleanPath(l.mid(5)) == wanted)
            return true;
    }
    return false;
}

QPair<QString, QStringList> archiveListCommand(const QString &path, bool hasLsar, bool hasUnrar)
{
    const QString lower = path.toLower();
    if (lower.endsWith(".zip"))
        return {"unzip", {"-Z1", path}};
    if (lower.endsWith(".rar")) {
        if (hasLsar) return {"lsar", {path}};
        if (hasUnrar) return {"unrar", {"lb", path}};
    }
    if (lower.endsWith(".7z") || lower.endsWith(".rar"))
        return {"7z", {"l", "-ba", "-slt", path}};
    return {"tar", {"-tf", path}};
}

QStringList parseArchiveListing(const QString &program, const QString &output)
{
    QStringList lines = output.split('\n', Qt::SkipEmptyParts);
    if (program == "lsar" && !lines.isEmpty())
        lines.removeFirst(); // "<archive>: <format>"
    if (program != "7z")
        return lines;
    QStringList names;
    for (const QString &l : lines) {
        if (l.startsWith("Path = "))
            names << l.mid(7);
    }
    return names;
}

QString archiveBaseName(const QString &path)
{
    const QFileInfo fi(path);
    const QString name = fi.fileName();
    if (fi.isDir() || name.startsWith(QLatin1Char('.')))
        return name; // folders and dotfiles (.bashrc, .env.local) keep their whole name
    for (const char *ext : {".tar.gz", ".tar.xz", ".tar.zst", ".tar.bz2"}) {
        if (name.size() > int(qstrlen(ext)) && name.endsWith(QLatin1String(ext), Qt::CaseInsensitive))
            return name.left(name.size() - int(qstrlen(ext)));
    }
    const QString base = fi.completeBaseName();
    return base.isEmpty() ? name : base;
}

QString unusedPath(const QString &dir, const QString &base, const QString &ext)
{
    QString path = QDir(dir).filePath(base + ext);
    // A dangling symlink does not "exist", but its name is taken
    for (int n = 2; QFileInfo::exists(path) || QFileInfo(path).isSymLink(); ++n)
        path = QDir(dir).filePath(QString("%1 (%2)%3").arg(base).arg(n).arg(ext));
    return path;
}

QList<FileVersion> previousVersions(const QString &path, const QString &snapshotRoot)
{
    QList<FileVersion> versions;
    const QFileInfo current(path);
    QDateTime newerModified = current.lastModified();
    qint64 newerSize = current.size();
    const QStringList snapshots = QDir(snapshotRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const QString &snapshot : snapshots) {
        const QFileInfo old(snapshotRoot + '/' + snapshot + "/localhost" + current.absoluteFilePath());
        if (!old.exists() || old.isDir() != current.isDir())
            continue;
        // Whole seconds: a snapshot on another file system can store less precise times
        if (!old.isDir() && old.size() == newerSize
            && old.lastModified().toSecsSinceEpoch() == newerModified.toSecsSinceEpoch())
            continue;
        newerModified = old.lastModified();
        newerSize = old.size();
        versions.append({snapshot, old.absoluteFilePath(), old.lastModified(), old.size()});
    }
    return versions;
}

QString restoreVersionCopy(const FileVersion &version, const QString &originalPath)
{
    const QFileInfo fi(originalPath);
    const bool dotFile = fi.completeBaseName().isEmpty(); // ".bashrc" has no extension
    const QString base = dotFile ? fi.fileName() : fi.completeBaseName();
    const QString ext = dotFile || fi.suffix().isEmpty() ? QString() : QChar('.') + fi.suffix();
    const QString target = unusedPath(fi.absolutePath(), QString("%1 (versie %2)").arg(base, version.snapshot), ext);
    return QFile::copy(version.path, target) ? target : QString();
}

QString escapeNameFilter(const QString &name)
{
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        if (c == '*' || c == '?' || c == '[' || c == ']')
            out += QString("[%1]").arg(c);
        else
            out += c;
    }
    return out;
}

QStringList findFiles(const QString &root, const SearchOptions &o)
{
    QDir::Filters filters = QDir::Files | QDir::NoDotAndDotDot;
    // Folders only take part in a plain name search
    if (!o.content && o.types.isEmpty() && o.minBytes <= 0)
        filters |= QDir::Dirs;
    if (o.hidden)
        filters |= QDir::Hidden;
    QDirIterator it(root, filters, o.subfolders ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
    QStringList out;
    int scanned = 0;
    while (it.hasNext() && scanned < o.maxScanned && out.size() < o.maxResults
           && !(o.cancelled && o.cancelled())) {
        it.next();
        ++scanned;
        const QFileInfo fi = it.fileInfo();
        if (o.minBytes > 0 && fi.size() < o.minBytes) continue;
        if (o.modifiedSince.isValid() && fi.lastModified() < o.modifiedSince) continue;
        if (!o.types.isEmpty()) {
            bool typeOk = false;
            for (const QString &pattern : o.types)
                typeOk = typeOk || fi.fileName().endsWith(pattern.mid(1), Qt::CaseInsensitive);
            if (!typeOk) continue;
        }
        if (o.content) {
            if (fi.size() > 2 * 1024 * 1024) continue;
            QFile f(fi.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly)
                || !QString::fromUtf8(f.read(128 * 1024)).contains(o.text, Qt::CaseInsensitive))
                continue;
        } else if (!o.text.isEmpty() && !fi.fileName().contains(o.text, Qt::CaseInsensitive)) {
            continue;
        }
        out << fi.absoluteFilePath();
    }
    return out;
}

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
    const QString dot = QString::fromUtf8(" \u2022 ");

    if (imgExts.contains(ext)) {
        QImageReader reader(filePath);
        const QSize sz = reader.size();
        if (sz.isValid())
            m.dimensions = QString::fromUtf8("%1 \u00D7 %2 px").arg(sz.width()).arg(sz.height());

        if (!QStandardPaths::findExecutable("exiftool").isEmpty()) {
            QProcess p;
            p.start("exiftool", {"-j", "-ISO", "-FNumber", "-ExposureTime", "-GPSPosition", filePath});
            if (p.waitForFinished(800))
                m.exifSummary = parseExifJson(p.readAllStandardOutput());
        }
    } else if ((audExts.contains(ext) || vidExts.contains(ext)) &&
               !QStandardPaths::findExecutable("ffprobe").isEmpty()) {
        QProcess p;
        p.start("ffprobe", ffprobeArguments(filePath));
        if (p.waitForFinished(900)) {
            const MediaInfo info = parseFfprobeJson(p.readAllStandardOutput());
            QStringList parts;
            if (audExts.contains(ext)) {
                if (!info.artist.isEmpty()) parts << info.artist;
                if (!info.album.isEmpty()) parts << info.album;
                if (info.bitRate >= 1000) parts << QString("%1 kbps").arg(info.bitRate / 1000);
                m.audioSummary = parts.join(dot);
            } else {
                if (!info.codec.isEmpty()) parts << info.codec.toUpper();
                if (!info.fps.isEmpty()) parts << (info.fps + " fps");
                m.videoSummary = parts.join(dot);
            }
        }
    }

    // Samba share status
    m.shareStatus = QString::fromUtf8("Priv\u00E9");
    if (fi.isDir() && !QStandardPaths::findExecutable("net").isEmpty()) {
        QProcess p;
        p.start("net", {"usershare", "info"});
        if (p.waitForFinished(500)
            && usershareContains(QString::fromUtf8(p.readAllStandardOutput()), fi.absoluteFilePath()))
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

QString gvfsUriWithUser(const QString &uri, const QString &user)
{
    QUrl url(uri);
    if (user.isEmpty() || !url.isValid() || url.host().isEmpty() || !url.userName().isEmpty())
        return uri;
    url.setUserName(user);
    return url.toString(QUrl::FullyEncoded);
}

bool mountGvfsUri(const QString &uri, const QString &user, const QString &password, std::function<void(bool)> done)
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
    if (QStandardPaths::findExecutable("gio").isEmpty())
        return false;
    // Plain FTP and WebDAV send the password unencrypted: refuse it (anonymous and secure protocols stay possible)
    if (!password.isEmpty() && (cleanUri.startsWith("ftp://", Qt::CaseInsensitive)
                                || cleanUri.startsWith("dav://", Qt::CaseInsensitive)))
        return false;

    // Owned by the application: the mount outlives the Verkenner window that started it
    auto *proc = new QProcess(QCoreApplication::instance());
    // The prompts are recognised by their English text
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove("LC_ALL");
    env.insert("LC_MESSAGES", "C");
    proc->setProcessEnvironment(env);
    proc->setProcessChannelMode(QProcess::MergedChannels);

    struct State { QString buffer; bool passwordSent = false; bool reported = false; };
    auto state = std::make_shared<State>();
    const auto report = [proc, state, done](bool ok) {
        if (state->reported) return;
        state->reported = true;
        if (done) done(ok);
        proc->deleteLater();
    };
    QObject::connect(proc, &QProcess::readyReadStandardOutput, proc, [proc, state, user, password] {
        state->buffer += QString::fromUtf8(proc->readAllStandardOutput());
        if (!state->buffer.endsWith(": ")) return; // not waiting at a prompt
        const QString prompt = state->buffer.section('\n', -1);
        state->buffer.clear();
        if (prompt.startsWith("User")) {
            proc->write((user + '\n').toUtf8());
        } else if (prompt.startsWith("Domain")) {
            proc->write("\n"); // keep the default
        } else if (prompt.startsWith("Password") && !password.isEmpty() && !state->passwordSent) {
            state->passwordSent = true;
            proc->write((password + '\n').toUtf8());
        } else {
            proc->kill(); // wrong password, or a question that cannot be answered here
        }
    });
    QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), proc,
                     [report](int code, QProcess::ExitStatus status) {
        report(status == QProcess::NormalExit && code == 0);
    });
    QObject::connect(proc, &QProcess::errorOccurred, proc, [report](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) report(false);
    });
    QTimer::singleShot(60000, proc, [proc] { proc->kill(); });
    proc->start("gio", {"mount", "--", gvfsUriWithUser(cleanUri, user)});
    return true;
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

bool hasThumbnail(const QString &path)
{
    static const QStringList pictures{"png", "jpg", "jpeg", "webp", "bmp", "gif"};
    return pictures.contains(QFileInfo(path).suffix().toLower()) || !AppExtras::thumbnailCommand(path, QStringLiteral("x"), 256).isEmpty();
}

QImage loadThumbnail(const QString &path)
{
    constexpr int kSize = 256; // "large" in the freedesktop thumbnail specification
    const QFileInfo info(path);
    if (!info.isFile() || info.size() == 0)
        return {};
    const QString canonical = info.canonicalFilePath();
    const QByteArray uri = QUrl::fromLocalFile(canonical).toEncoded();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/thumbnails/large";
    const QString cached = dir + '/' + QString::fromLatin1(QCryptographicHash::hash(uri, QCryptographicHash::Md5).toHex()) + ".png";
    const QString modified = QString::number(info.lastModified().toSecsSinceEpoch());
    QImage img(cached);
    if (!img.isNull() && img.text("Thumb::MTime") == modified)
        return img;
    img = QImage();
    const QStringList command = AppExtras::thumbnailCommand(canonical, QStringLiteral("x"), kSize);
    if (command.isEmpty()) {
        QImageReader reader(canonical);
        reader.setAutoTransform(true);
        const QSize size = reader.size();
        if (size.isValid() && (size.width() > kSize || size.height() > kSize))
            reader.setScaledSize(size.scaled(kSize, kSize, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
        img = reader.read();
    } else {
        QTemporaryDir work;
        const QString out = work.filePath("thumb.png");
        QStringList args = AppExtras::thumbnailCommand(canonical, out, kSize);
        const QString program = args.takeFirst();
        if (!work.isValid() || QStandardPaths::findExecutable(program).isEmpty())
            return {};
        QProcess maker;
        maker.setStandardInputFile(QProcess::nullDevice());
        maker.start(program, args);
        if (!maker.waitForFinished(10000)) {
            maker.kill();
            maker.waitForFinished(1000);
            return {};
        }
        img = QImage(out);
    }
    if (img.isNull())
        return {};
    img.setText("Thumb::URI", QString::fromLatin1(uri));
    img.setText("Thumb::MTime", modified);
    QDir().mkpath(dir);
    QSaveFile file(cached);
    if (!canonical.startsWith(QFileInfo(dir).path()) && file.open(QIODevice::WriteOnly)) {
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        if (img.save(&file, "PNG"))
            file.commit();
    }
    return img;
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

static void collectLocked(const QJsonArray &devices, QStringList &out)
{
    for (const QJsonValue &v : devices) {
        const QJsonObject o = v.toObject();
        const QJsonArray children = o.value("children").toArray();
        if (o.value("fstype").toString() == QLatin1String("crypto_LUKS") && children.isEmpty())
            out << o.value("path").toString();
        collectLocked(children, out);
    }
}

QStringList lockedVolumes(const QByteArray &lsblkJson)
{
    QStringList out;
    collectLocked(QJsonDocument::fromJson(lsblkJson).object().value("blockdevices").toArray(), out);
    return out;
}

} // namespace ExplorerExtras

int ExplorerFsModel::columnCount(const QModelIndex &parent) const
{
    return parent.column() > 0 ? 0 : kFirstExtraColumn + extraColumnKeys().size();
}

QVariant ExplorerFsModel::data(const QModelIndex &index, int role) const
{
    if (index.isValid() && index.column() == 0 && role == Qt::DecorationRole) {
        if (isDir(index)) {
            const QIcon own = FolderLook::icon(filePath(index), 128);
            if (!own.isNull())
                return own;
        }
        const QIcon small = thumbnail(fileInfo(index));
        if (!small.isNull())
            return small;
    }
    if (index.isValid() && index.column() == 0 && role == Qt::DisplayRole && isDir(index)) {
        const QString known = ExplorerExtras::knownFolderName(filePath(index));
        if (!known.isEmpty())
            return UiTranslate::text(known);
    }
    if (index.isValid() && index.column() == 0 && role == Qt::DisplayRole && m_hideExtensions && !isDir(index)) {
        const QFileInfo info(fileName(index));
        if (!info.completeBaseName().isEmpty() && !info.suffix().isEmpty())
            return info.completeBaseName();
    }
    if (!index.isValid() || index.column() < kFirstExtraColumn)
        return QFileSystemModel::data(index, role);
    if (role != Qt::DisplayRole)
        return QVariant();
    return extraText(fileInfo(index.siblingAtColumn(0)), index.column());
}

QVariant ExplorerFsModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole && section >= kFirstExtraColumn) {
        static const QStringList names = {"Rechten", "Auteur", "Afmetingen", "Duur", "Bitrate"};
        return names.value(section - kFirstExtraColumn);
    }
    return QFileSystemModel::headerData(section, orientation, role);
}

void ExplorerFsModel::sort(int column, Qt::SortOrder order)
{
    // QFileSystemModel only knows how to sort its own four columns
    if (column < kFirstExtraColumn)
        QFileSystemModel::sort(column, order);
}

QString ExplorerFsModel::extraText(const QFileInfo &info, int column, std::function<void()> onReady) const
{
    const QString key = extraColumnKeys().value(column - kFirstExtraColumn);
    if (key == "rechten") {
        static const QFile::Permission bits[] = {
            QFile::ReadOwner, QFile::WriteOwner, QFile::ExeOwner, QFile::ReadGroup, QFile::WriteGroup,
            QFile::ExeGroup, QFile::ReadOther, QFile::WriteOther, QFile::ExeOther};
        QString out = QStringLiteral("rwxrwxrwx");
        for (int i = 0; i < 9; ++i) {
            if (!info.permissions().testFlag(bits[i])) out[i] = '-';
        }
        return out;
    }
    if (key == "auteur")
        return info.owner();
    if (info.isDir())
        return QString();

    const QString ext = info.suffix().toLower();
    if (key == "afmetingen") {
        static const QStringList imgExts = {"jpg", "jpeg", "png", "webp", "bmp", "gif", "tiff"};
        if (!imgExts.contains(ext)) return QString();
        const QSize sz = QImageReader(info.absoluteFilePath()).size();
        return sz.isValid() ? QString::fromUtf8("%1 \u00D7 %2").arg(sz.width()).arg(sz.height()) : QString();
    }

    static const QStringList mediaExts = {"mp3", "flac", "ogg", "opus", "wav", "m4a",
                                          "mp4", "mkv", "webm", "mov", "avi"};
    if (key.isEmpty() || !mediaExts.contains(ext))
        return QString();
    const QString path = info.absoluteFilePath();
    // Path plus version: a replaced file with the same name is probed again
    const QString mkey = path + QChar(0x1f) + QString::number(info.lastModified().toMSecsSinceEpoch())
                         + QChar(0x1f) + QString::number(info.size());
    const auto found = m_media.constFind(mkey);
    if (found != m_media.constEnd()) {
        if (key == "bitrate")
            return found->bitRate >= 1000 ? QString("%1 kbps").arg(found->bitRate / 1000) : QString();
        const int secs = qRound(found->duration);
        if (secs <= 0) return QString();
        return QString("%1:%2:%3").arg(secs / 3600, 2, 10, QChar('0'))
            .arg(secs / 60 % 60, 2, 10, QChar('0')).arg(secs % 60, 2, 10, QChar('0'));
    }
    if (QStandardPaths::findExecutable("ffprobe").isEmpty())
        return QString();
    // A failed probe is retried later, not on every repaint
    const auto failed = m_failed.constFind(mkey);
    if (failed != m_failed.constEnd() && QDateTime::currentMSecsSinceEpoch() - *failed < 60000)
        return QString();
    const bool queued = m_waiting.contains(mkey);
    auto &waiting = m_waiting[mkey];
    if (onReady)
        waiting << std::move(onReady);
    if (!queued) {
        m_queue << mkey;
        startProbes();
    }
    return QString();
}

void ExplorerFsModel::setExtensionsHidden(bool hidden)
{
    if (hidden == m_hideExtensions)
        return;
    m_hideExtensions = hidden;
    emit layoutChanged();
}

QIcon ExplorerFsModel::thumbnail(const QFileInfo &info) const
{
    if (!ExplorerExtras::hasThumbnail(info.filePath()) || !info.isFile())
        return {};
    const QString key = info.absoluteFilePath() + QChar(0x1f) + QString::number(info.lastModified().toSecsSinceEpoch());
    if (const QIcon *known = m_thumbs.object(key))
        return *known;
    const auto same = [&key](const QPair<QString, QString> &q) { return q.first == key; };
    if (std::none_of(m_thumbQueue.cbegin(), m_thumbQueue.cend(), same)) {
        m_thumbQueue.append({key, info.absoluteFilePath()});
        if (m_thumbQueue.size() > 150) // scrolled far away meanwhile
            m_thumbQueue.removeFirst();
        startThumbnails();
    }
    return {};
}

void ExplorerFsModel::startThumbnails() const
{
    while (m_thumbsRunning < 2 && !m_thumbQueue.isEmpty()) {
        const auto job = m_thumbQueue.takeLast(); // what was asked last is on screen now
        ++m_thumbsRunning;
        m_thumbs.insert(job.first, new QIcon); // not asked again while it is being made
        auto *self = const_cast<ExplorerFsModel *>(this);
        AsyncTask::run(self, [path = job.second] { return ExplorerExtras::loadThumbnail(path); }, [self, job](const QImage &img) {
            --self->m_thumbsRunning;
            if (!img.isNull()) {
                self->m_thumbs.insert(job.first, new QIcon(QPixmap::fromImage(img)));
                const QModelIndex idx = self->index(job.second);
                if (idx.isValid())
                    emit self->dataChanged(idx, idx, {Qt::DecorationRole});
            }
            self->startThumbnails();
        });
    }
}

void ExplorerFsModel::startProbes() const
{
    while (m_running < 3 && !m_queue.isEmpty()) {
        const QString mkey = m_queue.takeFirst();
        // Cut off only the two version fields: a file name may itself contain U+001F
        const int sizeAt = mkey.lastIndexOf(QChar(0x1f));
        const QString path = mkey.left(mkey.lastIndexOf(QChar(0x1f), sizeAt - 1));
        ++m_running;
        auto *self = const_cast<ExplorerFsModel *>(this);
        AsyncProc::run("ffprobe", ExplorerExtras::ffprobeArguments(path), self,
                       [self, path, mkey](int code, const QString &out, const QString &) {
            --self->m_running;
            if (code == 0) {
                self->m_media.insert(mkey, ExplorerExtras::parseFfprobeJson(out.toUtf8()));
                self->m_failed.remove(mkey);
            } else {
                self->m_failed.insert(mkey, QDateTime::currentMSecsSinceEpoch());
            }
            const auto waiting = self->m_waiting.take(mkey);
            for (const auto &ready : waiting)
                ready();
            const QModelIndex idx = self->index(path);
            if (idx.isValid()) {
                emit self->dataChanged(idx.siblingAtColumn(kFirstExtraColumn),
                                       idx.siblingAtColumn(self->columnCount() - 1));
            }
            self->startProbes();
        }, 8000);
    }
}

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
            p.drawText(rect(), Qt::AlignCenter, UiTranslate::text("Geen submappen gevonden"));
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
