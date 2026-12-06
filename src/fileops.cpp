#include "fileops.h"
#include <QProcess>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QCheckBox>
#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QPainter>
#include <QPainterPath>
#include <QThread>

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

FileOpProgressDialog::FileOpProgressDialog(const QStringList &sources, const QString &destDir,
                                           bool moveOp, bool dark, QWidget *parent)
    : QDialog(parent)
    , m_sources(sources)
    , m_destDir(destDir)
    , m_move(moveOp)
    , m_dark(dark)
{
    setWindowTitle(moveOp ? "Bestanden verplaatsen" : "Bestanden kopiëren");
    setFixedSize(440, 238);
    setModal(true);

    setStyleSheet(dark
        ? "QDialog { background: #1e1e22; color: #f3f3f3; }"
          "QLabel { color: #f3f3f3; background: transparent; }"
          "QProgressBar { background: #2d2d34; border: none; border-radius: 5px; height: 10px; }"
          "QProgressBar::chunk { background: #0078d4; border-radius: 5px; }"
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
    vl->setSpacing(10);

    m_titleLbl = new QLabel(
        QString("<b>%1 van %2 item(s) naar %3</b>")
            .arg(moveOp ? "Verplaatsen" : "Kopiëren")
            .arg(sources.size())
            .arg(QFileInfo(destDir).fileName().isEmpty() ? destDir : QFileInfo(destDir).fileName()),
        this);
    m_fileLbl = new QLabel("Voorbereiden...", this);
    m_fileLbl->setStyleSheet(dark ? "font-size: 11px; color: #a1a1aa;" : "font-size: 11px; color: #52525b;");
    m_speedLbl = new QLabel("Snelheid: 0,0 MB/s  •  0%", this);
    m_speedLbl->setStyleSheet("font-size: 12px; font-weight: bold;");

    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 100);
    m_bar->setTextVisible(false);

    m_spark = new SpeedSparkline(dark, this);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_pauseBtn = new QPushButton("Pauzeren", this);
    m_cancelBtn = new QPushButton("Annuleren", this);
    connect(m_pauseBtn, &QPushButton::clicked, this, [this] {
        m_paused = !m_paused;
        m_pauseBtn->setText(m_paused ? "Hervatten" : "Pauzeren");
    });
    connect(m_cancelBtn, &QPushButton::clicked, this, [this] {
        m_cancelled = true;
    });
    btnRow->addWidget(m_pauseBtn);
    btnRow->addWidget(m_cancelBtn);

    vl->addWidget(m_titleLbl);
    vl->addWidget(m_fileLbl);
    vl->addWidget(m_speedLbl);
    vl->addWidget(m_bar);
    vl->addWidget(m_spark);
    vl->addLayout(btnRow);
}

qint64 FileOpProgressDialog::computeTotalBytes(const QStringList &paths) const
{
    qint64 total = 0;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        if (fi.isDir() && !fi.isSymLink()) {
            const auto entries = QDir(p).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
            QStringList sub;
            for (const auto &e : entries) sub << e.absoluteFilePath();
            total += computeTotalBytes(sub);
        } else {
            total += qMax<qint64>(1, fi.size());
        }
    }
    return qMax<qint64>(1, total);
}

QString FileOpProgressDialog::resolveConflict(const QString &src, const QString &dst, bool &skipFile)
{
    skipFile = false;
    if (!QFileInfo::exists(dst))
        return dst;

    ConflictChoice choice = m_defaultConflict;
    if (choice == Ask) {
        QDialog cdlg(this);
        cdlg.setWindowTitle("Bestandsconflict");
        cdlg.setFixedWidth(400);
        auto *vl = new QVBoxLayout(&cdlg);
        vl->setContentsMargins(18, 16, 18, 16);
        vl->setSpacing(10);
        auto *msg = new QLabel(
            QString("<b>%1</b> bestaat al in de doelmap.<br>Wat wil je doen?")
                .arg(QFileInfo(dst).fileName()), &cdlg);
        msg->setWordWrap(true);
        vl->addWidget(msg);

        auto *applyAll = new QCheckBox("Dit toepassen op alle volgende conflicten", &cdlg);
        vl->addWidget(applyAll);

        auto *btnRep = new QPushButton("Bestand in doelmap vervangen", &cdlg);
        auto *btnSkip = new QPushButton("Dit bestand overslaan", &cdlg);
        auto *btnBoth = new QPushButton("Beide bestanden behouden (hernoemen)", &cdlg);
        vl->addWidget(btnRep);
        vl->addWidget(btnSkip);
        vl->addWidget(btnBoth);

        ConflictChoice picked = Skip;
        connect(btnRep, &QPushButton::clicked, &cdlg, [&] { picked = Replace; cdlg.accept(); });
        connect(btnSkip, &QPushButton::clicked, &cdlg, [&] { picked = Skip; cdlg.accept(); });
        connect(btnBoth, &QPushButton::clicked, &cdlg, [&] { picked = KeepBoth; cdlg.accept(); });
        cdlg.exec();

        choice = picked;
        if (applyAll->isChecked())
            m_defaultConflict = choice;
    }

    if (choice == Skip) {
        skipFile = true;
        return dst;
    }
    if (choice == Replace) {
        if (QFileInfo(dst).isDir()) QDir(dst).removeRecursively();
        else QFile::remove(dst);
        return dst;
    }
    // KeepBoth: generate unique name
    const QFileInfo fi(dst);
    const QString base = fi.completeBaseName();
    const QString ext = fi.suffix().isEmpty() ? QString() : "." + fi.suffix();
    int n = 2;
    QString candidate;
    do {
        candidate = QDir(fi.absolutePath()).filePath(QString("%1 (%2)%3").arg(base).arg(n++).arg(ext));
    } while (QFileInfo::exists(candidate) && candidate != src);
    return candidate;
}

