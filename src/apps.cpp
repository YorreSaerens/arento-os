#include "apps.h"
#include "shellextras.h"
#include "displaybackend.h"
#include "hardware.h"
#include "icons.h"
#include "accessibility.h"
#include "security.h"
#include "sysbackends.h"
#include "printhelper.h"
#include "startmenu.h"
#include "useraccount.h"
#include "asyncproc.h"
#include "appconnect.h"
#include "appextras.h"
#include "hardwarepro.h"
#include "proapps2.h"
#include <QShortcut>
#include <QKeySequence>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QListWidget>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QFileDialog>
#include <QCompleter>
#include <QFileSystemModel>
#include <QCheckBox>
#include "acrylic.h"
#include <QColorDialog>
#include <QInputDialog>
#include <QPainter>
#include <QCloseEvent>
#include <QMouseEvent>
#include <QScreen>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSettings>
#include <QProcess>
#include <QFile>
#include <QDateTime>
#include <QLocale>
#include <QWindow>
#include <pwd.h>
#include <unistd.h>
#include <QProcess>
#include <QDateTime>
#include <QTimeZone>
#include <QTransform>
#include <QApplication>
#include <QToolButton>
#include <QMenu>
#include <QAction>
#include <QPropertyAnimation>
#include <QEasingCurve>
#include <QKeyEvent>
#include <QWheelEvent>
#include <QResizeEvent>
#include <QImage>
#include <QPalette>
#include <QTime>
#include "fluentfont.h"
#include "theme.h"
#include "appprocess.h"
#include <QMenuBar>
#include <QMessageBox>
#include <QClipboard>
#include <QTimeEdit>
#include <QButtonGroup>
#include <QActionGroup>
#include <QDialogButtonBox>
#include <QPainterPath>
#include <QFrame>
#include <QSignalBlocker>
#include <QAbstractButton>
#include <QMetaMethod>
#include <QHash>
#include <QSaveFile>
#include <QImageReader>
#include <QMouseEvent>
#include <QPointer>
#include "asynctask.h"
#include "soundeffects.h"
#include <QImageWriter>
#include "fileops.h"
#include <QtMath>
#include <cmath>
#include <QMimeData>
#include <QPolygonF>
#include <functional>
#include <memory>

// ============================================================================
// Shared Windows 11 glyph helpers (Foto's, Paint, Klok)
// ============================================================================
namespace {

const char *const kPhotoEmptyText = "Kies … > Openen om een afbeelding te bekijken.";

// Dark flag of the nearest themed app ancestor (stored by retintGlyphs()).
bool appIsDark(const QWidget *w)
{
    for (; w; w = w->parentWidget()) {
        const QVariant v = w->property("arentoDark");
        if (v.isValid())
            return v.toBool();
    }
    return false;
}

QColor glyphInk(bool dark, bool onAccent)
{
    if (onAccent)
        return dark ? QColor("#000000") : QColor("#ffffff");
    return dark ? QColor("#ffffff") : QColor("#1a1a1a");
}

// Thin-line Fluent-style glyphs the icon font does not provide. Null if unknown.
QIcon drawnGlyph(const QString &key, int size, const QColor &ink)
{
    QPixmap pm(size * 2, size * 2);
    pm.setDevicePixelRatio(2.0);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal s = size;
    QPen pen(ink, qMax(1.2, s * 0.075), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    auto P = [s](qreal px, qreal py) { return QPointF(s * px, s * py); };
    auto R = [s](qreal rx, qreal ry, qreal rw, qreal rh) { return QRectF(s * rx, s * ry, s * rw, s * rh); };
    bool known = true;
    if (key == "heart" || key == "heart_filled") {
        QPainterPath path;
        path.moveTo(P(0.50, 0.84));
        path.cubicTo(P(0.12, 0.58), P(0.08, 0.36), P(0.20, 0.24));
        path.cubicTo(P(0.32, 0.12), P(0.46, 0.18), P(0.50, 0.30));
        path.cubicTo(P(0.54, 0.18), P(0.68, 0.12), P(0.80, 0.24));
        path.cubicTo(P(0.92, 0.36), P(0.88, 0.58), P(0.50, 0.84));
        if (key == "heart_filled")
            p.setBrush(ink);
        p.drawPath(path);
    } else if (key == "resize") {
        p.drawRect(R(0.12, 0.40, 0.48, 0.48));
        p.drawLine(P(0.46, 0.54), P(0.86, 0.14));
        p.drawPolyline(QPolygonF(QList<QPointF>{P(0.60, 0.14), P(0.86, 0.14), P(0.86, 0.40)}));
    } else if (key == "pencil") {
        p.drawPolygon(QPolygonF(QList<QPointF>{P(0.16, 0.84), P(0.22, 0.62), P(0.68, 0.16), P(0.84, 0.32), P(0.38, 0.78)}));
        p.drawLine(P(0.60, 0.24), P(0.76, 0.40));
    } else if (key == "fill") {
        p.drawPolygon(QPolygonF(QList<QPointF>{P(0.12, 0.48), P(0.42, 0.18), P(0.72, 0.48), P(0.42, 0.78)}));
        p.drawLine(P(0.28, 0.32), P(0.28, 0.08));
        p.setBrush(ink);
        p.drawEllipse(R(0.76, 0.58, 0.14, 0.20));
    } else if (key == "eraser") {
        p.drawPolygon(QPolygonF(QList<QPointF>{P(0.12, 0.62), P(0.50, 0.22), P(0.86, 0.54), P(0.52, 0.86), P(0.34, 0.86)}));
        p.drawLine(P(0.30, 0.42), P(0.66, 0.76));
    } else if (key == "picker") {
        p.drawLine(P(0.16, 0.84), P(0.56, 0.44));
        p.drawLine(P(0.44, 0.34), P(0.66, 0.56));
        QPen thick = pen;
        thick.setWidthF(s * 0.18);
        p.setPen(thick);
        p.drawLine(P(0.62, 0.38), P(0.78, 0.22));
    } else if (key == "line") {
        p.drawLine(P(0.16, 0.84), P(0.84, 0.16));
    } else if (key == "rect") {
        p.drawRect(R(0.14, 0.24, 0.72, 0.52));
    } else if (key == "ellipse") {
        p.drawEllipse(R(0.12, 0.22, 0.76, 0.56));
    } else if (key == "zoom_in" || key == "zoom_out") {
        p.drawEllipse(R(0.12, 0.12, 0.56, 0.56));
        p.drawLine(P(0.60, 0.60), P(0.88, 0.88));
        p.drawLine(P(0.28, 0.40), P(0.52, 0.40));
        if (key == "zoom_in")
            p.drawLine(P(0.40, 0.28), P(0.40, 0.52));
    } else if (key == "linewidth") {
        for (int i = 0; i < 3; ++i) {
            QPen lp = pen;
            lp.setWidthF(s * (0.05 + 0.05 * i));
            p.setPen(lp);
            p.drawLine(P(0.16, 0.24 + 0.25 * i), P(0.84, 0.24 + 0.25 * i));
        }
    } else if (key == "timer") {
        p.drawLine(P(0.24, 0.12), P(0.76, 0.12));
        p.drawLine(P(0.24, 0.88), P(0.76, 0.88));
        p.drawPolyline(QPolygonF(QList<QPointF>{P(0.30, 0.12), P(0.30, 0.28), P(0.50, 0.50), P(0.30, 0.72), P(0.30, 0.88)}));
        p.drawPolyline(QPolygonF(QList<QPointF>{P(0.70, 0.12), P(0.70, 0.28), P(0.50, 0.50), P(0.70, 0.72), P(0.70, 0.88)}));
    } else if (key == "alarm") {
        p.drawEllipse(R(0.18, 0.22, 0.64, 0.64));
        p.drawLine(P(0.50, 0.54), P(0.50, 0.38));
        p.drawLine(P(0.50, 0.54), P(0.62, 0.60));
        p.drawLine(P(0.10, 0.24), P(0.24, 0.10));
        p.drawLine(P(0.90, 0.24), P(0.76, 0.10));
    } else if (key == "stopwatch") {
        p.drawEllipse(R(0.18, 0.24, 0.64, 0.64));
        p.drawLine(P(0.50, 0.56), P(0.50, 0.40));
        p.drawLine(P(0.40, 0.10), P(0.60, 0.10));
        p.drawLine(P(0.50, 0.10), P(0.50, 0.24));
        p.drawLine(P(0.78, 0.26), P(0.86, 0.18));
    } else if (key == "flag") {
        p.drawLine(P(0.24, 0.10), P(0.24, 0.90));
        p.drawPolygon(QPolygonF(QList<QPointF>{P(0.24, 0.14), P(0.80, 0.14), P(0.66, 0.32), P(0.80, 0.50), P(0.24, 0.50)}));
    } else {
        known = false;
    }
    p.end();
    return known ? QIcon(pm) : QIcon();
}

QIcon appGlyph(const QString &key, int size, const QColor &ink)
{
    const QIcon drawn = drawnGlyph(key, size, ink);
    return drawn.isNull() ? WinIcons::fluentGlyph(key, size, ink) : drawn;
}

void applyGlyph(QWidget *w, bool dark)
{
    const QString key = w->property("arentoGlyph").toString();
    if (key.isEmpty())
        return;
    const int size = w->property("arentoGlyphSize").toInt();
    const QIcon icon = appGlyph(key, size, glyphInk(dark, w->property("arentoGlyphOnAccent").toBool()));
    if (auto *b = qobject_cast<QAbstractButton *>(w)) {
        b->setIcon(icon);
        b->setIconSize(QSize(size, size));
    } else if (auto *l = qobject_cast<QLabel *>(w)) {
        l->setPixmap(icon.pixmap(size, size));
    }
}

// Tags a button/label with a glyph that retintGlyphs() redraws for light/dark.
void setGlyph(QWidget *w, const QString &key, int size, bool onAccent = false)
{
    w->setProperty("arentoGlyph", key);
    w->setProperty("arentoGlyphSize", size);
    w->setProperty("arentoGlyphOnAccent", onAccent);
    applyGlyph(w, appIsDark(w));
}

void retintGlyphs(QWidget *root, bool dark)
{
    root->setProperty("arentoDark", dark);
    const auto kids = root->findChildren<QWidget *>();
    for (QWidget *w : kids)
        applyGlyph(w, dark);
    root->update();
}

// Flat Windows 11 icon button (styled through the [iconBtn="true"] selector).
QToolButton *iconButton(QWidget *parent, const QString &glyph, const QString &tip, int size = 16)
{
    auto *b = new QToolButton(parent);
    b->setProperty("iconBtn", true);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    // Reachable with Tab (a mouse click does not take focus); the style sheets draw a focus ring.
    b->setFocusPolicy(Qt::TabFocus);
    b->setAutoRaise(true);
    setGlyph(b, glyph, size);
    return b;
}

// QFile::moveToTrash() can report success while the source stays behind (read-only folder) or
// while the .trashinfo restore metadata is cut short (disk full). It can also pick the trash
// folder of another volume, which Verkenner cannot show or restore. Verify all three and undo
// the move when one is wrong, so a photo is only gone from its folder when it can be restored.
enum class TrashResult {
    Trashed,
    Unchanged, // nothing moved, or the photo was put back
    Stranded,  // moved, but putting it back failed: *leftAt says where the photo is now
};
TrashResult moveToTrashVerified(const QString &path, QString *leftAt)
{
    const QFileInfo src(path);
    const QString absPath = QDir::cleanPath(src.absoluteFilePath());
    const QString canonPath = src.canonicalFilePath();
    // Identity of the original, read before the move (QFileInfo caches lazily).
    const qint64 srcSize = src.size();
    const QDateTime srcModified = src.lastModified();
    QString trashed;
    if (!QFile::moveToTrash(path, &trashed) || trashed.isEmpty())
        return TrashResult::Unchanged;
    const QFileInfo tfi(trashed);
    const QString trashDir = QFileInfo(tfi.absolutePath()).absolutePath(); // <trash>/files -> <trash>
    const QString infoPath = trashDir + QStringLiteral("/info/") + tfi.fileName() + QStringLiteral(".trashinfo");
    QString recorded;
    QFile info(infoPath);
    if (info.open(QIODevice::ReadOnly)) {
        recorded = FileOps::trashInfoOriginalPath(QString::fromUtf8(info.readAll()), trashDir);
        info.close();
    }
    const bool metaOk = !recorded.isEmpty() && (recorded == absPath || recorded == canonPath);
    // Only the home trash is shown (and restored) by Verkenner's Prullenbak.
    const QString homeTrash = QFileInfo(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                        + QStringLiteral("/Trash")).canonicalFilePath();
    const bool homeOk = !homeTrash.isEmpty() && QFileInfo(trashDir).canonicalFilePath() == homeTrash;
    // A file at the old path is only "left behind" when it is still the original; a new file
    // that took the name (e.g. a sync tool) must not cost us the trashed photo.
    const QFileInfo now(absPath);
    const bool sourceKept = now.exists() && now.size() == srcSize && now.lastModified() == srcModified;
    if (metaOk && homeOk && !sourceKept)
        return TrashResult::Trashed;
    if (!sourceKept) {
        // Metadata incomplete or a trash Arento cannot restore from: put the photo back first.
        // rename() refuses an occupied name, so the trash entry is kept in that case.
        if (!QFile::rename(trashed, absPath)) {
            *leftAt = trashed;
            return TrashResult::Stranded;
        }
    } else {
        // The source could not be removed: drop the extra copy/hard link in the Prullenbak.
        QFile::remove(trashed);
    }
    QFile::remove(infoPath);
    return TrashResult::Unchanged;
}

void addShortcut(QWidget *owner, const QKeySequence &seq, const std::function<void()> &fn)
{
    auto *sc = new QShortcut(seq, owner);
    sc->setContext(Qt::WidgetWithChildrenShortcut);
    QObject::connect(sc, &QShortcut::activated, owner, fn);
}

} // namespace

// ============================================================================
// 1. PhotoViewer (Windows 11 Foto's-app)
// ============================================================================
namespace {
// Pictures of a folder over the whole screen; a click, an arrow or Escape works like in Windows
class PhotoSlideshow : public QWidget
{
public:
    PhotoSlideshow(const QStringList &files, int index)
        : m_files(files), m_index(index)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setWindowTitle("Diavoorstelling");
        setCursor(Qt::BlankCursor);
        m_timer.setInterval(5000);
        connect(&m_timer, &QTimer::timeout, this, [this] { step(1); });
        m_timer.start();
        load();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
        if (m_image.isNull())
            return;
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QSize s = m_image.size().scaled(size(), Qt::KeepAspectRatio);
        p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), m_image);
    }
    void keyPressEvent(QKeyEvent *e) override
    {
        if (e->key() == Qt::Key_Left)
            step(-1);
        else if (e->key() == Qt::Key_Right)
            step(1);
        else if (e->key() != Qt::Key_Space)
            close();
        else if (m_timer.isActive())
            m_timer.stop();
        else
            m_timer.start();
    }
    void mousePressEvent(QMouseEvent *) override { close(); }

private:
    void step(int delta)
    {
        const int n = int(m_files.size());
        m_index = ((m_index + delta) % n + n) % n;
        if (m_timer.isActive())
            m_timer.start(); // the full time for this picture
        load();
    }
    void load()
    {
        const int wanted = m_index;
        AsyncTask::run(this, [file = m_files.at(m_index)] {
            QImageReader reader(file);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            if (size.width() > 3840 || size.height() > 3840)
                reader.setScaledSize(size.scaled(3840, 3840, Qt::KeepAspectRatio));
            return reader.read();
        }, [this, wanted](const QImage &image) {
            if (wanted != m_index || image.isNull())
                return;
            m_image = image;
            update();
        });
    }

    QStringList m_files;
    int m_index = 0;
    QImage m_image;
    QTimer m_timer;
};
} // namespace

void PhotoViewer::startSlideshow()
{
    if (m_siblings.isEmpty()) {
        m_infoLabel->setText("Open eerst een foto. De diavoorstelling toont de hele map.");
        return;
    }
    (new PhotoSlideshow(m_siblings, qMax(0, int(m_siblings.indexOf(m_currentPath)))))->showFullScreen();
}

void PhotoViewer::updateFilmStrip()
{
    const bool on = m_siblings.size() > 1 && QSettings("Arento", "ArentoOS").value("photos/filmstrip", true).toBool();
    m_film->setVisible(on);
    if (!on)
        return;
    const QSignalBlocker block(m_film);
    if (m_filmPaths != m_siblings) {
        m_filmPaths = m_siblings;
        m_film->clear();
        for (const QString &path : std::as_const(m_filmPaths)) {
            auto *item = new QListWidgetItem(m_film);
            item->setToolTip(QFileInfo(path).fileName());
            item->setData(Qt::AccessibleTextRole, item->toolTip());
            item->setSizeHint(QSize(76, 60));
        }
    }
    const int at = int(m_filmPaths.indexOf(m_currentPath));
    m_film->setCurrentRow(at);
    if (at >= 0)
        m_film->scrollToItem(m_film->item(at), QAbstractItemView::PositionAtCenter);
    // Only the pictures around this one: a folder can hold thousands
    for (int i = qMax(0, at - 12); i <= qMin(at + 12, int(m_filmPaths.size()) - 1); ++i) {
        QListWidgetItem *item = m_film->item(i);
        if (item->data(Qt::UserRole).toBool())
            continue;
        item->setData(Qt::UserRole, true);
        AsyncTask::run(m_film, [path = m_filmPaths.at(i)] {
            QImageReader reader(path);
            reader.setAutoTransform(true);
            const QSize size = reader.size();
            if (size.isValid())
                reader.setScaledSize(size.scaled(136, 104, Qt::KeepAspectRatio));
            return reader.read();
        }, [this, i, path = m_filmPaths.at(i)](const QImage &image) {
            if (!image.isNull() && m_filmPaths.value(i) == path)
                m_film->item(i)->setIcon(QIcon(QPixmap::fromImage(image)));
        });
    }
}

