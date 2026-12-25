#include "settingsextra.h"
#include "settingsui.h"
#include "aienterprise.h"
#include "asyncproc.h"
#include "asynctask.h"
#include "shellipc.h"
#include "winparity.h"
#include <QRandomGenerator>
#include "hardwarepro.h"
#include "proapps3.h"
#include "storepro.h"
#include "sysbackends.h"
#include "systemdepth.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTimeEdit>
#include <QTimeZone>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>

namespace SettingsExtra {

// ---------------------------------------------------------------------------
// Logic
// ---------------------------------------------------------------------------
bool isIpv4(const QString &text)
{
    static const QRegularExpression number(QStringLiteral("^(0|[1-9][0-9]{0,2})$"));
    const QStringList parts = text.split('.');
    return parts.size() == 4 && std::all_of(parts.cbegin(), parts.cend(), [](const QString &p) {
        return number.match(p).hasMatch() && p.toInt() <= 255;
    });
}

bool isIpv4WithPrefix(const QString &text)
{
    bool ok = false;
    const int prefix = text.section('/', 1).toInt(&ok);
    return text.count('/') == 1 && ok && prefix >= 1 && prefix <= 32 && isIpv4(text.section('/', 0, 0));
}

QHash<QString, QString> parseNmcliFields(const QString &output)
{
    QHash<QString, QString> out;
    for (const QString &line : output.split('\n', Qt::SkipEmptyParts))
        out.insert(line.section(':', 0, 0), line.section(':', 1).trimmed());
    return out;
}

QStringList ipv4ModifyArgs(const Ipv4Settings &s, QString *error)
{
    static const QRegularExpression separators(QStringLiteral("[\\s,;]+"));
    const QStringList dns = s.dns.split(separators, Qt::SkipEmptyParts);
    QString problem;
    for (const QString &server : dns) {
        if (!isIpv4(server))
            problem = QStringLiteral("'%1' is geen geldig DNS-adres.").arg(server);
    }
    if (s.manual && !isIpv4WithPrefix(s.address))
        problem = QStringLiteral("Vul het IP-adres in met de lengte van het netwerk, bijvoorbeeld 192.168.1.20/24.");
    else if (s.manual && !s.gateway.isEmpty() && !isIpv4(s.gateway))
        problem = QStringLiteral("De gateway is geen geldig adres.");
    if (error)
        *error = problem;
    if (!problem.isEmpty())
        return {};
    // "auto" comes before the addresses are emptied, "manual" only together with an address
    return {QStringLiteral("ipv4.method"), s.manual ? QStringLiteral("manual") : QStringLiteral("auto"),
            QStringLiteral("ipv4.addresses"), s.manual ? s.address : QString(),
            QStringLiteral("ipv4.gateway"), s.manual ? s.gateway : QString(),
            QStringLiteral("ipv4.dns"), dns.join(','),
            QStringLiteral("ipv4.ignore-auto-dns"), dns.isEmpty() ? QStringLiteral("no") : QStringLiteral("yes")};
}

QList<FirewallRule> parseUfwRules(const QString &output)
{
    static const QRegularExpression rule(QStringLiteral("^\\[\\s*(\\d+)\\]\\s+(.+)$"));
    QList<FirewallRule> out;
    for (const QString &line : output.split('\n')) {
        const auto m = rule.match(line.trimmed());
        if (m.hasMatch())
            out << FirewallRule{m.captured(1).toInt(), line.trimmed()};
    }
    return out;
}

QStringList ufwAddArgs(bool allow, const QString &port, const QString &protocol)
{
    bool ok = false;
    const int number = port.trimmed().toInt(&ok);
    if (!ok || number < 1 || number > 65535)
        return {};
    QString target = QString::number(number);
    if (protocol == QLatin1String("tcp") || protocol == QLatin1String("udp"))
        target += '/' + protocol;
    return {QStringLiteral("/usr/sbin/ufw"), allow ? QStringLiteral("allow") : QStringLiteral("deny"), target};
}

bool isDarkAt(const QTime &now, const QTime &from, const QTime &to)
{
    if (from == to)
        return false;
    return from < to ? (now >= from && now < to) : (now >= from || now < to);
}

QString nextPicture(const QStringList &pictures, const QString &current)
{
    if (pictures.isEmpty())
        return {};
    return pictures.at((pictures.indexOf(current) + 1) % pictures.size()); // unknown: the first one
}

QString localeEnv(const QString &locale)
{
    static const QRegularExpression name(QStringLiteral("^[A-Za-z]{2,3}(_[A-Z]{2})?(\\.[A-Za-z0-9-]+)?(@[a-z]+)?$"));
    if (!name.match(locale).hasMatch())
        return {};
    QString out;
    for (const char *category : {"LC_TIME", "LC_NUMERIC", "LC_MONETARY", "LC_MEASUREMENT", "LC_PAPER"})
        out += QStringLiteral("export %1=%2\n").arg(QLatin1String(category), locale);
    return out;
}

bool sleepIsDue(qint64 idleMs, int minutes, bool inhibited)
{
    return minutes > 0 && !inhibited && idleMs >= qint64(minutes) * 60000;
}

QStringList extraClockLines(const QDateTime &now, const QStringList &zones)
{
    QStringList out;
    for (const QString &id : zones) {
        if (id.isEmpty()) // Qt takes this as the time zone of the system
            continue;
        const QTimeZone zone(id.toUtf8());
        if (!zone.isValid())
            continue;
        const QDateTime there = now.toTimeZone(zone);
        out << QStringLiteral("%1 %2").arg(id.section('/', -1).replace('_', ' '), there.toString(QStringLiteral("ddd HH:mm")));
    }
    return out;
}

int autoSaverStep(bool onBattery, int percent, int limit, bool saverOn, bool startedByUs)
{
    if (startedByUs && saverOn && (!onBattery || limit <= 0))
        return 0;
    return onBattery && limit > 0 && percent <= limit && !saverOn && !startedByUs ? 1 : -1;
}

using namespace SettingsUi;

// ---------------------------------------------------------------------------
// Aan/uit
// ---------------------------------------------------------------------------
QWidget *powerCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QList<int> minutes{1, 2, 3, 5, 10, 15, 20, 30, 60, 120, 0};
    QStringList labels;
    for (int m : minutes)
        labels << (m == 0 ? QString("Nooit") : m == 1 ? QString("1 minuut") : QString("%1 minuten").arg(m));
    struct Row { const char *key; const char *title; const char *sub; int fallback; };
    const QSettings cfg = settings();
    // Read by IdleWatcher
    const Row rows[] = {
        {"power/screenOffMinutesBattery", "Scherm uitschakelen op accu", "Op netstroom geldt de tijd hierboven",
         cfg.value("power/screenOffMinutes", 10).toInt()},
        {"power/sleepMinutesAc", "Slaapstand op netstroom", "Niet tijdens video, games of andere blokkeringen", 0},
        {"power/sleepMinutesBattery", "Slaapstand op accu", "Niet tijdens video, games of andere blokkeringen", 0},
    };
    for (const Row &r : rows) {
        const QString key = QLatin1String(r.key);
        auto *cb = addCombo(addCard(box, r.title, r.sub), labels, int(minutes.indexOf(cfg.value(key, r.fallback).toInt())), r.title);
        QObject::connect(cb, &QComboBox::currentIndexChanged, box, [key, minutes](int i) { settings().setValue(key, minutes.value(i)); });
    }

