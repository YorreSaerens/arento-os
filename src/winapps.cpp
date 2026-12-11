#include "winapps.h"
#include "icons.h"
#include "printhelper.h"
#include <QShortcut>
#include <QKeySequence>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QTabWidget>
#include <QTabBar>
#include <QPlainTextEdit>
#include <QTextBrowser>
#include <QSplitter>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QStackedWidget>
#include <QScrollArea>
#include <QListWidget>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QProgressBar>
#include <QFileDialog>
#include <QMessageBox>
#include <QInputDialog>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QEvent>
#include <QPointer>
#include <QDateTime>
#include <QTimer>
#include <QProcess>
#include <QSettings>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QToolButton>
#include <QFontDialog>
#include <QFontDatabase>
#include <QTextDocument>
#include <QTextCursor>
#include <QTextBlock>
#include <QEnterEvent>
#include <QShowEvent>
#include "fluentfont.h"
#include "winwindow.h"
#include "appprocess.h"
#include <cmath>

// ============================================================================
// 1. SnipOverlay (Fullscreen Win+Shift+S Region Capture)
// ============================================================================
SnipOverlay::SnipOverlay(const QPixmap &screenCapture, QWidget *parent)
    : QWidget(parent)
    , m_full(screenCapture)
{
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
}

void SnipOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawPixmap(rect(), m_full);
    p.fillRect(rect(), QColor(0, 0, 0, 125));

    if (m_sel.width() > 4 && m_sel.height() > 4) {
        const QRect r = m_sel.normalized();
        p.drawPixmap(r, m_full, r);
        p.setPen(QPen(QColor("#60cdff"), 2));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);

        // Dimension pill
        const QString dim = QString("%1 \u00D7 %2").arg(r.width()).arg(r.height());
        const QRect pill(r.left(), qMax(8, r.top() - 28), 96, 22);
        p.setBrush(QColor(20, 20, 24, 220));
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(pill, 5, 5);
        p.setPen(Qt::white);
        p.drawText(pill, Qt::AlignCenter, dim);
    } else {
        // Top instruction pill
        const QRect topPill((width() - 420) / 2, 18, 420, 38);
        p.setBrush(QColor(28, 28, 32, 232));
        p.setPen(QPen(QColor(255, 255, 255, 45), 1));
        p.drawRoundedRect(topPill, 10, 10);
        p.setPen(Qt::white);
        p.drawText(topPill, Qt::AlignCenter, "Sleep een gebied om te knippen  •  Enter = Volledig scherm  •  Esc = Annuleren");
    }
}

void SnipOverlay::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_origin = e->pos();
        m_sel = QRect(m_origin, QSize());
        update();
    } else if (e->button() == Qt::RightButton) {
        emit cancelled();
    }
}

void SnipOverlay::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging) {
        m_sel = QRect(m_origin, e->pos()).normalized();
        update();
    }
}

void SnipOverlay::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        const QRect r = m_sel.normalized();
        if (r.width() > 8 && r.height() > 8)
            emit regionCaptured(m_full.copy(r));
        else
            emit regionCaptured(m_full);
    }
}

void SnipOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) emit cancelled();
    else if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) emit regionCaptured(m_full);
}

// ============================================================================
// 2. SnippingToolApp (Knipprogramma v2: Annoteren + Schermopname + OCR)
// ============================================================================
class SnippingToolApp::AnnotateCanvas : public QWidget
{
public:
    explicit AnnotateCanvas(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(480, 300);
        setCursor(Qt::CrossCursor);
    }
    void setImage(const QPixmap &pm)
    {
        m_img = pm.toImage().convertToFormat(QImage::Format_ARGB32);
        update();
    }
    QImage image() const { return m_img; }
    void setPenStyle(const QColor &c, int width) { m_color = c; m_penW = width; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), QColor(32, 32, 36));
        if (m_img.isNull()) {
            p.setPen(QColor("#a1a1aa"));
            p.drawText(rect(), Qt::AlignCenter, "Klik op '+ Nieuw' of druk op Win + Shift + S om een knipsel te maken.");
            return;
        }
        m_drawRect = targetRect();
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(m_drawRect, m_img);
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() == Qt::LeftButton && !m_img.isNull() && m_drawRect.contains(e->pos())) {
            m_drawing = true;
            m_lastImgPt = toImagePt(e->pos());
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        if (m_drawing && !m_img.isNull()) {
            const QPoint cur = toImagePt(e->pos());
            QPainter ip(&m_img);
            ip.setRenderHint(QPainter::Antialiasing);
            ip.setPen(QPen(m_color, m_penW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            ip.drawLine(m_lastImgPt, cur);
            m_lastImgPt = cur;
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent *) override { m_drawing = false; }

private:
    QRect targetRect() const
    {
        const QSize s = m_img.size().scaled(width() - 24, height() - 24, Qt::KeepAspectRatio);
        return QRect((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height());
    }
    QPoint toImagePt(const QPoint &wPt) const
    {
        if (m_drawRect.width() <= 0 || m_drawRect.height() <= 0) return QPoint();
        const int ix = (wPt.x() - m_drawRect.left()) * m_img.width() / m_drawRect.width();
        const int iy = (wPt.y() - m_drawRect.top()) * m_img.height() / m_drawRect.height();
        return QPoint(ix, iy);
    }
    QImage m_img;
    QRect m_drawRect;
    bool m_drawing = false;
    QPoint m_lastImgPt;
    QColor m_color = QColor("#ef4444");
    int m_penW = 4;
};

SnippingToolApp::SnippingToolApp(const QPixmap &initialSnip, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Knipprogramma");
    resize(860, 580);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *bar = new QWidget(this);
    bar->setObjectName("snipBar");
    bar->setFixedHeight(48);
    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(12, 6, 12, 6);
    hl->setSpacing(6);

    auto *newBtn = new QPushButton("+ Nieuw (Win+Shift+S)", bar);
    newBtn->setObjectName("primaryBtn");
    newBtn->setFocusPolicy(Qt::NoFocus);
    connect(newBtn, &QPushButton::clicked, this, &SnippingToolApp::newSnipRequested);

    auto *penRed = new QPushButton("Pen (Rood)", bar);
    auto *penBlue = new QPushButton("Pen (Blauw)", bar);
    auto *hlYellow = new QPushButton("Markeerstift", bar);
    auto *ocrBtn = new QPushButton("Tekst (OCR)", bar);
    m_recBtn = new QPushButton("\u23FA Opnemen", bar);
    auto *copyBtn = new QPushButton("Kopiëren", bar);
    auto *saveBtn = new QPushButton("Opslaan", bar);
    for (auto *b : {penRed, penBlue, hlYellow, ocrBtn, m_recBtn, copyBtn, saveBtn})
        b->setFocusPolicy(Qt::NoFocus);

    hl->addWidget(newBtn);
    hl->addSpacing(6);
    hl->addWidget(penRed);
    hl->addWidget(penBlue);
    hl->addWidget(hlYellow);
    hl->addStretch();
    hl->addWidget(ocrBtn);
    hl->addWidget(m_recBtn);
    hl->addWidget(copyBtn);
    hl->addWidget(saveBtn);

    m_canvas = new AnnotateCanvas(this);
    m_status = new QLabel("Klaar — teken direct op het knipsel om te annoteren.", this);
    m_status->setStyleSheet("padding: 6px 14px; font-size: 11px;");

    vl->addWidget(bar);
    vl->addWidget(m_canvas, 1);
    vl->addWidget(m_status);

    connect(penRed, &QPushButton::clicked, this, [this] { m_canvas->setPenStyle(QColor("#ef4444"), 4); m_status->setText("Rode pen actief"); });
    connect(penBlue, &QPushButton::clicked, this, [this] { m_canvas->setPenStyle(QColor("#0067c0"), 4); m_status->setText("Blauwe pen actief"); });
    connect(hlYellow, &QPushButton::clicked, this, [this] { m_canvas->setPenStyle(QColor(250, 204, 21, 110), 18); m_status->setText("Gele markeerstift actief"); });

    connect(copyBtn, &QPushButton::clicked, this, [this] {
        if (!m_canvas->image().isNull()) {
            QApplication::clipboard()->setImage(m_canvas->image());
            m_status->setText("Knipsel gekopieerd naar klembord.");
        }
    });
    connect(saveBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas->image().isNull()) return;
        const QString defDir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        QDir().mkpath(defDir);
        const QString defFile = QDir(defDir).filePath("Knipsel_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".png");
        const QString path = QFileDialog::getSaveFileName(this, "Knipsel opslaan", defFile, "PNG-afbeelding (*.png)");
        if (!path.isEmpty() && m_canvas->image().save(path))
            m_status->setText("Opgeslagen: " + path);
    });
    connect(ocrBtn, &QPushButton::clicked, this, [this] {
        if (m_canvas->image().isNull()) return;
        if (QStandardPaths::findExecutable("tesseract").isEmpty()) {
            m_status->setText("Installeer 'tesseract-ocr' voor automatische tekstherkenning.");
            return;
        }
        const QString tmp = QDir::tempPath() + "/arento_ocr.png";
        m_canvas->image().save(tmp);
        QProcess p;
        p.start("tesseract", {tmp, "stdout"});
        if (p.waitForFinished(8000)) {
            const QString txt = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            QApplication::clipboard()->setText(txt);
            m_status->setText(txt.isEmpty() ? "Geen tekst herkend." : "Tekst herkend en gekopieerd naar klembord!");
        }
        QFile::remove(tmp);
    });
    connect(m_recBtn, &QPushButton::clicked, this, [this] {
        if (m_recProc) {
            m_recProc->terminate();
            m_recProc->waitForFinished(2000);
            m_recProc->deleteLater();
            m_recProc = nullptr;
            m_recBtn->setText("\u23FA Opnemen");
            m_status->setText("Schermopname opgeslagen: " + m_recPath);
            emit toastRequested("Knipprogramma", "Schermopname opgeslagen in Video's.");
            return;
        }
        if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
            m_status->setText("Installeer ffmpeg voor schermopnames.");
            return;
        }
        const QString vdir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        QDir().mkpath(vdir);
        m_recPath = QDir(vdir).filePath("Opname_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".mp4");
        m_recProc = new QProcess(this);
        m_recProc->start("ffmpeg", {"-y", "-f", "x11grab", "-framerate", "30", "-i", ":0.0", "-pix_fmt", "yuv420p", m_recPath});
        m_recBtn->setText("\u23F9 Stoppen");
        m_status->setText("Schermopname bezig...");
    });

    if (!initialSnip.isNull())
        setSnip(initialSnip);
    setDarkTheme(false);
}

void SnippingToolApp::setSnip(const QPixmap &pm)
{
    m_canvas->setImage(pm);
    if (!pm.isNull()) {
        QApplication::clipboard()->setPixmap(pm);
        m_status->setText(QString("Knipsel (%1 \u00D7 %2 px) gekopieerd naar klembord.").arg(pm.width()).arg(pm.height()));
    }
}

void SnippingToolApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? "SnippingToolApp { background: #191919; color: #f3f3f3; }"
          "QWidget#snipBar { background: #222226; border-bottom: 1px solid #33333a; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #40404a; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
          "QPushButton:hover { background: #3b3b44; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
          "QLabel { color: #a1a1aa; }"
        : "SnippingToolApp { background: #f3f4f6; color: #1a1a1a; }"
          "QWidget#snipBar { background: #ffffff; border-bottom: 1px solid #e5e7eb; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 10px; font-size: 12px; }"
          "QPushButton:hover { background: #f3f4f6; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
          "QLabel { color: #52525b; }");
}

