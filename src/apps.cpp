#include "apps.h"
#include "icons.h"
#include "accessibility.h"
#include "security.h"
#include "printhelper.h"
#include "startmenu.h"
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
#include <QMouseEvent>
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
#include <memory>

// ============================================================================
// 1. PhotoViewer (Windows 11 Foto's-app)
// ============================================================================
PhotoViewer::PhotoViewer(const QString &initialPath, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Foto's");
    resize(920, 620);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *bar = new QWidget(this);
    bar->setObjectName("appBar");
    bar->setFixedHeight(44);
    auto *bl = new QHBoxLayout(bar);
    bl->setContentsMargins(12, 4, 12, 4);
    bl->setSpacing(6);

    auto makeBtn = [&](const QString &txt, const QString &tip) {
        auto *b = new QPushButton(txt, bar);
        b->setObjectName("toolBtn");
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    auto *btnOpen = makeBtn("Openen", "Afbeelding openen");
    auto *btnPrev = makeBtn("\u25C0", "Vorige afbeelding");
    auto *btnNext = makeBtn("\u25B6", "Volgende afbeelding");
    auto *btnZoomOut = makeBtn("\u2212", "Uitzoomen");
    auto *btnZoom100 = makeBtn("100%", "Ware grootte");
    auto *btnZoomIn = makeBtn("+", "Inzoomen");
    auto *btnRot = makeBtn("\u21BB Draaien", "90° rechtsom draaien");
    auto *btnFlip = makeBtn("\u21C4 Spiegelen", "Horizontaal spiegelen");
    auto *btnCrop169 = makeBtn("Snijden 16:9", "Midden bijsnijden naar 16:9");
    auto *btnCrop11 = makeBtn("1:1", "Midden bijsnijden naar vierkant 1:1");
    auto *filterCombo = new QComboBox(bar);
    filterCombo->addItems({"Origineel", "Zwart-wit", "Sepia", "Helderder", "Hoog contrast"});
    filterCombo->setFixedWidth(115);
    auto *btnSaveAs = makeBtn("Opslaan als...", "Bewerkte afbeelding opslaan");
    auto *btnPrint = makeBtn("Afdrukken…", "Afbeelding afdrukken, passend op de pagina (Ctrl+P; Ctrl+Shift+P: voorbeeld)");
    auto *btnWp = makeBtn("Als achtergrond", "Instellen als bureaubladachtergrond");
    btnWp->setObjectName("primaryBtn");

    connect(btnOpen, &QPushButton::clicked, this, [this] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", dir,
            "Afbeeldingen (*.png *.jpg *.jpeg *.webp *.bmp *.gif)");
        if (!p.isEmpty()) openImage(p);
    });
    connect(btnPrev, &QPushButton::clicked, this, [this] { stepImage(-1); });
    connect(btnNext, &QPushButton::clicked, this, [this] { stepImage(1); });
    connect(btnZoomOut, &QPushButton::clicked, this, [this] { m_zoom = qMax(0.2, m_zoom / 1.25); renderImage(); });
    connect(btnZoom100, &QPushButton::clicked, this, [this] { m_zoom = 1.0; renderImage(); });
    connect(btnZoomIn, &QPushButton::clicked, this, [this] { m_zoom = qMin(5.0, m_zoom * 1.25); renderImage(); });
    connect(btnRot, &QPushButton::clicked, this, [this] { m_rotation = (m_rotation + 90) % 360; renderImage(); });
    connect(btnFlip, &QPushButton::clicked, this, [this] { m_flipH = !m_flipH; renderImage(); });
    connect(btnCrop169, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(), 16.0 / 9.0));
        renderImage();
    });
    connect(btnCrop11, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        m_origPixmap = QPixmap::fromImage(cropAspect(m_origPixmap.toImage(), 1.0));
        renderImage();
    });
    connect(filterCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_filterIdx = idx;
        renderImage();
    });
    connect(btnSaveAs, &QPushButton::clicked, this, [this] {
        if (m_origPixmap.isNull()) return;
        const QString out = QFileDialog::getSaveFileName(this, "Bewerkte foto opslaan",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/bewerkt.png",
            "PNG (*.png);;JPEG (*.jpg)");
        if (!out.isEmpty() && buildProcessedPixmap().save(out))
            m_infoLabel->setText("Opgeslagen: " + out);
    });
    connect(btnPrint, &QPushButton::clicked, this, [this] { printImage(false); });
    {
        auto *scPrint = new QShortcut(QKeySequence::Print, this);
        scPrint->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPrint, &QShortcut::activated, this, [this] { printImage(false); });
        auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
        scPreview->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPreview, &QShortcut::activated, this, [this] { printImage(true); });
    }
    connect(btnWp, &QPushButton::clicked, this, [this] {
        if (!m_currentPath.isEmpty()) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaper", m_currentPath);
            emit wallpaperSelected(m_currentPath);
        }
    });

    bl->addWidget(btnOpen);
    bl->addWidget(btnPrev);
    bl->addWidget(btnNext);
    bl->addWidget(btnZoomOut);
    bl->addWidget(btnZoom100);
    bl->addWidget(btnZoomIn);
    bl->addWidget(btnRot);
    bl->addWidget(btnFlip);
    bl->addWidget(btnCrop169);
    bl->addWidget(btnCrop11);
    bl->addWidget(filterCombo);
    bl->addWidget(btnSaveAs);
    bl->addWidget(btnPrint);
    bl->addStretch();
    bl->addWidget(btnWp);

    m_scroll = new QScrollArea(this);
    m_scroll->setAlignment(Qt::AlignCenter);
    m_scroll->setWidgetResizable(false);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_imgLabel = new QLabel("Klik op 'Openen' om een afbeelding te bekijken.", m_scroll);
    m_imgLabel->setAlignment(Qt::AlignCenter);
    m_scroll->setWidget(m_imgLabel);

    m_infoLabel = new QLabel("Geen afbeelding geladen", this);
    m_infoLabel->setObjectName("statusBar");

    vl->addWidget(bar);
    vl->addWidget(m_scroll, 1);
    vl->addWidget(m_infoLabel);

    setFocusPolicy(Qt::StrongFocus);
    setDarkTheme(false);
    if (!initialPath.isEmpty())
        openImage(initialPath);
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

void PhotoViewer::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "PhotoViewer, QScrollArea { background: #141416; color: #f3f3f3; }"
            "QWidget#appBar { background: #202024; border-bottom: 1px solid #303036; }"
            "QPushButton#toolBtn { background: transparent; color: #f3f3f3; border: none; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#toolBtn:hover { background: rgba(255,255,255,16); }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: bold; }"
            "QLabel#statusBar { background: #202024; color: #a1a1aa; padding: 5px 14px; font-size: 11px; border-top: 1px solid #303036; }");
    } else {
        setStyleSheet(
            "PhotoViewer, QScrollArea { background: #f3f3f6; color: #1a1a1a; }"
            "QWidget#appBar { background: #ffffff; border-bottom: 1px solid #e2e2e8; }"
            "QPushButton#toolBtn { background: transparent; color: #1a1a1a; border: none; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
            "QPushButton#toolBtn:hover { background: rgba(0,0,0,10); }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: bold; }"
            "QLabel#statusBar { background: #ffffff; color: #52525b; padding: 5px 14px; font-size: 11px; border-top: 1px solid #e2e2e8; }");
    }
}

