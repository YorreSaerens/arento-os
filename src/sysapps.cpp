#include "sysapps.h"
#include "asyncproc.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QTableWidget>
#include <QHeaderView>
#include <QTreeWidget>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QTextEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QDir>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPointer>

// ============================================================================
// EventViewerApp — Windows Logboeken (journalctl)
// ============================================================================
EventViewerApp::EventViewerApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Logboeken");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    // Header & controls
    auto *top = new QHBoxLayout();
    auto *title = new QLabel("<b style='font-size:15px;'>Logboeken</b>  <span style='font-size:11px; color:#71717a;'>Systeemlogboeken</span>", this);
    top->addWidget(title);
    top->addStretch();

    m_levelCombo = new QComboBox(this);
    m_levelCombo->addItems({"Alle niveaus", "Fouten (Kritiek/Fout)", "Waarschuwingen", "Informatie"});
    m_levelCombo->setFixedWidth(175);

    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText("Filter op bron of bericht...");
    m_searchEdit->setFixedWidth(220);

    auto *refreshBtn = new QPushButton("Vernieuwen", this);
    auto *exportBtn = new QPushButton("Exporteren...", this);
    top->addWidget(m_levelCombo);
    top->addWidget(m_searchEdit);
    top->addWidget(refreshBtn);
    top->addWidget(exportBtn);
    vl->addLayout(top);

    auto *split = new QSplitter(Qt::Vertical, this);
    m_table = new QTableWidget(0, 4, split);
    m_table->setHorizontalHeaderLabels({"Niveau", "Datum en tijd", "Bron", "Gebeurtenis-id"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);

    m_detail = new QTextEdit(split);
    m_detail->setReadOnly(true);
    m_detail->setPlaceholderText("Selecteer een logregel om de volledige details te bekijken...");
    m_detail->setMinimumHeight(110);

    split->addWidget(m_table);
    split->addWidget(m_detail);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 1);
    vl->addWidget(split, 1);

    m_status = new QLabel("Logboeken laden...", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(refreshBtn, &QPushButton::clicked, this, &EventViewerApp::refreshLogs);
    connect(exportBtn, &QPushButton::clicked, this, &EventViewerApp::exportLogs);
    connect(m_levelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) { refreshLogs(); });
    connect(m_searchEdit, &QLineEdit::textChanged, this, [this](const QString &) { applyFilter(); });
    connect(m_table, &QTableWidget::currentCellChanged, this,
            [this](int row, int, int, int) { showDetails(row); });

    setDarkTheme(false);
    refreshLogs();
}

void EventViewerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "EventViewerApp { background: #1e1e22; color: #f3f3f3; }"
            "QTableWidget, QTextEdit, QLineEdit, QComboBox { background: #26262c; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 6px; }"
            "QHeaderView::section { background: #2c2c34; color: #e4e4e7; border: none; padding: 5px; }"
            "QPushButton { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    } else {
        setStyleSheet(
            "EventViewerApp { background: #f3f3f6; color: #1a1a1a; }"
            "QTableWidget, QTextEdit, QLineEdit, QComboBox { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; }"
            "QHeaderView::section { background: #ececf0; color: #1a1a1a; border: none; padding: 5px; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    }
}

// The five level names of the Windows Event Viewer, from a syslog priority
QString EventViewerApp::levelName(int priority)
{
    if (priority >= 0 && priority <= 2) return "Kritiek";
    if (priority == 3) return "Fout";
    if (priority == 4) return "Waarschuwing";
    if (priority == 7) return "Uitgebreid";
    return "Informatie";
}

static QString withoutUnitSuffix(const QString &name)
{
    for (const char *suffix : {".service", ".scope"}) {
        if (name.endsWith(QLatin1String(suffix)))
            return name.left(name.size() - int(qstrlen(suffix)));
    }
    return name;
}