// ============================================================================
// 3. NotepadAppV2 (Windows 11 Notepad: tabs in the title bar, menu bar,
//    borderless editor, status bar + Auto-Save session + Find/Replace + MD)
// ============================================================================
namespace {

// Tab close button like Windows 11 Notepad: a small grey "x", or a dot for a
// document with unsaved changes until the pointer hovers it.
class NotepadTabCloseButton : public QToolButton
{
public:
    explicit NotepadTabCloseButton(QWidget *parent = nullptr)
        : QToolButton(parent)
    {
        setObjectName(QStringLiteral("npTabClose"));
        setFixedSize(20, 20);
        setFocusPolicy(Qt::NoFocus);
        setAutoRaise(true);
        setToolTip(QStringLiteral("Tabblad sluiten (Ctrl+W)"));
        setAccessibleName(QStringLiteral("Tabblad sluiten"));
        refresh();
    }

    void setModified(bool modified)
    {
        m_modified = modified;
        setProperty("modified", modified);
        refresh();
    }

protected:
    void enterEvent(QEnterEvent *e) override
    {
        m_hovered = true;
        refresh();
        QToolButton::enterEvent(e);
    }

    void leaveEvent(QEvent *e) override
    {
        m_hovered = false;
        refresh();
        QToolButton::leaveEvent(e);
    }

private:
    void refresh()
    {
        setText((m_modified && !m_hovered) ? QStringLiteral("●") : QStringLiteral("✕"));
    }

    bool m_modified = false;
    bool m_hovered = false;
};

QString notepadTabStripStyle(bool dark, bool inTitleBar)
{
    const QString stripBg = inTitleBar ? QStringLiteral("transparent") : (dark ? QStringLiteral("#202020") : QStringLiteral("#f3f3f3"));
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString dim = dark ? QStringLiteral("#c5c5c5") : QStringLiteral("#5f5f5f");
    const QString selected = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fbfbfb");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString press = dark ? QStringLiteral("rgba(255,255,255,24)") : QStringLiteral("rgba(0,0,0,16)");
    return QStringLiteral(
               "QWidget#npTabStrip { background: %1; }"
               "QTabBar#npTabBar { background: transparent; border: none; }"
               "QTabBar#npTabBar::tab { background: transparent; color: %2; border: none;"
               " border-top-left-radius: 8px; border-top-right-radius: 8px;"
               " padding: 0px 6px 0px 12px; margin-right: 2px; height: 34px; min-width: 110px; font-size: 12px; }"
               "QTabBar#npTabBar::tab:selected { background: %4; }"
               "QTabBar#npTabBar::tab:hover:!selected { background: %5; }"
               "QToolButton#npTabClose { background: transparent; border: none; border-radius: 4px;"
               " color: %3; font-size: 10px; padding: 0px; }"
               "QToolButton#npTabClose:hover { background: %5; color: %2; }"
               "QToolButton#npTabClose:pressed { background: %6; }"
               "QToolButton#npNewTab { background: transparent; border: none; border-radius: 4px; color: %2; font-size: 16px; }"
               "QToolButton#npNewTab:hover { background: %5; }"
               "QToolButton#npNewTab:pressed { background: %6; }")
        .arg(stripBg, text, dim, selected, hover, press);
}

} // namespace

NotepadAppV2::UnsavedAnswer NotepadAppV2::s_unsavedAnswer = NotepadAppV2::UnsavedAnswer::Ask;

void NotepadAppV2::setUnsavedAnswerForTests(UnsavedAnswer answer)
{
    s_unsavedAnswer = answer;
}

NotepadAppV2::NotepadAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Kladblok");
    resize(820, 560);

    // Windows 11 Notepad uses Consolas 11; keep a generic monospace font elsewhere.
    if (QFontDatabase::families().contains(QStringLiteral("Consolas"))) {
        m_baseFont = QFont(QStringLiteral("Consolas"), 11);
    } else {
        m_baseFont = QFont(QStringLiteral("monospace"));
        m_baseFont.setStyleHint(QFont::Monospace);
        m_baseFont.setPointSize(10);
    }

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    // Tab strip: moves into the WinWindow title bar when hosted in one (see showEvent)
    m_tabStrip = new QWidget(this);
    m_tabStrip->setObjectName("npTabStrip");
    m_tabStrip->setMinimumHeight(40);
    auto *tl = new QHBoxLayout(m_tabStrip.data());
    tl->setContentsMargins(8, 0, 8, 0);
    tl->setSpacing(4);
    m_tabBar = new QTabBar(m_tabStrip.data());
    m_tabBar->setObjectName("npTabBar");
    m_tabBar->setDrawBase(false);
    m_tabBar->setExpanding(false);
    m_tabBar->setMovable(true);
    m_tabBar->setDocumentMode(true);
    m_tabBar->setElideMode(Qt::ElideRight);
    m_tabBar->setUsesScrollButtons(true);
    m_tabBar->setFocusPolicy(Qt::NoFocus);
    auto *newTabBtn = new QToolButton(m_tabStrip.data());
    newTabBtn->setObjectName("npNewTab");
    newTabBtn->setFixedSize(32, 32);
    newTabBtn->setFocusPolicy(Qt::NoFocus);
    newTabBtn->setToolTip("Nieuw tabblad (Ctrl+T)");
    newTabBtn->setAccessibleName("Nieuw tabblad");
    if (!FluentFont::tag(newTabBtn, QStringLiteral("add"), 14))
        newTabBtn->setText("+");
    tl->addWidget(m_tabBar.data(), 0, Qt::AlignBottom);
    tl->addWidget(newTabBtn, 0, Qt::AlignVCenter);
    tl->addStretch(1);
    connect(newTabBtn, &QToolButton::clicked, this, [this] { addNewTab(); });
    connect(m_tabBar.data(), &QTabBar::currentChanged, this, [this](int idx) {
        if (QWidget *page = pageAt(idx))
            m_pages->setCurrentWidget(page);
        updateStatusBar();
    });
    // Keep the page stack in tab order: saveSession() falls back to it once the tab bar is gone
    connect(m_tabBar.data(), &QTabBar::tabMoved, this, [this](int, int) { syncPageOrder(); });

    // Classic menu bar (Bestand / Bewerken / Weergeven) with the gear at the far right
    buildMenuBar();

    // Inline Find & Replace bar
    m_findBar = new QWidget(this);
    m_findBar->setObjectName("npFindBar");
    auto *fl = new QHBoxLayout(m_findBar);
    fl->setContentsMargins(10, 6, 10, 6);
    fl->setSpacing(6);
    m_findEdit = new QLineEdit(m_findBar);
    m_findEdit->setPlaceholderText("Zoeken");
    m_replaceEdit = new QLineEdit(m_findBar);
    m_replaceEdit->setPlaceholderText("Vervangen door");
    auto *btnPrev = new QPushButton("Vorige", m_findBar);
    auto *btnNext = new QPushButton("Volgende", m_findBar);
    auto *btnRep = new QPushButton("Alles vervangen", m_findBar);
    btnRep->setObjectName("npReplaceAll");
    auto *btnCloseFind = new QPushButton("✕", m_findBar);
    btnCloseFind->setFixedSize(26, 26);
    btnCloseFind->setToolTip("Sluiten");
    fl->addWidget(m_findEdit, 1);
    fl->addWidget(m_replaceEdit, 1);
    fl->addWidget(btnPrev);
    fl->addWidget(btnNext);
    fl->addWidget(btnRep);
    fl->addWidget(btnCloseFind);
    m_findBar->hide();

    m_pages = new QStackedWidget(this);
    m_pages->setObjectName("npPages");

    // Status bar: "Rg 1, Kol 1 | 0 tekens" left, "100% | Unix (LF) | UTF-8" right
    m_statusBar = new QWidget(this);
    m_statusBar->setObjectName("npStatusBar");
    m_statusBar->setFixedHeight(28);
    auto *sl = new QHBoxLayout(m_statusBar);
    sl->setContentsMargins(14, 0, 14, 0);
    sl->setSpacing(12);
    auto mkStatusLabel = [this](const QString &name, const QString &text) {
        auto *l = new QLabel(text, m_statusBar);
        l->setObjectName(name);
        return l;
    };
    auto mkStatusSep = [this] {
        auto *s = new QWidget(m_statusBar);
        s->setObjectName("npStatusSep");
        s->setFixedSize(1, 16);
        return s;
    };
    m_posLabel = mkStatusLabel("npPos", "Rg 1, Kol 1");
    m_countLabel = mkStatusLabel("npCount", "0 tekens");
    m_zoomLabel = mkStatusLabel("npZoom", "100%");
    m_eolLabel = mkStatusLabel("npEol", "Unix (LF)");
    m_encLabel = mkStatusLabel("npEncoding", "UTF-8");
    sl->addWidget(m_posLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_countLabel);
    sl->addStretch(1);
    sl->addWidget(m_zoomLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_eolLabel);
    sl->addWidget(mkStatusSep());
    sl->addWidget(m_encLabel);

    vl->addWidget(m_tabStrip.data());
    vl->addWidget(m_menuBar);
    vl->addWidget(m_findBar);
    vl->addWidget(m_pages, 1);
    vl->addWidget(m_statusBar);

    connect(btnCloseFind, &QPushButton::clicked, m_findBar, &QWidget::hide);
    connect(btnNext, &QPushButton::clicked, this, [this] { findInCurrent(false); });
    connect(btnPrev, &QPushButton::clicked, this, [this] { findInCurrent(true); });
    connect(m_findEdit, &QLineEdit::returnPressed, this, [this] { findInCurrent(false); });
    connect(btnRep, &QPushButton::clicked, this, [this] {
        const QString needle = m_findEdit->text();
        if (needle.isEmpty()) return;
        if (QPlainTextEdit *ed = currentEditor()) {
            QString txt = ed->toPlainText();
            txt.replace(needle, m_replaceEdit->text());
            ed->setPlainText(txt);
            ed->document()->setModified(true);
        }
    });
    auto *scPreview = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), this);
    scPreview->setContext(Qt::WidgetWithChildrenShortcut);
    connect(scPreview, &QShortcut::activated, this, [this] { printCurrentTab(true); });

    loadSession();
    if (tabCount() == 0)
        addNewTab("Welkom.md", "# Kladblok v2 in Arento OS\n\n- **Tabbladen** (`Ctrl+T` / `Ctrl+W`)\n- **Automatisch opslaan** van je sessie\n- **Zoeken & Vervangen** (`Ctrl+F` / `Ctrl+H`)\n- **Markdown-voorbeeld** (Weergeven > Markdown-voorbeeld)\n");
    setDarkTheme(false);
}

NotepadAppV2::~NotepadAppV2()
{
    saveSession();
}

