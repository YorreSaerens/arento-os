#include "apps.h"
#include "icons.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QSlider>
#include <QSpinBox>
#include <QTimer>
#include <QFileDialog>
#include <QColorDialog>
#include <QPainter>
#include <QMouseEvent>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSettings>
#include <QProcess>
#include <QDateTime>
#include <QTimeZone>
#include <QTransform>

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
    auto *btnWp = makeBtn("Als achtergrond instellen", "Instellen als bureaubladachtergrond");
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
    connect(btnWp, &QPushButton::clicked, this, [this] {
        if (!m_currentPath.isEmpty()) {
            QSettings cfg("Arento", "ArentoOS");
            cfg.setValue("desktop/wallpaper", m_currentPath);
            emit wallpaperSelected(m_currentPath);
        }
    });

    bl->addWidget(btnOpen);
    bl->addSpacing(6);
    bl->addWidget(btnPrev);
    bl->addWidget(btnNext);
    bl->addSpacing(8);
    bl->addWidget(btnZoomOut);
    bl->addWidget(btnZoom100);
    bl->addWidget(btnZoomIn);
    bl->addWidget(btnRot);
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

    setDarkTheme(false);
    if (!initialPath.isEmpty())
        openImage(initialPath);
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

void PhotoViewer::renderImage()
{
    if (m_origPixmap.isNull())
        return;
    QPixmap pm = m_origPixmap;
    if (m_rotation != 0)
        pm = pm.transformed(QTransform().rotate(m_rotation), Qt::SmoothTransformation);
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
    enum Tool { Brush, Eraser, Line, Rect, Ellipse };

    explicit PaintCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(780, 480);
        m_img = QImage(960, 560, QImage::Format_RGB32);
        m_img.fill(Qt::white);
    }

    void setTool(Tool t) { m_tool = t; }
    void setColor(const QColor &c) { m_color = c; }
    void setBrushSize(int s) { m_brushSize = s; }
    QColor color() const { return m_color; }

    void pushUndo()
    {
        m_undo << m_img;
        if (m_undo.size() > 20)
            m_undo.removeFirst();
    }

    void undo()
    {
        if (!m_undo.isEmpty()) {
            m_img = m_undo.takeLast();
            update();
        }
    }

    void clearCanvas(const QColor &fill = Qt::white)
    {
        pushUndo();
        m_img.fill(fill);
        update();
    }

    bool loadImage(const QString &path)
    {
        QImage loaded(path);
        if (loaded.isNull()) return false;
        pushUndo();
        m_img = loaded.convertToFormat(QImage::Format_RGB32);
        setMinimumSize(m_img.size());
        update();
        return true;
    }

    bool saveImage(const QString &path) const
    {
        return m_img.save(path);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.drawImage(0, 0, m_img);
        if (m_drawing && (m_tool == Line || m_tool == Rect || m_tool == Ellipse)) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(m_color, m_brushSize, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawShape(p, m_startPt, m_curPt);
        }
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton) return;
        pushUndo();
        m_drawing = true;
        m_startPt = e->pos();
        m_lastPt = e->pos();
        m_curPt = e->pos();
        if (m_tool == Brush || m_tool == Eraser) {
            QPainter p(&m_img);
            p.setRenderHint(QPainter::Antialiasing);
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
            QPainter p(&m_img);
            p.setRenderHint(QPainter::Antialiasing);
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
            QPainter p(&m_img);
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

    QImage m_img;
    QList<QImage> m_undo;
    Tool m_tool = Brush;
    QColor m_color = QColor("#1a1a1a");
    int m_brushSize = 4;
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
    auto *btnUndo = makeBtn("\u21B6 Ongedaan");
    auto *btnClear = makeBtn("Wissen");
    auto *btnBrush = makeBtn("Penseel");
    auto *btnEraser = makeBtn("Gum");
    auto *btnLine = makeBtn("Lijn");
    auto *btnRect = makeBtn("Rechthoek");
    auto *btnCircle = makeBtn("Cirkel");
    auto *btnFill = makeBtn("Vullen");

    connect(btnOpen, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Afbeelding openen", QDir::homePath(), "Afbeeldingen (*.png *.jpg *.bmp)");
        if (!p.isEmpty()) m_canvas->loadImage(p);
    });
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
    connect(btnFill, &QPushButton::clicked, this, [this] { m_canvas->clearCanvas(m_canvas->color()); });

    auto *sizeSlider = new QSlider(Qt::Horizontal, ribbon);
    sizeSlider->setRange(1, 32);
    sizeSlider->setValue(4);
    sizeSlider->setFixedWidth(72);
    connect(sizeSlider, &QSlider::valueChanged, m_canvas, &PaintCanvas::setBrushSize);

    rl->addWidget(btnOpen);
    rl->addWidget(btnSave);
    rl->addWidget(btnUndo);
    rl->addWidget(btnClear);
    rl->addSpacing(6);
    rl->addWidget(btnBrush);
    rl->addWidget(btnEraser);
    rl->addWidget(btnLine);
    rl->addWidget(btnRect);
    rl->addWidget(btnCircle);
    rl->addWidget(btnFill);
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
    setDarkTheme(false);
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
                .arg(local.toString("HH:mm:ss"), local.toString("ddd d MMM")));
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
            .arg(local.toString("HH:mm:ss"), local.toString("ddd d MMM")), card);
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
    for (const char *cat : {"Alles", "Media", "Creatief", "Kantoor", "Ontwikkeling", "Gaming"}) {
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

    struct Entry { const char *name; const char *cat; const char *desc; const char *cmd; const char *bin; };
    const Entry catalog[] = {
        {"VLC Mediaspeler", "Media",        "Video's en muziek afspelen in elk formaat",              "sudo apt update && sudo apt install -y vlc", "vlc"},
        {"OBS Studio",      "Media",        "Scherm opnemen en livestreamen",                         "sudo apt update && sudo apt install -y obs-studio", "obs"},
        {"Audacity",        "Media",        "Audio opnemen en bewerken",                              "sudo apt update && sudo apt install -y audacity", "audacity"},
        {"GIMP",            "Creatief",     "Krachtige afbeeldingsbewerker (Photoshop-alternatief)",  "sudo apt update && sudo apt install -y gimp", "gimp"},
        {"Blender",         "Creatief",     "Professioneel 3D-modelleren en animatie",                "sudo apt update && sudo apt install -y blender", "blender"},
        {"Inkscape",        "Creatief",     "Vectorillustraties en logo-ontwerp",                     "sudo apt update && sudo apt install -y inkscape", "inkscape"},
        {"Kdenlive",        "Creatief",     "Video-editor met meerdere sporen",                       "sudo apt update && sudo apt install -y kdenlive", "kdenlive"},
        {"LibreOffice",     "Kantoor",      "Tekstverwerker, spreadsheets en presentaties",           "sudo apt update && sudo apt install -y libreoffice", "libreoffice"},
        {"VS Code",         "Ontwikkeling", "Code-editor (via Flatpak / Flathub)",                    "flatpak install -y flathub com.visualstudio.code", "code"},
        {"Discord",         "Gaming",       "Spraak-, video- en tekstchat (via Flatpak)",             "flatpak install -y flathub com.discordapp.Discord", "discord"},
        {"Steam",           "Gaming",       "PC-games en Proton voor Windows-games (via Flatpak)",    "flatpak install -y flathub com.valvesoftware.Steam", "steam"},
        {"Spotify",         "Media",        "Muziek streamen (via Flatpak / Flathub)",                "flatpak install -y flathub com.spotify.Client", "spotify"},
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

        const bool installed = !QStandardPaths::findExecutable(e.bin).isEmpty();
        auto *btn = new QPushButton(installed ? "Geïnstalleerd \u2713" : "Installeren", card);
        btn->setObjectName("instBtn");
        btn->setEnabled(!installed);
        const QString cmd = e.cmd;
        const QString name = e.name;
        connect(btn, &QPushButton::clicked, this, [this, cmd, name] {
            emit installStarted(name);
            QProcess::startDetached("x-terminal-emulator", {"-e", cmd + "; read -p 'Klaar. Druk op Enter...'"});
        });
        cl->addWidget(btn, 0, Qt::AlignRight);
        grid->addWidget(card, idx / 2, idx % 2);
        ++idx;
    }
    grid->setRowStretch((idx + 1) / 2, 1);
}
