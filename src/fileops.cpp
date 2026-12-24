#include "fileops.h"
#include "explorerextras.h"
#include <climits>
#include <cstdio>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <QProcess>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QFormLayout>
#include <QDateTime>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QPainter>
#include <QPainterPath>
#include <QThread>
#include <QTimer>
#include <QEventLoop>
#include <QCloseEvent>
#include <QRegularExpression>
#include <QLocale>
#include <QUrl>
#include <cstdio>

class SpeedSparkline : public QWidget
{
public:
    explicit SpeedSparkline(bool dark, QWidget *parent = nullptr)
        : QWidget(parent), m_dark(dark)
    {
        setFixedHeight(58);
    }

    void pushSample(double mbPerSec)
    {
        m_samples.append(mbPerSec);
        if (m_samples.size() > 48)
            m_samples.removeFirst();
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect().adjusted(1, 1, -1, -1);
        p.setBrush(m_dark ? QColor("#202024") : QColor("#f4f6f9"));
        p.setPen(QPen(m_dark ? QColor("#383840") : QColor("#d8dde6"), 1));
        p.drawRoundedRect(r, 6, 6);

        if (m_samples.size() < 2)
            return;

        double maxV = 1.0;
        for (double v : m_samples) maxV = qMax(maxV, v);

        QPainterPath line;
        QPainterPath fill;
        const qreal step = (r.width() - 8) / qMax(1, int(m_samples.size() - 1));
        for (int i = 0; i < m_samples.size(); ++i) {
            const qreal x = r.left() + 4 + i * step;
            const qreal y = r.bottom() - 4 - (m_samples[i] / maxV) * (r.height() - 12);
            if (i == 0) {
                line.moveTo(x, y);
                fill.moveTo(x, r.bottom() - 4);
                fill.lineTo(x, y);
            } else {
                line.lineTo(x, y);
                fill.lineTo(x, y);
            }
        }
        fill.lineTo(r.left() + 4 + (m_samples.size() - 1) * step, r.bottom() - 4);
        fill.closeSubpath();

        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 120, 212, 48));
        p.drawPath(fill);
        p.setPen(QPen(QColor("#0078d4"), 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
    }

private:
    QVector<double> m_samples;
    bool m_dark = false;
};

// ---------------------------------------------------------------------------
// Pure helpers (unit-tested)
// ---------------------------------------------------------------------------
namespace FileOps {

namespace {
bool defaultExists(const QString &p)
{
    const QFileInfo fi(p);
    return fi.exists() || fi.isSymLink();
}

void splitName(const QString &name, bool isDir, QString &base, QString &ext)
{
    const int dot = name.lastIndexOf('.');
    if (isDir || dot <= 0) { // ".bashrc" or no extension
        base = name;
        ext.clear();
    } else {
        base = name.left(dot);
        ext = name.mid(dot);
    }
}
} // namespace

QString uniqueConflictName(const QString &dstPath, bool isDir,
                           const std::function<bool(const QString &)> &exists)
{
    const auto ex = exists ? exists : std::function<bool(const QString &)>(defaultExists);
    const QFileInfo fi(dstPath);
    const QString dir = fi.path();
    QString base, ext;
    splitName(fi.fileName(), isDir, base, ext);

    int n = 2;
    static const QRegularExpression numbered(QStringLiteral("^(.*) \\((\\d+)\\)$"));
    const auto m = numbered.match(base);
    if (m.hasMatch() && !m.captured(1).isEmpty()) {
        base = m.captured(1);
        n = qMax(2, m.captured(2).toInt() + 1);
    }
    for (;; ++n) {
        const QString candidate = QDir(dir).filePath(QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(ext));
        if (!ex(candidate))
            return candidate;
    }
}

QString copyNameInSameFolder(const QString &srcPath, bool isDir,
                             const std::function<bool(const QString &)> &exists)
{
    const auto ex = exists ? exists : std::function<bool(const QString &)>(defaultExists);
    const QFileInfo fi(srcPath);
    QString base, ext;
    splitName(fi.fileName(), isDir, base, ext);
    const QString candidate = QDir(fi.path()).filePath(base + QStringLiteral(" - Kopie") + ext);
    if (!ex(candidate))
        return candidate;
    return uniqueConflictName(candidate, isDir, ex);
}

bool onSameDrive(const QStringList &paths, const QString &targetDir)
{
    struct stat target;
    if (paths.isEmpty() || ::stat(QFile::encodeName(targetDir).constData(), &target) != 0)
        return false;
    for (const QString &p : paths) {
        struct stat st;
        if (::lstat(QFile::encodeName(p).constData(), &st) != 0 || st.st_dev != target.st_dev)
            return false;
    }
    return true;
}

Qt::DropAction dropActionForModifiers(Qt::KeyboardModifiers mods, bool sameDrive)
{
    if (mods & Qt::ControlModifier)
        return Qt::CopyAction;
    if (mods & Qt::ShiftModifier)
        return Qt::MoveAction;
    if (mods & Qt::AltModifier)
        return Qt::LinkAction; // a shortcut
    return sameDrive ? Qt::MoveAction : Qt::CopyAction;
}

bool isInsideDir(const QString &path, const QString &dir)
{
    const QString dirCanon = QFileInfo(dir).canonicalFilePath();
    const QString parent = QFileInfo(QFileInfo(path).absolutePath()).canonicalFilePath();
    if (dirCanon.isEmpty() || parent.isEmpty())
        return false;
    return parent == dirCanon || parent.startsWith(dirCanon + QLatin1Char('/'));
}

bool movePathNoClobber(const QString &from, const QString &to)
{
    const QFileInfo dst(to);
    if (dst.exists() || dst.isSymLink()) {
        // A case-only rename on a case-insensitive volume finds its own entry at `to`; the
        // directory then does not list that spelling. QFile::rename handles that case.
        const bool caseOnly = from != to && from.compare(to, Qt::CaseInsensitive) == 0
            && !dst.dir().entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)
                    .contains(dst.fileName());
        return caseOnly && QFile::rename(from, to);
    }
    if (std::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0)
        return true;
    if (QFile::rename(from, to))
        return true;
    const QFileInfo fi(from);
    if (fi.isSymLink()) {
        if (QFile::link(fi.symLinkTarget(), to)) {
            if (QFile::remove(from))
                return true;
            QFile::remove(to);
        }
        return false;
    }
    if (fi.isFile()) {
        if (QFile::copy(from, to)) {
            if (QFile::remove(from))
                return true;
            QFile::remove(to);
        }
    }
    return false;
}