void NotepadAppV2::buildMenuBar()
{
    m_menuBar = new QMenuBar(this);
    m_menuBar->setObjectName("npMenuBar");
    m_menuBar->setNativeMenuBar(false);

    // Shortcuts only fire inside this Notepad (several can be open in one shell window)
    auto mk = [this](QMenu *menu, const QString &text, const QKeySequence &keys) {
        QAction *a = menu->addAction(text);
        if (!keys.isEmpty()) {
            a->setShortcut(keys);
            a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
            this->addAction(a);
        }
        return a;
    };

    // Bestand
    QMenu *file = m_menuBar->addMenu("Bestand");
    file->setObjectName("npMenuBestand");
    QAction *newTab = mk(file, "Nieuw tabblad", QKeySequence(Qt::CTRL | Qt::Key_N));
    newTab->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_N), QKeySequence(Qt::CTRL | Qt::Key_T)});
    connect(newTab, &QAction::triggered, this, [this] { addNewTab(); });
    connect(mk(file, "Nieuw venster", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_N)), &QAction::triggered, this, [this] {
        if (AppProcess::launch(QStringLiteral("notepad")))
            return;
        auto *w = new NotepadAppV2;
        w->setAttribute(Qt::WA_DeleteOnClose);
        w->setDarkTheme(m_dark);
        w->show();
    });
    connect(mk(file, "Openen…", QKeySequence(Qt::CTRL | Qt::Key_O)), &QAction::triggered, this, [this] {
        const QString p = QFileDialog::getOpenFileName(this, "Openen", QDir::homePath());
        if (!p.isEmpty()) openFile(p);
    });
    connect(mk(file, "Opslaan", QKeySequence(Qt::CTRL | Qt::Key_S)), &QAction::triggered, this, [this] { saveCurrentTab(false); });
    connect(mk(file, "Opslaan als…", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)), &QAction::triggered, this, [this] { saveCurrentTab(true); });
    connect(mk(file, "Alles opslaan", QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_S)), &QAction::triggered, this, [this] { saveAllTabs(); });
    file->addSeparator();
    QAction *pageSetup = mk(file, "Pagina-instelling", QKeySequence());
    pageSetup->setEnabled(false); // no page setup dialog yet; the print dialog has the options
    connect(mk(file, "Afdrukken…", QKeySequence(Qt::CTRL | Qt::Key_P)), &QAction::triggered, this, [this] { printCurrentTab(false); });
    file->addSeparator();
    connect(mk(file, "Tabblad sluiten", QKeySequence(Qt::CTRL | Qt::Key_W)), &QAction::triggered, this, [this] {
        if (m_tabBar)
            closeTab(m_tabBar->currentIndex());
    });
    connect(mk(file, "Venster sluiten", QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W)), &QAction::triggered, this, [this] { closeWindow(false); });
    connect(mk(file, "Afsluiten", QKeySequence()), &QAction::triggered, this, [this] { closeWindow(true); });

    // Bewerken
    QMenu *edit = m_menuBar->addMenu("Bewerken");
    edit->setObjectName("npMenuBewerken");
    connect(mk(edit, "Ongedaan maken", QKeySequence(Qt::CTRL | Qt::Key_Z)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->undo();
    });
    edit->addSeparator();
    connect(mk(edit, "Knippen", QKeySequence(Qt::CTRL | Qt::Key_X)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->cut();
    });
    connect(mk(edit, "Kopiëren", QKeySequence(Qt::CTRL | Qt::Key_C)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->copy();
    });
    connect(mk(edit, "Plakken", QKeySequence(Qt::CTRL | Qt::Key_V)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->paste();
    });
    connect(mk(edit, "Verwijderen", QKeySequence(QKeyCombination(Qt::Key_Delete))), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) {
            QTextCursor c = ed->textCursor();
            if (c.hasSelection())
                c.removeSelectedText();
            else
                c.deleteChar();
            ed->setTextCursor(c);
        }
    });
    edit->addSeparator();
    connect(mk(edit, "Zoeken", QKeySequence(Qt::CTRL | Qt::Key_F)), &QAction::triggered, this, [this] { showFindBar(false); });
    connect(mk(edit, "Volgende zoeken", QKeySequence(QKeyCombination(Qt::Key_F3))), &QAction::triggered, this, [this] { findInCurrent(false); });
    connect(mk(edit, "Vorige zoeken", QKeySequence(Qt::SHIFT | Qt::Key_F3)), &QAction::triggered, this, [this] { findInCurrent(true); });
    connect(mk(edit, "Vervangen", QKeySequence(Qt::CTRL | Qt::Key_H)), &QAction::triggered, this, [this] { showFindBar(true); });
    connect(mk(edit, "Ga naar", QKeySequence(Qt::CTRL | Qt::Key_G)), &QAction::triggered, this, [this] { goToLine(); });
    edit->addSeparator();
    connect(mk(edit, "Alles selecteren", QKeySequence(Qt::CTRL | Qt::Key_A)), &QAction::triggered, this, [this] {
        if (QPlainTextEdit *ed = currentEditor()) ed->selectAll();
    });
    connect(mk(edit, "Tijd/datum", QKeySequence(QKeyCombination(Qt::Key_F5))), &QAction::triggered, this, [this] { insertTimeDate(); });
    edit->addSeparator();
    QAction *fontAct = mk(edit, "Lettertype", QKeySequence());
    connect(fontAct, &QAction::triggered, this, [this] { chooseFont(); });

    // Weergeven
    QMenu *view = m_menuBar->addMenu("Weergeven");
    view->setObjectName("npMenuWeergeven");
    QMenu *zoom = view->addMenu("Zoomen");
    zoom->setObjectName("npMenuZoom");
    QAction *zoomIn = mk(zoom, "Inzoomen", QKeySequence(Qt::CTRL | Qt::Key_Plus));
    zoomIn->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Plus), QKeySequence(Qt::CTRL | Qt::Key_Equal)});
    connect(zoomIn, &QAction::triggered, this, [this] { setZoom(m_zoom + 10); });
    connect(mk(zoom, "Uitzoomen", QKeySequence(Qt::CTRL | Qt::Key_Minus)), &QAction::triggered, this, [this] { setZoom(m_zoom - 10); });
    connect(mk(zoom, "Standaardzoom herstellen", QKeySequence(Qt::CTRL | Qt::Key_0)), &QAction::triggered, this, [this] { setZoom(100); });
    QAction *statusAct = mk(view, "Statusbalk", QKeySequence());
    statusAct->setObjectName("npActStatusBar");
    statusAct->setCheckable(true);
    statusAct->setChecked(true);
    connect(statusAct, &QAction::toggled, this, [this](bool on) { m_statusBar->setVisible(on); });
    QAction *wrapAct = mk(view, "Automatische terugloop", QKeySequence());
    wrapAct->setObjectName("npActWordWrap");
    wrapAct->setCheckable(true);
    wrapAct->setChecked(m_wordWrap);
    connect(wrapAct, &QAction::toggled, this, [this](bool on) { setWordWrap(on); });
    QAction *mdAct = mk(view, "Markdown-voorbeeld", QKeySequence());
    mdAct->setObjectName("npActMarkdown");
    mdAct->setCheckable(true);
    connect(mdAct, &QAction::toggled, this, [this](bool on) {
        m_mdPreview = on;
        toggleMarkdownPreview();
    });

    // Gear "Instellingen" at the far right of the menu bar
    auto *gear = new QToolButton(m_menuBar);
    gear->setObjectName("npSettingsBtn");
    gear->setFixedSize(36, 30);
    gear->setFocusPolicy(Qt::NoFocus);
    gear->setToolTip("Instellingen");
    gear->setAccessibleName("Instellingen");
    gear->setPopupMode(QToolButton::InstantPopup);
    if (!FluentFont::tag(gear, QStringLiteral("settings"), 16))
        gear->setText("⚙");
    auto *gearMenu = new QMenu(gear);
    gearMenu->setObjectName("npSettingsMenu");
    connect(gearMenu->addAction("Lettertype…"), &QAction::triggered, this, [this] { chooseFont(); });
    gearMenu->addSeparator();
    gearMenu->addAction(wrapAct);
    gearMenu->addAction(statusAct);
    gearMenu->addAction(mdAct);
    gear->setMenu(gearMenu);
    m_menuBar->setCornerWidget(gear, Qt::TopRightCorner);
}

int NotepadAppV2::tabCount() const
{
    return m_tabBar ? m_tabBar->count() : 0;
}

QWidget *NotepadAppV2::pageAt(int index) const
{
    if (!m_tabBar || index < 0 || index >= m_tabBar->count())
        return nullptr;
    return m_tabBar->tabData(index).value<QWidget *>();
}

QPlainTextEdit *NotepadAppV2::editorAt(int index) const
{
    if (auto *sp = qobject_cast<QSplitter *>(pageAt(index)))
        return qobject_cast<QPlainTextEdit *>(sp->widget(0));
    return nullptr;
}

QPlainTextEdit *NotepadAppV2::currentEditor() const
{
    return m_tabBar ? editorAt(m_tabBar->currentIndex()) : nullptr;
}

int NotepadAppV2::indexOfEditor(const QPlainTextEdit *ed) const
{
    if (!m_tabBar)
        return -1;
    for (int i = 0; i < m_tabBar->count(); ++i) {
        if (editorAt(i) == ed)
            return i;
    }
    return -1;
}

void NotepadAppV2::addNewTab(const QString &title, const QString &content, const QString &filePath, bool crlf)
{
    if (!m_tabBar)
        return; // tab strip already destroyed together with a title bar: nothing to show it in
    auto *split = new QSplitter(Qt::Horizontal, m_pages);
    split->setObjectName("npPage");
    split->setProperty("npTitle", title);
    split->setHandleWidth(1);
    auto *ed = new QPlainTextEdit(split);
    ed->setObjectName("npEditor");
    ed->setFrameShape(QFrame::NoFrame);
    ed->setLineWrapMode(m_wordWrap ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    ed->setPlainText(content);
    ed->document()->setModified(false);
    ed->setProperty("filePath", filePath);
    ed->setProperty("crlf", crlf);
    auto *preview = new QTextBrowser(split);
    preview->setObjectName("npPreview");
    preview->setFrameShape(QFrame::NoFrame);
    preview->setMarkdown(content);
    preview->setVisible(m_mdPreview);
    split->addWidget(ed);
    split->addWidget(preview);
    split->setSizes({420, 380});
    m_pages->addWidget(split);

    connect(ed, &QPlainTextEdit::textChanged, this, [this, ed, preview] {
        if (preview->isVisible())
            preview->setMarkdown(ed->toPlainText());
        if (ed == currentEditor())
            updateStatusBar();
    });
    connect(ed, &QPlainTextEdit::cursorPositionChanged, this, [this, ed] {
        if (ed == currentEditor())
            updateStatusBar();
    });
    connect(ed->document(), &QTextDocument::modificationChanged, this, [this, ed] {
        updateTabIndicator(indexOfEditor(ed));
    });

    const int idx = m_tabBar->addTab(title);
    m_tabBar->setTabData(idx, QVariant::fromValue<QWidget *>(split));
    m_tabBar->setTabToolTip(idx, filePath.isEmpty() ? title : filePath);
    auto *closeBtn = new NotepadTabCloseButton(m_tabBar.data());
    m_tabBar->setTabButton(idx, QTabBar::RightSide, closeBtn);
    connect(closeBtn, &QToolButton::clicked, this, [this, closeBtn] {
        for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
            if (m_tabBar->tabButton(i, QTabBar::RightSide) == closeBtn) {
                closeTab(i);
                return;
            }
        }
    });
    m_tabBar->setCurrentIndex(idx);
    m_pages->setCurrentWidget(split);
    applyEditorFont();
    updateStatusBar();
}

void NotepadAppV2::updateTabIndicator(int index)
{
    QPlainTextEdit *ed = editorAt(index);
    if (!ed || !m_tabBar)
        return;
    QWidget *btn = m_tabBar->tabButton(index, QTabBar::RightSide);
    if (btn && btn->objectName() == QLatin1String("npTabClose"))
        static_cast<NotepadTabCloseButton *>(btn)->setModified(ed->document()->isModified());
}

