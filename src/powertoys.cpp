#include "powertoys.h"
#include "icons.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QScrollArea>
#include <QTableWidget>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QSpinBox>
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QDir>
#include <QRegularExpression>
#include <QProcess>
#include <QMessageBox>
#include <QImageReader>
#include <QTimer>

// ============================================================================
// 1. ColorPickerLens + ColorPickerDialog (Win + Shift + C)
// ============================================================================
ColorPickerLens::ColorPickerLens(const QPixmap &screenShot, QWidget *parent)
    : QWidget(parent), m_shot(screenShot), m_img(screenShot.toImage())
{
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    m_pos = QCursor::pos();
}

void ColorPickerLens::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawPixmap(0, 0, m_shot);

    if (m_img.width() <= 0 || m_img.height() <= 0)
        return;
    const QPoint pt = mapFromGlobal(QCursor::pos());
    const int px = qBound(0, pt.x(), m_img.width() - 1);
    const int py = qBound(0, pt.y(), m_img.height() - 1);
    const QColor c = m_img.pixelColor(px, py);

    // Draw floating color tooltip next to cursor
    int bx = pt.x() + 20;
    int by = pt.y() + 20;
    if (bx + 190 > width()) bx = pt.x() - 205;
    if (by + 74 > height()) by = pt.y() - 88;

    p.setRenderHint(QPainter::Antialiasing, true);
    p.setBrush(QColor(24, 27, 34, 240));
    p.setPen(QPen(QColor(96, 165, 250), 1.5));
    p.drawRoundedRect(QRect(bx, by, 188, 68), 10, 10);

    // Color swatch
    p.setBrush(c);
    p.setPen(QPen(Qt::white, 1.5));
    p.drawRoundedRect(QRect(bx + 10, by + 12, 44, 44), 8, 8);

    // HEX + RGB text
    p.setPen(Qt::white);
    QFont f = font();
    f.setBold(true);
    f.setPointSize(11);
    p.setFont(f);
    p.drawText(QRect(bx + 62, by + 10, 120, 22), Qt::AlignVCenter | Qt::AlignLeft, c.name().toUpper());

    f.setBold(false);
    f.setPointSize(9);
    p.setFont(f);
    p.setPen(QColor("#cbd5e1"));
    p.drawText(QRect(bx + 62, by + 32, 120, 18), Qt::AlignVCenter | Qt::AlignLeft,
               QString("RGB(%1, %2, %3)").arg(c.red()).arg(c.green()).arg(c.blue()));
    p.drawText(QRect(bx + 62, by + 48, 120, 16), Qt::AlignVCenter | Qt::AlignLeft, "Klik om te kiezen");
}

void ColorPickerLens::mouseMoveEvent(QMouseEvent *e)
{
    m_pos = e->pos();
    update();
}

void ColorPickerLens::mousePressEvent(QMouseEvent *e)
{
    if (e->button() == Qt::LeftButton) {
        if (m_img.width() <= 0 || m_img.height() <= 0) {
            emit cancelled();
            return;
        }
        const int px = qBound(0, e->pos().x(), m_img.width() - 1);
        const int py = qBound(0, e->pos().y(), m_img.height() - 1);
        emit colorPicked(m_img.pixelColor(px, py));
    } else {
        emit cancelled();
    }
}

void ColorPickerLens::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) emit cancelled();
}