QString trashInfoOriginalPath(const QString &trashInfoContent, const QString &trashDir, bool *rejected)
{
    if (rejected)
        *rejected = false;
    bool inGroup = false;
    const QStringList lines = trashInfoContent.split('\n');
    for (QString ln : lines) {
        ln = ln.trimmed();
        if (ln.startsWith('[')) {
            inGroup = (ln == QLatin1String("[Trash Info]"));
            continue;
        }
        if (!inGroup || !ln.startsWith(QLatin1String("Path=")))
            continue;
        const QString value = QUrl::fromPercentEncoding(ln.mid(5).trimmed().toUtf8());
        if (value.isEmpty())
            return QString();
        if (QDir::isAbsolutePath(value))
            return QDir::cleanPath(value);
        // Relative: relative to the directory in which the trash directory resides ($topdir)
        const QString topDir = QDir::cleanPath(QFileInfo(QDir::cleanPath(trashDir)).path());
        const QString resolved = QDir::cleanPath(QDir(topDir).filePath(value));
        if (topDir != QLatin1String("/") && resolved != topDir && !resolved.startsWith(topDir + QLatin1Char('/'))) {
            if (rejected)
                *rejected = true;
            return QString(); // Reject path traversal escaping $topdir
        }
        return resolved;
    }
    return QString();
}

bool isOwnTrashFilesDir(const QString &filesDir, unsigned uid)
{
    const QString files = QDir::cleanPath(filesDir);
    const QString trashDir = QFileInfo(files).path();
    const auto ownDir = [uid](const QString &path, bool mayBeMissing) {
        struct stat st;
        if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
            return mayBeMissing && errno == ENOENT;
        return S_ISDIR(st.st_mode) && st.st_uid == uid;
    };
    return ownDir(trashDir, false) && ownDir(files, false) && ownDir(trashDir + QStringLiteral("/info"), true);
}

QStringList volumeTrashFilesDirs(const QString &mountPoint, unsigned uid)
{
    QStringList out;
    const QString top = QDir::cleanPath(mountPoint);
    if (top.isEmpty())
        return out;
    const QString uidText = QString::number(uid);
    // Method 1: $topdir/.Trash/$uid, valid only when .Trash is a real directory (no symlink) with the sticky bit
    const QString shared = top + QStringLiteral("/.Trash");
    struct stat st;
    if (::lstat(QFile::encodeName(shared).constData(), &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & S_ISVTX)) {
        const QString files = shared + QLatin1Char('/') + uidText + QStringLiteral("/files");
        if (isOwnTrashFilesDir(files, uid))
            out << files;
    }
    // Method 2: $topdir/.Trash-$uid
    const QString own = top + QStringLiteral("/.Trash-") + uidText;
    if (isOwnTrashFilesDir(own + QStringLiteral("/files"), uid))
        out << own + QStringLiteral("/files");
    return out;
}

QString trashRootForFiles(const QString &filesDir)
{
    const QString trashDir = QFileInfo(QDir::cleanPath(filesDir)).path();
    const QFileInfo parent(trashDir);
    // $topdir/.Trash/$uid: the relative Path= of its .trashinfo files is relative to $topdir, the
    // directory that holds .Trash, so report ".Trash" as the trash directory
    if (QFileInfo(parent.path()).fileName() == QLatin1String(".Trash"))
        return parent.path();
    return trashDir;
}

QString trashInfoDirForFiles(const QString &filesDir)
{
    return QFileInfo(QDir::cleanPath(filesDir)).path() + QStringLiteral("/info");
}

bool isVolumeTrashFilesDir(const QString &dir, unsigned uid)
{
    const QString clean = QDir::cleanPath(dir);
    const QFileInfo files(clean);
    if (files.fileName() != QLatin1String("files"))
        return false;
    const QString uidText = QString::number(uid);
    const QFileInfo trash(files.path());
    if (trash.fileName() == QLatin1String(".Trash-") + uidText)
        return true;
    return trash.fileName() == uidText && QFileInfo(trash.path()).fileName() == QLatin1String(".Trash");
}

QString formatRemainingTime(qint64 seconds)
{
    if (seconds < 0)
        return QStringLiteral("Berekenen...");
    if (seconds < 5)
        return QStringLiteral("Een paar seconden");
    if (seconds < 60)
        return QStringLiteral("Ongeveer %1 seconden").arg(seconds);
    if (seconds < 3600) {
        const qint64 m = seconds / 60, s = seconds % 60;
        return QStringLiteral("Ongeveer %1 %2 en %3 seconden")
            .arg(m).arg(m == 1 ? QStringLiteral("minuut") : QStringLiteral("minuten")).arg(s);
    }
    const qint64 h = seconds / 3600, m = (seconds % 3600) / 60;
    return QStringLiteral("Ongeveer %1 uur en %2 %3")
        .arg(h).arg(m).arg(m == 1 ? QStringLiteral("minuut") : QStringLiteral("minuten"));
}

QString formatBytes(qint64 bytes)
{
    if (bytes < 1024)
        return QStringLiteral("%1 bytes").arg(bytes);
    const QLocale nl(QLocale::Dutch, QLocale::Netherlands);
    if (bytes < 1024 * 1024)
        return nl.toString(bytes / 1024.0, 'f', 1) + QStringLiteral(" kB");
    if (bytes < 1024LL * 1024 * 1024)
        return nl.toString(bytes / (1024.0 * 1024.0), 'f', 1) + QStringLiteral(" MB");
    return nl.toString(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" GB");
}

} // namespace FileOps

// ---------------------------------------------------------------------------
// FileOpWorker (runs on its own QThread)
// ---------------------------------------------------------------------------
FileOpWorker::FileOpWorker(const QList<QPair<QString, QString>> &items, bool move)
    : m_items(items)
    , m_move(move)
{
}

void FileOpWorker::scan(const QString &path, qint64 &bytes, int &files) const
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) {
        const auto entries = QDir(path).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const auto &e : entries) {
            if (cancelled) return;
            scan(e.absoluteFilePath(), bytes, files);
        }
    } else {
        bytes += fi.isSymLink() ? 0 : qMax<qint64>(0, fi.size());
        ++files;
    }
}

qint64 FileOpWorker::sizeOf(const QString &path, int *files) const
{
    qint64 b = 0;
    int f = 0;
    scan(path, b, f);
    if (files) *files = f;
    return b;
}

void FileOpWorker::reportProgress(bool force)
{
    if (!force && m_emitTimer.isValid() && m_emitTimer.elapsed() < 100)
        return;
    m_emitTimer.restart();
    emit progress(m_bytesDone, m_bytesTotal, m_currentName, m_filesDone, m_filesTotal);
}