bool NotepadAppV2::maybeSaveTab(int index)
{
    // Like Windows 11 Notepad: ask before a tab with unsaved changes disappears
    QPointer<QPlainTextEdit> ed = editorAt(index);
    if (!ed || !m_tabBar || !ed->document()->isModified())
        return true;
    UnsavedAnswer answer = s_unsavedAnswer;
    if (answer == UnsavedAnswer::Ask) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::NoIcon);
        box.setWindowTitle(QStringLiteral("Kladblok"));
        box.setText(QStringLiteral("Wilt u de wijzigingen in %1 opslaan?").arg(m_tabBar->tabText(index)));
        QPushButton *saveBtn = box.addButton(QStringLiteral("Opslaan"), QMessageBox::AcceptRole);
        QPushButton *discardBtn = box.addButton(QStringLiteral("Niet opslaan"), QMessageBox::DestructiveRole);
        QPushButton *cancelBtn = box.addButton(QStringLiteral("Annuleren"), QMessageBox::RejectRole);
        box.setDefaultButton(saveBtn);
        box.setEscapeButton(cancelBtn);
        box.exec();
        const QAbstractButton *clicked = box.clickedButton();
        if (clicked == saveBtn)
            answer = UnsavedAnswer::Save;
        else if (clicked == discardBtn)
            answer = UnsavedAnswer::Discard;
        else
            answer = UnsavedAnswer::Cancel;
    }
    if (answer == UnsavedAnswer::Discard)
        return true;
    if (answer == UnsavedAnswer::Cancel || !ed)
        return false;
    // The tab may have moved while the dialog was open
    const int current = indexOfEditor(ed.data());
    return current >= 0 && saveTab(current, false);
}

void NotepadAppV2::closeTab(int index)
{
    if (!m_tabBar || index < 0 || index >= m_tabBar->count())
        return;
    QPointer<QWidget> page = pageAt(index);
    // Keep the document when the user cancels or saving fails
    if (!maybeSaveTab(index) || !m_tabBar || !page)
        return;
    index = m_tabBar->count();
    for (int i = 0; i < m_tabBar->count(); ++i) {
        if (pageAt(i) == page.data()) {
            index = i;
            break;
        }
    }
    if (index >= m_tabBar->count())
        return;
    // Closing the last tab leaves an empty document behind instead of an empty window
    if (m_tabBar->count() == 1)
        addNewTab();
    m_tabBar->removeTab(index);
    m_pages->removeWidget(page.data());
    page->deleteLater();
    saveSession();
    updateStatusBar();
}

void NotepadAppV2::syncPageOrder()
{
    if (!m_tabBar)
        return;
    // Reorder the page stack to match the tab bar without losing the editor focus
    QPointer<QWidget> focus = QApplication::focusWidget();
    for (int i = 0; i < m_tabBar->count(); ++i) {
        QWidget *page = pageAt(i);
        if (!page)
            continue;
        const int at = m_pages->indexOf(page);
        if (at >= 0 && at != i) {
            m_pages->removeWidget(page);
            m_pages->insertWidget(i, page);
        }
    }
    if (QWidget *cur = pageAt(m_tabBar->currentIndex()))
        m_pages->setCurrentWidget(cur);
    if (focus && isAncestorOf(focus.data()) && focus->isVisible())
        focus->setFocus();
}

bool NotepadAppV2::closeTabs(bool onlyModified)
{
    // Back to front so the indices still to visit stay valid (closing the last tab appends a new one)
    for (int i = m_tabBar ? m_tabBar->count() - 1 : -1; i >= 0; --i) {
        if (!m_tabBar)
            return false;
        if (i >= m_tabBar->count())
            continue;
        QPlainTextEdit *ed = editorAt(i);
        if (onlyModified && !(ed && ed->document()->isModified()))
            continue;
        QPointer<QWidget> page = pageAt(i);
        if (!page)
            continue;
        closeTab(i);
        if (!m_tabBar)
            return false;
        for (int j = 0; j < m_tabBar->count(); ++j) {
            if (pageAt(j) == page.data())
                return false; // Annuleren, or saving failed: keep everything open
        }
    }
    return true;
}

void NotepadAppV2::closeWindow(bool quit)
{
    // Unsaved changes first: Annuleren (or a failed save) keeps the window open.
    // "Venster sluiten" only drops the tabs with changes (after asking); the rest stays in the
    // session. "Afsluiten" closes every tab.
    if (!closeTabs(!quit))
        return;
    // After "Samenvoegen als tabblad" this widget lives in the tab container of the WinWindow
    WinWindow *win = nullptr;
    QTabWidget *hostTabs = nullptr;
    int hostTabIndex = -1;
    for (QWidget *p = parentWidget(); p; p = p->parentWidget()) {
        if (auto *w = qobject_cast<WinWindow *>(p)) {
            win = w;
            break;
        }
        if (auto *tw = qobject_cast<QTabWidget *>(p)) {
            if (!hostTabs) {
                for (int i = 0; i < tw->count(); ++i) {
                    QWidget *tabPage = tw->widget(i);
                    if (tabPage && (tabPage == this || tabPage->isAncestorOf(this))) {
                        hostTabs = tw;
                        hostTabIndex = i;
                        break;
                    }
                }
            }
        }
    }
    if (win) {
        if (hostTabs && hostTabIndex >= 0 && hostTabs->count() > 1 && win->tabCount() > 1) {
            // One tab among several: close only ours, like its close button in the tab strip
            emit hostTabs->tabCloseRequested(hostTabIndex);
            return;
        }
        if (win->isStandalone())
            win->close();
        else
            emit win->closeRequested(win->id());
        return;
    }
    if (isWindow())
        close();
}

void NotepadAppV2::openFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return;
    QString txt = QString::fromUtf8(f.readAll());
    const bool crlf = txt.contains(QLatin1String("\r\n"));
    txt.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    addNewTab(QFileInfo(path).fileName(), txt, path, crlf);
}

bool NotepadAppV2::saveTab(int index, bool saveAs)
{
    QPointer<QPlainTextEdit> ed = editorAt(index);
    if (!ed || !m_tabBar) return false;
    const bool dialogsAllowed = s_unsavedAnswer == UnsavedAnswer::Ask;
    const QString oldPath = ed->property("filePath").toString();
    QString path = oldPath;
    if (saveAs || path.isEmpty()) {
        if (!dialogsAllowed)
            return false; // tests: a save-as dialog counts as cancelled
        path = QFileDialog::getSaveFileName(this, "Opslaan als", path.isEmpty() ? QDir::homePath() + "/document.txt" : path);
        if (path.isEmpty() || !ed || !m_tabBar) return false;
        index = indexOfEditor(ed.data());
        if (index < 0) return false;
    }
    QString txt = ed->toPlainText();
    txt.replace("\r\n", "\n");
    if (ed->property("crlf").toBool()) txt.replace("\n", "\r\n");
    const QByteArray data = txt.toUtf8();
    // QSaveFile only replaces the file once everything is written: no half-written documents
    QSaveFile f(path);
    bool ok = f.open(QIODevice::WriteOnly);
    if (ok)
        ok = f.write(data) == data.size();
    if (ok)
        ok = f.commit();
    else
        f.cancelWriting();
    if (!ok) {
        // Keep the modified state (and the old path) so nothing looks saved that is not
        const QString reason = f.errorString();
        if (dialogsAllowed)
            QMessageBox::warning(this, QStringLiteral("Kladblok"),
                                 QStringLiteral("Kan %1 niet opslaan.\n\n%2").arg(QDir::toNativeSeparators(path), reason));
        return false;
    }
    if (!ed || !m_tabBar) return true;
    if (path != oldPath) {
        index = indexOfEditor(ed.data());
        ed->setProperty("filePath", path);
        if (index >= 0) {
            m_tabBar->setTabText(index, QFileInfo(path).fileName());
            m_tabBar->setTabToolTip(index, path);
            if (QWidget *page = pageAt(index))
                page->setProperty("npTitle", QFileInfo(path).fileName());
        }
    }
    ed->document()->setModified(false);
    updateStatusBar();
    return true;
}

void NotepadAppV2::saveCurrentTab(bool saveAs)
{
    if (!m_tabBar) return;
    saveTab(m_tabBar->currentIndex(), saveAs);
    saveSession();
}

void NotepadAppV2::saveAllTabs()
{
    for (int i = 0; m_tabBar && i < m_tabBar->count(); ++i) {
        QPlainTextEdit *ed = editorAt(i);
        if (ed && ed->document()->isModified())
            saveTab(i, false);
    }
    saveSession();
}

void NotepadAppV2::printCurrentTab(bool preview)
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed || !m_tabBar) return;
    const QString title = m_tabBar->tabText(m_tabBar->currentIndex());
    ed->ensurePolished();
    ArentoPrint::printText(this, ed->toPlainText(), ed->font(), title, preview);
}

void NotepadAppV2::saveSession()
{
    // Pages in tab order. When the tab strip lived in a WinWindow title bar, that bar is
    // destroyed before this widget: then fall back to the pages, which carry their title.
    QList<QWidget *> pages;
    if (m_tabBar) {
        for (int i = 0; i < m_tabBar->count(); ++i)
            pages.append(pageAt(i));
    } else {
        for (int i = 0; i < m_pages->count(); ++i)
            pages.append(m_pages->widget(i));
    }
    QJsonArray arr;
    for (QWidget *page : pages) {
        auto *sp = qobject_cast<QSplitter *>(page);
        auto *ed = sp ? qobject_cast<QPlainTextEdit *>(sp->widget(0)) : nullptr;
        if (!ed)
            continue;
        QJsonObject o;
        o["title"] = page->property("npTitle").toString();
        o["text"] = ed->toPlainText();
        o["path"] = ed->property("filePath").toString();
        o["crlf"] = ed->property("crlf").toBool();
        o["modified"] = ed->document()->isModified();
        arr.append(o);
    }
    const QString dir = QDir::homePath() + "/.config/arento";
    QDir().mkpath(dir);
    QFile f(dir + "/notepad_session.json");
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void NotepadAppV2::loadSession()
{
    QFile f(QDir::homePath() + "/.config/arento/notepad_session.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    const auto arr = QJsonDocument::fromJson(f.readAll()).array();
    for (const auto &v : arr) {
        const auto o = v.toObject();
        const QString text = o["text"].toString();
        const QString path = o["path"].toString();
        addNewTab(o["title"].toString("Naamloos"), text, path, o["crlf"].toBool());
        bool modified = o["modified"].toBool();
        if (!o.contains(QStringLiteral("modified"))) {
            // Older sessions did not store the modified state: never let unsaved text look saved
            if (path.isEmpty()) {
                modified = !text.isEmpty();
            } else {
                QFile disk(path);
                if (disk.open(QIODevice::ReadOnly)) {
                    QString onDisk = QString::fromUtf8(disk.readAll());
                    onDisk.replace(QLatin1String("\r\n"), QLatin1String("\n"));
                    modified = onDisk != text;
                } else {
                    modified = true; // file missing or unreadable
                }
            }
        }
        if (modified) {
            if (QPlainTextEdit *ed = currentEditor())
                ed->document()->setModified(true);
        }
    }
}

void NotepadAppV2::toggleMarkdownPreview()
{
    for (int i = 0; i < tabCount(); ++i) {
        if (auto *sp = qobject_cast<QSplitter *>(pageAt(i))) {
            auto *ed = qobject_cast<QPlainTextEdit *>(sp->widget(0));
            auto *pv = qobject_cast<QTextBrowser *>(sp->widget(1));
            if (ed && pv) {
                pv->setVisible(m_mdPreview);
                if (m_mdPreview) pv->setMarkdown(ed->toPlainText());
            }
        }
    }
}

void NotepadAppV2::updateStatusBar()
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    const QTextCursor c = ed->textCursor();
    const int chars = qMax(0, ed->document()->characterCount() - 1);
    const int selected = c.selectionEnd() - c.selectionStart();
    m_posLabel->setText(QString("Rg %1, Kol %2").arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1));
    if (selected > 0)
        m_countLabel->setText(QString("%1 van %2 tekens").arg(selected).arg(chars));
    else if (chars == 1)
        m_countLabel->setText(QStringLiteral("1 teken"));
    else
        m_countLabel->setText(QString::number(chars) + QStringLiteral(" tekens"));
    m_eolLabel->setText(ed->property("crlf").toBool() ? QStringLiteral("Windows (CRLF)") : QStringLiteral("Unix (LF)"));
    m_encLabel->setText(QStringLiteral("UTF-8"));
    const int idx = m_tabBar ? m_tabBar->currentIndex() : -1;
    if (idx >= 0)
        setWindowTitle(m_tabBar->tabText(idx) + QStringLiteral(" - Kladblok"));
}