    const QStringList actions{"Niets doen", "Slaapstand", "Sluimerstand", "Afsluiten"}; // order of HardwarePro::PowerAction
    const HardwarePro::PowerButtonLidConfig now = HardwarePro::loadPowerButtonLidConfig();
    auto *button = addCombo(addCard(box, "Aan/uit-knop", "Wat er gebeurt als je op de knop van de pc drukt"), actions,
                            int(now.powerButtonAc), "Aan/uit-knop");
    auto *lidBattery = addCombo(addCard(box, "Klep dicht op accu", "Alleen voor laptops"), actions, int(now.lidBattery), "Klep dicht op accu");
    auto *lidAc = addCombo(addCard(box, "Klep dicht op netstroom", "Alleen voor laptops"), actions, int(now.lidAc), "Klep dicht op netstroom");
    QLabel *status = nullptr;
    auto *applyRow = addCard(box, "Knop en klep toepassen", "Vraagt het wachtwoord van een beheerder", &status);
    auto *apply = addButton(applyRow, "Toepassen");
    QObject::connect(apply, &QPushButton::clicked, box, [=] {
        HardwarePro::PowerButtonLidConfig c = HardwarePro::loadPowerButtonLidConfig();
        c.powerButtonAc = c.powerButtonBattery = HardwarePro::PowerAction(button->currentIndex());
        c.lidBattery = HardwarePro::PowerAction(lidBattery->currentIndex());
        c.lidAc = HardwarePro::PowerAction(lidAc->currentIndex());
        apply->setEnabled(false);
        // HUP makes logind read its settings again without ending the session
        writeSystemFile(box, "/etc/systemd/logind.conf.d/50-arento.conf", HardwarePro::generateLogindPowerConfig(c),
                        "systemctl kill -s HUP systemd-logind", [=](bool ok, const QString &err) {
            apply->setEnabled(true);
            if (ok)
                HardwarePro::savePowerButtonLidConfig(c);
            status->setText(ok ? QString("Toegepast") : firstLine(err, "Niet gewijzigd"));
        });
    });
    return box;
}

// ---------------------------------------------------------------------------
// Netwerk
// ---------------------------------------------------------------------------
static void editConnection(QWidget *parent, const QString &name, const QString &uuid, bool wifi)
{
    auto *dlg = new QDialog(parent);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("Netwerk bewerken");
    dlg->setMinimumWidth(420);
    auto *form = new QFormLayout(dlg);
    auto *title = new QLabel(dlg);
    title->setTextFormat(Qt::PlainText);
    title->setText(name);
    title->setStyleSheet("font-weight: 600; font-size: 14px;");
    auto *method = new QComboBox(dlg);
    method->addItems({"Automatisch (DHCP)", "Handmatig"});
    auto *address = new QLineEdit(dlg);
    address->setPlaceholderText("192.168.1.20/24");
    auto *gateway = new QLineEdit(dlg);
    gateway->setPlaceholderText("192.168.1.1");
    auto *dns = new QLineEdit(dlg);
    dns->setPlaceholderText("Leeg: van het netwerk");
    auto *metered = new QCheckBox("Verbinding met datalimiet", dlg);
    auto *privateMac = new QCheckBox("Willekeurig hardwareadres gebruiken", dlg);
    privateMac->setVisible(wifi);
    auto *status = new QLabel("Laden...", dlg);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, dlg);
    buttons->button(QDialogButtonBox::Save)->setText("Opslaan");
    buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
    buttons->button(QDialogButtonBox::Save)->setEnabled(false);
    form->addRow(title);
    form->addRow("IP-toewijzing", method);
    form->addRow("IP-adres", address);
    form->addRow("Gateway", gateway);
    form->addRow("DNS-servers", dns);
    form->addRow(metered);
    form->addRow(privateMac);
    form->addRow(status);
    form->addRow(buttons);
    auto showFields = [=] {
        address->setEnabled(method->currentIndex() == 1);
        gateway->setEnabled(method->currentIndex() == 1);
    };
    QObject::connect(method, &QComboBox::currentIndexChanged, dlg, showFields);
    showFields();
    QString fields = "ipv4.method,ipv4.addresses,ipv4.gateway,ipv4.dns,connection.metered";
    if (wifi)
        fields += ",802-11-wireless.cloned-mac-address";
    AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-t", "-e", "no", "-f", fields, "connection", "show", "uuid", uuid}, dlg,
                   [=](int code, const QString &out, const QString &err) {
        if (code != 0) {
            status->setText(firstLine(err, "Dit netwerk kon niet worden gelezen."));
            return;
        }
        const auto f = parseNmcliFields(out);
        method->setCurrentIndex(f.value("ipv4.method") == "manual" ? 1 : 0);
        address->setText(f.value("ipv4.addresses").section(',', 0, 0));
        gateway->setText(f.value("ipv4.gateway") == "--" ? QString() : f.value("ipv4.gateway"));
        dns->setText(f.value("ipv4.dns"));
        metered->setChecked(f.value("connection.metered") == "yes");
        const QString mac = f.value("802-11-wireless.cloned-mac-address");
        privateMac->setChecked(mac == "random" || mac == "stable");
        status->clear();
        buttons->button(QDialogButtonBox::Save)->setEnabled(true);
    }, 10000);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, dlg, [=] {
        QString error;
        QStringList args = ipv4ModifyArgs({method->currentIndex() == 1, address->text().trimmed(), gateway->text().trimmed(), dns->text()}, &error);
        if (args.isEmpty()) {
            status->setText(error);
            return;
        }
        args << "connection.metered" << (metered->isChecked() ? "yes" : "unknown");
        if (wifi) // "stable": another address per network, but the same one every time
            args << "802-11-wireless.cloned-mac-address" << (privateMac->isChecked() ? "stable" : "");
        buttons->setEnabled(false);
        status->setText("Opslaan...");
        AsyncProc::run("nmcli", QStringList{"connection", "modify", "uuid", uuid} + args, dlg,
                       [=](int code, const QString &, const QString &err) {
            if (code != 0) {
                buttons->setEnabled(true);
                status->setText(firstLine(err, "Opslaan is niet gelukt."));
                return;
            }
            // Only a connection that is in use now has to start again
            AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-t", "-g", "UUID", "connection", "show", "--active"}, dlg,
                           [=](int, const QString &active, const QString &) {
                if (active.split('\n').contains(uuid))
                    QProcess::startDetached("nmcli", {"connection", "up", "uuid", uuid});
                dlg->accept();
            }, 10000);
        }, 15000);
    });
    dlg->open();
}

