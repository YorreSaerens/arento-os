#include "security.h"
#include "systemtools.h"
#include "appprocess.h"
#include "icons.h"
#include "theme.h"
#include "asyncproc.h"
#include "powersecurity.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QProgressBar>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QFileDialog>
#include <QApplication>
#include <QClipboard>
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QEventLoop>
#include <QTimer>
#include <QApplication>

UacDialog::UacDialog(const QString &actionTitle, const QString &commandPreview, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle("Gebruikersaccountbeheer (Arento UAC)");
    setFixedWidth(440);
    setModal(true);
    setStyleSheet(
        "QDialog { background: #ffffff; color: #1a1a1a; }"
        "QWidget#uacHdr { background: #0067c0; color: white; }"
        "QLineEdit { background: #f8f9fb; color: #1a1a1a; border: 1px solid #d4d4d8; border-bottom: 2px solid #0067c0; border-radius: 6px; padding: 8px 10px; font-size: 13px; }"
        "QPushButton#yesBtn { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 22px; font-weight: bold; font-size: 13px; }"
        "QPushButton#yesBtn:hover { background: #1975c5; }"
        "QPushButton#noBtn { background: #f3f4f6; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 8px 22px; font-size: 13px; }");

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *hdr = new QWidget(this);
    hdr->setObjectName("uacHdr");
    auto *hl = new QHBoxLayout(hdr);
    hl->setContentsMargins(20, 16, 20, 16);
    auto *shield = new QLabel(hdr);
    shield->setPixmap(WinIcons::privacyShield(32).pixmap(32, 32));
    shield->setStyleSheet("background: transparent;");
    auto *ht = new QLabel(QString("<b style='font-size:15px;'>Wilt u toestaan dat deze app wijzigingen aanbrengt?</b><br>"
                                  "<span style='font-size:12px; color:#e0f2fe;'>%1</span>").arg(actionTitle.toHtmlEscaped()), hdr);
    ht->setWordWrap(true);
    ht->setStyleSheet("background: transparent; color: white;");
    hl->addWidget(shield);
    hl->addSpacing(10);
    hl->addWidget(ht, 1);
    root->addWidget(hdr);

    auto *body = new QWidget(this);
    auto *bl = new QVBoxLayout(body);
    bl->setContentsMargins(20, 16, 20, 18);
    bl->setSpacing(10);

    auto *cmdLbl = new QLabel(QString("Opdracht: <code>%1</code>").arg(commandPreview.toHtmlEscaped()), body);
    cmdLbl->setWordWrap(true);
    cmdLbl->setStyleSheet("font-size: 11px; color: #52525b;");
    bl->addWidget(cmdLbl);

    bl->addWidget(new QLabel("<b>Beheerderswachtwoord invoeren:</b>", body));
    m_passEdit = new QLineEdit(body);
    m_passEdit->setEchoMode(QLineEdit::Password);
    m_passEdit->setPlaceholderText("Wachtwoord van uw account...");
    bl->addWidget(m_passEdit);

    auto *btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto *noBtn = new QPushButton("Nee", body);
    noBtn->setObjectName("noBtn");
    auto *yesBtn = new QPushButton("Ja (Beheerder)", body);
    yesBtn->setObjectName("yesBtn");
    yesBtn->setDefault(true);
    connect(noBtn, &QPushButton::clicked, this, &QDialog::reject);
    connect(yesBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(noBtn);
    btnRow->addWidget(yesBtn);
    bl->addLayout(btnRow);
    root->addWidget(body);

    m_passEdit->setFocus();
}

QString UacDialog::password() const
{
    return m_passEdit ? m_passEdit->text() : QString();
}

namespace Security {

bool runElevatedCommand(const QString &actionTitle, const QString &program,
                        const QStringList &args, QWidget *parent, QString *outputOut, int timeoutMs)
{
    // Prefer native PolicyKit (pkexec) when policy is installed; fall back to Arento UAC + sudo -S
    const bool hasPkexec = !QStandardPaths::findExecutable("pkexec").isEmpty()
                        && qEnvironmentVariableIsSet("DISPLAY")
                        && QFile::exists("/usr/share/polkit-1/actions/org.arento.policy");

    QProcess proc;
    QString password;
    if (hasPkexec) {
        QStringList pkArgs = {program};
        pkArgs.append(args);
        proc.start("pkexec", pkArgs);
    } else {
        UacDialog dlg(actionTitle, program + " " + args.join(' '), parent);
        if (dlg.exec() != QDialog::Accepted)
            return false;
        password = dlg.password();
        // -k: ignore the cached credentials so sudo always consumes the password from stdin
        // itself (otherwise it would be forwarded to the elevated program's stdin);
        // --: the program name can never be parsed as a sudo option.
        QStringList sudoArgs = {"-k", "-S", "-p", "", "--", program};
        sudoArgs.append(args);
        proc.start("sudo", sudoArgs);
    }

    if (!proc.waitForStarted(3000))
        return false;

    if (!hasPkexec) {
        proc.write((password + "\n").toUtf8());
        proc.closeWriteChannel();
    }

    // Non-blocking event loop keeps desktop responsive during long admin tasks
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    bool timedOut = false;
    QObject::connect(&proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&]() {
        timedOut = true;
        proc.kill();
        loop.quit();
    });
    timer.start(timeoutMs);
    if (proc.state() != QProcess::NotRunning)
        loop.exec();

    if (outputOut)
        *outputOut = QString::fromUtf8(proc.readAllStandardOutput() + proc.readAllStandardError()).trimmed();
    return !timedOut && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0;
}

// Asks what to do with the threats of a scan and reports what could not be moved
static void offerQuarantine(const QList<PowerSecurity::DetectedThreat> &threats, QWidget *parent)
{
    QStringList lines;
    for (const auto &t : threats)
        lines << QString("%1\n    %2").arg(t.path, t.name);
    QMessageBox box(QMessageBox::Warning, "Arento Beveiliging — Bedreiging gedetecteerd!",
                    QString("%1 bedreiging(en) gevonden. In quarantaine kunnen de bestanden niet meer worden uitgevoerd; "
                            "je kunt ze later terugzetten of verwijderen via Instellingen › Privacy en beveiliging.").arg(threats.size()),
                    QMessageBox::NoButton, parent);
    box.setInformativeText(lines.mid(0, 8).join('\n') + (lines.size() > 8 ? QString("\n… en nog %1").arg(lines.size() - 8) : QString()));
    box.setTextFormat(Qt::PlainText);
    auto *quarantine = box.addButton("In quarantaine plaatsen", QMessageBox::AcceptRole);
    box.addButton("Niets doen", QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() != quarantine)
        return;
    QStringList failed;
    for (const auto &t : threats) {
        if (!PowerSecurity::QuarantineManager::quarantineFile(t.path, t.name))
            failed << t.path;
    }
    if (!failed.isEmpty())
        QMessageBox::warning(parent, "Arento Beveiliging",
                             "Deze bestanden konden niet in quarantaine worden geplaatst (geen rechten of al verdwenen):\n" + failed.join('\n'));
}

void scanPathWithClamAV(const QString &path, QWidget *parent, const std::function<void()> &onDone)
{
    if (QStandardPaths::findExecutable("clamscan").isEmpty()) {
        if (QMessageBox::question(parent, "Arento Beveiliging",
                "Er is nog geen virusscanner.\nWil je die nu installeren?",
                QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
            QProcess::startDetached("x-terminal-emulator", {"-e", "sh", "-c",
                "sudo apt-get update && sudo apt-get install -y clamav && sudo freshclam; read -p 'Klaar. Druk op Enter...'"});
        }
        if (onDone) onDone();
        return;
    }
    QPointer<QWidget> safeParent(parent);
    QObject *ctx = parent ? static_cast<QObject *>(parent) : static_cast<QObject *>(qApp);
    AsyncProc::run("clamscan", {"--no-summary", "--infected", "-r",
                                "--exclude-dir=^" + QRegularExpression::escape(PowerSecurity::QuarantineManager::quarantineDir()),
                                "--", path}, ctx,
                   [safeParent, path, onDone](int code, const QString &out, const QString &err) {
        if (onDone) onDone();
        const auto threats = PowerSecurity::parseClamscanThreats(out);
        if (code == 0) {
            QMessageBox::information(safeParent, "Arento Beveiliging", QString("Geen bedreigingen gevonden in:\n%1").arg(path));
        } else if (code == 1 && !threats.isEmpty()) {
            offerQuarantine(threats, safeParent);
            if (onDone && safeParent) onDone(); // the number of quarantined files has changed
        } else if (code == 1) {
            QMessageBox::warning(safeParent, "Arento Beveiliging — Bedreiging gedetecteerd!", out.isEmpty() ? "Malware gedetecteerd." : out);
        } else {
            const QString msg = err.trimmed().isEmpty() ? out.trimmed() : err.trimmed();
            QMessageBox::warning(safeParent, "Arento Beveiliging — Scanfout",
                                 msg.isEmpty() ? QString("De scan is mislukt (foutcode %1). Misschien zijn de virusgegevens nog niet bijgewerkt. Probeer het straks opnieuw.").arg(code) : msg);
        }
    });
}

static bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

static QString hashPinLegacyV1(const QString &pin)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(("arento-pin-v1:" + pin).toUtf8(), QCryptographicHash::Sha256).toHex());
}

