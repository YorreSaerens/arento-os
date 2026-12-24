#pragma once
#include <QDialog>
#include <QStringList>
#include <QVector>

#include <QPair>
#include <QList>
#include <QElapsedTimer>
#include <QFileDevice>
#include <QMutex>
#include <QPointer>
#include <QWaitCondition>
#include <atomic>
#include <functional>

class QLabel;
class QProgressBar;
class QPushButton;
class QThread;
class QTimer;
class SpeedSparkline;

struct FileOpResult {
    bool completed = false;
    bool cancelled = false;
    int processedCount = 0;
    int skippedCount = 0;
    QList<QPair<QString, QString>> movedPairs; // (src, dst) for Ctrl+Z undo / Trash restore
    // Emptied source folders removed after a merge, children first, with the permissions they had
    // (undo re-creates them)
    QList<QPair<QString, QFileDevice::Permissions>> removedDirs;
    QStringList createdPaths;                  // top-level destinations that were written
    QStringList errors;
};

namespace FileOps {

enum class ConflictChoice { Ask, Replace, Skip, KeepBoth };

// Windows-style "Beide behouden" name: "naam.ext" -> "naam (2).ext", "naam (2).ext" -> "naam (3).ext".
// Folders (isDir) never get their name split at a dot. `exists` defaults to the real filesystem.
QString uniqueConflictName(const QString &dstPath, bool isDir = false,
                           const std::function<bool(const QString &)> &exists = {});

// Copy into the same folder: "naam.ext" -> "naam - Kopie.ext" (then " (2)" etc. when taken).
QString copyNameInSameFolder(const QString &srcPath, bool isDir = false,
                             const std::function<bool(const QString &)> &exists = {});

// Drag & drop rule (Explorer): copy by default, Shift = move, Ctrl forces copy.
// sameDrive: what a drag without a key does, move (like Windows) or copy
Qt::DropAction dropActionForModifiers(Qt::KeyboardModifiers mods, bool sameDrive = false);
bool onSameDrive(const QStringList &paths, const QString &targetDir);

// freedesktop.org Trash spec: original location from a .trashinfo file ("Path=" key,
// percent-encoded; relative paths are relative to the directory containing the trash dir).
QString trashInfoOriginalPath(const QString &trashInfoContent, const QString &trashDir,
                              bool *rejected = nullptr);

// True when `path` lies (at any depth) inside `dir`. Symlinked parents are resolved, but `path`
// itself is not followed: a symlink inside the Trash is a trashed item.
bool isInsideDir(const QString &path, const QString &dir);

// Move for Undo/Redo: never replaces an existing file or symlink. A case-only rename of the
// same directory entry (case-insensitive volumes) is allowed.
bool movePathNoClobber(const QString &from, const QString &to);

// Per-volume trash directories (freedesktop spec): the existing "files" directories of
// $topdir/.Trash/$uid (only when .Trash is a sticky, non-symlink directory) and $topdir/.Trash-$uid.
// Only trash directories that pass isOwnTrashFilesDir() are returned.
QStringList volumeTrashFilesDirs(const QString &mountPoint, unsigned uid);
// True when the trash directory, its "files" and (if present) its "info" are real directories owned
// by `uid`: on a shared volume another user can prepare a look-alike whose .trashinfo files would
// choose where "Terugzetten" writes.
bool isOwnTrashFilesDir(const QString &filesDir, unsigned uid);
// The "info" directory belonging to a trash "files" directory (its sibling).
QString trashInfoDirForFiles(const QString &filesDir);
// The directory to pass as `trashDir` to trashInfoOriginalPath() for a "files" directory.
QString trashRootForFiles(const QString &filesDir);
// True when `dir` is <top>/.Trash-<uid>/files or <top>/.Trash/<uid>/files for this uid (path shape only).
bool isVolumeTrashFilesDir(const QString &dir, unsigned uid);

// "ongeveer 1 minuut en 5 seconden"-style remaining-time label.
QString formatRemainingTime(qint64 seconds);
QString formatBytes(qint64 bytes);

} // namespace FileOps

