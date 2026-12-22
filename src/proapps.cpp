#include "proapps.h"
#include <algorithm>
#include "asyncproc.h"
#include "appconnect.h"
#include "appextras.h"
#include <QDialog>
#include <QDialogButtonBox>
#include "proapps2.h"
#include <QComboBox>
#include <QLocale>
#include <QSplitter>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLineEdit>
#include <QLabel>
#include <QListWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QTextEdit>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QProcess>
#include <QDesktopServices>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QPointer>
#include <QRegularExpression>

static QString proAppQss(const QString &cls, bool dark)
{
    if (dark) {
        return QString(
            "%1 { background: #1c1c20; color: #f3f3f3; }"
            "QListWidget, QTableWidget, QTextEdit, QLineEdit { background: #26262c; color: #f3f3f3; border: 1px solid #3c3c46; border-radius: 6px; padding: 4px; }"
            "QHeaderView::section { background: #2c2c34; color: #e4e4e7; border: none; padding: 5px; }"
            "QPushButton { background: #32323a; color: #f3f3f3; border: 1px solid #454550; border-radius: 6px; padding: 6px 12px; }"
            "QPushButton:hover { background: #0067c0; color: white; }"
            "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }").arg(cls);
    }
    return QString(
        "%1 { background: #f3f3f6; color: #1a1a1a; }"
        "QListWidget, QTableWidget, QTextEdit, QLineEdit { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 4px; }"
        "QHeaderView::section { background: #ececf0; color: #1a1a1a; border: none; padding: 5px; }"
        "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; }"
        "QPushButton:hover { background: #0067c0; color: white; }"
        "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }").arg(cls);
}

// ============================================================================
// 1. WeatherApp
// ============================================================================
WeatherApp::WeatherApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Weer");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:16px;'>Arento Weer</b>", this));
    top->addStretch();
    m_cityEdit = new QLineEdit(QSettings("Arento", "ArentoOS").value("weather/city", "Brussel").toString(), this);
    m_cityEdit->setFixedWidth(180);
    auto *goBtn = new QPushButton("Ophalen", this);
    goBtn->setObjectName("primaryBtn");
    top->addWidget(m_cityEdit);
    top->addWidget(goBtn);
    vl->addLayout(top);

    m_bigTemp = new QLabel("<b style='font-size:36px;'>--°C</b>", this);
    m_details = new QLabel("Weergegevens laden...", this);
    m_details->setWordWrap(true);
    vl->addWidget(m_bigTemp);
    vl->addWidget(m_details);

    vl->addWidget(new QLabel("<b>Meerdaagse voorspelling</b>", this));
    m_daysList = new QListWidget(this);
    vl->addWidget(m_daysList, 1);

    m_status = new QLabel("Bron: wttr.in en open-meteo.com (zonder trackers)", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(goBtn, &QPushButton::clicked, this, &WeatherApp::fetchWeather);
    connect(m_cityEdit, &QLineEdit::returnPressed, this, &WeatherApp::fetchWeather);
    setDarkTheme(false);
    fetchWeather();
}

void WeatherApp::setDarkTheme(bool dark) { m_dark = dark; setStyleSheet(proAppQss("WeatherApp", dark)); }

static QString weatherCodeToDutch(int code)
{
    switch (code) {
    case 113: return "Zonnig";
    case 116: return "Licht bewolkt";
    case 119: case 122: return "Bewolkt";
    case 143: case 248: case 260: return "Mistig";
    case 176: case 353: case 356: case 359: return "Buien";
    case 263: case 266: return "Motregen";
    case 293: case 296: return "Lichte regen";
    case 299: case 302: return "Regen";
    case 305: case 308: return "Zware regen";
    case 185: case 281: case 284: case 311: case 314: return "IJzel";
    case 182: case 317: case 320: case 362: case 365: return "Natte sneeuw";
    case 179: case 227: case 230: case 323: case 326: case 329: case 332: case 335: case 338: case 368: case 371: return "Sneeuw";
    case 350: case 374: case 377: return "Hagel";
    case 200: case 386: case 389: case 392: case 395: return "Onweer";
    default: return {};
    }
}