QWidget *connectionsPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    auto *listBox = new QWidget(page);
    stack(listBox);
    vl->addWidget(listBox);
    auto load = std::make_shared<std::function<void()>>();
    *load = [listBox] {
        AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-t", "-f", "NAME,UUID,TYPE,DEVICE", "connection", "show"}, listBox,
                       [listBox](int, const QString &out, const QString &) {
            clearLayout(listBox->layout());
            int shown = 0;
            for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                const QStringList c = SysBackends::splitNmcliTerse(line);
                if (c.size() < 4)
                    continue;
                const bool wifi = c.at(2) == "802-11-wireless";
                if (!wifi && c.at(2) != "802-3-ethernet")
                    continue;
                auto *row = addCard(listBox, c.at(0), QString("%1 - %2").arg(wifi ? "Wi-Fi" : "Ethernet",
                                                                           c.at(3).isEmpty() ? QString("niet verbonden") : "verbonden via " + c.at(3)));
                QObject::connect(addButton(row, "Bewerken"), &QPushButton::clicked, listBox, [listBox, c, wifi] {
                    editConnection(listBox->window(), c.at(0), c.at(1), wifi);
                });
                ++shown;
            }
            if (shown == 0)
                addCard(listBox, "Geen netwerken", "Er zijn nog geen bekabelde of draadloze netwerken opgeslagen.");
        }, 10000);
    };
    (*load)();

    QLabel *status = nullptr;
    auto *resetRow = addCard(page, "Netwerk opnieuw instellen",
                             "Vergeet alle Wi-Fi-netwerken en VPN-verbindingen, met hun wachtwoorden", &status);
    auto *reset = addButton(resetRow, "Opnieuw instellen");
    QObject::connect(reset, &QPushButton::clicked, page, [page, status, reset, load] {
        if (QMessageBox::question(page->window(), "Netwerk opnieuw instellen",
                                  "Alle opgeslagen Wi-Fi-netwerken en VPN-verbindingen worden verwijderd. "
                                  "Je moet hun wachtwoorden daarna opnieuw invullen. Doorgaan?") != QMessageBox::Yes)
            return;
        reset->setEnabled(false);
        AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-t", "-f", "UUID,TYPE", "connection", "show"}, page,
                       [=](int, const QString &out, const QString &) {
            QStringList args{"connection", "delete"};
            for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                const QString type = line.section(':', 1);
                if (type == "802-11-wireless" || type == "vpn" || type == "wireguard")
                    args << "uuid" << line.section(':', 0, 0);
            }
            if (args.size() == 2) {
                reset->setEnabled(true);
                status->setText("Er was niets om te verwijderen.");
                return;
            }
            AsyncProc::run("nmcli", args, page, [=](int code, const QString &, const QString &err) {
                reset->setEnabled(true);
                status->setText(code == 0 ? QString("Klaar. Kies je netwerk opnieuw.") : firstLine(err, "Niet alles kon worden verwijderd."));
                (*load)();
            }, 30000);
        }, 10000);
    });
    vl->addStretch();
    return page;
}

QWidget *enterpriseWifiPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    auto *card = new QWidget(page);
    card->setObjectName("card");
    auto *form = new QFormLayout(card);
    form->setContentsMargins(16, 14, 16, 14);
    auto *ssid = new QLineEdit("eduroam", card);
    auto *eap = new QComboBox(card);
    eap->addItems({"PEAP (MSCHAPv2)", "TTLS (PAP)"});
    auto *identity = new QLineEdit(card);
    identity->setPlaceholderText("naam@school.be");
    auto *password = new QLineEdit(card);
    password->setEchoMode(QLineEdit::Password);
    auto *server = new QLineEdit(card);
    server->setPlaceholderText("school.be");
    server->setToolTip("De pc geeft je wachtwoord alleen aan een server van dit domein.");
    form->addRow("Netwerknaam", ssid);
    form->addRow("Methode", eap);
    form->addRow("Gebruikersnaam", identity);
    form->addRow("Wachtwoord", password);
    form->addRow("Domein van de server", server);
    auto *add = new QPushButton("Toevoegen en verbinden", card);
    add->setObjectName("actionBtn");
    auto *status = new QLabel(card);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    form->addRow(add);
    form->addRow(status);
    vl->addWidget(card);
    vl->addStretch();
    QObject::connect(add, &QPushButton::clicked, page, [=] {
        const QString name = ssid->text().trimmed();
        if (name.isEmpty() || identity->text().trimmed().isEmpty() || password->text().isEmpty() || server->text().trimmed().isEmpty()) {
            status->setText("Vul alle velden in. Je school of werk kan je het domein van de server geven.");
            return;
        }
        add->setEnabled(false);
        status->setText("Toevoegen...");
        const bool peap = eap->currentIndex() == 0;
        AsyncProc::run("env", {"LC_ALL=C", "nmcli", "-g", "UUID", "connection", "add", "type", "wifi", "con-name", name, "ssid", name,
                               "wifi-sec.key-mgmt", "wpa-eap", "802-1x.eap", peap ? "peap" : "ttls",
                               "802-1x.phase2-auth", peap ? "mschapv2" : "pap", "802-1x.identity", identity->text().trimmed(),
                               "802-1x.system-ca-certs", "yes", "802-1x.domain-suffix-match", server->text().trimmed()}, page,
                       [=](int code, const QString &out, const QString &err) {
            static const QRegularExpression uuidRe("[0-9a-f]{8}(-[0-9a-f]{4}){3}-[0-9a-f]{12}");
            const QString uuid = uuidRe.match(out).captured(0);
            if (code != 0 || uuid.isEmpty()) {
                add->setEnabled(true);
                status->setText(firstLine(err, "Het netwerk kon niet worden toegevoegd."));
                return;
            }
            // Through stdin: arguments of a program are visible to every user of the pc
            const QByteArray commands = "set 802-1x.password " + password->text().toUtf8() + "\nsave persistent\nquit\n";
            AsyncProc::run("nmcli", {"connection", "edit", "uuid", uuid}, page, [=](int, const QString &, const QString &) {
                password->clear();
                AsyncProc::run("nmcli", {"--wait", "30", "connection", "up", "uuid", uuid}, page,
                               [=](int upCode, const QString &, const QString &upErr) {
                    add->setEnabled(true);
                    status->setText(upCode == 0 ? QString("Verbonden.")
                                                : "Opgeslagen, maar nog niet verbonden: " + firstLine(upErr, "het netwerk is niet in de buurt."));
                }, 40000);
            }, 15000, commands);
        }, 15000);
    });
    return page;
}