bool FileOpWorker::waitWhilePaused()
{
    while (paused && !cancelled)
        QThread::msleep(40);
    return !cancelled;
}

FileOps::ConflictChoice FileOpWorker::askConflict(const QString &src, const QString &dst)
{
    using FileOps::ConflictChoice;
    if (cancelled)
        return ConflictChoice::Skip;
    if (m_policy != ConflictChoice::Ask)
        return m_policy;
    if (!m_resolver)
        return ConflictChoice::Skip;
    ConflictChoice c = ConflictChoice::Skip;
    bool all = false;
    reportProgress(true);
    if (m_resolverContext) {
        QMetaObject::invokeMethod(m_resolverContext, [&] { c = m_resolver(src, dst, all); },
                                  Qt::BlockingQueuedConnection);
    } else {
        c = m_resolver(src, dst, all);
    }
    if (all && c != ConflictChoice::Ask)
        m_policy = c;
    return c;
}

bool FileOpWorker::copyFile(const QString &src, const QString &dst, bool &createdDst)
{
    const QFileInfo sfi(src);
    m_currentName = sfi.fileName();
    reportProgress();

    if (sfi.isSymLink()) {
        // Keep the link text itself: symLinkTarget() is absolute, so a relative link in the copy
        // would point back into the source tree
        char raw[PATH_MAX];
        const ssize_t len = ::readlink(QFile::encodeName(src).constData(), raw, sizeof(raw));
        const QString target = (len > 0 && len < ssize_t(sizeof(raw)))
                                   ? QFile::decodeName(QByteArray(raw, int(len)))
                                   : sfi.symLinkTarget();
        const bool ok = QFile::link(target, dst);
        createdDst = ok;
        if (!ok) m_result.errors << QStringLiteral("Snelkoppeling kon niet worden gemaakt: %1").arg(dst);
        ++m_filesDone;
        return ok;
    }
    if (!sfi.isFile()) {
        m_result.errors << QStringLiteral("Speciaal bestand overgeslagen: %1").arg(src);
        ++m_filesDone;
        return false;
    }

    QFile in(src);
    QFile out(dst);
    if (!in.open(QIODevice::ReadOnly)) {
        m_result.errors << QStringLiteral("Kan %1 niet lezen: %2").arg(src, in.errorString());
        return false;
    }
    // NewOnly: a destination that appeared meanwhile is never truncated
    if (!out.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        m_result.errors << QStringLiteral("Kan %1 niet schrijven: %2").arg(dst, out.errorString());
        return false;
    }
    createdDst = true;
    // Restrict destination to 0600 before writing sensitive file contents; restore full source permissions on completion
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);

    constexpr qint64 kChunk = 1024 * 1024;
    QByteArray buf;
    buf.resize(kChunk);
    bool ok = true;
    for (;;) {
        if (!waitWhilePaused()) { ok = false; break; }
        const qint64 rd = in.read(buf.data(), kChunk);
        if (rd < 0) {
            m_result.errors << QStringLiteral("Leesfout in %1").arg(src);
            ok = false;
            break;
        }
        if (rd == 0) break;
        if (out.write(buf.constData(), rd) != rd) {
            m_result.errors << QStringLiteral("Schrijffout in %1: %2").arg(dst, out.errorString());
            ok = false;
            break;
        }
        m_bytesDone += rd;
        reportProgress();
    }
    if (ok && !out.flush()) {
        m_result.errors << QStringLiteral("Schrijffout in %1").arg(dst);
        ok = false;
    }
    if (ok) {
        out.setPermissions(in.permissions());
        out.setFileTime(sfi.lastModified(), QFileDevice::FileModificationTime);
    }
    out.close();
    if (!ok)
        QFile::remove(dst); // never leave half-written files behind
    else
        ++m_filesDone;
    return ok;
}

// Returns true when `src` has been completely copied/moved to `dst`.
// `dst` is updated with the final path (e.g. after "Beide behouden").
// Moves are recorded in movedPairs as they happen, so a partly moved folder can still be undone.
bool FileOpWorker::processItem(const QString &src, QString &dst)
{
    using FileOps::ConflictChoice;
    if (cancelled) return false;

    const QFileInfo sfi(src);
    if (!sfi.exists() && !sfi.isSymLink()) {
        m_result.errors << QStringLiteral("Niet gevonden: %1").arg(src);
        return false;
    }
    const bool srcIsDir = sfi.isDir() && !sfi.isSymLink();
    // Do not create an empty destination for a folder whose contents cannot be listed
    if (srcIsDir && (!sfi.isReadable() || !sfi.isExecutable())) {
        m_result.errors << QStringLiteral("Kan map %1 niet lezen").arg(src);
        return false;
    }
    const QFileInfo dfi(dst);
    bool mergeIntoExistingDir = false;
    QString backup; // the replaced destination, kept until the replacement has succeeded

    if (dfi.exists() || dfi.isSymLink()) {
        if (srcIsDir && dfi.isDir() && !dfi.isSymLink()) {
            // Windows merges folders and asks per conflicting file inside
            mergeIntoExistingDir = true;
        } else {
            const bool wasDir = dfi.isDir() && !dfi.isSymLink();
            const bool wasLink = dfi.isSymLink();
            const qint64 wasSize = dfi.size();
            const QDateTime wasModified = dfi.lastModified();
            const ConflictChoice c = askConflict(src, dst);
            if (cancelled) return false;
            if (c == ConflictChoice::Skip || c == ConflictChoice::Ask) {
                int files = 0;
                m_bytesDone += sizeOf(src, &files);
                m_filesDone += files;
                ++m_result.skippedCount;
                reportProgress();
                return false;
            }
            if (c == ConflictChoice::KeepBoth) {
                dst = FileOps::uniqueConflictName(dst, srcIsDir);
            } else { // Replace
                // The user confirmed what the dialog showed: refuse if that changed meanwhile
                const QFileInfo now(dst);
                if ((now.exists() || now.isSymLink())
                    && ((now.isDir() && !now.isSymLink()) != wasDir || now.isSymLink() != wasLink
                        || now.size() != wasSize || now.lastModified() != wasModified)) {
                    m_result.errors << QStringLiteral("%1 is intussen gewijzigd en is niet vervangen").arg(dst);
                    return false;
                }
                if (now.exists() || now.isSymLink()) {
                    backup = FileOps::uniqueConflictName(dst + QStringLiteral(".arento-oud"), false);
                    if (::rename(QFile::encodeName(dst).constData(), QFile::encodeName(backup).constData()) != 0) {
                        m_result.errors << QStringLiteral("Kan %1 niet vervangen").arg(dst);
                        return false;
                    }
                }
            }
        }
    }

    bool createdDst = false;
    const bool ok = transferItem(src, dst, mergeIntoExistingDir, createdDst);
    if (!backup.isEmpty()) {
        const QFileInfo nfi(dst);
        const bool newExists = nfi.exists() || nfi.isSymLink();
        if (ok) {
            const QFileInfo bfi(backup);
            const bool removed = (bfi.isDir() && !bfi.isSymLink()) ? QDir(backup).removeRecursively()
                                                                   : QFile::remove(backup);
            if (!removed)
                m_result.errors << QStringLiteral("Vorige versie kon niet worden verwijderd: %1").arg(backup);
        } else {
            // A partly moved folder holds the only copy of its files: never delete that one
            // and a file that another writer put there meanwhile is not ours to delete
            if (createdDst && newExists && !(m_move && srcIsDir)) {
                if (nfi.isDir() && !nfi.isSymLink())
                    QDir(dst).removeRecursively();
                else
                    QFile::remove(dst);
            }
            const QFileInfo left(dst);
            if (left.exists() || left.isSymLink()
                || ::rename(QFile::encodeName(backup).constData(), QFile::encodeName(dst).constData()) != 0)
                m_result.errors << QStringLiteral("De vorige versie staat in %1").arg(backup);
        }
    }
    return ok;
}