static QString knownSourceName(const QString &name)
{
    if (name.startsWith("user@") || name.startsWith("user-runtime-dir@")
        || (name.startsWith("session-") && name.endsWith(".scope")))
        return "Gebruikerssessie";
    const QString n = withoutUnitSuffix(name).toLower();
    if (n == "systemd" || n == "init.scope" || n == "init") return "Service Control Manager";
    if (n == "kernel") return "Kernel";
    if (n == "networkmanager" || n == "wpa_supplicant") return "Netwerk";
    if (n == "pipewire" || n == "pipewire-pulse" || n == "wireplumber") return "Audio";
    if (n == "bluetoothd" || n == "bluetooth") return "Bluetooth";
    if (n == "cups" || n == "cupsd" || n == "cups-browsed") return "Afdrukspooler";
    return QString();
}

// The identifier says who wrote the entry; the unit only counts without one
QString EventViewerApp::friendlySourceName(const QString &identifier, const QString &unit)
{
    const QString name = identifier.isEmpty() ? unit : identifier;
    if (name.isEmpty()) return "Systeem";
    const QString known = knownSourceName(name);
    return known.isEmpty() ? withoutUnitSuffix(name) : known;
}

// A stable number per journal message type; without MESSAGE_ID there is none
QString EventViewerApp::eventIdFromMessageId(const QString &messageId)
{
    if (messageId.isEmpty()) return QString();
    return QString::number(qChecksum(messageId.toLower().toLatin1()));
}

bool EventViewerApp::matchesFilter(const LogRecord &rec, const QString &query)
{
    if (query.isEmpty()) return true;
    for (const QString *field : {&rec.source, &rec.identifier, &rec.unit, &rec.userUnit,
                                 &rec.message, &rec.level, &rec.eventId}) {
        if (field->contains(query, Qt::CaseInsensitive)) return true;
    }
    return false;
}

// Labelled raw journal fields of an entry, only those that are present
static QStringList rawFields(const EventViewerApp::LogRecord &rec)
{
    QStringList out;
    if (!rec.identifier.isEmpty()) out << "SYSLOG_IDENTIFIER: " + rec.identifier;
    if (!rec.unit.isEmpty()) out << "_SYSTEMD_UNIT: " + rec.unit;
    if (!rec.userUnit.isEmpty()) out << "_SYSTEMD_USER_UNIT: " + rec.userUnit;
    if (!rec.messageId.isEmpty()) out << "MESSAGE_ID: " + rec.messageId;
    if (rec.priority >= 0) out << "PRIORITY: " + QString::number(rec.priority);
    return out;
}

QString EventViewerApp::detailText(const LogRecord &rec)
{
    QStringList head = {"Niveau: " + rec.level, "Datum en tijd: " + rec.timestamp, "Bron: " + rec.source};
    if (!rec.eventId.isEmpty()) head << "Gebeurtenis-id: " + rec.eventId;
    QString text = rec.message + "\n\n" + head.join('\n');
    const QStringList raw = rawFields(rec);
    if (!raw.isEmpty()) text += "\n\n" + raw.join('\n');
    return text;
}

QString EventViewerApp::exportLine(const LogRecord &rec)
{
    // concatenated, not arg(): a message may itself contain %1
    QString line = "[" + rec.timestamp + "] [" + rec.level + "] " + rec.source;
    const QStringList raw = rawFields(rec);
    if (!raw.isEmpty()) line += " (" + raw.join(", ") + ")";
    return line + ": " + rec.message + "\n";
}