static QString hashPinIterated(const QString &pin, const QByteArray &salt, int rounds, const char *versionPrefix)
{
    QByteArray cur = salt + ":arento-pin:" + pin.toUtf8();
    for (int i = 0; i < rounds; ++i)
        cur = QCryptographicHash::hash(cur, QCryptographicHash::Sha256);
    return QString("%1:%2:%3").arg(QLatin1String(versionPrefix), QString::fromLatin1(salt.toHex()), QString::fromLatin1(cur.toHex()));
}

bool hasPinConfigured()
{
    return !QSettings("Arento", "ArentoOS").value("security/pinHash").toString().isEmpty();
}

void setPin(const QString &pin)
{
    QByteArray salt(16, Qt::Uninitialized);
    for (int i = 0; i < 16; ++i)
        salt[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xFF);
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("security/pinHash", hashPinIterated(pin, salt, 100000, "v3"));
    cfg.sync();
    QFile::setPermissions(cfg.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}

void clearPin()
{
    QSettings("Arento", "ArentoOS").remove("security/pinHash");
}

bool verifyPin(const QString &pin)
{
    const QString saved = QSettings("Arento", "ArentoOS").value("security/pinHash").toString();
    if (saved.isEmpty()) return false;
    if (saved.startsWith("v3:") || saved.startsWith("v2:")) {
        const QStringList parts = saved.split(':');
        if (parts.size() != 3) return false;
        const int rounds = saved.startsWith("v3:") ? 100000 : 10000;
        const char *pfx = saved.startsWith("v3:") ? "v3" : "v2";
        const QByteArray salt = QByteArray::fromHex(parts[1].toLatin1());
        const bool ok = constantTimeEquals(saved.toUtf8(), hashPinIterated(pin, salt, rounds, pfx).toUtf8());
        if (ok && saved.startsWith("v2:"))
            setPin(pin); // Upgrade v2 (10k) to v3 (100k) on successful verification
        return ok;
    }
    const bool ok = constantTimeEquals(saved.toUtf8(), hashPinLegacyV1(pin).toUtf8());
    if (ok)
        setPin(pin); // Upgrade legacy v1 hash to v3 on successful verification
    return ok;
}

QStringList parseLuksDevices(const QString &lsblkOut)
{
    QStringList devs;
    for (const QString &raw : lsblkOut.split('\n', Qt::SkipEmptyParts)) {
        const QStringList p = raw.simplified().split(' ');
        if (p.size() >= 2 && p[1].compare("crypto_LUKS", Qt::CaseInsensitive) == 0)
            devs << p[0];
    }
    return devs;
}

bool enrollTpm2ForLuks(const QString &luksDev, QWidget *parent)
{
    if (QStandardPaths::findExecutable("systemd-cryptenroll").isEmpty()) {
        QMessageBox::information(parent, "TPM2-ontgrendeling",
                                 "Automatisch ontgrendelen met de TPM-chip kan op dit systeem niet worden ingesteld: "
                                 "het onderdeel voor sleutelbeheer ontbreekt. De versleuteling zelf blijft actief.");
        return false;
    }
    QString out;
    const bool ok = runElevatedCommand("TPM2 automatische ontgrendeling registreren voor " + luksDev,
                                       "systemd-cryptenroll", {"--tpm2-device=auto", luksDev}, parent, &out, 60000);
    if (ok)
        QMessageBox::information(parent, "TPM2 geregistreerd", "TPM2-chip is gekoppeld aan " + luksDev + ".");
    return ok;
}

bool generateLuksRecoveryKey(const QString &luksDev, QWidget *parent)
{
    if (QStandardPaths::findExecutable("systemd-cryptenroll").isEmpty()) {
        QMessageBox::information(parent, "Herstelsleutel",
                                 "Een herstelsleutel aanmaken is op dit systeem niet mogelijk: "
                                 "het onderdeel voor sleutelbeheer ontbreekt. De versleuteling zelf blijft actief.");
        return false;
    }
    QString out;
    if (!runElevatedCommand("LUKS2-herstelsleutel aanmaken voor " + luksDev,
                            "systemd-cryptenroll", {"--recovery-key", luksDev}, parent, &out, 60000))
        return false;

    const QString key = out.trimmed().isEmpty() ? "(Er is geen herstelsleutel ontvangen)" : out.trimmed();
    QMessageBox box(parent);
    box.setWindowTitle("Herstelsleutel (bewaar deze veilig)");
    box.setText("<b>Je nieuwe herstelsleutel voor " + luksDev.toHtmlEscaped() + ":</b>\n\n" + key);
    auto *copyBtn = box.addButton("Kopiëren", QMessageBox::ActionRole);
    auto *saveBtn = box.addButton("Opslaan als .txt...", QMessageBox::ActionRole);
    box.addButton(QMessageBox::Ok);
    box.exec();
    if (box.clickedButton() == copyBtn) {
        QApplication::clipboard()->setText(key);
    } else if (box.clickedButton() == saveBtn) {
        const QString p = QFileDialog::getSaveFileName(parent, "Herstelsleutel opslaan",
            QDir::homePath() + "/arento-luks2-herstelsleutel.txt", "Tekstbestand (*.txt)");
        if (!p.isEmpty()) {
            QFile f(p);
            if (f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                f.write(("Arento OS LUKS2 Herstelsleutel (" + luksDev + "):\n" + key + "\n").toUtf8());
            }
        }
    }
    return true;
}

} // namespace Security