void NotepadAppV2::showFindBar(bool withReplace)
{
    m_replaceEdit->setVisible(withReplace);
    if (auto *rep = m_findBar->findChild<QPushButton *>("npReplaceAll"))
        rep->setVisible(withReplace);
    m_findBar->show();
    if (QPlainTextEdit *ed = currentEditor()) {
        const QString sel = ed->textCursor().selectedText();
        if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator))
            m_findEdit->setText(sel);
    }
    m_findEdit->setFocus();
    m_findEdit->selectAll();
}

void NotepadAppV2::findInCurrent(bool backward)
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    const QString needle = m_findEdit->text();
    if (needle.isEmpty()) {
        showFindBar(m_replaceEdit->isVisible());
        return;
    }
    QTextDocument::FindFlags flags;
    if (backward)
        flags |= QTextDocument::FindBackward;
    if (ed->find(needle, flags))
        return;
    // Wrap around like Windows Notepad
    QTextCursor c = ed->textCursor();
    c.movePosition(backward ? QTextCursor::End : QTextCursor::Start);
    ed->setTextCursor(c);
    ed->find(needle, flags);
}

void NotepadAppV2::goToLine()
{
    QPlainTextEdit *ed = currentEditor();
    if (!ed) return;
    bool ok = false;
    const int lines = qMax(1, ed->document()->blockCount());
    const int line = QInputDialog::getInt(this, "Ga naar regel", "Regelnummer:",
                                          ed->textCursor().blockNumber() + 1, 1, lines, 1, &ok);
    if (!ok) return;
    QTextCursor c(ed->document()->findBlockByNumber(line - 1));
    ed->setTextCursor(c);
    ed->centerCursor();
    ed->setFocus();
}

void NotepadAppV2::insertTimeDate()
{
    // Windows Notepad (nl-NL) inserts "HH:mm d-M-yyyy"
    if (QPlainTextEdit *ed = currentEditor())
        ed->insertPlainText(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm d-M-yyyy")));
}

void NotepadAppV2::chooseFont()
{
    bool ok = false;
    const QFont f = QFontDialog::getFont(&ok, m_baseFont, this, "Lettertype");
    if (!ok) return;
    m_baseFont = f;
    applyEditorFont();
}

void NotepadAppV2::setZoom(int percent)
{
    m_zoom = qBound(10, percent, 500);
    applyEditorFont();
}

void NotepadAppV2::applyEditorFont()
{
    QFont f = m_baseFont;
    const qreal base = m_baseFont.pointSizeF() > 0 ? m_baseFont.pointSizeF() : 11.0;
    f.setPointSizeF(qMax<qreal>(1.0, base * m_zoom / 100.0));
    for (int i = 0; i < tabCount(); ++i) {
        if (QPlainTextEdit *ed = editorAt(i))
            ed->setFont(f);
    }
    m_zoomLabel->setText(QString::number(m_zoom) + QLatin1Char('%'));
}

void NotepadAppV2::setWordWrap(bool on)
{
    m_wordWrap = on;
    for (int i = 0; i < tabCount(); ++i) {
        if (QPlainTextEdit *ed = editorAt(i))
            ed->setLineWrapMode(on ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap);
    }
}

void NotepadAppV2::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    embedTabStripInTitleBar();
}

bool NotepadAppV2::event(QEvent *e)
{
    // "Samenvoegen als tabblad" moves this widget out of its WinWindow and deletes that window
    // together with its title bar: take the tab strip back before it is destroyed.
    if (e->type() == QEvent::ParentAboutToChange)
        restoreTabStrip();
    return QWidget::event(e); // re-embedding happens in showEvent once the new host is known
}

void NotepadAppV2::restoreTabStrip()
{
    if (!m_tabStripEmbedded || !m_tabStrip)
        return;
    m_tabStripEmbedded = false;
    QWidget *titleBar = m_tabStrip->parentWidget();
    // Reparenting removes the strip from the title bar layout (QLayout handles ChildRemoved)
    m_tabStrip->setParent(this);
    if (titleBar) {
        // The title bar hid its own caption for the strip; show it again
        if (auto *caption = titleBar->findChild<QLabel *>(QStringLiteral("titleLabel"), Qt::FindDirectChildrenOnly))
            caption->show();
    }
    if (auto *vl = qobject_cast<QVBoxLayout *>(layout()))
        vl->insertWidget(0, m_tabStrip.data());
    m_tabStrip->setMinimumHeight(40);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void NotepadAppV2::embedTabStripInTitleBar()
{
    // Windows 11 Notepad draws its tabs in the title bar
    if (m_tabStripEmbedded || !m_tabStrip)
        return;
    // Only when this Notepad is the sole content of its window (not one tab of a merged window)
    auto *win = qobject_cast<WinWindow *>(parentWidget());
    if (!win || win->contentWidget() != this || win->tabCount() != 1)
        return;
    m_tabStripEmbedded = true;
    if (layout())
        layout()->removeWidget(m_tabStrip.data());
    win->setTitleBarContent(m_tabStrip.data());
    m_tabStrip->setMinimumHeight(0);
    m_tabStrip->show();
    setDarkTheme(m_dark);
}

void NotepadAppV2::setDarkTheme(bool dark)
{
    m_dark = dark;
    const QString surface = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#fbfbfb");
    const QString editorBg = dark ? QStringLiteral("#272727") : QStringLiteral("#ffffff");
    const QString text = dark ? QStringLiteral("#ffffff") : QStringLiteral("#1a1a1a");
    const QString line = dark ? QStringLiteral("#3a3a3a") : QStringLiteral("#e5e5e5");
    const QString hover = dark ? QStringLiteral("rgba(255,255,255,15)") : QStringLiteral("rgba(0,0,0,10)");
    const QString menuBg = dark ? QStringLiteral("#2c2c2c") : QStringLiteral("#f9f9f9");
    const QString disabled = dark ? QStringLiteral("#7a7a7a") : QStringLiteral("#a0a0a0");
    const QString inputBg = dark ? QStringLiteral("#1f1f1f") : QStringLiteral("#ffffff");
    const QString inputBorder = dark ? QStringLiteral("#454545") : QStringLiteral("#d4d4d8");
    const QString accent = dark ? QStringLiteral("#60cdff") : QStringLiteral("#0067c0");
    setStyleSheet(QStringLiteral(
                      "NotepadAppV2 { background: %2; color: %3; }"
                      "QMenuBar#npMenuBar { background: %1; color: %3; border: none; padding: 2px 6px; font-size: 13px; }"
                      "QMenuBar#npMenuBar::item { background: transparent; padding: 6px 10px; border-radius: 4px; }"
                      "QMenuBar#npMenuBar::item:selected, QMenuBar#npMenuBar::item:pressed { background: %5; }"
                      "QMenu { background: %6; color: %3; border: 1px solid %4; border-radius: 8px; padding: 4px; }"
                      "QMenu::item { background: transparent; padding: 6px 28px 6px 14px; border-radius: 4px; }"
                      "QMenu::item:selected { background: %5; color: %3; }"
                      "QMenu::item:disabled { color: %7; }"
                      "QMenu::separator { height: 1px; background: %4; margin: 4px 8px; }"
                      "QToolButton#npSettingsBtn { background: transparent; border: none; border-radius: 4px; }"
                      "QToolButton#npSettingsBtn:hover { background: %5; }"
                      "QToolButton#npSettingsBtn::menu-indicator { image: none; width: 0px; }"
                      "QPlainTextEdit#npEditor, QTextBrowser#npPreview { background: %2; color: %3; border: none; padding: 6px 10px; }"
                      "QSplitter#npPage::handle { background: %4; }"
                      "QWidget#npFindBar { background: %1; border-bottom: 1px solid %4; }"
                      "QWidget#npFindBar QLineEdit { background: %8; color: %3; border: 1px solid %9; border-radius: 4px; padding: 4px 8px; }"
                      "QWidget#npFindBar QPushButton { background: %8; color: %3; border: 1px solid %9; border-radius: 4px; padding: 4px 10px; font-size: 12px; }"
                      "QWidget#npFindBar QPushButton:hover { background: %5; }"
                      "QWidget#npStatusBar { background: %1; border-top: 1px solid %4; }"
                      "QWidget#npStatusBar QLabel { color: %3; font-size: 12px; background: transparent; }"
                      "QWidget#npStatusSep { background: %4; }")
                      .arg(surface, editorBg, text, line, hover, menuBg, disabled, inputBg, inputBorder)
                  + QStringLiteral(
                      "QPlainTextEdit#npEditor, QTextBrowser#npPreview { selection-background-color: %1; selection-color: %2; }"
                      "QWidget#npFindBar QLineEdit { border-bottom: 2px solid %1; }")
                      .arg(accent, dark ? QStringLiteral("#000000") : QStringLiteral("#ffffff")));
    // The tab strip may live in the WinWindow title bar, outside this widget's style sheet
    FluentFont::retint(this, dark);
    if (m_tabStrip) {
        m_tabStrip->setStyleSheet(notepadTabStripStyle(dark, m_tabStripEmbedded));
        FluentFont::retint(m_tabStrip.data(), dark);
    }
}

// ============================================================================
// 4. CalculatorAppV2 (Standaard, Wetenschappelijk, Programmeur, Eenheden/Datum)
// ============================================================================
CalculatorAppV2::CalculatorAppV2(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Rekenmachine");
    resize(380, 520);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(12, 10, 12, 12);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    m_modeCombo = new QComboBox(this);
    m_modeCombo->addItems({"Standaard", "Wetenschappelijk", "Programmeur (HEX/BIN)", "Eenheden & Datum", "Grafieken (y = f(x))"});
    top->addWidget(new QLabel("<b>Modus:</b>", this));
    top->addWidget(m_modeCombo, 1);
    vl->addLayout(top);

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(buildStandardPage(false));
    m_stack->addWidget(buildStandardPage(true));
    m_stack->addWidget(buildProgrammerPage());
    m_stack->addWidget(buildConverterPage());
    m_stack->addWidget(buildGraphPage());
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), m_stack, &QStackedWidget::setCurrentIndex);

    vl->addWidget(m_stack, 1);
    setDarkTheme(false);
}