// ---------------------------------------------------------------------------
// Firewall
// ---------------------------------------------------------------------------
QWidget *firewallRulesPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    QLabel *status = nullptr;
    auto *top = addCard(page, "Regels", "De regels lezen vraagt het wachtwoord van een beheerder", &status);
    auto *show = addButton(top, "Regels tonen");
    auto *addRow = addCard(page, "Regel toevoegen", "Binnenkomend verkeer op een poort toestaan of blokkeren");
    auto *port = new QLineEdit(page);
    port->setPlaceholderText("Poort");
    port->setAccessibleName("Poort");
    port->setFixedWidth(80);
    addRow->addWidget(port);
    auto *protocol = addCombo(addRow, {"TCP en UDP", "tcp", "udp"}, 0, "Protocol");
    auto *action = addCombo(addRow, {"Toestaan", "Blokkeren"}, 0, "Actie");
    auto *add = addButton(addRow, "Toevoegen", "actionBtn");
    auto *rules = new QWidget(page);
    stack(rules);
    vl->addWidget(rules);
    vl->addStretch();

    auto load = std::make_shared<std::function<void()>>();
    std::weak_ptr<std::function<void()>> weak = load;
    *load = [=] {
        show->setEnabled(false);
        AsyncProc::run("pkexec", {"env", "LC_ALL=C", "ufw", "status", "numbered"}, page, [=](int code, const QString &out, const QString &err) {
            show->setEnabled(true);
            if (code != 0) {
                status->setText(firstLine(err, "De firewall kon niet worden gelezen."));
                return;
            }
            clearLayout(rules->layout());
            const QList<FirewallRule> list = parseUfwRules(out);
            status->setText(out.contains("Status: inactive") ? QString("De firewall staat uit")
                                                             : QString("%1 regel(s)").arg(list.size()));
            for (const FirewallRule &rule : list) {
                auto *row = addCard(rules, rule.text.section(']', 1).simplified(), "");
                QObject::connect(addButton(row, "Verwijderen"), &QPushButton::clicked, rules, [=] {
                    // The number can have moved since the list was read: check the line first
                    AsyncProc::run("pkexec", {"sh", "-c",
                                              "LC_ALL=C ufw status numbered | sed 's/^ *//;s/ *$//' | grep -qxF -- \"$2\" && ufw --force delete \"$1\"",
                                              "sh", QString::number(rule.number), rule.text}, page,
                                   [=](int removed, const QString &, const QString &why) {
                        if (removed != 0)
                            warn(page->window(), "Firewall", firstLine(why, "De regels zijn intussen veranderd. Toon ze opnieuw."));
                        else if (const auto reload = weak.lock())
                            (*reload)();
                    }, 120000);
                });
            }
        }, 120000);
    };
    QObject::connect(show, &QPushButton::clicked, page, [load] { (*load)(); });
    QObject::connect(add, &QPushButton::clicked, page, [=] {
        const QStringList args = ufwAddArgs(action->currentIndex() == 0, port->text(), protocol->currentText());
        if (args.isEmpty()) {
            status->setText("Een poort is een getal van 1 tot 65535.");
            return;
        }
        AsyncProc::run("pkexec", args, page, [=](int code, const QString &, const QString &err) {
            if (code != 0) {
                status->setText(firstLine(err, "De regel is niet toegevoegd."));
                return;
            }
            port->clear();
            (*load)();
        }, 120000);
    });
    return page;
}

// ---------------------------------------------------------------------------
// Accounts
// ---------------------------------------------------------------------------
QWidget *dynamicLockCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    auto *row = addCard(box, "Dynamisch vergrendelen", "Vergrendelt de pc een halve minuut nadat je gekoppelde telefoon buiten bereik is");
    auto *cb = addCombo(row, {"Uit"}, 0, "Telefoon");
    SysBackends::listBluezDevicesAsync(cb, [cb](const QList<SysBackends::BluetoothDevice> &devices) {
        const QSettings cfg = settings();
        const QString chosen = cfg.value("security/dynamicLock", false).toBool() ? cfg.value("security/dynamicLockMac").toString() : QString();
        for (const auto &d : devices) {
            if (d.paired)
                cb->addItem(d.name.isEmpty() ? d.address : d.name, d.address);
        }
        cb->setCurrentIndex(qMax(0, chosen.isEmpty() ? 0 : cb->findData(chosen)));
        QObject::connect(cb, &QComboBox::currentIndexChanged, cb, [cb](int i) {
            QSettings s = settings();
            s.setValue("security/dynamicLock", i > 0);
            s.setValue("security/dynamicLockMac", cb->itemData(i).toString());
        });
    });
    return box;
}

QWidget *passwordCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Wachtwoord", "Het wachtwoord waarmee je je aanmeldt", &status);
    QObject::connect(addButton(row, "Wijzigen"), &QPushButton::clicked, box, [box, status] {
        auto *dlg = new QDialog(box->window());
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        dlg->setWindowTitle("Wachtwoord wijzigen");
        auto *form = new QFormLayout(dlg);
        QLineEdit *fields[3];
        const char *names[] = {"Huidig wachtwoord", "Nieuw wachtwoord", "Nieuw wachtwoord herhalen"};
        for (int i = 0; i < 3; ++i) {
            fields[i] = new QLineEdit(dlg);
            fields[i]->setEchoMode(QLineEdit::Password);
            form->addRow(names[i], fields[i]);
        }
        auto *problem = new QLabel(dlg);
        problem->setTextFormat(Qt::PlainText);
        problem->setWordWrap(true);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dlg);
        buttons->button(QDialogButtonBox::Ok)->setText("Wijzigen");
        buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
        form->addRow(problem);
        form->addRow(buttons);
        QObject::connect(buttons, &QDialogButtonBox::rejected, dlg, &QDialog::reject);
        QObject::connect(buttons, &QDialogButtonBox::accepted, dlg,
                         [dlg, buttons, problem, status, old = fields[0], fresh = fields[1], repeat = fields[2]] {
            if (fresh->text().isEmpty() || fresh->text() != repeat->text()) {
                problem->setText("De nieuwe wachtwoorden zijn leeg of niet gelijk.");
                return;
            }
            buttons->setEnabled(false);
            problem->setText("Bezig...");
            // passwd reads its answers line by line from stdin when there is no terminal
            const QByteArray answers = (old->text() + '\n' + fresh->text() + '\n' + fresh->text() + '\n').toUtf8();
            const QPointer<QLabel> label(status);
            AsyncProc::run("env", {"LC_ALL=C", "passwd"}, dlg, [dlg, buttons, problem, label](int code, const QString &out, const QString &err) {
                if (code == 0) {
                    if (label)
                        label->setText("Gewijzigd");
                    dlg->accept();
                    return;
                }
                buttons->setEnabled(true);
                const QString all = out + '\n' + err;
                problem->setText(all.contains("Authentication", Qt::CaseInsensitive) ? QString("Het huidige wachtwoord klopt niet.")
                                 : all.contains("BAD PASSWORD") || all.contains("must") || all.contains("too s")
                                     ? QString("Het nieuwe wachtwoord is te eenvoudig of lijkt te veel op het oude.")
                                     : QString("Het wachtwoord is niet gewijzigd."));
            }, 30000, answers);
        });
        dlg->open();
    });
    return box;
}

// ---------------------------------------------------------------------------
// Persoonlijke instellingen
// ---------------------------------------------------------------------------
QWidget *slideshowCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QSettings cfg = settings();
    const QString folder = cfg.value("desktop/slideshowFolder").toString();
    QLabel *status = nullptr;
    auto *row = addCard(box, "Diavoorstelling", folder.isEmpty() ? QString("Wissel de achtergrond af met foto's uit een map") : folder, &status);
    const QList<int> minutes{0, 1, 10, 30, 60, 360, 1440};
    auto *every = addCombo(row, {"Uit", "Elke minuut", "Elke 10 minuten", "Elke 30 minuten", "Elk uur", "Elke 6 uur", "Elke dag"},
                           int(minutes.indexOf(cfg.value("desktop/slideshowMinutes", 0).toInt())), "Afwisselen");
    every->setEnabled(!folder.isEmpty());
    QObject::connect(every, &QComboBox::currentIndexChanged, box, [minutes](int i) {
        settings().setValue("desktop/slideshowMinutes", minutes.value(i));
    });
    QObject::connect(addButton(row, "Map kiezen"), &QPushButton::clicked, box, [box, status, every] {
        const QString dir = QFileDialog::getExistingDirectory(box->window(), "Map met foto's",
                                                              QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
        if (dir.isEmpty())
            return;
        settings().setValue("desktop/slideshowFolder", dir);
        status->setText(dir);
        every->setEnabled(true);
        if (every->currentIndex() == 0)
            every->setCurrentIndex(3);
    });
    auto *shuffleRow = addCard(box, "Willekeurige volgorde", "Voor de foto's van de diavoorstelling");
    auto *shuffle = new QCheckBox("Aan", box);
    shuffle->setChecked(cfg.value("desktop/slideshowShuffle", false).toBool());
    shuffle->setAccessibleName("Willekeurige volgorde");
    shuffleRow->addWidget(shuffle);
    QObject::connect(shuffle, &QCheckBox::toggled, box, [](bool on) { settings().setValue("desktop/slideshowShuffle", on); });
    return box;
}