bool FileOpWorker::transferItem(const QString &src, const QString &dst, bool mergeIntoExistingDir,
                                bool &createdDst)
{
    const QFileInfo sfi(src);
    const bool srcIsDir = sfi.isDir() && !sfi.isSymLink();
    m_currentName = sfi.fileName();

    if (m_move && !mergeIntoExistingDir) {
        // Fast path: same filesystem rename (no data copy). QDir::rename() would silently copy
        // across filesystems, out of reach of Pause and Cancel.
        int files = 0;
        const qint64 bytes = sizeOf(src, &files);
        if (!waitWhilePaused())
            return false;
        // Never replace a destination that appeared after the conflict check
        const QByteArray from = QFile::encodeName(src), to = QFile::encodeName(dst);
        int rc = ::renameat2(AT_FDCWD, from.constData(), AT_FDCWD, to.constData(), RENAME_NOREPLACE);
        if (rc != 0 && (errno == EINVAL || errno == ENOSYS)) {
            // Filesystem without RENAME_NOREPLACE: check, then rename
            const QFileInfo late(dst);
            if (late.exists() || late.isSymLink())
                errno = EEXIST;
            else
                rc = ::rename(from.constData(), to.constData());
        }
        if (rc != 0 && errno == EEXIST) {
            m_result.errors << QStringLiteral("%1 bestaat intussen en is niet vervangen").arg(dst);
            return false;
        }
        if (rc == 0) {
            createdDst = true;
            m_bytesDone += bytes;
            m_filesDone += files;
            reportProgress();
            m_result.movedPairs.append({src, dst});
            return true;
        }
    }

    if (srcIsDir) {
        const bool created = !mergeIntoExistingDir;
        createdDst = created && !QFileInfo::exists(dst);
        if (!QDir().mkpath(dst)) {
            m_result.errors << QStringLiteral("Kan map %1 niet maken").arg(dst);
            return false;
        }
        const auto mark = m_result.movedPairs.size();
        bool all = true;
        const auto entries = QDir(src).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const auto &e : entries) {
            if (cancelled) return false;
            QString childDst = QDir(dst).filePath(e.fileName());
            all = processItem(e.absoluteFilePath(), childDst) && all;
        }
        if (!all || cancelled)
            return false;
        // An existing destination folder keeps its own permissions
        if (created)
            QFile::setPermissions(dst, QFile::permissions(src));
        if (m_move) {
            // Only an empty folder is removed: files added meanwhile stay where they are
            const auto srcPermissions = QFile::permissions(src);
            if (!QDir().rmdir(src)) {
                m_result.errors << QStringLiteral("Bronmap is niet leeg en is blijven staan: %1").arg(src);
            } else if (created) {
                // The whole folder moved to a free destination: undo it as one item
                m_result.movedPairs.erase(m_result.movedPairs.begin() + mark, m_result.movedPairs.end());
                m_result.movedPairs.append({src, dst});
            } else {
                // Merged into an existing folder: the emptied source folder is gone, undo must re-create it
                m_result.removedDirs.append({src, srcPermissions});
            }
        }
        return true;
    }

    if (!copyFile(src, dst, createdDst))
        return false;
    if (m_move) {
        if (QFile::remove(src))
            m_result.movedPairs.append({src, dst});
        else
            m_result.errors << QStringLiteral("Bron kon niet worden verwijderd: %1").arg(src);
    }
    return true;
}

void FileOpWorker::run()
{
    m_emitTimer.start();
    m_currentName = QStringLiteral("Berekenen...");
    reportProgress(true);

    qint64 total = 0;
    int files = 0;
    for (const auto &it : m_items)
        scan(it.first, total, files);
    m_bytesTotal = qMax<qint64>(1, total);
    m_filesTotal = files;
    reportProgress(true);

    for (const auto &it : m_items) {
        if (cancelled) break;
        const QString src = QDir::cleanPath(it.first);
        QString dst = QDir::cleanPath(it.second);
        const QFileInfo fi(src);

        // Never copy/move a folder into itself or one of its subfolders
        const QString srcCanon = fi.canonicalFilePath();
        const QString dstParentCanon = QFileInfo(QFileInfo(dst).path()).canonicalFilePath();
        const QString srcPrefix = (srcCanon == QLatin1String("/")) ? QStringLiteral("/") : (srcCanon + QLatin1Char('/'));
        if (fi.isDir() && !fi.isSymLink() && !srcCanon.isEmpty() && !dstParentCanon.isEmpty()
            && (dstParentCanon == srcCanon || dstParentCanon.startsWith(srcPrefix))) {
            m_result.errors << QStringLiteral("De doelmap is een submap van de bronmap: %1").arg(fi.fileName());
            continue;
        }
        const QString srcParentCanon = QFileInfo(fi.path()).canonicalFilePath();
        const QString srcEntryId = srcParentCanon.isEmpty() ? src : QDir(srcParentCanon).filePath(fi.fileName());
        const QString dstEntryId = dstParentCanon.isEmpty() ? dst : QDir(dstParentCanon).filePath(QFileInfo(dst).fileName());
        const QString dstCanon = QFileInfo(dst).canonicalFilePath();
        const bool sameEntry = (dst == src) || (dstEntryId == srcEntryId);
        const bool sameNonLink = !fi.isSymLink() && !QFileInfo(dst).isSymLink()
                              && !srcCanon.isEmpty() && !dstCanon.isEmpty() && dstCanon == srcCanon;
        const bool sameTarget = sameEntry || sameNonLink;
        if (sameTarget) {
            if (m_move) continue; // moving onto itself: no-op
            dst = FileOps::copyNameInSameFolder(src, fi.isDir() && !fi.isSymLink());
        }
        if (processItem(src, dst)) {
            ++m_result.processedCount;
            m_result.createdPaths << dst;
        }
    }

    m_result.cancelled = cancelled;
    m_result.completed = !cancelled;
    m_currentName.clear();
    reportProgress(true);
    emit finished();
}