void PhotoViewer::openImage(const QString &path)
{
    QPixmap pm(path);
    if (pm.isNull())
        return;
    m_currentPath = path;
    m_origPixmap = pm;
    m_rotation = 0;
    m_filterIdx = 0;
    m_flipH = false;
    m_zoom = 1.0;

    // Fit large images nicely into viewport
    if (pm.width() > 820 || pm.height() > 480)
        m_zoom = qMin(820.0 / pm.width(), 480.0 / pm.height());

    const QFileInfo fi(path);
    QDir dir(fi.absolutePath());
    m_siblings.clear();
    for (const QFileInfo &e : dir.entryInfoList({"*.png", "*.jpg", "*.jpeg", "*.webp", "*.bmp", "*.gif"}, QDir::Files, QDir::Name))
        m_siblings << e.absoluteFilePath();

    setWindowTitle(fi.fileName() + " \u2014 Foto's");
    renderImage();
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
    m_imgLabel->setPixmap(scaled);
    m_imgLabel->resize(scaled.size());
    m_infoLabel->setText(QString("%1   |   %2 \u00D7 %3 px   |   Zoom: %4%")
        .arg(QFileInfo(m_currentPath).fileName())
        .arg(m_origPixmap.width()).arg(m_origPixmap.height())
        .arg(int(m_zoom * 100)));
}

void PhotoViewer::stepImage(int delta)
{
    if (m_siblings.size() < 2) return;
    const int idx = m_siblings.indexOf(m_currentPath);
    if (idx < 0) return;
    const int next = (idx + delta + m_siblings.size()) % m_siblings.size();
    openImage(m_siblings[next]);
}

// ============================================================================
// 2. PaintApp (Windows 11 Paint)
// ============================================================================
class PaintCanvas : public QWidget
{
public:
    enum Tool { Brush, Eraser, Line, Rect, Ellipse, Text };

    explicit PaintCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(780, 480);
        m_bgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_bgLayer.fill(Qt::white);
        m_fgLayer = QImage(960, 560, QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
    }

    void setTool(Tool t) { m_tool = t; }
    void setColor(const QColor &c) { m_color = c; }
    void setBrushSize(int s) { m_brushSize = s; }
    void setActiveLayer(int idx) { m_activeLayer = qBound(0, idx, 1); }
    void setForegroundVisible(bool vis) { m_fgVisible = vis; update(); }
    QColor color() const { return m_color; }

    void mergeLayers()
    {
        pushUndo();
        QPainter p(&m_bgLayer);
        p.drawImage(0, 0, m_fgLayer);
        m_fgLayer.fill(Qt::transparent);
        update();
    }

    void pushUndo()
    {
        m_undo.append({m_bgLayer, m_fgLayer});
        if (m_undo.size() > 20)
            m_undo.removeFirst();
    }

    void undo()
    {
        if (!m_undo.isEmpty()) {
            const auto prev = m_undo.takeLast();
            m_bgLayer = prev.first;
            m_fgLayer = prev.second;
            update();
        }
    }

    void clearCanvas(const QColor &fill = Qt::white)
    {
        pushUndo();
        if (m_activeLayer == 1)
            m_fgLayer.fill(Qt::transparent);
        else
            m_bgLayer.fill(fill);
        update();
    }

    bool loadImage(const QString &path)
    {
        QImage loaded(path);
        if (loaded.isNull()) return false;
        pushUndo();
        m_bgLayer = loaded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        m_fgLayer = QImage(m_bgLayer.size(), QImage::Format_ARGB32_Premultiplied);
        m_fgLayer.fill(Qt::transparent);
        setMinimumSize(m_bgLayer.size());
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
        return flat;
    }

    bool saveImage(const QString &path) const
    {
        return flattened().save(path);
    }

protected:
    QImage &activeImage() { return m_activeLayer == 1 ? m_fgLayer : m_bgLayer; }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawImage(0, 0, m_bgLayer);
        if (m_fgVisible)
            p.drawImage(0, 0, m_fgLayer);
        if (m_drawing && (m_tool == Line || m_tool == Rect || m_tool == Ellipse)) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        if (m_tool == Text) {
            bool ok = false;
            const QString txt = QInputDialog::getText(this, "Tekst toevoegen", "Typ tekst voor op het canvas:", QLineEdit::Normal, "", &ok);
            if (ok && !txt.isEmpty()) {
                pushUndo();
                QPainter p(&activeImage());
                p.setRenderHint(QPainter::TextAntialiasing);
                p.setPen(m_color);
                QFont f("Sans Serif", qMax(12, m_brushSize * 3));
                p.setFont(f);
                p.drawText(e->pos(), txt);
                update();
            }
            return;
        }
        pushUndo();
        m_drawing = true;
        m_startPt = e->pos();
        m_lastPt = e->pos();
        m_curPt = e->pos();
        if (m_tool == Brush || m_tool == Eraser) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            if (m_tool == Eraser && m_activeLayer == 1)
                p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(m_tool == Eraser ? Qt::white : m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPoint(m_lastPt);
            update();
        }
    }

    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (!m_drawing) return;
        m_curPt = e->pos();
        if (m_tool == Brush || m_tool == Eraser) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            if (m_tool == Eraser && m_activeLayer == 1)
                p.setCompositionMode(QPainter::CompositionMode_Clear);
            p.setPen(QPen(m_tool == Eraser ? Qt::white : m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawLine(m_lastPt, m_curPt);
            m_lastPt = m_curPt;
        }
        update();
    }

    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!m_drawing || e->button() != Qt::LeftButton) return;
        m_curPt = e->pos();
        if (m_tool == Line || m_tool == Rect || m_tool == Ellipse) {
            QPainter p(&activeImage());
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
        m_drawing = false;
        update();
    }

private:
    void drawShape(QPainter &p, const QPoint &a, const QPoint &b) const
    {
        if (m_tool == Line) p.drawLine(a, b);
        else if (m_tool == Rect) p.drawRect(QRect(a, b).normalized());
        else if (m_tool == Ellipse) p.drawEllipse(QRect(a, b).normalized());
    }

    QImage m_bgLayer;
    QImage m_fgLayer;
    QList<QPair<QImage, QImage>> m_undo;
    Tool m_tool = Brush;
    QColor m_color = QColor("#1a1a1a");
    int m_brushSize = 4;
    int m_activeLayer = 0;
    bool m_fgVisible = true;
    bool m_drawing = false;
    QPoint m_startPt;
    QPoint m_lastPt;
    QPoint m_curPt;
};