QList<EventViewerApp::LogRecord> EventViewerApp::parseJournalJsonLines(const QString &ndjson)
{
    QList<LogRecord> out;
    for (const QString &line : ndjson.split('\n', Qt::SkipEmptyParts)) {
        const QJsonDocument doc = QJsonDocument::fromJson(line.toUtf8());
        if (!doc.isObject()) continue;
        const QJsonObject o = doc.object();
        LogRecord rec;
        const qint64 usec = o.value("__REALTIME_TIMESTAMP").toString().toLongLong();
        rec.timestamp = usec > 0
            ? QDateTime::fromMSecsSinceEpoch(usec / 1000).toString("dd-MM-yyyy HH:mm:ss")
            : "--";
        bool hasPrio = false;
        const int prio = o.value("PRIORITY").toString().toInt(&hasPrio);
        rec.priority = hasPrio && prio >= 0 && prio <= 7 ? prio : -1;
        rec.level = levelName(rec.priority);
        rec.identifier = o.value("SYSLOG_IDENTIFIER").toString();
        rec.unit = o.value("_SYSTEMD_UNIT").toString();
        rec.userUnit = o.value("_SYSTEMD_USER_UNIT").toString();
        // the user unit is the more precise one: _SYSTEMD_UNIT is then user@<uid>.service
        rec.source = friendlySourceName(rec.identifier, rec.userUnit.isEmpty() ? rec.unit : rec.userUnit);
        rec.messageId = o.value("MESSAGE_ID").toString();
        rec.eventId = eventIdFromMessageId(rec.messageId);
        const QJsonValue msg = o.value("MESSAGE");
        if (msg.isArray()) {
            // journald writes a message that is not valid UTF-8 as an array of bytes
            QByteArray bytes;
            for (const QJsonValue &b : msg.toArray())
                bytes.append(char(b.toInt()));
            rec.message = QString::fromUtf8(bytes);
        } else {
            rec.message = msg.toString();
        }
        out.append(rec);
    }
    return out;
}

void EventViewerApp::refreshLogs()
{
    m_status->setText("Gebeurtenissen ophalen...");
    QStringList args = {"-n", "200", "-r", "--output=json", "--all", "--no-pager"};
    const int idx = m_levelCombo->currentIndex();
    if (idx == 1) args << "-p" << "err";
    else if (idx == 2) args << "-p" << "warning..warning";
    else if (idx == 3) args << "-p" << "info..notice";

    QPointer<EventViewerApp> self(this);
    const int gen = ++m_refreshGen;
    AsyncProc::run("journalctl", args, this, [self, gen](int, const QString &out, const QString &) {
        if (!self || self->m_refreshGen != gen) return;
        self->m_records = parseJournalJsonLines(out);
        self->applyFilter();
    });
}

void EventViewerApp::applyFilter()
{
    const QString q = m_searchEdit->text().trimmed();
    m_table->setRowCount(0);
    m_detail->clear();
    int shown = 0;
    for (int i = 0; i < m_records.size(); ++i) {
        const LogRecord &r = m_records.at(i);
        if (!matchesFilter(r, q))
            continue;
        const int row = m_table->rowCount();
        m_table->insertRow(row);
        auto *lvlItem = new QTableWidgetItem(r.level);
        lvlItem->setData(Qt::UserRole, i);
        if (r.level == "Fout" || r.level == "Kritiek")
            lvlItem->setForeground(QColor("#ef4444"));
        else if (r.level == "Waarschuwing")
            lvlItem->setForeground(QColor("#f59e0b"));
        m_table->setItem(row, 0, lvlItem);
        m_table->setItem(row, 1, new QTableWidgetItem(r.timestamp));
        m_table->setItem(row, 2, new QTableWidgetItem(r.source));
        m_table->setItem(row, 3, new QTableWidgetItem(r.eventId));
        ++shown;
    }
    // like Windows, the newest event is selected so its message is readable
    if (shown > 0) m_table->setCurrentCell(0, 0);
    m_status->setText(QString("%1 van %2 gebeurtenissen weergegeven").arg(shown).arg(m_records.size()));
}

void EventViewerApp::showDetails(int row)
{
    const QTableWidgetItem *item = row >= 0 ? m_table->item(row, 0) : nullptr;
    if (!item) return;
    const int i = item->data(Qt::UserRole).toInt();
    if (i >= 0 && i < m_records.size())
        m_detail->setPlainText(detailText(m_records.at(i)));
}