WeatherApp::ForecastSummary WeatherApp::parseWttrJson(const QByteArray &json)
{
    ForecastSummary fs;
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    const QJsonArray curArr = root.value("current_condition").toArray();
    if (!curArr.isEmpty()) {
        const QJsonObject c = curArr.first().toObject();
        fs.tempC      = c.value("temp_C").toString("--");
        fs.feelsLikeC = c.value("FeelsLikeC").toString("--");
        fs.humidity   = c.value("humidity").toString("--");
        fs.windKmph   = c.value("windspeedKmph").toString("--");
        const QJsonArray desc = c.value("weatherDesc").toArray();
        if (!desc.isEmpty()) fs.condition = desc.first().toObject().value("value").toString();
        // The description is English; the number next to it says the same thing
        const QString dutch = weatherCodeToDutch(c.value("weatherCode").toString().toInt());
        if (!dutch.isEmpty()) fs.condition = dutch;
        bool ok = false;
        const int uv = c.value("uvIndex").toString().toInt(&ok);
        fs.uvIndex = ok ? uv : -1;
    }
    const QJsonObject area = root.value("nearest_area").toArray().first().toObject();
    fs.latitude = area.value("latitude").toString();
    fs.longitude = area.value("longitude").toString();
    for (const auto &v : root.value("weather").toArray()) {
        const QJsonObject d = v.toObject();
        fs.dailyLines << QString("%1   •   Min %2°C / Max %3°C   •   Zonuren: %4u")
            .arg(d.value("date").toString(), d.value("mintempC").toString(),
                 d.value("maxtempC").toString(), d.value("sunHour").toString());
    }
    return fs;
}

void WeatherApp::fetchWeather()
{
    const QString city = m_cityEdit->text().trimmed();
    if (city.isEmpty()) return;
    QSettings("Arento", "ArentoOS").setValue("weather/city", city);
    m_status->setText("Weer ophalen voor " + city + "...");
    QPointer<WeatherApp> self(this);
    AsyncProc::run("curl", {"-fsSL", "--max-time", "10", QString("https://wttr.in/%1?format=j1").arg(QString::fromUtf8(QUrl::toPercentEncoding(city)))},
                   this, [self, city](int code, const QString &out, const QString &) {
        if (!self) return;
        if (code != 0 || out.isEmpty()) {
            self->m_status->setText("Kon weergegevens niet ophalen (controleer internetverbinding).");
            return;
        }
        const auto fs = parseWttrJson(out.toUtf8());
        self->m_bigTemp->setText(QString("<b style='font-size:36px;'>%1°C</b>  <span style='font-size:16px;'>%2</span>").arg(fs.tempC, fs.condition.toHtmlEscaped()));
        const QString details = QString("Gevoelstemperatuur: %1°C  •  Luchtvochtigheid: %2%  •  Wind: %3 km/u").arg(fs.feelsLikeC, fs.humidity, fs.windKmph)
                                + (fs.uvIndex < 0 ? QString() : "  •  " + AppConnect::uvText(fs.uvIndex));
        self->m_details->setText(details);
        bool lat = false, lon = false;
        const double y = fs.latitude.toDouble(&lat), x = fs.longitude.toDouble(&lon);
        if (lat && lon) {
            AsyncProc::run("curl", {"-fsSL", "--proto", "=https", "--max-time", "10",
                                    QString("https://air-quality-api.open-meteo.com/v1/air-quality?latitude=%1&longitude=%2"
                                            "&current=european_aqi,grass_pollen,birch_pollen,alder_pollen,mugwort_pollen").arg(y, 0, 'f', 2).arg(x, 0, 'f', 2)},
                           self, [self, details, city](int airCode, const QString &json, const QString &) {
                const QString air = airCode == 0 ? AppConnect::airQualityText(json.toUtf8()) : QString();
                if (self && !air.isEmpty() && self->m_details->text() == details) // no newer place meanwhile
                    self->m_details->setText(details + "\n" + air);
            });
        }
        self->m_daysList->clear();
        self->m_daysList->addItems(fs.dailyLines);
        self->m_status->setText("Bijgewerkt voor " + city);
    });
}