PaintApp::PaintApp(QWidget *parent)
    : QWidget(parent)
    , m_canvas(new PaintCanvas(this))
    , m_status(new QLabel("Penseel  |  960 \u00D7 560 px", this))
{
    setWindowTitle("Paint");
    resize(980, 640);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *ribbon = new QWidget(this);
    ribbon->setObjectName("ribbon");
    auto *rl = new QHBoxLayout(ribbon);
    rl->setContentsMargins(10, 6, 10, 6);
    rl->setSpacing(6);

    auto makeBtn = [&](const QString &txt) {
        auto *b = new QPushButton(txt, ribbon);
        b->setObjectName("toolBtn");
        b->setFocusPolicy(Qt::NoFocus);
        return b;
    };

    auto *btnOpen = makeBtn("Openen");
    auto *btnSave = makeBtn("Opslaan");
    auto *btnPrint = makeBtn("Afdrukken…");
    btnPrint->setToolTip("Canvas afdrukken (Ctrl+P; Ctrl+Shift+P: afdrukvoorbeeld)");
    auto *btnUndo = makeBtn("\u21B6 Ongedaan");
    auto *btnClear = makeBtn("Wissen");
    auto *btnBrush = makeBtn("Penseel");
    auto *btnEraser = makeBtn("Gum");
    auto *btnLine = makeBtn("Lijn");
    auto *btnRect = makeBtn("Rechthoek");
    auto *btnCircle = makeBtn("Cirkel");
    auto *btnText = makeBtn("Tekst");
    auto *btnFill = makeBtn("Vullen");
    auto *layerCombo = new QComboBox(ribbon);
    layerCombo->addItems({"Laag 1 (Achtergrond)", "Laag 2 (Voorgrond)"});
    auto *fgVisChk = new QCheckBox("Laag 2", ribbon);
    fgVisChk->setChecked(true);
    auto *btnMerge = makeBtn("Samenvoegen");

    connect(btnOpen, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", QDir::homePath(), "Afbeeldingen (*.png *.jpg *.bmp)");
        if (!p.isEmpty()) openImage(p);
    });
    connect(btnPrint, &QPushButton::clicked, this, [this] { printCanvas(false); });
    {
        auto *scPrint = new QShortcut(QKeySequence::Print, this);
        scPrint->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPrint, &QShortcut::activated, this, [this] { printCanvas(false); });
        auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
        scPreview->setContext(Qt::WidgetWithChildrenShortcut);
        connect(scPreview, &QShortcut::activated, this, [this] { printCanvas(true); });
    }
    connect(btnSave, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getSaveFileName(this, "Afbeelding opslaan",
            QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + "/tekening.png", "PNG (*.png);;JPEG (*.jpg)");
        if (!p.isEmpty() && m_canvas->saveImage(p))
            m_status->setText("Opgeslagen: " + p);
    });
    connect(btnUndo, &QPushButton::clicked, m_canvas, &PaintCanvas::undo);
    connect(btnClear, &QPushButton::clicked, this, [this] { m_canvas->clearCanvas(Qt::white); });
    connect(btnBrush, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Brush); m_status->setText("Gereedschap: Penseel"); });
    connect(btnEraser, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Eraser); m_status->setText("Gereedschap: Gum"); });
    connect(btnLine, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Line); m_status->setText("Gereedschap: Lijn"); });
    connect(btnRect, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Rect); m_status->setText("Gereedschap: Rechthoek"); });
    connect(btnCircle, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Ellipse); m_status->setText("Gereedschap: Cirkel"); });
    connect(btnText, &QPushButton::clicked, this, [this] { m_canvas->setTool(PaintCanvas::Text); m_status->setText("Gereedschap: Tekst (klik op canvas)"); });
    connect(btnFill, &QPushButton::clicked, this, [this] { m_canvas->clearCanvas(m_canvas->color()); });
    connect(layerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        m_canvas->setActiveLayer(idx);
        m_status->setText(idx == 1 ? "Actieve laag: Voorgrond (transparant)" : "Actieve laag: Achtergrond");
    });
    connect(fgVisChk, &QCheckBox::toggled, m_canvas, &PaintCanvas::setForegroundVisible);
    connect(btnMerge, &QPushButton::clicked, this, [this] {
        m_canvas->mergeLayers();
        m_status->setText("Lagen samengevoegd naar Achtergrond.");
    });

    auto *sizeSlider = new QSlider(Qt::Horizontal, ribbon);
    sizeSlider->setRange(1, 32);
    sizeSlider->setValue(4);
    sizeSlider->setFixedWidth(72);
    connect(sizeSlider, &QSlider::valueChanged, m_canvas, &PaintCanvas::setBrushSize);

    rl->addWidget(btnOpen);
    rl->addWidget(btnSave);
    rl->addWidget(btnPrint);
    rl->addWidget(btnUndo);
    rl->addWidget(btnClear);
    rl->addSpacing(6);
    rl->addWidget(btnBrush);
    rl->addWidget(btnEraser);
    rl->addWidget(btnLine);
    rl->addWidget(btnRect);
    rl->addWidget(btnCircle);
    rl->addWidget(btnText);
    rl->addWidget(btnFill);
    rl->addSpacing(6);
    rl->addWidget(layerCombo);
    rl->addWidget(fgVisChk);
    rl->addWidget(btnMerge);
    rl->addSpacing(6);
    rl->addWidget(new QLabel("Dikte:", ribbon));
    rl->addWidget(sizeSlider);
    rl->addSpacing(6);

    const char *swatches[] = {"#1a1a1a", "#dc2626", "#f97316", "#eab308", "#16a34a", "#0067c0", "#7c3aed", "#ffffff"};
    for (const char *hex : swatches) {
        auto *sw = new QPushButton(ribbon);
        sw->setFixedSize(20, 20);
        sw->setFocusPolicy(Qt::NoFocus);
        sw->setStyleSheet(QString("QPushButton { background: %1; border: 1px solid #888; border-radius: 10px; }").arg(hex));
        const QColor col(hex);
        connect(sw, &QPushButton::clicked, this, [this, col] { m_canvas->setColor(col); });
        rl->addWidget(sw);
    }
    auto *btnColor = makeBtn("Kleur...");
    connect(btnColor, &QPushButton::clicked, this, [this] {
        const QColor c = QColorDialog::getColor(m_canvas->color(), this, "Kies een kleur");
        if (c.isValid()) m_canvas->setColor(c);
    });
    rl->addWidget(btnColor);
    rl->addStretch();

    auto *sc = new QScrollArea(this);
    sc->setWidget(m_canvas);
    sc->setAlignment(Qt::AlignCenter);
    sc->setFrameShape(QFrame::NoFrame);

    m_status->setObjectName("statusBar");

    vl->addWidget(ribbon);
    vl->addWidget(sc, 1);
    vl->addWidget(m_status);
    setFocusPolicy(Qt::StrongFocus);
    setDarkTheme(false);
}

bool PaintApp::openImage(const QString &path)
{
    if (!m_canvas->loadImage(path))
        return false;
    m_currentPath = path;
    setWindowTitle(QFileInfo(path).fileName() + " — Paint");
    m_status->setText("Geopend: " + path);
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
    if (dark) {
        setStyleSheet(
            "PaintApp, QScrollArea { background: #1e1e22; color: #f3f3f3; }"
            "QWidget#ribbon { background: #26262b; border-bottom: 1px solid #383840; }"
            "QPushButton#toolBtn { background: transparent; color: #f3f3f3; border: 1px solid #3c3c44; border-radius: 5px; padding: 4px 8px; font-size: 11px; }"
            "QPushButton#toolBtn:hover { background: #383842; }"
            "QLabel#statusBar { background: #26262b; color: #a1a1aa; padding: 4px 12px; font-size: 11px; border-top: 1px solid #383840; }");
    } else {
        setStyleSheet(
            "PaintApp, QScrollArea { background: #e8eaef; color: #1a1a1a; }"
            "QWidget#ribbon { background: #f8f9fb; border-bottom: 1px solid #dcdfe6; }"
            "QPushButton#toolBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 5px; padding: 4px 8px; font-size: 11px; }"
            "QPushButton#toolBtn:hover { background: #eef4fa; }"
            "QLabel#statusBar { background: #f8f9fb; color: #52525b; padding: 4px 12px; font-size: 11px; border-top: 1px solid #dcdfe6; }");
    }
}