namespace {
void desktopSettingChanged(const QString &key, const QVariant &value)
{
    QSettings cfg = settings();
    if (value.isValid())
        cfg.setValue(key, value);
    else
        cfg.remove(key);
    cfg.sync(); // the desktop is another process
    ShellIpc::sendSetting(QStringLiteral("desktopIcons"), {});
}
const QString kPictures = QStringLiteral("Afbeeldingen (*.png *.jpg *.jpeg *.bmp *.webp *.svg *.ico)");
} // namespace

QWidget *desktopIconsPage()
{
    auto *page = new QWidget;
    auto *list = stack(page);
    const QSettings cfg = settings();
    struct Icon { const char *id; const char *name; };
    static const Icon icons[] = {{"thispc", "Deze pc"}, {"trash", "Prullenbak"}, {"network", "Netwerk"}, {"explorer", "Verkenner"},
                                 {"browser", "Browser"}, {"settings", "Instellingen"}, {"store", "Arento Store"}};
    for (const Icon &icon : icons) {
        const QString id = QString::fromLatin1(icon.id);
        const QString name = QString::fromUtf8(icon.name);
        const QString fileKey = "desktop/iconFile_" + id;
        QLabel *status = nullptr;
        const QString own = cfg.value(fileKey).toString();
        auto *row = addCard(page, name, own.isEmpty() ? QString("Gewoon pictogram") : own, &status);
        auto *standard = addButton(row, "Standaard");
        standard->setEnabled(!own.isEmpty());
        auto *choose = addButton(row, "Ander pictogram");
        auto *shown = new QCheckBox("Weergeven", page);
        shown->setObjectName("deskIcon_" + id);
        shown->setAccessibleName(name + " op het bureaublad weergeven");
        shown->setChecked(cfg.value("desktop/icon_" + id, id != QLatin1String("network")).toBool());
        row->addWidget(shown);
        QObject::connect(shown, &QCheckBox::toggled, page, [id](bool on) { desktopSettingChanged("desktop/icon_" + id, on); });
        QObject::connect(choose, &QPushButton::clicked, page, [page, status, standard, fileKey] {
            const QString file = QFileDialog::getOpenFileName(page->window(), "Pictogram kiezen", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), kPictures);
            if (file.isEmpty())
                return;
            desktopSettingChanged(fileKey, file);
            status->setText(file);
            standard->setEnabled(true);
        });
        QObject::connect(standard, &QPushButton::clicked, page, [status, standard, fileKey] {
            desktopSettingChanged(fileKey, QVariant());
            status->setText("Gewoon pictogram");
            standard->setEnabled(false);
        });
    }
    list->addStretch();
    return page;
}

QWidget *screenWallpaperCard(QWidget *parent)
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screens.size() < 2)
        return nullptr;
    auto *box = new QWidget(parent);
    stack(box);
    for (const QScreen *screen : screens) {
        if (screen == QGuiApplication::primaryScreen())
            continue; // that one has the ordinary background
        const QString key = "desktop/screenWallpaper_" + screen->name();
        const QString own = settings().value(key).toString();
        QLabel *status = nullptr;
        auto *row = addCard(box, "Achtergrond op scherm " + screen->name(), own.isEmpty() ? QString("Hetzelfde als op het hoofdscherm") : own, &status);
        QObject::connect(addButton(row, "Hetzelfde"), &QPushButton::clicked, box, [key, status] {
            desktopSettingChanged(key, QVariant());
            status->setText("Hetzelfde als op het hoofdscherm");
        });
        QObject::connect(addButton(row, "Afbeelding kiezen"), &QPushButton::clicked, box, [box, key, status] {
            const QString file = QFileDialog::getOpenFileName(box->window(), "Achtergrond kiezen", QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), kPictures);
            if (file.isEmpty())
                return;
            desktopSettingChanged(key, file);
            status->setText(file);
        });
    }
    return box;
}

QWidget *themeScheduleCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QSettings cfg = settings();
    auto *row = addCard(box, "Donker op vaste tijden", "Schakelt vanzelf tussen licht en donker");
    auto *on = new QCheckBox("Aan", box);
    on->setChecked(cfg.value("theme/schedule", false).toBool());
    auto makeTime = [&cfg, box](const QString &key, const QTime &fallback, const QString &name) {
        auto *edit = new QTimeEdit(cfg.value(key, fallback).toTime(), box);
        edit->setDisplayFormat("HH:mm");
        edit->setButtonSymbols(QAbstractSpinBox::NoButtons); // arrow keys and the wheel still work
        edit->setAlignment(Qt::AlignCenter);
        edit->setAccessibleName(name);
        QObject::connect(edit, &QTimeEdit::timeChanged, box, [key](const QTime &t) { settings().setValue(key, t); });
        return edit;
    };
    row->addWidget(new QLabel("van", box));
    row->addWidget(makeTime("theme/darkFrom", QTime(20, 0), "Donker vanaf"));
    row->addWidget(new QLabel("tot", box));
    row->addWidget(makeTime("theme/darkTo", QTime(7, 0), "Donker tot"));
    row->addWidget(on);
    QObject::connect(on, &QCheckBox::toggled, box, [](bool v) { settings().setValue("theme/schedule", v); });
    return box;
}

QWidget *fontInstallCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Lettertypen toevoegen", "Installeert .ttf-, .otf- en .ttc-bestanden voor jouw account", &status);
    QObject::connect(addButton(row, "Bestanden kiezen", "actionBtn"), &QPushButton::clicked, box, [box, status] {
        const QStringList files = QFileDialog::getOpenFileNames(box->window(), "Lettertypen kiezen", QDir::homePath(),
                                                                "Lettertypen (*.ttf *.otf *.ttc *.TTF *.OTF)");
        if (files.isEmpty())
            return;
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/fonts";
        QDir().mkpath(dir);
        int added = 0, present = 0;
        for (const QString &file : files) {
            const QString target = dir + '/' + QFileInfo(file).fileName();
            const int id = QFontDatabase::addApplicationFont(file); // -1: not a font
            if (id < 0)
                continue;
            QFontDatabase::removeApplicationFont(id);
            if (QFile::exists(target))
                ++present;
            else if (QFile::copy(file, target))
                ++added;
        }
        QProcess::startDetached("fc-cache", {"-f", dir});
        status->setText(QString("%1 toegevoegd, %2 stond(en) er al. Open een app opnieuw om ze te gebruiken.").arg(added).arg(present));
    });
    return box;
}