// ============================================================================
// 2. ContactsApp
// ============================================================================
ContactsApp::ContactsApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Contacten");
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(14, 12, 14, 12);
    outer->setSpacing(14);

    auto *left = new QVBoxLayout();
    m_search = new QLineEdit(this); m_search->setPlaceholderText("Zoek contact...");
    m_list = new QListWidget(this); m_list->setFixedWidth(210);
    auto *delBtn = new QPushButton("Verwijderen", this);
    left->addWidget(m_search);
    left->addWidget(m_list, 1);
    left->addWidget(delBtn);
    outer->addLayout(left);

    auto *right = new QVBoxLayout();
    right->addWidget(new QLabel("<b style='font-size:15px;'>Contactdetails (CardDAV / vCard)</b>", this));
    auto *form = new QFormLayout();
    m_name  = new QLineEdit(this);
    m_email = new QLineEdit(this);
    m_phone = new QLineEdit(this);
    m_notes = new QLineEdit(this);
    form->addRow("Naam:", m_name);
    form->addRow("E-mail:", m_email);
    form->addRow("Telefoon:", m_phone);
    form->addRow("Notities:", m_notes);
    right->addLayout(form);

    auto *btns = new QGridLayout(); // two rows: four buttons do not fit next to each other
    auto *saveBtn = new QPushButton("Opslaan", this);
    saveBtn->setObjectName("primaryBtn");
    auto *vcfBtn = new QPushButton("Exporteren…", this);
    btns->addWidget(saveBtn, 0, 0);
    btns->addWidget(vcfBtn, 1, 0);
    auto *importBtn = new QPushButton("Importeren…", this);
    btns->addWidget(importBtn, 1, 1);
    connect(importBtn, &QPushButton::clicked, this, [this] {
        QFile f(QFileDialog::getOpenFileName(this, "Contacten importeren", QDir::homePath(), "vCard (*.vcf)"));
        if (!f.fileName().isEmpty() && f.open(QIODevice::ReadOnly))
            importCards(QString::fromUtf8(f.readAll()));
    });
    auto *davBtn = new QPushButton("Ophalen van een server…", this);
    btns->addWidget(davBtn, 0, 1);
    connect(davBtn, &QPushButton::clicked, this, &ContactsApp::fetchCardDav);
    right->addLayout(btns);

    m_status = new QLabel("Lokaal opgeslagen in ~/.local/share/arento/contacts.json", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    right->addWidget(m_status);
    right->addStretch();
    outer->addLayout(right, 1);

    auto selectedContactIndex = [this]() -> int {
        QListWidgetItem *it = m_list->currentItem();
        if (!it) return -1;
        bool ok = false;
        const int idx = it->data(Qt::UserRole).toInt(&ok);
        return (ok && idx >= 0 && idx < m_contacts.size()) ? idx : -1;
    };

    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &) { refreshList(); });
    connect(m_list, &QListWidget::currentRowChanged, this, [this, selectedContactIndex](int) {
        const int idx = selectedContactIndex();
        if (idx < 0) return;
        const auto &c = m_contacts[idx];
        m_name->setText(c.name); m_email->setText(c.email); m_phone->setText(c.phone); m_notes->setText(c.notes);
    });
    connect(saveBtn, &QPushButton::clicked, this, [this, selectedContactIndex] {
        Contact c{m_name->text().trimmed(), m_email->text().trimmed(), m_phone->text().trimmed(), m_notes->text().trimmed()};
        if (c.name.isEmpty()) return;
        const int idx = selectedContactIndex();
        if (idx >= 0 && m_contacts[idx].name.compare(c.name, Qt::CaseInsensitive) == 0)
            m_contacts[idx] = c;
        else
            m_contacts.append(c);
        saveContacts();
        refreshList();
        m_status->setText("Contact opgeslagen: " + c.name);
    });
    connect(delBtn, &QPushButton::clicked, this, [this, selectedContactIndex] {
        const int r = selectedContactIndex();
        if (r >= 0) { m_contacts.removeAt(r); saveContacts(); refreshList(); }
    });
    connect(vcfBtn, &QPushButton::clicked, this, [this, selectedContactIndex] {
        const int r = selectedContactIndex();
        if (r < 0) return;
        const QString p = QFileDialog::getSaveFileName(this, "vCard opslaan", QDir::homePath() + "/" + m_contacts[r].name + ".vcf", "vCard (*.vcf)");
        if (!p.isEmpty()) {
            QFile f(p);
            if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                f.write(toVCard(m_contacts[r]).toUtf8());
                m_status->setText("Geëxporteerd: " + p);
            }
        }
    });

    setDarkTheme(false);
    loadContacts();
    refreshList();
}