// ============================================================================
// 3. ClockApp (Windows 11 Klok: Focus, Timer, Stopwatch, Wereldklok)
// ============================================================================
ClockApp::ClockApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Klok");
    resize(780, 500);

    auto *hl = new QHBoxLayout(this);
    hl->setContentsMargins(0, 0, 0, 0);
    hl->setSpacing(0);

    auto *nav = new QListWidget(this);
    nav->setObjectName("clockNav");
    nav->setFixedWidth(185);
    nav->addItems({"Focussessies", "Timer", "Stopwatch", "Wereldklok"});

    auto *pages = new QStackedWidget(this);
    pages->addWidget(buildFocusPage());
    pages->addWidget(buildTimerPage());
    pages->addWidget(buildStopwatchPage());
    pages->addWidget(buildWorldClockPage());

    connect(nav, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
    nav->setCurrentRow(0);

    hl->addWidget(nav);
    hl->addWidget(pages, 1);

    auto *worldTimer = new QTimer(this);
    connect(worldTimer, &QTimer::timeout, this, [this] {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        for (const auto &pair : m_worldClocks) {
            const QDateTime local = now.toTimeZone(QTimeZone(pair.second));
            pair.first->setText(QString("<b style='font-size:22px;'>%1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
                .arg(local.toString("HH:mm:ss"), QLocale().toString(local, "ddd d MMM")));
        }
    });
    worldTimer->start(1000);
    setDarkTheme(false);
}

void ClockApp::setDarkTheme(bool dark)
{
    if (dark) {
        setStyleSheet(
            "ClockApp { background: #191919; color: #f3f3f3; }"
            "QListWidget#clockNav { background: #202020; border: none; border-right: 1px solid #303030; padding: 10px 6px; outline: none; }"
            "QListWidget#clockNav::item { padding: 10px 12px; border-radius: 6px; color: #f3f3f3; font-size: 13px; }"
            "QListWidget#clockNav::item:selected { background: #333338; border-left: 3px solid #60cdff; font-weight: bold; }"
            "QWidget#clockCard { background: #252529; border: 1px solid #35353c; border-radius: 10px; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 18px; font-size: 13px; font-weight: bold; }"
            "QPushButton#secBtn { background: #2e2e34; color: #f3f3f3; border: 1px solid #42424a; border-radius: 6px; padding: 8px 14px; font-size: 13px; }");
    } else {
        setStyleSheet(
            "ClockApp { background: #f3f3f6; color: #1a1a1a; }"
            "QListWidget#clockNav { background: #f3f3f6; border: none; border-right: 1px solid #e2e2e8; padding: 10px 6px; outline: none; }"
            "QListWidget#clockNav::item { padding: 10px 12px; border-radius: 6px; color: #1a1a1a; font-size: 13px; }"
            "QListWidget#clockNav::item:selected { background: #e5e7ef; border-left: 3px solid #0067c0; font-weight: bold; }"
            "QWidget#clockCard { background: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 18px; font-size: 13px; font-weight: bold; }"
            "QPushButton#secBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 8px 14px; font-size: 13px; }");
    }
}

QWidget *ClockApp::buildFocusPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(16);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Focussessies</b>", p));

    m_focusDisp = new QLabel("25:00", p);
    m_focusDisp->setAlignment(Qt::AlignCenter);
    m_focusDisp->setStyleSheet("font-size: 56px; font-weight: bold;");
    vl->addWidget(m_focusDisp);

    auto *presets = new QHBoxLayout();
    presets->addStretch();
    for (int mins : {15, 25, 45}) {
        auto *b = new QPushButton(QString("%1 min").arg(mins), p);
        b->setObjectName("secBtn");
        connect(b, &QPushButton::clicked, this, [this, mins] {
            m_focusRunning = false;
            m_focusTimer->stop();
            m_focusBtn->setText("Focus starten");
            m_focusSecs = mins * 60;
            m_focusDisp->setText(QString("%1:00").arg(mins, 2, 10, QChar('0')));
        });
        presets->addWidget(b);
    }
    presets->addStretch();
    vl->addLayout(presets);

    m_focusBtn = new QPushButton("Focus starten", p);
    m_focusBtn->setObjectName("primaryBtn");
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

QStringList ClockApp::buildSystemdAlarmArgs(const QString &hhmm, const QString &label)
{
    const QString cal = QString("*-*-* %1:00").arg(hhmm.isEmpty() ? "08:00" : hhmm);
    return {"--user", "--on-calendar=" + cal, "notify-send", "Arento Wekker",
            label.isEmpty() ? "Je wekker gaat af!" : label};
}

QWidget *ClockApp::buildTimerPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Timer</b>", p));

    m_timerDisp = new QLabel("05:00", p);
    m_timerDisp->setAlignment(Qt::AlignCenter);
    m_timerDisp->setStyleSheet("font-size: 56px; font-weight: bold;");
    vl->addWidget(m_timerDisp);

    auto *setRow = new QHBoxLayout();
    setRow->addStretch();
    m_timerMin = new QSpinBox(p); m_timerMin->setRange(0, 180); m_timerMin->setValue(5); m_timerMin->setSuffix(" min");
    m_timerSec = new QSpinBox(p); m_timerSec->setRange(0, 59); m_timerSec->setValue(0); m_timerSec->setSuffix(" sec");
    setRow->addWidget(m_timerMin);
    setRow->addWidget(m_timerSec);
    setRow->addStretch();
    vl->addLayout(setRow);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    m_timerBtn = new QPushButton("Starten", p);
    m_timerBtn->setObjectName("primaryBtn");
    auto *resetBtn = new QPushButton("Reset", p);
    resetBtn->setObjectName("secBtn");
    btnRow->addWidget(m_timerBtn);
    btnRow->addWidget(resetBtn);
    btnRow->addStretch();
    vl->addLayout(btnRow);

    // Background systemd --user Alarm (fires even when ClockApp is closed)
    auto *alRow = new QHBoxLayout();
    auto *alTime = new QLineEdit("08:00", p); alTime->setFixedWidth(70);
    auto *alLbl  = new QLineEdit("Ochtendwekker", p);
    auto *alBtn  = new QPushButton("Achtergrondwekker plannen (systemd)", p);
    alBtn->setObjectName("secBtn");
    auto *alStatus = new QLabel("", p);
    alStatus->setStyleSheet("font-size: 11px; color: #71717a;");
    connect(alBtn, &QPushButton::clicked, this, [alTime, alLbl, alStatus] {
        const QString t = alTime->text().trimmed();
        const QString l = alLbl->text().trimmed();
        if (QProcess::startDetached("systemd-run", buildSystemdAlarmArgs(t, l)))
            alStatus->setText("Wekker gepland om " + t + " (blijft actief op de achtergrond).");
        else
            alStatus->setText("Kon systemd-run niet starten.");
    });
    alRow->addWidget(new QLabel("Wekker (HH:mm):", p));
    alRow->addWidget(alTime);
    alRow->addWidget(alLbl, 1);
    alRow->addWidget(alBtn);
    vl->addSpacing(12);
    vl->addLayout(alRow);
    vl->addWidget(alStatus);

    m_countdownTimer = new QTimer(this);
    m_countdownTimer->setInterval(1000);
    connect(m_countdownTimer, &QTimer::timeout, this, [this] {
        if (m_timerSecs > 0) {
            --m_timerSecs;
            m_timerDisp->setText(QString("%1:%2").arg(m_timerSecs / 60, 2, 10, QChar('0')).arg(m_timerSecs % 60, 2, 10, QChar('0')));
        } else {
            m_countdownTimer->stop();
            m_timerRunning = false;
            m_timerBtn->setText("Starten");
            emit notificationRequested("Timer afgelopen", "Je ingestelde timer is klaar!");
        }
    });
    connect(m_timerBtn, &QPushButton::clicked, this, [this] {
        if (!m_timerRunning) {
            if (m_timerSecs <= 0) m_timerSecs = m_timerMin->value() * 60 + m_timerSec->value();
            m_timerRunning = true;
            m_countdownTimer->start();
            m_timerBtn->setText("Pauzeren");
        } else {
            m_timerRunning = false;
            m_countdownTimer->stop();
            m_timerBtn->setText("Hervatten");
        }
    });
    connect(resetBtn, &QPushButton::clicked, this, [this] {
        m_timerRunning = false;
        m_countdownTimer->stop();
        m_timerSecs = m_timerMin->value() * 60 + m_timerSec->value();
        m_timerDisp->setText(QString("%1:%2").arg(m_timerSecs / 60, 2, 10, QChar('0')).arg(m_timerSecs % 60, 2, 10, QChar('0')));
        m_timerBtn->setText("Starten");
    });
    vl->addStretch();
    return p;
}