// ============================================================================
// SecurityCenterApp (Arento Beveiliging — Windows Security-equivalent)
// ============================================================================
SecurityCenterApp::SecurityCenterApp(QWidget *parent)
    : QWidget(parent)
{
    setWindowTitle("Arento Beveiliging");
    resize(860, 580);

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(24, 18, 24, 18);
    vl->setSpacing(14);

    auto *hdr = new QHBoxLayout();
    auto *hdrIcon = new QLabel(this);
    hdrIcon->setPixmap(WinIcons::privacyShield(28).pixmap(28, 28));
    hdr->addWidget(hdrIcon);
    hdr->addWidget(new QLabel("<b style='font-size:22px;'>Arento Beveiliging</b>", this));
    hdr->addStretch();
    auto *refBtn = new QPushButton("Status vernieuwen", this);
    refBtn->setFocusPolicy(Qt::NoFocus);
    connect(refBtn, &QPushButton::clicked, this, &SecurityCenterApp::refreshStatus);
    hdr->addWidget(refBtn);
    vl->addLayout(hdr);

    auto *grid = new QGridLayout();
    grid->setSpacing(12);

    auto makeSecCard = [&](const QString &icon, const QString &title, QLabel *&statusLbl,
                           const QString &btnText, std::function<void()> onClick) {
        auto *card = new QWidget(this);
        card->setObjectName("secCard");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(18, 16, 18, 16);
        cl->setSpacing(8);
        auto *head = new QHBoxLayout();
        head->setSpacing(10);
        auto *glyph = new QLabel(card);
        glyph->setProperty("secGlyph", icon); // painted in setDarkTheme
        auto *name = new QLabel(QString("<b style='font-size:14px;'>%1</b>").arg(title), card);
        head->addWidget(glyph);
        head->addWidget(name, 1);
        cl->addLayout(head);
        statusLbl = new QLabel("Controleren...", card);
        statusLbl->setWordWrap(true);
        statusLbl->setStyleSheet("font-size: 12px; color: #71717a;");
        auto *b = new QPushButton(btnText, card);
        b->setObjectName("primaryBtn");
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QPushButton::clicked, this, onClick);
        cl->addWidget(statusLbl);
        cl->addStretch();
        cl->addWidget(b, 0, Qt::AlignLeft);
        return card;
    };

    // Card 1: Firewall via UAC
    grid->addWidget(makeSecCard("globe", "Firewall & Netwerkbeveiliging", m_fwStatus,
        "Firewall in- of uitschakelen", [this] {
            QString out;
            const QStringList ufwArgs = m_ufwActive
                ? QStringList{"disable"}
                : QStringList{"--force", "enable"};
            if (Security::runElevatedCommand(
                    m_ufwActive ? "Firewall uitschakelen" : "Firewall inschakelen",
                    "ufw", ufwArgs, this, &out)) {
                m_ufwActive = !m_ufwActive;
                m_scanLog->setText("Firewall bijgewerkt: " + out.left(80));
            }
            refreshStatus();
        }), 0, 0);

    // Card 2: Malware Scanner (ClamAV)
    grid->addWidget(makeSecCard("search", "Virus- & Bedreigingsbeveiliging", m_avStatus,
        "Snelle scan (Downloads)", [this] {
            m_scanBar->show();
            m_scanLog->setText("Downloads scannen...");
            Security::scanPathWithClamAV(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), this, [this] {
                m_scanBar->hide();
                m_scanLog->setText("Klaar.");
                refreshStatus();
            });
        }), 0, 1);

    // Card 3: App Sandboxing (AppArmor + Flatpak)
    grid->addWidget(makeSecCard("apps", "App-beveiliging", m_sbStatus,
        "App-machtigingen beheren", [this] {
            AppProcess::launch("settings", {}, "app-permissions");
        }), 1, 0);

    // Card 4: Disk Encryption (LUKS2 / TPM 2.0 + Recovery Key via systemd-cryptenroll)
    grid->addWidget(makeSecCard("lock", "Apparaatversleuteling", m_encStatus,
        "Versleuteling beheren...", [this] {
            // The volumes come from the last status refresh: no waiting on lsblk here, and no
            // callback that could open a dialog after the window has been closed
            if (!m_luksDevs.isEmpty() && !QFileInfo::exists(m_luksDevs.first()))
                m_luksDevs.clear(); // unplugged since the last scan
            if (m_luksDevs.isEmpty()) {
                // A volume may have been plugged in since: look again. The answer only goes to the
                // status line, so nothing pops up after the window has been left.
                m_scanLog->setText("Versleutelde volumes zoeken...");
                const int scan = property("luksGen").toInt() + 1; // shared with refreshStatus
                setProperty("luksGen", scan);
                AsyncProc::run("lsblk", {"-rn", "-o", "PATH,FSTYPE"}, this, [this, scan](int code, const QString &out, const QString &) {
                    if (property("luksGen").toInt() != scan)
                        return;
                    if (code != 0) {
                        m_scanLog->setText("Schijven controleren is mislukt. Probeer het opnieuw.");
                        return;
                    }
                    m_luksDevs = Security::parseLuksDevices(out);
                    m_scanLog->setText(m_luksDevs.isEmpty()
                        ? QStringLiteral("Deze schijf is niet versleuteld. Kies bij de installatie voor 'Schijf versleutelen'.")
                        : "Versleuteld volume gevonden: " + m_luksDevs.first() + ". Klik nogmaals om het te beheren.");
                }, 5000);
                return;
            }
            const QString dev = m_luksDevs.first();
            QMessageBox dlg(this);
            dlg.setWindowTitle("Apparaatversleuteling (" + dev + ")");
            dlg.setText("Kies een actie voor versleuteld volume <b>" + dev + "</b>:");
            auto *tpmBtn = dlg.addButton("Automatisch ontgrendelen instellen", QMessageBox::ActionRole);
            auto *keyBtn = dlg.addButton("Herstelsleutel aanmaken...", QMessageBox::ActionRole);
            dlg.addButton(QMessageBox::Cancel);
            dlg.exec();
            if (dlg.clickedButton() == tpmBtn) Security::enrollTpm2ForLuks(dev, this);
            else if (dlg.clickedButton() == keyBtn) Security::generateLuksRecoveryKey(dev, this);
            refreshStatus();
        }), 1, 1);

    vl->addLayout(grid);
    vl->addWidget(SystemTools::virusCards(this));
    vl->addWidget(SystemTools::cameraBlockCard(this));
    vl->addStretch();

    m_scanBar = new QProgressBar(this);
    m_scanBar->setRange(0, 0);
    m_scanBar->setFixedHeight(6);
    m_scanBar->setTextVisible(false);
    m_scanBar->hide();
    m_scanLog = new QLabel("Alles wordt op deze computer gecontroleerd. Er wordt niets verzonden.", this);
    m_scanLog->setStyleSheet("font-size: 12px; color: #71717a;");
    vl->addWidget(m_scanBar);
    vl->addWidget(m_scanLog);

    // Off until lsblk has told which volumes are encrypted
    m_encStatus->parentWidget()->findChild<QPushButton *>()->setEnabled(false);
    refreshStatus();
    setDarkTheme(false);
}