void ContactsApp::setDarkTheme(bool dark) { m_dark = dark; setStyleSheet(proAppQss("ContactsApp", dark)); }

QString ContactsApp::toVCard(const Contact &c)
{
    return QString("BEGIN:VCARD\nVERSION:3.0\nFN:%1\nEMAIL:%2\nTEL:%3\nNOTE:%4\nEND:VCARD\n")
        .arg(c.name, c.email, c.phone, c.notes);
}

void ContactsApp::loadContacts()
{
    m_contacts.clear();
    QFile f(QDir::homePath() + "/.local/share/arento/contacts.json");
    if (!f.open(QIODevice::ReadOnly)) return;
    for (const auto &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        m_contacts.append({o["name"].toString(), o["email"].toString(), o["phone"].toString(), o["notes"].toString()});
    }
}

void ContactsApp::saveContacts()
{
    QJsonArray arr;
    for (const auto &c : m_contacts) {
        QJsonObject o;
        o["name"] = c.name; o["email"] = c.email; o["phone"] = c.phone; o["notes"] = c.notes;
        arr.append(o);
    }
    const QString dir = QDir::homePath() + "/.local/share/arento";
    QDir().mkpath(dir);
    QFile f(dir + "/contacts.json");
    if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(arr).toJson(QJsonDocument::Indented));
}

void ContactsApp::importCards(const QString &vcards)
{
    int added = 0, changed = 0;
    for (const auto &card : AppConnect::parseVCards(vcards)) {
        auto same = std::find_if(m_contacts.begin(), m_contacts.end(), [&card](const Contact &c) { return c.name.compare(card.name, Qt::CaseInsensitive) == 0; });
        if (same == m_contacts.end()) {
            m_contacts.append({card.name, card.email, card.phone, QString()});
            ++added;
        } else if ((!card.email.isEmpty() && same->email != card.email) || (!card.phone.isEmpty() && same->phone != card.phone)) {
            if (!card.email.isEmpty())
                same->email = card.email;
            if (!card.phone.isEmpty())
                same->phone = card.phone;
            ++changed;
        }
    }
    saveContacts();
    refreshList();
    m_status->setText(QString("%1 contacten toegevoegd, %2 bijgewerkt").arg(added).arg(changed));
}