// ---------------------------------------------------------------------------
// FileConflictDialog
// ---------------------------------------------------------------------------
FileConflictDialog::FileConflictDialog(const QString &src, const QString &dst, bool dark, QWidget *parent)
    : QDialog(parent)
{
    using FileOps::ConflictChoice;
    setWindowTitle(QStringLiteral("Bestanden vervangen of overslaan"));
    setModal(true);
    setMinimumWidth(460);
    setStyleSheet(dark
        ? "QDialog { background: #1e1e22; color: #f3f3f3; } QLabel { color: #f3f3f3; background: transparent; }"
          "QCheckBox { color: #f3f3f3; }"
          "QPushButton { text-align: left; background: #2b2b30; color: #f3f3f3; border: 1px solid #3c3c44; border-radius: 6px; padding: 10px 14px; }"
          "QPushButton:hover { background: #34343c; border-color: #4cc2ff; }"
        : "QDialog { background: #ffffff; color: #1a1a1a; } QLabel { color: #1a1a1a; background: transparent; }"
          "QPushButton { text-align: left; background: #f9f9fb; color: #1a1a1a; border: 1px solid #d8d8dc; border-radius: 6px; padding: 10px 14px; }"
          "QPushButton:hover { background: #eef4fb; border-color: #0067c0; }");

    const QFileInfo sfi(src), dfi(dst);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(20, 18, 20, 18);
    vl->setSpacing(10);

    auto *hdr = new QLabel(QStringLiteral("<span style='font-size:15px;'>Er bestaat al een %1 met de naam <b>%2</b> in de doelmap</span>")
                               .arg(dfi.isDir() ? QStringLiteral("map") : QStringLiteral("bestand"),
                                    dfi.fileName().toHtmlEscaped()), this);
    hdr->setWordWrap(true);
    vl->addWidget(hdr);

    auto describe = [](const QFileInfo &fi) {
        return QStringLiteral("%1 • gewijzigd %2")
            .arg(fi.isDir() ? QStringLiteral("map") : FileOps::formatBytes(fi.size()),
                 fi.lastModified().toString(QStringLiteral("dd-MM-yyyy HH:mm")));
    };
    auto *cmp = new QLabel(QStringLiteral("<span style='font-size:11px;'>Bron (%1): %2<br>Doel (%3): %4</span>")
                               .arg(sfi.absolutePath().toHtmlEscaped(), describe(sfi),
                                    dfi.absolutePath().toHtmlEscaped(), describe(dfi)), this);
    cmp->setWordWrap(true);
    cmp->setStyleSheet("padding: 8px; background: rgba(128,128,128,26); border-radius: 6px;");
    vl->addWidget(cmp);

    const QString keepName = QFileInfo(FileOps::uniqueConflictName(dst, sfi.isDir() && !sfi.isSymLink())).fileName();
    auto *btnRep = new QPushButton(QStringLiteral("✔  Bestand vervangen\n      Het bestand in de doelmap vervangen"), this);
    auto *btnSkip = new QPushButton(QStringLiteral("↷  Overslaan\n      Dit bestand niet kopiëren"), this);
    auto *btnBoth = new QPushButton(QStringLiteral("⧉  Beide behouden\n      Het nieuwe bestand krijgt de naam \"%1\"").arg(keepName), this);
    btnRep->setObjectName("conflictReplace");
    btnSkip->setObjectName("conflictSkip");
    btnBoth->setObjectName("conflictKeepBoth");
    vl->addWidget(btnRep);
    vl->addWidget(btnSkip);
    vl->addWidget(btnBoth);

    m_applyAll = new QCheckBox(QStringLiteral("Voor alle volgende conflicten"), this);
    vl->addWidget(m_applyAll);

    auto *row = new QHBoxLayout;
    row->addStretch();
    auto *cancelBtn = new QPushButton(QStringLiteral("Annuleren"), this);
    cancelBtn->setStyleSheet("text-align: center; padding: 6px 18px;");
    row->addWidget(cancelBtn);
    vl->addLayout(row);

    connect(btnRep, &QPushButton::clicked, this, [this] { m_choice = FileOps::ConflictChoice::Replace; accept(); });
    connect(btnSkip, &QPushButton::clicked, this, [this] { m_choice = FileOps::ConflictChoice::Skip; accept(); });
    connect(btnBoth, &QPushButton::clicked, this, [this] { m_choice = FileOps::ConflictChoice::KeepBoth; accept(); });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
}

bool FileConflictDialog::applyToAll() const
{
    return m_applyAll && m_applyAll->isChecked();
}

// ---------------------------------------------------------------------------
// FileOpProgressDialog
// ---------------------------------------------------------------------------
FileOpProgressDialog::FileOpProgressDialog(const QStringList &sources, const QString &destDir,
                                           bool moveOp, bool dark, QWidget *parent)
    : QDialog(parent)
    , m_move(moveOp)
    , m_dark(dark)
{
    for (const QString &s : sources)
        m_items.append({s, QDir(destDir).filePath(QFileInfo(QDir::cleanPath(s)).fileName())});
    m_destLabel = QFileInfo(destDir).fileName().isEmpty() ? destDir : QFileInfo(destDir).fileName();
    buildUi();
}

FileOpProgressDialog::FileOpProgressDialog(const QList<QPair<QString, QString>> &items,
                                           bool moveOp, bool dark, QWidget *parent)
    : QDialog(parent)
    , m_items(items)
    , m_move(moveOp)
    , m_dark(dark)
{
    if (!items.isEmpty()) {
        const QString d = QFileInfo(items.first().second).path();
        m_destLabel = QFileInfo(d).fileName().isEmpty() ? d : QFileInfo(d).fileName();
    }
    buildUi();
}