void EventViewerApp::exportLogs()
{
    const QString path = QFileDialog::getSaveFileName(this, "Logboek exporteren",
        QDir::homePath() + "/arento-logboek.log", "Logbestanden (*.log *.txt)");
    if (path.isEmpty()) return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        for (const auto &r : m_records)
            f.write(exportLine(r).toUtf8());
        m_status->setText("Geëxporteerd naar " + path);
    }
}

// ============================================================================
// DeviceManagerApp — Windows Apparaatbeheer
// ============================================================================
DeviceManagerApp::DeviceManagerApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Apparaatbeheer");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:15px;'>Apparaatbeheer</b>  <span style='font-size:11px; color:#71717a;'>PCI / USB / Opslag / Invoer</span>", this));
    top->addStretch();

    m_filterEdit = new QLineEdit(this);
    m_filterEdit->setPlaceholderText("Zoek apparaat...");
    m_filterEdit->setFixedWidth(210);
    auto *refBtn = new QPushButton("Zoeken naar gewijzigde apparaten", this);
    top->addWidget(m_filterEdit);
    top->addWidget(refBtn);
    vl->addLayout(top);

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderLabels({"Apparaat", "Status / Details"});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    vl->addWidget(m_tree, 1);

    m_detailLbl = new QLabel("Selecteer een apparaat voor eigenschappen.", this);
    m_detailLbl->setWordWrap(true);
    m_detailLbl->setStyleSheet("font-size: 12px; padding: 6px;");
    vl->addWidget(m_detailLbl);

    m_status = new QLabel("Hardware scannen...", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(refBtn, &QPushButton::clicked, this, &DeviceManagerApp::refreshDevices);
    connect(m_filterEdit, &QLineEdit::textChanged, this, [this](const QString &txt) {
        const QString q = txt.trimmed().toLower();
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto *cat = m_tree->topLevelItem(i);
            bool anyChild = false;
            for (int j = 0; j < cat->childCount(); ++j) {
                auto *ch = cat->child(j);
                const bool vis = q.isEmpty() || ch->text(0).toLower().contains(q) || ch->text(1).toLower().contains(q);
                ch->setHidden(!vis);
                if (vis) anyChild = true;
            }
            cat->setHidden(!q.isEmpty() && !anyChild);
            if (!q.isEmpty() && anyChild) cat->setExpanded(true);
        }
    });
    connect(m_tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *cur, QTreeWidgetItem *) {
        if (!cur || !cur->parent()) {
            m_detailLbl->setText("Selecteer een apparaat voor eigenschappen.");
            return;
        }
        m_detailLbl->setText(QString("<b>%1</b> — Categorie: %2 | %3")
            .arg(cur->text(0).toHtmlEscaped(), cur->parent()->text(0).toHtmlEscaped(), cur->text(1).toHtmlEscaped()));
    });

    setDarkTheme(false);
    refreshDevices();
}

void DeviceManagerApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    if (dark) {
        setStyleSheet(
            "DeviceManagerApp { background: #1e1e22; color: #f3f3f3; }"
            "QTreeWidget, QLineEdit { background: #26262c; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 6px; }"
            "QHeaderView::section { background: #2c2c34; color: #e4e4e7; border: none; padding: 5px; }"
            "QPushButton { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    } else {
        setStyleSheet(
            "DeviceManagerApp { background: #f3f3f6; color: #1a1a1a; }"
            "QTreeWidget, QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; }"
            "QHeaderView::section { background: #ececf0; color: #1a1a1a; border: none; padding: 5px; }"
            "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 5px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }");
    }
}

void DeviceManagerApp::populateCategory(const QString &catName, const QList<QPair<QString, QString>> &items)
{
    if (items.isEmpty()) return;
    QTreeWidgetItem *cat = nullptr;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
        if (m_tree->topLevelItem(i)->text(0) == catName) {
            cat = m_tree->topLevelItem(i);
            break;
        }
    }
    if (!cat) {
        cat = new QTreeWidgetItem(m_tree, {catName, QString("%1 apparaat/apparaten").arg(items.size())});
        QFont f = cat->font(0);
        f.setBold(true);
        cat->setFont(0, f);
    }
    for (const auto &it : items) {
        new QTreeWidgetItem(cat, {it.first, it.second});
    }
    cat->setText(1, QString("%1 apparaat/apparaten").arg(cat->childCount()));
    cat->setExpanded(true);
}