void ContactsApp::fetchCardDav()
{
    QSettings cfg("Arento", "ArentoOS");
    QDialog dlg(this);
    dlg.setWindowTitle("Contacten ophalen (CardDAV)");
    auto *form = new QFormLayout(&dlg);
    auto *url = new QLineEdit(cfg.value("contacts/davUrl").toString(), &dlg);
    url->setPlaceholderText("https://cloud.voorbeeld.be/remote.php/dav/addressbooks/users/naam/contacts/");
    url->setMinimumWidth(420);
    auto *user = new QLineEdit(cfg.value("contacts/davUser").toString(), &dlg);
    auto *password = new QLineEdit(&dlg);
    password->setEchoMode(QLineEdit::Password);
    form->addRow("Adres van het adresboek", url);
    form->addRow("Gebruikersnaam", user);
    form->addRow("Wachtwoord", password);
    form->addRow(new QLabel("Gebruik een app-wachtwoord. Het wordt niet bewaard. Contacten worden alleen opgehaald, niet teruggestuurd.", &dlg));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QUrl address(url->text().trimmed(), QUrl::StrictMode);
    if (!address.isValid() || address.scheme() != QLatin1String("https") || address.host().isEmpty()) {
        m_status->setText("Het adres moet met https:// beginnen.");
        return;
    }
    cfg.setValue("contacts/davUrl", address.toString());
    cfg.setValue("contacts/davUser", user->text());
    // The password goes through stdin, so it is not visible in the list of processes
    QString login = user->text() + ':' + password->text();
    login.replace('\\', "\\\\").replace('"', "\\\"").remove('\n').remove('\r');
    m_status->setText("Contacten ophalen...");
    AsyncProc::run("curl", {"-fsS", "--proto", "=https", "--max-time", "30", "-K", "-", "-X", "REPORT", "-H", "Depth: 1", "-H", "Content-Type: application/xml; charset=utf-8",
                            "--data", "<?xml version=\"1.0\"?><c:addressbook-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:carddav\"><d:prop><c:address-data/></d:prop></c:addressbook-query>",
                            "--", address.toString(QUrl::FullyEncoded)},
                   this, [this](int code, const QString &xml, const QString &) {
        const QString cards = code == 0 ? AppConnect::cardDavText(xml.toUtf8()) : QString();
        if (cards.isEmpty())
            m_status->setText(code == 0 ? "Er staan geen contacten op dit adres." : "Ophalen is niet gelukt. Controleer het adres, de naam en het wachtwoord.");
        else
            importCards(cards);
    }, 35000, "user = \"" + login.toUtf8() + "\"\n");
}

void ContactsApp::refreshList()
{
    const QString q = m_search->text().trimmed().toLower();
    m_list->clear();
    for (int i = 0; i < m_contacts.size(); ++i) {
        const auto &c = m_contacts[i];
        if (q.isEmpty() || c.name.toLower().contains(q) || c.email.toLower().contains(q)) {
            auto *item = new QListWidgetItem(c.name + (c.phone.isEmpty() ? "" : " (" + c.phone + ")"), m_list);
            item->setData(Qt::UserRole, i);
        }
    }
}

// ============================================================================
// 3. MapsApp (OpenStreetMap / Nominatim)
// ============================================================================
MapsApp::MapsApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Kaarten");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:15px;'>Arento Kaarten</b>  <span style='font-size:11px; color:#71717a;'>OpenStreetMap</span>", this));
    top->addStretch();
    m_query = new QLineEdit(this);
    m_query->setPlaceholderText("Zoek stad, adres of plaats...");
    m_query->setFixedWidth(240);
    auto *searchBtn = new QPushButton("Zoeken", this);
    searchBtn->setObjectName("primaryBtn");
    top->addWidget(m_query);
    top->addWidget(searchBtn);
    vl->addLayout(top);

    auto *split = new QSplitter(Qt::Horizontal, this);
    m_results = new QListWidget(split);
    m_results->setWordWrap(true);
    m_results->setAccessibleName("Gevonden plaatsen");
    m_map = new SlippyMap(split);
    split->addWidget(m_results);
    split->addWidget(m_map);
    split->setStretchFactor(1, 1);
    split->setSizes({240, 600});
    vl->addWidget(split, 1);

    auto *tools = new QHBoxLayout();
    auto *fromBtn = new QPushButton("Vertrek vanaf hier", this);
    auto *routeBtn = new QPushButton("Route hierheen", this);
    m_travel = new QComboBox(this);
    m_travel->setAccessibleName("Vervoer");
    m_travel->addItem("Met de auto", "driving");
    m_travel->addItem("Met de fiets", "cycling");
    m_travel->addItem("Te voet", "foot");
    auto *openBtn = new QPushButton("Openen in browser", this);
    tools->addWidget(fromBtn);
    tools->addWidget(routeBtn);
    tools->addWidget(m_travel);
    tools->addStretch();
    tools->addWidget(openBtn);
    vl->addLayout(tools);
    connect(m_results, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row < 0 || row >= m_geo.size()) return;
        const double lat = m_geo.at(row).lat.toDouble(), lon = m_geo.at(row).lon.toDouble();
        m_map->setRoute({});
        m_map->setMarkers({QPointF(lon, lat)});
        m_map->setCenter(lat, lon, 14);
    });
    connect(fromBtn, &QPushButton::clicked, this, [this] {
        const int row = m_results->currentRow();
        if (row < 0 || row >= m_geo.size()) return;
        m_from = m_geo.at(row);
        m_status->setText("Vertrek: " + m_from.displayName + ". Zoek nu waar je heen wilt.");
    });
    connect(routeBtn, &QPushButton::clicked, this, &MapsApp::planRoute);

    m_status = new QLabel("Zoek een locatie met OpenStreetMap Nominatim (100% open-source kaartdata).", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(searchBtn, &QPushButton::clicked, this, &MapsApp::searchLocation);
    connect(m_query, &QLineEdit::returnPressed, this, &MapsApp::searchLocation);
    connect(openBtn, &QPushButton::clicked, this, [this] {
        const int r = m_results->currentRow();
        if (r < 0 || r >= m_geo.size()) return;
        QDesktopServices::openUrl(QUrl(QString("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=15/%1/%2").arg(m_geo[r].lat, m_geo[r].lon)));
    });
    setDarkTheme(false);
}