FileOpProgressDialog::~FileOpProgressDialog()
{
    m_destroying = true;
    if (m_worker) {
        m_worker->cancelled = true;
        m_worker->paused = false;
    }
    if (m_activeConflictDlg)
        m_activeConflictDlg->reject();
    {
        QMutexLocker lk(&m_conflictMutex);
        m_conflictAnswered = true;
        m_conflictChoice = FileOps::ConflictChoice::Skip;
        m_conflictApplyAll = false;
        m_conflictCond.wakeAll();
    }
    if (m_thread) {
        m_thread->quit();
        m_thread->wait();
    }
    if (m_daemonJob)
        FileOps::Daemon::instance().finishJob(m_daemonJob);
}

void FileOpProgressDialog::buildUi()
{
    setWindowTitle(m_move ? QStringLiteral("Bestanden verplaatsen") : QStringLiteral("Bestanden kopiëren"));
    setMinimumWidth(470);
    setModal(false);

    setStyleSheet(m_dark
        ? "QDialog { background: #1e1e22; color: #f3f3f3; }"
          "QLabel { color: #f3f3f3; background: transparent; }"
          "QProgressBar { background: #2d2d34; border: none; border-radius: 5px; height: 10px; }"
          "QProgressBar::chunk { background: #4cc2ff; border-radius: 5px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #44444e; border-radius: 6px; padding: 6px 14px; font-size: 12px; }"
          "QPushButton:hover { background: #3b3b44; }"
        : "QDialog { background: #ffffff; color: #1a1a1a; }"
          "QLabel { color: #1a1a1a; background: transparent; }"
          "QProgressBar { background: #e5e7eb; border: none; border-radius: 5px; height: 10px; }"
          "QProgressBar::chunk { background: #0067c0; border-radius: 5px; }"
          "QPushButton { background: #f4f5f7; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 14px; font-size: 12px; }"
          "QPushButton:hover { background: #e8eaee; }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(8);

    m_titleLbl = new QLabel(this);
    m_titleLbl->setWordWrap(true);
    m_fileLbl = new QLabel(QStringLiteral("Voorbereiden..."), this);
    const QString muted = m_dark ? "color: #a1a1aa;" : "color: #52525b;";
    m_fileLbl->setStyleSheet("font-size: 11px; " + muted);
    m_speedLbl = new QLabel(QStringLiteral("Snelheid: —"), this);
    m_speedLbl->setStyleSheet("font-size: 12px; font-weight: bold;");
    m_etaLbl = new QLabel(QStringLiteral("Resterende tijd: Berekenen..."), this);
    m_etaLbl->setStyleSheet("font-size: 11px; " + muted);
    m_itemsLbl = new QLabel(this);
    m_itemsLbl->setStyleSheet("font-size: 11px; " + muted);

    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 1000);
    m_bar->setTextVisible(false);
    m_spark = new SpeedSparkline(m_dark, this);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_pauseBtn = new QPushButton(QStringLiteral("Pauzeren"), this);
    m_cancelBtn = new QPushButton(QStringLiteral("Annuleren"), this);
    m_pauseBtn->setAutoDefault(false);
    m_cancelBtn->setAutoDefault(false);
    connect(m_pauseBtn, &QPushButton::clicked, this, &FileOpProgressDialog::togglePause);
    connect(m_cancelBtn, &QPushButton::clicked, this, &FileOpProgressDialog::cancel);
    btnRow->addWidget(m_pauseBtn);
    btnRow->addWidget(m_cancelBtn);

    vl->addWidget(m_titleLbl);
    vl->addWidget(m_bar);
    vl->addWidget(m_speedLbl);
    vl->addWidget(m_spark);
    vl->addWidget(m_fileLbl);
    vl->addWidget(m_etaLbl);
    vl->addWidget(m_itemsLbl);
    vl->addLayout(btnRow);
}

void FileOpProgressDialog::showConflictDialog(const QString &src, const QString &dst)
{
    if (m_destroying || (m_worker && m_worker->cancelled)) {
        QMutexLocker lk(&m_conflictMutex);
        m_conflictChoice = FileOps::ConflictChoice::Skip;
        m_conflictApplyAll = false;
        m_conflictAnswered = true;
        m_conflictCond.wakeAll();
        return;
    }
    if (!isVisible() && !m_finished)
        show();
    auto *dlg = new FileConflictDialog(src, dst, m_dark, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    m_activeConflictDlg = dlg;
    connect(dlg, &QDialog::finished, this, [this, dlg](int rc) {
        m_activeConflictDlg = nullptr;
        m_samples.clear();
        FileOps::ConflictChoice choice = FileOps::ConflictChoice::Skip;
        bool applyAll = false;
        if (rc != QDialog::Accepted) {
            cancel();
        } else {
            choice = dlg->choice();
            applyAll = dlg->applyToAll();
        }
        {
            QMutexLocker lk(&m_conflictMutex);
            m_conflictChoice = choice;
            m_conflictApplyAll = applyAll;
            m_conflictAnswered = true;
            m_conflictCond.wakeAll();
        }
    });
    dlg->open();
}

FileOps::ConflictChoice FileOpProgressDialog::askConflictOnGui(const QString &src, const QString &dst, bool &applyAll)
{
    QMutexLocker lk(&m_conflictMutex);
    if (m_destroying || (m_worker && m_worker->cancelled)) {
        applyAll = false;
        return FileOps::ConflictChoice::Skip;
    }
    m_conflictAnswered = false;
    m_conflictChoice = FileOps::ConflictChoice::Skip;
    m_conflictApplyAll = false;
    QMetaObject::invokeMethod(this, [this, src, dst] { showConflictDialog(src, dst); },
                              Qt::QueuedConnection);
    while (!m_conflictAnswered && !m_destroying && !(m_worker && m_worker->cancelled))
        m_conflictCond.wait(&m_conflictMutex, 50);
    applyAll = m_conflictApplyAll;
    return m_conflictChoice;
}

void FileOpProgressDialog::start()
{
    if (m_running || m_finished)
        return;
    m_running = true;
    const QString verb = !m_verb.isEmpty() ? m_verb
                        : (m_move ? QStringLiteral("Verplaatsen") : QStringLiteral("Kopiëren"));
    m_titleLbl->setText(QStringLiteral("<b>%1 van %2 item(s) naar %3</b>")
                            .arg(verb).arg(m_items.size()).arg(m_destLabel.toHtmlEscaped()));
    m_daemonJob = FileOps::Daemon::instance().enqueueJob(QStringLiteral("%1 naar %2").arg(verb, m_destLabel));

    m_thread = new QThread(this);
    m_worker = new FileOpWorker(m_items, m_move);
    m_worker->setConflictPolicy(m_policy);
    m_worker->setConflictResolver(nullptr, [this](const QString &s, const QString &d, bool &all) {
        return askConflictOnGui(s, d, all);
    });
    m_worker->moveToThread(m_thread);
    connect(m_thread, &QThread::started, m_worker, &FileOpWorker::run);
    connect(m_worker, &FileOpWorker::progress, this, &FileOpProgressDialog::onProgress, Qt::QueuedConnection);
    connect(m_worker, &FileOpWorker::finished, this, &FileOpProgressDialog::onWorkerFinished, Qt::QueuedConnection);
    connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);

    // Like Windows: only pop up the progress window when the operation takes a moment
    m_showTimer = new QTimer(this);
    m_showTimer->setSingleShot(true);
    connect(m_showTimer, &QTimer::timeout, this, [this] {
        if (!m_finished) show();
    });
    m_showTimer->start(m_showDelayMs);

    m_clock.start();
    m_thread->start();
}