// Background worker that performs the actual copy/move on a QThread (UI never blocks)
class FileOpWorker : public QObject
{
    Q_OBJECT
public:
    using ConflictResolver = std::function<FileOps::ConflictChoice(const QString &src, const QString &dst, bool &applyToAll)>;

    FileOpWorker(const QList<QPair<QString, QString>> &items, bool move);

    void setConflictPolicy(FileOps::ConflictChoice c) { m_policy = c; }
    // Resolver is invoked (blocking) in the thread of `context` (the GUI thread)
    void setConflictResolver(QObject *context, ConflictResolver resolver)
    {
        m_resolverContext = context;
        m_resolver = std::move(resolver);
    }
    FileOpResult result() const { return m_result; }

    std::atomic<bool> paused{false};
    std::atomic<bool> cancelled{false};

public slots:
    void run();

signals:
    void progress(qint64 bytesDone, qint64 bytesTotal, const QString &currentName, int filesDone, int filesTotal);
    void finished();

private:
    bool processItem(const QString &src, QString &dst);
    // `createdDst` is set when this call itself created `dst` (only then may a rollback delete it)
    bool transferItem(const QString &src, const QString &dst, bool mergeIntoExistingDir, bool &createdDst);
    bool copyFile(const QString &src, const QString &dst, bool &createdDst);
    FileOps::ConflictChoice askConflict(const QString &src, const QString &dst);
    void scan(const QString &path, qint64 &bytes, int &files) const;
    qint64 sizeOf(const QString &path, int *files = nullptr) const;
    void reportProgress(bool force = false);
    bool waitWhilePaused();

    QList<QPair<QString, QString>> m_items;
    bool m_move = false;
    FileOps::ConflictChoice m_policy = FileOps::ConflictChoice::Ask;
    QObject *m_resolverContext = nullptr;
    ConflictResolver m_resolver;
    FileOpResult m_result;
    qint64 m_bytesDone = 0;
    qint64 m_bytesTotal = 1;
    int m_filesDone = 0;
    int m_filesTotal = 0;
    QString m_currentName;
    QElapsedTimer m_emitTimer;
};

// Windows 11 "Bestanden vervangen of overslaan" dialog
class FileConflictDialog : public QDialog
{
    Q_OBJECT
public:
    FileConflictDialog(const QString &src, const QString &dst, bool dark, QWidget *parent = nullptr);
    FileOps::ConflictChoice choice() const { return m_choice; }
    bool applyToAll() const;

private:
    FileOps::ConflictChoice m_choice = FileOps::ConflictChoice::Skip;
    class QCheckBox *m_applyAll = nullptr;
};

// Windows 11 copy/move progress dialog: progress, current file, speed, remaining time,
// Pause / Annuleren, per-file conflict handling. Work runs on a QThread.
class FileOpProgressDialog : public QDialog
{
    Q_OBJECT
public:
    // Copy/move `sources` into `destDir` (keeps file names)
    FileOpProgressDialog(const QStringList &sources, const QString &destDir,
                         bool moveOp, bool dark, QWidget *parent = nullptr);
    // Explicit (source, destination path) pairs, e.g. Prullenbak -> original location
    FileOpProgressDialog(const QList<QPair<QString, QString>> &items,
                         bool moveOp, bool dark, QWidget *parent = nullptr);
    ~FileOpProgressDialog() override;

    void setConflictPolicy(FileOps::ConflictChoice c) { m_policy = c; }
    void setOperationVerb(const QString &verb) { m_verb = verb; }
    void setShowDelayMs(int ms) { m_showDelayMs = ms; }

    void start();               // asynchronous; emits operationFinished()
    FileOpResult runOperation(); // convenience: start() + wait (events keep flowing)
    FileOpResult result() const { return m_result; }
    bool isRunning() const { return m_running; }

signals:
    void operationFinished();

protected:
    void reject() override;
    void closeEvent(QCloseEvent *event) override;

private:
    void buildUi();
    void onProgress(qint64 done, qint64 total, const QString &name, int filesDone, int filesTotal);
    void onWorkerFinished();
    void togglePause();
    void cancel();
    FileOps::ConflictChoice askConflictOnGui(const QString &src, const QString &dst, bool &applyAll);
    void showConflictDialog(const QString &src, const QString &dst);