QWidget *CalculatorAppV2::buildGraphPage()
{
    class PlotWidget : public QWidget {
    public:
        int fnIdx = 0;
        explicit PlotWidget(QWidget *p = nullptr) : QWidget(p) { setMinimumHeight(260); }
    protected:
        void paintEvent(QPaintEvent *) override {
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            p.fillRect(rect(), QColor("#18181b"));
            const int w = width(), h = height();
            const int cx = w / 2, cy = h / 2;
            p.setPen(QPen(QColor("#27272a"), 1));
            for (int x = cx % 30; x < w; x += 30) p.drawLine(x, 0, x, h);
            for (int y = cy % 30; y < h; y += 30) p.drawLine(0, y, w, y);
            p.setPen(QPen(QColor("#71717a"), 1));
            p.drawLine(0, cy, w, cy);
            p.drawLine(cx, 0, cx, h);

            p.setPen(QPen(QColor("#60cdff"), 2));
            QPointF prev;
            bool hasPrev = false;
            const double scale = 30.0;
            for (int px = 0; px < w; px += 2) {
                const double x = (px - cx) / scale;
                double y = 0.0;
                if (fnIdx == 0) y = std::sin(x);
                else if (fnIdx == 1) y = std::cos(x);
                else if (fnIdx == 2) y = x * x * 0.25;
                else if (fnIdx == 3) y = x * x * x * 0.08;
                else y = std::sqrt(std::abs(x));
                const double py = cy - y * scale;
                if (py >= -20 && py <= h + 20) {
                    QPointF cur(px, py);
                    if (hasPrev) p.drawLine(prev, cur);
                    prev = cur;
                    hasPrev = true;
                } else {
                    hasPrev = false;
                }
            }
        }
    };
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    auto *fnBox = new QComboBox(w);
    fnBox->addItems({"y = sin(x)", "y = cos(x)", "y = 0.25 * x\u00B2", "y = 0.08 * x\u00B3", "y = \u221A|x|"});
    auto *plot = new PlotWidget(w);
    connect(fnBox, QOverload<int>::of(&QComboBox::currentIndexChanged), plot, [plot](int i) {
        plot->fnIdx = i;
        plot->update();
    });
    vl->addWidget(fnBox);
    vl->addWidget(plot, 1);
    return w;
}

QWidget *CalculatorAppV2::buildStandardPage(bool scientific)
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(8);

    auto *disp = new QLabel("0", w);
    disp->setObjectName("calcDisp");
    disp->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    disp->setFixedHeight(74);
    vl->addWidget(disp);

    auto acc = std::make_shared<double>(0.0);
    auto op = std::make_shared<QString>();
    auto fresh = std::make_shared<bool>(true);

    auto *grid = new QGridLayout();
    grid->setSpacing(6);

    auto addBtn = [&](const QString &t, int r, int c, const QString &objName = QString()) {
        auto *b = new QPushButton(t, w);
        if (!objName.isEmpty()) b->setObjectName(objName);
        b->setFocusPolicy(Qt::NoFocus);
        b->setMinimumHeight(44);
        connect(b, &QPushButton::clicked, w, [disp, acc, op, fresh, t] {
            const double cur = disp->text().toDouble();
            if (t == "C") { *acc = 0; op->clear(); *fresh = true; disp->setText("0"); return; }
            if (t == "\u232B") {
                QString s = disp->text();
                s.chop(1);
                disp->setText(s.isEmpty() ? "0" : s);
                return;
            }
            if (t == "sin") { disp->setText(QString::number(std::sin(cur * M_PI / 180.0), 'g', 10)); *fresh = true; return; }
            if (t == "cos") { disp->setText(QString::number(std::cos(cur * M_PI / 180.0), 'g', 10)); *fresh = true; return; }
            if (t == "tan") { disp->setText(QString::number(std::tan(cur * M_PI / 180.0), 'g', 10)); *fresh = true; return; }
            if (t == "\u221A") { disp->setText(QString::number(std::sqrt(qMax(0.0, cur)), 'g', 10)); *fresh = true; return; }
            if (t == "x\u00B2") { disp->setText(QString::number(cur * cur, 'g', 10)); *fresh = true; return; }
            if (t == "log") { disp->setText(cur > 0 ? QString::number(std::log10(cur), 'g', 10) : "Fout"); *fresh = true; return; }
            if (t == "ln") { disp->setText(cur > 0 ? QString::number(std::log(cur), 'g', 10) : "Fout"); *fresh = true; return; }
            if (t == "\u03C0") { disp->setText(QString::number(M_PI, 'g', 10)); *fresh = true; return; }
            if (t == "+" || t == "-" || t == "\u00D7" || t == "\u00F7" || t == "x\u02B8") {
                *acc = cur; *op = t; *fresh = true; return;
            }
            if (t == "=") {
                double res = cur;
                if (*op == "+") res = *acc + cur;
                else if (*op == "-") res = *acc - cur;
                else if (*op == "\u00D7") res = *acc * cur;
                else if (*op == "\u00F7") res = qFuzzyIsNull(cur) ? 0.0 : (*acc / cur);
                else if (*op == "x\u02B8") res = std::pow(*acc, cur);
                disp->setText(QString::number(res, 'g', 12));
                op->clear(); *fresh = true; return;
            }
            if (*fresh) { disp->setText(t == "." ? "0." : t); *fresh = false; }
            else disp->setText(disp->text() + t);
        });
        grid->addWidget(b, r, c);
    };

    int rowOff = 0;
    if (scientific) {
        const QStringList sci0 = {"sin", "cos", "tan", "\u03C0"};
        const QStringList sci1 = {"\u221A", "x\u00B2", "log", "ln"};
        for (int c = 0; c < 4; ++c) {
            addBtn(sci0[c], 0, c);
            addBtn(sci1[c], 1, c);
        }
        rowOff = 2;
    }

    const QList<QStringList> rows = {
        {"C", "\u232B", "x\u02B8", "\u00F7"},
        {"7", "8", "9", "\u00D7"},
        {"4", "5", "6", "-"},
        {"1", "2", "3", "+"},
        {"0", ".", "=", ""}
    };
    for (int r = 0; r < rows.size(); ++r) {
        for (int c = 0; c < 4; ++c) {
            if (!rows[r][c].isEmpty())
                addBtn(rows[r][c], r + rowOff, c, rows[r][c] == "=" ? "eqBtn" : QString());
        }
    }
    vl->addLayout(grid, 1);
    return w;
}

QWidget *CalculatorAppV2::buildProgrammerPage()
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setSpacing(10);

    auto *in = new QLineEdit("255", w);
    in->setPlaceholderText("Typ decimaal getal (bv. 255) of 0xFF...");
    auto *hexLbl = new QLabel("HEX:  FF", w);
    auto *decLbl = new QLabel("DEC:  255", w);
    auto *octLbl = new QLabel("OCT:  377", w);
    auto *binLbl = new QLabel("BIN:  1111 1111", w);
    for (auto *l : {hexLbl, decLbl, octLbl, binLbl})
        l->setStyleSheet("font-family: monospace; font-size: 14px; font-weight: bold; padding: 6px; border-radius: 6px;");

    auto updateBases = [hexLbl, decLbl, octLbl, binLbl](const QString &txt) {
        bool ok = false;
        const QString s = txt.trimmed();
        qint64 val = s.startsWith("0x", Qt::CaseInsensitive) ? s.mid(2).toLongLong(&ok, 16)
                   : (s.startsWith("0b", Qt::CaseInsensitive) ? s.mid(2).toLongLong(&ok, 2)
                                                              : s.toLongLong(&ok, 10));
        if (!ok) return;
        hexLbl->setText("HEX:  " + QString::number(val, 16).toUpper());
        decLbl->setText("DEC:  " + QString::number(val, 10));
        octLbl->setText("OCT:  " + QString::number(val, 8));
        binLbl->setText("BIN:  " + QString::number(val, 2));
    };
    connect(in, &QLineEdit::textChanged, w, updateBases);

    auto *bitRow = new QHBoxLayout();
    for (const QString &op : QStringList{"<< 1", ">> 1", "NOT", "0xFF"}) {
        auto *b = new QPushButton(op, w);
        connect(b, &QPushButton::clicked, w, [in, op] {
            qint64 v = in->text().trimmed().toLongLong();
            if (op == "<< 1") v <<= 1;
            else if (op == ">> 1") v >>= 1;
            else if (op == "NOT") v = ~v;
            else if (op == "0xFF") v = 255;
            in->setText(QString::number(v));
        });
        bitRow->addWidget(b);
    }

    vl->addWidget(new QLabel("<b>Programmeur-invoer</b>", w));
    vl->addWidget(in);
    vl->addLayout(bitRow);
    vl->addWidget(hexLbl);
    vl->addWidget(decLbl);
    vl->addWidget(octLbl);
    vl->addWidget(binLbl);
    vl->addStretch();
    return w;
}

QWidget *CalculatorAppV2::buildConverterPage()
{
    auto *w = new QWidget(this);
    auto *vl = new QVBoxLayout(w);
    vl->setSpacing(10);

    vl->addWidget(new QLabel("<b>Eenheden omrekenen</b>", w));
    auto *cat = new QComboBox(w);
    cat->addItems({"Kilometer \u2192 Mijl", "Celsius \u2192 Fahrenheit", "Kilogram \u2192 Pond (lbs)", "Megabyte \u2192 Gigabyte", "EUR \u2192 USD (indicatief)"});
    auto *val = new QDoubleSpinBox(w);
    val->setRange(-1e9, 1e9);
    val->setValue(100.0);
    auto *resLbl = new QLabel("= 62,14 mijl", w);
    resLbl->setStyleSheet("font-size: 18px; font-weight: bold; color: #0067c0;");

    auto recalc = [cat, val, resLbl] {
        const double v = val->value();
        switch (cat->currentIndex()) {
        case 0: resLbl->setText(QString("= %1 mijl").arg(v * 0.621371, 0, 'f', 2)); break;
        case 1: resLbl->setText(QString("= %1 °F").arg(v * 9.0 / 5.0 + 32.0, 0, 'f', 1)); break;
        case 2: resLbl->setText(QString("= %1 lbs").arg(v * 2.20462, 0, 'f', 2)); break;
        case 3: resLbl->setText(QString("= %1 GB").arg(v / 1024.0, 0, 'f', 3)); break;
        default: resLbl->setText(QString("= %1 USD").arg(v * 1.09, 0, 'f', 2)); break;
        }
    };
    connect(cat, QOverload<int>::of(&QComboBox::currentIndexChanged), w, recalc);
    connect(val, QOverload<double>::of(&QDoubleSpinBox::valueChanged), w, recalc);
    vl->addWidget(cat);
    vl->addWidget(val);
    vl->addWidget(resLbl);

    vl->addSpacing(12);
    vl->addWidget(new QLabel("<b>Datumberekening (dagen tussen datums)</b>", w));
    auto *d1 = new QDateEdit(QDate::currentDate(), w);
    auto *d2 = new QDateEdit(QDate::currentDate().addDays(30), w);
    d1->setCalendarPopup(true);
    d2->setCalendarPopup(true);
    auto *dRes = new QLabel("Verschil: 30 dagen", w);
    dRes->setStyleSheet("font-size: 14px; font-weight: bold;");
    auto calcDate = [d1, d2, dRes] {
        const qint64 days = qAbs(d1->date().daysTo(d2->date()));
        dRes->setText(QString("Verschil: %1 dagen (%2 weken)").arg(days).arg(days / 7.0, 0, 'f', 1));
    };
    connect(d1, &QDateEdit::dateChanged, w, calcDate);
    connect(d2, &QDateEdit::dateChanged, w, calcDate);
    vl->addWidget(d1);
    vl->addWidget(d2);
    vl->addWidget(dRes);
    vl->addStretch();
    return w;
}

void CalculatorAppV2::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? "CalculatorAppV2 { background: #1e1e22; color: #f3f3f3; }"
          "QLabel#calcDisp { background: #141418; color: #ffffff; font-size: 28px; font-weight: bold; padding: 12px; border-radius: 8px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #3f3f48; border-radius: 6px; font-size: 15px; }"
          "QPushButton:hover { background: #3b3b44; }"
          "QPushButton#eqBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
          "QComboBox, QLineEdit, QDoubleSpinBox, QDateEdit { background: #26262c; color: #f3f3f3; border: 1px solid #3f3f48; border-radius: 6px; padding: 6px; }"
        : "CalculatorAppV2 { background: #f3f4f6; color: #1a1a1a; }"
          "QLabel#calcDisp { background: #ffffff; color: #1a1a1a; font-size: 28px; font-weight: bold; padding: 12px; border: 1px solid #e2e4e9; border-radius: 8px; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; font-size: 15px; }"
          "QPushButton:hover { background: #eef1f5; }"
          "QPushButton#eqBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
          "QComboBox, QLineEdit, QDoubleSpinBox, QDateEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px; }");
}