PhotoViewer::PhotoViewer(const QString &initialPath, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Foto's");
    resize(980, 660);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // Top bar: file name on the left, centred command bar (Windows 11 Foto's viewer).
    auto *bar = new QWidget(this);
    bar->setObjectName("photoTopBar");
    bar->setAttribute(Qt::WA_StyledBackground, true);
    bar->setFixedHeight(48);
    auto *bl = new QGridLayout(bar);
    bl->setContentsMargins(16, 4, 12, 4);
    bl->setHorizontalSpacing(8);

    m_titleLabel = new QLabel("Foto's", bar);
    m_titleLabel->setObjectName("photoTitle");
    bl->addWidget(m_titleLabel, 0, 0, Qt::AlignLeft | Qt::AlignVCenter);

    auto *tools = new QWidget(bar);
    auto *tl = new QHBoxLayout(tools);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(2);
    auto makeSep = [tools] {
        auto *f = new QFrame(tools);
        f->setObjectName("toolSep");
        f->setFixedSize(1, 20);
        return f;
    };

    auto *btnZoomOut = iconButton(tools, "zoom_out", "Uitzoomen");
    btnZoomOut->setObjectName("photoZoomOut");
    m_zoomLabel = new QToolButton(tools);
    m_zoomLabel->setObjectName("photoZoomLabel");
    m_zoomLabel->setProperty("iconBtn", true);
    m_zoomLabel->setText("100%");
    m_zoomLabel->setToolTip("Ware grootte (100%)");
    m_zoomLabel->setAccessibleName("Ware grootte (100%)");
    m_zoomLabel->setFocusPolicy(Qt::TabFocus);
    m_zoomLabel->setMinimumWidth(52);
    auto *btnZoomIn = iconButton(tools, "zoom_in", "Inzoomen");
    btnZoomIn->setObjectName("photoZoomIn");

    auto *btnRot = iconButton(tools, "rotate", "Draaien (Ctrl+R)");
    btnRot->setObjectName("photoRotate");

    auto *btnEdit = iconButton(tools, "edit", "Afbeelding bewerken");
    btnEdit->setObjectName("photoEdit");
    btnEdit->setPopupMode(QToolButton::InstantPopup);
    auto *editMenu = new QMenu(btnEdit);
    QAction *actAdjust = editMenu->addAction("Bijsnijden, licht en kleur…\tCtrl+E");
    editMenu->addSeparator();
    QAction *actCrop169 = editMenu->addAction("Bijsnijden naar 16:9");
    QAction *actCrop11 = editMenu->addAction("Bijsnijden naar vierkant (1:1)");
    QAction *actFlip = editMenu->addAction("Horizontaal spiegelen");
    QAction *actRedEye = editMenu->addAction("Rode ogen corrigeren…");
    QMenu *backMenu = editMenu->addMenu("Achtergrond");
    const std::pair<const char *, AppConnect::Backdrop> backdrops[] = {
        {"Verwijderen", AppConnect::Backdrop::Transparent}, {"Vervagen", AppConnect::Backdrop::Blurred}, {"Wit maken", AppConnect::Backdrop::White}};
    for (const auto &b : backdrops)
        connect(backMenu->addAction(b.first), &QAction::triggered, this, [this, kind = int(b.second)] { editBackground(kind); });
    connect(actRedEye, &QAction::triggered, this, [this] {
        if (m_origPixmap.isNull()) return;
        const QImage photo = m_origPixmap.toImage();
        const QRect eye = AppConnect::pickRegion(photo, "Rode ogen corrigeren", "Sleep een kader om het oog.", this);
        if (eye.isEmpty()) return;
        m_origPixmap = QPixmap::fromImage(ProApps2::applyRedEyeReduction(photo, eye));
        renderImage();
        m_infoLabel->setText("Bewerkt. Kies 'Opslaan als' in het menu om de foto te bewaren.");
    });
    editMenu->addSeparator();
    QMenu *filterMenu = editMenu->addMenu("Filter");
    auto *filterGroup = new QActionGroup(filterMenu);
    filterGroup->setObjectName("photoFilterGroup");
    const QStringList filters{"Origineel", "Zwart-wit", "Sepia", "Helderder", "Hoog contrast"};
    for (int i = 0; i < filters.size(); ++i) {
        QAction *a = filterMenu->addAction(filters.at(i));
        a->setCheckable(true);
        a->setChecked(i == 0);
        a->setData(i);
        filterGroup->addAction(a);
    }
    btnEdit->setMenu(editMenu);

    auto *btnDel = iconButton(tools, "delete", "Verwijderen (Delete)");
    btnDel->setObjectName("photoDelete");
    m_favBtn = iconButton(tools, "heart", "Toevoegen aan favorieten");
    m_favBtn->setObjectName("photoFavorite");
    m_favBtn->setCheckable(true);
    m_infoBtn = iconButton(tools, "info", "Bestandsgegevens");
    m_infoBtn->setObjectName("photoInfo");
    m_infoBtn->setCheckable(true);

    auto *btnMore = iconButton(tools, "more", "Meer weergeven");
    btnMore->setObjectName("photoMore");
    btnMore->setPopupMode(QToolButton::InstantPopup);
    auto *moreMenu = new QMenu(btnMore);
    moreMenu->setObjectName("photoMoreMenu");
    QAction *actOpen = moreMenu->addAction("Openen…\tCtrl+O");
    moreMenu->addSeparator();
    QAction *actSaveAs = moreMenu->addAction("Opslaan als…");
    QAction *actPrint = moreMenu->addAction("Afdrukken\tCtrl+P");
    QAction *actWp = moreMenu->addAction("Instellen als achtergrond");
    QAction *actCopy = moreMenu->addAction("Kopiëren\tCtrl+C");
    moreMenu->addSeparator();
    connect(moreMenu->addAction("Diavoorstelling\tF5"), &QAction::triggered, this, [this] { startSlideshow(); });
    QAction *filmAct = moreMenu->addAction("Filmstrook weergeven");
    filmAct->setCheckable(true);
    filmAct->setChecked(QSettings("Arento", "ArentoOS").value("photos/filmstrip", true).toBool());
    connect(filmAct, &QAction::toggled, this, [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("photos/filmstrip", on);
        updateFilmStrip();
    });
    moreMenu->addSeparator();
    QMenu *openWith = moreMenu->addMenu("Openen met");
    QAction *actPaint = openWith->addAction("Paint");
    QAction *actDefault = openWith->addAction("Standaard-app");
    btnMore->setMenu(moreMenu);

    tl->addWidget(btnZoomOut);
    tl->addWidget(m_zoomLabel);
    tl->addWidget(btnZoomIn);
    tl->addSpacing(4);
    tl->addWidget(makeSep());
    tl->addSpacing(4);
    tl->addWidget(btnRot);
    tl->addWidget(btnEdit);
    tl->addWidget(btnDel);
    tl->addWidget(m_favBtn);
    tl->addWidget(m_infoBtn);
    tl->addSpacing(4);
    tl->addWidget(makeSep());
    tl->addSpacing(4);
    tl->addWidget(btnMore);
    bl->addWidget(tools, 0, 1, Qt::AlignCenter);
    bl->addWidget(new QWidget(bar), 0, 2);
    bl->setColumnStretch(0, 1);
    bl->setColumnStretch(2, 1);

    // Full-bleed image area with the side info pane.
    auto *body = new QWidget(this);
    auto *bodyL = new QHBoxLayout(body);
    bodyL->setContentsMargins(0, 0, 0, 0);
    bodyL->setSpacing(0);

    m_scroll = new QScrollArea(body);
    m_scroll->setObjectName("photoCanvas");
    m_scroll->setAlignment(Qt::AlignCenter);
    // Empty state: the label fills the viewport and wraps, so the hint is never clipped (the label's
    // initial size was computed before the style sheet font applied). renderImage() switches back to a
    // pixmap-sized, scrollable label.
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_imgLabel = new QLabel(kPhotoEmptyText, m_scroll);
    m_imgLabel->setObjectName("photoImage");
    m_imgLabel->setAlignment(Qt::AlignCenter);
    m_imgLabel->setWordWrap(true);
    m_imgLabel->setContentsMargins(24, 0, 24, 0);
    m_scroll->setWidget(m_imgLabel);

    // Round previous/next buttons on the left/right edge of the image.
    m_prevBtn = iconButton(m_scroll, "chevron_left", "Vorige (pijl-links)");
    m_prevBtn->setObjectName("photoPrev");
    m_prevBtn->setProperty("photoNav", true);
    m_prevBtn->setFixedSize(40, 40);
    m_prevBtn->hide();
    m_nextBtn = iconButton(m_scroll, "chevron_right", "Volgende (pijl-rechts)");
    m_nextBtn->setObjectName("photoNext");
    m_nextBtn->setProperty("photoNav", true);
    m_nextBtn->setFixedSize(40, 40);
    m_nextBtn->hide();

    m_infoPanel = new QWidget(body);
    m_infoPanel->setObjectName("photoInfoPanel");
    m_infoPanel->setAttribute(Qt::WA_StyledBackground, true);
    m_infoPanel->setFixedWidth(300);
    auto *ipl = new QVBoxLayout(m_infoPanel);
    ipl->setContentsMargins(20, 16, 20, 16);
    ipl->setSpacing(12);
    auto *ipTitle = new QLabel("Info", m_infoPanel);
    ipTitle->setObjectName("infoTitle");
    m_infoText = new QLabel(m_infoPanel);
    m_infoText->setObjectName("infoText");
    m_infoText->setWordWrap(true);
    m_infoText->setTextFormat(Qt::RichText);
    m_infoText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_infoText->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    ipl->addWidget(ipTitle);
    ipl->addWidget(m_infoText);
    ipl->addStretch();
    m_infoPanel->hide();

    bodyL->addWidget(m_scroll, 1);
    bodyL->addWidget(m_infoPanel);

    m_infoLabel = new QLabel("Geen afbeelding geladen", this);
    m_infoLabel->setObjectName("statusBar");

    vl->addWidget(bar);
    m_film = new QListWidget(this);
    m_film->setObjectName("photoFilmStrip");
    m_film->setAccessibleName("Filmstrook");
    m_film->setFlow(QListView::LeftToRight);
    m_film->setWrapping(false);
    m_film->setIconSize(QSize(68, 52));
    m_film->setFixedHeight(80);
    m_film->setFrameShape(QFrame::NoFrame);
    m_film->setFocusPolicy(Qt::NoFocus);
    m_film->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_film->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_film->hide();
    connect(m_film, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const QString path = m_filmPaths.value(m_film->row(item));
        if (!path.isEmpty() && path != m_currentPath && !openImage(path))
            m_infoLabel->setText("De afbeelding kan niet worden geopend.");
    });

    vl->addWidget(body, 1);
    vl->addWidget(m_film);
    vl->addWidget(m_infoLabel);

    auto openDialog = [this] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", dir,
            "Afbeeldingen (*.png *.jpg *.jpeg *.webp *.bmp *.gif);;RAW-foto's (" + AppConnect::rawPhotoFilters().join(' ') + ")");
        if (!p.isEmpty() && !openImage(p))
            m_infoLabel->setText(AppConnect::isRawPhoto(p) ? "Voor RAW-foto's is het pakket libraw-bin nodig." : "De afbeelding kan niet worden geopend.");
    };
    auto rotate = [this] { m_rotation = (m_rotation + 90) % 360; renderImage(); };
    auto copyImage = [this] {
        if (m_origPixmap.isNull()) return;
        QApplication::clipboard()->setPixmap(buildProcessedPixmap());
        m_infoLabel->setText("Afbeelding gekopieerd naar het Klembord.");
    };

    connect(btnZoomOut, &QToolButton::clicked, this, [this] { m_zoom = qMax(0.2, m_zoom / 1.25); renderImage(); });
    connect(m_zoomLabel, &QToolButton::clicked, this, [this] { m_zoom = 1.0; renderImage(); });
    connect(btnZoomIn, &QToolButton::clicked, this, [this] { m_zoom = qMin(5.0, m_zoom * 1.25); renderImage(); });
    connect(btnRot, &QToolButton::clicked, this, rotate);
    connect(actFlip, &QAction::triggered, this, [this] { m_flipH = !m_flipH; renderImage(); });
    const auto adjust = [this] {
        // What is on screen goes into the editor, so rotation, mirror and filter are part of the result
        const QImage edited = AppExtras::editPhoto(buildProcessedPixmap().toImage(), this);
        if (edited.isNull()) return;
        m_origPixmap = QPixmap::fromImage(edited);
        m_rotation = 0;
        m_flipH = false;
        m_filterIdx = 0;
        if (auto *grp = findChild<QActionGroup *>("photoFilterGroup"))
            grp->actions().constFirst()->setChecked(true);
        renderImage();
        updateInfoPanel();
        m_infoLabel->setText("Bewerkt. Kies 'Opslaan als' in het menu om de foto te bewaren.");
    };
    connect(actAdjust, &QAction::triggered, this, adjust);
    addShortcut(this, QKeySequence(Qt::CTRL | Qt::Key_E), adjust);
    connect(actCrop169, &QAction::triggered, this, [this] {
        if (m_origPixmap.isNull()) return;
        // The crop is made on the original: a photo shown rotated 90/270 degrees needs the inverse ratio
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(),
                                                     m_rotation % 180 != 0 ? 9.0 / 16.0 : 16.0 / 9.0));
        renderImage();
        updateInfoPanel();
    });
    connect(actCrop11, &QAction::triggered, this, [this] {
        if (m_origPixmap.isNull()) return;
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(), 1.0));
        renderImage();
        updateInfoPanel();
    });
    connect(filterGroup, &QActionGroup::triggered, this, [this](QAction *a) {
        m_filterIdx = a->data().toInt();
        renderImage();
    });
    connect(btnDel, &QToolButton::clicked, this, [this] { deleteCurrent(); });
    connect(m_favBtn, &QToolButton::clicked, this, [this] { toggleFavorite(); });
    connect(m_infoBtn, &QToolButton::toggled, this, [this](bool on) {
        m_infoPanel->setVisible(on);
        updateInfoPanel();
    });
    connect(m_prevBtn, &QToolButton::clicked, this, [this] { stepImage(-1); });
    connect(m_nextBtn, &QToolButton::clicked, this, [this] { stepImage(1); });
    connect(actOpen, &QAction::triggered, this, openDialog);
    connect(actSaveAs, &QAction::triggered, this, [this] {
        if (m_origPixmap.isNull()) return;
        const QString out = QFileDialog::getSaveFileName(this, "Bewerkte foto opslaan",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/bewerkt.png",
            "PNG (*.png);;JPEG (*.jpg)");
        if (!out.isEmpty() && buildProcessedPixmap().save(out))
            m_infoLabel->setText("Opgeslagen: " + out);
    });
    connect(actPrint, &QAction::triggered, this, [this] { printImage(false); });
    connect(actWp, &QAction::triggered, this, [this] {
        if (m_currentPath.isEmpty())
            return;
        // Keep a managed copy so the wallpaper still loads after the photo is deleted or moved.
        // The copy gets a fresh name, so the current wallpaper stays intact until the new one
        // is fully written and saved; on any failure nothing changes.
        const QString wpDir = QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                              + QStringLiteral("/arento/wallpapers"));
        const QFileInfo srcInfo(m_currentPath);
        QSettings cfg("Arento", "ArentoOS");
        const QString prev = cfg.value("desktop/wallpaper").toString();
        QString wp = m_currentPath;
        bool fresh = false;
        if (QDir::cleanPath(srcInfo.absolutePath()) != wpDir) {
            if (!QDir().mkpath(wpDir)) {
                m_infoLabel->setText("Kan de achtergrond niet instellen.");
                return;
            }
            const QString base = srcInfo.completeBaseName();
            const QString suffix = srcInfo.suffix().isEmpty() ? QString() : QStringLiteral(".") + srcInfo.suffix();
            wp = wpDir + QLatin1Char('/') + srcInfo.fileName();
            for (int n = 2; QFileInfo::exists(wp); ++n)
                wp = wpDir + QLatin1Char('/') + base + QStringLiteral("-%1").arg(n) + suffix;
            // QFile::copy() never overwrites, and on failure it leaves no file behind: a name
            // that is taken meanwhile belongs to someone else and must not be removed here.
            if (!QFile::copy(m_currentPath, wp)) {
                m_infoLabel->setText("Kan de achtergrond niet instellen.");
                return;
            }
            fresh = true;
        }
        // The photo on disk may have changed since it was shown: only switch to a readable image.
        // Decode it: canRead() already accepts a file with only a valid signature.
        if (QImageReader(wp).read().isNull()) {
            if (fresh)
                QFile::remove(wp);
            m_infoLabel->setText("Kan de achtergrond niet instellen.");
            return;
        }
        cfg.setValue("desktop/wallpaper", wp);
        cfg.sync();
        if (cfg.status() != QSettings::NoError) {
            if (prev.isEmpty())
                cfg.remove("desktop/wallpaper");
            else
                cfg.setValue("desktop/wallpaper", prev);
            if (fresh)
                QFile::remove(wp);
            m_infoLabel->setText("Kan de achtergrond niet instellen.");
            return;
        }
        emit wallpaperSelected(wp);
        // The previous managed copy is no longer used, unless a virtual desktop still shows it.
        bool prevInUse = false;
        cfg.beginGroup(QStringLiteral("desktops"));
        const QStringList deskKeys = cfg.childKeys();
        for (const QString &k : deskKeys)
            prevInUse = prevInUse || (k.startsWith(QLatin1String("wallpaper_")) && cfg.value(k).toString() == prev);
        cfg.endGroup();
        if (fresh && !prevInUse && !prev.isEmpty() && prev != wp
            && QDir::cleanPath(QFileInfo(prev).absolutePath()) == wpDir)
            QFile::remove(prev);
    });
    connect(actCopy, &QAction::triggered, this, copyImage);
    connect(actPaint, &QAction::triggered, this, [this] {
        if (m_currentPath.isEmpty() || AppProcess::launch("paint", {m_currentPath}))
            return;
        // Separate processes are off: let the shell open Paint in this process.
        if (isSignalConnected(QMetaMethod::fromSignal(&PhotoViewer::openWithRequested))) {
            emit openWithRequested(QStringLiteral("paint"), {m_currentPath});
            return;
        }
        m_infoLabel->setText("Paint kan niet worden gestart.");
    });
    connect(actDefault, &QAction::triggered, this, [this] {
        if (!m_currentPath.isEmpty())
            (void)QProcess::startDetached("xdg-open", {m_currentPath});
    });

    addShortcut(this, QKeySequence::Open, openDialog);
    addShortcut(this, QKeySequence::Copy, copyImage);
    addShortcut(this, QKeySequence(Qt::CTRL | Qt::Key_R), rotate);
    addShortcut(this, QKeySequence(Qt::Key_Left), [this] { stepImage(-1); });
    addShortcut(this, QKeySequence(Qt::Key_Right), [this] { stepImage(1); });
    addShortcut(this, QKeySequence(Qt::Key_Delete), [this] { deleteCurrent(); });
    addShortcut(this, QKeySequence::Print, [this] { printImage(false); });
    addShortcut(this, QKeySequence(Qt::Key_F5), [this] { startSlideshow(); });
    addShortcut(this, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), [this] { printImage(true); });

    m_scroll->installEventFilter(this);
    setFocusPolicy(Qt::StrongFocus);
    setDarkTheme(false);
    if (!initialPath.isEmpty())
        openImage(initialPath);
}

bool PhotoViewer::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_scroll && event->type() == QEvent::Resize)
        layoutOverlays();
    return QWidget::eventFilter(watched, event);
}

void PhotoViewer::layoutOverlays()
{
    if (!m_scroll || !m_prevBtn || !m_nextBtn)
        return;
    const int y = (m_scroll->height() - m_prevBtn->height()) / 2;
    m_prevBtn->move(16, y);
    m_nextBtn->move(m_scroll->width() - m_nextBtn->width() - 16, y);
    const bool many = m_siblings.size() > 1;
    m_prevBtn->setVisible(many);
    m_nextBtn->setVisible(many);
    m_prevBtn->raise();
    m_nextBtn->raise();
}

void PhotoViewer::printImage(bool preview)
{
    if (m_origPixmap.isNull()) {
        m_infoLabel->setText("Geen afbeelding om af te drukken.");
        return;
    }
    const QString name = QFileInfo(m_currentPath).fileName();
    if (ArentoPrint::printImage(this, buildProcessedPixmap().toImage(), name, preview) && !preview)
        m_infoLabel->setText("Afgedrukt: " + name);
}

void PhotoViewer::showInfo(const QString &text)
{
    m_infoLabel->setText(text);
}

void PhotoViewer::setDarkTheme(bool dark)
{
    m_dark = dark;
    const ArentoTheme::Tokens t = ArentoTheme::tokens(dark);
    const QString fg = t.textPrimary.name();
    const QString sub = t.textSecondary.name();
    const QString chrome = dark ? "#202020" : "#f3f3f3";
    const QString canvas = dark ? "#161616" : "#e8e8e8";
    const QString line = dark ? "#2e2e2e" : "#e0e0e0";
    const QString hover = dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,13)";
    const QString pressed = dark ? "rgba(255,255,255,12)" : "rgba(0,0,0,8)";
    const QString navBg = dark ? "rgba(45,45,45,230)" : "rgba(255,255,255,235)";
    setStyleSheet(
        "PhotoViewer { background: " + canvas + "; color: " + fg + "; }"
        "QWidget#photoTopBar { background: " + chrome + "; border-bottom: 1px solid " + line + "; }"
        "QLabel#photoTitle { color: " + fg + "; font-size: 14px; font-weight: 600; background: transparent; }"
        "QScrollArea#photoCanvas { background: " + canvas + "; border: none; }"
        "QLabel#photoImage { background: transparent; color: " + sub + "; font-size: 14px; }"
        "QToolButton[iconBtn=\"true\"] { background: transparent; color: " + fg + "; border: 1px solid transparent; border-radius: 4px; padding: 5px; font-size: 12px; }"
        "QToolButton[iconBtn=\"true\"]:hover { background: " + hover + "; }"
        "QToolButton[iconBtn=\"true\"]:pressed { background: " + pressed + "; }"
        "QToolButton[iconBtn=\"true\"]:checked { background: " + hover + "; }"
        "QToolButton[iconBtn=\"true\"]:focus { border: 1px solid " + fg + "; }"
        "QToolButton::menu-indicator { image: none; width: 0px; }"
        "QToolButton[photoNav=\"true\"] { background: " + navBg + "; border: 1px solid " + line + "; border-radius: 20px; padding: 0px; }"
        "QToolButton[photoNav=\"true\"]:hover { background: " + chrome + "; }"
        "QFrame#toolSep { background: " + line + "; border: none; }"
        "QWidget#photoInfoPanel { background: " + chrome + "; border-left: 1px solid " + line + "; }"
        "QLabel#infoTitle { color: " + fg + "; font-size: 18px; font-weight: 600; background: transparent; }"
        "QLabel#infoText { color: " + fg + "; font-size: 13px; background: transparent; }"
        "QListWidget#photoFilmStrip { background: " + chrome + "; border: none; border-top: 1px solid " + line + "; padding: 4px; }"
        "QListWidget#photoFilmStrip::item { border: 2px solid transparent; border-radius: 6px; }"
        "QListWidget#photoFilmStrip::item:hover { background: " + hover + "; }"
        "QListWidget#photoFilmStrip::item:selected { background: " + hover + "; border: 2px solid " + t.accent.name() + "; }"
        "QLabel#statusBar { background: " + chrome + "; color: " + sub + "; padding: 5px 16px; font-size: 12px; border-top: 1px solid " + line + "; }");
    retintGlyphs(this, dark);
    updateInfoPanel();
}

void PhotoViewer::editBackground(int backdrop)
{
    if (m_origPixmap.isNull()) return;
    m_infoLabel->setText("Bezig met de achtergrond... De eerste keer duurt dit langer.");
    const qint64 key = m_origPixmap.cacheKey();
    AppConnect::replaceBackground(m_origPixmap.toImage(), AppConnect::Backdrop(backdrop), this, [this, key](const QImage &result, const QString &problem) {
        if (m_origPixmap.cacheKey() != key)
            return; // another photo or another edit meanwhile
        if (!result.isNull()) {
            m_origPixmap = QPixmap::fromImage(result);
            renderImage();
        }
        m_infoLabel->setText(result.isNull() ? problem : QString("Bewerkt. Kies 'Opslaan als' in het menu om de foto te bewaren."));
    });
}

bool PhotoViewer::openImage(const QString &path)
{
    if (AppConnect::isRawPhoto(path)) {
        if (!QFileInfo::exists(path) || QStandardPaths::findExecutable("dcraw_emu").isEmpty())
            return false;
        m_infoLabel->setText("RAW-foto wordt geopend...");
        AppConnect::decodeRawPhoto(path, this, [this, path](const QImage &image) {
            if (image.isNull())
                m_infoLabel->setText("Deze RAW-foto kan niet worden geopend.");
            else
                showPhoto(path, QPixmap::fromImage(image));
        });
        return true;
    }
    const QPixmap pm(path);
    if (pm.isNull())
        return false;
    showPhoto(path, pm);
    return true;
}

void PhotoViewer::showPhoto(const QString &path, const QPixmap &pm)
{
    m_currentPath = path;
    m_origPixmap = pm;
    m_rotation = 0;
    m_filterIdx = 0;
    m_flipH = false;
    m_zoom = 1.0;
    if (auto *grp = findChild<QActionGroup *>("photoFilterGroup")) {
        const auto acts = grp->actions();
        if (!acts.isEmpty())
            acts.first()->setChecked(true);
    }

    // Fit large images nicely into viewport
    if (pm.width() > 820 || pm.height() > 480)
        m_zoom = qMin(820.0 / pm.width(), 480.0 / pm.height());

    const QFileInfo fi(path);
    QDir dir(fi.absolutePath());
    m_siblings.clear();
    QStringList kinds{"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"};
    if (!QStandardPaths::findExecutable("dcraw_emu").isEmpty())
        kinds << AppConnect::rawPhotoFilters();
    for (const QFileInfo &e : dir.entryInfoList(kinds, QDir::Files, QDir::Name))
        m_siblings << e.absoluteFilePath();

    const QStringList favs = QSettings("Arento", "ArentoOS").value("photos/favorites").toStringList();
    const bool fav = favs.contains(m_currentPath);
    setFavoriteState(fav);

    m_titleLabel->setText(fi.fileName());
    setWindowTitle(fi.fileName() + " — Foto's");
    renderImage();
    updateInfoPanel();
    layoutOverlays();
    updateFilmStrip();
}

void PhotoViewer::deleteCurrent()
{
    if (m_currentPath.isEmpty())
        return;
    QMessageBox box(QMessageBox::NoIcon, "Bestand verwijderen",
                    "Weet u zeker dat u dit bestand naar de Prullenbak wilt verplaatsen?",
                    QMessageBox::NoButton, this);
    box.setInformativeText(QFileInfo(m_currentPath).fileName());
    QPushButton *del = box.addButton("Verwijderen", QMessageBox::AcceptRole);
    box.addButton("Annuleren", QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != del)
        return;
    const QString victim = m_currentPath;
    const int idx = int(m_siblings.indexOf(victim));
    QString leftAt;
    const TrashResult trashed = moveToTrashVerified(victim, &leftAt);
    if (trashed == TrashResult::Unchanged) {
        m_infoLabel->setText("Kan het bestand niet naar de Prullenbak verplaatsen.");
        return;
    }
    if (trashed == TrashResult::Stranded) {
        // The photo is no longer at its old path; another file may have taken that name
        if (!openImage(victim))
            showEmptyState();
        m_infoLabel->setText("Terugzetten is mislukt. De foto staat nu in: " + QDir::toNativeSeparators(leftAt));
        return;
    }
    QStringList rest = m_siblings;
    rest.removeAll(victim);
    // Open the photo that took its place; skip unreadable files, wrapping around once.
    const int n = int(rest.size());
    const int start = n > 0 ? qBound(0, idx, n - 1) : 0;
    for (int i = 0; i < n; ++i) {
        if (openImage(rest.at((start + i) % n)))
            return;
    }
    showEmptyState();
    m_infoLabel->setText("Verplaatst naar de Prullenbak.");
}

void PhotoViewer::showEmptyState()
{
    m_currentPath.clear();
    m_siblings.clear();
    m_origPixmap = QPixmap();
    m_zoom = 1.0;
    m_rotation = 0;
    m_flipH = false;
    m_imgLabel->setPixmap(QPixmap());
    m_imgLabel->setText(kPhotoEmptyText);
    m_imgLabel->setWordWrap(true);
    m_imgLabel->setContentsMargins(24, 0, 24, 0);
    m_scroll->setWidgetResizable(true);
    setFavoriteState(false);
    m_zoomLabel->setText("100%");
    m_titleLabel->setText("Foto's");
    setWindowTitle("Foto's");
    updateInfoPanel();
    layoutOverlays();
    updateFilmStrip();
}

void PhotoViewer::setFavoriteState(bool on)
{
    const QSignalBlocker block(m_favBtn);
    const QString tip = on ? QStringLiteral("Verwijderen uit favorieten") : QStringLiteral("Toevoegen aan favorieten");
    m_favBtn->setChecked(on);
    setGlyph(m_favBtn, on ? "heart_filled" : "heart", 16);
    m_favBtn->setToolTip(tip);
    m_favBtn->setAccessibleName(tip);
}

void PhotoViewer::toggleFavorite()
{
    if (m_currentPath.isEmpty()) {
        m_favBtn->setChecked(false);
        return;
    }
    const bool on = m_favBtn->isChecked();
    QSettings cfg("Arento", "ArentoOS");
    const bool hadFavs = cfg.contains("photos/favorites");
    const QVariant prevFavs = cfg.value("photos/favorites");
    QStringList favs = prevFavs.toStringList();
    favs.removeAll(m_currentPath);
    if (on)
        favs << m_currentPath;
    cfg.setValue("photos/favorites", favs);
    cfg.sync();
    if (cfg.status() != QSettings::NoError) {
        // QSettings keeps the unsaved value in memory: restore it so a reopen (or a later sync)
        // never shows or stores the change that failed.
        if (hadFavs)
            cfg.setValue("photos/favorites", prevFavs);
        else
            cfg.remove("photos/favorites");
        const QSignalBlocker block(m_favBtn);
        m_favBtn->setChecked(!on);
        m_infoLabel->setText("Kan de favorieten niet opslaan. Probeer het opnieuw.");
        return;
    }
    setFavoriteState(on);
    m_infoLabel->setText(on ? "Toegevoegd aan favorieten." : "Verwijderd uit favorieten.");
}

void PhotoViewer::updateInfoPanel()
{
    if (!m_infoText)
        return;
    if (m_currentPath.isEmpty()) {
        m_infoText->setText("Geen afbeelding geopend.");
        return;
    }
    const QFileInfo fi(m_currentPath);
    const QLocale loc;
    const QString sec = m_dark ? "#c5c5c5" : "#5f5f5f";
    auto row = [&sec](const QString &k, const QString &v) {
        return QString("<p style='margin:0 0 10px 0;'><span style='color:%1;'>%2</span><br>%3</p>")
            .arg(sec, k, v.toHtmlEscaped());
    };
    m_infoText->setText(row("Bestandsnaam", fi.fileName())
        + row("Afmetingen", QString("%1 × %2").arg(m_origPixmap.width()).arg(m_origPixmap.height()))
        + row("Bestandsgrootte", loc.formattedDataSize(fi.size()))
        + row("Gewijzigd", loc.toString(fi.lastModified(), QLocale::ShortFormat))
        + row("Locatie", QDir::toNativeSeparators(fi.absolutePath())));
}

QImage PhotoViewer::applyFilter(const QImage &src, int filterIdx)
{
    if (src.isNull() || filterIdx <= 0) return src;
    QImage img = src.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < img.height(); ++y) {
        QRgb *row = reinterpret_cast<QRgb *>(img.scanLine(y));
        for (int x = 0; x < img.width(); ++x) {
            const int r = qRed(row[x]), g = qGreen(row[x]), b = qBlue(row[x]), a = qAlpha(row[x]);
            if (filterIdx == 1) { // Zwart-wit
                const int gr = qGray(r, g, b);
                row[x] = qRgba(gr, gr, gr, a);
            } else if (filterIdx == 2) { // Sepia
                const int nr = qMin(255, int(0.393 * r + 0.769 * g + 0.189 * b));
                const int ng = qMin(255, int(0.349 * r + 0.686 * g + 0.168 * b));
                const int nb = qMin(255, int(0.272 * r + 0.534 * g + 0.131 * b));
                row[x] = qRgba(nr, ng, nb, a);
            } else if (filterIdx == 3) { // Helderder
                row[x] = qRgba(qMin(255, r + 28), qMin(255, g + 28), qMin(255, b + 28), a);
            } else if (filterIdx == 4) { // Hoog contrast
                auto c = [](int v) { return qBound(0, int((v - 128) * 1.35 + 128), 255); };
                row[x] = qRgba(c(r), c(g), c(b), a);
            }
        }
    }
    return img;
}

QImage PhotoViewer::cropAspect(const QImage &src, double aspectRatio)
{
    if (src.isNull() || aspectRatio <= 0.0) return src;
    int w = src.width();
    int h = src.height();
    if (double(w) / double(h) > aspectRatio)
        w = qMax(1, int(h * aspectRatio));
    else
        h = qMax(1, int(w / aspectRatio));
    const int x = (src.width() - w) / 2;
    const int y = (src.height() - h) / 2;
    return src.copy(x, y, w, h);
}

QPixmap PhotoViewer::buildProcessedPixmap() const
{
    if (m_origPixmap.isNull()) return QPixmap();
    QImage img = applyFilter(m_origPixmap.toImage(), m_filterIdx);
    if (m_flipH) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
        img = img.flipped(Qt::Horizontal);
#else
        img = img.mirrored(true, false);
#endif
    }
    QPixmap pm = QPixmap::fromImage(img);
    if (m_rotation != 0)
        pm = pm.transformed(QTransform().rotate(m_rotation), Qt::SmoothTransformation);
    return pm;
}