void SecurityCenterApp::refreshStatus()
{
    // 1. Firewall status (read /etc/ufw/ufw.conf because 'ufw status' requires root on Debian)
    if (!QStandardPaths::findExecutable("ufw").isEmpty() || QFile::exists("/etc/ufw/ufw.conf")) {
        bool enabled = false;
        QFile conf("/etc/ufw/ufw.conf");
        if (conf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString txt = QString::fromUtf8(conf.readAll());
            for (const QString &ln : txt.split('\n')) {
                const QString t = ln.trimmed();
                if (t.startsWith("ENABLED=")) {
                    QString val = t.mid(8).trimmed();
                    if ((val.startsWith('"') && val.endsWith('"')) || (val.startsWith('\'') && val.endsWith('\'')))
                        val = val.mid(1, val.size() - 2).trimmed();
                    enabled = val.compare("yes", Qt::CaseInsensitive) == 0;
                    break;
                }
            }
        }
        m_ufwActive = enabled;
        m_fwStatus->setText(m_ufwActive
            ? "De firewall staat aan."
            : "Uitgeschakeld. Zet de firewall aan om verbindingen van buitenaf te blokkeren.");
    } else {
        m_ufwActive = false;
        m_fwStatus->setText("De firewall is nog niet geïnstalleerd.");
    }

    // 2. ClamAV status
    m_avStatus->setText(QStandardPaths::findExecutable("clamscan").isEmpty()
        ? "Er is nog geen virusscanner. Kies 'Snelle scan' om er een te installeren."
        : QString("De virusscanner staat klaar. %1 bestand(en) in quarantaine.")
              .arg(PowerSecurity::QuarantineManager::entries().size()));

    // 3. AppArmor + Flatpak Sandbox
    const bool aa = QDir("/sys/kernel/security/apparmor").exists();
    m_sbStatus->setText(aa ? "Apps zijn van elkaar en van het systeem afgeschermd."
                           : "Apps uit de Store zijn afgeschermd. De extra bescherming van het systeem staat uit.");

    // 4. LUKS2 & TPM 2.0
    // lsblk is asked without blocking; the TPM check is only a file test
    const bool hasTpm = QFile::exists("/dev/tpmrm0") || QFile::exists("/dev/tpm0");
    const int generation = property("statusGen").toInt() + 1; // a newer refresh wins
    setProperty("statusGen", generation);
    const int scan = property("luksGen").toInt() + 1;
    setProperty("luksGen", scan);
    AsyncProc::run("lsblk", {"-rn", "-o", "PATH,FSTYPE,TYPE"}, this, [this, hasTpm, generation, scan](int, const QString &out, const QString &) {
        if (property("statusGen").toInt() != generation)
            return;
        if (property("luksGen").toInt() == scan)
            m_luksDevs = Security::parseLuksDevices(out);
        m_encStatus->parentWidget()->findChild<QPushButton *>()->setEnabled(true);
        bool hasLuks = false; // an opened volume: TYPE (last column) is "crypt"
        for (const QString &ln : out.split('\n', Qt::SkipEmptyParts))
            hasLuks = hasLuks || ln.simplified().section(' ', -1) == QLatin1String("crypt");
        m_encStatus->setText(QString("Schijfversleuteling: %1\nBeveiligingschip (TPM): %2")
            .arg(hasLuks ? "Actief" : "Niet versleuteld (kan alleen bij de installatie)",
                 hasTpm ? "Gedetecteerd" : "Niet gedetecteerd"));
    }, 3000);
}

