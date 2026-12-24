#include "network.h"
#include "icons.h"
#include "asyncproc.h"
#include "terminalview.h"
#include "sysbackends.h"
#include "asyncproc.h"
#include <functional>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include "security.h"
#include "accesssettings.h"
#include <QInputDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPointer>
#include <QLineEdit>
#include <QComboBox>
#include <QCheckBox>
#include <QListWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QDialog>
#include <QDir>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QPainter>
#include <QPixmap>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QApplication>
#include <QSignalBlocker>
#include <QPointer>
#include <QTimer>
#include <memory>

namespace Network {

static QString runCmd(const QString &prog, const QStringList &args, int timeoutMs = 3000)
{
    QProcess p;
    p.start(prog, args);
    if (!p.waitForFinished(timeoutMs)) return {};
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
}

QString pickRdpClient(const std::function<bool(const QString &)> &isInstalled)
{
    for (const char *name : {"xfreerdp", "remmina", "xfreerdp3"}) {
        if (isInstalled(QLatin1String(name)))
            return QLatin1String(name);
    }
    return {};
}

QDialog *startRdpTerminal(const QStringList &command, const QString &host)
{
    // No parent: closing the app that started the session must not end it
    auto *dlg = new QDialog(nullptr, Qt::Window);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->setWindowTitle("Extern bureaublad - " + host);
    dlg->resize(720, 420);
    auto *layout = new QVBoxLayout(dlg);
    auto *info = new QLabel("Meld hier aan als om een gebruikersnaam of wachtwoord wordt gevraagd. "
                            "Dit venster sluiten beëindigt de sessie.", dlg);
    info->setWordWrap(true);
    auto *view = new TerminalView(dlg);
    layout->addWidget(info);
    layout->addWidget(view, 1);
    QObject::connect(view, &TerminalView::finished, dlg, [dlg, info](int code) {
        if (code == 0)
            dlg->close();
        else
            info->setText(QString("De RDP-client is gestopt (code %1). Zie de meldingen hieronder.").arg(code));
    });
    if (!view->start(command, QDir::homePath())) {
        delete dlg;
        return nullptr;
    }
    dlg->ensurePolished(); // the title bar and round corners come before the window
    dlg->show();
    view->setFocus();
    return dlg;
}

static QString cardStyle(bool dark)
{
    return dark
        ? "QWidget#netCard { background:#2b2b2b; border:1px solid #3f3f46; border-radius:10px; }"
        : "QWidget#netCard { background:#ffffff; border:1px solid #e4e4e7; border-radius:10px; }";
}

static QString primaryBtnStyle()
{
    return "QPushButton { background:#0067c0; color:white; border:none; border-radius:6px; padding:7px 14px; font-size:12px; font-weight:bold; }"
           "QPushButton:hover { background:#1975c5; }";
}

static QString secondaryBtnStyle(bool dark)
{
    return dark
        ? "QPushButton { background:#38383c; color:#f4f4f5; border:1px solid #52525b; border-radius:6px; padding:7px 14px; font-size:12px; }"
          "QPushButton:hover { background:#45454a; }"
        : "QPushButton { background:#f4f4f5; color:#18181b; border:1px solid #d4d4d8; border-radius:6px; padding:7px 14px; font-size:12px; }"
          "QPushButton:hover { background:#e4e4e7; }";
}

QString wifiQrEscape(const QString &text)
{
    QString out;
    for (const QChar c : text) {
        if (c == '\\' || c == ';' || c == ',' || c == ':' || c == '"')
            out += '\\';
        out += c;
    }
    return out;
}

QString wifiQrPayload(const QString &ssid, const QString &password)
{
    return QStringLiteral("WIFI:T:WPA;S:%1;P:%2;;").arg(wifiQrEscape(ssid), wifiQrEscape(password));
}

// First non-loopback connection in `nmcli -t -f NAME,DEVICE con show --active`
static QString parseActiveConnection(const QString &out)
{
    const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
    for (const QString &ln : lines) {
        const QStringList parts = SysBackends::splitNmcliTerse(ln);
        if (parts.size() >= 2 && parts[1] != "lo" && !parts[0].isEmpty())
            return parts[0];
    }
    return {};
}

static void withActiveConnection(QObject *ctx, std::function<void(const QString &)> onDone)
{
    AsyncProc::run("nmcli", {"-t", "-f", "NAME,DEVICE", "con", "show", "--active"}, ctx,
                   [onDone](int code, const QString &out, const QString &) {
        onDone(code == 0 ? parseActiveConnection(out) : QString());
    }, 3000);
}

// Data limit changes run one at a time, so the last click wins. They outlive the page (qApp as
// context) and the choice is only saved once NetworkManager has accepted it.
static bool s_meteredRunning = false;
static int s_meteredWanted = -1; // newest click that still has to be applied

static void applyNextMetered(const QPointer<QCheckBox> &box)
{
    if (s_meteredRunning || s_meteredWanted < 0)
        return;
    const bool on = s_meteredWanted == 1;
    s_meteredWanted = -1;
    s_meteredRunning = true;
    auto done = [box, on](bool ok) {
        s_meteredRunning = false;
        if (ok) {
            QSettings("Arento", "ArentoOS").setValue("network/metered", on);
        } else if (s_meteredWanted < 0 && box) {
            const QSignalBlocker blocker(box.data());
            box->setChecked(QSettings("Arento", "ArentoOS").value("network/metered", false).toBool());
        }
        applyNextMetered(box);
    };
    // The connection may have changed since the page was opened
    withActiveConnection(qApp, [on, done](const QString &con) {
        if (con.isEmpty()) {
            done(false);
            return;
        }
        AsyncProc::run("nmcli", {"con", "modify", con, "connection.metered", on ? "yes" : "no"}, qApp,
                       [done](int code, const QString &, const QString &) { done(code == 0); }, 10000);
    });
}

QString localIpAddress()
{
    const QString out = runCmd("hostname", {"-I"});
    const QStringList ips = out.split(' ', Qt::SkipEmptyParts);
    return ips.isEmpty() ? QString("127.0.0.1") : ips.first();
}

void togglePrimaryVpn(bool enable, QObject *context, std::function<void(bool found)> onDone)
{
    // Only the latest request may act: a slower, older lookup must not undo a newer choice
    static int latest = 0;
    const int request = ++latest;
    AsyncProc::run("nmcli", {"-t", "-f", "NAME,TYPE", "con", "show"}, context,
                   [enable, request, onDone](int, const QString &out, const QString &) {
        if (request != latest)
            return;
        const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
        for (const QString &ln : lines) {
            const QStringList parts = SysBackends::splitNmcliTerse(ln);
            if (parts.size() >= 2 && (parts[1] == "vpn" || parts[1] == "wireguard")) {
                QProcess::startDetached("nmcli", {"con", enable ? "up" : "down", "id", parts[0]});
                if (onDone)
                    onDone(true);
                return;
            }
        }
        if (onDone)
            onDone(false);
    }, 5000);
}


// ============================================================================
// 1. Wi-Fi, Datalimiet, Verborgen Netwerk & Privé-DNS (DoT)
// ============================================================================
QList<SavedWifi> parseSavedWifi(const QString &nmcliOutput)
{
    QList<SavedWifi> out;
    for (const QString &line : nmcliOutput.split('\n', Qt::SkipEmptyParts)) {
        const QStringList cols = SysBackends::splitNmcliTerse(line);
        if (cols.size() >= 4 && cols.at(2) == QLatin1String("802-11-wireless"))
            out << SavedWifi{cols.at(0), cols.at(1), cols.at(3) == QLatin1String("yes")};
    }
    return out;
}

// Rows of the "Bekende netwerken" card: connect automatically, and forget
static void showSavedWifi(QWidget *box, bool dark)
{
    AsyncProc::run("nmcli", {"-t", "-f", "NAME,UUID,TYPE,AUTOCONNECT", "connection", "show"}, box,
                   [box, dark](int, const QString &out, const QString &) {
        auto *rows = static_cast<QVBoxLayout *>(box->layout());
        while (QLayoutItem *item = rows->takeAt(0)) {
            if (item->widget())
                item->widget()->deleteLater();
            delete item;
        }
        const QString fg = dark ? "#f4f4f5" : "#18181b";
        const QList<SavedWifi> networks = parseSavedWifi(out);
        if (networks.isEmpty()) {
            auto *none = new QLabel("Geen opgeslagen Wi-Fi-netwerken.", box);
            none->setStyleSheet(QString("color:%1; font-size:12px;").arg(fg));
            rows->addWidget(none);
        }
        for (const SavedWifi &net : networks) {
            auto *row = new QWidget(box);
            auto *hl = new QHBoxLayout(row);
            hl->setContentsMargins(0, 0, 0, 0);
            auto *name = new QLabel(row);
            name->setTextFormat(Qt::PlainText); // the owner of the network chose this text
            name->setText(net.name);
            name->setStyleSheet(QString("color:%1; font-size:13px;").arg(fg));
            auto *autoCb = new QCheckBox("Automatisch verbinden", row);
            autoCb->setAccessibleName("Automatisch verbinden met " + net.name);
            autoCb->setStyleSheet(QString("color:%1; font-size:12px;").arg(fg));
            autoCb->setChecked(net.autoConnect);
            auto *forgetBtn = new QPushButton("Vergeten", row);
            forgetBtn->setAccessibleName(net.name + " vergeten");
            forgetBtn->setStyleSheet(secondaryBtnStyle(dark));
            hl->addWidget(name, 1);
            hl->addWidget(autoCb);
            hl->addWidget(forgetBtn);
            rows->addWidget(row);
            QObject::connect(autoCb, &QCheckBox::toggled, row, [box, dark, uuid = net.uuid](bool on) {
                AsyncProc::run("nmcli", {"connection", "modify", "uuid", uuid, "connection.autoconnect", on ? "yes" : "no"}, box,
                               [box, dark](int code, const QString &, const QString &) {
                    if (code != 0)
                        showSavedWifi(box, dark); // back to what NetworkManager has
                }, 10000);
            });
            QObject::connect(forgetBtn, &QPushButton::clicked, row, [box, dark, net] {
                QMessageBox ask(QMessageBox::Question, "Netwerk vergeten",
                                QString("'%1' vergeten? Het wachtwoord wordt van deze pc verwijderd.").arg(net.name),
                                QMessageBox::Yes | QMessageBox::No, box);
                ask.setTextFormat(Qt::PlainText);
                if (ask.exec() != QMessageBox::Yes)
                    return;
                AsyncProc::run("nmcli", {"connection", "delete", "uuid", net.uuid}, box,
                               [box, dark](int code, const QString &, const QString &) {
                    if (code != 0)
                        QMessageBox::warning(box, "Netwerk vergeten", "Het netwerk kon niet worden verwijderd.");
                    showSavedWifi(box, dark);
                }, 10000);
            });
        }
    }, 5000);
}

QWidget *createWifiAdvancedSubpage(bool dark, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    const QString fg = dark ? "#f4f4f5" : "#18181b";
    const QString muted = dark ? "#a1a1aa" : "#52525b";
    // Filled in when nmcli answers (end of this function)
    auto activeCon = std::make_shared<QString>();

    // Card 1: Live Wi-Fi Scanner & Hidden Network
    auto *wifiCard = new QWidget(page);
    wifiCard->setObjectName("netCard");
    wifiCard->setStyleSheet(cardStyle(dark));
    auto *wl = new QVBoxLayout(wifiCard);
    wl->setContentsMargins(16, 14, 16, 14);
    wl->setSpacing(8);

    auto *wHdr = new QHBoxLayout();
    auto *wTitle = new QLabel(QString("<b style='font-size:14px;color:%1;'>Beschikbare Wi-Fi-netwerken</b>").arg(fg), wifiCard);
    auto *scanBtn = new QPushButton("Vernieuwen", wifiCard);
    scanBtn->setStyleSheet(secondaryBtnStyle(dark));
    auto *hiddenBtn = new QPushButton("Verborgen netwerk...", wifiCard);
    hiddenBtn->setStyleSheet(secondaryBtnStyle(dark));
    wHdr->addWidget(wTitle, 1);
    wHdr->addWidget(hiddenBtn);
    wHdr->addWidget(scanBtn);
    wl->addLayout(wHdr);

    auto *wifiList = new QListWidget(wifiCard);
    wifiList->setMinimumHeight(115);
    wifiList->setStyleSheet(dark
        ? "QListWidget { background:#202020; color:#f4f4f5; border:1px solid #3f3f46; border-radius:6px; padding:4px; }"
        : "QListWidget { background:#f8fafc; color:#18181b; border:1px solid #d4d4d8; border-radius:6px; padding:4px; }");
    wl->addWidget(wifiList);

    auto *wFoot = new QHBoxLayout();
    auto *wStatus = new QLabel(QString("<span style='color:%1;font-size:12px;'>Actieve verbinding: <b>…</b></span>")
        .arg(muted), wifiCard);
    auto *connBtn = new QPushButton("Verbinden", wifiCard);
    connBtn->setStyleSheet(primaryBtnStyle());
    wFoot->addWidget(wStatus, 1);
    wFoot->addWidget(connBtn);
    wl->addLayout(wFoot);

    auto fillWifiList = [wifiList](int, const QString &out, const QString &) {
        wifiList->clear();
        const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
        for (const QString &ln : lines) {
            const QStringList p = SysBackends::splitNmcliTerse(ln);
            if (p.size() >= 3 && !p[1].trimmed().isEmpty()) {
                const bool inUse = (p[0] == "*");
                const QString sec = p.size() >= 4 && !p[3].isEmpty() ? p[3] : "Open";
                auto *it = new QListWidgetItem(QString("%1   %2%  •  %3%4")
                    .arg(p[1], p[2], sec, inUse ? "  •  Verbonden" : ""));
                it->setIcon(WinIcons::fluentGlyph(inUse ? "check" : "wifi", 16, wifiList->palette().color(QPalette::Text)));
                it->setData(Qt::UserRole, p[1]);
                it->setData(Qt::UserRole + 1, sec);
                wifiList->addItem(it);
            }
        }
        if (wifiList->count() == 0)
            wifiList->addItem("Geen Wi-Fi-netwerken gevonden (bekabelde Ethernet-verbinding actief).");
    };
    auto scanGeneration = std::make_shared<int>(0); // only the latest scan may show its results
    auto doScan = [wifiList, fillWifiList, scanGeneration]() {
        const int generation = ++*scanGeneration;
        wifiList->clear();
        wifiList->addItem("Netwerken zoeken…");
        AsyncProc::run("nmcli", {"-t", "-f", "IN-USE,SSID,SIGNAL,SECURITY", "dev", "wifi", "list"}, wifiList,
                       [fillWifiList, scanGeneration, generation](int code, const QString &out, const QString &err) {
            if (generation == *scanGeneration)
                fillWifiList(code, out, err);
        }, 15000);
    };
    QObject::connect(scanBtn, &QPushButton::clicked, wifiCard, doScan);
    QObject::connect(connBtn, &QPushButton::clicked, wifiCard, [wifiList, wStatus, wifiCard]() {
        auto *cur = wifiList->currentItem();
        if (!cur) return;
        const QString ssid = cur->data(Qt::UserRole).toString();
        const QString sec = cur->data(Qt::UserRole + 1).toString();
        if (ssid.isEmpty()) return;
        QString pw;
        if (sec != "Open") {
            bool ok = false;
            pw = QInputDialog::getText(wifiCard, "Wi-Fi wachtwoord",
                QString("Voer het WPA2/WPA3-wachtwoord in voor '%1':").arg(ssid),
                QLineEdit::Password, "", &ok);
            if (!ok) return;
        }
        SysBackends::connectWifiWithSecret(ssid, pw, false);
        wStatus->setText("Verbinden met " + ssid + "...");
    });
    QObject::connect(hiddenBtn, &QPushButton::clicked, wifiCard, [wStatus, wifiCard]() {
        bool ok1 = false;
        const QString ssid = QInputDialog::getText(wifiCard, "Verborgen netwerk", "Netwerknaam (SSID):", QLineEdit::Normal, "", &ok1);
        if (!ok1 || ssid.trimmed().isEmpty()) return;
        bool ok2 = false;
        const QString pw = QInputDialog::getText(wifiCard, "Verborgen netwerk", "Wachtwoord (leeg voor open):", QLineEdit::Password, "", &ok2);
        if (!ok2) return;
        SysBackends::connectWifiWithSecret(ssid.trimmed(), pw, true);
        wStatus->setText("Verbinden met verborgen netwerk " + ssid.trimmed() + "...");
    });
    doScan();
    vl->addWidget(wifiCard);

    auto *savedCard = new QWidget(page);
    savedCard->setObjectName("netCard");
    savedCard->setStyleSheet(cardStyle(dark));
    auto *sl = new QVBoxLayout(savedCard);
    sl->setContentsMargins(16, 14, 16, 14);
    sl->setSpacing(8);
    sl->addWidget(new QLabel(QString("<b style='font-size:14px;color:%1;'>Bekende netwerken</b>").arg(fg), savedCard));
    auto *savedBox = new QWidget(savedCard);
    auto *savedRows = new QVBoxLayout(savedBox);
    savedRows->setContentsMargins(0, 0, 0, 0);
    savedRows->setSpacing(6);
    sl->addWidget(savedBox);
    showSavedWifi(savedBox, dark);
    vl->addWidget(savedCard);

    // Card 2: Metered Connection + Private DNS (Cloudflare / Quad9 / DNS-over-TLS)
    auto *dnsCard = new QWidget(page);
    dnsCard->setObjectName("netCard");
    dnsCard->setStyleSheet(cardStyle(dark));
    auto *dl = new QVBoxLayout(dnsCard);
    dl->setContentsMargins(16, 14, 16, 14);
    dl->setSpacing(10);

    dl->addWidget(new QLabel(QString("<b style='font-size:14px;color:%1;'>Datalimiet &amp; Privé-DNS (DNS-over-TLS)</b>").arg(fg), dnsCard));

    auto *meteredCb = new QCheckBox("Verbinding met datalimiet (beperkt achtergrond-updates en downloads)", dnsCard);
    meteredCb->setStyleSheet(QString("color:%1; font-size:13px;").arg(fg));
    meteredCb->setChecked(QSettings("Arento", "ArentoOS").value("network/metered", false).toBool());
    if (s_meteredWanted >= 0) // a change from an earlier visit is still waiting
        meteredCb->setChecked(s_meteredWanted == 1);
    QObject::connect(meteredCb, &QCheckBox::toggled, dnsCard, [meteredCb](bool on) {
        s_meteredWanted = on ? 1 : 0;
        applyNextMetered(meteredCb);
    });
    meteredCb->setEnabled(false); // until the connection to apply it to is known
    dl->addWidget(meteredCb);

    auto *dnsRow = new QHBoxLayout();
    auto *dnsCombo = new QComboBox(dnsCard);
    dnsCombo->addItems({
        "Automatisch (DHCP / Provider)",
        "Cloudflare Privacy DNS (1.1.1.1 / 1.0.0.1)",
        "Quad9 Malware-filter DNS (9.9.9.9 / 149.112.112.112)",
        "AdGuard Reclamefilter DNS (94.140.14.14)"
    });
    dnsCombo->setCurrentIndex(QSettings("Arento", "ArentoOS").value("network/dnsPreset", 0).toInt());
    auto *dotCb = new QCheckBox("DNS-over-TLS", dnsCard);
    dotCb->setStyleSheet(QString("color:%1; font-size:12px;").arg(fg));
    dotCb->setChecked(QSettings("Arento", "ArentoOS").value("network/dot", true).toBool());
    auto *applyDnsBtn = new QPushButton("DNS toepassen", dnsCard);
    applyDnsBtn->setStyleSheet(primaryBtnStyle());
    applyDnsBtn->setEnabled(false);
    dnsRow->addWidget(dnsCombo, 1);
    dnsRow->addWidget(dotCb);
    dnsRow->addWidget(applyDnsBtn);
    dl->addLayout(dnsRow);

    auto *dnsMsg = new QLabel(QString("<span style='color:%1;font-size:12px;'>Stelt DNS in via NetworkManager op 'actieve verbinding'.</span>")
        .arg(muted), dnsCard);
    dl->addWidget(dnsMsg);

    // One DNS change at a time, also across a reopened page: the last one applied must win
    static bool dnsChangeRunning = false;
    QObject::connect(applyDnsBtn, &QPushButton::clicked, dnsCard, [dnsCombo, dotCb, dnsMsg]() {
        if (dnsChangeRunning) {
            dnsMsg->setText("Er wordt nog een DNS-wijziging toegepast. Probeer het zo meteen opnieuw.");
            return;
        }
        const int idx = dnsCombo->currentIndex();
        const bool dot = dotCb->isChecked(); // as chosen at click time
        // Strict DNS-over-TLS needs the server name for certificate checks: "ip#name"
        auto withSni = [dot](const QString &ips, const QString &sni) {
            if (!dot) return ips;
            QStringList out;
            for (const QString &ip : ips.split(' ', Qt::SkipEmptyParts))
                out << ip + "#" + sni;
            return out.join(' ');
        };
        QString dns;
        if (idx == 1) dns = withSni("1.1.1.1 1.0.0.1", "cloudflare-dns.com");
        else if (idx == 2) dns = withSni("9.9.9.9 149.112.112.112", "dns.quad9.net");
        else if (idx == 3) dns = withSni("94.140.14.14 94.140.15.15", "dns.adguard.com");
        const QString done = dns.isEmpty()
            ? QStringLiteral("DNS teruggezet op Automatisch (DHCP) en toegepast.")
            : QString("DNS ingesteld op %1 %2 en toegepast.").arg(dns, dot ? "(DNS-over-TLS)" : "");
        dnsMsg->setText("DNS toepassen…");
        dnsChangeRunning = true;
        // qApp as context: closing the page must not kill the change half-way. The connection is
        // looked up now, because it may have changed since the page was opened.
        const QPointer<QLabel> msg(dnsMsg);
        withActiveConnection(qApp, [msg, idx, dot, dns, done](const QString &con) {
            if (con.isEmpty()) {
                dnsChangeRunning = false;
                if (msg)
                    msg->setText("Geen actieve NetworkManager-verbinding gevonden.");
                return;
            }
            const QStringList args = {"con", "modify", con, "ipv4.dns", dns,
                                      "ipv4.ignore-auto-dns", dns.isEmpty() ? "no" : "yes",
                                      "connection.dns-over-tls", !dns.isEmpty() && dot ? "2" : "0"};
            AsyncProc::run("nmcli", args, qApp, [msg, con, idx, dot, done](int code, const QString &, const QString &) {
                dnsChangeRunning = false;
                if (code == 0) {
                    QSettings st("Arento", "ArentoOS");
                    st.setValue("network/dnsPreset", idx);
                    st.setValue("network/dot", dot);
                    QProcess::startDetached("nmcli", {"con", "up", con});
                }
                if (msg)
                    msg->setText(code == 0 ? done : QStringLiteral("DNS instellen is mislukt."));
            }, 10000);
        });
    });

    vl->addWidget(dnsCard);
    vl->addStretch();

    AsyncProc::run("nmcli", {"-t", "-f", "NAME,DEVICE", "con", "show", "--active"}, page,
                   [activeCon, wStatus, dnsMsg, muted, meteredCb, applyDnsBtn](int, const QString &out, const QString &) {
        *activeCon = parseActiveConnection(out);
        meteredCb->setEnabled(true);
        applyDnsBtn->setEnabled(true);
        wStatus->setText(QString("<span style='color:%1;font-size:12px;'>Actieve verbinding: <b>%2</b></span>")
            .arg(muted, activeCon->isEmpty() ? QStringLiteral("Geen") : activeCon->toHtmlEscaped()));
        if (!activeCon->isEmpty())
            dnsMsg->setText(QString("<span style='color:%1;font-size:12px;'>Stelt DNS in via NetworkManager op '%2'.</span>")
                .arg(muted, activeCon->toHtmlEscaped()));
    }, 5000);
    return page;
}

// ============================================================================
// 2. Mobiele Hotspot met Live Wi-Fi QR-code
// ============================================================================
QWidget *createHotspotSubpage(bool dark, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    const QString fg = dark ? "#f4f4f5" : "#18181b";
    const QString muted = dark ? "#a1a1aa" : "#52525b";

    auto *card = new QWidget(page);
    card->setObjectName("netCard");
    card->setStyleSheet(cardStyle(dark));
    auto *hl = new QHBoxLayout(card);
    hl->setContentsMargins(18, 16, 18, 16);
    hl->setSpacing(20);

    auto *left = new QVBoxLayout();
    left->setSpacing(8);
    left->addWidget(new QLabel(QString("<b style='font-size:15px;color:%1;'>Wi-Fi Mobiele Hotspot</b><br>"
        "<span style='color:%2;font-size:12px;'>Deel je internetverbinding en scan de QR-code met je smartphone.</span>").arg(fg, muted), card));

    QSettings st("Arento", "ArentoOS");
    auto *ssidEdit = new QLineEdit(st.value("hotspot/ssid", "Arento-Hotspot").toString(), card);
    ssidEdit->setPlaceholderText("Netwerknaam (SSID)");
    // Generate an ephemeral CSPRNG hotspot password instead of a hardcoded default or plaintext QSettings key
    const char kAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
    QString genPw;
    genPw.reserve(12);
    for (int i = 0; i < 12; ++i)
        genPw.append(QLatin1Char(kAlphabet[QRandomGenerator::system()->bounded(int(sizeof(kAlphabet) - 1))]));
    auto *passEdit = new QLineEdit(genPw, card);
    passEdit->setEchoMode(QLineEdit::PasswordEchoOnEdit);
    passEdit->setPlaceholderText("Wachtwoord (min. 8 tekens)");
    left->addWidget(new QLabel(QString("<span style='color:%1;font-size:12px;'>Netwerknaam (SSID):</span>").arg(muted), card));
    left->addWidget(ssidEdit);
    left->addWidget(new QLabel(QString("<span style='color:%1;font-size:12px;'>WPA2/WPA3-wachtwoord:</span>").arg(muted), card));
    left->addWidget(passEdit);

    auto *btnRow = new QHBoxLayout();
    auto *startBtn = new QPushButton("Hotspot starten", card);
    startBtn->setStyleSheet(primaryBtnStyle());
    auto *stopBtn = new QPushButton("Stoppen", card);
    stopBtn->setStyleSheet(secondaryBtnStyle(dark));
    btnRow->addWidget(startBtn);
    btnRow->addWidget(stopBtn);
    btnRow->addStretch();
    left->addLayout(btnRow);

    auto *statusLbl = new QLabel(QString("<span style='color:%1;font-size:12px;'>Klaar om hotspot te starten via NetworkManager.</span>").arg(muted), card);
    left->addWidget(statusLbl);
    left->addStretch();

    // Right column: QR code preview
    auto *right = new QVBoxLayout();
    right->setAlignment(Qt::AlignCenter);
    auto *qrLbl = new QLabel(card);
    qrLbl->setFixedSize(164, 164);
    qrLbl->setAlignment(Qt::AlignCenter);
    qrLbl->setStyleSheet("background:white; color:#1a1a1a; border:1px solid #d4d4d8; border-radius:10px; padding:6px;");
    auto *qrCap = new QLabel(QString("<span style='color:%1;font-size:11px;'>Scan met telefooncamera</span>").arg(muted), card);
    qrCap->setAlignment(Qt::AlignCenter);
    right->addWidget(qrLbl);
    right->addWidget(qrCap);

    auto qrDir = std::make_shared<QTemporaryDir>();
    auto qrGeneration = std::make_shared<int>(0);
    auto refreshQr = [ssidEdit, passEdit, qrLbl, qrCap, qrDir, qrGeneration]() {
        const QString payload = wifiQrPayload(ssidEdit->text(), passEdit->text());
        const int generation = ++*qrGeneration;
        const QString path = qrDir->filePath(QString("qr%1.png").arg(generation));
        // Pass Wi-Fi payload via stdin instead of argv so hotspot secrets never appear in /proc/<pid>/cmdline
        AsyncProc::run("qrencode", {"-o", path, "-s", "6", "-m", "2"}, qrLbl,
                       [qrLbl, qrCap, qrGeneration, generation, path](int code, const QString &, const QString &) {
            const QPixmap px = code == 0 ? QPixmap(path) : QPixmap();
            QFile::remove(path);
            if (generation != *qrGeneration)
                return; // the text changed in the meantime
            qrCap->setVisible(!px.isNull());
            if (px.isNull()) {
                qrLbl->setWordWrap(true);
                qrLbl->setAlignment(Qt::AlignCenter);
                qrLbl->setText("Geen QR-code: installeer het pakket 'qrencode'.");
            } else {
                qrLbl->setPixmap(px.scaled(150, 150, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            }
        }, 2000, payload.toUtf8());
    };
    // One qrencode run after typing pauses, not one per keystroke
    auto *qrTimer = new QTimer(card);
    qrTimer->setSingleShot(true);
    qrTimer->setInterval(250);
    QObject::connect(qrTimer, &QTimer::timeout, card, refreshQr);
    // The code on screen (and one still being made) belongs to the old text: drop it at once
    auto qrChanged = [qrTimer, qrLbl, qrCap, qrGeneration] {
        ++*qrGeneration;
        qrLbl->clear();
        qrCap->hide();
        qrTimer->start();
    };
    QObject::connect(ssidEdit, &QLineEdit::textChanged, qrTimer, qrChanged);
    QObject::connect(passEdit, &QLineEdit::textChanged, qrTimer, qrChanged);
    refreshQr();

    QObject::connect(startBtn, &QPushButton::clicked, card, [ssidEdit, passEdit, statusLbl]() {
        const QString s = ssidEdit->text().trimmed();
        const QString p = passEdit->text();
        if (s.isEmpty() || p.size() < 8) {
            statusLbl->setText("<span style='color:#dc2626;'>SSID verplicht en wachtwoord minstens 8 tekens.</span>");
            return;
        }
        QSettings st2("Arento", "ArentoOS");
        st2.setValue("hotspot/ssid", s);
        st2.remove("hotspot/password");
        QProcess::startDetached("nmcli", {"dev", "wifi", "hotspot", "ssid", s, "password", p});
        statusLbl->setText(QString("<span style='color:#16a34a;'>Hotspot '%1' gestart — scan de QR-code om te verbinden.</span>").arg(s));
    });
    QObject::connect(stopBtn, &QPushButton::clicked, card, [card, statusLbl]() {
        // The profile name is NetworkManager's choice: look for the active hotspot profile (AP or shared ad-hoc)
        SysBackends::queryHotspot(card, [card, statusLbl](bool ok, const QString &uuid) {
            if (!ok) {
                statusLbl->setText("De hotspotstatus kon niet worden opgevraagd.");
                return;
            }
            if (uuid.isEmpty()) {
                statusLbl->setText("Er is geen actieve hotspot.");
                return;
            }
            AsyncProc::run("nmcli", {"con", "down", "uuid", uuid}, card, [statusLbl](int code, const QString &, const QString &) {
                statusLbl->setText(code == 0 ? "Hotspot gestopt." : "De hotspot kon niet worden gestopt.");
            }, 30000);
        });
    });

    hl->addLayout(left, 1);
    hl->addLayout(right);
    vl->addWidget(card);
    vl->addStretch();
    return page;
}

// ============================================================================
// 3. Ingebouwde VPN-client (WireGuard .conf & OpenVPN .ovpn)
// ============================================================================
QWidget *createVpnSubpage(bool dark, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    const QString fg = dark ? "#f4f4f5" : "#18181b";
    const QString muted = dark ? "#a1a1aa" : "#52525b";

    auto *card = new QWidget(page);
    card->setObjectName("netCard");
    card->setStyleSheet(cardStyle(dark));
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(10);

    auto *hdr = new QHBoxLayout();
    auto *vpnTitle = new QLabel(QString("<b style='font-size:15px;color:%1;'>VPN-verbindingen</b><br>"
        "<span style='color:%2;font-size:12px;'>Importeer .conf of .ovpn profielen met 1 klik en schakel via Snelle Instellingen.</span>").arg(fg, muted), card);
    vpnTitle->setWordWrap(true);
    hdr->addWidget(vpnTitle, 1);
    auto *importBtn = new QPushButton("+ VPN importeren", card);
    importBtn->setStyleSheet(primaryBtnStyle());
    auto *addVpnBtn = new QPushButton("+ VPN toevoegen", card);
    addVpnBtn->setStyleSheet(secondaryBtnStyle(dark));
    hdr->addWidget(addVpnBtn);
    hdr->addWidget(importBtn);
    cl->addLayout(hdr);

    auto *vpnList = new QListWidget(card);
    vpnList->setMinimumHeight(130);
    vpnList->setStyleSheet(dark
        ? "QListWidget { background:#202020; color:#f4f4f5; border:1px solid #3f3f46; border-radius:6px; padding:4px; }"
        : "QListWidget { background:#f8fafc; color:#18181b; border:1px solid #d4d4d8; border-radius:6px; padding:4px; }");
    cl->addWidget(vpnList);

    auto *actRow = new QHBoxLayout();
    auto *statusLbl = new QLabel(QString("<span style='color:%1;font-size:12px;'>Geen VPN-profiel geselecteerd.</span>").arg(muted), card);
    auto *upBtn = new QPushButton("Verbinden", card);
    upBtn->setStyleSheet(primaryBtnStyle());
    auto *downBtn = new QPushButton("Verbreken", card);
    downBtn->setStyleSheet(secondaryBtnStyle(dark));
    auto *delBtn = new QPushButton("Verwijderen", card);
    delBtn->setStyleSheet(secondaryBtnStyle(dark));
    actRow->addWidget(statusLbl, 1);
    actRow->addWidget(upBtn);
    actRow->addWidget(downBtn);
    actRow->addWidget(delBtn);
    cl->addLayout(actRow);

    auto fillVpnList = [vpnList](const QString &active, const QString &out) {
        vpnList->clear();
        QStringList activeSet;
        for (const QString &ln : active.split('\n', Qt::SkipEmptyParts))
            activeSet << SysBackends::splitNmcliTerse(ln).value(0);
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList p = SysBackends::splitNmcliTerse(ln);
            if (p.size() >= 2 && (p[1] == "vpn" || p[1] == "wireguard")) {
                const bool on = activeSet.contains(p[0]);
                auto *it = new QListWidgetItem(QString("%1   %2, %3")
                    .arg(p[0], p[1].toUpper(), on ? "verbonden" : "niet verbonden"));
                it->setIcon(WinIcons::fluentGlyph(on ? "check" : "lock", 16, vpnList->palette().color(QPalette::Text)));
                it->setData(Qt::UserRole, p[0]);
                vpnList->addItem(it);
            }
        }
        if (vpnList->count() == 0)
            vpnList->addItem("Nog geen VPN-profielen geïmporteerd. Klik op '+ VPN importeren (.conf / .ovpn)'.");
    };
    auto vpnGeneration = std::make_shared<int>(0);
    auto refreshVpns = [vpnList, vpnGeneration, fillVpnList]() {
        const int generation = ++*vpnGeneration;
        AsyncProc::run("nmcli", {"-t", "-f", "NAME", "con", "show", "--active"}, vpnList,
                       [vpnList, vpnGeneration, generation, fillVpnList](int, const QString &active, const QString &) {
            AsyncProc::run("nmcli", {"-t", "-f", "NAME,TYPE", "con", "show"}, vpnList,
                           [vpnGeneration, generation, fillVpnList, active](int, const QString &out, const QString &) {
                if (generation == *vpnGeneration)
                    fillVpnList(active, out);
            }, 5000);
        }, 5000);
    };

    // Import and delete may finish after this page was left: every open VPN page refreshes then
    static QList<std::pair<QPointer<QWidget>, std::function<void()>>> openVpnPages;
    openVpnPages.removeIf([](const auto &p) { return p.first.isNull(); });
    openVpnPages.append({QPointer<QWidget>(card), refreshVpns});
    auto refreshOpenPages = [] {
        for (const auto &p : std::as_const(openVpnPages)) {
            if (p.first)
                p.second();
        }
    };

    QObject::connect(addVpnBtn, &QPushButton::clicked, card, [card, refreshOpenPages] {
        if (AccessSettings::addVpnDialog(card->window()))
            refreshOpenPages();
    });
    QObject::connect(importBtn, &QPushButton::clicked, card, [card, statusLbl, refreshOpenPages]() {
        const QString path = QFileDialog::getOpenFileName(card, "VPN-profiel importeren",
            QDir::homePath(), "VPN Configuratie (*.conf *.ovpn);;Alle bestanden (*)");
        if (path.isEmpty()) return;
        const bool isWg = path.endsWith(".conf", Qt::CaseInsensitive);
        const QString type = isWg ? "wireguard" : "openvpn";
        statusLbl->setText("VPN-profiel importeren…");
        QPointer<QWidget> alive(card);
        AsyncProc::run("nmcli", {"connection", "import", "type", type, "file", path}, qApp,
                       [alive, statusLbl, refreshOpenPages, type, path](int code, const QString &, const QString &err) {
            if (code == 0)
                refreshOpenPages();
            if (!alive)
                return;
            if (code == 0) {
                statusLbl->setText(QString("<span style='color:#16a34a;'>%1-profiel '%2' geïmporteerd!</span>")
                    .arg(type.toUpper(), QFileInfo(path).fileName()));
            } else {
                statusLbl->setText(QString("<span style='color:#dc2626;'>Import mislukt: %1</span>").arg(err.isEmpty() ? "controleer wireguard-tools / network-manager-openvpn" : err.left(90)));
            }
        }, 30000);
    });
    QObject::connect(upBtn, &QPushButton::clicked, card, [vpnList, statusLbl, refreshVpns]() {
        auto *it = vpnList->currentItem();
        if (!it || it->data(Qt::UserRole).toString().isEmpty()) return;
        const QString name = it->data(Qt::UserRole).toString();
        statusLbl->setText("Verbinden met VPN " + name + "...");
        AsyncProc::run("env", {"LC_ALL=C.UTF-8", "nmcli", "con", "up", name}, vpnList, [statusLbl, name, refreshVpns](int code, const QString &, const QString &err) {
            refreshVpns();
            // A VPN that never stores its password: ask for it and pass it on through stdin
            if (code != 0 && err.contains("secret", Qt::CaseInsensitive)) {
                bool ok = false;
                const QString password = QInputDialog::getText(statusLbl->window(), "VPN " + name, "Wachtwoord:", QLineEdit::Password, QString(), &ok);
                const QString key = ok ? QInputDialog::getText(statusLbl->window(), "VPN " + name, "Gedeelde sleutel (alleen voor L2TP, anders leeg laten):", QLineEdit::Password, QString(), &ok) : QString();
                if (!ok || password.isEmpty()) {
                    statusLbl->setText("Verbinden met " + name + " is geannuleerd.");
                    return;
                }
                QByteArray secrets = "vpn.secrets.password:" + password.toUtf8() + '\n';
                if (!key.isEmpty())
                    secrets += "vpn.secrets.ipsec-psk:" + key.toUtf8() + '\n';
                AsyncProc::run("nmcli", {"con", "up", name, "passwd-file", "/dev/stdin"}, statusLbl, [statusLbl, name, refreshVpns](int again, const QString &, const QString &why) {
                    statusLbl->setText(again == 0 ? "Verbonden met VPN " + name : "Verbinden met " + name + " mislukt: " + why.left(80));
                    refreshVpns();
                }, 60000, secrets);
                return;
            }
            statusLbl->setText(code == 0 ? "Verbonden met VPN " + name : "Verbinden met " + name + " mislukt: " + err.left(80));
        }, 60000);
    });
    QObject::connect(downBtn, &QPushButton::clicked, card, [vpnList, statusLbl, refreshVpns]() {
        auto *it = vpnList->currentItem();
        if (!it || it->data(Qt::UserRole).toString().isEmpty()) return;
        const QString name = it->data(Qt::UserRole).toString();
        AsyncProc::run("nmcli", {"con", "down", name}, vpnList, [statusLbl, name, refreshVpns](int code, const QString &, const QString &) {
            if (statusLbl)
                statusLbl->setText(code == 0 ? "VPN " + name + " verbroken." : "Verbreken van " + name + " mislukt.");
            refreshVpns();
        }, 30000);
    });
    QObject::connect(delBtn, &QPushButton::clicked, card, [card, vpnList, statusLbl, refreshOpenPages]() {
        auto *it = vpnList->currentItem();
        if (!it || it->data(Qt::UserRole).toString().isEmpty()) return;
        const QString name = it->data(Qt::UserRole).toString();
        statusLbl->setText("VPN " + name + " verwijderen…");
        QPointer<QWidget> alive(card);
        AsyncProc::run("nmcli", {"con", "delete", name}, qApp,
                       [alive, statusLbl, refreshOpenPages, name](int code, const QString &, const QString &) {
            refreshOpenPages();
            if (!alive)
                return;
            statusLbl->setText(code == 0 ? "VPN " + name + " verwijderd." : "Verwijderen van VPN " + name + " is mislukt.");
        }, 10000);
    });

    refreshVpns();
    vl->addWidget(card);
    vl->addStretch();
    return page;
}

// ============================================================================
// 4. Extern Bureaublad (RDP / VNC / RustDesk)
// ============================================================================
QWidget *createRemoteDesktopSubpage(bool dark, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *vl = new QVBoxLayout(page);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(10);

    const QString fg = dark ? "#f4f4f5" : "#18181b";
    const QString muted = dark ? "#a1a1aa" : "#52525b";

    // Card 1: Outgoing RDP / VNC connection to Windows / Linux PCs
    auto *clientCard = new QWidget(page);
    clientCard->setObjectName("netCard");
    clientCard->setStyleSheet(cardStyle(dark));
    auto *cl = new QVBoxLayout(clientCard);
    cl->setContentsMargins(16, 14, 16, 14);
    cl->setSpacing(8);

    cl->addWidget(new QLabel(QString("<b style='font-size:15px;color:%1;'>Verbinden met een andere pc (RDP / VNC)</b><br>"
        "<span style='color:%2;font-size:12px;'>Neem een andere pc via RDP of VNC direct over.</span>").arg(fg, muted), clientCard));

    auto *row1 = new QHBoxLayout();
    auto *protoCombo = new QComboBox(clientCard);
    protoCombo->addItems({"RDP (Windows Extern Bureaublad)", "VNC (andere apparaten)"});
    auto *hostEdit = new QLineEdit(clientCard);
    hostEdit->setPlaceholderText("IP-adres of hostnaam (bv. 192.168.1.50)");
    auto *userEdit = new QLineEdit(clientCard);
    userEdit->setPlaceholderText("Gebruikersnaam (optioneel)");
    row1->addWidget(protoCombo);
    row1->addWidget(hostEdit, 2);
    row1->addWidget(userEdit, 1);
    cl->addLayout(row1);

    auto *row2 = new QHBoxLayout();
    auto *clientStatus = new QLabel(QString("<span style='color:%1;font-size:12px;'>Gebruikt xfreerdp / Remmina voor directe verbinding.</span>").arg(muted), clientCard);
    auto *connBtn = new QPushButton("Verbinden", clientCard);
    connBtn->setStyleSheet(primaryBtnStyle());
    row2->addWidget(clientStatus, 1);
    row2->addWidget(connBtn);
    cl->addLayout(row2);

    QObject::connect(connBtn, &QPushButton::clicked, clientCard, [protoCombo, hostEdit, userEdit, clientStatus]() {
        const QString host = hostEdit->text().trimmed();
        if (host.isEmpty()) {
            clientStatus->setText("<span style='color:#dc2626;'>Vul eerst een IP-adres of hostnaam in.</span>");
            return;
        }
        const bool isRdp = (protoCombo->currentIndex() == 0);
        if (isRdp) {
            const QString client = pickRdpClient([](const QString &name) {
                return !QStandardPaths::findExecutable(name).isEmpty();
            });
            if (client == "remmina") {
                QProcess::startDetached("remmina", {"-c", "rdp://" + host});
                clientStatus->setText("<span style='color:#16a34a;'>Remmina RDP gestart naar " + host + ".</span>");
            } else if (!client.isEmpty()) {
                QStringList args = {"/v:" + host, "/dynamic-resolution", "+clipboard"};
                if (!userEdit->text().trimmed().isEmpty())
                    args << ("/u:" + userEdit->text().trimmed());
                if (startRdpTerminal(QStringList{client} + args, host))
                    clientStatus->setText("RDP-client geopend voor " + host + ". Meld aan in het sessievenster.");
                else
                    clientStatus->setText("De RDP-client kon niet worden gestart.");
            } else {
                clientStatus->setText("Installeer 'freerdp3-x11' (of 'freerdp2-x11' / 'remmina') via Arento Store / terminal.");
            }
        } else {
            if (!runCmd("which", {"remmina"}).isEmpty()) {
                QProcess::startDetached("remmina", {"-c", "vnc://" + host});
                clientStatus->setText("<span style='color:#16a34a;'>VNC-sessie gestart naar " + host + ".</span>");
            } else {
                clientStatus->setText("Installeer 'remmina' of 'tigervnc-viewer' voor VNC-verbindingen.");
            }
        }
    });
    vl->addWidget(clientCard);

    // Card 2: Incoming Screen Sharing (x11vnc + RustDesk)
    auto *hostCard = new QWidget(page);
    hostCard->setObjectName("netCard");
    hostCard->setStyleSheet(cardStyle(dark));
    auto *hl = new QVBoxLayout(hostCard);
    hl->setContentsMargins(16, 14, 16, 14);
    hl->setSpacing(8);

    const QString myIp = localIpAddress();
    hl->addWidget(new QLabel(QString("<b style='font-size:15px;color:%1;'>Mijn Arento-scherm delen (Externe hulp)</b><br>"
        "<span style='color:%2;font-size:12px;'>Jouw lokale IP-adres: <b>%3</b> (poort 5900 voor VNC)</span>").arg(fg, muted, myIp), hostCard));

    auto *shareRow = new QHBoxLayout();
    auto *vncStartBtn = new QPushButton("VNC-schermdeling starten", hostCard);
    vncStartBtn->setStyleSheet(primaryBtnStyle());
    auto *vncStopBtn = new QPushButton("Delen stoppen", hostCard);
    vncStopBtn->setStyleSheet(secondaryBtnStyle(dark));
    auto *rustBtn = new QPushButton("RustDesk openen / installeren", hostCard);
    rustBtn->setStyleSheet(secondaryBtnStyle(dark));
    shareRow->addWidget(vncStartBtn);
    shareRow->addWidget(vncStopBtn);
    shareRow->addWidget(rustBtn);
    shareRow->addStretch();
    hl->addLayout(shareRow);

    auto *hostStatus = new QLabel(QString("<span style='color:%1;font-size:12px;'>Schermdeling is standaard uitgeschakeld voor jouw veiligheid.</span>").arg(muted), hostCard);
    hl->addWidget(hostStatus);

    QObject::connect(vncStartBtn, &QPushButton::clicked, hostCard, [hostStatus, hostCard]() {
        if (runCmd("which", {"x11vnc"}).isEmpty()) {
            hostStatus->setText("Installeer 'x11vnc' om lokaal VNC-schermdelen te gebruiken.");
            return;
        }
        bool ok = false;
        const QString pw = QInputDialog::getText(hostCard, "VNC-wachtwoord instellen",
            "Kies een sessiewachtwoord (min. 6 tekens) om je scherm veilig te delen:",
            QLineEdit::Password, "", &ok);
        if (!ok || pw.size() < 6) {
            hostStatus->setText("Schermdeling geannuleerd — wachtwoord van minstens 6 tekens is vereist.");
            return;
        }
        const QString cfgDir = QDir::homePath() + "/.config/arento";
        const QString pwFile = cfgDir + "/vnc.passwd";
        QDir().mkpath(cfgDir);
        QFile::setPermissions(cfgDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        // Remove any prior file, create empty, lock permissions to 0600 before writing the secret.
        QFile::remove(pwFile);
        QFile f(pwFile);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            f.write((pw + "\n").toUtf8());
            f.close();
            const QString disp = qEnvironmentVariable("DISPLAY", ":0");
            // Bind to localhost by default (use SSH tunnel / Tailscale) instead of exposing unencrypted VNC on 0.0.0.0.
            QProcess::startDetached("x11vnc", {"-display", disp, "-localhost", "-forever", "-shared", "-passwdfile", pwFile});
            hostStatus->setText("<span style='color:#16a34a;'>Lokale VNC-schermdeling actief op 127.0.0.1:5900 (gebruik SSH-tunnel)</span>");
        }
    });
    QObject::connect(vncStopBtn, &QPushButton::clicked, hostCard, [hostStatus]() {
        QProcess::startDetached("pkill", {"-x", "x11vnc"});
        QFile::remove(QDir::homePath() + "/.config/arento/vnc.passwd");
        hostStatus->setText("VNC-schermdeling gestopt en wachtwoordbestand gewist.");
    });
    QObject::connect(rustBtn, &QPushButton::clicked, hostCard, [hostStatus]() {
        if (!runCmd("which", {"rustdesk"}).isEmpty()) {
            QProcess::startDetached("rustdesk", {});
            hostStatus->setText("RustDesk geopend.");
        } else {
            QProcess::startDetached("flatpak", {"run", "com.rustdesk.RustDesk"});
            hostStatus->setText("RustDesk starten (installeer via Arento Store / Flathub indien nog niet aanwezig).");
        }
    });

    vl->addWidget(hostCard);
    vl->addStretch();
    return page;
}

} // namespace Network