void PhotoViewer::renderImage()
{
    if (m_origPixmap.isNull())
        return;
    const QPixmap pm = buildProcessedPixmap();
    const QSize targetSize(qMax(16, int(pm.width() * m_zoom)), qMax(16, int(pm.height() * m_zoom)));
    const QPixmap scaled = pm.scaled(targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    m_imgLabel->setWordWrap(false);
    m_imgLabel->setContentsMargins(0, 0, 0, 0);
    m_scroll->setWidgetResizable(false);
    m_imgLabel->setPixmap(scaled);
    m_imgLabel->resize(scaled.size());
    const int pct = qRound(m_zoom * 100);
    m_zoomLabel->setText(QString("%1%").arg(pct));
    m_infoLabel->setText(QString("%1   |   %2 × %3 px   |   Zoom: %4%")
        .arg(QFileInfo(m_currentPath).fileName())
        .arg(m_origPixmap.width()).arg(m_origPixmap.height())
        .arg(pct));
}

void PhotoViewer::stepImage(int delta)
{
    if (m_siblings.size() < 2) return;
    int pos = int(m_siblings.indexOf(m_currentPath));
    if (pos < 0) return;
    // Neighbours may have been deleted or become unreadable since the folder was listed: skip them
    const QStringList order = m_siblings;
    for (int tries = 1; tries < int(order.size()); ++tries) {
        pos = (pos + delta + int(order.size())) % int(order.size());
        if (openImage(order[pos]))
            return;
    }
}

// ============================================================================
// 2. PaintApp (Windows 11 Paint)
// ============================================================================
class PaintCanvas : public QWidget
{
public:
    enum Tool { Brush, Eraser, Line, Rect, Ellipse, Text, Pencil, Fill, Picker, Magnifier,
                Select, RoundRect, Triangle, Arrow, Diamond, Star };
    static constexpr int kMargin = 14; // workspace gap that holds the page shadow

    std::function<void(const QPoint &)> onCursorMoved;
    std::function<void()> onGeometryChanged;
    std::function<void()> onColorPicked;
    std::function<void(double)> onZoomRequested;
    // Undo/redo crossed into another document (opened file or new image).
    std::function<void()> onDocumentChanged;

    explicit PaintCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        m_bgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_bgLayer.fill(Qt::white);
        m_fgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
        setMouseTracking(true);
        setCursor(Qt::CrossCursor);
        updateCanvasSize();
    }

    void setTool(Tool t)
    {
        commitSelection();
        m_tool = t;
        setCursor(Qt::CrossCursor);
    }
    void setColor(const QColor &c) { m_color = c; }
    void setSecondaryColor(const QColor &c) { m_color2 = c; }
    void setBrushSize(int s) { m_brushSize = s; }
    void setActiveLayer(int idx) { commitSelection(); m_activeLayer = qBound(0, idx, 1); }
    void setForegroundVisible(bool vis) { m_fgVisible = vis; update(); }
    QColor color() const { return m_color; }
    QColor secondaryColor() const { return m_color2; }
    QSize imageSize() const { return m_bgLayer.size(); }
    double zoom() const { return m_zoom; }
    // Save path of the document the current pixels belong to (empty = not saved yet).
    QString documentPath() const { return m_docPaths.value(m_doc); }
    void setDocumentPath(const QString &path) { m_docPaths.insert(m_doc, path); }

    // Qt can encode this file type (GIF, for example, is read-only).
    static bool canWriteFormat(const QString &path)
    {
        const QByteArray suffix = QFileInfo(path).suffix().toLower().toLatin1();
        return !suffix.isEmpty() && QImageWriter::supportedImageFormats().contains(suffix);
    }

    void setZoom(double z)
    {
        z = qBound(0.1, z, 8.0);
        if (qFuzzyCompare(z, m_zoom))
            return;
        m_zoom = z;
        updateCanvasSize();
        update();
    }

    void mergeLayers()
    {
        pushUndo();
        QPainter p(&m_bgLayer);
        p.drawImage(0, 0, m_fgLayer);
        p.end();
        m_fgLayer.fill(Qt::transparent);
        update();
    }

    // ---- Selection: a rectangle, and the pixels once they are moved or pasted ----
    bool hasSelection() const { return !m_selection.isEmpty(); }
    // Puts moved pixels down on the layer and ends the selection
    void commitSelection()
    {
        if (!m_floating.isNull()) {
            QPainter p(&activeImage());
            p.drawImage(m_selection.topLeft(), m_floating);
        }
        m_floating = QImage();
        m_selection = QRect();
        m_movingSelection = false;
        update();
    }
    void selectAll()
    {
        commitSelection();
        m_selection = m_bgLayer.rect();
        update();
    }
    QImage selectedImage() const { return m_floating.isNull() ? flattened().copy(m_selection) : m_floating; }
    void deleteSelection()
    {
        if (m_selection.isEmpty())
            return;
        if (m_floating.isNull()) {
            const QRect area = m_selection;
            pushUndo(); // ends the selection
            clearArea(area);
        }
        m_floating = QImage();
        m_selection = QRect();
        update();
    }
    void pasteImage(const QImage &img)
    {
        if (img.isNull())
            return;
        pushUndo();
        m_floating = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_selection = QRect(QPoint(0, 0), m_floating.size());
        update();
    }
    bool cropToSelection()
    {
        const QRect area = m_selection.intersected(m_bgLayer.rect());
        if (area.isEmpty())
            return false;
        pushUndo();
        m_bgLayer = m_bgLayer.copy(area);
        m_fgLayer = m_fgLayer.copy(area);
        updateCanvasSize();
        update();
        return true;
    }

    void pushUndo()
    {
        commitSelection();
        m_undo.append({m_bgLayer, m_fgLayer, m_doc});
        if (m_undo.size() > 20)
            m_undo.removeFirst();
        m_redo.clear();
    }

    void undo()
    {
        commitSelection();
        if (m_undo.isEmpty())
            return;
        m_drawing = false; // an interrupted drag must not finish on the restored layers
        m_redo.append({m_bgLayer, m_fgLayer, m_doc});
        restoreSnapshot(m_undo.takeLast());
    }

    void redo()
    {
        commitSelection();
        if (m_redo.isEmpty())
            return;
        m_drawing = false;
        m_undo.append({m_bgLayer, m_fgLayer, m_doc});
        restoreSnapshot(m_redo.takeLast());
    }

    // "Alles wissen": both layers in one undo step.
    void clearCanvas(const QColor &fill = Qt::white)
    {
        pushUndo();
        m_bgLayer.fill(fill);
        m_fgLayer.fill(Qt::transparent);
        update();
    }

    void newImage()
    {
        m_drawing = false; // a drag in progress must not finish on the new document
        pushUndo();
        m_doc = m_nextDoc++;
        m_bgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_bgLayer.fill(Qt::white);
        m_fgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
        updateCanvasSize();
        update();
    }

    void rotateRight()
    {
        pushUndo();
        const QTransform t = QTransform().rotate(90);
        m_bgLayer = m_bgLayer.transformed(t);
        m_fgLayer = m_fgLayer.transformed(t);
        updateCanvasSize();
        update();
    }

    // False when a scaled layer cannot be allocated; the canvas and history stay untouched then.
    bool resizeImage(const QSize &sz)
    {
        if (!sz.isValid() || sz == m_bgLayer.size())
            return true;
        const QImage bg = m_bgLayer.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const QImage fg = m_fgLayer.scaled(sz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (bg.isNull() || fg.isNull())
            return false;
        pushUndo();
        m_bgLayer = bg;
        m_fgLayer = fg;
        updateCanvasSize();
        update();
        return true;
    }

    bool loadImage(const QString &path)
    {
        QImage loaded(path);
        if (loaded.isNull()) return false;
        m_drawing = false;
        pushUndo();
        m_doc = m_nextDoc++;
        m_docPaths.insert(m_doc, path);
        m_bgLayer = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_fgLayer = QImage(m_bgLayer.size(), QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
        updateCanvasSize();
        update();
        return true;
    }

    QImage flattened() const
    {
        QImage flat = m_bgLayer.copy();
        if (m_fgVisible) {
            QPainter p(&flat);
            p.drawImage(0, 0, m_fgLayer);
        }
        if (!m_floating.isNull()) {
            QPainter p(&flat);
            p.drawImage(m_selection.topLeft(), m_floating);
        }
        return flat;
    }

    // Writes through QSaveFile, so a failed encode never truncates the existing file.
    bool saveImage(const QString &path) const
    {
        if (!canWriteFormat(path))
            return false;
        const QByteArray format = QFileInfo(path).suffix().toLower().toLatin1();
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        if (!flattened().save(&file, format.constData())) {
            file.cancelWriting();
            return false;
        }
        return file.commit();
    }

protected:
    QImage &activeImage() { return m_activeLayer == 1 ? m_fgLayer : m_bgLayer; }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRect page(kMargin, kMargin, width() - 2 * kMargin, height() - 2 * kMargin);
        // Soft drop shadow lifting the white page off the workspace (Windows 11 Paint).
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        for (int i = 8; i >= 1; --i) {
            p.setBrush(QColor(0, 0, 0, 7));
            p.drawRoundedRect(QRectF(page.adjusted(-i, -i + 2, i, i + 2)), i, i);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        p.save();
        p.translate(kMargin, kMargin);
        p.scale(m_zoom, m_zoom);
        p.setRenderHint(QPainter::SmoothPixmapTransform, m_zoom < 1.0);
        p.drawImage(0, 0, m_bgLayer);
        if (m_fgVisible)
            p.drawImage(0, 0, m_fgLayer);
        if (m_drawing && isShapeTool()) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_strokeColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
        if (!m_floating.isNull())
            p.drawImage(m_selection.topLeft(), m_floating);
        if (!m_selection.isEmpty()) {
            p.setRenderHint(QPainter::Antialiasing, false);
            for (const auto &line : {qMakePair(QColor(Qt::white), Qt::SolidLine), qMakePair(QColor(Qt::black), Qt::DashLine)}) {
                QPen pen(line.first, 1, line.second);
                pen.setCosmetic(true);
                p.setPen(pen);
                p.setBrush(Qt::NoBrush);
                p.drawRect(m_selection);
            }
        }
        p.restore();
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        const bool left = e->button() == Qt::LeftButton;
        if (!left && e->button() != Qt::RightButton) return;
        if (m_drawing) return; // the other button is ignored until the active stroke ends
        const QPoint pt = toImage(e->position());
        if (m_tool == Magnifier) {
            if (onZoomRequested)
                onZoomRequested(left ? m_zoom * 2.0 : m_zoom / 2.0);
            return;
        }
        if (m_tool == Picker) {
            const QImage flat = flattened();
            if (flat.rect().contains(pt)) {
                if (left) m_color = flat.pixelColor(pt);
                else m_color2 = flat.pixelColor(pt);
                if (onColorPicked) onColorPicked();
            }
            return;
        }
        if (m_tool == Select) {
            if (!left) return;
            m_drawing = true;
            m_strokeButton = e->button();
            m_startPt = m_lastPt = m_curPt = pt;
            if (m_selection.contains(pt)) {
                m_movingSelection = true;
            } else {
                commitSelection();
            }
            return;
        }
        // Nothing starts in the shadow margin around the page.
        if (!m_bgLayer.rect().contains(pt)) return;
        // Windows 11 Paint: the right mouse button paints with colour 2.
        m_strokeColor = left ? m_color : m_color2;
        if (m_tool == Text) {
            bool ok = false;
            const QString txt = QInputDialog::getText(this, "Tekst toevoegen", "Typ tekst voor op het canvas:", QLineEdit::Normal, "", &ok);
            if (ok && !txt.isEmpty()) {
                pushUndo();
                QPainter p(&activeImage());
                p.setRenderHint(QPainter::TextAntialiasing);
                p.setPen(m_strokeColor);
                QFont f("Sans Serif", qMax(12, m_brushSize * 3));
                p.setFont(f);
                p.drawText(pt, txt);
                p.end();
                update();
            }
            return;
        }
        if (m_tool == Fill) {
            const QImage filled = floodFilled(activeImage(), pt, m_strokeColor);
            if (filled.isNull()) return; // same colour (nothing changes) or out of memory
            pushUndo();
            activeImage() = filled;
            update();
            return;
        }
        pushUndo();
        m_drawing = true;
        m_strokeButton = e->button();
        m_startPt = pt;
        m_lastPt = pt;
        m_curPt = pt;
        if (isFreehand()) {
            QPainter p(&activeImage());
            preparePen(p);
            p.drawPoint(m_lastPt);
            p.end();
            update();
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        const QPoint pt = toImage(e->position());
        if (onCursorMoved)
            onCursorMoved(m_bgLayer.rect().contains(pt) ? pt : QPoint(-1, -1));
        if (!m_drawing) return;
        m_curPt = pt;
        if (m_tool == Select) {
            if (!m_movingSelection) {
                m_selection = QRect(m_startPt, m_curPt).normalized().intersected(m_bgLayer.rect());
            } else if (m_curPt != m_lastPt) {
                if (m_floating.isNull()) {
                    // The first movement lifts the pixels off the layer
                    const QRect area = m_selection;
                    pushUndo(); // ends the selection
                    m_floating = activeImage().copy(area);
                    clearArea(area);
                    m_selection = area;
                    m_movingSelection = true;
                }
                m_selection.translate(m_curPt - m_lastPt);
                m_lastPt = m_curPt;
            }
            update();
            return;
        }
        if (isFreehand()) {
            QPainter p(&activeImage());
            preparePen(p);
            p.drawLine(m_lastPt, m_curPt);
            p.end();
            m_lastPt = m_curPt;
        }
        update();
    }

    void tabletEvent(QTabletEvent *e) override
    {
        // Only the pressure is kept: Qt turns an ignored pen event into the mouse event that draws
        m_pressure = e->type() == QEvent::TabletRelease ? 1.0 : qBound(0.05, double(e->pressure()), 1.0);
        e->ignore();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!m_drawing || e->button() != m_strokeButton) return;
        m_curPt = toImage(e->position());
        if (isShapeTool()) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_strokeColor, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
        m_drawing = false;
        m_movingSelection = false;
        update();
    }

    void leaveEvent(QEvent *e) override
    {
        if (onCursorMoved)
            onCursorMoved(QPoint(-1, -1));
        QWidget::leaveEvent(e);
    }

private:
    bool isShapeTool() const { return m_tool == Line || m_tool == Rect || m_tool == Ellipse || m_tool >= RoundRect; }
    // The background becomes colour 2, the layer above it transparent
    void clearArea(const QRect &area)
    {
        QPainter p(&activeImage());
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(area, m_activeLayer == 1 ? QColor(Qt::transparent) : m_color2);
    }
    bool isFreehand() const { return m_tool == Brush || m_tool == Eraser || m_tool == Pencil; }

    QPoint toImage(const QPointF &pos) const
    {
        const QPointF local = (pos - QPointF(kMargin, kMargin)) / m_zoom;
        return QPoint(qFloor(local.x()), qFloor(local.y()));
    }

    void updateCanvasSize()
    {
        setFixedSize(int(m_bgLayer.width() * m_zoom) + 2 * kMargin, int(m_bgLayer.height() * m_zoom) + 2 * kMargin);
        if (onGeometryChanged)
            onGeometryChanged();
    }

    void preparePen(QPainter &p) const
    {
        p.setRenderHint(QPainter::Antialiasing, m_tool != Pencil);
        if (m_tool == Eraser && m_activeLayer == 1)
            p.setCompositionMode(QPainter::CompositionMode_Clear);
        const QColor ink = m_tool == Eraser ? m_color2 : m_strokeColor;
        const Qt::PenCapStyle cap = m_tool == Pencil ? Qt::SquareCap : Qt::RoundCap;
        // A pen that is pressed harder draws a thicker line
        const double width = m_tool == Eraser ? m_brushSize : qMax(1.0, m_brushSize * HardwarePro::evaluateStylusPressureCurve(m_pressure, 1.0));
        p.setPen(QPen(ink, width, Qt::SolidLine, cap, Qt::RoundJoin));
    }

    void drawShape(QPainter &p, const QPoint &a, const QPoint &b) const
    {
        if (m_tool == Line) p.drawLine(a, b);
        else if (m_tool == Rect) p.drawRect(QRect(a, b).normalized());
        else if (m_tool == Ellipse) p.drawEllipse(QRect(a, b).normalized());
        else if (m_tool >= RoundRect) {
            const QRectF r = QRectF(QRect(a, b).normalized());
            if (m_tool == RoundRect) {
                const double radius = qMin(r.width(), r.height()) / 5;
                p.drawRoundedRect(r, radius, radius);
                return;
            }
            QPolygonF shape;
            if (m_tool == Triangle) {
                shape << QPointF(r.center().x(), r.top()) << r.bottomRight() << r.bottomLeft();
            } else if (m_tool == Diamond) {
                shape << QPointF(r.center().x(), r.top()) << QPointF(r.right(), r.center().y())
                      << QPointF(r.center().x(), r.bottom()) << QPointF(r.left(), r.center().y());
            } else if (m_tool == Arrow) {
                const QLineF line(a, b);
                p.drawLine(line);
                const double head = qMax(10.0, m_brushSize * 3.0);
                QLineF side(b, a);
                side.setLength(qMin(head, line.length()));
                side.setAngle(QLineF(b, a).angle() + 28);
                p.drawLine(side);
                side.setAngle(QLineF(b, a).angle() - 28);
                p.drawLine(side);
                return;
            } else {
                for (int i = 0; i < 10; ++i) {
                    const double angle = -M_PI / 2 + i * M_PI / 5, size = i % 2 ? 0.4 : 1.0;
                    shape << r.center() + QPointF(std::cos(angle) * size * r.width() / 2, std::sin(angle) * size * r.height() / 2);
                }
            }
            p.drawPolygon(shape);
        }
    }

    // Scanline flood fill (Opvulling). Returns a null image when no pixel changes or memory runs out.
    static QImage floodFilled(const QImage &img, const QPoint &start, const QColor &fill)
    {
        QImage work = img.convertToFormat(QImage::Format_ARGB32);
        if (work.isNull() || !work.rect().contains(start))
            return QImage();
        const QRgb target = work.pixel(start);
        const QRgb repl = fill.rgba();
        if (target == repl)
            return QImage();
        const int imgW = work.width();
        const int imgH = work.height();
        QList<QPoint> stack{start};
        while (!stack.isEmpty()) {
            const QPoint seed = stack.takeLast();
            int sx = seed.x();
            const int sy = seed.y();
            QRgb *row = reinterpret_cast<QRgb *>(work.scanLine(sy));
            if (row[sx] != target)
                continue;
            while (sx > 0 && row[sx - 1] == target)
                --sx;
            bool upOpen = false;
            bool downOpen = false;
            for (; sx < imgW && row[sx] == target; ++sx) {
                row[sx] = repl;
                if (sy > 0) {
                    const bool hit = reinterpret_cast<const QRgb *>(work.constScanLine(sy - 1))[sx] == target;
                    if (hit && !upOpen)
                        stack.append(QPoint(sx, sy - 1));
                    upOpen = hit;
                }
                if (sy + 1 < imgH) {
                    const bool hit = reinterpret_cast<const QRgb *>(work.constScanLine(sy + 1))[sx] == target;
                    if (hit && !downOpen)
                        stack.append(QPoint(sx, sy + 1));
                    downOpen = hit;
                }
            }
        }
        return work.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }

    struct Snapshot {
        QImage bg;
        QImage fg;
        int doc;
    };

    void restoreSnapshot(const Snapshot &snap)
    {
        m_bgLayer = snap.bg;
        m_fgLayer = snap.fg;
        const bool docChanged = snap.doc != m_doc;
        m_doc = snap.doc;
        updateCanvasSize();
        update();
        if (docChanged && onDocumentChanged)
            onDocumentChanged();
    }

    QImage m_bgLayer;
    QImage m_fgLayer;
    QRect m_selection;
    QImage m_floating;
    bool m_movingSelection = false;
    QList<Snapshot> m_undo;
    QList<Snapshot> m_redo;
    int m_doc = 0;
    int m_nextDoc = 1;
    QHash<int, QString> m_docPaths;
    Qt::MouseButton m_strokeButton = Qt::NoButton;
    Tool m_tool = Brush;
    double m_pressure = 1.0; // of the pen; a mouse always presses fully
    QColor m_color = QColor("#000000");
    QColor m_color2 = QColor("#ffffff");
    QColor m_strokeColor = QColor("#000000");
    int m_brushSize = 4;
    int m_activeLayer = 0;
    double m_zoom = 1.0;
    bool m_fgVisible = true;
    bool m_drawing = false;
    QPoint m_startPt;
    QPoint m_lastPt;
    QPoint m_curPt;
};

PaintApp::PaintApp(QWidget *parent)
    : QWidget(parent)
    , m_canvas(new PaintCanvas(this))
    , m_status(new QLabel(this))
{
    setWindowTitle("Paint");
    resize(1080, 700);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // --- Menu row: Bestand / Bewerken / Weergave + undo/redo -------------
    auto *menuRow = new QWidget(this);
    menuRow->setObjectName("paintMenuRow");
    menuRow->setAttribute(Qt::WA_StyledBackground, true);
    auto *ml = new QHBoxLayout(menuRow);
    ml->setContentsMargins(6, 2, 6, 2);
    ml->setSpacing(2);
    auto *menuBar = new QMenuBar(menuRow);
    menuBar->setObjectName("paintMenuBar");
    menuBar->setNativeMenuBar(false);
    QMenu *fileMenu = menuBar->addMenu("Bestand");
    QMenu *editMenu = menuBar->addMenu("Bewerken");
    QMenu *viewMenu = menuBar->addMenu("Weergave");
    ml->addWidget(menuBar);
    auto *menuSep = new QFrame(menuRow);
    menuSep->setObjectName("groupSep");
    menuSep->setFixedSize(1, 20);
    ml->addSpacing(4);
    ml->addWidget(menuSep);
    ml->addSpacing(4);
    auto *btnUndo = iconButton(menuRow, "undo", "Ongedaan maken (Ctrl+Z)");
    btnUndo->setObjectName("paintUndo");
    auto *btnRedo = iconButton(menuRow, "redo", "Opnieuw (Ctrl+Y)");
    btnRedo->setObjectName("paintRedo");
    ml->addWidget(btnUndo);
    ml->addWidget(btnRedo);
    ml->addStretch();

    // Menu entry + window shortcut; the key is shown via the menu's tab column.
    auto bind = [this](QMenu *menu, const QString &text, const QKeySequence &seq, const std::function<void()> &fn) {
        QString label = text;
        if (!seq.isEmpty()) {
            label += QStringLiteral("\t") + seq.toString(QKeySequence::NativeText);
            addShortcut(this, seq, fn);
        }
        QAction *a = menu->addAction(label);
        connect(a, &QAction::triggered, this, fn);
        return a;
    };

    const std::function<void()> doSaveAs = [this] {
        QString start = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/tekening.png";
        if (!m_currentPath.isEmpty()) {
            // Formats Paint cannot write (GIF) are offered as PNG next to the original.
            const QFileInfo cur(m_currentPath);
            start = PaintCanvas::canWriteFormat(m_currentPath)
                ? m_currentPath : cur.absolutePath() + QLatin1Char('/') + cur.completeBaseName() + ".png";
        }
        QString p = QFileDialog::getSaveFileName(this, "Opslaan als", start, "PNG (*.png);;JPEG (*.jpg);;BMP (*.bmp)");
        if (p.isEmpty())
            return;
        if (QFileInfo(p).suffix().isEmpty()) {
            p += ".png";
            // The dialog only confirmed the name without extension: ask again for the real target.
            if (QFileInfo::exists(p)) {
                QMessageBox box(QMessageBox::NoIcon, "Opslaan als",
                                QFileInfo(p).fileName() + " bestaat al.\nWilt u het bestand vervangen?",
                                QMessageBox::NoButton, this);
                box.setTextFormat(Qt::PlainText); // the file name is shown literally, never as markup
                QPushButton *replace = box.addButton("Vervangen", QMessageBox::AcceptRole);
                box.addButton("Annuleren", QMessageBox::RejectRole);
                box.exec();
                if (box.clickedButton() != replace)
                    return;
            }
        }
        if (!m_canvas->saveImage(p)) {
            m_status->setText("Kan het bestand niet opslaan: " + p);
            return;
        }
        m_currentPath = p;
        m_canvas->setDocumentPath(p);
        setWindowTitle(QFileInfo(p).fileName() + " — Paint");
        m_status->setText("Opgeslagen: " + p);
    };
    const std::function<void()> doUndo = [this] { m_canvas->undo(); };
    const std::function<void()> doRedo = [this] { m_canvas->redo(); };
    const std::function<void()> doRotate = [this] { m_canvas->rotateRight(); m_status->setText("Afbeelding 90° rechtsom gedraaid."); };
    const std::function<void()> doResize = [this] {
        bool ok = false;
        const int pct = QInputDialog::getInt(this, "Formaat wijzigen", "Percentage (horizontaal en verticaal):", 100, 1, 500, 1, &ok);
        if (!ok || pct == 100) return;
        const QSize cur = m_canvas->imageSize();
        if (!m_canvas->resizeImage(QSize(qMax(1, cur.width() * pct / 100), qMax(1, cur.height() * pct / 100))))
            m_status->setText("Onvoldoende geheugen om het formaat te wijzigen.");
    };

    bind(fileMenu, "Nieuw", QKeySequence::New, [this] {
        m_canvas->newImage();
        m_currentPath.clear();
        setWindowTitle("Paint");
        m_status->setText(QString());
    });
    bind(fileMenu, "Openen…", QKeySequence::Open, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", QDir::homePath(), "Afbeeldingen (*.png *.jpg *.jpeg *.bmp)");
        if (!p.isEmpty()) openImage(p);
    });
    bind(fileMenu, "Opslaan", QKeySequence::Save, [this, doSaveAs] {
        // Never write over a file in a format Paint cannot encode: ask for a new target instead.
        if (m_currentPath.isEmpty() || !PaintCanvas::canWriteFormat(m_currentPath)) {
            doSaveAs();
            return;
        }
        if (m_canvas->saveImage(m_currentPath))
            m_status->setText("Opgeslagen: " + m_currentPath);
        else
            m_status->setText("Kan het bestand niet opslaan: " + m_currentPath);
    });
    bind(fileMenu, "Opslaan als…", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), doSaveAs);
    fileMenu->addSeparator();
    bind(fileMenu, "Afdrukken…", QKeySequence::Print, [this] { printCanvas(false); });
    bind(fileMenu, "Afdrukvoorbeeld", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), [this] { printCanvas(true); });

    bind(editMenu, "Ongedaan maken", QKeySequence::Undo, doUndo);
    bind(editMenu, "Opnieuw", QKeySequence(Qt::CTRL | Qt::Key_Y), doRedo);
    editMenu->addSeparator();
    bind(editMenu, "Knippen", QKeySequence::Cut, [this] {
        if (!m_canvas->hasSelection()) return;
        QApplication::clipboard()->setImage(m_canvas->selectedImage());
        m_canvas->deleteSelection();
    });
    bind(editMenu, "Kopiëren", QKeySequence::Copy, [this] {
        if (m_canvas->hasSelection())
            QApplication::clipboard()->setImage(m_canvas->selectedImage());
    });
    bind(editMenu, "Plakken", QKeySequence::Paste, [this] {
        const QImage img = QApplication::clipboard()->image();
        if (img.isNull()) {
            m_status->setText("Er staat geen afbeelding op het klembord.");
            return;
        }
        if (auto *select = findChild<QToolButton *>("paintSelect"))
            select->click();
        m_canvas->pasteImage(img);
    });
    bind(editMenu, "Alles selecteren", QKeySequence::SelectAll, [this] {
        if (auto *select = findChild<QToolButton *>("paintSelect"))
            select->click();
        m_canvas->selectAll();
    });
    bind(editMenu, "Selectie wissen", QKeySequence(Qt::Key_Delete), [this] { m_canvas->deleteSelection(); });
    bind(editMenu, "Bijsnijden", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X), [this] {
        m_status->setText(m_canvas->cropToSelection() ? "Afbeelding bijgesneden." : "Selecteer eerst een deel van de afbeelding.");
    });
    editMenu->addSeparator();
    bind(editMenu, "Draaien (90° rechtsom)", QKeySequence(), doRotate);
    bind(editMenu, "Formaat wijzigen…", QKeySequence(Qt::CTRL | Qt::Key_W), doResize);
    editMenu->addSeparator();
    bind(editMenu, "Alles wissen", QKeySequence(), [this] { m_canvas->clearCanvas(Qt::white); });

    connect(btnUndo, &QToolButton::clicked, this, doUndo);
    connect(btnRedo, &QToolButton::clicked, this, doRedo);

    // --- Ribbon with captioned groups --------------------------------------
    auto *ribbon = new QWidget(this);
    ribbon->setObjectName("ribbon");
    ribbon->setAttribute(Qt::WA_StyledBackground, true);
    auto *rl = new QHBoxLayout(ribbon);
    rl->setContentsMargins(12, 6, 12, 4);
    rl->setSpacing(12);

    auto addGroup = [ribbon, rl](const QString &caption, QLayout *content) {
        if (rl->count() > 0) {
            auto *gsep = new QFrame(ribbon);
            gsep->setObjectName("groupSep");
            gsep->setFixedWidth(1);
            rl->addWidget(gsep);
        }
        auto *grp = new QWidget(ribbon);
        auto *gl = new QVBoxLayout(grp);
        gl->setContentsMargins(0, 0, 0, 0);
        gl->setSpacing(2);
        content->setContentsMargins(0, 0, 0, 0);
        auto *box = new QWidget(grp);
        box->setLayout(content);
        gl->addWidget(box, 1, Qt::AlignCenter);
        auto *cap = new QLabel(caption, grp);
        cap->setObjectName("groupCaption");
        cap->setAlignment(Qt::AlignHCenter);
        gl->addWidget(cap);
        rl->addWidget(grp);
    };

    auto *toolGroup = new QButtonGroup(this);
    toolGroup->setExclusive(true);
    auto toolBtn = [ribbon, toolGroup](const QString &glyph, const QString &tip, int tool) {
        auto *b = iconButton(ribbon, glyph, tip, 18);
        b->setCheckable(true);
        b->setFixedSize(32, 32);
        toolGroup->addButton(b, tool);
        return b;
    };
    connect(toolGroup, &QButtonGroup::idClicked, this, [this](int id) { selectTool(id); });

    // Afbeelding
    {
        auto *lay = new QVBoxLayout;
        lay->setSpacing(2);
        auto *rot = iconButton(ribbon, "rotate", "Draaien (90° rechtsom)", 18);
        rot->setObjectName("paintRotate");
        rot->setFixedSize(32, 32);
        auto *rsz = iconButton(ribbon, "resize", "Formaat wijzigen (Ctrl+W)", 18);
        rsz->setObjectName("paintResize");
        rsz->setFixedSize(32, 32);
        connect(rot, &QToolButton::clicked, this, doRotate);
        connect(rsz, &QToolButton::clicked, this, doResize);
        lay->addWidget(rot);
        lay->addWidget(rsz);
        auto *select = toolBtn("select_all", "Selecteren", PaintCanvas::Select);
        select->setObjectName("paintSelect");
        lay->insertWidget(0, select);
        addGroup("Afbeelding", lay);
    }
    // Hulpmiddelen
    {
        auto *lay = new QGridLayout;
        lay->setSpacing(2);
        lay->addWidget(toolBtn("pencil", "Potlood", PaintCanvas::Pencil), 0, 0);
        lay->addWidget(toolBtn("fill", "Opvulling", PaintCanvas::Fill), 0, 1);
        lay->addWidget(toolBtn("font", "Tekst", PaintCanvas::Text), 0, 2);
        lay->addWidget(toolBtn("eraser", "Gum", PaintCanvas::Eraser), 1, 0);
        lay->addWidget(toolBtn("picker", "Kleurenkiezer", PaintCanvas::Picker), 1, 1);
        lay->addWidget(toolBtn("search", "Vergrootglas", PaintCanvas::Magnifier), 1, 2);
        addGroup("Hulpmiddelen", lay);
    }
    // Penselen
    {
        auto *lay = new QHBoxLayout;
        auto *brushBtn = toolBtn("brush", "Penselen", PaintCanvas::Brush);
        brushBtn->setObjectName("paintBrushes");
        brushBtn->setFixedSize(52, 52);
        setGlyph(brushBtn, "brush", 26);
        brushBtn->setPopupMode(QToolButton::MenuButtonPopup);
        auto *brushMenu = new QMenu(brushBtn);
        QAction *brushAct = brushMenu->addAction("Penseel");
        connect(brushAct, &QAction::triggered, this, [brushBtn] { brushBtn->click(); });
        brushBtn->setMenu(brushMenu);
        brushBtn->setChecked(true);
        lay->addWidget(brushBtn);
        addGroup("Penselen", lay);
    }
    // Vormen
    {
        auto *lay = new QGridLayout;
        lay->setSpacing(2);
        lay->addWidget(toolBtn("line", "Lijn", PaintCanvas::Line), 0, 0);
        lay->addWidget(toolBtn("rect", "Rechthoek", PaintCanvas::Rect), 0, 1);
        lay->addWidget(toolBtn("ellipse", "Ovaal", PaintCanvas::Ellipse), 0, 2);
        auto *moreShapes = iconButton(ribbon, "more", "Meer vormen", 18);
        moreShapes->setFixedSize(32, 32);
        moreShapes->setPopupMode(QToolButton::InstantPopup);
        auto *shapeMenu = new QMenu(moreShapes);
        const QList<QPair<QString, int>> shapes{{"Afgeronde rechthoek", PaintCanvas::RoundRect}, {"Driehoek", PaintCanvas::Triangle},
                                                {"Pijl", PaintCanvas::Arrow}, {"Ruit", PaintCanvas::Diamond}, {"Ster", PaintCanvas::Star}};
        for (const auto &shape : shapes) {
            connect(shapeMenu->addAction(shape.first), &QAction::triggered, this, [this, toolGroup, tool = shape.second] {
                // No tool button is pressed for these
                toolGroup->setExclusive(false);
                if (toolGroup->checkedButton()) toolGroup->checkedButton()->setChecked(false);
                toolGroup->setExclusive(true);
                selectTool(tool);
            });
        }
        moreShapes->setMenu(shapeMenu);
        lay->addWidget(moreShapes, 1, 0);
        addGroup("Vormen", lay);
    }
    // Grootte
    {
        auto *lay = new QHBoxLayout;
        auto *sizeBtn = iconButton(ribbon, "linewidth", "Grootte", 26);
        sizeBtn->setObjectName("paintSize");
        sizeBtn->setFixedSize(52, 52);
        sizeBtn->setPopupMode(QToolButton::InstantPopup);
        auto *sizeMenu = new QMenu(sizeBtn);
        auto *sizeGroup = new QActionGroup(sizeMenu);
        for (int px : {1, 2, 4, 8, 12, 20, 32}) {
            QAction *a = sizeMenu->addAction(QString("%1 px").arg(px));
            a->setCheckable(true);
            a->setChecked(px == 4);
            sizeGroup->addAction(a);
            connect(a, &QAction::triggered, this, [this, px] {
                m_canvas->setBrushSize(px);
                m_status->setText(QString("Grootte: %1 px").arg(px));
            });
        }
        sizeBtn->setMenu(sizeMenu);
        lay->addWidget(sizeBtn);
        addGroup("Grootte", lay);
    }
    // Kleuren
    {
        auto *lay = new QHBoxLayout;
        lay->setSpacing(10);
        m_color1Btn = new QPushButton(ribbon);
        m_color1Btn->setObjectName("paintColor1");
        m_color1Btn->setToolTip("Kleur 1 (linkermuisknop)");
        m_color1Btn->setFixedSize(32, 32);
        m_color1Btn->setAccessibleName("Kleur 1");
        m_color1Btn->setFocusPolicy(Qt::TabFocus);
        m_color2Btn = new QPushButton(ribbon);
        m_color2Btn->setObjectName("paintColor2");
        m_color2Btn->setToolTip("Kleur 2 (rechtermuisknop en gum)");
        m_color2Btn->setFixedSize(26, 26);
        m_color2Btn->setAccessibleName("Kleur 2");
        m_color2Btn->setFocusPolicy(Qt::TabFocus);
        connect(m_color1Btn, &QPushButton::clicked, this, [this] { m_activeColor = 0; refreshColorSwatches(); });
        connect(m_color2Btn, &QPushButton::clicked, this, [this] { m_activeColor = 1; refreshColorSwatches(); });
        lay->addWidget(m_color1Btn, 0, Qt::AlignVCenter);
        lay->addWidget(m_color2Btn, 0, Qt::AlignVCenter);

        auto applyColor = [this](const QColor &c) {
            if (m_activeColor == 0)
                m_canvas->setColor(c);
            else
                m_canvas->setSecondaryColor(c);
            refreshColorSwatches();
        };
        static const char *const paletteHex[20] = {
            "#000000", "#7f7f7f", "#880015", "#ed1c24", "#ff7f27", "#fff200", "#22b14c", "#00a2e8", "#3f48cc", "#a349a4",
            "#ffffff", "#c3c3c3", "#b97a57", "#ffaec9", "#ffc90e", "#efe4b0", "#b5e61d", "#99d9ea", "#7092be", "#c8bfe7"};
        static const char *const paletteNames[20] = {
            "Zwart", "Grijs", "Donkerrood", "Rood", "Oranje", "Geel", "Groen", "Turquoise", "Indigo", "Paars",
            "Wit", "Lichtgrijs", "Bruin", "Roze", "Goud", "Lichtgeel", "Limoen", "Lichtturquoise", "Blauwgrijs", "Lavendel"};
        auto *grid = new QGridLayout;
        grid->setSpacing(4);
        for (int i = 0; i < 20; ++i) {
            const QColor col(paletteHex[i]);
            auto *sw = new QPushButton(ribbon);
            sw->setObjectName("paletteSwatch");
            sw->setFixedSize(20, 20);
            sw->setFocusPolicy(Qt::TabFocus);
            sw->setToolTip(QString::fromUtf8(paletteNames[i]));
            sw->setAccessibleName(QString::fromUtf8(paletteNames[i]));
            sw->setProperty("swatchColor", col); // styled in refreshColorSwatches()
            connect(sw, &QPushButton::clicked, this, [applyColor, col] { applyColor(col); });
            grid->addWidget(sw, i / 10, i % 10);
        }
        lay->addLayout(grid);
        auto *editColors = iconButton(ribbon, "palette", "Kleuren bewerken", 24);
        editColors->setObjectName("paintEditColors");
        editColors->setText("Kleuren bewerken");
        editColors->setToolButtonStyle(Qt::ToolButtonIconOnly);
        editColors->setFixedSize(40, 40);
        connect(editColors, &QToolButton::clicked, this, [this, applyColor] {
            const QColor cur = m_activeColor == 0 ? m_canvas->color() : m_canvas->secondaryColor();
            const QColor c = QColorDialog::getColor(cur, this, "Kleuren bewerken");
            if (c.isValid()) applyColor(c);
        });
        lay->addWidget(editColors, 0, Qt::AlignVCenter);
        addGroup("Kleuren", lay);
    }
    // Lagen (Arento extension, kept from the previous Paint)
    {
        auto *lay = new QVBoxLayout;
        lay->setSpacing(4);
        auto *layerCombo = new QComboBox(ribbon);
        layerCombo->addItems({"Laag 1 (Achtergrond)", "Laag 2 (Voorgrond)"});
        auto *row = new QHBoxLayout;
        auto *fgVisChk = new QCheckBox("Laag 2", ribbon);
        fgVisChk->setChecked(true);
        auto *btnMerge = new QPushButton("Samenvoegen", ribbon);
        btnMerge->setObjectName("smallBtn");
        btnMerge->setFocusPolicy(Qt::NoFocus);
        row->addWidget(fgVisChk);
        row->addWidget(btnMerge);
        lay->addWidget(layerCombo);
        lay->addLayout(row);
        connect(layerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
            m_canvas->setActiveLayer(idx);
            m_status->setText(idx == 1 ? "Actieve laag: Voorgrond (transparant)" : "Actieve laag: Achtergrond");
        });
        connect(fgVisChk, &QCheckBox::toggled, this, [this](bool on) { m_canvas->setForegroundVisible(on); });
        connect(btnMerge, &QPushButton::clicked, this, [this] {
            m_canvas->mergeLayers();
            m_status->setText("Lagen samengevoegd naar Achtergrond.");
        });
        addGroup("Lagen", lay);
    }
    rl->addStretch();

    // --- Workspace ------------------------------------------------------------
    auto *sc = new QScrollArea(this);
    sc->setObjectName("paintWorkspace");
    sc->setWidget(m_canvas);
    sc->setAlignment(Qt::AlignCenter);
    sc->setFrameShape(QFrame::NoFrame);
    sc->viewport()->setObjectName("paintViewport");

    // --- Status bar: cursor, canvas size, zoom ----------------------------------
    auto *status = new QWidget(this);
    status->setObjectName("paintStatus");
    status->setAttribute(Qt::WA_StyledBackground, true);
    status->setFixedHeight(32);
    auto *sl = new QHBoxLayout(status);
    sl->setContentsMargins(12, 2, 12, 2);
    sl->setSpacing(6);
    auto statusIcon = [status](const QString &glyph) {
        auto *l = new QLabel(status);
        l->setFixedSize(16, 16);
        setGlyph(l, glyph, 14);
        return l;
    };
    m_cursorLabel = new QLabel(status);
    m_cursorLabel->setObjectName("paintCursorLabel");
    m_cursorLabel->setMinimumWidth(110);
    m_sizeLabel = new QLabel(status);
    m_sizeLabel->setObjectName("paintCanvasSizeLabel");
    m_sizeLabel->setMinimumWidth(110);
    m_status->setObjectName("paintMessage");
    m_zoomLabel = new QLabel("100%", status);
    m_zoomLabel->setObjectName("paintZoomLabel");
    m_zoomLabel->setMinimumWidth(44);
    m_zoomLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *zoomOutBtn = iconButton(status, "zoom_out", "Uitzoomen", 14);
    m_zoomSlider = new QSlider(Qt::Horizontal, status);
    m_zoomSlider->setObjectName("paintZoomSlider");
    m_zoomSlider->setRange(10, 800);
    m_zoomSlider->setValue(100);
    m_zoomSlider->setFixedWidth(140);
    m_zoomSlider->setFocusPolicy(Qt::NoFocus);
    m_zoomSlider->setToolTip("Zoomen");
    auto *zoomInBtn = iconButton(status, "zoom_in", "Inzoomen", 14);
    sl->addWidget(statusIcon("mouse"));
    sl->addWidget(m_cursorLabel);
    sl->addWidget(statusIcon("resize"));
    sl->addWidget(m_sizeLabel);
    sl->addWidget(m_status, 1);
    sl->addWidget(m_zoomLabel);
    sl->addWidget(zoomOutBtn);
    sl->addWidget(m_zoomSlider);
    sl->addWidget(zoomInBtn);

    const std::function<void(int)> zoomStep = [this](int dir) {
        static const int steps[] = {10, 25, 50, 75, 100, 125, 150, 200, 300, 400, 500, 600, 700, 800};
        const int cur = m_zoomSlider->value();
        int target = cur;
        if (dir > 0) {
            for (int st : steps) {
                if (st > cur) { target = st; break; }
            }
        } else {
            for (int st : steps) {
                if (st < cur) target = st;
            }
        }
        setZoomPercent(target);
    };
    connect(m_zoomSlider, &QSlider::valueChanged, this, [this](int v) {
        m_canvas->setZoom(v / 100.0);
        m_zoomLabel->setText(QString("%1%").arg(v));
    });
    connect(zoomOutBtn, &QToolButton::clicked, this, [zoomStep] { zoomStep(-1); });
    connect(zoomInBtn, &QToolButton::clicked, this, [zoomStep] { zoomStep(1); });

    bind(viewMenu, "Inzoomen", QKeySequence::ZoomIn, [zoomStep] { zoomStep(1); });
    bind(viewMenu, "Uitzoomen", QKeySequence::ZoomOut, [zoomStep] { zoomStep(-1); });
    bind(viewMenu, "Ware grootte (100%)", QKeySequence(Qt::CTRL | Qt::Key_0), [this] { setZoomPercent(100); });
    viewMenu->addSeparator();
    QAction *statusAct = viewMenu->addAction("Statusbalk");
    statusAct->setCheckable(true);
    statusAct->setChecked(true);
    connect(statusAct, &QAction::toggled, status, &QWidget::setVisible);

    m_canvas->onCursorMoved = [this](const QPoint &pt) {
        m_cursorLabel->setText(pt.x() < 0 ? QString() : QString("%1, %2 px").arg(pt.x()).arg(pt.y()));
    };
    m_canvas->onGeometryChanged = [this] { refreshStatus(); };
    m_canvas->onColorPicked = [this] {
        refreshColorSwatches();
        m_status->setText("Kleur overgenomen met de kleurenkiezer.");
    };
    m_canvas->onZoomRequested = [this](double z) { setZoomPercent(qRound(z * 100.0)); };
    // Undo across "Openen"/"Nieuw" brings back that document's own save path.
    m_canvas->onDocumentChanged = [this] {
        m_currentPath = m_canvas->documentPath();
        setWindowTitle(m_currentPath.isEmpty() ? QStringLiteral("Paint") : QFileInfo(m_currentPath).fileName() + " — Paint");
        refreshStatus();
    };

    vl->addWidget(menuRow);
    vl->addWidget(ribbon);
    vl->addWidget(sc, 1);
    vl->addWidget(status);
    setFocusPolicy(Qt::StrongFocus);
    refreshStatus();
    setDarkTheme(false);
}