// ---------------------------------------------------------------------------
// Tijd en taal
// ---------------------------------------------------------------------------
QWidget *regionCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Regionale notatie", "Datum, tijd, getallen en valuta in apps. Geldt nadat je je opnieuw hebt aangemeld", &status);
    auto *cb = addCombo(row, {"Zoals de weergavetaal"}, 0, "Regionale notatie");
    AsyncProc::run("locale", {"-a"}, cb, [cb, status](int, const QString &out, const QString &) {
        const QString chosen = settings().value("region/formatLocale").toString();
        for (const QString &name : out.split('\n', Qt::SkipEmptyParts)) {
            if (!name.contains('_') || localeEnv(name).isEmpty() || !name.contains("utf", Qt::CaseInsensitive))
                continue;
            const QLocale l(name);
            cb->addItem(QString("%1 (%2) %3").arg(l.nativeLanguageName(), l.name().section('_', 1),
                                                  l.toString(QDate::currentDate(), QLocale::ShortFormat)), name);
        }
        cb->setCurrentIndex(qMax(0, chosen.isEmpty() ? 0 : cb->findData(chosen)));
        QObject::connect(cb, &QComboBox::currentIndexChanged, cb, [cb, status](int i) {
            const QString locale = cb->itemData(i).toString();
            const QString dir = QDir::homePath() + "/.config/arento";
            bool ok = QDir().mkpath(dir);
            if (locale.isEmpty()) {
                ok = ok && (!QFile::exists(dir + "/locale.env") || QFile::remove(dir + "/locale.env"));
            } else {
                QSaveFile file(dir + "/locale.env"); // read by the session scripts
                ok = ok && file.open(QIODevice::WriteOnly) && file.write(localeEnv(locale).toUtf8()) > 0 && file.commit();
            }
            if (ok)
                settings().setValue("region/formatLocale", locale);
            status->setText(ok ? QString("Opgeslagen. Meld je opnieuw aan om dit te gebruiken") : QString("Opslaan is niet gelukt"));
        });
    }, 5000);
    return box;
}

QWidget *timeServerCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Tijdserver", "Leeg: de servers van Debian", &status);
    auto *edit = new QLineEdit(SystemDepth::customNtpServers().join(' '), box);
    edit->setPlaceholderText("be.pool.ntp.org");
    edit->setAccessibleName("Tijdserver");
    row->addWidget(edit);
    auto *apply = addButton(row, "Toepassen");
    QObject::connect(apply, &QPushButton::clicked, box, [=] {
        const QStringList servers = edit->text().split(' ', Qt::SkipEmptyParts);
        static const QRegularExpression host("^[A-Za-z0-9]([A-Za-z0-9.:-]*[A-Za-z0-9])?$");
        if (!std::all_of(servers.cbegin(), servers.cend(), [](const QString &s) { return host.match(s).hasMatch(); })) {
            status->setText("Dat is geen geldige servernaam.");
            return;
        }
        apply->setEnabled(false);
        writeSystemFile(box, "/etc/systemd/timesyncd.conf.d/50-arento.conf", SystemDepth::generateTimesyncdConfig(servers),
                        "systemctl try-restart systemd-timesyncd", [=](bool ok, const QString &err) {
            apply->setEnabled(true);
            if (ok)
                SystemDepth::setCustomNtpServers(servers);
            status->setText(ok ? QString("Toegepast") : firstLine(err, "Niet gewijzigd"));
        });
    });
    return box;
}

QWidget *extraClocksCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    const QStringList chosen = settings().value("time/extraClocks").toStringList();
    QStringList zones{"Geen"};
    for (const QByteArray &id : QTimeZone::availableTimeZoneIds()) {
        if (id.contains('/') && !id.startsWith("Etc/"))
            zones << QString::fromUtf8(id);
    }
    auto *row = addCard(box, "Extra klokken", "Zichtbaar als je de klok op de taakbalk aanwijst");
    for (int i = 0; i < 2; ++i) {
        auto *cb = addCombo(row, zones, int(zones.indexOf(chosen.value(i))), QString("Extra klok %1").arg(i + 1));
        cb->setMaxVisibleItems(15);
        QObject::connect(cb, &QComboBox::currentTextChanged, box, [i](const QString &zone) {
            QStringList now = settings().value("time/extraClocks").toStringList();
            while (now.size() < 2)
                now << QString();
            now[i] = zone == "Geen" ? QString() : zone;
            settings().setValue("time/extraClocks", now);
        });
    }
    return box;
}

// ---------------------------------------------------------------------------
// Stations, printers en scanners
// ---------------------------------------------------------------------------
QWidget *driveHealthPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    auto *drives = new QWidget(page);
    stack(drives);
    vl->addWidget(drives);
    AsyncProc::run("lsblk", {"-dnro", "NAME,TYPE,SIZE,MODEL"}, drives, [drives](int, const QString &out, const QString &) {
        int number = 0;
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList c = line.split(' ', Qt::SkipEmptyParts);
            if (c.size() < 3 || c.at(1) != "disk" || c.at(0).startsWith("zram"))
                continue;
            QLabel *status = nullptr;
            // lsblk writes a space in the model name as \x20
            const QString model = c.value(3).replace(QLatin1String("\\x20"), QLatin1String(" ")).trimmed();
            const QString name = QString("Schijf %1").arg(number++) + (model.isEmpty() ? QString() : ": " + model);
            auto *row = addCard(drives, QString("%1 (%2)").arg(name, c.at(2)), "Nog niet gecontroleerd", &status);
            auto *check = addButton(row, "Controleren");
            QObject::connect(check, &QPushButton::clicked, drives, [drives, check, status, device = "/dev/" + c.at(0)] {
                check->setEnabled(false);
                AsyncProc::run("pkexec", {"/usr/sbin/smartctl", "-H", "-A", device}, drives,
                               [check, status](int, const QString &report, const QString &err) { // the exit code is a set of flags
                    check->setEnabled(true);
                    if (!report.contains("health", Qt::CaseInsensitive)) {
                        status->setText(report.isEmpty() ? firstLine(err, "De gezondheid kan op deze pc niet worden gelezen.")
                                                         : QString("Dit station geeft geen gezondheid door."));
                        return;
                    }
                    const auto r = ProApps3::parseSmartctlOutput(report);
                    status->setText(QString("%1 - %2 beschadigde sectoren, %3 uur gebruikt")
                                        .arg(r.passed ? QString("In orde") : QString("Problemen gevonden: maak nu een back-up"))
                                        .arg(r.reallocatedSectors).arg(r.powerOnHours));
                }, 60000);
            });
        }
    }, 5000);

    QLabel *trimStatus = nullptr;
    auto *trimRow = addCard(page, "Stations optimaliseren", "Houdt SSD's snel door vrije ruimte door te geven", &trimStatus);
    auto *trim = addButton(trimRow, "Optimaliseren");
    QObject::connect(trim, &QPushButton::clicked, page, [=] {
        trim->setEnabled(false);
        trimStatus->setText("Bezig...");
        AsyncProc::run("pkexec", {"/usr/sbin/fstrim", "--all"}, page, [=](int code, const QString &, const QString &err) {
            trim->setEnabled(true);
            trimStatus->setText(code == 0 ? "Geoptimaliseerd om " + QTime::currentTime().toString("HH:mm") : firstLine(err, "Niet gelukt"));
        }, 600000);
    });
    vl->addStretch();
    return page;
}