QWidget *ClockApp::buildStopwatchPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(14);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Stopwatch</b>", p));

    m_swDisp = new QLabel("00:00.00", p);
    m_swDisp->setAlignment(Qt::AlignCenter);
    m_swDisp->setStyleSheet("font-size: 52px; font-weight: bold;");
    vl->addWidget(m_swDisp);

    auto *row = new QHBoxLayout();
    row->addStretch();
    m_swBtn = new QPushButton("Starten", p); m_swBtn->setObjectName("primaryBtn");
    auto *lapBtn = new QPushButton("Ronde", p); lapBtn->setObjectName("secBtn");
    auto *rstBtn = new QPushButton("Reset", p); rstBtn->setObjectName("secBtn");
    row->addWidget(m_swBtn);
    row->addWidget(lapBtn);
    row->addWidget(rstBtn);
    row->addStretch();
    vl->addLayout(row);

    m_laps = new QListWidget(p);
    vl->addWidget(m_laps, 1);

    m_swTimer = new QTimer(this);
    m_swTimer->setInterval(30);
    auto fmtMs = [](qint64 ms) {
        const qint64 mins = ms / 60000;
        const qint64 secs = (ms / 1000) % 60;
        const qint64 cs = (ms / 10) % 100;
        return QString("%1:%2.%3").arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0')).arg(cs, 2, 10, QChar('0'));
    };
    connect(m_swTimer, &QTimer::timeout, this, [this, fmtMs] {
        m_swDisp->setText(fmtMs(m_swAccumMs + m_swElapsed.elapsed()));
    });
    connect(m_swBtn, &QPushButton::clicked, this, [this] {
        if (!m_swRunning) {
            m_swElapsed.start();
            m_swTimer->start();
            m_swRunning = true;
            m_swBtn->setText("Pauzeren");
        } else {
            m_swAccumMs += m_swElapsed.elapsed();
            m_swTimer->stop();
            m_swRunning = false;
            m_swBtn->setText("Hervatten");
        }
    });
    connect(lapBtn, &QPushButton::clicked, this, [this, fmtMs] {
        const qint64 cur = m_swRunning ? (m_swAccumMs + m_swElapsed.elapsed()) : m_swAccumMs;
        m_laps->insertItem(0, QString("Ronde %1   —   %2").arg(m_laps->count() + 1).arg(fmtMs(cur)));
    });
    connect(rstBtn, &QPushButton::clicked, this, [this] {
        m_swTimer->stop();
        m_swRunning = false;
        m_swAccumMs = 0;
        m_swDisp->setText("00:00.00");
        m_swBtn->setText("Starten");
        m_laps->clear();
    });
    return p;
}

QWidget *ClockApp::buildWorldClockPage()
{
    auto *p = new QWidget(this);
    auto *vl = new QVBoxLayout(p);
    vl->setContentsMargins(32, 28, 32, 28);
    vl->setSpacing(12);
    vl->addWidget(new QLabel("<b style='font-size:20px;'>Wereldklok</b>", p));

    struct City { const char *name; const char *tz; };
    const City cities[] = {
        {"Brussel / Amsterdam", "Europe/Brussels"},
        {"Londen",              "Europe/London"},
        {"New York",            "America/New_York"},
        {"Tokio",               "Asia/Tokyo"},
    };
    const QDateTime now = QDateTime::currentDateTimeUtc();
    for (const auto &c : cities) {
        auto *card = new QWidget(p);
        card->setObjectName("clockCard");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(18, 14, 18, 14);
        hl->addWidget(new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(c.name), card));
        hl->addStretch();
        const QDateTime local = now.toTimeZone(QTimeZone(c.tz));
        auto *tl = new QLabel(QString("<b style='font-size:22px;'>%1</b><br><span style='color:#71717a;font-size:11px;'>%2</span>")
            .arg(local.toString("HH:mm:ss"), QLocale().toString(local, "ddd d MMM")), card);
        tl->setAlignment(Qt::AlignRight);
        hl->addWidget(tl);
        m_worldClocks << qMakePair(tl, QByteArray(c.tz));
        vl->addWidget(card);
    }
    vl->addStretch();
    return p;
}

// ============================================================================
// 4. StoreApp (Arento Store met zoekbalk, categorieën, APT + Flatpak)
// ============================================================================
StoreApp::StoreApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Store");
    resize(860, 580);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(22, 18, 22, 18);
    vl->setSpacing(12);

    auto *hdrRow = new QHBoxLayout();
    hdrRow->addWidget(new QLabel("<b style='font-size:20px;'>Arento Store</b>", this));
    hdrRow->addStretch();
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText("Zoek apps (VLC, Discord, Steam, GIMP...)");
    m_search->setFixedWidth(280);
    connect(m_search, &QLineEdit::textChanged, this, &StoreApp::rebuildCards);
    hdrRow->addWidget(m_search);
    vl->addLayout(hdrRow);

    auto *catRow = new QHBoxLayout();
    for (const char *cat : {"Alles", "Internet", "Hulpmiddelen", "Media", "Creatief", "Kantoor", "Ontwikkeling", "Gaming"}) {
        auto *b = new QPushButton(cat, this);
        b->setObjectName("catBtn");
        b->setFocusPolicy(Qt::NoFocus);
        const QString c = cat;
        connect(b, &QPushButton::clicked, this, [this, c] { m_category = c; rebuildCards(); });
        catRow->addWidget(b);
    }
    catRow->addStretch();
    vl->addLayout(catRow);

    auto *sc = new QScrollArea(this);
    sc->setWidgetResizable(true);
    sc->setFrameShape(QFrame::NoFrame);
    m_cardsHost = new QWidget(sc);
    sc->setWidget(m_cardsHost);
    vl->addWidget(sc, 1);

    setDarkTheme(false);
    rebuildCards();
}

void StoreApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "StoreApp, QScrollArea { background: #191919; color: #f3f3f3; }"
            "QLineEdit { background: #26262b; color: #ffffff; border: 1px solid #3f3f46; border-radius: 14px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#catBtn { background: #28282e; color: #f3f3f3; border: 1px solid #3c3c44; border-radius: 14px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#catBtn:hover { background: #383842; }"
            "QWidget#storeCard { background: #252529; border: 1px solid #35353c; border-radius: 10px; }"
            "QPushButton#instBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-size: 12px; font-weight: bold; }");
    } else {
        setStyleSheet(
            "StoreApp, QScrollArea { background: #f3f3f6; color: #1a1a1a; }"
            "QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 14px; padding: 6px 12px; font-size: 12px; }"
            "QPushButton#catBtn { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 14px; padding: 5px 12px; font-size: 12px; }"
            "QPushButton#catBtn:hover { background: #e5f1fb; border-color: #0067c0; }"
            "QWidget#storeCard { background: #ffffff; border: 1px solid #e2e2e8; border-radius: 10px; }"
            "QPushButton#instBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-size: 12px; font-weight: bold; }");
    }
}