void DeviceManagerApp::refreshDevices()
{
    m_tree->clear();
    m_status->setText("Apparaten scannen...");
    const int gen = ++m_scanGen;

    // 1. Input devices from sysfs (fast local read)
    QList<QPair<QString, QString>> inputs;
    for (const QString &d : QDir("/sys/class/input").entryList({"input*"}, QDir::Dirs)) {
        QFile nf("/sys/class/input/" + d + "/name");
        if (nf.open(QIODevice::ReadOnly)) {
            const QString nm = QString::fromUtf8(nf.readAll()).trimmed();
            if (!nm.isEmpty())
                inputs.append({nm, "Actief (" + d + ")"});
        }
    }
    populateCategory("Invoerapparaten (Toetsenbord / Muis / HID)", inputs);

    QPointer<DeviceManagerApp> self(this);
    // 2. PCI devices via lspci
    AsyncProc::run("lspci", {}, this, [self, gen](int, const QString &out, const QString &) {
        if (!self || self->m_scanGen != gen) return;
        QList<QPair<QString, QString>> gpu, net, audio, other;
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
            const QString slot = ln.section(' ', 0, 0);
            const QString rest = ln.section(' ', 1).trimmed();
            const QString cls  = rest.section(':', 0, 0);
            const QString name = rest.section(':', 1).trimmed();
            if (cls.contains("VGA", Qt::CaseInsensitive) || cls.contains("3D", Qt::CaseInsensitive) || cls.contains("Display", Qt::CaseInsensitive))
                gpu.append({name, "PCI " + slot + " • Actief"});
            else if (cls.contains("Network", Qt::CaseInsensitive) || cls.contains("Ethernet", Qt::CaseInsensitive))
                net.append({name, "PCI " + slot + " • Actief"});
            else if (cls.contains("Audio", Qt::CaseInsensitive) || cls.contains("Multimedia", Qt::CaseInsensitive))
                audio.append({name, "PCI " + slot + " • Actief"});
            else
                other.append({name.isEmpty() ? rest : name, cls + " (" + slot + ")"});
        }
        self->populateCategory("Beeldschermadapters", gpu);
        self->populateCategory("Netwerkadapters", net);
        self->populateCategory("Geluids-, video- en spelcontrollers", audio);
        self->populateCategory("Systeemapparaten (PCI)", other);
        self->m_status->setText("Hardware-scan voltooid.");
    });

    // 3. USB devices via lsusb
    AsyncProc::run("lsusb", {}, this, [self, gen](int, const QString &out, const QString &) {
        if (!self || self->m_scanGen != gen) return;
        QList<QPair<QString, QString>> usb;
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
            const QString id = ln.section("ID ", 1, 1).section(' ', 0, 0);
            const QString nm = ln.section("ID ", 1, 1).section(' ', 1).trimmed();
            usb.append({nm.isEmpty() ? ln : nm, "USB ID " + id});
        }
        self->populateCategory("USB-controllers en apparaten", usb);
    });

    // 4. Storage drives via lsblk
    AsyncProc::run("lsblk", {"-dn", "-o", "NAME,MODEL,SIZE,TYPE"}, this, [self, gen](int, const QString &out, const QString &) {
        if (!self || self->m_scanGen != gen) return;
        QList<QPair<QString, QString>> disks;
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList p = ln.simplified().split(' ');
            if (p.size() >= 3) {
                const QString dev = "/dev/" + p.first();
                const QString size = p.at(p.size() - 2);
                const QString type = p.last();
                disks.append({dev + " (" + type + ")", "Grootte: " + size});
            }
        }
        self->populateCategory("Schijfstations", disks);
    });
}