void MapsApp::setDarkTheme(bool dark) { m_dark = dark; setStyleSheet(proAppQss("MapsApp", dark)); }

QList<MapsApp::GeoResult> MapsApp::parseNominatimJson(const QByteArray &json)
{
    QList<GeoResult> out;
    for (const auto &v : QJsonDocument::fromJson(json).array()) {
        const QJsonObject o = v.toObject();
        out.append({o.value("display_name").toString(), o.value("lat").toString(), o.value("lon").toString()});
    }
    return out;
}

void MapsApp::planRoute()
{
    const int row = m_results->currentRow();
    if (row < 0 || row >= m_geo.size() || m_from.lat.isEmpty()) {
        m_status->setText("Kies eerst een plaats en 'Vertrek vanaf hier', en daarna een bestemming.");
        return;
    }
    const GeoResult to = m_geo.at(row);
    const ProApps2::GeoPoint a{m_from.lat.toDouble(), m_from.lon.toDouble(), m_from.displayName};
    const ProApps2::GeoPoint b{to.lat.toDouble(), to.lon.toDouble(), to.displayName};
    m_status->setText("Route berekenen...");
    AsyncProc::run("curl", {"-fsSL", "--max-time", "15", "-A", "ArentoOS-Maps/1.0",
                            ProApps2::buildOsrmRouteUrl(a, b, m_travel->currentData().toString())}, this,
                   [this, a, b](int code, const QString &out, const QString &) {
        const AppExtras::Route route = AppExtras::parseOsrmRoute(out.toUtf8());
        if (code != 0 || route.points.size() < 2) {
            m_status->setText("Er is geen route gevonden.");
            return;
        }
        m_map->setMarkers({QPointF(a.lon, a.lat), QPointF(b.lon, b.lat)});
        m_map->setRoute(route.points);
        const int minutes = qRound(route.seconds / 60);
        m_status->setText(QString("%1 km, %2 (zonder verkeer)").arg(QLocale().toString(route.meters / 1000, 'f', 1),
                          minutes >= 60 ? QString("%1 u %2 min").arg(minutes / 60).arg(minutes % 60) : QString("%1 min").arg(minutes)));
    }, 20000);
}

void MapsApp::searchLocation()
{
    const QString q = m_query->text().trimmed();
    if (q.isEmpty()) return;
    m_status->setText("Zoeken op OpenStreetMap...");
    QPointer<MapsApp> self(this);
    const QString url = QString("https://nominatim.openstreetmap.org/search?format=json&limit=8&q=%1")
        .arg(QString::fromUtf8(QUrl::toPercentEncoding(q)));
    AsyncProc::run("curl", {"-fsSL", "--max-time", "10", "-A", "ArentoOS-Maps/1.0", url}, this,
                   [self](int code, const QString &out, const QString &) {
        if (!self) return;
        self->m_results->clear();
        self->m_geo.clear();
        if (code != 0 || out.isEmpty()) { self->m_status->setText("Zoeken mislukt of geen resultaten."); return; }
        self->m_geo = parseNominatimJson(out.toUtf8());
        for (const auto &g : self->m_geo)
            self->m_results->addItem(QString("%1  [%2, %3]").arg(g.displayName, g.lat, g.lon));
        self->m_status->setText(QString("%1 locatie(s) gevonden.").arg(self->m_geo.size()));
        if (!self->m_geo.isEmpty())
            self->m_results->setCurrentRow(0);
    });
}