void StoreApp::rebuildCards()
{
    if (m_cardsHost->layout()) {
        while (QLayoutItem *it = m_cardsHost->layout()->takeAt(0)) {
            if (it->widget()) it->widget()->deleteLater();
            delete it;
        }
        delete m_cardsHost->layout();
    }

    auto *grid = new QGridLayout(m_cardsHost);
    grid->setContentsMargins(0, 4, 4, 8);
    grid->setSpacing(12);

    struct Entry { const char *name; const char *cat; const char *desc; const char *cmd; const char *bin; const char *flatpakId; };
    const Entry catalog[] = {
        {"Zen Browser",     "Internet",     "Moderne, snelle open-source browser op Firefox-basis (MPL 2.0)", "flatpak remote-add --if-not-exists --user flathub https://dl.flathub.org/repo/flathub.flatpakrepo && flatpak install -y --user flathub app.zen_browser.zen", "zen-browser", "app.zen_browser.zen"},
        {"LocalSend",       "Hulpmiddelen", "Open-source AirDrop: deel bestanden via Wi-Fi met pc/Android/iPhone (Apache 2.0)", "flatpak install -y --user flathub org.localsend.localsend_app", "localsend_app", "org.localsend.localsend_app"},
        {"KDE Connect",     "Hulpmiddelen", "Koppel je telefoon aan je pc: meldingen, klembord & bestanden (GPLv2+)", "sudo apt update && sudo apt install -y kdeconnect", "kdeconnect-app", ""},
        {"qBittorrent",     "Internet",     "Snelle, reclamevrije open-source torrent-client (GPLv2+)", "sudo apt update && sudo apt install -y qbittorrent", "qbittorrent", ""},
        {"FileZilla",       "Internet",     "Betrouwbare FTP / SFTP-client voor servers en websites (GPLv2+)", "sudo apt update && sudo apt install -y filezilla", "filezilla", ""},
        {"ONLYOFFICE",      "Kantoor",      "Modern Microsoft Office-alternatief voor .docx, .xlsx, .pptx (AGPLv3)", "flatpak install -y --user flathub org.onlyoffice.desktopeditors", "onlyoffice-desktopeditors", "org.onlyoffice.desktopeditors"},
        {"LibreOffice",     "Kantoor",      "Tekstverwerker, spreadsheets en presentaties (MPL 2.0)", "sudo apt update && sudo apt install -y libreoffice", "libreoffice", ""},
        {"Krita",           "Creatief",     "Professioneel digitaal tekenen en schilderen (GPLv3)", "sudo apt update && sudo apt install -y krita", "krita", ""},
        {"Inkscape",        "Creatief",     "Vectorillustraties, SVG en logo-ontwerp (GPLv2+)", "sudo apt update && sudo apt install -y inkscape", "inkscape", ""},
        {"Kdenlive",        "Creatief",     "Krachtige open-source video-editor met meerdere sporen (GPLv3)", "sudo apt update && sudo apt install -y kdenlive", "kdenlive", ""},
        {"Blender",         "Creatief",     "Professioneel 3D-modelleren, animatie en rendering (GPLv2+)", "sudo apt update && sudo apt install -y blender", "blender", ""},
        {"GIMP",            "Creatief",     "Krachtige fotobewerker (GPLv3)", "sudo apt update && sudo apt install -y gimp", "gimp", ""},
        {"OBS Studio",      "Media",        "Scherm opnemen en livestreamen — wereldstandaard (GPLv2+)", "sudo apt update && sudo apt install -y obs-studio", "obs", ""},
        {"VLC Mediaspeler", "Media",        "Video's en muziek afspelen in elk formaat (GPLv2+)", "sudo apt update && sudo apt install -y vlc", "vlc", ""},
        {"VSCodium",        "Ontwikkeling", "100% open-source VS Code zonder telemetrie (MIT)", "flatpak install -y --user flathub com.vscodium.codium", "codium", "com.vscodium.codium"},
        {"Zed",             "Ontwikkeling", "Razendsnelle moderne code-editor geschreven in Rust (GPLv3)", "flatpak install -y --user flathub dev.zed.Zed", "zed", "dev.zed.Zed"},
        {"DBeaver",         "Ontwikkeling", "Universele database-tool voor SQL, PostgreSQL, MySQL & SQLite (Apache 2.0)", "flatpak install -y --user flathub io.dbeaver.DBeaverCommunity", "dbeaver", "io.dbeaver.DBeaverCommunity"},
        {"Discord",         "Gaming",       "Spraak-, video- en tekstchat (via Flathub)", "flatpak install -y --user flathub com.discordapp.Discord", "discord", "com.discordapp.Discord"},
        {"Steam",           "Gaming",       "PC-games en Proton voor Windows-games (via Flathub)", "flatpak install -y --user flathub com.valvesoftware.Steam", "steam", "com.valvesoftware.Steam"},
    };

    const QString q = m_search->text().trimmed().toLower();
    int idx = 0;
    for (const auto &e : catalog) {
        if (m_category != "Alles" && m_category != e.cat) continue;
        if (!q.isEmpty() && !QString(e.name).toLower().contains(q) && !QString(e.desc).toLower().contains(q)) continue;

        auto *card = new QWidget(m_cardsHost);
        card->setObjectName("storeCard");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(6);
        cl->addWidget(new QLabel(QString("<b>%1</b>  <span style='color:#71717a;font-size:11px;'>• %2</span>").arg(e.name, e.cat), card));
        auto *d = new QLabel(e.desc, card);
        d->setWordWrap(true);
        d->setStyleSheet("color: #71717a; font-size: 11px;");
        cl->addWidget(d, 1);

        const bool hasBin = !QStandardPaths::findExecutable(e.bin).isEmpty();
        bool hasFlatpak = false;
        if (!hasBin && e.flatpakId[0] != '\0') {
            QProcess fpCheck;
            fpCheck.start("flatpak", {"info", e.flatpakId});
            if (fpCheck.waitForFinished(800) && fpCheck.exitCode() == 0)
                hasFlatpak = true;
        }
        const bool installed = hasBin || hasFlatpak;
        auto *btn = new QPushButton(installed ? "Openen \u2713" : "Installeren", card);
        btn->setObjectName("instBtn");
        const QString cmd = e.cmd;
        const QString name = e.name;
        const QString binName = e.bin;
        const QString fpId = e.flatpakId;
        connect(btn, &QPushButton::clicked, this, [this, installed, hasFlatpak, cmd, name, binName, fpId] {
            if (installed) {
                if (hasFlatpak) QProcess::startDetached("flatpak", {"run", fpId});
                else QProcess::startDetached(binName, {});
            } else {
                emit installStarted(name);
                QProcess::startDetached("x-terminal-emulator", {"-e", cmd + "; read -p 'Klaar. Druk op Enter...'"});
            }
        });
        cl->addWidget(btn, 0, Qt::AlignRight);
        grid->addWidget(card, idx / 2, idx % 2);
        ++idx;
    }
    grid->setRowStretch((idx + 1) / 2, 1);
}