    QList<QPair<QString, QString>> m_items;
    QString m_destLabel;
    QString m_verb;
    bool m_move = false;
    bool m_dark = false;
    bool m_running = false;
    bool m_finished = false;
    std::atomic<bool> m_destroying{false};
    int m_showDelayMs = 400;
    int m_daemonJob = 0;
    FileOps::ConflictChoice m_policy = FileOps::ConflictChoice::Ask;
    FileOpResult m_result;

    QMutex m_conflictMutex;
    QWaitCondition m_conflictCond;
    bool m_conflictAnswered = false;
    FileOps::ConflictChoice m_conflictChoice = FileOps::ConflictChoice::Skip;
    bool m_conflictApplyAll = false;
    QPointer<FileConflictDialog> m_activeConflictDlg;

    QThread *m_thread = nullptr;
    FileOpWorker *m_worker = nullptr;
    QTimer *m_showTimer = nullptr;
    QElapsedTimer m_clock;
    QList<QPair<qint64, qint64>> m_samples; // (msecs, bytesDone) sliding window
    qint64 m_lastSparkMs = 0;

    QLabel *m_titleLbl = nullptr;
    QLabel *m_fileLbl = nullptr;
    QLabel *m_speedLbl = nullptr;
    QLabel *m_etaLbl = nullptr;
    QLabel *m_itemsLbl = nullptr;
    QProgressBar *m_bar = nullptr;
    SpeedSparkline *m_spark = nullptr;
    QPushButton *m_pauseBtn = nullptr;
    QPushButton *m_cancelBtn = nullptr;
};

namespace FileOps {
// Detached background copy that survives Explorer closing and notifies via D-Bus when finished
bool copyDetached(const QStringList &sources, const QString &destDir);

// Windows 11 24H2 Native Archive Compression Options (7z, zip, tar.gz, tar.zst)
enum class ArchiveFormat { Zip, SevenZip, TarGz, TarZst };
enum class CompressionLevel { Store = 0, Fast = 1, Normal = 5, Ultra = 9 };

struct ArchiveCompressOptions {
    QStringList sources;
    QString outputPath;
    ArchiveFormat format = ArchiveFormat::SevenZip;
    CompressionLevel level = CompressionLevel::Normal;
    QString password;       // Optional password encryption (.7z / .zip)
    QString splitVolume;    // Optional split size e.g. "100m", "700m", "4g"
};

// Pure command builder (program + args) for 7z / zip / tar — unit-testable headless
QPair<QString, QStringList> buildArchiveCommand(const ArchiveCompressOptions &opts);

// Unified background file-ops daemon registry (arento-fileopsd)
struct DaemonJob {
    int jobId = 0;
    QString label;
    int percent = 0;
    double mbps = 0.0;
    bool paused = false;
    bool completed = false;
};

class Daemon : public QObject
{
    Q_OBJECT
public:
    static Daemon &instance();
    int enqueueJob(const QString &label);
    void updateJob(int jobId, int percent, double mbps);
    void setJobPaused(int jobId, bool paused);
    void finishJob(int jobId);
    QList<DaemonJob> jobs() const { return m_jobs; }
    void clearForTests() { m_jobs.clear(); m_nextId = 1; }

private:
    explicit Daemon(QObject *parent = nullptr) : QObject(parent) {}
    QList<DaemonJob> m_jobs;
    int m_nextId = 1;
};
} // namespace FileOps

// Interactive 24H2 7-Zip / ZIP / TAR Compression Options Dialog
class ArchiveCompressDialog : public QDialog
{
    Q_OBJECT
public:
    explicit ArchiveCompressDialog(const QStringList &sources, const QString &defaultOutDir,
                                   bool dark, QWidget *parent = nullptr);
    FileOps::ArchiveCompressOptions options() const;

private:
    QStringList m_sources;
    QString m_defaultDir;
    class QLineEdit *m_nameEdit = nullptr;
    class QComboBox *m_fmtBox = nullptr;
    class QComboBox *m_lvlBox = nullptr;
    class QLineEdit *m_passEdit = nullptr;
    class QComboBox *m_splitBox = nullptr;
};