// ============================================================================
// 4. CrashReporterApp (systemd-coredump / coredumpctl)
// ============================================================================
CrashReporterApp::CrashReporterApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Crash-rapportage");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(14, 12, 14, 12);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:15px;'>Crash-rapportage</b>  <span style='font-size:11px; color:#71717a;'>Foutrapportage</span>", this));
    top->addStretch();
    auto *refBtn = new QPushButton("Vernieuwen", this);
    top->addWidget(refBtn);
    vl->addLayout(top);

    m_table = new QTableWidget(0, 3, this);
    m_table->setHorizontalHeaderLabels({"Tijdstip", "PID", "Proces / Uitvoerbaar bestand"});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->verticalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    vl->addWidget(m_table, 1);

    m_detail = new QTextEdit(this);
    m_detail->setReadOnly(true);
    m_detail->setFixedHeight(110);
    m_detail->setPlaceholderText("Crash-details en backtrace verschijnen hier...");
    vl->addWidget(m_detail);

    m_status = new QLabel("Coredumps controleren...", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);

    connect(refBtn, &QPushButton::clicked, this, &CrashReporterApp::refreshCrashes);
    connect(m_table, &QTableWidget::currentCellChanged, this,
            [this](int row, int, int, int) {
        if (row < 0) return;
        auto *pidItem = m_table->item(row, 1);
        if (!pidItem) return;
        const QString pid = pidItem->text().trimmed();
        if (pid.isEmpty()) return;
        const quint64 seq = ++m_detailSeq;
        m_detail->setPlainText(QString("Details laden voor PID %1...").arg(pid));
        QStringList args = {"info", "--no-pager", "-1"};
        if (auto *tsItem = m_table->item(row, 0)) {
            const QString ts = tsItem->data(Qt::UserRole).toString().trimmed();
            if (!ts.isEmpty())
                args << "--since" << ts << "--until" << ts;
        }
        args << ("COREDUMP_PID=" + pid);
        if (auto *exeItem = m_table->item(row, 2)) {
            const QString exe = exeItem->text().trimmed();
            if (exe.startsWith('/'))
                args << ("COREDUMP_EXE=" + exe);
        }
        QPointer<CrashReporterApp> self(this);
        AsyncProc::run("coredumpctl", args, this,
                       [self, pid, seq](int code, const QString &out, const QString &err) {
            if (!self || self->m_detailSeq != seq) return;
            if (code == 0 && !out.trimmed().isEmpty()) {
                self->m_detail->setPlainText(out.trimmed());
            } else {
                const QString msg = err.trimmed().isEmpty() ? out.trimmed() : err.trimmed();
                self->m_detail->setPlainText(
                    msg.isEmpty() ? QString("Geen crash-details beschikbaar voor PID %1.").arg(pid) : msg);
            }
        });
    });
    setDarkTheme(false);
    refreshCrashes();
}

void CrashReporterApp::setDarkTheme(bool dark) { m_dark = dark; setStyleSheet(proAppQss("CrashReporterApp", dark)); }