QWidget *scannerPage()
{
    auto *page = new QWidget;
    auto *vl = stack(page);
    QLabel *status = nullptr;
    auto *row = addCard(page, "Scannen", "Legt het document op de scanner vast in de map Afbeeldingen", &status);
    auto *format = addCombo(row, {"PNG", "PDF"}, 0, "Bestandstype");
    auto *dpi = addCombo(row, {"150 dpi", "300 dpi", "600 dpi"}, 1, "Resolutie");
    auto *scan = addButton(row, "Scannen", "actionBtn");
    QObject::connect(scan, &QPushButton::clicked, page, [=] {
        const QString ext = format->currentText().toLower();
        const QString file = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
                           + QDateTime::currentDateTime().toString("'/Scan 'yyyy-MM-dd HHmmss'.'") + ext;
        QStringList command = HardwarePro::buildSaneScanCommand(ext, dpi->currentText().section(' ', 0, 0).toInt(), file);
        const QString program = command.takeFirst();
        scan->setEnabled(false);
        status->setText("Scannen...");
        AsyncProc::run(program, command, page, [=](int code, const QString &, const QString &err) {
            scan->setEnabled(true);
            const bool ok = code == 0 && QFileInfo(file).size() > 0;
            if (!ok)
                QFile::remove(file);
            status->setText(ok ? "Opgeslagen als " + QFileInfo(file).fileName()
                               : firstLine(err, "Geen scanner gevonden, of het pakket 'sane-utils' ontbreekt."));
        }, 300000);
    });
    vl->addStretch();
    return page;
}

QWidget *addPrinterCard(QWidget *parent, const std::function<void()> &onAdded)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Printer toevoegen", "Zoekt printers op je netwerk die zonder stuurprogramma werken", &status);
    auto *search = addButton(row, "Zoeken", "actionBtn");
    auto *found = new QWidget(box);
    stack(found);
    box->layout()->addWidget(found);
    QObject::connect(search, &QPushButton::clicked, box, [=] {
        search->setEnabled(false);
        status->setText("Zoeken...");
        AsyncProc::run("env", {"PATH=/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL=C", "lpinfo", "--timeout", "10", "-v"}, box,
                       [=](int, const QString &out, const QString &err) {
            search->setEnabled(true);
            clearLayout(found->layout());
            int count = 0;
            for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
                const QString uri = line.section(' ', 1).trimmed();
                if (!uri.startsWith("dnssd://") && !uri.startsWith("ipp://") && !uri.startsWith("ipps://"))
                    continue;
                ++count;
                const QString name = QByteArray::fromPercentEncoding(uri.section("://", 1).section("._", 0, 0).section('/', 0, 0).toUtf8());
                QLabel *state = nullptr;
                auto *printerRow = addCard(found, name, "", &state);
                auto *add = addButton(printerRow, "Toevoegen");
                QObject::connect(add, &QPushButton::clicked, found, [=] {
                    QString queue = name;
                    static const QRegularExpression unsafe("[^A-Za-z0-9_-]+");
                    queue.replace(unsafe, "_");
                    add->setEnabled(false);
                    // "everywhere": the printer itself tells what it can do (IPP Everywhere, AirPrint)
                    AsyncProc::run("pkexec", {"/usr/sbin/lpadmin", "-p", "p_" + queue.left(100), "-D", name, "-E", "-v", uri, "-m", "everywhere"}, found,
                                   [=](int code, const QString &, const QString &why) {
                        add->setEnabled(code != 0);
                        state->setText(code == 0 ? QString("Toegevoegd") : firstLine(why, "Niet toegevoegd"));
                        if (code == 0 && onAdded)
                            onAdded();
                    }, 120000);
                });
            }
            status->setText(count > 0 ? QString("%1 printer(s) gevonden").arg(count) : firstLine(err, "Geen printers gevonden op het netwerk"));
        }, 30000);
    });
    return box;
}

// ---------------------------------------------------------------------------
// Apps
// ---------------------------------------------------------------------------
QWidget *appListCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Lijst van apps", "Bewaar welke apps je hebt en installeer ze op een andere pc", &status);
    QObject::connect(addButton(row, "Exporteren"), &QPushButton::clicked, box, [box, status] {
        const QString file = QFileDialog::getSaveFileName(box->window(), "Lijst van apps opslaan", QDir::homePath() + "/Mijn apps.json", "Applijst (*.json)");
        if (file.isEmpty())
            return;
        AsyncProc::run("flatpak", {"list", "--app", "--columns=application,version"}, box, [=](int, const QString &flatpaks, const QString &) {
            AsyncProc::run("apt-mark", {"showmanual"}, box, [=](int, const QString &packages, const QString &) {
                QList<AiEnterprise::InstalledPkgRecord> list;
                for (const QString &line : flatpaks.split('\n', Qt::SkipEmptyParts))
                    list << AiEnterprise::InstalledPkgRecord{line.section('\t', 0, 0), "flatpak", line.section('\t', 1, 1)};
                for (const QString &name : packages.split('\n', Qt::SkipEmptyParts))
                    list << AiEnterprise::InstalledPkgRecord{name.trimmed(), "apt", QString()};
                QSaveFile out(file);
                const bool ok = out.open(QIODevice::WriteOnly) && out.write(AiEnterprise::exportArentoPackagesJson(list)) > 0 && out.commit();
                status->setText(ok ? QString("%1 apps en pakketten opgeslagen").arg(list.size()) : QString("Opslaan is niet gelukt"));
            }, 20000);
        }, 20000);
    });
    QObject::connect(addButton(row, "Importeren"), &QPushButton::clicked, box, [box, status] {
        const QString file = QFileDialog::getOpenFileName(box->window(), "Lijst van apps openen", QDir::homePath(), "Applijst (*.json)");
        QFile in(file);
        if (file.isEmpty() || !in.open(QIODevice::ReadOnly))
            return;
        static const QRegularExpression debianName("^[a-z0-9][a-z0-9+.-]+(:[a-z0-9]+)?$");
        QStringList flatpaks, packages;
        for (const auto &p : AiEnterprise::importArentoPackagesJson(in.read(8 * 1024 * 1024))) {
            if (p.source == "flatpak" && StorePro::isValidFlatpakId(p.id))
                flatpaks << p.id;
            else if (p.source == "apt" && debianName.match(p.id).hasMatch())
                packages << p.id;
        }
        if (flatpaks.isEmpty() && packages.isEmpty()) {
            status->setText("In dit bestand staan geen apps.");
            return;
        }
        if (QMessageBox::question(box->window(), "Apps installeren",
                                  QString("%1 apps en %2 systeempakketten installeren? Installeer alleen een lijst die je zelf hebt gemaakt.")
                                      .arg(flatpaks.size()).arg(packages.size())) != QMessageBox::Yes)
            return;
        // The names passed the checks above, so none of them can start an option or a command
        QStringList steps;
        if (!flatpaks.isEmpty())
            steps << "flatpak install -y --noninteractive flathub " + flatpaks.join(' ');
        if (!packages.isEmpty())
            steps << "sudo apt-get install " + packages.join(' ');
        QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c", steps.join("; ") + "; echo; echo Klaar. Druk op Enter.; read x"});
        status->setText("Installeren in een terminal gestart");
    });
    return box;
}