ColorPickerDialog::ColorPickerDialog(const QImage &screenShot, bool dark, QWidget *parent)
    : QDialog(parent), m_shot(screenShot), m_dark(dark)
{
    setWindowTitle("Kleurkiezer");
    setFixedSize(510, 265);
    setStyleSheet(dark
        ? "QDialog { background:#20232a; color:#f4f4f5; }"
          "QPushButton { background:#2d313d; color:#f8fafc; border:1px solid #3f4656; border-radius:6px; padding:6px 12px; font-size:12px; }"
          "QPushButton:hover { background:#0067c0; }"
        : "QDialog { background:#f3f6fb; color:#18181b; }"
          "QPushButton { background:#ffffff; color:#18181b; border:1px solid #d4d4d8; border-radius:6px; padding:6px 12px; font-size:12px; }"
          "QPushButton:hover { background:#e5f1fb; border-color:#0067c0; }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    m_swatch = new QWidget(this);
    m_swatch->setFixedSize(84, 84);
    top->addWidget(m_swatch);

    auto *info = new QVBoxLayout();
    info->setSpacing(6);

    auto makeCopyRow = [&](const QString &prefix, QLabel *&lblOut) {
        auto *r = new QHBoxLayout();
        lblOut = new QLabel(prefix, this);
        lblOut->setStyleSheet("font-family: monospace; font-size: 13px; font-weight: bold;");
        auto *copyBtn = new QPushButton("Kopiëren", this);
        copyBtn->setFixedWidth(82);
        connect(copyBtn, &QPushButton::clicked, this, [lblOut] {
            QApplication::clipboard()->setText(lblOut->text());
        });
        r->addWidget(lblOut, 1);
        r->addWidget(copyBtn);
        info->addLayout(r);
    };
    makeCopyRow("#0067C0", m_hexLbl);
    makeCopyRow("rgb(0, 103, 192)", m_rgbLbl);
    makeCopyRow("hsl(208, 100%, 38%)", m_hslLbl);
    top->addLayout(info, 1);
    vl->addLayout(top);

    auto *hint = new QLabel("Kies een kleur uit het voorbeeldpalet of klik op 'Van het scherm' om er een op je scherm aan te wijzen.", this);
    hint->setWordWrap(true);
    hint->setStyleSheet("color:#64748b; font-size:11px;");
    vl->addWidget(hint);

    // Quick sample swatches from screenshot
    auto *swRow = new QHBoxLayout();
    const QList<QColor> samples = {
        QColor("#0067C0"), QColor("#0EA5E9"), QColor("#10B981"),
        QColor("#F59E0B"), QColor("#EF4444"), QColor("#8B5CF6"), QColor("#18181B")
    };
    for (const QColor &sc : samples) {
        auto *b = new QPushButton(this);
        b->setFixedSize(28, 28);
        b->setStyleSheet(QString("background:%1; border:2px solid #ffffff; border-radius:14px;").arg(sc.name()));
        connect(b, &QPushButton::clicked, this, [this, sc] { updateColor(sc); });
        swRow->addWidget(b);
    }
    swRow->addStretch();
    if (!m_shot.isNull()) {
        auto *pickBtn = new QPushButton("Van het scherm", this);
        connect(pickBtn, &QPushButton::clicked, this, &ColorPickerDialog::pickFromScreen);
        swRow->addWidget(pickBtn);
    }
    auto *okBtn = new QPushButton("Sluiten", this);
    okBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:7px 16px; font-weight:bold;");
    connect(okBtn, &QPushButton::clicked, this, &QDialog::accept);
    swRow->addWidget(okBtn);
    vl->addLayout(swRow);

    if (!m_shot.isNull())
        updateColor(m_shot.pixelColor(m_shot.width() / 2, m_shot.height() / 2));
    else
        updateColor(QColor("#0067C0"));
}

void ColorPickerDialog::pickFromScreen()
{
    auto *lens = new ColorPickerLens(QPixmap::fromImage(m_shot));
    lens->setAttribute(Qt::WA_DeleteOnClose);
    const auto done = [this, lens] {
        lens->close();
        show();
        raise();
        activateWindow();
    };
    connect(this, &QObject::destroyed, lens, &QWidget::close);
    connect(lens, &ColorPickerLens::cancelled, this, done);
    connect(lens, &ColorPickerLens::colorPicked, this, [this, done](const QColor &c) {
        updateColor(c);
        done();
    });
    hide();
    lens->showFullScreen();
    lens->activateWindow();
}

void ColorPickerDialog::updateColor(const QColor &c)
{
    m_hex = c.name().toUpper();
    m_swatch->setStyleSheet(QString("background:%1; border:2px solid #cbd5e1; border-radius:12px;").arg(m_hex));
    m_hexLbl->setText(m_hex);
    m_rgbLbl->setText(QString("rgb(%1, %2, %3)").arg(c.red()).arg(c.green()).arg(c.blue()));
    const int h = qMax(0, c.hslHue());
    const int s = qRound(c.hslSaturation() * 100.0 / 255.0);
    const int l = qRound(c.lightness() * 100.0 / 255.0);
    m_hslLbl->setText(QString("hsl(%1, %2%, %3%)").arg(h).arg(s).arg(l));
    QApplication::clipboard()->setText(m_hex);
}

// ============================================================================
// 2. ImageResizerDialog (PowerToys Afbeeldingen Schalen)
// ============================================================================
ImageResizerDialog::ImageResizerDialog(const QStringList &imagePaths, QWidget *parent)
    : QDialog(parent), m_paths(imagePaths)
{
    setWindowTitle("Afbeeldingen schalen (Arento PowerToys)");
    setFixedSize(440, 290);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(10);

    vl->addWidget(new QLabel(QString("<b style='font-size:15px;'>%1 afbeelding(en) schalen</b><br>"
        "<span style='color:#64748b;font-size:12px;'>Kies een standaardformaat of aangepaste breedte/hoogte.</span>").arg(imagePaths.size()), this));

    auto *preset = new QComboBox(this);
    preset->addItems({
        "Klein — 854 × 480",
        "Middel — 1366 × 768",
        "Groot — 1920 × 1080",
        "Mobiel — 1080 × 1920",
        "Aangepast formaat"
    });
    preset->setCurrentIndex(1);
    vl->addWidget(preset);

    auto *dimRow = new QHBoxLayout();
    auto *wSpin = new QSpinBox(this); wSpin->setRange(16, 8192); wSpin->setValue(1366); wSpin->setSuffix(" px");
    auto *hSpin = new QSpinBox(this); hSpin->setRange(16, 8192); hSpin->setValue(768);  hSpin->setSuffix(" px");
    dimRow->addWidget(new QLabel("Breedte:", this)); dimRow->addWidget(wSpin);
    dimRow->addWidget(new QLabel("Hoogte:", this));  dimRow->addWidget(hSpin);
    vl->addLayout(dimRow);

    connect(preset, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [wSpin, hSpin](int idx) {
        if (idx == 0) { wSpin->setValue(854);  hSpin->setValue(480); }
        else if (idx == 1) { wSpin->setValue(1366); hSpin->setValue(768); }
        else if (idx == 2) { wSpin->setValue(1920); hSpin->setValue(1080); }
        else if (idx == 3) { wSpin->setValue(1080); hSpin->setValue(1920); }
    });

    auto *keepAspect = new QCheckBox("Beeldverhouding behouden (niet vervormen)", this);
    keepAspect->setChecked(true);
    auto *keepOrig = new QCheckBox("Origineel bestand behouden (opslaan als *_resized)", this);
    keepOrig->setChecked(true);
    vl->addWidget(keepAspect);
    vl->addWidget(keepOrig);

    auto *btns = new QHBoxLayout();
    auto *cancelBtn = new QPushButton("Annuleren", this);
    auto *runBtn = new QPushButton("Schalen uitvoeren", this);
    runBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:8px 16px; font-weight:bold;");
    btns->addStretch();
    btns->addWidget(cancelBtn);
    btns->addWidget(runBtn);
    vl->addLayout(btns);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(runBtn, &QPushButton::clicked, this, [this, wSpin, hSpin, keepAspect, keepOrig] {
        int okCount = 0;
        for (const QString &path : m_paths) {
            QImage img(path);
            if (img.isNull()) continue;
            const Qt::AspectRatioMode mode = keepAspect->isChecked() ? Qt::KeepAspectRatio : Qt::IgnoreAspectRatio;
            const QImage scaled = img.scaled(wSpin->value(), hSpin->value(), mode, Qt::SmoothTransformation);
            QFileInfo fi(path);
            QString outPath = path;
            // Without an extension Qt cannot pick the format from the name: use the one it read
            const QByteArray format = QImageReader(path).format();
            const QString dotExt = fi.suffix().isEmpty() ? QString() : "." + fi.suffix();
            if (keepOrig->isChecked()) {
                outPath = fi.absolutePath() + "/" + fi.completeBaseName() + "_resized" + dotExt;
                int seq = 2;
                while (QFileInfo::exists(outPath)) {
                    outPath = fi.absolutePath() + "/" + fi.completeBaseName()
                            + QString("_resized_%1").arg(seq++) + dotExt;
                }
            }
            if (scaled.save(outPath, fi.suffix().isEmpty() && !format.isEmpty() ? format.constData() : nullptr))
                ++okCount;
        }
        QMessageBox::information(this, "Afbeeldingen schalen",
            QString("%1 van %2 afbeelding(en) succesvol geschaald.").arg(okCount).arg(m_paths.size()));
        accept();
    });
}

// ============================================================================
// 3. PowerRenameDialog (PowerToys Batch-Hernoemen)
// ============================================================================
PowerRenameDialog::PowerRenameDialog(const QStringList &filePaths, QWidget *parent)
    : QDialog(parent), m_paths(filePaths)
{
    setWindowTitle("Batch-hernoemen (Arento PowerRename)");
    resize(660, 440);
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    vl->addWidget(new QLabel(QString("<b style='font-size:15px;'>PowerRename — %1 bestand(en)</b>").arg(filePaths.size()), this));

    auto *form = new QGridLayout();
    auto *findEdit = new QLineEdit(this); findEdit->setPlaceholderText("Zoeken naar (tekst of RegEx)...");
    auto *repEdit  = new QLineEdit(this); repEdit->setPlaceholderText("Vervangen door...");
    auto *regexCb  = new QCheckBox("RegEx gebruiken", this);
    auto *numCb    = new QCheckBox("Nummering toevoegen (_01, _02...)", this);
    auto *caseBox  = new QComboBox(this);
    caseBox->addItems({"Hoofdletters ongewijzigd", "alles kleine letters", "ALLES HOOFDLETTERS"});
    form->addWidget(new QLabel("Zoeken:", this), 0, 0);    form->addWidget(findEdit, 0, 1);
    form->addWidget(new QLabel("Vervangen:", this), 1, 0); form->addWidget(repEdit, 1, 1);
    form->addWidget(regexCb, 0, 2);
    form->addWidget(numCb, 1, 2);
    form->addWidget(caseBox, 2, 1, 1, 2);
    vl->addLayout(form);

    auto *table = new QTableWidget(filePaths.size(), 2, this);
    table->setHorizontalHeaderLabels({"Huidige naam", "Nieuwe naam (voorbeeld)"});
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    vl->addWidget(table, 1);

    // A new name must stay a plain file name: "/" would move the file out of its folder
    auto safeName = [](const QString &name) {
        return !name.isEmpty() && !name.contains('/') && name != "." && name != "..";
    };
    auto computeNewName = [findEdit, repEdit, regexCb, numCb, caseBox](const QString &oldPath, int index) -> QString {
        QFileInfo fi(oldPath);
        QString base = fi.completeBaseName();
        const QString ext = fi.suffix();
        const QString f = findEdit->text();
        const QString r = repEdit->text();
        if (!f.isEmpty()) {
            if (regexCb->isChecked()) {
                QRegularExpression re(f);
                if (re.isValid()) base.replace(re, r);
            } else {
                base.replace(f, r, Qt::CaseInsensitive);
            }
        }
        if (caseBox->currentIndex() == 1) base = base.toLower();
        else if (caseBox->currentIndex() == 2) base = base.toUpper();
        if (numCb->isChecked())
            base += QString("_%1").arg(index + 1, 2, 10, QChar('0'));
        return ext.isEmpty() ? base : (base + "." + ext);
    };

    auto updatePreview = [this, table, computeNewName, safeName]() {
        for (int i = 0; i < m_paths.size(); ++i) {
            const QString oldName = QFileInfo(m_paths[i]).fileName();
            const QString newName = computeNewName(m_paths[i], i);
            table->setItem(i, 0, new QTableWidgetItem(oldName));
            auto *ni = new QTableWidgetItem(newName);
            if (!safeName(newName)) ni->setForeground(QColor("#dc2626"));
            else if (newName != oldName) ni->setForeground(QColor("#0067c0"));
            table->setItem(i, 1, ni);
        }
    };
    connect(findEdit, &QLineEdit::textChanged, this, updatePreview);
    connect(repEdit, &QLineEdit::textChanged, this, updatePreview);
    connect(regexCb, &QCheckBox::toggled, this, updatePreview);
    connect(numCb, &QCheckBox::toggled, this, updatePreview);
    connect(caseBox, QOverload<int>::of(&QComboBox::currentIndexChanged), this, updatePreview);
    updatePreview();

    auto *btns = new QHBoxLayout();
    auto *cancelBtn = new QPushButton("Annuleren", this);
    auto *applyBtn = new QPushButton("Hernoemen toepassen", this);
    applyBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:8px 16px; font-weight:bold;");
    btns->addStretch();
    btns->addWidget(cancelBtn);
    btns->addWidget(applyBtn);
    vl->addLayout(btns);

    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(applyBtn, &QPushButton::clicked, this, [this, computeNewName, safeName] {
        int renamed = 0;
        for (int i = 0; i < m_paths.size(); ++i) {
            QFileInfo fi(m_paths[i]);
            const QString newName = computeNewName(m_paths[i], i);
            if (newName != fi.fileName() && safeName(newName)) {
                if (QFile::rename(m_paths[i], fi.absolutePath() + "/" + newName))
                    ++renamed;
            }
        }
        QMessageBox::information(this, "PowerRename", QString("%1 bestand(en) hernoemd.").arg(renamed));
        accept();
    });
}

// ============================================================================
// 4. ClipboardHistoryDialog v2 (Win + V — Tekst + Afbeeldingen + Vastpinnen)
// ============================================================================
ClipboardHistoryDialog::ClipboardHistoryDialog(QList<ClipboardEntry> &entries, bool dark, QWidget *parent)
    : QDialog(parent), m_entries(entries), m_dark(dark)
{
    setWindowTitle("Klembordgeschiedenis");
    setFixedSize(420, 460);
    setStyleSheet(dark
        ? "QDialog { background:#20232a; color:#f4f4f5; }"
          "QWidget#clipCard { background:#2b2f38; border:1px solid #3f4656; border-radius:10px; }"
          "QPushButton { background:#363b47; color:#f8fafc; border:1px solid #475569; border-radius:6px; padding:5px 10px; font-size:12px; }"
          "QPushButton:hover { background:#0067c0; }"
        : "QDialog { background:#f3f6fb; color:#18181b; }"
          "QWidget#clipCard { background:#ffffff; border:1px solid #dcdfe6; border-radius:10px; }"
          "QPushButton { background:#f4f4f5; color:#18181b; border:1px solid #d4d4d8; border-radius:6px; padding:5px 10px; font-size:12px; }"
          "QPushButton:hover { background:#e5f1fb; border-color:#0067c0; }");

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    auto *hdr = new QHBoxLayout();
    hdr->addWidget(new QLabel("<b style='font-size:15px;'>Klembord</b>", this), 1);
    auto *plainBtn = new QPushButton("Platte tekst", this);
    plainBtn->setToolTip("Plak huidige klembordtekst zonder opmaak (Ctrl+Shift+V)");
    auto *clearBtn = new QPushButton("Wissen", this);
    connect(plainBtn, &QPushButton::clicked, this, [this] {
        // Close first: the paste key must reach the window below, not this dialog
        accept();
        QTimer::singleShot(150, [] { PowerToys::pastePlainText(); });
    });
    connect(clearBtn, &QPushButton::clicked, this, [this] {
        QList<ClipboardEntry> kept;
        for (const auto &e : m_entries)
            if (e.pinned) kept.append(e);
        m_entries = kept;
        rebuildList();
    });
    hdr->addWidget(plainBtn);
    hdr->addWidget(clearBtn);
    vl->addLayout(hdr);

    auto *sa = new QScrollArea(this);
    sa->setWidgetResizable(true);
    sa->setFrameShape(QFrame::NoFrame);
    m_listHost = new QWidget(sa);
    sa->setWidget(m_listHost);
    vl->addWidget(sa, 1);

    rebuildList();
}

void ClipboardHistoryDialog::rebuildList()
{
    if (m_listHost->layout()) {
        QLayoutItem *it;
        while ((it = m_listHost->layout()->takeAt(0))) {
            // Defer widget deletion: rebuildList() is called directly from pinBtn's clicked slot.
            if (QWidget *w = it->widget()) {
                w->hide();
                w->deleteLater();
            }
            delete it;
        }
        delete m_listHost->layout();
    }
    auto *vl = new QVBoxLayout(m_listHost);
    vl->setContentsMargins(0, 0, 4, 0);
    vl->setSpacing(8);

    if (m_entries.isEmpty()) {
        auto *empty = new QLabel("Klembordgeschiedenis is leeg.\nKopieer tekst of maak een screenshot (Win+Shift+S).", m_listHost);
        empty->setAlignment(Qt::AlignCenter);
        empty->setStyleSheet("color:#64748b; padding:40px;");
        vl->addWidget(empty);
        vl->addStretch();
        return;
    }

    // Show pinned items first, then recent items
    QList<int> order;
    for (int i = 0; i < m_entries.size(); ++i) if (m_entries[i].pinned) order.append(i);
    for (int i = 0; i < m_entries.size(); ++i) if (!m_entries[i].pinned) order.append(i);

    for (int idx : order) {
        const ClipboardEntry &e = m_entries[idx];
        auto *card = new QWidget(m_listHost);
        card->setObjectName("clipCard");
        auto *hl = new QHBoxLayout(card);
        hl->setContentsMargins(10, 8, 10, 8);
        hl->setSpacing(10);

        if (e.isImage) {
            auto *thumb = new QLabel(card);
            thumb->setPixmap(e.image.scaled(68, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            thumb->setStyleSheet("border:1px solid #cbd5e1; border-radius:4px;");
            hl->addWidget(thumb);
            auto *lbl = new QLabel(QString("<b>Afbeelding / Screenshot</b><br><span style='color:#64748b;font-size:11px;'>%1 × %2 px</span>")
                .arg(e.image.width()).arg(e.image.height()), card);
            hl->addWidget(lbl, 1);
        } else {
            auto *lbl = new QLabel(e.text.left(120).replace('\n', ' '), card);
            lbl->setTextFormat(Qt::PlainText);
            lbl->setWordWrap(true);
            lbl->setStyleSheet("font-size:12px;");
            hl->addWidget(lbl, 1);
        }

        auto *pinBtn = new QPushButton(card);
        pinBtn->setIcon(WinIcons::fluentGlyph(e.pinned ? "close" : "pin", 16, palette().color(QPalette::ButtonText)));
        pinBtn->setAccessibleName(e.pinned ? "Losmaken" : "Vastpinnen");
        pinBtn->setFixedWidth(34);
        pinBtn->setToolTip(e.pinned ? "Losmaken" : "Vastpinnen");
        // Act on the entry this card shows: the history can grow while the dialog is open,
        // which shifts every index
        const ClipboardEntry entry = e;
        connect(pinBtn, &QPushButton::clicked, this, [this, entry] {
            for (ClipboardEntry &cur : m_entries) {
                if (cur.id == entry.id) {
                    cur.pinned = !cur.pinned;
                    break;
                }
            }
            rebuildList();
        });

        auto *useBtn = new QPushButton("Kopieer", card);
        useBtn->setStyleSheet("background:#0067c0; color:white; border:none; border-radius:6px; padding:5px 10px; font-weight:bold;");
        connect(useBtn, &QPushButton::clicked, this, [this, entry] {
            if (entry.isImage) {
                QApplication::clipboard()->setPixmap(entry.image);
                emit entryChosen("Afbeelding teruggezet op klembord.");
            } else {
                QApplication::clipboard()->setText(entry.text);
                emit entryChosen("Tekst teruggezet op klembord.");
            }
            accept();
        });

        hl->addWidget(pinBtn);
        hl->addWidget(useBtn);
        vl->addWidget(card);
    }
    vl->addStretch();
}

// ============================================================================
// 5. PowerToys Helpers (Plain-Text Paste & X11 Always-on-Top)
// ============================================================================
namespace PowerToys {

void pastePlainText()
{
    const QString plain = QApplication::clipboard()->text();
    if (!plain.isEmpty()) {
        QApplication::clipboard()->setText(plain, QClipboard::Clipboard);
        QProcess::startDetached("xdotool", {"key", "--clearmodifiers", "ctrl+v"});
    }
}

bool toggleX11AlwaysOnTop(unsigned long xid)
{
    if (xid == 0) return false;
    const QString hexId = QString("0x%1").arg(xid, 0, 16);
    QProcess::startDetached("wmctrl", {"-i", "-r", hexId, "-b", "toggle,above"});
    return true;
}

} // namespace PowerToys