FileOpResult FileOpProgressDialog::runOperation()
{
    QPointer<FileOpProgressDialog> self(this);
    QEventLoop loop;
    connect(this, &FileOpProgressDialog::operationFinished, &loop, &QEventLoop::quit);
    connect(this, &QObject::destroyed, &loop, &QEventLoop::quit);
    start();
    if (self && !m_finished)
        loop.exec();
    return self ? m_result : FileOpResult{};
}

void FileOpProgressDialog::onProgress(qint64 done, qint64 total, const QString &name, int filesDone, int filesTotal)
{
    if (m_finished) return;
    const qint64 now = m_clock.elapsed();
    const int permille = int(qBound(qint64(0), (done * 1000) / qMax<qint64>(1, total), qint64(1000)));
    m_bar->setValue(permille);
    setWindowTitle(QStringLiteral("%1% voltooid").arg(permille / 10));

    if (!name.isEmpty())
        m_fileLbl->setText(QStringLiteral("Naam: %1").arg(name));
    m_itemsLbl->setText(QStringLiteral("Resterende items: %1 (%2)")
                            .arg(qMax(0, filesTotal - filesDone))
                            .arg(FileOps::formatBytes(qMax<qint64>(0, total - done))));

    if (m_worker && m_worker->paused) {
        m_samples.clear();
        m_etaLbl->setText(QStringLiteral("Resterende tijd: Gepauzeerd"));
        return;
    }

    m_samples.append({now, done});
    while (m_samples.size() > 2 && now - m_samples.first().first > 3000)
        m_samples.removeFirst();
    double bytesPerSec = 0.0;
    if (m_samples.size() >= 2) {
        const qint64 dt = m_samples.last().first - m_samples.first().first;
        const qint64 db = m_samples.last().second - m_samples.first().second;
        if (dt > 150)
            bytesPerSec = db * 1000.0 / dt;
    }
    const double mbps = bytesPerSec / (1024.0 * 1024.0);
    m_speedLbl->setText(QStringLiteral("Snelheid: %1/s").arg(FileOps::formatBytes(qint64(bytesPerSec))));
    if (bytesPerSec > 1.0)
        m_etaLbl->setText(QStringLiteral("Resterende tijd: %1")
                              .arg(FileOps::formatRemainingTime(qint64((total - done) / bytesPerSec))));
    else
        m_etaLbl->setText(QStringLiteral("Resterende tijd: Berekenen..."));

    if (now - m_lastSparkMs >= 250) {
        m_spark->pushSample(mbps);
        m_lastSparkMs = now;
    }
    if (m_daemonJob)
        FileOps::Daemon::instance().updateJob(m_daemonJob, permille / 10, mbps);
}

void FileOpProgressDialog::onWorkerFinished()
{
    // The owner is being torn down: no operationFinished() into half-destroyed receivers
    if (m_finished || m_destroying) return;
    m_finished = true;
    m_running = false;
    if (m_showTimer) m_showTimer->stop();
    if (m_worker)
        m_result = m_worker->result();
    if (m_daemonJob) {
        FileOps::Daemon::instance().finishJob(m_daemonJob);
        m_daemonJob = 0;
    }
    m_thread->quit();
    m_thread->wait();
    m_worker = nullptr; // deleted via QThread::finished -> deleteLater
    emit operationFinished();
    hide();
    if (testAttribute(Qt::WA_DeleteOnClose))
        deleteLater();
}

void FileOpProgressDialog::togglePause()
{
    if (!m_worker) return;
    const bool p = !m_worker->paused;
    m_worker->paused = p;
    m_pauseBtn->setText(p ? QStringLiteral("Hervatten") : QStringLiteral("Pauzeren"));
    m_samples.clear();
    if (p) m_etaLbl->setText(QStringLiteral("Resterende tijd: Gepauzeerd"));
    if (m_daemonJob)
        FileOps::Daemon::instance().setJobPaused(m_daemonJob, p);
}

void FileOpProgressDialog::cancel()
{
    if (!m_worker) return;
    m_worker->cancelled = true;
    m_worker->paused = false;
    {
        QMutexLocker lk(&m_conflictMutex);
        m_conflictAnswered = true;
        m_conflictChoice = FileOps::ConflictChoice::Skip;
        m_conflictApplyAll = false;
        m_conflictCond.wakeAll();
    }
    if (m_activeConflictDlg)
        m_activeConflictDlg->reject();
    m_cancelBtn->setEnabled(false);
    m_pauseBtn->setEnabled(false);
    m_fileLbl->setText(QStringLiteral("Annuleren..."));
}

void FileOpProgressDialog::reject()
{
    if (m_running) {
        cancel(); // Esc / close button = Annuleren, the dialog closes when the worker stops
        return;
    }
    QDialog::reject();
}