// ============================================================================
// 5. LockScreen (Windows 11 Vergrendel- & Aanmeldscherm, Win+L)
// ============================================================================
LockScreen::LockScreen(QWidget *parent)
    : QWidget(parent)
{
    // A top-level window (even when it has a parent) so it can cover external
    // X11 apps too, not just the shell's own child widgets. The bypass hint
    // makes it override-redirect on X11, so Openbox cannot restack it.
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint
                   | Qt::X11BypassWindowManagerHint);
    setFocusPolicy(Qt::StrongFocus);
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);

    // Stage 0: Huge Windows 11 Clock + Date
    m_clockLayer = new QWidget(this);
    auto *cl = new QVBoxLayout(m_clockLayer);
    cl->setContentsMargins(40, 90, 40, 40);
    cl->setSpacing(6);

    m_bigTime = new QLabel(m_clockLayer);
    m_bigTime->setAlignment(Qt::AlignCenter);
    m_bigTime->setStyleSheet("color: white; font-size: 76px; font-weight: bold; background: transparent;");

    m_bigDate = new QLabel(m_clockLayer);
    m_bigDate->setAlignment(Qt::AlignCenter);
    m_bigDate->setStyleSheet("color: rgba(255,255,255,230); font-size: 22px; background: transparent;");

    auto *hint = new QLabel("Klik of druk op een toets om aan te melden", m_clockLayer);
    hint->setAlignment(Qt::AlignCenter);
    hint->setStyleSheet("color: rgba(255,255,255,180); font-size: 13px; background: transparent;");

    cl->addWidget(m_bigTime);
    cl->addWidget(m_bigDate);
    cl->addStretch();

    // Windows 11 24H2/25H2 Lock Screen Widgets Row (Weer, Agenda, Media, Batterij, Meldingen)
    auto *widRow = new QHBoxLayout();
    widRow->setSpacing(12);
    widRow->addStretch();
    auto makeLockCard = [&](const QString &title, QLabel **bodyOut = nullptr) -> QWidget * {
        auto *card = new QWidget(m_clockLayer);
        card->setFixedSize(166, 86);
        card->setStyleSheet(
            "QWidget { background: rgba(24,24,30,175); border: 1px solid rgba(255,255,255,48); border-radius: 12px; }"
            "QLabel { color: white; border: none; background: transparent; }"
            "QPushButton { color: white; background: rgba(255,255,255,24); border: none; border-radius: 6px; padding: 3px 8px; }");
        auto *vl = new QVBoxLayout(card);
        vl->setContentsMargins(12, 8, 12, 8);
        vl->setSpacing(3);
        auto *tl = new QLabel("<b>" + title + "</b>", card);
        tl->setStyleSheet("font-size: 11px; color: rgba(255,255,255,210);");
        vl->addWidget(tl);
        if (bodyOut) {
            *bodyOut = new QLabel("", card);
            (*bodyOut)->setWordWrap(true);
            (*bodyOut)->setStyleSheet("font-size: 11px; color: white;");
            vl->addWidget(*bodyOut, 1);
        }
        m_widgetCards << card;
        return card;
    };

    widRow->addWidget(makeLockCard("Weer", &m_lockWeatherLbl));
    widRow->addWidget(makeLockCard("Agenda", &m_lockAgendaLbl));

    // Media control card (Prev / Play-Pause / Next)
    QWidget *medCard = makeLockCard("Media");
    if (auto *mvl = qobject_cast<QVBoxLayout *>(medCard->layout())) {
        auto *mr = new QHBoxLayout;
        mr->setSpacing(6);
        auto *bp = new QPushButton("\u23EE", medCard);
        auto *bt = new QPushButton("\u23EF", medCard);
        auto *bn = new QPushButton("\u23ED", medCard);
        connect(bp, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"previous"}); });
        connect(bt, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"play-pause"}); });
        connect(bn, &QPushButton::clicked, this, [] { QProcess::startDetached("playerctl", {"next"}); });
        mr->addWidget(bp); mr->addWidget(bt); mr->addWidget(bn);
        mvl->addLayout(mr);
    }
    widRow->addWidget(medCard);
    widRow->addWidget(makeLockCard("Batterij", &m_lockBatLbl));
    widRow->addWidget(makeLockCard("Meldingen", &m_lockNotifLbl));
    widRow->addStretch();
    cl->addLayout(widRow);
    cl->addSpacing(12);
    cl->addWidget(hint);
    refreshLockWidgets();

    // Stage 1: Windows 11 Sign-In Screen
    m_loginLayer = new QWidget(this);
    auto *ll = new QVBoxLayout(m_loginLayer);
    ll->setContentsMargins(40, 40, 40, 28);
    ll->setSpacing(12);
    ll->addStretch();

    // Same account name and avatar as the Start menu (GECOS full name, ~/.face).
    const QString displayName = StartMenu::currentUserDisplayName();
    auto *avatar = new QLabel(m_loginLayer);
    avatar->setFixedSize(112, 112);
    avatar->setAlignment(Qt::AlignCenter);
    const QPixmap face = StartMenu::userFace(112);
    if (!face.isNull()) {
        avatar->setPixmap(face);
        avatar->setStyleSheet("background: transparent;");
    } else {
        avatar->setText(StartMenu::userInitial(displayName));
        avatar->setStyleSheet("background: rgba(255,255,255,40); color: white; border: 2px solid rgba(255,255,255,90); border-radius: 56px; font-size: 46px; font-weight: bold;");
    }

    auto *userLbl = new QLabel(displayName, m_loginLayer);
    userLbl->setAlignment(Qt::AlignCenter);
    userLbl->setStyleSheet("color: white; font-size: 24px; font-weight: bold; background: transparent;");

    auto *pwRow = new QHBoxLayout();
    pwRow->addStretch();
    m_passEdit = new QLineEdit(m_loginLayer);
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setPlaceholderText("Pincode of wachtwoord (Enter om te openen)");
    m_passEdit->setFixedSize(260, 38);
    m_passEdit->setStyleSheet(
        "QLineEdit { background: rgba(24,24,28,210); color: white; border: 1px solid rgba(255,255,255,90); "
        "border-bottom: 2px solid #60cdff; border-radius: 6px; padding: 6px 12px; font-size: 13px; }");
    auto *goBtn = new QPushButton("\u2192", m_loginLayer);
    goBtn->setFixedSize(38, 38);
    goBtn->setStyleSheet(
        "QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; font-size: 16px; font-weight: bold; }"
        "QPushButton:hover { background: #1975c5; }");
    pwRow->addWidget(m_passEdit);
    pwRow->addSpacing(6);
    pwRow->addWidget(goBtn);
    pwRow->addStretch();

    m_errLbl = new QLabel("", m_loginLayer);
    m_errLbl->setAlignment(Qt::AlignCenter);
    m_errLbl->setStyleSheet("color: #fca5a5; font-size: 12px; background: transparent;");

    auto *bottomRow = new QHBoxLayout();
    bottomRow->addStretch();
    auto *backBtn = new QPushButton("Terug", m_loginLayer);
    auto *rebootBtn = new QPushButton("Opnieuw opstarten", m_loginLayer);
    auto *offBtn = new QPushButton("Afsluiten", m_loginLayer);
    for (auto *b : {backBtn, rebootBtn, offBtn}) {
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet("QPushButton { background: rgba(255,255,255,26); color: white; border: 1px solid rgba(255,255,255,50); border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
                         "QPushButton:hover { background: rgba(255,255,255,44); }");
        bottomRow->addWidget(b);
    }

    ll->addWidget(avatar, 0, Qt::AlignHCenter);
    ll->addWidget(userLbl);
    ll->addSpacing(4);
    ll->addLayout(pwRow);
    ll->addWidget(m_errLbl);
    ll->addStretch();
    ll->addLayout(bottomRow);

    root->addWidget(m_clockLayer);
    root->addWidget(m_loginLayer);
    m_loginLayer->hide();

    connect(m_passEdit, &QLineEdit::returnPressed, this, &LockScreen::tryUnlock);
    connect(goBtn, &QPushButton::clicked, this, &LockScreen::tryUnlock);
    connect(backBtn, &QPushButton::clicked, this, &LockScreen::resetToClock);
    connect(rebootBtn, &QPushButton::clicked, this, [] { QProcess::startDetached("systemctl", {"reboot"}); });
    connect(offBtn, &QPushButton::clicked, this, [] { QProcess::startDetached("systemctl", {"poweroff"}); });

    auto *t = new QTimer(this);
    auto updClock = [this] {
        const QDateTime now = QDateTime::currentDateTime();
        m_bigTime->setText(now.toString("HH:mm"));
        m_bigDate->setText(QLocale().toString(now, "dddd d MMMM"));
    };
    connect(t, &QTimer::timeout, this, updClock);
    t->start(1000);
    updClock();
}

QString LockScreen::lockStatePath()
{
    QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty())
        dir = QDir::tempPath();
    return dir + "/arento-locked";
}

bool LockScreen::lockStatePending()
{
    return QFileInfo::exists(lockStatePath());
}