void PaintApp::selectTool(int tool)
{
    QString name;
    switch (tool) {
    case PaintCanvas::Pencil: name = "Potlood"; break;
    case PaintCanvas::Fill: name = "Opvulling"; break;
    case PaintCanvas::Text: name = "Tekst (klik op canvas)"; break;
    case PaintCanvas::Eraser: name = "Gum"; break;
    case PaintCanvas::Picker: name = "Kleurenkiezer"; break;
    case PaintCanvas::Magnifier: name = "Vergrootglas (rechtermuisknop: uitzoomen)"; break;
    case PaintCanvas::Line: name = "Lijn"; break;
    case PaintCanvas::Rect: name = "Rechthoek"; break;
    case PaintCanvas::Ellipse: name = "Ovaal"; break;
    case PaintCanvas::Select: name = "Selecteren (sleep binnen het kader om te verplaatsen)"; break;
    case PaintCanvas::RoundRect: name = "Afgeronde rechthoek"; break;
    case PaintCanvas::Triangle: name = "Driehoek"; break;
    case PaintCanvas::Arrow: name = "Pijl"; break;
    case PaintCanvas::Diamond: name = "Ruit"; break;
    case PaintCanvas::Star: name = "Ster"; break;
    default: name = "Penseel"; tool = PaintCanvas::Brush; break;
    }
    m_canvas->setTool(static_cast<PaintCanvas::Tool>(tool));
    m_status->setText("Gereedschap: " + name);
}

void PaintApp::setZoomPercent(int pct)
{
    if (m_zoomSlider)
        m_zoomSlider->setValue(qBound(m_zoomSlider->minimum(), pct, m_zoomSlider->maximum()));
}

void PaintApp::refreshStatus()
{
    if (!m_sizeLabel)
        return;
    const QSize sz = m_canvas->imageSize();
    m_sizeLabel->setText(QString("%1 × %2 px").arg(sz.width()).arg(sz.height()));
}

void PaintApp::refreshColorSwatches()
{
    if (!m_color1Btn || !m_color2Btn)
        return;
    const QColor accent = ArentoTheme::tokens(m_dark).accent;
    const QString idle = m_dark ? "#5a5a5a" : "#b0b0b0";
    const QString ring = m_dark ? "#ffffff" : "#000000"; // keyboard focus
    auto style = [&accent, &idle, &ring](QPushButton *b, const QColor &c, bool active, int radius) {
        b->setStyleSheet(QString("QPushButton { background: %1; border: %2px solid %3; border-radius: %4px; }"
                                 "QPushButton:focus { border: 3px solid %5; }")
                             .arg(c.name())
                             .arg(active ? 2 : 1)
                             .arg(active ? accent.name() : idle)
                             .arg(radius)
                             .arg(ring));
    };
    style(m_color1Btn, m_canvas->color(), m_activeColor == 0, 16);
    style(m_color2Btn, m_canvas->secondaryColor(), m_activeColor == 1, 13);
    const auto swatches = findChildren<QPushButton *>(QStringLiteral("paletteSwatch"));
    for (QPushButton *sw : swatches)
        sw->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid rgba(128,128,128,150); border-radius: 10px; }"
                                  "QPushButton:hover { border: 2px solid rgba(128,128,128,230); }"
                                  "QPushButton:focus { border: 2px solid %2; }")
                              .arg(sw->property("swatchColor").value<QColor>().name(), ring));
}

bool PaintApp::openImage(const QString &path)
{
    if (!m_canvas->loadImage(path))
        return false;
    m_currentPath = path;
    setWindowTitle(QFileInfo(path).fileName() + " — Paint");
    m_status->setText("Geopend: " + path);
    refreshStatus();
    return true;
}

void PaintApp::printCanvas(bool preview)
{
    const QString name = m_currentPath.isEmpty() ? QStringLiteral("Tekening") : QFileInfo(m_currentPath).fileName();
    if (ArentoPrint::printImage(this, m_canvas->flattened(), name, preview) && !preview)
        m_status->setText("Afgedrukt: " + name);
}

void PaintApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    const ArentoTheme::Tokens t = ArentoTheme::tokens(dark);
    const QString fg = t.textPrimary.name();
    const QString sub = t.textSecondary.name();
    const QString chrome = dark ? "#202020" : "#f3f3f3";
    const QString ribbonBg = dark ? "#2b2b2b" : "#fbfbfb";
    const QString work = dark ? "#1b1b1b" : "#e3e6ea";
    const QString line = dark ? "#3a3a3a" : "#e0e0e0";
    const QString hover = dark ? "rgba(255,255,255,20)" : "rgba(0,0,0,13)";
    const QString checked = dark ? "rgba(255,255,255,28)" : "rgba(0,0,0,18)";
    setStyleSheet(
        "PaintApp { background: " + chrome + "; color: " + fg + "; }"
        "QWidget#paintMenuRow { background: " + chrome + "; }"
        "QMenuBar#paintMenuBar { background: transparent; color: " + fg + "; font-size: 13px; }"
        "QMenuBar#paintMenuBar::item { background: transparent; padding: 5px 10px; border-radius: 4px; }"
        "QMenuBar#paintMenuBar::item:selected { background: " + hover + "; }"
        "QWidget#ribbon { background: " + ribbonBg + "; border-top: 1px solid " + line + "; border-bottom: 1px solid " + line + "; }"
        "QLabel#groupCaption { color: " + sub + "; font-size: 11px; background: transparent; }"
        "QFrame#groupSep { background: " + line + "; border: none; }"
        "QToolButton[iconBtn=\"true\"] { background: transparent; color: " + fg + "; border: 1px solid transparent; border-radius: 4px; padding: 3px; }"
        "QToolButton[iconBtn=\"true\"]:hover { background: " + hover + "; }"
        "QToolButton[iconBtn=\"true\"]:checked { background: " + checked + "; border: 1px solid " + line + "; }"
        "QToolButton[iconBtn=\"true\"]:focus { border: 1px solid " + fg + "; }"
        "QToolButton::menu-indicator { image: none; width: 0px; }"
        "QToolButton::menu-button { border: none; width: 12px; }"
        "QCheckBox { color: " + fg + "; font-size: 12px; }"
        "QPushButton#smallBtn { background: transparent; color: " + fg + "; border: 1px solid " + line + "; border-radius: 4px; padding: 3px 8px; font-size: 12px; }"
        "QPushButton#smallBtn:hover { background: " + hover + "; }"
        "QScrollArea#paintWorkspace, QWidget#paintViewport { background: " + work + "; border: none; }"
        "QWidget#paintStatus { background: " + chrome + "; border-top: 1px solid " + line + "; }"
        "QWidget#paintStatus QLabel { color: " + fg + "; font-size: 12px; background: transparent; }");
    retintGlyphs(this, dark);
    refreshColorSwatches();
}