void FileOpProgressDialog::closeEvent(QCloseEvent *event)
{
    if (m_running) {
        cancel();
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

namespace FileOps {

bool copyDetached(const QStringList &sources, const QString &destDir)
{
    if (sources.isEmpty() || destDir.isEmpty()) return false;
    QStringList args;
    args << "-c"
         << "dst=\"$1\"; shift; cp -a -t \"$dst\" -- \"$@\" && notify-send 'Arento Verkenner' 'Achtergrondkopie voltooid.'"
         << "--" << destDir;
    args << sources;
    return QProcess::startDetached("sh", args);
}

QPair<QString, QStringList> buildArchiveCommand(const ArchiveCompressOptions &opts)
{
    if (opts.sources.isEmpty() || opts.outputPath.isEmpty())
        return {};

    const int lvl = static_cast<int>(opts.level);
    if (opts.format == ArchiveFormat::SevenZip) {
        QStringList args;
        args << "a" << QString("-mx=%1").arg(lvl);
        if (!opts.password.isEmpty())
            args << ("-p" + opts.password) << "-mhe=on";
        if (!opts.splitVolume.isEmpty())
            args << ("-v" + opts.splitVolume);
        args << "--" << opts.outputPath;
        args << opts.sources;
        return {"7z", args};
    }
    if (opts.format == ArchiveFormat::Zip) {
        QStringList args;
        args << "-r" << QString("-%1").arg(lvl);
        if (!opts.password.isEmpty())
            args << "-P" << opts.password;
        if (!opts.splitVolume.isEmpty())
            args << "-s" << opts.splitVolume;
        args << "--" << opts.outputPath;
        args << opts.sources;
        return {"zip", args};
    }
    if (opts.format == ArchiveFormat::TarZst) {
        QStringList args;
        args << "--force-local" << "--zstd" << "-cf" << opts.outputPath << "--";
        args << opts.sources;
        return {"tar", args};
    }
    // TarGz
    QStringList args;
    args << "--force-local" << "-czf" << opts.outputPath << "--";
    args << opts.sources;
    return {"tar", args};
}

Daemon &Daemon::instance()
{
    static Daemon d;
    return d;
}

int Daemon::enqueueJob(const QString &label)
{
    DaemonJob j;
    j.jobId = m_nextId++;
    j.label = label;
    m_jobs.append(j);
    return j.jobId;
}

void Daemon::updateJob(int jobId, int percent, double mbps)
{
    for (auto &j : m_jobs) {
        if (j.jobId == jobId) {
            j.percent = qBound(0, percent, 100);
            j.mbps = mbps;
            return;
        }
    }
}

void Daemon::setJobPaused(int jobId, bool paused)
{
    for (auto &j : m_jobs) {
        if (j.jobId == jobId) { j.paused = paused; return; }
    }
}

void Daemon::finishJob(int jobId)
{
    for (auto &j : m_jobs) {
        if (j.jobId == jobId) { j.percent = 100; j.completed = true; return; }
    }
}

} // namespace FileOps

ArchiveCompressDialog::ArchiveCompressDialog(const QStringList &sources, const QString &defaultOutDir,
                                             bool dark, QWidget *parent)
    : QDialog(parent)
    , m_sources(sources)
    , m_defaultDir(defaultOutDir)
{
    setWindowTitle("Comprimeren naar archief (24H2)");
    setFixedWidth(430);
    Q_UNUSED(dark);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(10);

    auto *form = new QFormLayout();
    const QString baseName = sources.isEmpty() ? QStringLiteral("Archief")
                                               : ExplorerExtras::archiveBaseName(sources.first());
    m_nameEdit = new QLineEdit(baseName, this);
    m_fmtBox = new QComboBox(this);
    m_fmtBox->addItems({"7-Zip (.7z)", "ZIP (.zip)", "TAR.GZ (.tar.gz)", "TAR.ZST (.tar.zst)"});
    m_lvlBox = new QComboBox(this);
    m_lvlBox->addItems({"Geen (Opslaan)", "Snel", "Normaal", "Ultra"});
    m_lvlBox->setCurrentIndex(2);
    m_passEdit = new QLineEdit(this);
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setPlaceholderText("Optioneel wachtwoord (.7z / .zip)");
    m_splitBox = new QComboBox(this);
    m_splitBox->addItems({"Geen splitsing", "100m", "700m", "4g"});

    form->addRow("Archiefnaam:", m_nameEdit);
    form->addRow("Formaat:", m_fmtBox);
    form->addRow("Compressieniveau:", m_lvlBox);
    form->addRow("Versleuteling:", m_passEdit);
    form->addRow("Gesplitste volumes:", m_splitBox);
    vl->addLayout(form);

    auto syncFormatCaps = [this](int fi) {
        const bool supportsEncAndSplit = (fi == 0 || fi == 1); // .7z and .zip only
        m_passEdit->setEnabled(supportsEncAndSplit);
        m_splitBox->setEnabled(supportsEncAndSplit);
        if (!supportsEncAndSplit) {
            m_passEdit->clear();
            m_passEdit->setPlaceholderText("Niet ondersteund voor TAR — kies .7z of .zip voor versleuteling");
            m_splitBox->setCurrentIndex(0);
        } else {
            m_passEdit->setPlaceholderText("Optioneel wachtwoord (.7z / .zip)");
        }
    };
    connect(m_fmtBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, syncFormatCaps);
    syncFormatCaps(m_fmtBox->currentIndex());

    auto *row = new QHBoxLayout;
    row->addStretch();
    auto *ok = new QPushButton("Comprimeren", this);
    auto *cancel = new QPushButton("Annuleren", this);
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    row->addWidget(ok);
    row->addWidget(cancel);
    vl->addLayout(row);
}

FileOps::ArchiveCompressOptions ArchiveCompressDialog::options() const
{
    FileOps::ArchiveCompressOptions o;
    o.sources = m_sources;
    const int fi = m_fmtBox->currentIndex();
    QString ext = ".7z";
    if (fi == 0) { o.format = FileOps::ArchiveFormat::SevenZip; ext = ".7z"; }
    else if (fi == 1) { o.format = FileOps::ArchiveFormat::Zip; ext = ".zip"; }
    else if (fi == 2) { o.format = FileOps::ArchiveFormat::TarGz; ext = ".tar.gz"; }
    else { o.format = FileOps::ArchiveFormat::TarZst; ext = ".tar.zst"; }

    const int li = m_lvlBox->currentIndex();
    if (li == 0) o.level = FileOps::CompressionLevel::Store;
    else if (li == 1) o.level = FileOps::CompressionLevel::Fast;
    else if (li == 2) o.level = FileOps::CompressionLevel::Normal;
    else o.level = FileOps::CompressionLevel::Ultra;

    if (o.format == FileOps::ArchiveFormat::SevenZip || o.format == FileOps::ArchiveFormat::Zip) {
        o.password = m_passEdit->text();
        if (m_splitBox->currentIndex() > 0)
            o.splitVolume = m_splitBox->currentText();
    }

    QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) name = "Archief";
    o.outputPath = QDir(m_defaultDir).filePath(name + ext);
    return o;
}