void LockScreen::engage(const QRect &geometry)
{
    // Persist the locked state first: if the shell crashes or is killed while
    // locked, the session watchdog restarts it and Desktop re-locks at startup.
    QFile marker(lockStatePath());
    if (marker.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        marker.write(QByteArray::number(QDateTime::currentSecsSinceEpoch()));
        marker.close();
    }

    m_engaged = true;
    setGeometry(geometry);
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

void LockScreen::keepOnTop()
{
    if (!m_engaged)
        return;
    if (!isVisible())
        show();
    raise();
    activateWindow();
    // Retry the grabs every tick: they fail while another client (a menu, a
    // drag) still holds a grab, and Openbox/global hotkeys must not see keys.
    if (QWindow *w = windowHandle()) {
        w->setKeyboardGrabEnabled(true);
        w->setMouseGrabEnabled(true);
    }
    if (m_inLogin && !m_passEdit->hasFocus())
        m_passEdit->setFocus();
}

void LockScreen::setWallpaper(const QPixmap &wp, const QString &bgHex)
{
    m_wallpaper = wp;
    m_bgHex = bgHex;
    update();
}

void LockScreen::resetToClock()
{
    m_inLogin = false;
    m_errLbl->clear();
    m_passEdit->clear();
    m_loginLayer->hide();
    m_clockLayer->show();
    refreshLockWidgets();
    update();
    setFocus();
}

void LockScreen::setNotificationPreview(const QString &summary)
{
    if (m_lockNotifLbl)
        m_lockNotifLbl->setText(summary.isEmpty() ? "Geen nieuwe meldingen" : summary.left(48));
}

void LockScreen::refreshLockWidgets()
{
    if (m_lockWeatherLbl)
        m_lockWeatherLbl->setText("6°C • Bewolkt\nBelgië");
    if (m_lockAgendaLbl) {
        const QString todayKey = QDate::currentDate().toString("yyyyMMdd");
        const QStringList evs = QSettings("Arento", "ArentoOS").value("calendar/events_" + todayKey).toStringList();
        m_lockAgendaLbl->setText(evs.isEmpty() ? "Geen afspraken\nvandaag" : evs.first().left(44));
    }
    if (m_lockBatLbl) {
        QString bat = "Netstroom • 100%";
        QDir ps("/sys/class/power_supply");
        for (const QString &e : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (!e.startsWith("BAT")) continue;
            QFile cf(ps.filePath(e + "/capacity"));
            if (cf.open(QIODevice::ReadOnly)) {
                bat = QString("%1% batterij").arg(QString::fromUtf8(cf.readAll()).trimmed());
                break;
            }
        }
        m_lockBatLbl->setText(bat);
    }
    if (m_lockNotifLbl && m_lockNotifLbl->text().isEmpty())
        m_lockNotifLbl->setText("Geen nieuwe meldingen");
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
    m_inLogin = true;
    m_clockLayer->hide();
    m_loginLayer->show();
    m_passEdit->clear();
    update();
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
    if (m_checking)
        return;

    // PIN is stored as a salted hash (security/pinHash); a legacy plain-text PIN is verified once and migrated
    const QString entered = m_passEdit->text();
    QSettings pinCfg("Arento", "ArentoOS");
    const QString legacyPin = pinCfg.value("security/pin").toString();
    bool pinWasConfigured = false;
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
        pinWasConfigured = true;
    }

    // No PIN: check the account password. unix_chkpwd is the setuid helper
    // from Linux-PAM that verifies the calling user's own password, so the
    // shell never needs to read /etc/shadow.
    if (entered.isEmpty()) {
        rejectAttempt(pinWasConfigured ? "Voer je pincode of wachtwoord in." : "Voer je wachtwoord in.");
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
    m_errLbl->setText("Bezig met controleren...");

    auto *proc = new QProcess(this);
    connect(proc, &QProcess::finished, this, [this, proc, pinWasConfigured](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        m_checking = false;
        m_passEdit->setEnabled(true);
        if (st == QProcess::NormalExit && code == 0)
            finishUnlock();
        else
            rejectAttempt(pinWasConfigured ? "Onjuiste pincode of wachtwoord. Probeer het opnieuw."
                                           : "Onjuist wachtwoord. Probeer het opnieuw.");
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart)
            return;
        proc->deleteLater();
        m_checking = false;
        m_passEdit->setEnabled(true);
        rejectAttempt("Wachtwoordcontrole kon niet starten.");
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
    m_passEdit->clear();
    ++m_failedAttempts;
    m_errLbl->setText(message);
    // Slow down guessing: after 3 failures wait 2 s, 4 s, ... up to 30 s.
    if (m_failedAttempts >= 3) {
        const int waitMs = qMin(30000, 2000 * (m_failedAttempts - 2));
        m_passEdit->setEnabled(false);
        m_errLbl->setText(message + QString(" Wacht %1 seconden.").arg(waitMs / 1000));
        QTimer::singleShot(waitMs, this, [this] {
            m_passEdit->setEnabled(true);
            m_passEdit->setFocus();
        });
    } else {
        m_passEdit->setFocus();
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
    hide();
    emit unlocked();
}

void LockScreen::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    if (!m_wallpaper.isNull()) {
        const QPixmap scaled = m_wallpaper.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((width() - scaled.width()) / 2, (height() - scaled.height()) / 2, scaled);
    } else {
        const QColor base(m_bgHex);
        QRadialGradient bg(width() * 0.5, height() * 0.45, qMax(width(), height()) * 0.85);
        bg.setColorAt(0.0, base.lighter(130));
        bg.setColorAt(1.0, base.darker(260));
        p.fillRect(rect(), bg);
    }
    p.fillRect(rect(), m_inLogin ? QColor(12, 16, 26, 155) : QColor(12, 16, 26, 75));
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

void LockScreen::keyPressEvent(QKeyEvent *e)
{
    if (!m_inLogin) {
        showSignIn();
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

    auto scanWifi = [wifiList, netStatus]() {
        wifiList->clear();
        QProcess st;
        st.start("nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "dev"});
        bool wiredConnected = false;
        QString activeName;
        if (st.waitForFinished(2000)) {
            const QStringList lines = QString::fromUtf8(st.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : lines) {
                const QStringList parts = ln.split(':');
                if (parts.size() >= 3 && parts[1] == "connected") {
                    wiredConnected = true;
                    activeName = parts[2] + " (" + parts[0] + ")";
                }
            }
        }
        netStatus->setText(wiredConnected
            ? QString("✓ Verbonden met: %1").arg(activeName)
            : "Geen actieve verbinding gevonden — kies een Wi-Fi-netwerk of klik Volgende.");

        QProcess wp;
        wp.start("nmcli", {"-t", "-f", "SSID,SIGNAL,SECURITY", "dev", "wifi", "list"});
        if (wp.waitForFinished(3000)) {
            const QStringList lines = QString::fromUtf8(wp.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
            for (const QString &ln : lines) {
                const QStringList parts = ln.split(':');
                if (parts.size() >= 2 && !parts[0].trimmed().isEmpty()) {
                    const QString sec = parts.size() >= 3 && !parts[2].isEmpty() ? parts[2] : "Open";
                    auto *it = new QListWidgetItem(QString("📶  %1   (%2%  •  %3)").arg(parts[0], parts[1], sec));
                    it->setData(Qt::UserRole, parts[0]);
                    wifiList->addItem(it);
                }
            }
        }
        if (wifiList->count() == 0) {
            wifiList->addItem(wiredConnected
                ? "Bekabelde Ethernet-verbinding actief (geen Wi-Fi-adapter vereist)"
                : "Geen Wi-Fi-netwerken in bereik — je kunt deze stap veilig overslaan.");
        }
    };
    connect(wifiScanBtn, &QPushButton::clicked, this, scanWifi);
    connect(wifiConnBtn, &QPushButton::clicked, this, [wifiList, wifiPass, netStatus] {
        auto *cur = wifiList->currentItem();
        if (!cur) return;
        const QString ssid = cur->data(Qt::UserRole).toString();
        if (ssid.isEmpty()) return;
        netStatus->setText("Verbinden met " + ssid + "...");
        QStringList args = {"dev", "wifi", "connect", ssid};
        if (!wifiPass->text().isEmpty()) args << "password" << wifiPass->text();
        QProcess::startDetached("nmcli", args);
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
            QSettings("Arento", "ArentoOS").setValue("theme/accent", hex);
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
            st.setValue("power/battery80", cbBat80->isChecked());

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