// ============================================================================
// 3. ClockApp (Windows 11 Klok: Focus, Timer, Alarm, Stopwatch, Wereldklok)
// ============================================================================
namespace {

// Page with a scrolling body and a floating accent "+" button bottom-right.
class FabPage : public QWidget
{
public:
    explicit FabPage(QWidget *parent) : QWidget(parent) {}
    QPushButton *fab = nullptr;

protected:
    void resizeEvent(QResizeEvent *e) override
    {
        QWidget::resizeEvent(e);
        if (fab) {
            fab->move(width() - fab->width() - 24, height() - fab->height() - 24);
            fab->raise();
        }
    }
};

FabPage *makeClockPage(QWidget *parent, const QString &title, QVBoxLayout **body, const QString &fabTip)
{
    auto *page = new FabPage(parent);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);
    auto *ttl = new QLabel(title, page);
    ttl->setObjectName("clockTitle");
    auto *head = new QHBoxLayout; // a style sheet drops the margins of the label itself
    head->setContentsMargins(36, 28, 36, 12);
    head->addWidget(ttl);
    vl->addLayout(head);
    auto *scroll = new QScrollArea(page);
    scroll->setObjectName("clockScroll");
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->viewport()->setAutoFillBackground(false);
    auto *inner = new QWidget(scroll);
    inner->setObjectName("clockScrollBody");
    auto *il = new QVBoxLayout(inner);
    il->setContentsMargins(36, 4, 36, 96);
    il->setSpacing(12);
    scroll->setWidget(inner);
    vl->addWidget(scroll, 1);
    if (!fabTip.isEmpty()) {
        auto *fabBtn = new QPushButton(page);
        fabBtn->setObjectName("fabBtn");
        fabBtn->setFixedSize(48, 48);
        fabBtn->setToolTip(fabTip);
        fabBtn->setAccessibleName(fabTip);
        fabBtn->setCursor(Qt::PointingHandCursor);
        setGlyph(fabBtn, "add", 18, true);
        page->fab = fabBtn;
    }
    *body = il;
    return page;
}

// Circular progress ring with the remaining time inside (Klok timer card).
class TimerRing : public QWidget
{
public:
    explicit TimerRing(QWidget *parent) : QWidget(parent) { setFixedSize(176, 176); }
    void setState(double fraction, const QString &text)
    {
        m_fraction = qBound(0.0, fraction, 1.0);
        m_text = text;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const bool dark = appIsDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(8, 8, -8, -8);
        p.setPen(QPen(dark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 30), 6, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(r);
        if (m_fraction > 0.0) {
            p.setPen(QPen(ArentoTheme::tokens(dark).accent, 6, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(r, 90 * 16, -int(m_fraction * 360.0 * 16.0));
        }
        p.setPen(dark ? QColor("#ffffff") : QColor("#1a1a1a"));
        QFont f = font();
        f.setPixelSize(30);
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.drawText(rect(), Qt::AlignCenter, m_text);
    }

private:
    double m_fraction = 1.0;
    QString m_text;
};

// Windows 11 toggle switch for alarm cards.
class AlarmSwitch : public QAbstractButton
{
public:
    explicit AlarmSwitch(QWidget *parent) : QAbstractButton(parent)
    {
        setCheckable(true);
        setFixedSize(44, 24); // 2 px around the track holds the keyboard focus ring
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        const bool dark = appIsDark(this);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF track = QRectF(rect()).adjusted(2.8, 2.8, -2.8, -2.8);
        const qreal radius = track.height() / 2.0;
        if (isChecked()) {
            p.setPen(Qt::NoPen);
            p.setBrush(ArentoTheme::tokens(dark).accent);
            p.drawRoundedRect(track, radius, radius);
            p.setBrush(dark ? QColor("#000000") : QColor("#ffffff"));
            p.drawEllipse(QPointF(width() - 12.0, height() / 2.0), 6.0, 6.0);
        } else {
            p.setPen(QPen(dark ? QColor("#9a9aa2") : QColor("#7a7a82"), 1.2));
            p.setBrush(dark ? QColor("#2a2a30") : QColor("#ffffff"));
            p.drawRoundedRect(track, radius, radius);
            p.setPen(Qt::NoPen);
            p.setBrush(dark ? QColor("#cccccc") : QColor("#5a5a62"));
            p.drawEllipse(QPointF(12.0, height() / 2.0), 6.0, 6.0);
        }
        if (hasFocus()) {
            const QRectF ring = QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75);
            p.setPen(QPen(ArentoTheme::tokens(dark).textPrimary, 1.5));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(ring, ring.height() / 2.0, ring.height() / 2.0);
        }
    }
};

QPushButton *roundButton(QWidget *parent, const QString &glyph, const QString &tip, bool accent, int size = 40)
{
    auto *b = new QPushButton(parent);
    b->setObjectName(accent ? "accentRoundBtn" : "roundBtn");
    b->setFixedSize(size, size);
    b->setToolTip(tip);
    b->setAccessibleName(tip);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::TabFocus); // focus ring via the :focus rules in ClockApp::setDarkTheme()
    setGlyph(b, glyph, 16, accent);
    return b;
}

QString formatHms(int secs)
{
    return QString("%1:%2:%3").arg(secs / 3600, 2, 10, QChar('0'))
        .arg((secs / 60) % 60, 2, 10, QChar('0')).arg(secs % 60, 2, 10, QChar('0'));
}

// An empty tz is the "Lokale tijd" card: it follows the current system zone on every update.
void updateWorldClockLabels(QLabel *timeLbl, const QByteArray &tz)
{
    const QDateTime nowLocal = QDateTime::currentDateTime().toTimeZone(QTimeZone::systemTimeZone());
    const QDateTime there = tz.isEmpty() ? nowLocal : nowLocal.toTimeZone(QTimeZone(tz));
    timeLbl->setText(there.toString("HH:mm"));
    auto *sub = qobject_cast<QLabel *>(timeLbl->property("subLabel").value<QObject *>());
    if (!sub)
        return;
    const qint64 dayDiff = nowLocal.date().daysTo(there.date());
    const QString day = ClockApp::dayDiffLabel(dayDiff);
    const int diffMin = (there.offsetFromUtc() - nowLocal.offsetFromUtc()) / 60;
    QString rel;
    if (diffMin == 0) {
        rel = QStringLiteral("zelfde tijd als lokaal");
    } else {
        const int hrs = qAbs(diffMin) / 60;
        const int mins = qAbs(diffMin) % 60;
        const QString amount = mins ? QString("%1:%2").arg(hrs).arg(mins, 2, 10, QChar('0')) : QString::number(hrs);
        rel = QString("%1%2 uur").arg(diffMin > 0 ? QStringLiteral("+") : QStringLiteral("−"), amount);
    }
    sub->setText(day + ", " + rel);
}

} // namespace

ClockApp::ClockApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Klok");
    resize(860, 560);

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    m_nav = new QListWidget(this);
    m_nav->setObjectName("clockNav");
    m_nav->setFixedWidth(200);
    m_nav->setIconSize(QSize(18, 18));
    m_nav->setFocusPolicy(Qt::TabFocus); // arrow keys switch pages; ::item:focus draws the ring
    m_nav->addItems({"Focussessies", "Timer", "Alarm", "Stopwatch", "Wereldklok"});

    auto *pages = new QStackedWidget(this);
    pages->addWidget(buildFocusPage());
    pages->addWidget(buildTimerPage());
    pages->addWidget(buildAlarmPage());
    pages->addWidget(buildStopwatchPage());
    pages->addWidget(buildWorldClockPage());

    connect(m_nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(0);
    // Start with the focus on the app itself, so no focus ring shows before Tab is used
    setFocusPolicy(Qt::ClickFocus);
    setProperty("arentoFocusSelf", true); // WinWindow would otherwise focus the navigation
    setFocus();

    hl->addWidget(m_nav);
    hl->addWidget(pages, 1);

    auto *worldTimer = new QTimer(this);
    connect(worldTimer, &QTimer::timeout, this, [this] {
        for (const auto &pair : std::as_const(m_worldClocks))
            updateWorldClockLabels(pair.first, pair.second);
    });
    worldTimer->start(1000);
    setDarkTheme(false);
}

void ClockApp::refreshNavIcons()
{
    static const char *const keys[] = {"focus", "timer", "alarm", "stopwatch", "globe"};
    const QColor ink = glyphInk(m_dark, false);
    for (int i = 0; i < m_nav->count() && i < 5; ++i)
        m_nav->item(i)->setIcon(appGlyph(keys[i], 18, ink));
}

void ClockApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    const ArentoTheme::Tokens t = ArentoTheme::tokens(dark);
    const QString fg = t.textPrimary.name();
    const QString sub = t.textSecondary.name();
    const QString accent = t.accent.name();
    const QString accentHover = t.accentHover.name();
    const QString onAccent = dark ? "#000000" : "#ffffff";
    const QString navBg = dark ? "#202020" : "#f3f3f3";
    const QString pageBg = dark ? "#272727" : "#f9f9f9";
    const QString card = dark ? "#2d2d2d" : "#ffffff";
    const QString line = dark ? "#3a3a3a" : "#e5e5e5";
    const QString hover = dark ? "rgba(255,255,255,15)" : "rgba(0,0,0,10)";
    const QString subtle = dark ? "#373737" : "#fbfbfb";
    setStyleSheet(
        "ClockApp { background: " + pageBg + "; color: " + fg + "; }"
        "QListWidget#clockNav { background: " + navBg + "; border: none; padding: 8px 6px; outline: none; }"
        "QListWidget#clockNav::item { padding: 9px 10px; margin: 1px 0px; border-radius: 4px; color: " + fg + "; font-size: 14px; }"
        "QListWidget#clockNav::item:hover { background: " + hover + "; }"
        "QListWidget#clockNav::item:selected { background: " + hover + "; color: " + fg + "; border-left: 3px solid " + accent + "; }"
        "QListWidget#clockNav::item:focus { border: 2px solid " + fg + "; }"
        "QListWidget#clockNav::item:selected:focus { border: 2px solid " + fg + "; border-left: 3px solid " + accent + "; }"
        "QLabel { background: transparent; color: " + fg + "; }"
        "QLabel#clockTitle { font-size: 20px; font-weight: 600; }"
        "QLabel#cardTitle { font-size: 14px; font-weight: 600; }"
        "QLabel#cardSub { font-size: 12px; color: " + sub + "; }"
        "QLabel#alarmTime { font-size: 36px; font-weight: 600; }"
        "QLabel#worldTime { font-size: 28px; font-weight: 600; }"
        "QLabel#swDisplay { font-size: 64px; font-weight: 600; }"
        "QLabel#focusDisplay { font-size: 56px; font-weight: 600; }"
        "QLabel[dayActive=\"true\"] { color: " + accent + "; font-size: 12px; font-weight: 600; }"
        "QLabel[dayActive=\"false\"] { color: " + sub + "; font-size: 12px; }"
        "QWidget#clockCard { background: " + card + "; border: 1px solid " + line + "; border-radius: 8px; }"
        "QPushButton#roundBtn { background: " + subtle + "; border: 1px solid " + line + "; border-radius: 20px; }"
        "QPushButton#roundBtn:hover { background: " + hover + "; }"
        "QPushButton#accentRoundBtn { background: " + accent + "; border: none; border-radius: 20px; }"
        "QPushButton#accentRoundBtn:hover { background: " + accentHover + "; }"
        "QPushButton#swStart { background: " + accent + "; border: none; border-radius: 28px; }"
        "QPushButton#swStart:hover { background: " + accentHover + "; }"
        "QPushButton#fabBtn { background: " + accent + "; border: none; border-radius: 24px; }"
        "QPushButton#fabBtn:hover { background: " + accentHover + "; }"
        "QPushButton#roundBtn:focus, QPushButton#accentRoundBtn:focus, QPushButton#swStart:focus,"
        " QPushButton#fabBtn:focus { border: 2px solid " + fg + "; }"
        "QPushButton#pillBtn { background: " + subtle + "; color: " + fg + "; border: 1px solid " + line + "; border-radius: 4px; padding: 6px 14px; font-size: 13px; }"
        "QPushButton#pillBtn:hover { background: " + hover + "; }"
        "QPushButton#accentPill { background: " + accent + "; color: " + onAccent + "; border: none; border-radius: 4px; padding: 7px 18px; font-size: 13px; font-weight: 600; }"
        "QPushButton#accentPill:hover { background: " + accentHover + "; }"
        "QListWidget#lapList { background: " + card + "; border: 1px solid " + line + "; border-radius: 8px; color: " + fg + "; font-size: 13px; padding: 6px; }"
        "QScrollArea#clockScroll { background: transparent; border: none; }"
        "QWidget#clockScrollBody { background: transparent; }");
    retintGlyphs(this, dark);
    refreshNavIcons();
}

QWidget *ClockApp::buildFocusPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(36, 28, 36, 28);
    vl->setSpacing(16);
    auto *title = new QLabel("Focussessies", p);
    title->setObjectName("clockTitle");
    vl->addWidget(title);

    m_focusDisp = new QLabel("25:00", p);
    m_focusDisp->setObjectName("focusDisplay");
    m_focusDisp->setAlignment(Qt::AlignCenter);
    vl->addWidget(m_focusDisp);

    auto *presets = new QHBoxLayout();
    presets->addStretch();
    for (int mins : {15, 25, 45}) {
        auto *b = new QPushButton(QString("%1 min").arg(mins), p);
        b->setObjectName("pillBtn");
        connect(b, &QPushButton::clicked, this, [this, mins] {
            m_focusRunning = false;
            m_focusTimer->stop();
            m_focusBtn->setText("Focus starten");
            m_focusSecs = mins * 60;
            m_focusDisp->setProperty("presetSecs", m_focusSecs);
            m_focusDisp->setText(QString("%1:00").arg(mins, 2, 10, QChar('0')));
        });
        presets->addWidget(b);
    }
    presets->addStretch();
    vl->addLayout(presets);

    m_focusBtn = new QPushButton("Focus starten", p);
    m_focusBtn->setObjectName("accentPill");
    m_focusTimer = new QTimer(this);
    m_focusTimer->setInterval(1000);
    connect(m_focusTimer, &QTimer::timeout, this, [this] {
        if (m_focusSecs > 0) {
            --m_focusSecs;
            m_focusDisp->setText(QString("%1:%2").arg(m_focusSecs / 60, 2, 10, QChar('0')).arg(m_focusSecs % 60, 2, 10, QChar('0')));
        } else {
            m_focusTimer->stop();
            m_focusRunning = false;
            m_focusBtn->setText("Focus starten");
            // Ready for the next session: otherwise Start would finish at once at 00:00
            m_focusSecs = m_focusDisp->property("presetSecs").toInt() > 0 ? m_focusDisp->property("presetSecs").toInt() : 25 * 60;
            m_focusDisp->setText(QString("%1:%2").arg(m_focusSecs / 60, 2, 10, QChar('0')).arg(m_focusSecs % 60, 2, 10, QChar('0')));
            emit notificationRequested("Focussessie voltooid", "Goed gedaan! Tijd voor een korte pauze.");
        }
    });
    connect(m_focusBtn, &QPushButton::clicked, this, [this] {
        m_focusRunning = !m_focusRunning;
        if (m_focusRunning) { m_focusTimer->start(); m_focusBtn->setText("Pauzeren"); }
        else { m_focusTimer->stop(); m_focusBtn->setText("Hervatten"); }
    });
    vl->addWidget(m_focusBtn, 0, Qt::AlignHCenter);
    vl->addStretch();
    return p;
}

QStringList ClockApp::buildSystemdAlarmArgs(const QString &hhmm, const QString &label, int dayMask, int snoozeMinutes,
                                            const QString &soundFile)
{
    // The calendar argument is complete before the notification text is appended, so a label is
    // never rewritten; "--" keeps a label that starts with '-' from being read as an option.
    QString days;
    const int mask = dayMask & 0x7f;
    if (mask != 0x7f && mask != 0) {
        static const char *const sdDays[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
        QStringList ds;
        for (int i = 0; i < 7; ++i)
            if (mask & (1 << i))
                ds << QString::fromLatin1(sdDays[i]);
        days = ds.join(',') + QLatin1Char(' ');
    }
    const QString cal = days + QString("*-*-* %1:00").arg(hhmm.isEmpty() ? QStringLiteral("08:00") : hhmm);
    // Stays on screen until the user answers; "later" rings again after the chosen time. An old
    // notify-send without buttons still shows the plain notification.
    // The sound repeats until then, at most about five minutes.
    const int wait = qBound(1, snoozeMinutes, 60);
    const QString ring = QStringLiteral(
        "bell() { n=0; while [ -f \"$ARENTO_ALARM_SOUND\" ] && [ $n -lt 100 ]; do paplay \"$ARENTO_ALARM_SOUND\" || break; n=$((n+1)); sleep 1; done; }; "
        "while bell & b=$!; r=$(notify-send -t 0 -A later='%1 minuten uitstellen' -A stop=Stoppen -- \"$0\" \"$1\")"
        " || { notify-send -- \"$0\" \"$1\"; false; }; do kill $b 2>/dev/null; [ \"$r\" = later ] || break; sleep %2; done").arg(wait).arg(wait * 60);
    QStringList args{"--user", "--on-calendar=" + cal};
    if (!soundFile.isEmpty())
        args << "--setenv=ARENTO_ALARM_SOUND=" + soundFile;
    return args << "sh" << "-c" << ring << "Arento Wekker" << (label.isEmpty() ? "Je wekker gaat af!" : label);
}

QString ClockApp::dayDiffLabel(qint64 dayDiff)
{
    if (dayDiff == 0)
        return QStringLiteral("Vandaag");
    if (dayDiff == 1)
        return QStringLiteral("Morgen");
    if (dayDiff == -1)
        return QStringLiteral("Gisteren");
    return dayDiff > 0 ? QString("Over %1 dagen").arg(dayDiff) : QString("%1 dagen geleden").arg(-dayDiff);
}

QWidget *ClockApp::buildTimerPage()
{
    QVBoxLayout *body = nullptr;
    FabPage *page = makeClockPage(this, "Timer", &body, "Nieuwe timer toevoegen");
    auto *gridHost = new QWidget(body->parentWidget());
    m_timerGrid = new QGridLayout(gridHost);
    m_timerGrid->setContentsMargins(0, 0, 0, 0);
    m_timerGrid->setSpacing(12);
    body->addWidget(gridHost);
    body->addStretch();

    addTimerCard("1 min", 60);
    addTimerCard("3 min", 180);
    addTimerCard("5 min", 300);
    addTimerCard("10 min", 600);

    connect(page->fab, &QPushButton::clicked, this, [this] {
        QDialog dlg(this);
        dlg.setWindowTitle("Nieuwe timer toevoegen");
        auto *form = new QVBoxLayout(&dlg);
        auto *row = new QHBoxLayout;
        auto *hh = new QSpinBox(&dlg);
        hh->setRange(0, 23);
        hh->setSuffix(" u");
        auto *mm = new QSpinBox(&dlg);
        mm->setRange(0, 59);
        mm->setValue(15);
        mm->setSuffix(" min");
        auto *ss = new QSpinBox(&dlg);
        ss->setRange(0, 59);
        ss->setSuffix(" s");
        row->addWidget(hh);
        row->addWidget(mm);
        row->addWidget(ss);
        auto *nameEdit = new QLineEdit(&dlg);
        nameEdit->setPlaceholderText("Timernaam");
        auto *btns = new QDialogButtonBox(&dlg);
        btns->addButton("Opslaan", QDialogButtonBox::AcceptRole);
        btns->addButton("Annuleren", QDialogButtonBox::RejectRole);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        form->addLayout(row);
        form->addWidget(nameEdit);
        form->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted)
            return;
        const int secs = hh->value() * 3600 + mm->value() * 60 + ss->value();
        if (secs <= 0)
            return;
        const QString nm = nameEdit->text().trimmed();
        addTimerCard(nm.isEmpty() ? QString("Timer (%1)").arg(m_timerCount + 1) : nm, secs);
    });
    return page;
}

void ClockApp::addTimerCard(const QString &name, int seconds)
{
    const int total = qMax(1, seconds);
    auto *card = new QWidget(m_timerGrid->parentWidget());
    card->setObjectName("clockCard");
    card->setAttribute(Qt::WA_StyledBackground, true);
    card->setMinimumWidth(236); // two next to each other in the default window
    auto *vl = new QVBoxLayout(card);
    vl->setContentsMargins(16, 14, 16, 16);
    vl->setSpacing(8);
    auto *title = new QLabel(name, card);
    title->setObjectName("cardTitle");
    vl->addWidget(title);
    auto *ring = new TimerRing(card);
    ring->setObjectName("timerRing");
    vl->addWidget(ring, 0, Qt::AlignHCenter);
    auto *row = new QHBoxLayout;
    row->addStretch();
    auto *play = roundButton(card, "play", "Starten", true);
    auto *reset = roundButton(card, "refresh", "Opnieuw instellen", false);
    auto *onTop = roundButton(card, "pin", "Altijd bovenaan", false);
    row->addWidget(play);
    row->addWidget(reset);
    row->addWidget(onTop);
    row->addStretch();
    vl->addLayout(row);
    // A small window with only the time, above every other window
    auto top = std::make_shared<QPointer<QLabel>>();

    struct State { int left; bool running; };
    auto st = std::make_shared<State>(State{total, false});
    auto *tick = new QTimer(card);
    tick->setInterval(1000);
    const auto refresh = [ring, st, total, top] {
        ring->setState(double(st->left) / total, formatHms(st->left));
        if (*top)
            (*top)->setText(formatHms(st->left));
    };
    refresh();
    connect(onTop, &QPushButton::clicked, card, [card, top, st, name] {
        if (*top) {
            delete top->data();
            return;
        }
        auto *small = new QLabel(formatHms(st->left));
        small->setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint);
        small->setAttribute(Qt::WA_DeleteOnClose);
        small->setWindowTitle(name);
        small->setAlignment(Qt::AlignCenter);
        small->setStyleSheet("background: #202020; color: #ffffff; font-size: 34px; font-weight: 600; padding: 10px 24px;");
        small->resize(240, 90);
        connect(card, &QObject::destroyed, small, &QObject::deleteLater);
        *top = small;
        small->show();
    });
    const auto setRunning = [st, tick, play](bool on) {
        st->running = on;
        if (on) tick->start(); else tick->stop();
        setGlyph(play, on ? "pause" : "play", 16, true);
        play->setToolTip(on ? "Onderbreken" : "Starten");
    };
    connect(tick, &QTimer::timeout, card, [this, st, total, refresh, setRunning, name] {
        if (st->left > 0)
            --st->left;
        if (st->left <= 0) {
            setRunning(false);
            st->left = total;
            const QString body = name.trimmed().isEmpty() ? QStringLiteral("Je ingestelde timer is klaar!")
                                                          : QString("%1 is klaar!").arg(name.trimmed());
            emit notificationRequested("Timer afgelopen", body);
        }
        refresh();
    });
    connect(play, &QPushButton::clicked, card, [st, setRunning] { setRunning(!st->running); });
    connect(reset, &QPushButton::clicked, card, [st, total, refresh, setRunning] {
        setRunning(false);
        st->left = total;
        refresh();
    });

    m_timerGrid->addWidget(card, m_timerCount / 2, m_timerCount % 2);
    ++m_timerCount;
}

static SoundEffects::Event alarmSound(const QString &key)
{
    return key == QLatin1String("bell") ? SoundEffects::Event::Notify
         : key == QLatin1String("arpeggio") ? SoundEffects::Event::Unlock : SoundEffects::Event::Startup;
}

QWidget *ClockApp::buildAlarmPage()
{
    QVBoxLayout *body = nullptr;
    FabPage *page = makeClockPage(this, "Alarm", &body, "Een alarm toevoegen");
    auto *listHost = new QWidget(body->parentWidget());
    m_alarmList = new QVBoxLayout(listHost);
    m_alarmList->setContentsMargins(0, 0, 0, 0);
    m_alarmList->setSpacing(12);
    body->addWidget(listHost);
    auto *hint = new QLabel("Meldingen worden alleen weergegeven als de pc actief is.", body->parentWidget());
    hint->setObjectName("cardSub");
    hint->setWordWrap(true);
    body->addWidget(hint);
    body->addStretch();

    // Alarms keep running in systemd after Klok closes: restore their cards with the saved unit names.
    // One settings key per unit: QSettings merges per key, so two Klok processes that each add an
    // alarm never overwrite each other's card. The names start with a timestamp (creation order).
    QSettings alarmCfg("Arento", "ArentoOS");
    alarmCfg.beginGroup("clockAlarms");
    const QStringList saved = alarmCfg.childKeys();
    for (const QString &unit : saved) {
        const QVariantMap m = alarmCfg.value(unit).toMap();
        const QTime t = QTime::fromString(m.value("time").toString(), "HH:mm");
        if (!unit.startsWith(QLatin1String("arento-alarm-")) || !t.isValid())
            continue;
        const int days = m.value("days").toInt() & 0x7f;
        addAlarmCard(t, m.value("name").toString(), days ? days : 0x7f, false, unit, m.value("snooze", 9).toInt(), m.value("sound").toString());
    }
    if (saved.isEmpty())
        addAlarmCard(QTime(7, 0), "Goedemorgen", 0x1f, false);
    // Another Klok window may have switched an alarm meanwhile: read the states again when the
    // keyboard focus comes back into this window.
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *old, QWidget *now) {
        if (!now || !isAncestorOf(now) || (old && isAncestorOf(old)))
            return;
        for (const auto &refresh : std::as_const(m_alarmRefresh))
            refresh();
    });

    connect(page->fab, &QPushButton::clicked, this, [this] {
        QDialog dlg(this);
        dlg.setWindowTitle("Een alarm toevoegen");
        auto *form = new QVBoxLayout(&dlg);
        auto *timeEdit = new QTimeEdit(QTime(7, 0), &dlg);
        timeEdit->setDisplayFormat("HH:mm");
        auto *nameEdit = new QLineEdit("Alarm", &dlg);
        auto *days = new QHBoxLayout;
        static const char *const dayNames[] = {"ma", "di", "wo", "do", "vr", "za", "zo"};
        QList<QPushButton *> dayBtns;
        for (const char *d : dayNames) {
            auto *b = new QPushButton(d, &dlg);
            b->setCheckable(true);
            b->setChecked(true);
            b->setFixedSize(36, 28);
            days->addWidget(b);
            dayBtns << b;
        }
        auto *btns = new QDialogButtonBox(&dlg);
        QPushButton *saveBtn = btns->addButton("Opslaan", QDialogButtonBox::AcceptRole);
        btns->addButton("Annuleren", QDialogButtonBox::RejectRole);
        connect(btns, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
        connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        // At least one day: no selected days must not silently become a daily alarm.
        const auto syncSave = [dayBtns, saveBtn] {
            bool any = false;
            for (QPushButton *b : dayBtns)
                any = any || b->isChecked();
            saveBtn->setEnabled(any);
            saveBtn->setToolTip(any ? QString() : QStringLiteral("Kies minstens één dag."));
        };
        for (QPushButton *b : dayBtns)
            connect(b, &QPushButton::toggled, &dlg, syncSave);
        form->addWidget(timeEdit);
        auto *soundBox = new QComboBox(&dlg);
        soundBox->setAccessibleName("Alarmgeluid");
        soundBox->addItem("Geluid: akkoord", "chord");
        soundBox->addItem("Geluid: bel", "bell");
        soundBox->addItem("Geluid: arpeggio", "arpeggio");
        soundBox->addItem("Geen geluid", QString());
        connect(soundBox, &QComboBox::activated, &dlg, [soundBox] {
            const QString key = soundBox->currentData().toString();
            if (!key.isEmpty())
                SoundEffects::play(alarmSound(key));
        });
        auto *snoozeBox = new QComboBox(&dlg);
        snoozeBox->setAccessibleName("Uitsteltijd");
        for (int minutes : {5, 9, 10, 20, 30, 60})
            snoozeBox->addItem(QString("Uitstellen: %1 minuten").arg(minutes), minutes);
        snoozeBox->setCurrentIndex(1);
        form->addWidget(nameEdit);
        form->addLayout(days);
        form->addWidget(soundBox);
        form->addWidget(snoozeBox);
        form->addWidget(btns);
        if (dlg.exec() != QDialog::Accepted)
            return;
        int mask = 0;
        for (int i = 0; i < dayBtns.size(); ++i)
            if (dayBtns.at(i)->isChecked())
                mask |= 1 << i;
        if (mask == 0)
            return;
        const QString nm = nameEdit->text().trimmed();
        addAlarmCard(timeEdit->time(), nm.isEmpty() ? QStringLiteral("Alarm") : nm, mask, true, QString(),
                     snoozeBox->currentData().toInt(), soundBox->currentData().toString());
    });
    return page;
}

