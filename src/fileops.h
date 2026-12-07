#pragma once
#include <QDialog>
#include <QStringList>
#include <QVector>

class QLabel;
class QProgressBar;
class QPushButton;
class SpeedSparkline;

struct FileOpResult {
    bool completed = false;
    bool cancelled = false;
    int processedCount = 0;
    QList<QPair<QString, QString>> movedPairs; // (src, dst) for Ctrl+Z undo
};

class FileOpProgressDialog : public QDialog
{
    Q_OBJECT
public:
    enum ConflictChoice {
        Ask,
        Replace,
        Skip,
        KeepBoth
    };

    explicit FileOpProgressDialog(const QStringList &sources, const QString &destDir,
                                  bool moveOp, bool dark, QWidget *parent = nullptr);

    FileOpResult runOperation();

private:
    bool copyFileChunked(const QString &src, const QString &dst, qint64 &bytesDone, qint64 totalBytes);
    bool copyPathRecursive(const QString &src, const QString &dst, qint64 &bytesDone, qint64 totalBytes);
    qint64 computeTotalBytes(const QStringList &paths) const;
    QString resolveConflict(const QString &src, const QString &dst, bool &skipFile);

    QStringList m_sources;
    QString m_destDir;
    bool m_move = false;
    bool m_dark = false;
    bool m_paused = false;
    bool m_cancelled = false;
    ConflictChoice m_defaultConflict = Ask;

    QLabel *m_titleLbl = nullptr;
    QLabel *m_fileLbl = nullptr;
    QLabel *m_speedLbl = nullptr;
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