void SecurityCenterApp::setDarkTheme(bool dark)
{
    m_dark = dark;
    for (QLabel *glyph : findChildren<QLabel *>()) {
        if (const QString icon = glyph->property("secGlyph").toString(); !icon.isEmpty())
            glyph->setPixmap(WinIcons::fluentGlyph(icon, 22, ArentoTheme::tokens(dark).accent).pixmap(22, 22));
    }
    setStyleSheet(dark
        ? "SecurityCenterApp { background: #191919; color: #f3f3f3; } QWidget#card { background: #242428; border: 1px solid #383840; border-radius: 10px; } QLabel#cardSub { color: #a9a9b1; font-size: 12px; } QWidget#secCard { background: #242428; border: 1px solid #383840; border-radius: 10px; }"
          "QPushButton { background: #2d2d34; color: #f3f3f3; border: 1px solid #40404a; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }"
        : "SecurityCenterApp { background: #f3f4f6; color: #1a1a1a; } QWidget#card { background: #ffffff; border: 1px solid #e2e4e9; border-radius: 10px; } QLabel#cardSub { color: #71717a; font-size: 12px; } QWidget#secCard { background: #ffffff; border: 1px solid #e2e4e9; border-radius: 10px; }"
          "QPushButton { background: #ffffff; color: #1a1a1a; border: 1px solid #d4d4d8; border-radius: 6px; padding: 6px 12px; font-size: 12px; }"
          "QPushButton#primaryBtn { background: #0067c0; color: white; border: none; font-weight: bold; }");
}