void ClockApp::addAlarmCard(const QTime &time, const QString &name, int dayMask, bool enabled,
                            const QString &existingUnit, int snoozeMinutes, const QString &sound)
{
    auto *card = new QWidget(m_alarmList->parentWidget());
    card->setObjectName("clockCard");
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto *gl = new QGridLayout(card);
    gl->setContentsMargins(20, 14, 20, 16);
    gl->setHorizontalSpacing(12);
    gl->setVerticalSpacing(4);

    const QString hhmm = time.toString("HH:mm");
    auto *timeLbl = new QLabel(hhmm, card);
    timeLbl->setObjectName("alarmTime");
    auto *sw = new AlarmSwitch(card);
    sw->setObjectName("alarmToggle");
    sw->setAccessibleName("Alarm " + name);

    auto *nameRow = new QHBoxLayout;
    nameRow->setSpacing(6);
    auto *bell = new QLabel(card);
    bell->setFixedSize(16, 16);
    setGlyph(bell, "alarm", 14);
    auto *nameLbl = new QLabel(name, card);
    nameLbl->setObjectName("cardTitle");
    nameRow->addWidget(bell);
    nameRow->addWidget(nameLbl);
    nameRow->addStretch();

    auto *days = new QHBoxLayout;
    days->setSpacing(10);
    static const char *const dayNames[] = {"ma", "di", "wo", "do", "vr", "za", "zo"};
    for (int i = 0; i < 7; ++i) {
        auto *d = new QLabel(dayNames[i], card);
        d->setProperty("dayActive", (dayMask & (1 << i)) != 0);
        days->addWidget(d);
    }
    days->addStretch();

    auto *status = new QLabel(card);
    status->setObjectName("cardSub");

    gl->addWidget(timeLbl, 0, 0);
    gl->addWidget(sw, 0, 1, Qt::AlignRight | Qt::AlignTop);
    gl->addLayout(nameRow, 1, 0, 1, 2);
    gl->addLayout(days, 2, 0, 1, 2);
    gl->addWidget(status, 3, 0, 1, 2);
    gl->setColumnStretch(0, 1);
    m_alarmList->addWidget(card);

    // Each card gets its own transient systemd timer so it can be switched off again. The unit name
    // and card data are saved, so the card can be restored (and the timer stopped) after reopening.
    const bool restored = !existingUnit.isEmpty();
    const QString unit = restored ? existingUnit
        : QString("arento-alarm-%1-%2-%3").arg(QDateTime::currentMSecsSinceEpoch())
              .arg(QCoreApplication::applicationPid()).arg(++m_alarmCount);
    // Saves the card; false when it could not be written (the in-memory value is removed then).
    // No timer is ever started for an unsaved card: it could not be switched off after a reopen.
    const auto persist = [unit, hhmm, name, dayMask, snoozeMinutes, sound]() -> bool {
        QSettings cfg("Arento", "ArentoOS");
        const QString key = "clockAlarms/" + unit;
        QVariantMap m;
        m.insert("time", hhmm);
        m.insert("name", name);
        m.insert("days", dayMask & 0x7f);
        m.insert("snooze", snoozeMinutes);
        m.insert("sound", sound);
        cfg.setValue(key, m);
        cfg.sync();
        if (cfg.status() == QSettings::NoError)
            return true;
        cfg.remove(key);
        return false;
    };
    auto saved = std::make_shared<bool>(restored || persist());

    // systemd-run / systemctl run asynchronously. The switch stays disabled until the command has
    // finished, so a stop never overtakes a start that is still running, and the card only shows a
    // state that systemd confirmed. done() gets the exit code, or -1 when the command failed to run.
    // AsyncProc drops the callback when the card is gone (Klok closed while a command runs).
    auto commands = std::make_shared<int>(0); // a status read that a command overtook is stale
    const auto runCommand = [card, sw, commands](const QString &program, const QStringList &args,
                                                 const std::function<void(int)> &done) {
        ++*commands;
        sw->setEnabled(false);
        AsyncProc::run(program, args, card, [sw, done](int code, const QString &, const QString &) {
            sw->setEnabled(true);
            done(code);
        });
    };
    const auto setConfirmed = [sw, status](bool on, const QString &msg) {
        const QSignalBlocker block(sw);
        sw->setChecked(on);
        status->setText(msg);
    };
    const QString scheduledText = "Gepland om " + hhmm + " (blijft actief op de achtergrond).";

    connect(sw, &QAbstractButton::toggled, card,
            [status, unit, hhmm, name, dayMask, snoozeMinutes, sound, runCommand, setConfirmed, scheduledText, persist, saved](bool on) {
        if (!on) {
            status->setText("Uitschakelen…");
            runCommand("systemctl", {"--user", "stop", unit + ".timer"}, [setConfirmed](int code) {
                // 5: the unit is not loaded (any more), so nothing is scheduled.
                if (code == 0 || code == 5)
                    setConfirmed(false, "Uit");
                else
                    setConfirmed(true, "Kan het alarm niet uitschakelen. Probeer het opnieuw.");
            });
            return;
        }
        if (!*saved && !(*saved = persist())) {
            setConfirmed(false, "Kan het alarm niet opslaan. Probeer het opnieuw.");
            return;
        }
        QStringList args = buildSystemdAlarmArgs(hhmm, name, dayMask, snoozeMinutes,
                                                 sound.isEmpty() ? QString() : SoundEffects::ensureWavFile(alarmSound(sound)));
        args.insert(1, "--unit=" + unit);
        status->setText("Plannen…");
        runCommand("systemd-run", args, [setConfirmed, scheduledText](int code) {
            if (code == 0)
                setConfirmed(true, scheduledText);
            else
                setConfirmed(false, "Kan het alarm niet plannen. Probeer het opnieuw.");
        });
    });

    m_alarmRefresh.append([card, sw, unit, commands, setConfirmed, scheduledText] {
        if (!sw->isEnabled())
            return; // a start/stop is running and reports its own result
        // The switch stays usable (the click that brought the focus may be on it)
        const int at = *commands;
        AsyncProc::run("systemctl", {"--user", "is-active", "--quiet", unit + ".timer"}, card,
                       [sw, at, commands, setConfirmed, scheduledText](int code, const QString &, const QString &) {
            if (at != *commands)
                return;
            if (code == 0 && !sw->isChecked())
                setConfirmed(true, scheduledText);
            else if ((code == 3 || code == 4) && sw->isChecked())
                setConfirmed(false, QStringLiteral("Uit"));
        });
    });

    if (restored) {
        // Read the real state; never start a second timer for a restored card.
        status->setText("Status controleren…");
        runCommand("systemctl", {"--user", "is-active", "--quiet", unit + ".timer"},
                   [setConfirmed, scheduledText](int code) {
            // 0: active. 3/4: systemctl answered that the timer is inactive or unknown.
            // Anything else (-1: systemctl did not run) leaves the state open: keep the switch
            // on, so the next click asks for an explicit stop and never starts a second timer.
            if (code == 0)
                setConfirmed(true, scheduledText);
            else if (code == 3 || code == 4)
                setConfirmed(false, QStringLiteral("Uit"));
            else
                setConfirmed(true, QStringLiteral("Status onbekend. Schakel uit om het alarm zeker te stoppen."));
        });
    } else if (enabled) {
        sw->setChecked(true);
    }
}

QWidget *ClockApp::buildStopwatchPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(36, 28, 36, 28);
    vl->setSpacing(18);
    auto *title = new QLabel("Stopwatch", p);
    title->setObjectName("clockTitle");
    vl->addWidget(title);

    m_swDisp = new QLabel("00:00:00,00", p);
    m_swDisp->setObjectName("swDisplay");
    m_swDisp->setAlignment(Qt::AlignCenter);
    vl->addWidget(m_swDisp);

    auto *row = new QHBoxLayout();
    row->setSpacing(16);
    row->addStretch();
    m_swBtn = roundButton(p, "play", "Starten", true, 56);
    m_swBtn->setObjectName("swStart");
    setGlyph(m_swBtn, "play", 20, true);
    auto *lapBtn = roundButton(p, "flag", "Ronde", false);
    auto *rstBtn = roundButton(p, "refresh", "Opnieuw instellen", false);
    row->addWidget(m_swBtn, 0, Qt::AlignVCenter);
    row->addWidget(lapBtn, 0, Qt::AlignVCenter);
    row->addWidget(rstBtn, 0, Qt::AlignVCenter);
    row->addStretch();
    vl->addLayout(row);

    m_laps = new QListWidget(p);
    m_laps->setObjectName("lapList");
    m_laps->setFocusPolicy(Qt::NoFocus);
    vl->addWidget(m_laps, 1);

    m_swTimer = new QTimer(this);
    m_swTimer->setInterval(30);
    auto fmtMs = [](qint64 ms) {
        return QString("%1:%2:%3,%4").arg(ms / 3600000, 2, 10, QChar('0'))
            .arg((ms / 60000) % 60, 2, 10, QChar('0'))
            .arg((ms / 1000) % 60, 2, 10, QChar('0'))
            .arg((ms / 10) % 100, 2, 10, QChar('0'));
    };
    auto lastLap = std::make_shared<qint64>(0);
    // Laps stay until "Opnieuw instellen", also after closing Klok
    const auto lapText = [fmtMs](int number, qint64 lap, qint64 total) {
        return QString("Ronde %1      %2      Totaal %3").arg(number).arg(fmtMs(lap), fmtMs(total));
    };
    for (const QString &saved : QSettings("Arento", "ArentoOS").value("clock/laps").toStringList()) {
        const qint64 total = saved.toLongLong();
        m_laps->insertItem(0, lapText(m_laps->count() + 1, total - *lastLap, total));
        *lastLap = total;
    }
    if (*lastLap > 0) {
        m_swAccumMs = *lastLap;
        m_swDisp->setText(fmtMs(m_swAccumMs));
        m_swBtn->setToolTip("Hervatten");
    }
    connect(m_swTimer, &QTimer::timeout, this, [this, fmtMs] {
        m_swDisp->setText(fmtMs(m_swAccumMs + m_swElapsed.elapsed()));
    });
    connect(m_swBtn, &QPushButton::clicked, this, [this] {
        if (!m_swRunning) {
            m_swElapsed.start();
            m_swTimer->start();
            m_swRunning = true;
            setGlyph(m_swBtn, "pause", 20, true);
            m_swBtn->setToolTip("Onderbreken");
        } else {
            m_swAccumMs += m_swElapsed.elapsed();
            m_swTimer->stop();
            m_swRunning = false;
            setGlyph(m_swBtn, "play", 20, true);
            m_swBtn->setToolTip("Hervatten");
        }
    });
    connect(lapBtn, &QPushButton::clicked, this, [this, lapText, lastLap] {
        const qint64 cur = m_swRunning ? (m_swAccumMs + m_swElapsed.elapsed()) : m_swAccumMs;
        const qint64 lap = cur - *lastLap;
        *lastLap = cur;
        m_laps->insertItem(0, lapText(m_laps->count() + 1, lap, cur));
        QSettings cfg("Arento", "ArentoOS");
        cfg.setValue("clock/laps", cfg.value("clock/laps").toStringList() << QString::number(cur));
    });
    connect(rstBtn, &QPushButton::clicked, this, [this, lastLap] {
        m_swTimer->stop();
        m_swRunning = false;
        m_swAccumMs = 0;
        *lastLap = 0;
        m_swDisp->setText("00:00:00,00");
        setGlyph(m_swBtn, "play", 20, true);
        m_swBtn->setToolTip("Starten");
        m_laps->clear();
        QSettings("Arento", "ArentoOS").remove("clock/laps");
    });
    return p;
}

QWidget *ClockApp::buildWorldClockPage()
{
    QVBoxLayout *body = nullptr;
    FabPage *page = makeClockPage(this, "Wereldklok", &body, "Nieuwe locatie toevoegen");
    auto *host = new QWidget(body->parentWidget());
    m_worldList = new QVBoxLayout(host);
    m_worldList->setContentsMargins(0, 0, 0, 0);
    m_worldList->setSpacing(8);
    body->addWidget(host);
    auto *compare = new QPushButton("Tijden vergelijken", body->parentWidget());
    compare->setObjectName("worldCompare");
    connect(compare, &QPushButton::clicked, this, [this] {
        QList<QPair<QString, QByteArray>> cities;
        for (const auto &c : std::as_const(m_worldClocks))
            cities << qMakePair(c.first->property("city").toString(), c.second);
        AppConnect::compareTimes(cities, this);
    });
    body->addWidget(compare, 0, Qt::AlignLeft);
    body->addStretch();

    addWorldClockCard("Lokale tijd", QByteArray()); // empty = follows the current system zone
    addWorldClockCard("Brussel / Amsterdam", "Europe/Brussels");
    addWorldClockCard("Londen", "Europe/London");
    addWorldClockCard("New York", "America/New_York");
    addWorldClockCard("Tokio", "Asia/Tokyo");

    connect(page->fab, &QPushButton::clicked, this, [this] {
        QStringList ids;
        const auto zones = QTimeZone::availableTimeZoneIds();
        for (const QByteArray &z : zones)
            ids << QString::fromLatin1(z);
        bool ok = false;
        const QString id = QInputDialog::getItem(this, "Nieuwe locatie toevoegen", "Locatie:", ids, 0, false, &ok);
        if (!ok || id.isEmpty())
            return;
        QString city = id.section('/', -1);
        city.replace('_', ' ');
        addWorldClockCard(city, id.toLatin1());
    });
    return page;
}

void ClockApp::addWorldClockCard(const QString &city, const QByteArray &tz)
{
    auto *card = new QWidget(m_worldList->parentWidget());
    card->setObjectName("clockCard");
    card->setAttribute(Qt::WA_StyledBackground, true);
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(20, 14, 20, 14);
    hl->setSpacing(12);
    auto *icon = new QLabel(card);
    icon->setFixedSize(20, 20);
    setGlyph(icon, "globe", 18);
    auto *txt = new QVBoxLayout;
    txt->setSpacing(2);
    auto *nameLbl = new QLabel(city, card);
    nameLbl->setObjectName("cardTitle");
    auto *sub = new QLabel(card);
    sub->setObjectName("cardSub");
    txt->addWidget(nameLbl);
    txt->addWidget(sub);
    auto *timeLbl = new QLabel(card);
    timeLbl->setObjectName("worldTime");
    timeLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    timeLbl->setProperty("city", city);
    timeLbl->setProperty("subLabel", QVariant::fromValue(static_cast<QObject *>(sub)));
    hl->addWidget(icon);
    hl->addLayout(txt, 1);
    hl->addWidget(timeLbl);
    m_worldList->addWidget(card);
    m_worldClocks << qMakePair(timeLbl, tz);
    updateWorldClockLabels(timeLbl, tz);
}

// ============================================================================
// 5. LockScreen (Windows 11 Vergrendel- & Aanmeldscherm, Win+L)
// ============================================================================
namespace {

// Stylesheet for lock-screen text in Selawik (Segoe UI metrics) at a pixel size.
QString lockTextStyle(int px, int weight, const QString &color = QStringLiteral("white"))
{
    QString css = QString("color: %1; background: transparent; font-size: %2px; font-weight: %3;")
                      .arg(color)
                      .arg(px)
                      .arg(weight);
    const QString family = FluentFont::uiFamily();
    if (!family.isEmpty())
        css += QString(" font-family: '%1';").arg(family);
    return css;
}

// "wifi", "ethernet" or an empty string when no non-loopback interface is up.
QString lockNetworkKind()
{
    const QDir net(QStringLiteral("/sys/class/net"));
    QString kind;
    for (const QString &ifc : net.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (ifc == QLatin1String("lo"))
            continue;
        QFile state(net.filePath(ifc + "/operstate"));
        if (!state.open(QIODevice::ReadOnly) || state.readAll().trimmed() != "up")
            continue;
        if (QFileInfo::exists(net.filePath(ifc + "/wireless")))
            return QStringLiteral("wifi");
        kind = QStringLiteral("ethernet");
    }
    return kind;
}

// Battery charge in percent, or -1 when the machine has no battery.
int lockBatteryPercent()
{
    const QDir ps(QStringLiteral("/sys/class/power_supply"));
    for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!e.startsWith(QLatin1String("BAT")))
            continue;
        QFile cf(ps.filePath(e + "/capacity"));
        if (cf.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int pct = QString::fromUtf8(cf.readAll()).trimmed().toInt(&ok);
            if (ok)
                return pct;
        }
    }
    return -1;
}

// A PIN (salted hash, or a legacy plain-text value awaiting migration) exists.
bool lockPinConfigured()
{
    return Security::hasPinConfigured()
           || !QSettings("Arento", "ArentoOS").value("security/pin").toString().isEmpty();
}