void CrashReporterApp::refreshCrashes()
{
    ++m_detailSeq;
    m_table->setRowCount(0);
    m_detail->clear();
    QPointer<CrashReporterApp> self(this);
    AsyncProc::run("coredumpctl", {"list", "--no-pager", "--no-legend", "-n", "25"}, this,
                   [self](int code, const QString &out, const QString &) {
        if (!self) return;
        if (code != 0 || out.trimmed().isEmpty()) {
            self->m_status->setText("Geen crashes geregistreerd (of foutrapportage is niet actief).");
            return;
        }
        int cnt = 0;
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList p = ln.simplified().split(' ');
            if (p.size() < 9) continue;
            const QString exe = (p.size() >= 11)
                ? p.mid(9, p.size() - 10).join(' ')
                : (p.size() == 10 ? p[9] : p[8]);
            const int row = self->m_table->rowCount();
            self->m_table->insertRow(row);
            auto *tsItem = new QTableWidgetItem(p[0] + " " + p[1] + " " + p[2]);
            tsItem->setData(Qt::UserRole, p[1] + " " + p[2] + " " + p[3]);
            self->m_table->setItem(row, 0, tsItem);
            self->m_table->setItem(row, 1, new QTableWidgetItem(p[4]));
            self->m_table->setItem(row, 2, new QTableWidgetItem(exe));
            ++cnt;
        }
        self->m_status->setText(QString("%1 recente crash(es) gevonden.").arg(cnt));
        if (cnt > 0)
            self->m_table->selectRow(0);
    });
}

// ============================================================================
// 5. MailApp (Mail & Calendar Hub)
// ============================================================================
MailApp::MailApp(QWidget *parent) : QWidget(parent)
{
    setWindowTitle("Mail & Agenda");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(16, 14, 16, 14);
    vl->setSpacing(10);

    auto *top = new QHBoxLayout();
    top->addWidget(new QLabel("<b style='font-size:16px;'>Arento Mail &amp; Agenda</b>  <span style='font-size:11px; color:#71717a;'>IMAP / CalDAV</span>", this));
    top->addStretch();
    auto *tbBtn = new QPushButton("Thunderbird / Betterbird openen", this);
    tbBtn->setObjectName("primaryBtn");
    connect(tbBtn, &QPushButton::clicked, this, [this] {
        if (!QStandardPaths::findExecutable("thunderbird").isEmpty()) {
            QProcess::startDetached("thunderbird", {});
            m_status->setText("Thunderbird gestart.");
        } else if (!QStandardPaths::findExecutable("flatpak").isEmpty()) {
            m_status->setText("Thunderbird wordt gestart of geïnstalleerd via Flathub...");
            QProcess::startDetached("flatpak", {"run", "org.mozilla.Thunderbird"});
        } else {
            m_status->setText("Installeer Thunderbird via Arento Store voor volledige IMAP/CalDAV-sync.");
        }
    });
    top->addWidget(tbBtn);
    vl->addLayout(top);

    auto *form = new QFormLayout();
    m_to = new QLineEdit(this); m_to->setPlaceholderText("naam@voorbeeld.be");
    m_subject = new QLineEdit(this); m_subject->setPlaceholderText("Onderwerp...");
    form->addRow("Aan:", m_to);
    form->addRow("Onderwerp:", m_subject);
    vl->addLayout(form);

    m_body = new QTextEdit(this);
    m_body->setPlaceholderText("Typ je e-mailbericht...");
    vl->addWidget(m_body, 1);

    auto *sendBtn = new QPushButton("Verzenden via standaard e-mailclient (mailto:)", this);
    sendBtn->setObjectName("primaryBtn");
    connect(sendBtn, &QPushButton::clicked, this, [this] {
        const QString encodedTo = QString::fromUtf8(QUrl::toPercentEncoding(m_to->text().trimmed(), "@.+_-"));
        const QString url = QString("mailto:%1?subject=%2&body=%3")
            .arg(encodedTo,
                 QString::fromUtf8(QUrl::toPercentEncoding(m_subject->text())),
                 QString::fromUtf8(QUrl::toPercentEncoding(m_body->toPlainText())));
        QDesktopServices::openUrl(QUrl(url));
        m_status->setText("E-mailconcept geopend in je standaard e-mailapp.");
    });
    vl->addWidget(sendBtn, 0, Qt::AlignRight);

    m_status = new QLabel("Klaar — ondersteunt Thunderbird/Betterbird & mailto:-koppelingen.", this);
    m_status->setStyleSheet("font-size: 11px; color: #71717a;");
    vl->addWidget(m_status);
    setDarkTheme(false);
}

void MailApp::setDarkTheme(bool dark) { m_dark = dark; setStyleSheet(proAppQss("MailApp", dark)); }