bool FileOpProgressDialog::copyFileChunked(const QString &src, const QString &dst,
                                           qint64 &bytesDone, qint64 totalBytes)
{
    QFile in(src);
    QFile out(dst);
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;

    QElapsedTimer timer;
    timer.start();
    qint64 windowBytes = 0;
    constexpr qint64 kChunk = 256 * 1024;
    QByteArray buf;
    buf.resize(kChunk);

    while (!in.atEnd()) {
        while (m_paused && !m_cancelled) {
            QApplication::processEvents();
            QThread::msleep(30);
        }
        if (m_cancelled) {
            out.close();
            QFile::remove(dst);
            return false;
        }
        const qint64 rd = in.read(buf.data(), kChunk);
        if (rd < 0) {
            out.close();
            QFile::remove(dst);
            return false;
        }
        if (rd == 0) break;
        if (out.write(buf.constData(), rd) != rd) {
            out.close();
            QFile::remove(dst);
            return false;
        }
        bytesDone += rd;
        windowBytes += rd;

        const qint64 elapsedMs = timer.elapsed();
        if (elapsedMs >= 60 || in.atEnd()) {
            const double mbps = (windowBytes / (1024.0 * 1024.0)) / qMax(0.01, elapsedMs / 1000.0);
            const int pct = qBound(0, int((bytesDone * 100) / qMax<qint64>(1, totalBytes)), 100);
            m_bar->setValue(pct);
            m_speedLbl->setText(QString("Snelheid: %1 MB/s  •  %2%").arg(mbps, 0, 'f', 1).arg(pct));
            m_spark->pushSample(mbps);
            timer.restart();
            windowBytes = 0;
            QApplication::processEvents();
        }
    }
    if (in.error() != QFileDevice::NoError || !out.flush() || out.error() != QFileDevice::NoError) {
        out.close();
        QFile::remove(dst);
        return false;
    }
    out.close();
    return out.error() == QFileDevice::NoError;
}

bool FileOpProgressDialog::copyPathRecursive(const QString &src, const QString &dst,
                                             qint64 &bytesDone, qint64 totalBytes)
{
    const QFileInfo fi(src);
    m_fileLbl->setText(fi.fileName());
    QApplication::processEvents();

    if (fi.isDir() && !fi.isSymLink()) {
        QDir().mkpath(dst);
        const auto entries = QDir(src).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        bool ok = true;
        for (const auto &e : entries) {
            if (m_cancelled) return false;
            ok = copyPathRecursive(e.absoluteFilePath(), QDir(dst).filePath(e.fileName()), bytesDone, totalBytes) && ok;
        }
        return ok;
    }
    return copyFileChunked(src, dst, bytesDone, totalBytes);
}

FileOpResult FileOpProgressDialog::runOperation()
{
    FileOpResult res;
    const qint64 totalBytes = computeTotalBytes(m_sources);
    qint64 bytesDone = 0;

    // Show dialog for multi-file or larger operations (> 512 KB)
    const bool showUi = (totalBytes > 512 * 1024 || m_sources.size() > 3);
    if (showUi) {
        show();
        QApplication::processEvents();
    }

    for (const QString &src : m_sources) {
        if (m_cancelled) break;
        const QFileInfo fi(src);
        QString dst = QDir(m_destDir).filePath(fi.fileName());

        // Prevent moving/copying a directory into itself or any of its descendants
        const QString srcCanon = fi.canonicalFilePath();
        const QString destDirCanon = QFileInfo(m_destDir).canonicalFilePath();
        if (fi.isDir() && !srcCanon.isEmpty() && !destDirCanon.isEmpty()
            && (destDirCanon == srcCanon || destDirCanon.startsWith(srcCanon + "/"))) {
            continue;
        }
        if (dst == src) {
            if (m_move) continue; // Moving onto exact same path is a safe no-op
            // Copying into same directory -> auto "Kopie van ..."
            dst = QDir(m_destDir).filePath("Kopie van " + fi.fileName());
        }
        bool skip = false;
        if (QFileInfo::exists(dst)) {
            dst = resolveConflict(src, dst, skip);
            if (skip) continue;
        }

        bool ok = false;
        if (m_move) {
            // Try fast same-filesystem rename first; fall back to chunked copy + remove
            if (QFile::rename(src, dst)) {
                ok = true;
                bytesDone += qMax<qint64>(1, fi.size());
                m_bar->setValue(qBound(0, int((bytesDone * 100) / totalBytes), 100));
            } else {
                ok = copyPathRecursive(src, dst, bytesDone, totalBytes);
                if (ok) {
                    if (fi.isDir()) QDir(src).removeRecursively();
                    else QFile::remove(src);
                }
            }
            if (ok) res.movedPairs.append({src, dst});
        } else {
            ok = copyPathRecursive(src, dst, bytesDone, totalBytes);
        }
        if (ok) ++res.processedCount;
    }

    res.cancelled = m_cancelled;
    res.completed = !m_cancelled;
    close();
    return res;
}

namespace FileOps {

bool copyDetached(const QStringList &sources, const QString &destDir)
{
    if (sources.isEmpty() || destDir.isEmpty()) return false;
    QStringList quoted;
    for (const QString &s : sources) {
        QString q = s;
        q.replace('\'', "'\\''");
        quoted << ("'" + q + "'");
    }
    QString dst = destDir;
    dst.replace('\'', "'\\''");
    const QString script = QString("cp -a %1 '%2' && notify-send 'Arento Verkenner' 'Achtergrondkopie voltooid.'")
        .arg(quoted.join(' '), dst);
    return QProcess::startDetached("sh", {"-c", script});
}

} // namespace FileOps