// Cheap, strong blur for the sign-in backdrop: shrink hard, then enlarge in
// two smooth steps so the bilinear filter leaves no visible blocks.
QPixmap lockBlurred(const QPixmap &src)
{
    if (src.isNull())
        return src;
    const QSize full = src.size();
    const QSize tiny(qMax(1, full.width() / 40), qMax(1, full.height() / 40));
    const QSize mid(qMax(1, full.width() / 8), qMax(1, full.height() / 8));
    QImage img = src.toImage().scaled(tiny, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    img = img.scaled(mid, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    img = img.scaled(full, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    return QPixmap::fromImage(img);
}

const char *const kLockMenuStyle =
    "QMenu { background: #2c2c2c; color: white; border: 1px solid rgba(255,255,255,30); border-radius: 8px; padding: 4px; }"
    "QMenu::item { padding: 7px 32px 7px 14px; border-radius: 4px; font-size: 14px; }"
    "QMenu::item:selected { background: rgba(255,255,255,24); }"
    "QMenu::item:disabled { color: rgba(255,255,255,120); }";

const char *const kLockIconButtonStyle =
    "QToolButton { background: transparent; border: 1px solid transparent; border-radius: 4px; }"
    "QToolButton:hover { background: rgba(255,255,255,26); }"
    "QToolButton:pressed { background: rgba(255,255,255,16); }"
    "QToolButton:checked { background: rgba(255,255,255,18); border: 1px solid rgba(255,255,255,140); }"
    "QToolButton::menu-indicator { image: none; width: 0px; }";

} // namespace

LockScreen::LockScreen(QWidget *parent)
    : QWidget(parent)
{
    // A top-level window (even when it has a parent) so it can cover external
    // X11 apps too, not just the shell's own child widgets. The bypass hint
    // makes it override-redirect on X11, so Openbox cannot restack it.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::X11BypassWindowManagerHint);
    setFocusPolicy(Qt::StrongFocus);

    // ---- Stage 1 (underneath): sign-in on the blurred wallpaper ----------
    // Both stages are positioned by resizeEvent(); the lock stage lies on top
    // and slides up to reveal the sign-in stage, as in Windows 11.
    m_loginLayer = new QWidget(this);
    m_loginLayer->setObjectName("lockSignInStage");
    auto *ll = new QVBoxLayout(m_loginLayer);
    ll->setContentsMargins(24, 24, 24, 20);
    ll->setSpacing(0);
    ll->addStretch(5);

    // Same account name and picture as Start and Settings
    auto *avatar = new QLabel(m_loginLayer);
    m_accountPicture = avatar;
    avatar->setFixedSize(192, 192);
    avatar->setAlignment(Qt::AlignCenter);
    // Picture or Windows' grey default silhouette (never the distribution logo)
    avatar->setPixmap(UserAccount::avatar(192, true));
    avatar->setStyleSheet("background: transparent;");

    auto *userLbl = new QLabel(UserAccount::displayName(), m_loginLayer);
    userLbl->setObjectName("lockUserName");
    userLbl->setAlignment(Qt::AlignCenter);
    userLbl->setStyleSheet(lockTextStyle(28, 600));

    // Password box: 300 px, 4 px corners, dark translucent fill; the reveal
    // (eye) and submit (arrow) buttons sit inside the field on the right.
    m_passEdit = new QLineEdit(m_loginLayer);
    m_passEdit->setObjectName("lockPassword");
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setFixedSize(300, 36);
    m_passEdit->setTextMargins(0, 0, 66, 0);
    m_passEdit->setStyleSheet(
        "QLineEdit#lockPassword { background: rgba(0,0,0,110); color: white; "
        "border: 1px solid rgba(255,255,255,46); border-bottom: 1px solid rgba(255,255,255,150); "
        "border-radius: 4px; padding-left: 10px; font-size: 15px; selection-background-color: #0067c0; }"
        "QLineEdit#lockPassword:focus { border-bottom: 2px solid #60cdff; }"
        "QLineEdit#lockPassword:disabled { color: rgba(255,255,255,120); }");
    {
        QPalette pal = m_passEdit->palette();
        pal.setColor(QPalette::PlaceholderText, QColor(255, 255, 255, 175));
        m_passEdit->setPalette(pal);
    }
    const QString innerBtnStyle =
        "QToolButton { background: transparent; border: none; border-radius: 3px; }"
        "QToolButton:hover { background: rgba(255,255,255,30); }"
        "QToolButton:pressed { background: rgba(255,255,255,18); }";
    m_revealBtn = new QToolButton(m_passEdit);
    m_revealBtn->setObjectName("lockRevealButton");
    m_revealBtn->setToolTip("Wachtwoord weergeven");
    m_revealBtn->setIcon(WinIcons::fluentGlyph("eye", 16, Qt::white));
    m_revealBtn->setIconSize(QSize(16, 16));
    m_revealBtn->setGeometry(300 - 66, 3, 30, 30);
    m_revealBtn->setFocusPolicy(Qt::NoFocus);
    m_revealBtn->setCursor(Qt::ArrowCursor);
    m_revealBtn->setStyleSheet(innerBtnStyle);
    m_revealBtn->hide();
    m_submitBtn = new QToolButton(m_passEdit);
    m_submitBtn->setObjectName("lockSubmitButton");
    m_submitBtn->setToolTip("Verzenden");
    m_submitBtn->setIcon(WinIcons::fluentGlyph("forward", 16, Qt::white));
    m_submitBtn->setIconSize(QSize(16, 16));
    m_submitBtn->setGeometry(300 - 34, 3, 30, 30);
    m_submitBtn->setFocusPolicy(Qt::NoFocus);
    m_submitBtn->setCursor(Qt::ArrowCursor);
    m_submitBtn->setStyleSheet(innerBtnStyle);

    // Windows: "Het wachtwoord is onjuist. Probeer het opnieuw." + OK, in place of the box
    m_errorPanel = new QWidget(m_loginLayer);
    m_errorPanel->setObjectName("lockErrorPanel");
    auto *epl = new QVBoxLayout(m_errorPanel);
    epl->setContentsMargins(0, 0, 0, 0);
    epl->setSpacing(18);
    m_errLbl = new QLabel(m_errorPanel);
    m_errLbl->setObjectName("lockErrorText");
    m_errLbl->setAlignment(Qt::AlignCenter);
    m_errLbl->setWordWrap(true);
    m_errLbl->setFixedWidth(440); // the standard message fits on one line, as in Windows
    m_errLbl->setStyleSheet(lockTextStyle(15, 400));
    m_errOk = new QPushButton("OK", m_errorPanel);
    m_errOk->setObjectName("lockErrorOk");
    m_errOk->setFixedSize(120, 32);
    m_errOk->setStyleSheet(
        "QPushButton#lockErrorOk { background: rgba(255,255,255,40); color: white; border: 1px solid rgba(255,255,255,60); "
        "border-radius: 4px; font-size: 14px; }"
        "QPushButton#lockErrorOk:hover { background: rgba(255,255,255,58); }"
        "QPushButton#lockErrorOk:focus { border: 2px solid white; }"
        "QPushButton#lockErrorOk:disabled { color: rgba(255,255,255,110); background: rgba(255,255,255,20); }");
    epl->addWidget(m_errLbl, 0, Qt::AlignHCenter);
    epl->addWidget(m_errOk, 0, Qt::AlignHCenter);
    m_errorPanel->hide();

    m_busyLbl = new QLabel(m_loginLayer);
    m_busyLbl->setObjectName("lockBusyText");
    m_busyLbl->setAlignment(Qt::AlignCenter);
    m_busyLbl->setStyleSheet(lockTextStyle(15, 400));

    // "Aanmeldingsopties": expands to one icon per sign-in method
    m_optionsLink = new QPushButton("Aanmeldingsopties", m_loginLayer);
    m_optionsLink->setObjectName("lockSignInOptions");
    m_optionsLink->setFocusPolicy(Qt::TabFocus);
    m_optionsLink->setCursor(Qt::PointingHandCursor);
    m_optionsLink->setStyleSheet(
        QString("QPushButton#lockSignInOptions { border: none; padding: 4px 6px; %1 }"
                "QPushButton#lockSignInOptions:hover { text-decoration: underline; }")
            .arg(lockTextStyle(14, 400)));

    m_optionsRow = new QWidget(m_loginLayer);
    m_optionsRow->setObjectName("lockSignInOptionsRow");
    auto *orl = new QHBoxLayout(m_optionsRow);
    orl->setContentsMargins(0, 0, 0, 0);
    orl->setSpacing(8);
    auto makeOption = [this](const QString &name, const QString &glyph, const QString &tip) {
        auto *b = new QToolButton(m_optionsRow);
        b->setObjectName(name);
        b->setCheckable(true);
        b->setAutoExclusive(true);
        b->setToolTip(tip);
        b->setIcon(WinIcons::fluentGlyph(glyph, 20, Qt::white));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(40, 40);
        b->setFocusPolicy(Qt::TabFocus);
        b->setStyleSheet(kLockIconButtonStyle);
        return b;
    };
    m_optPin = makeOption("lockOptionPin", "apps", "Pincode");
    m_optPassword = makeOption("lockOptionPassword", "key", "Wachtwoord");
    orl->addWidget(m_optPin);
    orl->addWidget(m_optPassword);
    m_optionsRow->hide();

    ll->addWidget(avatar, 0, Qt::AlignHCenter);
    ll->addSpacing(16);
    ll->addWidget(userLbl);
    ll->addSpacing(22);
    ll->addWidget(m_passEdit, 0, Qt::AlignHCenter);
    ll->addWidget(m_errorPanel, 0, Qt::AlignHCenter);
    ll->addSpacing(8);
    ll->addWidget(m_busyLbl);
    ll->addSpacing(8);
    ll->addWidget(m_optionsLink, 0, Qt::AlignHCenter);
    ll->addSpacing(6);
    ll->addWidget(m_optionsRow, 0, Qt::AlignHCenter);
    ll->addStretch(6);

    // Bottom-right, exactly like Windows: network, accessibility, power
    auto *cornerRow = new QHBoxLayout();
    cornerRow->setSpacing(4);
    cornerRow->addStretch();
    auto makeCornerButton = [this](const QString &name, const QString &glyph, const QString &tip) {
        auto *b = new QToolButton(m_loginLayer);
        b->setObjectName(name);
        b->setToolTip(tip);
        b->setIcon(WinIcons::fluentGlyph(glyph, 20, Qt::white));
        b->setIconSize(QSize(20, 20));
        b->setFixedSize(40, 40);
        b->setFocusPolicy(Qt::TabFocus);
        b->setPopupMode(QToolButton::InstantPopup);
        b->setStyleSheet(kLockIconButtonStyle);
        return b;
    };
    m_netBtn = makeCornerButton("lockNetworkButton", "wifi", "Netwerk");
    auto *netMenu = new QMenu(m_netBtn);
    netMenu->setStyleSheet(kLockMenuStyle);
    connect(netMenu, &QMenu::aboutToShow, this, [netMenu] {
        netMenu->clear();
        const QString kind = lockNetworkKind();
        QAction *st = netMenu->addAction(kind.isEmpty() ? "Niet verbonden"
                                         : kind == QLatin1String("wifi") ? "Verbonden via wifi"
                                                                         : "Verbonden via ethernet");
        st->setEnabled(false);
    });
    m_netBtn->setMenu(netMenu);

    auto *a11yBtn = makeCornerButton("lockAccessibilityButton", "accessibility", "Toegankelijkheid");
    auto *a11yMenu = new QMenu(a11yBtn);
    a11yMenu->setStyleSheet(kLockMenuStyle);
    QAction *magAct = a11yMenu->addAction("Vergrootglas");
    connect(magAct, &QAction::triggered, this, [this] {
        if (!m_magnifier)
            m_magnifier = new MagnifierOverlay(this);
        m_magnifier->toggleOpen();
        keepOnTop();
    });
    QAction *oskAct = a11yMenu->addAction("Schermtoetsenbord");
    connect(oskAct, &QAction::triggered, this, [this] {
        if (!m_osk) {
            m_osk = new OnScreenKeyboard(this);
            // Type straight into the sign-in box: xdotool cannot reach it in the Wayland
            // session. tryUnlock() and the key path both respect isEnabled() while checking.
            m_osk->setDirectTarget(m_passEdit);
        }
        m_osk->toggleOpen(size());
        keepOnTop();
        if (m_passEdit->isVisible() && m_passEdit->isEnabled())
            m_passEdit->setFocus();
    });
    QAction *narratorAct = a11yMenu->addAction("Verteller");
    narratorAct->setCheckable(true);
    narratorAct->setChecked(QSettings("Arento", "ArentoOS").value("accessibility/screenReader", false).toBool());
    connect(narratorAct, &QAction::toggled, this, [](bool on) { Accessibility::setScreenReader(on); });
    a11yBtn->setMenu(a11yMenu);

    // Same power actions as the old text buttons, plus sleep (Windows order)
    auto *powerBtn = makeCornerButton("lockPowerButton", "power", "Energie");
    auto *powerMenu = new QMenu(powerBtn);
    powerMenu->setStyleSheet(kLockMenuStyle);
    connect(powerMenu->addAction("Slaapstand"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"suspend"}); });
    connect(powerMenu->addAction("Afsluiten"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"poweroff"}); });
    connect(powerMenu->addAction("Opnieuw opstarten"), &QAction::triggered, this,
            [] { QProcess::startDetached("systemctl", {"reboot"}); });
    powerBtn->setMenu(powerMenu);

    cornerRow->addWidget(m_netBtn);
    cornerRow->addWidget(a11yBtn);
    cornerRow->addWidget(powerBtn);
    ll->addLayout(cornerRow);

    // ---- Stage 0 (on top): lock screen, clock + date on the wallpaper ----
    m_clockLayer = new QWidget(this);
    m_clockLayer->setObjectName("lockClockStage");
    m_clockLayer->installEventFilter(this); // paints the (sharp) wallpaper
    auto *cl = new QVBoxLayout(m_clockLayer);
    cl->setContentsMargins(24, 24, 28, 22);
    cl->setSpacing(0);
    cl->addStretch(2);

    m_bigTime = new QLabel(m_clockLayer);
    m_bigTime->setObjectName("lockClock");
    m_bigTime->setAlignment(Qt::AlignCenter);
    m_bigTime->setStyleSheet(lockTextStyle(104, 600));

    m_bigDate = new QLabel(m_clockLayer);
    m_bigDate->setObjectName("lockDate");
    m_bigDate->setAlignment(Qt::AlignCenter);
    m_bigDate->setStyleSheet(lockTextStyle(22, 400));

    cl->addWidget(m_bigTime);
    cl->addWidget(m_bigDate);
    cl->addStretch(4);
    m_info = new LockInfoPanel(m_clockLayer);
    cl->addWidget(m_info);
    cl->addStretch(1);

    // Small status icons bottom-right (network; battery only when present)
    auto *statusRow = new QHBoxLayout();
    statusRow->setSpacing(18);
    statusRow->addStretch();
    m_lockNetIcon = new QLabel(m_clockLayer);
    m_lockNetIcon->setObjectName("lockStatusNetwork");
    m_lockNetIcon->setStyleSheet("background: transparent;");
    m_lockBatIcon = new QLabel(m_clockLayer);
    m_lockBatIcon->setObjectName("lockStatusBattery");
    m_lockBatIcon->setStyleSheet("background: transparent;");
    statusRow->addWidget(m_lockNetIcon);
    statusRow->addWidget(m_lockBatIcon);
    cl->addLayout(statusRow);

    m_slideAnim = new QPropertyAnimation(m_clockLayer, "pos", this);
    m_slideAnim->setDuration(250);
    m_slideAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_slideAnim, &QPropertyAnimation::finished, this, [this] {
        if (m_inLogin)
            m_clockLayer->hide();
    });

    connect(m_passEdit, &QLineEdit::returnPressed, this, &LockScreen::tryUnlock);
    connect(m_submitBtn, &QToolButton::clicked, this, &LockScreen::tryUnlock);
    connect(m_passEdit, &QLineEdit::textChanged, this, [this](const QString &t) {
        m_revealBtn->setVisible(!t.isEmpty());
    });
    // Windows' eye button reveals the password only while it is held down
    connect(m_revealBtn, &QToolButton::pressed, this, [this] { m_passEdit->setEchoMode(QLineEdit::Normal); });
    connect(m_revealBtn, &QToolButton::released, this, [this] { m_passEdit->setEchoMode(QLineEdit::Password); });
    connect(m_errOk, &QPushButton::clicked, this, &LockScreen::clearError);
    connect(m_optionsLink, &QPushButton::clicked, this, [this] {
        m_optPin->setVisible(lockPinConfigured());
        m_optionsRow->setVisible(m_optionsRow->isHidden());
    });
    connect(m_optPin, &QToolButton::clicked, this, [this] { setPinMode(true); });
    connect(m_optPassword, &QToolButton::clicked, this, [this] { setPinMode(false); });

    auto *t = new QTimer(this);
    auto updClock = [this] {
        const QDateTime now = QDateTime::currentDateTime();
        m_bigTime->setText(now.toString("HH:mm"));
        m_bigDate->setText(QLocale().toString(now, "dddd d MMMM"));
    };
    connect(t, &QTimer::timeout, this, updClock);
    connect(t, &QTimer::timeout, this, [this] {
        // Status icons change rarely: refresh every 30 s
        if (QTime::currentTime().second() % 30 == 0)
            refreshStatusIcons();
    });
    t->start(1000);
    updClock();
    setPinMode(lockPinConfigured());
    refreshStatusIcons();
}

QString LockScreen::incorrectMessage(bool pin)
{
    return pin ? QStringLiteral("De pincode is onjuist. Probeer het opnieuw.")
               : QStringLiteral("Het wachtwoord is onjuist. Probeer het opnieuw.");
}

QString LockScreen::lockStatePath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty()) {
        dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        if (!dir.isEmpty()) {
            QDir().mkpath(dir);
            QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
    }
    return dir + "/arento-locked";
}

bool LockScreen::lockStatePending()
{
    return QFileInfo::exists(lockStatePath());
}

void LockScreen::engage(const QRect &geometry)
{
    // Current account picture each time the screen locks (it may have changed in Settings)
    if (m_accountPicture)
        m_accountPicture->setPixmap(UserAccount::avatar(192, true));
    // Persist the locked state first: if the shell crashes or is killed while
    // locked, the session watchdog restarts it and Desktop re-locks at startup.
    QFile marker(lockStatePath());
    if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        marker.write(QByteArray::number(QDateTime::currentSecsSinceEpoch()));
        marker.close();
    }

    m_engaged = true;
    if (DisplayBackend::isWayland()) {
        QScreen *primary = QGuiApplication::screenAt(geometry.center());
        if (!primary)
            primary = QGuiApplication::primaryScreen();
        setGeometry(primary ? primary->geometry() : geometry);

        DisplayBackend::LayerSurfaceConfig cfg;
        cfg.role = DisplayBackend::LayerRole::Overlay;
        cfg.anchors = DisplayBackend::AnchorTop | DisplayBackend::AnchorBottom
                    | DisplayBackend::AnchorLeft | DisplayBackend::AnchorRight;
        cfg.exclusiveZone = -1;
        cfg.keyboard = DisplayBackend::KeyboardInteractivity::Exclusive;
        cfg.scope = QStringLiteral("arento-lockscreen");
        cfg.screen = primary;
        DisplayBackend::configureLayerSurface(this, cfg);

        clearWaylandShields();
        for (QScreen *scr : QGuiApplication::screens()) {
            if (!scr || scr == primary)
                continue;
            auto *shield = new QWidget(nullptr, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
            shield->setAttribute(Qt::WA_ShowWithoutActivating);
            shield->setStyleSheet(QStringLiteral("background-color: #000000;"));
            shield->setGeometry(scr->geometry());
            DisplayBackend::LayerSurfaceConfig scfg = cfg;
            scfg.keyboard = DisplayBackend::KeyboardInteractivity::None;
            scfg.scope = QStringLiteral("arento-lockscreen-shield");
            scfg.screen = scr;
            DisplayBackend::configureLayerSurface(shield, scfg);
            shield->show();
            m_waylandShields.append(shield);
        }
    } else {
        setGeometry(geometry);
    }
    resetToClock();
    show();
    keepOnTop();

    if (!m_guardTimer) {
        m_guardTimer = new QTimer(this);
        m_guardTimer->setInterval(500);
        connect(m_guardTimer, &QTimer::timeout, this, &LockScreen::keepOnTop);
    }
    m_guardTimer->start();
}

LockScreen::~LockScreen()
{
    clearWaylandShields();
}

void LockScreen::clearWaylandShields()
{
    for (QWidget *shield : m_waylandShields) {
        if (shield) {
            shield->hide();
            shield->deleteLater();
        }
    }
    m_waylandShields.clear();
}

void LockScreen::closeEvent(QCloseEvent *e)
{
    if (m_engaged) {
        e->ignore();
        return;
    }
    QWidget::closeEvent(e);
}

bool LockScreen::accessibilityToolOpen() const
{
    return (m_magnifier && m_magnifier->isVisible()) || (m_osk && m_osk->isVisible());
}

void LockScreen::keepOnTop()
{
    if (!m_engaged)
        return;
    // A menu of the sign-in screen (power, accessibility, network) holds its
    // own grab; re-grabbing or raising now would close it under the pointer.
    if (QApplication::activePopupWidget())
        return;
    if (!isVisible())
        show();
    raise();
    activateWindow();
    // Retry the grabs every tick: they fail while another client (a menu, a
    // drag) still holds a grab, and Openbox/global hotkeys must not see keys.
    // The pointer is released while the magnifier or the on-screen keyboard
    // is open, so they can be used; the keyboard stays grabbed.
    const bool toolOpen = accessibilityToolOpen();
    if (QWindow *w = windowHandle()) {
        w->setKeyboardGrabEnabled(true);
        w->setMouseGrabEnabled(!toolOpen);
    }
    if (m_magnifier && m_magnifier->isVisible())
        m_magnifier->raise();
    if (m_osk && m_osk->isVisible())
        m_osk->raise();
    if (m_inLogin) {
        QWidget *fw = QApplication::focusWidget();
        if (!fw || !isAncestorOf(fw)) {
            if (!m_errorPanel->isHidden())
                m_errOk->setFocus();
            else
                m_passEdit->setFocus();
        }
    }
}

void LockScreen::setWallpaper(const QPixmap &wp, const QString &bgHex)
{
    m_wallpaper = wp;
    m_bgHex = bgHex;
    m_sharpBackdrop = QPixmap();
    m_blurBackdrop = QPixmap();
    m_backdropSize = QSize();
    update();
    m_clockLayer->update();
}

