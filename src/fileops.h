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
}