QWidget *webAppCard(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    auto *row = addCard(box, "Website als app", "Opent een website in een eigen venster, met een plek in Start", &status);
    auto *name = new QLineEdit(box);
    name->setPlaceholderText("Naam");
    name->setAccessibleName("Naam van de app");
    auto *url = new QLineEdit(box);
    url->setPlaceholderText("https://...");
    url->setAccessibleName("Adres van de website");
    row->addWidget(name);
    row->addWidget(url);
    QObject::connect(addButton(row, "Toevoegen", "actionBtn"), &QPushButton::clicked, box, [=] {
        QString browser;
        for (const char *candidate : {"chromium", "google-chrome-stable", "brave-browser", "microsoft-edge-stable"}) {
            if (!QStandardPaths::findExecutable(QLatin1String(candidate)).isEmpty()) {
                browser = QLatin1String(candidate);
                break;
            }
        }
        if (browser.isEmpty()) {
            status->setText("Hiervoor is Chromium, Chrome, Brave of Edge nodig.");
            return;
        }
        static const QRegularExpression unsafe("[^A-Za-z0-9]+");
        const QString title = name->text().trimmed();
        const QString entry = StorePro::generatePwaDesktopEntry(title, url->text(), "web-browser", browser);
        if (title.isEmpty() || entry.isEmpty()) {
            status->setText("Vul een naam en een adres in dat met https:// begint.");
            return;
        }
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
        QDir().mkpath(dir);
        QSaveFile file(dir + "/arento-web-" + QString(title).replace(unsafe, "-").toLower() + ".desktop");
        const bool ok = file.open(QIODevice::WriteOnly) && file.write(entry.toUtf8()) > 0 && file.commit();
        status->setText(ok ? title + " staat in Start" : QString("Opslaan is niet gelukt"));
        if (ok) {
            name->clear();
            url->clear();
        }
    });
    return box;
}

} // namespace SettingsExtra

// ---------------------------------------------------------------------------
// PersonalSchedule
// ---------------------------------------------------------------------------
PersonalSchedule::PersonalSchedule(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
    , m_phoneLock(new SystemDepth::DynamicLockMonitor(this))
{
    connect(m_phoneLock, &SystemDepth::DynamicLockMonitor::autoLockTriggered, this, &PersonalSchedule::lockWanted);
    connect(m_timer, &QTimer::timeout, this, &PersonalSchedule::check);
    m_timer->start(20000);
    QTimer::singleShot(2000, this, &PersonalSchedule::check);
}

void PersonalSchedule::check()
{
    checkTheme();
    checkSlideshow();
    checkPhone();
    checkBattery();
}

void PersonalSchedule::checkBattery()
{
    const int limit = QSettings("Arento", "ArentoOS").value("power/autoSaverPercent", 0).toInt();
    if (limit <= 0 && !m_savingPower)
        return;
    const QDir supplies("/sys/class/power_supply");
    const QString battery = supplies.entryList({"BAT*"}, QDir::Dirs | QDir::NoDotAndDotDot).value(0);
    QFile capacity(supplies.filePath(battery + "/capacity")), status(supplies.filePath(battery + "/status"));
    if (battery.isEmpty() || !capacity.open(QIODevice::ReadOnly) || !status.open(QIODevice::ReadOnly))
        return;
    const int step = SettingsExtra::autoSaverStep(status.readAll().trimmed() == "Discharging", capacity.readAll().trimmed().toInt(), limit,
                                                  SysBackends::powerSaverEnabled(), m_savingPower);
    if (step >= 0) {
        SysBackends::setPowerSaver(step == 1);
        m_savingPower = step == 1;
    }
}

void PersonalSchedule::checkTheme()
{
    const QSettings cfg("Arento", "ArentoOS");
    if (!cfg.value("theme/schedule", false).toBool()) {
        m_lastDark = -1;
        return;
    }
    const bool dark = SettingsExtra::isDarkAt(QTime::currentTime(), cfg.value("theme/darkFrom", QTime(20, 0)).toTime(),
                                              cfg.value("theme/darkTo", QTime(7, 0)).toTime());
    if (m_lastDark == int(dark))
        return; // only at the change: a choice made by hand stays until then
    m_lastDark = int(dark);
    if (cfg.value("theme/dark", false).toBool() != dark)
        emit darkThemeWanted(dark);
}

void PersonalSchedule::checkSlideshow()
{
    const QSettings cfg("Arento", "ArentoOS");
    const int minutes = cfg.value("desktop/slideshowMinutes", 0).toInt();
    const QString folder = cfg.value("desktop/slideshowFolder").toString();
    const QDateTime last = cfg.value("desktop/slideshowLast").toDateTime();
    const QDateTime now = QDateTime::currentDateTime();
    if (m_listing || minutes <= 0 || folder.isEmpty() || (last.isValid() && last <= now && last.secsTo(now) < qint64(minutes) * 60))
        return;
    loadNextPicture(folder);
}

void PersonalSchedule::showNextPicture()
{
    const QString folder = QSettings("Arento", "ArentoOS").value("desktop/slideshowFolder").toString();
    if (!m_listing && !folder.isEmpty())
        loadNextPicture(folder);
}

void PersonalSchedule::loadNextPicture(const QString &folder)
{
    m_listing = true; // the folder can be a slow network drive
    AsyncTask::run(this, [folder] {
        QStringList files;
        for (const QFileInfo &f : QDir(folder).entryInfoList({"*.jpg", "*.jpeg", "*.png", "*.webp", "*.bmp"}, QDir::Files | QDir::Readable, QDir::Name))
            files << f.absoluteFilePath();
        return files;
    }, [this](const QStringList &files) {
        m_listing = false;
        QSettings s("Arento", "ArentoOS");
        s.setValue("desktop/slideshowLast", QDateTime::currentDateTime());
        const QString shown = s.value("desktop/wallpaper").toString();
        const QString next = s.value("desktop/slideshowShuffle", false).toBool()
                                 ? WinParity::randomPicture(files, shown, QRandomGenerator::global()->generate())
                                 : SettingsExtra::nextPicture(files, shown);
        if (next.isEmpty())
            return;
        s.setValue("desktop/wallpaper", next);
        emit wallpaperWanted(next);
    });
}

void PersonalSchedule::checkPhone()
{
    const QSettings cfg("Arento", "ArentoOS");
    const QString mac = cfg.value("security/dynamicLockMac").toString();
    if (!cfg.value("security/dynamicLock", false).toBool() || mac.isEmpty()) {
        m_phoneSeen = false;
        return;
    }
    if (m_askingPhone)
        return;
    m_askingPhone = true;
    if (!m_phoneLock->isEnabled())
        m_phoneLock->setEnabled(true);
    SysBackends::listBluezDevicesAsync(this, [this, mac](const QList<SysBackends::BluetoothDevice> &devices) {
        m_askingPhone = false;
        const bool here = std::any_of(devices.cbegin(), devices.cend(),
                                      [&mac](const SysBackends::BluetoothDevice &d) { return d.address == mac && d.connected; });
        if (here) {
            m_phoneSeen = true;
            m_phoneLock->reportDevicePresence(true);
        } else if (m_phoneSeen) { // a phone that was never here does not lock the pc
            m_phoneSeen = false;
            m_phoneLock->reportDevicePresence(false);
        }
    });
}