void LockScreen::ensureBackdrops()
{
    const QSize sz(qMax(1, width()), qMax(1, height()));
    if (m_backdropSize == sz && !m_sharpBackdrop.isNull())
        return;
    m_backdropSize = sz;
    QPixmap sharp(sz);
    {
        QPainter p(&sharp);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        if (!m_wallpaper.isNull()) {
            const QPixmap scaled = m_wallpaper.scaled(sz, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            p.drawPixmap((sz.width() - scaled.width()) / 2, (sz.height() - scaled.height()) / 2, scaled);
        } else {
            const QColor base(m_bgHex);
            QRadialGradient bg(sz.width() * 0.5, sz.height() * 0.45, qMax(sz.width(), sz.height()) * 0.85);
            bg.setColorAt(0.0, base.lighter(130));
            bg.setColorAt(1.0, base.darker(260));
            p.fillRect(QRect(QPoint(0, 0), sz), bg);
        }
    }
    m_sharpBackdrop = sharp;
    m_blurBackdrop = lockBlurred(sharp);
}

void LockScreen::resetToClock()
{
    m_inLogin = false;
    m_slideAnim->stop();
    clearError();
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_busyLbl->clear();
    m_optionsRow->hide();
    // Keep the covered sign-in stage out of the focus chain (Tab would otherwise
    // focus the password box under the clock); showSignIn() shows it again.
    m_loginLayer->hide();
    m_clockLayer->setGeometry(0, 0, width(), height());
    m_clockLayer->show();
    m_clockLayer->raise();
    refreshStatusIcons();
    update();
    setFocus();
}

void LockScreen::setNotifications(const QStringList &apps)
{
    m_info->setNotifications(apps);
}

void LockScreen::refreshStatusIcons()
{
    if (m_engaged)
        m_info->refresh();
    const QString kind = lockNetworkKind();
    const QString netGlyph = kind.isEmpty() ? QStringLiteral("globe") : kind;
    const QString netTip = kind.isEmpty() ? QStringLiteral("Niet verbonden")
                                          : QStringLiteral("Verbonden met internet");
    m_lockNetIcon->setPixmap(WinIcons::fluentGlyph(netGlyph, 20, Qt::white).pixmap(20, 20));
    m_lockNetIcon->setToolTip(netTip);
    m_netBtn->setIcon(WinIcons::fluentGlyph(netGlyph, 20, Qt::white));
    m_netBtn->setToolTip(netTip);

    const int pct = lockBatteryPercent();
    m_lockBatIcon->setVisible(pct >= 0);
    if (pct >= 0) {
        m_lockBatIcon->setPixmap(WinIcons::fluentGlyph("battery", 20, Qt::white).pixmap(20, 20));
        m_lockBatIcon->setToolTip(QString("%1% resterend").arg(pct));
    }
}

// ============================================================================
// 8b. Modern Fluent Acrylic Win+R Run Dialog (25H2)
// ============================================================================
FluentRunDialog::FluentRunDialog(bool dark, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint)
    , m_dark(dark)
{
    setWindowTitle("Uitvoeren (Win + R)");
    // Roomy enough for 13px text at 100% scale: the old 460x196 box squeezed the
    // combo box and the OK/Annuleren buttons so their text was clipped in half.
    setFixedSize(500, 252);
    setAttribute(Qt::WA_TranslucentBackground, true);
    Acrylic::enableCompositorBlur(this, 12);

    const QString fg = dark ? "#f3f3f3" : "#1a1a1a";
    const QString sub = dark ? "#a1a1aa" : "#52525b";
    const QString inputBg = dark ? "#24242a" : "#ffffff";
    const QString border = dark ? "#3f3f48" : "#d4d4dc";

    setStyleSheet(QString(
        "QLabel { color: %1; background: transparent; }"
        "QComboBox { background: %2; color: %1; border: 1px solid %3; border-bottom: 2px solid #0067c0; border-radius: 6px; padding: 0px 10px; min-height: 34px; font-size: 13px; }"
        "QComboBox QLineEdit { background: transparent; color: %1; border: none; padding: 0px; margin: 0px; min-height: 0px; font-size: 13px; }"
        "QComboBox::drop-down { border: none; width: 26px; }"
        "QCheckBox { color: %1; background: transparent; font-size: 12px; min-height: 20px; }"
        "QPushButton#runPrimary { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 0px 18px; min-height: 32px; min-width: 96px; font-size: 13px; font-weight: bold; }"
        "QPushButton#runPrimary:hover { background: #1975c5; }"
        "QPushButton#runSec { background: %2; color: %1; border: 1px solid %3; border-radius: 6px; padding: 0px 14px; min-height: 32px; min-width: 96px; font-size: 13px; }")
        .arg(fg, inputBg, border));

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(22, 18, 22, 18);
    vl->setSpacing(10);

    auto *hdr = new QLabel("<b>Uitvoeren</b>", this);
    hdr->setStyleSheet("font-size: 15px;");
    auto *desc = new QLabel("Typ de naam van een programma, map, document of opdracht:", this);
    desc->setStyleSheet(QString("font-size: 12px; color: %1;").arg(sub));
    desc->setWordWrap(true);
    vl->addWidget(hdr);
    vl->addWidget(desc);

    m_cmdBox = new QComboBox(this);
    m_cmdBox->setEditable(true);
    m_cmdBox->addItems(history());
    m_cmdBox->clearEditText();
    auto *fsModel = new QFileSystemModel(m_cmdBox);
    fsModel->setRootPath(QDir::homePath());
    auto *comp = new QCompleter(fsModel, m_cmdBox);
    comp->setCaseSensitivity(Qt::CaseInsensitive);
    m_cmdBox->setCompleter(comp);
    m_cmdBox->setFixedHeight(38);
    m_cmdBox->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    vl->addWidget(m_cmdBox);

    m_adminCheck = new QCheckBox("Als beheerder uitvoeren (pkexec)", this);
    vl->addWidget(m_adminCheck);

    vl->addStretch(1);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    row->addStretch();
    auto *okBtn = new QPushButton("OK", this);
    okBtn->setObjectName("runPrimary");
    okBtn->setDefault(true);
    auto *cancelBtn = new QPushButton("Annuleren", this);
    cancelBtn->setObjectName("runSec");
    for (auto *b : {okBtn, cancelBtn}) {
        b->setFixedHeight(34);
        b->setMinimumWidth(qMax(100, b->fontMetrics().horizontalAdvance(b->text()) + 40));
    }
    connect(okBtn, &QPushButton::clicked, this, [this] {
        recordHistory(command());
        accept();
    });
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    row->addWidget(okBtn);
    row->addWidget(cancelBtn);
    vl->addLayout(row);
}

QString FluentRunDialog::command() const
{
    return m_cmdBox ? m_cmdBox->currentText().trimmed() : QString();
}

bool FluentRunDialog::runAsAdmin() const
{
    return m_adminCheck && m_adminCheck->isChecked();
}

void FluentRunDialog::setCommandText(const QString &cmd)
{
    if (m_cmdBox) m_cmdBox->setEditText(cmd);
}

void FluentRunDialog::recordHistory(const QString &cmd)
{
    const QString c = cmd.trimmed();
    if (c.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QStringList h = s.value("run/history").toStringList();
    h.removeAll(c);
    h.prepend(c);
    while (h.size() > 20) h.removeLast();
    s.setValue("run/history", h);
}

QStringList FluentRunDialog::history()
{
    return QSettings("Arento", "ArentoOS").value("run/history").toStringList();
}

void FluentRunDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Acrylic::paintMaterial(p, this, rect(), {Acrylic::Material::Acrylic, 12, m_dark, true, 1.0});
}

void LockScreen::showSignIn()
{
    if (m_inLogin)
        return;
    m_inLogin = true;
    clearError();
    m_passEdit->clear();
    m_optionsRow->hide();
    setPinMode(lockPinConfigured());
    m_loginLayer->show();
    // Windows 11: the lock stage slides up and uncovers the sign-in stage
    m_slideAnim->stop();
    m_clockLayer->show();
    m_clockLayer->raise();
    m_slideAnim->setStartValue(m_clockLayer->pos());
    m_slideAnim->setEndValue(QPoint(0, -qMax(1, height())));
    m_slideAnim->start();
    update();
    if (m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

void LockScreen::setPinMode(bool pin)
{
    m_pinMode = pin;
    m_passEdit->setPlaceholderText(pin ? "Pincode" : "Wachtwoord");
    m_optPin->setVisible(lockPinConfigured());
    m_optPin->setChecked(pin);
    m_optPassword->setChecked(!pin);
    m_passEdit->clear();
    if (m_inLogin && m_passEdit->isVisible() && m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

void LockScreen::clearError()
{
    m_errorPanel->hide();
    m_errLbl->clear();
    m_passEdit->show();
    m_optionsLink->show();
    if (m_inLogin && m_passEdit->isEnabled())
        m_passEdit->setFocus();
}

static QString findUnixChkpwd()
{
    for (const char *p : {"/usr/sbin/unix_chkpwd", "/sbin/unix_chkpwd", "/usr/bin/unix_chkpwd"}) {
        if (QFileInfo(QString::fromLatin1(p)).isExecutable())
            return QString::fromLatin1(p);
    }
    return QString();
}

void LockScreen::tryUnlock()
{
    if (m_checking || !m_passEdit->isEnabled())
        return;

    // PIN is stored as a salted hash (security/pinHash); a legacy plain-text PIN is verified once and migrated
    const QString entered = m_passEdit->text();
    QSettings pinCfg("Arento", "ArentoOS");
    const QString legacyPin = pinCfg.value("security/pin").toString();
    if (Security::hasPinConfigured() || !legacyPin.isEmpty()) {
        bool pinOk = false;
        if (Security::hasPinConfigured()) {
            pinOk = Security::verifyPin(entered);
        } else {
            pinOk = (entered == legacyPin);
            if (pinOk) Security::setPin(legacyPin);
        }
        if (pinOk && !legacyPin.isEmpty()) pinCfg.remove("security/pin");
        if (pinOk) {
            finishUnlock();
            return;
        }
        // Like Windows ("Aanmeldingsopties"): the account password always works too,
        // so a forgotten PIN never locks the user out of their own session.
    }
    const bool pinMessage = m_pinMode && lockPinConfigured();

    // No PIN: check the account password. unix_chkpwd is the setuid helper
    // from Linux-PAM that verifies the calling user's own password, so the
    // shell never needs to read /etc/shadow. An empty entry is rejected with
    // the same wording as a wrong one, as Windows does.
    if (entered.isEmpty()) {
        rejectAttempt(incorrectMessage(pinMessage));
        return;
    }
    const QString helper = findUnixChkpwd();
    if (helper.isEmpty()) {
        rejectAttempt("Wachtwoordcontrole niet beschikbaar (unix_chkpwd ontbreekt).");
        return;
    }
    const struct passwd *pw = getpwuid(getuid());
    if (!pw) {
        rejectAttempt("Gebruiker niet gevonden.");
        return;
    }

    m_checking = true;
    m_passEdit->setEnabled(false);
    m_busyLbl->setText("Welkom");

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, pinMessage](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        m_checking = false;
        m_busyLbl->clear();
        m_passEdit->setEnabled(true);
        if (st == QProcess::NormalExit && code == 0)
            finishUnlock();
        else
            rejectAttempt(incorrectMessage(pinMessage));
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return;
        proc->deleteLater();
        m_checking = false;
        m_busyLbl->clear();
        m_passEdit->setEnabled(true);
        rejectAttempt("Wachtwoordcontrole kon niet starten.");
    });
    // A helper that hangs would leave the lock screen waiting for ever: kill it, which counts as wrong
    QTimer::singleShot(10000, proc, [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });
    proc->start(helper, {QString::fromLocal8Bit(pw->pw_name), "nonull"});
    QByteArray secret = entered.toUtf8();
    secret.append('\0');
    proc->write(secret);
    secret.fill('\0');
    proc->closeWriteChannel();
}

void LockScreen::rejectAttempt(const QString &message)
{
    m_busyLbl->clear();
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    ++m_failedAttempts;
    // Windows replaces the box by the message and an OK button
    m_passEdit->hide();
    m_optionsLink->hide();
    m_optionsRow->hide();
    // A wrapped label inside a centred layout only gets one line of height unless told otherwise
    auto showError = [this](const QString &text) {
        m_errLbl->setText(text);
        m_errLbl->setMinimumHeight(m_errLbl->heightForWidth(m_errLbl->width()));
    };
    showError(message);
    m_errorPanel->show();
    // Slow down guessing: after 3 failures wait 2 s, 4 s, ... up to 30 s.
    if (m_failedAttempts >= 3) {
        const int waitMs = qMin(30000, 2000 * (m_failedAttempts - 2));
        m_passEdit->setEnabled(false);
        m_errOk->setEnabled(false);
        showError(message + QString(" Wacht %1 seconden.").arg(waitMs / 1000));
        QTimer::singleShot(waitMs, this, [this] {
            m_passEdit->setEnabled(true);
            m_errOk->setEnabled(true);
            if (!m_errorPanel->isHidden())
                m_errOk->setFocus();
            else
                m_passEdit->setFocus();
        });
    } else {
        m_errOk->setEnabled(true);
        m_errOk->setFocus();
    }
}

void LockScreen::unlockFromSession()
{
    if (m_engaged)
        finishUnlock();
}

void LockScreen::finishUnlock()
{
    m_failedAttempts = 0;
    m_engaged = false;
    if (m_guardTimer)
        m_guardTimer->stop();
    if (QWindow *w = windowHandle()) {
        w->setKeyboardGrabEnabled(false);
        w->setMouseGrabEnabled(false);
    }
    QFile::remove(lockStatePath());
    m_passEdit->clear();
    m_passEdit->setEchoMode(QLineEdit::Password);
    if (m_magnifier && m_magnifier->isVisible())
        m_magnifier->toggleOpen();
    if (m_osk && m_osk->isVisible())
        m_osk->hide();
    clearWaylandShields();
    hide();
    emit unlocked();
}

void LockScreen::paintEvent(QPaintEvent *)
{
    // Sign-in stage: blurred, darkened wallpaper (acrylic-like)
    ensureBackdrops();
    QPainter p(this);
    p.drawPixmap(0, 0, m_blurBackdrop);
    p.fillRect(rect(), QColor(0, 0, 0, 100));
}

bool LockScreen::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_clockLayer && event->type() == QEvent::Paint) {
        // Lock stage: the sharp wallpaper, slightly dimmed; it moves with the
        // layer while it slides up.
        ensureBackdrops();
        QPainter p(m_clockLayer);
        p.drawPixmap(0, 0, m_sharpBackdrop);
        p.fillRect(m_clockLayer->rect(), QColor(0, 0, 0, 46));
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void LockScreen::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    m_loginLayer->setGeometry(rect());
    m_slideAnim->stop();
    m_clockLayer->setGeometry(0, m_inLogin ? -height() : 0, width(), height());
    if (m_inLogin)
        m_clockLayer->hide();
}

void LockScreen::mousePressEvent(QMouseEvent *e)
{
    if (!m_inLogin) {
        showSignIn();
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

void LockScreen::wheelEvent(QWheelEvent *e)
{
    if (!m_inLogin && e->angleDelta().y() != 0) {
        showSignIn();
        e->accept();
        return;
    }
    QWidget::wheelEvent(e);
}

void LockScreen::keyPressEvent(QKeyEvent *e)
{
    if (!m_inLogin) {
        // Like Windows, a typed character already goes into the box
        const QString typed = e->text();
        showSignIn();
        if (typed.size() == 1 && typed.at(0).isPrint() && !typed.at(0).isSpace() && m_passEdit->isEnabled())
            m_passEdit->setText(typed);
        e->accept();
        return;
    }
    const bool confirmKey = e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter || e->key() == Qt::Key_Escape;
    if (!m_errorPanel->isHidden() && confirmKey && m_errOk->isEnabled()) {
        clearError();
        return;
    }
    // During the wait after failed attempts Escape must not hide the countdown message
    if (!m_errorPanel->isHidden() && !m_errOk->isEnabled()) {
        e->accept();
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        resetToClock();
        return;
    }
    // Swallow everything else (Alt+F4 included): only the password field and
    // the buttons may react while the screen is locked.
    e->accept();
}

// ============================================================================
// 6. OobeWizard (Windows 11 Eerste-keer-instelwizard / OOBE v2 — 6 stappen)
// ============================================================================
OobeWizard::OobeWizard(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Welkom bij Arento OS");
    resize(780, 560);
    setStyleSheet(
        "OobeWizard { background: #f3f6fb; color: #1a1a1a; }"
        "QWidget#oobeCard { background: #ffffff; border: 1px solid #dcdfe6; border-radius: 14px; }"
        "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 9px 24px; font-size: 13px; font-weight: bold; }"
        "QPushButton#primaryBtn:hover { background: #1975c5; }"
        "QPushButton#optBtn { background: #f8f9fb; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 11px 16px; font-size: 13px; text-align: left; }"
        "QPushButton#optBtn:hover { background: #e5f1fb; border-color: #0067c0; }"
        "QPushButton#optBtn:checked { background: #e5f1fb; border: 2px solid #0067c0; font-weight: bold; }"
        "QLineEdit, QComboBox { background: #ffffff; color: #1a1a1a; border: 1px solid #cbd5e1; border-radius: 6px; padding: 7px 10px; font-size: 13px; }"
        "QListWidget { background: #f8fafc; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 8px; padding: 4px; font-size: 13px; }"
        "QCheckBox { font-size: 13px; color: #1a1a1a; spacing: 8px; }");

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 18, 24, 18);
    outer->setSpacing(12);

    // Branded header + step pills
    auto *topBar = new QHBoxLayout();
    auto *logoLbl = new QLabel(this);
    logoLbl->setPixmap(WinIcons::startLogo(26).pixmap(26, 26));
    auto *brandLbl = new QLabel("<b>Arento OS</b> <span style='color:#64748b;'>— Eerste configuratie</span>", this);
    brandLbl->setStyleSheet("font-size: 14px;");
    topBar->addWidget(logoLbl);
    topBar->addSpacing(8);
    topBar->addWidget(brandLbl);
    topBar->addStretch();

    QList<QLabel *> pills;
    for (int i = 0; i < 6; ++i) {
        auto *pill = new QLabel(this);
        pill->setFixedSize(22, 6);
        pill->setStyleSheet(i == 0 ? "background:#0067c0; border-radius:3px;" : "background:#cbd5e1; border-radius:3px;");
        pills.append(pill);
        topBar->addWidget(pill);
        if (i < 5) topBar->addSpacing(4);
    }
    outer->addLayout(topBar);

    auto *card = new QWidget(this);
    card->setObjectName("oobeCard");
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(28, 22, 28, 22);
    cl->setSpacing(12);

    auto *stepLbl = new QLabel("Stap 1 van 6  •  Taal & Toetsenbord", card);
    stepLbl->setStyleSheet("color: #0067c0; font-size: 12px; font-weight: bold;");
    cl->addWidget(stepLbl);

    auto *stack = new QStackedWidget(card);

    // State tracked across steps for the final summary
    auto selLang = std::make_shared<QString>("Nederlands (België)");
    auto selKb = std::make_shared<QString>("België (AZERTY — punt)");
    auto selTheme = std::make_shared<QString>("Licht thema");
    auto selAlign = std::make_shared<QString>("Gecentreerd");

    // ── Stap 0: Taal & Toetsenbord ──
    auto *p0 = new QWidget(stack);
    auto *l0 = new QVBoxLayout(p0);
    l0->setSpacing(8);
    l0->addWidget(new QLabel("<b style='font-size:21px;'>Welkom bij Arento OS</b><br>"
                             "<span style='color:#52525b;'>Kies je systeemtaal en toetsenbordindeling om te beginnen.</span>", p0));
    auto *langCombo = new QComboBox(p0);
    langCombo->addItems({"Nederlands (België)", "Nederlands (Nederland)", "English (United States)", "Français (Belgique)"});
    connect(langCombo, &QComboBox::currentTextChanged, this, [selLang](const QString &t) {
        *selLang = t;
        Accessibility::setSystemLanguage(t);
    });
    l0->addWidget(langCombo);

    QList<QPushButton *> kbBtns;
    const QList<QPair<QString, QString>> kbOpts = {
        {"België (AZERTY — punt)", "be"},
        {"Nederland (QWERTY)", "nl"},
        {"VS Internationaal (QWERTY)", "us"}
    };
    for (int i = 0; i < kbOpts.size(); ++i) {
        auto *b = new QPushButton(kbOpts[i].first, p0);
        b->setObjectName("optBtn");
        b->setCheckable(true);
        b->setChecked(i == 0);
        kbBtns.append(b);
        l0->addWidget(b);
    }
    for (int i = 0; i < kbBtns.size(); ++i) {
        const QString code = kbOpts[i].second;
        const QString name = kbOpts[i].first;
        connect(kbBtns[i], &QPushButton::clicked, this, [kbBtns, i, code, name, selKb] {
            for (int j = 0; j < kbBtns.size(); ++j) kbBtns[j]->setChecked(j == i);
            *selKb = name;
            QSettings("Arento", "ArentoOS").setValue("input/keyboard", code);
            QProcess::startDetached("setxkbmap", {code});
        });
    }
    auto *kbTest = new QLineEdit(p0);
    kbTest->setPlaceholderText("Typ hier om je toetsenbordindeling te testen (bv. azerty / qwerty)...");
    l0->addWidget(kbTest);
    l0->addStretch();
    stack->addWidget(p0);

    // ── Stap 1: Verbinden met Wi-Fi / Netwerk ──
    auto *p1 = new QWidget(stack);
    auto *l1 = new QVBoxLayout(p1);
    l1->setSpacing(8);
    l1->addWidget(new QLabel("<b style='font-size:21px;'>Verbinden met een netwerk</b><br>"
                             "<span style='color:#52525b;'>Verbind met Wi-Fi voor apps en updates, of ga offline verder.</span>", p1));
    auto *netStatus = new QLabel("Netwerkstatus wordt gecontroleerd...", p1);
    netStatus->setStyleSheet("color: #0369a1; font-size: 12px; font-weight: bold;");
    l1->addWidget(netStatus);

    auto *wifiList = new QListWidget(p1);
    wifiList->setMinimumHeight(130);
    l1->addWidget(wifiList);

    auto *wifiRow = new QHBoxLayout();
    auto *wifiPass = new QLineEdit(p1);
    wifiPass->setEchoMode(QLineEdit::Password);
    wifiPass->setPlaceholderText("Wi-Fi wachtwoord...");
    auto *wifiConnBtn = new QPushButton("Verbinden", p1);
    wifiConnBtn->setObjectName("primaryBtn");
    auto *wifiScanBtn = new QPushButton("Vernieuwen", p1);
    wifiScanBtn->setObjectName("optBtn");
    wifiRow->addWidget(wifiPass, 1);
    wifiRow->addWidget(wifiConnBtn);
    wifiRow->addWidget(wifiScanBtn);
    l1->addLayout(wifiRow);

    // Two nmcli calls one after the other, both asynchronous: the wizard stays responsive
    auto scanGeneration = std::make_shared<int>(0); // only the latest scan may show its results
    auto scanWifi = [wifiList, netStatus, scanGeneration]() {
        const int generation = ++*scanGeneration;
        wifiList->clear();
        wifiList->addItem("Netwerken zoeken...");
        AsyncProc::run("nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "dev"}, wifiList,
                       [wifiList, netStatus, scanGeneration, generation](int, const QString &stOut, const QString &) {
            if (generation != *scanGeneration)
                return;
            bool wiredConnected = false;
            QString activeName;
            const QStringList stLines = stOut.split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : stLines) {
                const QStringList parts = SysBackends::splitNmcliTerse(ln);
                if (parts.size() >= 3 && parts[1] == "connected") {
                    wiredConnected = true;
                    activeName = parts[2] + " (" + parts[0] + ")";
                }
            }
            netStatus->setText(wiredConnected
                ? QString("✓ Verbonden met: %1").arg(activeName)
                : "Geen actieve verbinding gevonden — kies een Wi-Fi-netwerk of klik Volgende.");

            AsyncProc::run("nmcli", {"-t", "-f", "SSID,SIGNAL,SECURITY", "dev", "wifi", "list"}, wifiList,
                           [wifiList, wiredConnected, scanGeneration, generation](int, const QString &wpOut, const QString &) {
                if (generation != *scanGeneration)
                    return;
                wifiList->clear();
                const QStringList lines = wpOut.split('\n', Qt::SkipEmptyParts);
                for (const QString &ln : lines) {
                    const QStringList parts = SysBackends::splitNmcliTerse(ln);
                    if (parts.size() >= 2 && !parts[0].trimmed().isEmpty()) {
                        const QString sec = parts.size() >= 3 && !parts[2].isEmpty() ? parts[2] : "Open";
                        auto *it = new QListWidgetItem(QString("📶  %1   (%2%  •  %3)").arg(parts[0], parts[1], sec));
                        it->setData(Qt::UserRole, parts[0]);
                        wifiList->addItem(it);
                    }
                }
                if (wifiList->count() == 0) {
                    wifiList->addItem(wiredConnected
                        ? "Bekabelde Ethernet-verbinding actief (geen Wi-Fi-adapter vereist)"
                        : "Geen Wi-Fi-netwerken in bereik — je kunt deze stap veilig overslaan.");
                }
            }, 15000);
        }, 5000);
    };
    connect(wifiScanBtn, &QPushButton::clicked, this, scanWifi);
    connect(wifiConnBtn, &QPushButton::clicked, this, [wifiList, wifiPass, netStatus] {
        auto *cur = wifiList->currentItem();
        if (!cur) return;
        const QString ssid = cur->data(Qt::UserRole).toString();
        if (ssid.isEmpty()) return;
        netStatus->setText("Verbinden met " + ssid + "...");
        SysBackends::connectWifiWithSecret(ssid, wifiPass->text(), false);
    });
    scanWifi();
    l1->addStretch();
    stack->addWidget(p1);

    // ── Stap 2: Personaliseer je bureaublad ──
    auto *p2 = new QWidget(stack);
    auto *l2 = new QVBoxLayout(p2);
    l2->setSpacing(10);
    l2->addWidget(new QLabel("<b style='font-size:21px;'>Personaliseer je bureaublad</b><br>"
                             "<span style='color:#52525b;'>Kies je kleurmodus, taakbalk-uitlijning en accentkleur (direct live zichtbaar).</span>", p2));
    auto *themeRow = new QHBoxLayout();
    auto *bLight = new QPushButton("☀️  Licht thema\nHeldere Arento-stijl", p2);
    bLight->setObjectName("optBtn"); bLight->setCheckable(true); bLight->setChecked(true);
    auto *bDark = new QPushButton("🌙  Donker thema\nRustig voor de ogen", p2);
    bDark->setObjectName("optBtn"); bDark->setCheckable(true);
    themeRow->addWidget(bLight, 1);
    themeRow->addWidget(bDark, 1);
    l2->addLayout(themeRow);

    auto *alignRow = new QHBoxLayout();
    auto *bCenter = new QPushButton("⬜  Taakbalk gecentreerd\nModerne Arento-indeling", p2);
    bCenter->setObjectName("optBtn"); bCenter->setCheckable(true); bCenter->setChecked(true);
    auto *bLeft = new QPushButton("◧  Taakbalk links uitgelijnd\nKlassieke Windows 10-indeling", p2);
    bLeft->setObjectName("optBtn"); bLeft->setCheckable(true);
    alignRow->addWidget(bCenter, 1);
    alignRow->addWidget(bLeft, 1);
    l2->addLayout(alignRow);

    connect(bLight, &QPushButton::clicked, this, [this, bLight, bDark, selTheme] {
        bLight->setChecked(true); bDark->setChecked(false); *selTheme = "Licht thema";
        QSettings("Arento", "ArentoOS").setValue("theme/dark", false); emit themeSelected(false);
    });
    connect(bDark, &QPushButton::clicked, this, [this, bLight, bDark, selTheme] {
        bDark->setChecked(true); bLight->setChecked(false); *selTheme = "Donker thema";
        QSettings("Arento", "ArentoOS").setValue("theme/dark", true); emit themeSelected(true);
    });
    connect(bCenter, &QPushButton::clicked, this, [this, bCenter, bLeft, selAlign] {
        bCenter->setChecked(true); bLeft->setChecked(false); *selAlign = "Gecentreerd";
        QSettings("Arento", "ArentoOS").setValue("taskbar/centered", true); emit alignmentSelected(true);
    });
    connect(bLeft, &QPushButton::clicked, this, [this, bCenter, bLeft, selAlign] {
        bLeft->setChecked(true); bCenter->setChecked(false); *selAlign = "Links uitgelijnd";
        QSettings("Arento", "ArentoOS").setValue("taskbar/centered", false); emit alignmentSelected(false);
    });

    auto *accRow = new QHBoxLayout();
    accRow->addWidget(new QLabel("<b>Accentkleur:</b>", p2));
    const QList<QPair<QString, QString>> accents = {
        {"Arento Blauw", "#0067c0"}, {"Smaragd", "#059669"}, {"Paars", "#7c3aed"}, {"Koraal", "#e11d48"}
    };
    for (const auto &ac : accents) {
        auto *sw = new QPushButton(ac.first, p2);
        sw->setStyleSheet(QString("background:%1; color:white; border:none; border-radius:6px; padding:6px 12px; font-size:12px; font-weight:bold;").arg(ac.second));
        const QString hex = ac.second;
        connect(sw, &QPushButton::clicked, this, [hex] {
            QSettings s("Arento", "ArentoOS");
            s.setValue("ui/accent", hex);
            s.setValue("theme/accent", hex);
        });
        accRow->addWidget(sw);
    }
    accRow->addStretch();
    l2->addLayout(accRow);
    l2->addStretch();
    stack->addWidget(p2);

    // ── Stap 3: Aanbevolen Open-Source App-pakketten ──
    auto *p3 = new QWidget(stack);
    auto *l3 = new QVBoxLayout(p3);
    l3->setSpacing(10);
    l3->addWidget(new QLabel("<b style='font-size:21px;'>Aanbevolen App-pakketten</b><br>"
                             "<span style='color:#52525b;'>Vink aan wat je direct via Arento Store (Flathub) wilt laten installeren.</span>", p3));
    auto *cbBrowser  = new QCheckBox("🌐  Internet && Communicatie — Firefox, Discord && Thunderbird", p3);
    auto *cbOffice   = new QCheckBox("📄  Kantoor && Documenten — LibreOffice (Word, Excel, PowerPoint)", p3);
    auto *cbGaming   = new QCheckBox("🎮  Gaming && Windows-apps — Steam, Bottles && Wine-compatibiliteit", p3);
    auto *cbCreative = new QCheckBox("🎨  Creatief && Media — VLC Media Player, GIMP && OBS Studio", p3);
    cbBrowser->setChecked(true);
    cbOffice->setChecked(true);
    for (auto *cb : {cbBrowser, cbOffice, cbGaming, cbCreative}) {
        cb->setStyleSheet("QCheckBox { background:#f8fafc; border:1px solid #d4d4d8; border-radius:8px; padding:11px 14px; font-size:13px; color:#1a1a1a; }");
        l3->addWidget(cb);
    }
    l3->addStretch();
    stack->addWidget(p3);

    // ── Stap 4: Privacy, Beveiliging & Systeemherstel ──
    auto *p4 = new QWidget(stack);
    auto *l4 = new QVBoxLayout(p4);
    l4->setSpacing(10);
    l4->addWidget(new QLabel("<b style='font-size:21px;'>100% Gratis, Privé &amp; Veilig</b><br>"
                             "<span style='color:#52525b;'>Geen reclame, geen verplichte cloud-account en 0% telemetrie.</span>", p4));
    auto *cbSnap = new QCheckBox("🛡️  Automatisch een Timeshift-herstelpunt maken vóór grote updates", p4);
    cbSnap->setChecked(true);
    auto *cbBat80 = new QCheckBox("🔋  Accubescherming (80% laadlimiet voor laptops inschakelen)", p4);
    auto *cbHotkeys = new QCheckBox("⌨️  Windows-sneltoetsen actief (Win+E, Win+I, Win+L, Win+G, Win+Shift+S)", p4);
    cbHotkeys->setChecked(true);
    cbHotkeys->setEnabled(false);
    for (auto *cb : {cbSnap, cbBat80, cbHotkeys}) {
        cb->setStyleSheet("QCheckBox { background:#f8fafc; border:1px solid #d4d4d8; border-radius:8px; padding:10px 14px; font-size:13px; color:#1a1a1a; }");
        l4->addWidget(cb);
    }
    l4->addStretch();
    stack->addWidget(p4);

    // ── Stap 5: Alles is klaar! ──
    auto *p5 = new QWidget(stack);
    auto *l5 = new QVBoxLayout(p5);
    l5->setSpacing(10);
    l5->addWidget(new QLabel("<b style='font-size:23px;'>Alles staat klaar!</b><br>"
                             "<span style='color:#52525b;'>Je persoonlijke Arento OS-bureaublad is helemaal ingesteld.</span>", p5));
    auto *summaryLbl = new QLabel(p5);
    summaryLbl->setWordWrap(true);
    summaryLbl->setStyleSheet("background:#f8fafc; border:1px solid #d4d4d8; border-radius:10px; padding:16px; font-size:13px; color:#1e293b; line-height:150%;");
    l5->addWidget(summaryLbl);
    l5->addStretch();
    stack->addWidget(p5);

    cl->addWidget(stack, 1);

    auto *navRow = new QHBoxLayout();
    auto *prevBtn = new QPushButton("Vorige", card);
    prevBtn->setObjectName("optBtn");
    prevBtn->setEnabled(false);
    auto *nextBtn = new QPushButton("Volgende", card);
    nextBtn->setObjectName("primaryBtn");
    navRow->addWidget(prevBtn);
    navRow->addStretch();
    navRow->addWidget(nextBtn);
    cl->addLayout(navRow);

    const QStringList stepTitles = {
        "Taal & Toetsenbord",
        "Netwerk & Wi-Fi",
        "Personaliseren",
        "Aanbevolen Apps",
        "Privacy & Beveiliging",
        "Voltooid"
    };

    auto updateStep = [=]() {
        stack->setCurrentIndex(m_step);
        stepLbl->setText(QString("Stap %1 van 6  •  %2").arg(m_step + 1).arg(stepTitles[m_step]));
        for (int i = 0; i < pills.size(); ++i) {
            pills[i]->setStyleSheet(i <= m_step
                ? "background:#0067c0; border-radius:3px;"
                : "background:#cbd5e1; border-radius:3px;");
        }
        prevBtn->setEnabled(m_step > 0);
        nextBtn->setText(m_step == 5 ? "Aan de slag" : "Volgende");
        if (m_step == 5) {
            QStringList packs;
            if (cbBrowser->isChecked())  packs << "Internet & Communicatie";
            if (cbOffice->isChecked())   packs << "Kantoor (LibreOffice)";
            if (cbGaming->isChecked())   packs << "Gaming & Wine";
            if (cbCreative->isChecked()) packs << "Creatief & Media";
            summaryLbl->setText(QString(
                "<b>Taal:</b> %1<br>"
                "<b>Toetsenbord:</b> %2<br>"
                "<b>Weergave:</b> %3 • Taakbalk %4<br>"
                "<b>App-pakketten:</b> %5<br>"
                "<b>Automatisch herstelpunt vóór updates:</b> %6")
                .arg(*selLang, *selKb, *selTheme, *selAlign,
                     packs.isEmpty() ? "Geen extra pakketten geselecteerd" : packs.join(", "),
                     cbSnap->isChecked() ? "Ingeschakeld" : "Uitgeschakeld"));
        }
    };
    connect(prevBtn, &QPushButton::clicked, this, [this, updateStep] {
        if (m_step > 0) { --m_step; updateStep(); }
    });
    connect(nextBtn, &QPushButton::clicked, this, [this, updateStep, cbBrowser, cbOffice, cbGaming, cbCreative, cbSnap, cbBat80] {
        if (m_step < 5) {
            ++m_step;
            updateStep();
        } else {
            QSettings st("Arento", "ArentoOS");
            st.setValue("oobe/completed", true);
            st.setValue("update/autoSnapshot", cbSnap->isChecked());
            const bool bat80 = cbBat80->isChecked();
            st.setValue("power/chargeLimit80", bat80);
            st.setValue("power/hwChargeLimit", bat80 ? 80 : 100);
            st.setValue("power/battery80", bat80);
            if (Hardware::hasBatteryChargeLimit())
                Hardware::setBatteryChargeLimit(bat80 ? 80 : 100);

            QStringList flatpaks;
            if (cbBrowser->isChecked())  flatpaks << "org.mozilla.firefox" << "com.discordapp.Discord" << "org.mozilla.Thunderbird";
            if (cbOffice->isChecked())   flatpaks << "org.libreoffice.LibreOffice";
            if (cbGaming->isChecked())   flatpaks << "com.valvesoftware.Steam" << "com.usebottles.bottles";
            if (cbCreative->isChecked()) flatpaks << "org.videolan.VLC" << "org.gimp.GIMP" << "com.obsproject.Studio";
            if (!flatpaks.isEmpty()) {
                QProcess::startDetached("sh", {"-c",
                    "flatpak remote-add --user --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo && "
                    "flatpak install -y --user --noninteractive flathub " + flatpaks.join(' ')});
            }
            emit finishedWizard();
        }
    });

    outer->addWidget(card, 1);
}