// ============================================================================
// 5. StickyNotesApp (Windows 11 Plaknotities persisted in QSettings)
// ============================================================================
StickyNotesApp::StickyNotesApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Plaknotities");
    resize(440, 540);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    auto *hdr = new QHBoxLayout();
    auto *ttl = new QLabel("<b style='font-size:16px;'>Plaknotities</b>", this);
    auto *addBtn = new QPushButton("+ Nieuwe notitie", this);
    addBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 12px; font-size: 12px; font-weight: bold; }");
    hdr->addWidget(ttl);
    hdr->addStretch();
    hdr->addWidget(addBtn);
    vl->addLayout(hdr);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_notesBox = new QWidget(scroll);
    auto *nvl = new QVBoxLayout(m_notesBox);
    nvl->setContentsMargins(0, 0, 0, 0);
    nvl->setSpacing(10);
    nvl->addStretch();
    scroll->setWidget(m_notesBox);
    vl->addWidget(scroll, 1);

    static const QStringList colors = {"#fef08a", "#bae6fd", "#bbf7d0", "#fbcfe8", "#e9d5ff"};
    connect(addBtn, &QPushButton::clicked, this, [this] {
        static int ci = 0;
        addNoteCard("", colors[ci++ % colors.size()], true);
    });

    const QByteArray raw = QSettings("Arento", "ArentoOS").value("stickyNotes/json").toByteArray();
    const auto arr = QJsonDocument::fromJson(raw).array();
    if (arr.isEmpty()) {
        addNoteCard("Welkom bij Plaknotities!\nAl je notities worden automatisch bewaard.", "#fef08a", false);
        addNoteCard("Tip: druk op Win + Shift + S voor het nieuwe Knipprogramma.", "#bae6fd", false);
    } else {
        for (const auto &v : arr) {
            const auto o = v.toObject();
            addNoteCard(o["text"].toString(), o["color"].toString("#fef08a"), false);
        }
    }
    setDarkTheme(false);
}

void StickyNotesApp::addNoteCard(const QString &text, const QString &colorHex, bool save)
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_notesBox->layout());
    if (!vl) return;
    auto *card = new QWidget(m_notesBox);
    card->setProperty("noteColor", colorHex);
    card->setStyleSheet(QString("QWidget { background: %1; border-radius: 10px; color: #18181b; }").arg(colorHex));
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(10, 8, 10, 10);
    cl->setSpacing(4);

    auto *top = new QHBoxLayout();
    top->addStretch();
    auto *del = new QPushButton("\u2715", card);
    del->setFixedSize(22, 22);
    del->setStyleSheet("QPushButton { background: transparent; border: none; color: #3f3f46; font-weight: bold; }");
    connect(del, &QPushButton::clicked, this, [this, card] {
        card->deleteLater();
        QTimer::singleShot(20, this, &StickyNotesApp::saveAllNotes);
    });
    top->addWidget(del);

    auto *ed = new QPlainTextEdit(text, card);
    ed->setPlaceholderText("Typ een notitie...");
    ed->setFixedHeight(96);
    ed->setStyleSheet("QPlainTextEdit { background: transparent; color: #18181b; border: none; font-size: 13px; }");
    connect(ed, &QPlainTextEdit::textChanged, this, &StickyNotesApp::saveAllNotes);

    cl->addLayout(top);
    cl->addWidget(ed);
    vl->insertWidget(0, card);
    if (save) saveAllNotes();
}

void StickyNotesApp::saveAllNotes()
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_notesBox->layout());
    if (!vl) return;
    QJsonArray arr;
    for (int i = 0; i < vl->count(); ++i) {
        if (auto *card = vl->itemAt(i)->widget()) {
            if (auto *ed = card->findChild<QPlainTextEdit *>()) {
                QJsonObject o;
                o["text"] = ed->toPlainText();
                const QString col = card->property("noteColor").toString();
                o["color"] = col.isEmpty() ? "#fef08a" : col;
                arr.append(o);
            }
        }
    }
    QSettings("Arento", "ArentoOS").setValue("stickyNotes/json", QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void StickyNotesApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark ? "StickyNotesApp { background: #1c1c20; color: #f3f3f3; } QScrollArea { background: transparent; }"
                       : "StickyNotesApp { background: #f3f4f6; color: #1a1a1a; } QScrollArea { background: transparent; }");
}

// ============================================================================
// 6. SoundRecorderApp (Geluidsrecorder met live waveform visualizer)
// ============================================================================
class SoundRecorderApp::WaveWidget : public QWidget
{
public:
    explicit WaveWidget(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(84); }
    void setRecording(bool on) { m_rec = on; if (!on) m_bars.clear(); update(); }
    void pulse()
    {
        m_phase += 0.45;
        m_bars.append(0.25 + 0.65 * qAbs(std::sin(m_phase) * std::cos(m_phase * 0.37)));
        if (m_bars.size() > 44) m_bars.removeFirst();
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(0, 103, 192, 18));
        if (m_bars.isEmpty()) {
            p.setPen(QColor("#71717a"));
            p.drawText(rect(), Qt::AlignCenter, "Klik op 'Opnemen' om audio op te nemen via je microfoon.");
            return;
        }
        p.setPen(Qt::NoPen);
        p.setBrush(m_rec ? QColor("#dc2626") : QColor("#0067c0"));
        const qreal bw = qMax(4.0, (width() - 24.0) / 48.0);
        for (int i = 0; i < m_bars.size(); ++i) {
            const qreal h = m_bars[i] * (height() - 18);
            p.drawRoundedRect(QRectF(12 + i * (bw + 3), (height() - h) / 2.0, bw, h), 2, 2);
        }
    }
private:
    bool m_rec = false;
    double m_phase = 0.0;
    QVector<double> m_bars;
};

SoundRecorderApp::SoundRecorderApp(QWidget *parent)
    : QWidget(parent)
    , m_tick(new QTimer(this))
{
    setWindowTitle("Geluidsrecorder");
    resize(560, 440);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(12);

    vl->addWidget(new QLabel("<b style='font-size:18px;'>Geluidsrecorder</b>", this));
    m_wave = new WaveWidget(this);
    m_timerLbl = new QLabel("00:00", this);
    m_timerLbl->setAlignment(Qt::AlignCenter);
    m_timerLbl->setStyleSheet("font-size: 28px; font-weight: bold;");

    m_recBtn = new QPushButton("\u23FA  Opnemen", this);
    m_recBtn->setFixedHeight(42);
    m_recBtn->setStyleSheet("QPushButton { background: #dc2626; color: white; border: none; border-radius: 21px; font-size: 14px; font-weight: bold; padding: 0 24px; }");
    connect(m_recBtn, &QPushButton::clicked, this, &SoundRecorderApp::toggleRecording);

    vl->addWidget(m_wave);
    vl->addWidget(m_timerLbl);
    vl->addWidget(m_recBtn, 0, Qt::AlignHCenter);

    vl->addWidget(new QLabel("<b>Opnames</b> (dubbelklik om af te spelen)", this));
    m_list = new QListWidget(this);
    connect(m_list, &QListWidget::itemDoubleClicked, this, [](QListWidgetItem *it) {
        const QString p = it->data(Qt::UserRole).toString();
        if (!p.isEmpty()) QProcess::startDetached("xdg-open", {p});
    });
    vl->addWidget(m_list, 1);

    connect(m_tick, &QTimer::timeout, this, [this] {
        ++m_seconds;
        m_timerLbl->setText(QString("%1:%2").arg(m_seconds / 60, 2, 10, QChar('0')).arg(m_seconds % 60, 2, 10, QChar('0')));
        m_wave->pulse();
    });
    refreshRecordings();
    setDarkTheme(false);
}

SoundRecorderApp::~SoundRecorderApp()
{
    if (m_proc) { m_proc->terminate(); m_proc->waitForFinished(500); }
}

void SoundRecorderApp::toggleRecording()
{
    if (m_proc) {
        m_tick->stop();
        m_proc->terminate();
        m_proc->waitForFinished(1500);
        m_proc->deleteLater();
        m_proc = nullptr;
        m_wave->setRecording(false);
        m_recBtn->setText("\u23FA  Opnemen");
        refreshRecordings();
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Opnames";
    QDir().mkpath(dir);
    m_currentFile = QDir(dir).filePath("Opname_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".wav");
    m_proc = new QProcess(this);
    if (!QStandardPaths::findExecutable("pw-record").isEmpty())
        m_proc->start("pw-record", {m_currentFile});
    else
        m_proc->start("arecord", {"-f", "cd", m_currentFile});
    m_seconds = 0;
    m_timerLbl->setText("00:00");
    m_wave->setRecording(true);
    m_recBtn->setText("\u23F9  Stoppen");
    m_tick->start(1000);
}

void SoundRecorderApp::refreshRecordings()
{
    m_list->clear();
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + "/Opnames";
    for (const QFileInfo &fi : QDir(dir).entryInfoList({"*.wav", "*.mp3", "*.flac"}, QDir::Files, QDir::Time)) {
        auto *it = new QListWidgetItem(QString("%1  (%2 KB)").arg(fi.fileName()).arg(qMax<qint64>(1, fi.size() / 1024)), m_list);
        it->setData(Qt::UserRole, fi.absoluteFilePath());
    }
}

void SoundRecorderApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark ? "SoundRecorderApp { background: #191919; color: #f3f3f3; } QListWidget { background: #222226; color: #f3f3f3; border: 1px solid #383840; border-radius: 8px; }"
                       : "SoundRecorderApp { background: #ffffff; color: #1a1a1a; } QListWidget { background: #f8f9fb; color: #1a1a1a; border: 1px solid #e5e7eb; border-radius: 8px; }");
}

// ============================================================================
// 7. DiskManagerApp (Schijfbeheer: lsblk partities + USB formatteren)
// ============================================================================
DiskManagerApp::DiskManagerApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Schijfbeheer");
    resize(780, 520);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 14);
    vl->setSpacing(12);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:18px;'>Schijfbeheer</b>", this));
    hdr->addStretch();
    auto *refBtn = new QPushButton("Vernieuwen", this);
    connect(refBtn, &QPushButton::clicked, this, &DiskManagerApp::refreshDisks);
    hdr->addWidget(refBtn);
    vl->addLayout(hdr);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_listBox = new QWidget(scroll);
    auto *lvl = new QVBoxLayout(m_listBox);
    lvl->setContentsMargins(0, 0, 0, 0);
    lvl->setSpacing(10);
    scroll->setWidget(m_listBox);
    vl->addWidget(scroll, 1);

    m_status = new QLabel("Schijven geladen via lsblk.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    refreshDisks();
    setDarkTheme(false);
}

void DiskManagerApp::refreshDisks()
{
    auto *vl = qobject_cast<QVBoxLayout *>(m_listBox->layout());
    if (!vl) return;
    while (QLayoutItem *it = vl->takeAt(0)) {
        if (it->widget()) it->widget()->deleteLater();
        delete it;
    }

    QProcess p;
    p.start("lsblk", {"-J", "-o", "NAME,SIZE,FSTYPE,MOUNTPOINT,MODEL,TYPE"});
    if (p.waitForFinished(2500)) {
        const auto doc = QJsonDocument::fromJson(p.readAllStandardOutput());
        const auto devs = doc.object().value("blockdevices").toArray();
        for (const auto &dv : devs) {
            const auto d = dv.toObject();
            if (d["type"].toString() == "loop") continue;
            auto *card = new QWidget(m_listBox);
            card->setObjectName("diskCard");
            auto *cl = new QVBoxLayout(card);
            cl->setContentsMargins(14, 12, 14, 12);
            cl->setSpacing(6);

            const QString model = d["model"].toString().trimmed();
            cl->addWidget(new QLabel(QString("<b>/dev/%1</b>  •  %2  %3")
                .arg(d["name"].toString(), d["size"].toString(), model.isEmpty() ? "" : "(" + model + ")"), card));

            auto *partRow = new QHBoxLayout();
            partRow->setSpacing(6);
            const auto children = d["children"].toArray();
            if (children.isEmpty()) {
                auto *b = new QLabel(QString("Niet-gepartitioneerd / %1").arg(d["size"].toString()), card);
                b->setStyleSheet("background: rgba(128,128,128,28); padding: 8px 12px; border-radius: 6px; font-size: 11px;");
                partRow->addWidget(b, 1);
            } else {
                for (const auto &cv : children) {
                    const auto c = cv.toObject();
                    const QString mnt = c["mountpoint"].toString();
                    const QString fs = c["fstype"].toString("raw");
                    auto *pb = new QLabel(QString("<b>/dev/%1</b><br>%2 • %3%4")
                        .arg(c["name"].toString(), c["size"].toString(), fs, mnt.isEmpty() ? "" : "<br>" + mnt), card);
                    pb->setStyleSheet(mnt == "/"
                        ? "background: rgba(0,103,192,32); border: 1px solid #0067c0; border-radius: 6px; padding: 8px 10px; font-size: 11px;"
                        : "background: rgba(22,163,74,24); border: 1px solid #16a34a; border-radius: 6px; padding: 8px 10px; font-size: 11px;");
                    partRow->addWidget(pb, 1);

                    // UDisks2 Safe Eject for removable/non-system partitions
                    if (!mnt.isEmpty() && mnt != "/" && !mnt.startsWith("/boot")) {
                        const QString devPath = "/dev/" + c["name"].toString();
                        auto *ejBtn = new QPushButton("Uitwerpen", card);
                        ejBtn->setFocusPolicy(Qt::NoFocus);
                        connect(ejBtn, &QPushButton::clicked, this, [this, devPath] {
                            QProcess::startDetached("udisksctl", {"unmount", "-b", devPath});
                            m_status->setText("Veilig ontkoppeld via UDisks2: " + devPath);
                        });
                        partRow->addWidget(ejBtn);
                    }
                }
            }
            cl->addLayout(partRow);
            vl->addWidget(card);
        }
    }
    vl->addStretch();
}

void DiskManagerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark
        ? "DiskManagerApp { background: #191919; color: #f3f3f3; } QWidget#diskCard { background: #242428; border: 1px solid #383840; border-radius: 10px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #40404a; border-radius: 6px; padding: 6px 12px; }"
        : "DiskManagerApp { background: #f3f4f6; color: #1a1a1a; } QWidget#diskCard { background: #ffffff; border: 1px solid #e2e4e9; border-radius: 10px; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; }");
}

// ============================================================================
// 8. ArentoTerminalApp (Windows Terminal-style Tabbed Terminal)
// ============================================================================
ArentoTerminalApp::ArentoTerminalApp(const QString &startDir, QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Terminal");
    resize(840, 520);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *bar = new QWidget(this);
    bar->setFixedHeight(36);
    bar->setStyleSheet("background: #18181b; border-bottom: 1px solid #2d2d34;");
    auto *hl = new QHBoxLayout(bar);
    hl->setContentsMargins(10, 4, 10, 4);
    auto *newBash = new QPushButton("+ Bash-tab", bar);
    auto *newDistrobox = new QPushButton("+ Distrobox (Container)", bar);
    auto *extTerm = new QPushButton("Volledige X11-terminal", bar);
    for (auto *b : {newBash, newDistrobox, extTerm}) {
        b->setFocusPolicy(Qt::NoFocus);
        b->setStyleSheet("QPushButton { background: #27272a; color: #f4f4f5; border: 1px solid #3f3f46; border-radius: 5px; padding: 3px 10px; font-size: 11px; }"
                         "QPushButton:hover { background: #3f3f46; }");
    }
    connect(newDistrobox, &QPushButton::clicked, this, [] {
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", "if command -v distrobox >/dev/null 2>&1; then distrobox enter || distrobox list; else echo 'Installeer distrobox (WSL-equivalent): sudo apt install distrobox'; fi; read -p 'Druk op Enter...'"});
    });
    hl->addWidget(newBash);
    hl->addWidget(newDistrobox);
    hl->addStretch();
    hl->addWidget(extTerm);

    m_tabs = new QTabWidget(this);
    m_tabs->setTabsClosable(true);
    m_tabs->setDocumentMode(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int idx) {
        if (m_tabs->count() > 1) { m_tabs->widget(idx)->deleteLater(); m_tabs->removeTab(idx); }
    });

    vl->addWidget(bar);
    vl->addWidget(m_tabs, 1);

    const QString initDir = startDir.isEmpty() ? QDir::homePath() : startDir;
    connect(newBash, &QPushButton::clicked, this, [this, initDir] { addTerminalTab("Bash", initDir); });
    connect(extTerm, &QPushButton::clicked, this, [initDir] {
        QProcess::startDetached("x-terminal-emulator", {"--working-directory", initDir});
    });

    addTerminalTab("Bash", initDir);
    setDarkTheme(true);
}

void ArentoTerminalApp::addTerminalTab(const QString &profile, const QString &dir)
{
    auto *w = new QWidget(m_tabs);
    auto *vl = new QVBoxLayout(w);
    vl->setContentsMargins(0, 0, 0, 0);
    vl->setSpacing(0);

    auto *out = new QPlainTextEdit(w);
    out->setReadOnly(true);
    out->setStyleSheet("QPlainTextEdit { background: #0c0c0e; color: #e4e4e7; font-family: monospace; font-size: 13px; border: none; padding: 10px; }");
    out->appendPlainText(QString("Arento Terminal [%1] — %2\nTyp een commando en druk op Enter (bv. ls, uname -a, free -h).\n").arg(profile, dir));

    auto *cwd = new QString(dir);
    auto *inRow = new QWidget(w);
    inRow->setStyleSheet("background: #141418; border-top: 1px solid #27272a;");
    auto *ihl = new QHBoxLayout(inRow);
    ihl->setContentsMargins(10, 6, 10, 6);
    auto *prompt = new QLabel(QString("<b style='color:#60cdff;'>%1 $</b>").arg(QFileInfo(*cwd).fileName()), inRow);
    auto *cmdIn = new QLineEdit(inRow);
    cmdIn->setStyleSheet("QLineEdit { background: transparent; color: #ffffff; border: none; font-family: monospace; font-size: 13px; }");
    ihl->addWidget(prompt);
    ihl->addWidget(cmdIn, 1);

    connect(cmdIn, &QLineEdit::returnPressed, w, [out, cmdIn, prompt, cwd] {
        const QString cmd = cmdIn->text().trimmed();
        cmdIn->clear();
        if (cmd.isEmpty()) return;
        out->appendPlainText(QString("$ %1").arg(cmd));
        if (cmd == "clear") { out->clear(); return; }
        if (cmd.startsWith("cd ")) {
            QDir d(*cwd);
            if (d.cd(cmd.mid(3).trimmed())) {
                *cwd = d.canonicalPath();
                prompt->setText(QString("<b style='color:#60cdff;'>%1 $</b>").arg(QFileInfo(*cwd).fileName()));
            } else {
                out->appendPlainText("cd: map niet gevonden");
            }
            return;
        }
        auto *proc = new QProcess(out);
        proc->setWorkingDirectory(*cwd);
        proc->setProcessChannelMode(QProcess::MergedChannels);
        QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), out, [out, proc] {
            QString txt = QString::fromUtf8(proc->readAllStandardOutput());
            txt.remove(QRegularExpression("\x1B\\[[0-9;]*[mK]"));
            if (!txt.isEmpty()) out->appendPlainText(txt.trimmed());
            proc->deleteLater();
        });
        proc->start("/bin/bash", {"-c", cmd});
    });

    vl->addWidget(out, 1);
    vl->addWidget(inRow);
    const int idx = m_tabs->addTab(w, profile);
    m_tabs->setCurrentIndex(idx);
    cmdIn->setFocus();
}

void ArentoTerminalApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet("ArentoTerminalApp { background: #0c0c0e; }");
}

// ============================================================================
// 9. CameraApp (V4L2 Webcam detection & Snapshot)
// ============================================================================
CameraApp::CameraApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Camera");
    resize(640, 480);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    m_devCombo = new QComboBox(this);
    auto *snapBtn = new QPushButton("\U0001F4F7 Foto maken", this);
    snapBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 6px 14px; font-weight: bold; }");
    connect(snapBtn, &QPushButton::clicked, this, &CameraApp::capturePhoto);
    top->addWidget(new QLabel("<b>Camera:</b>", this));
    top->addWidget(m_devCombo, 1);
    top->addWidget(snapBtn);

    m_preview = new QLabel("Geen camera gedetecteerd (/dev/video*).\nSluit een USB-webcam aan in VirtualBox om foto's te maken.", this);
    m_preview->setAlignment(Qt::AlignCenter);
    m_preview->setStyleSheet("background: #141418; color: #a1a1aa; border-radius: 10px; font-size: 13px;");
    m_status = new QLabel("", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");

    vl->addLayout(top);
    vl->addWidget(m_preview, 1);
    vl->addWidget(m_status);

    detectCameras();
    setDarkTheme(false);
}

void CameraApp::detectCameras()
{
    m_devCombo->clear();
    const auto devs = QDir("/dev").entryList({"video*"}, QDir::System | QDir::Readable);
    for (const QString &d : devs)
        m_devCombo->addItem("/dev/" + d);
    if (m_devCombo->count() == 0)
        m_devCombo->addItem("Geen webcam aangesloten");
    else
        m_preview->setText("Webcam gereed (" + m_devCombo->currentText() + "). Klik op 'Foto maken'.");
}

void CameraApp::capturePhoto()
{
    if (!QSettings("Arento", "ArentoOS").value("privacy/camera", true).toBool()) {
        m_status->setText("Cameratoegang is uitgeschakeld in Instellingen > Privacy en beveiliging.");
        return;
    }
    const QString dev = m_devCombo->currentText();
    if (!dev.startsWith("/dev/video")) {
        m_status->setText("Geen actieve webcam gevonden.");
        return;
    }
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QDir().mkpath(dir);
    const QString out = QDir(dir).filePath("Camera_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".jpg");
    QProcess p;
    p.start("ffmpeg", {"-y", "-f", "v4l2", "-i", dev, "-frames:v", "1", out});
    if (p.waitForFinished(4000) && QFile::exists(out)) {
        QPixmap pm(out);
        m_preview->setPixmap(pm.scaled(m_preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        m_status->setText("Foto opgeslagen: " + out);
    } else {
        m_status->setText("Opname mislukt (controleer ffmpeg & webcam-rechten).");
    }
}

void CameraApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    setStyleSheet(dark ? "CameraApp { background: #191919; color: #f3f3f3; }"
                       : "CameraApp { background: #ffffff; color: #1a1a1a; }");
}
