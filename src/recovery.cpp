#include "recovery.h"
#include "security.h"
#include "sysbackends.h"
#include "asyncproc.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QCheckBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QDateTime>
#include <QDir>
#include <memory>

namespace {
// Result of the last check, shared with the line at the top of Systeem; -1 = never checked
int lastPendingUpdates()
{
    return QSettings("Arento", "ArentoOS").value("update/pendingCount", -1).toInt();
}

QString headlineFor(int pending)
{
    return QString("<b style='font-size:17px;'>%1</b>")
        .arg(pending < 0 ? QString("Controleer of er updates zijn")
             : pending == 0 ? QString("U bent up-to-date")
             : pending == 1 ? QString("1 update beschikbaar") : QString("%1 updates beschikbaar").arg(pending));
}
} // namespace

// ============================================================================
// 1. UpdateCenterWidget (APT + Kernel + Flatpak + LVFS Firmware)
// ============================================================================
UpdateCenterWidget::UpdateCenterWidget(bool dark, QWidget *parent)
    : QWidget(parent)
    , m_dark(dark)
{
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(12);

    // Hero Update Card
    auto *hero = new QWidget(this);
    hero->setObjectName("card");
    auto *hl = new QHBoxLayout(hero);
    hl->setContentsMargins(20, 18, 20, 18);
    hl->setSpacing(16);

    auto *ic = new QLabel("\u21BB", hero);
    ic->setStyleSheet("font-size: 32px; color: #0067c0; font-weight: bold; background: transparent;");
    auto *txtCol = new QVBoxLayout();
    txtCol->setSpacing(3);
    m_headline = new QLabel(headlineFor(lastPendingUpdates()), hero);
    auto *lastChk = new QLabel("Laatst gecontroleerd: " + QSettings("Arento", "ArentoOS")
        .value("update/lastCheck", "nog niet").toString(), hero);
    lastChk->setObjectName("cardMuted");
    m_lastCheck = lastChk;
    txtCol->addWidget(m_headline);
    txtCol->addWidget(lastChk);

    m_checkBtn = new QPushButton("Controleren op updates", hero);
    m_checkBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 16px; font-weight: bold; font-size: 12px; }");
    m_instBtn = new QPushButton("Alles installeren", hero);
    m_instBtn->setObjectName("secondaryBtn");
    m_instBtn->hide();
    auto *offlineBtn = new QPushButton("Offline-update bij herstart", hero);
    offlineBtn->setObjectName("secondaryBtn");
    connect(m_checkBtn, &QPushButton::clicked, this, &UpdateCenterWidget::checkAllUpdates);
    connect(m_instBtn, &QPushButton::clicked, this, &UpdateCenterWidget::installAllUpdates);
    connect(offlineBtn, &QPushButton::clicked, this, &UpdateCenterWidget::scheduleOfflineUpdate);

    hl->addWidget(ic);
    hl->addLayout(txtCol, 1);
    hl->addWidget(offlineBtn);
    hl->addWidget(m_instBtn);
    hl->addWidget(m_checkBtn);
    vl->addWidget(hero);

    m_bar = new QProgressBar(this);
    m_bar->setRange(0, 0);
    m_bar->setFixedHeight(6);
    m_bar->setTextVisible(false);
    m_bar->hide();
    vl->addWidget(m_bar);

    // 3 Update Layer Cards
    auto makeLayerCard = [&](const QString &title, QLabel *&lbl) {
        auto *c = new QWidget(this);
        c->setObjectName("card");
        auto *cl = new QVBoxLayout(c);
        cl->setContentsMargins(16, 12, 16, 12);
        cl->setSpacing(3);
        cl->addWidget(new QLabel("<b>" + title + "</b>", c));
        lbl = new QLabel("Klik op 'Controleren op updates' voor live status.", c);
        lbl->setObjectName("cardMuted");
        cl->addWidget(lbl);
        return c;
    };

    vl->addWidget(makeLayerCard("Systeem en Arento Update", m_aptLbl));
    vl->addWidget(makeLayerCard("Apps (Flathub / Flatpak)", m_fpLbl));
    vl->addWidget(makeLayerCard("Firmware & BIOS (LVFS / fwupdmgr)", m_fwLbl));

    // Pre-update snapshot safety toggle
    auto *optCard = new QWidget(this);
    optCard->setObjectName("card");
    auto *ol = new QVBoxLayout(optCard);
    ol->setContentsMargins(16, 12, 16, 12);
    auto *snapChk = new QCheckBox("Automatisch een herstelpunt (Timeshift-snapshot) maken vóór grote updates", optCard);
    snapChk->setChecked(QSettings("Arento", "ArentoOS").value("update/autoSnapshot", true).toBool());
    connect(snapChk, &QCheckBox::toggled, this, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("update/autoSnapshot", on);
    });
    ol->addWidget(snapChk);
    vl->addWidget(optCard);
    vl->addStretch();
}

void UpdateCenterWidget::checkAllUpdates()
{
    if (!m_checkBtn->isEnabled())
        return; // a check or installation is still running: keep its firmware state
    if (SysBackends::isMeteredConnection()) {
        m_headline->setText("<b style='font-size:17px;'>Gemeten verbinding — automatische downloads gepauzeerd</b>");
        m_aptLbl->setText("Verbonden via een gemeten netwerk (bijv. 4G/hotspot). Klik op 'Alles installeren' om handmatig door te gaan.");
        m_instBtn->show();
        return;
    }
    m_bar->show();
    m_checkBtn->setEnabled(false);
    m_instBtn->setEnabled(false);
    m_headline->setText("<b style='font-size:17px;'>Controleren op updates...</b>");

    const QString fwupdmgr = QStandardPaths::findExecutable("fwupdmgr");
    auto pending = std::make_shared<int>(fwupdmgr.isEmpty() ? 2 : 3);
    m_fwPending = false;
    m_fwFailed = false;
    auto found = std::make_shared<int>(0);
    auto completeOne = [this, pending, found]() {
        if (--(*pending) > 0) return;
        m_bar->hide();
        m_checkBtn->setEnabled(true);
        m_instBtn->setEnabled(true);
        m_headline->setText(!m_instBtn->isHidden() || m_fwPending
            ? "<b style='font-size:17px;'>Updates beschikbaar</b>"
            : m_fwFailed ? "<b style='font-size:17px;'>Controle onvolledig: firmware niet gecontroleerd</b>"
                         : "<b style='font-size:17px;'>U bent up-to-date</b>");
        QSettings s("Arento", "ArentoOS");
        s.setValue("update/lastCheck", QDateTime::currentDateTime().toString("dd-MM-yyyy HH:mm"));
        s.setValue("update/pendingCount", *found);
        if (m_lastCheck)
            m_lastCheck->setText("Laatst gecontroleerd: " + s.value("update/lastCheck").toString());
    };

    // 1. Check APT upgradable packages
    auto *aptP = new QProcess(this);
    auto aptDone = std::make_shared<bool>(false);
    auto finishApt = [this, aptP, aptDone, completeOne, found](bool ok, int cnt) {
        if (*aptDone) return;
        *aptDone = true;
        aptP->deleteLater();
        if (!ok) {
            m_aptLbl->setText("APT niet beschikbaar of controle mislukt.");
        } else {
            m_aptLbl->setText(cnt == 0 ? "Alle systeempakketten en kernel zijn up-to-date."
                                       : QString("%1 systeem-update(s) beschikbaar.").arg(cnt));
            *found += cnt;
            if (cnt > 0) m_instBtn->show();
        }
        completeOne();
    };
    connect(aptP, &QProcess::errorOccurred, this, [finishApt](QProcess::ProcessError) {
        finishApt(false, 0);
    });
    connect(aptP, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [aptP, finishApt](int code, QProcess::ExitStatus st) {
        const auto lines = QString::fromUtf8(aptP->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        const int cnt = qMax(0, int(lines.size()) - 1);
        finishApt(st == QProcess::NormalExit && code == 0, cnt);
    });
    aptP->start("apt", {"list", "--upgradable"});

    // 2. Check Flatpak remote updates
    auto *fpP = new QProcess(this);
    auto fpDone = std::make_shared<bool>(false);
    auto finishCheck = [this, fpP, fpDone, completeOne, found](int cnt, bool ok) {
        if (*fpDone) return;
        *fpDone = true;
        fpP->deleteLater();
        if (!ok) m_fpLbl->setText("Flatpak niet beschikbaar op dit systeem.");
        else m_fpLbl->setText(cnt == 0 ? "Alle Flathub-apps zijn up-to-date."
                                       : QString("%1 app-update(s) beschikbaar via Flathub.").arg(cnt));
        if (ok) *found += cnt;
        if (ok && cnt > 0) m_instBtn->show();
        completeOne();
    };
    connect(fpP, &QProcess::errorOccurred, this, [finishCheck](QProcess::ProcessError) {
        finishCheck(0, false);
    });
    connect(fpP, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [fpP, finishCheck](int code, QProcess::ExitStatus st) {
        const auto lines = QString::fromUtf8(fpP->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        finishCheck(lines.size(), st == QProcess::NormalExit && code == 0);
    });
    fpP->start("flatpak", {"remote-ls", "--updates", "--user", "--columns=application"});

    // 3. Check LVFS firmware
    if (fwupdmgr.isEmpty()) {
        m_fwLbl->setText("fwupd is niet geïnstalleerd: firmware wordt niet gecontroleerd.");
        return;
    }
    m_fwLbl->setText("Firmware controleren...");
    // Exit codes of "fwupdmgr get-updates": 0 = updates available, 2 = nothing to do
    AsyncProc::run(fwupdmgr, {"get-updates", "--no-unreported-check", "--no-metadata-check"}, this,
                   [this, completeOne](int code, const QString &, const QString &) {
        if (code == 0) {
            m_fwPending = true;
            m_fwLbl->setText("Firmware-update(s) beschikbaar. Installeren met: fwupdmgr update");
        } else if (code == 2) {
            m_fwLbl->setText("Geen firmware-updates beschikbaar voor deze hardware.");
        } else {
            m_fwFailed = true;
            m_fwLbl->setText("De firmwarecontrole is mislukt (fwupdmgr get-updates).");
        }
        completeOne();
    }, 30000);
}

void UpdateCenterWidget::installAllUpdates()
{
    m_bar->show();
    m_instBtn->setEnabled(false);
    m_checkBtn->setEnabled(false);
    m_headline->setText("<b style='font-size:17px;'>Updates installeren...</b>");

    // 1. Honor auto-snapshot setting before installing system updates
    const bool autoSnap = QSettings("Arento", "ArentoOS").value("update/autoSnapshot", true).toBool();
    if (autoSnap && !QStandardPaths::findExecutable("timeshift").isEmpty()) {
        m_headline->setText("<b style='font-size:17px;'>Herstelpunt (Timeshift) aanmaken vóór updates...</b>");
        QString snapOut;
        Security::runElevatedCommand("Automatisch herstelpunt vóór systeemupdate",
                                     "timeshift", {"--create", "--comments", "Voor Arento Update"}, this, &snapOut, 180000);
    }

    // 2. System APT dist-upgrade via UAC (noninteractive + confdef/confold so dpkg never hangs on prompts)
    QString out;
    const bool aptOk = Security::runElevatedCommand(
        "Arento OS Systeemupdates installeren (APT)",
        "env", {"DEBIAN_FRONTEND=noninteractive", "apt-get",
                "-o", "Dpkg::Options::=--force-confdef",
                "-o", "Dpkg::Options::=--force-confold",
                "dist-upgrade", "-y"}, this, &out, 600000);
    m_aptLbl->setText(aptOk ? "Systeempakketten en kernel bijgewerkt."
                            : "Systeemupdate geannuleerd of mislukt.");

    // 3. Update Flatpaks in-app
    auto *fp = new QProcess(this);
    auto fpDone = std::make_shared<bool>(false);
    auto finishAll = [this, aptOk, fp, fpDone](bool fpOk) {
        if (*fpDone) return;
        *fpDone = true;
        fp->deleteLater();
        m_fpLbl->setText(fpOk ? "Flathub-apps bijgewerkt." : "Flatpak-update niet uitgevoerd.");
        m_bar->hide();
        m_instBtn->setEnabled(true);
        m_checkBtn->setEnabled(true);
        if (aptOk && fpOk) {
            m_instBtn->hide();
            QSettings("Arento", "ArentoOS").setValue("update/pendingCount", 0);
            m_headline->setText(m_fwPending
                ? "<b style='font-size:17px;'>Pakketten bijgewerkt, firmware-update nog beschikbaar</b>"
                : m_fwFailed ? "<b style='font-size:17px;'>Pakketten bijgewerkt, firmware niet gecontroleerd</b>"
                             : "<b style='font-size:17px;'>U bent up-to-date</b>");
        } else {
            m_headline->setText("<b style='font-size:17px;'>Updates gedeeltelijk uitgevoerd</b>");
        }
    };
    connect(fp, &QProcess::errorOccurred, this, [finishAll](QProcess::ProcessError) {
        finishAll(false);
    });
    connect(fp, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [finishAll](int code, QProcess::ExitStatus st) {
        finishAll(st == QProcess::NormalExit && code == 0);
    });
    fp->start("flatpak", {"update", "-y", "--user", "--noninteractive"});
}

void UpdateCenterWidget::scheduleOfflineUpdate()
{
    m_bar->show();
    m_headline->setText("<b style='font-size:17px;'>Offline-update voorbereiden (pk-offline-update)...</b>");
    const bool hasPkcon = !QStandardPaths::findExecutable("pkcon").isEmpty();
    QString out;
    if (hasPkcon) {
        const bool dlOk = Security::runElevatedCommand(
            "Updates downloaden voor offline installatie", "pkcon", {"update", "--only-download", "-y"}, this, &out, 300000);
        if (dlOk && Security::runElevatedCommand("Offline-update plannen bij volgende herstart", "pkcon", {"offline-trigger"}, this, &out, 30000)) {
            m_bar->hide();
            m_headline->setText("<b style='font-size:17px;'>Offline-update gepland bij herstart</b>");
            m_aptLbl->setText("Pakketten gedownload — worden veilig geïnstalleerd tijdens het herstarten (pk-offline-update).");
            if (QMessageBox::question(this, "Nu herstarten?",
                    "Offline-updates staan klaar voor installatie.\nWil je de pc nu herstarten om ze veilig toe te passen?",
                    QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
                QProcess::startDetached("systemctl", {"reboot"});
            }
            return;
        }
    } else {
        if (Security::runElevatedCommand("Updates vooraf downloaden (APT)", "apt-get", {"upgrade", "-d", "-y"}, this, &out, 300000)) {
            m_bar->hide();
            m_headline->setText("<b style='font-size:17px;'>Updates gedownload (installeer packagekit voor pk-offline-update)</b>");
            return;
        }
    }
    m_bar->hide();
    m_headline->setText("<b style='font-size:17px;'>Offline-update geannuleerd of mislukt</b>");
}

// ============================================================================
// 2. RecoveryCenterWidget (Snapshots + File History Backup + Factory Reset)
// ============================================================================
RecoveryCenterWidget::RecoveryCenterWidget(bool dark, QWidget *parent)
    : QWidget(parent)
    , m_dark(dark)
{
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(0, 4, 0, 0);
    vl->setSpacing(12);

    // Card 1: System Snapshots (Timeshift / Btrfs)
    auto *snapCard = new QWidget(this);
    snapCard->setObjectName("card");
    auto *sl = new QVBoxLayout(snapCard);
    sl->setContentsMargins(18, 16, 18, 16);
    sl->setSpacing(8);
    sl->addWidget(new QLabel("<b style='font-size:15px;'>Systeemherstel &amp; Snapshots (Timeshift / Btrfs)</b>", snapCard));
    m_snapLbl = new QLabel("Controleren...", snapCard);
    m_snapLbl->setObjectName("cardMuted");
    m_snapLbl->setWordWrap(true);
    auto *snapBtn = new QPushButton("Herstelpunt nu maken", snapCard);
    snapBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 14px; font-weight: bold; font-size: 12px; }");
    connect(snapBtn, &QPushButton::clicked, this, [this] {
        if (QStandardPaths::findExecutable("timeshift").isEmpty()) {
            if (QMessageBox::question(this, "Timeshift installeren",
                    "Timeshift is nog niet geïnstalleerd.\nWil je Timeshift nu installeren voor automatische systeem-snapshots?",
                    QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
                QProcess::startDetached("x-terminal-emulator",
                    {"-e", "sh", "-c", "sudo apt-get update && sudo apt-get install -y timeshift; printf 'Klaar. Druk op Enter...'; read _"});
            }
            return;
        }
        QString out;
        if (Security::runElevatedCommand("Systeemherstelpunt (Timeshift snapshot) maken",
                                         "timeshift", {"--create", "--comments", "Arento OS Herstelpunt"}, this, &out)) {
            m_snapLbl->setText("Nieuw herstelpunt succesvol aangemaakt!");
        }
    });
    sl->addWidget(m_snapLbl);
    sl->addWidget(snapBtn, 0, Qt::AlignLeft);
    vl->addWidget(snapCard);

    // Card 2: File History & Backup (rsync to USB / NAS)
    auto *bakCard = new QWidget(this);
    bakCard->setObjectName("card");
    auto *bl = new QVBoxLayout(bakCard);
    bl->setContentsMargins(18, 16, 18, 16);
    bl->setSpacing(8);
    bl->addWidget(new QLabel("<b style='font-size:15px;'>Bestandsgeschiedenis &amp; Back-up</b>", bakCard));
    const QString lastBak = QSettings("Arento", "ArentoOS").value("backup/lastRun", "Nog geen back-up gemaakt").toString();
    m_backupLbl = new QLabel("Maak een kopie van Documenten, Afbeeldingen, Bureaublad, Muziek en Video's naar USB of NAS.\nLaatste back-up: " + lastBak, bakCard);
    m_backupLbl->setObjectName("cardMuted");
    m_backupLbl->setWordWrap(true);
    m_backupBar = new QProgressBar(bakCard);
    m_backupBar->setRange(0, 0);
    m_backupBar->setFixedHeight(6);
    m_backupBar->setTextVisible(false);
    m_backupBar->hide();
    auto *bakBtn = new QPushButton("Doelmap kiezen en nu een back-up maken", bakCard);
    bakBtn->setObjectName("secondaryBtn");
    connect(bakBtn, &QPushButton::clicked, this, &RecoveryCenterWidget::runFileBackup);
    bl->addWidget(m_backupLbl);
    bl->addWidget(m_backupBar);
    bl->addWidget(bakBtn, 0, Qt::AlignLeft);
    vl->addWidget(bakCard);

    // Card 3: Factory Reset (Deze pc opnieuw instellen)
    auto *rstCard = new QWidget(this);
    rstCard->setObjectName("card");
    auto *rl = new QVBoxLayout(rstCard);
    rl->setContentsMargins(18, 16, 18, 16);
    rl->setSpacing(8);
    rl->addWidget(new QLabel("<b style='font-size:15px;'>Deze pc opnieuw instellen (Fabrieksinstellingen)</b>", rstCard));
    auto *rSub = new QLabel("Herstel alle Arento OS-instellingen (thema, taakbalk, vastgemaakte mappen) naar de standaardwaarden zonder je persoonlijke bestanden te verwijderen.", rstCard);
    rSub->setObjectName("cardMuted");
    rSub->setWordWrap(true);
    auto *rstRow = new QHBoxLayout();
    auto *rstBtn = new QPushButton("Instellingen resetten (Bestanden behouden)", rstCard);
    rstBtn->setObjectName("secondaryBtn");
    auto *fullRstBtn = new QPushButton("Volledige fabrieksreset", rstCard);
    fullRstBtn->setStyleSheet("QPushButton { background: #c42b1c; color: white; border: none; border-radius: 6px; padding: 7px 14px; font-weight: bold; font-size: 12px; }");
    connect(rstBtn, &QPushButton::clicked, this, &RecoveryCenterWidget::resetSettingsKeepFiles);
    connect(fullRstBtn, &QPushButton::clicked, this, &RecoveryCenterWidget::fullFactoryReset);
    rstRow->addWidget(rstBtn);
    rstRow->addWidget(fullRstBtn);
    rstRow->addStretch();
    rl->addWidget(rSub);
    rl->addLayout(rstRow);
    vl->addWidget(rstCard);

    vl->addStretch();
    refreshSnapshots();
}

void RecoveryCenterWidget::refreshSnapshots()
{
    if (QStandardPaths::findExecutable("timeshift").isEmpty()) {
        m_snapLbl->setText("Timeshift-snapshotservice klaar om te installeren — klik hieronder om automatische herstelpunten te activeren.");
    } else {
        m_snapLbl->setText("Timeshift geïnstalleerd — klaar om herstelpunten aan te maken en terug te zetten.");
    }
}

void RecoveryCenterWidget::runFileBackup()
{
    const QString dest = QFileDialog::getExistingDirectory(this, "Kies USB-schijf of back-upmap", QDir::homePath());
    if (dest.isEmpty()) return;

    const QString destCanon = QFileInfo(dest).canonicalFilePath();
    const QList<QPair<QStandardPaths::StandardLocation, QString>> locMap = {
        {QStandardPaths::DocumentsLocation, QStringLiteral("Documents")},
        {QStandardPaths::PicturesLocation,  QStringLiteral("Pictures")},
        {QStandardPaths::DesktopLocation,   QStringLiteral("Desktop")},
        {QStandardPaths::MusicLocation,     QStringLiteral("Music")},
        {QStandardPaths::MoviesLocation,    QStringLiteral("Videos")}
    };
    QList<QPair<QString, QString>> sources;
    QStringList seenCanon;
    for (const auto &entry : locMap) {
        const QString p = QStandardPaths::writableLocation(entry.first);
        if (!p.isEmpty() && QDir(p).exists()) {
            const QString srcCanon = QFileInfo(p).canonicalFilePath();
            if (!destCanon.isEmpty() && (destCanon == srcCanon || destCanon.startsWith(srcCanon + "/"))) {
                QMessageBox::warning(this, "Ongeldige back-upmap",
                    "Kies een externe USB-schijf of een map buiten je persoonlijke bronmappen om oneindige kopieën te voorkomen.");
                return;
            }
            if (!srcCanon.isEmpty() && seenCanon.contains(srcCanon))
                continue;
            if (!srcCanon.isEmpty())
                seenCanon << srcCanon;
            sources.append({p, entry.second});
        }
    }
    if (sources.isEmpty()) return;
    const QString target = QDir(dest).filePath("ArentoBackup_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmm"));
    QDir().mkpath(target);

    m_backupBar->show();
    m_backupLbl->setText("Back-up wordt gemaakt naar " + target + "...");
    auto *proc = new QProcess(this);
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart) return;
        proc->deleteLater();
        m_backupBar->hide();
        m_backupLbl->setText("Back-up kon niet starten (rsync/cp niet gevonden).");
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, proc, target](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        m_backupBar->hide();
        if (st == QProcess::NormalExit && code == 0) {
            const QString ts = QDateTime::currentDateTime().toString("dd-MM-yyyy HH:mm");
            QSettings("Arento", "ArentoOS").setValue("backup/lastRun", ts + " (" + target + ")");
            m_backupLbl->setText("Back-up voltooid op " + ts + " → " + target);
        } else {
            m_backupLbl->setText("Back-up voltooid met waarschuwingen.");
        }
    });
    const bool hasRsync = !QStandardPaths::findExecutable("rsync").isEmpty();
    QStringList shArgs = {"-c",
        hasRsync
            ? QStringLiteral("rc=0; while [ $# -ge 2 ]; do mkdir -p -- \"$2\" && rsync -a -- \"$1/\" \"$2/\" || rc=1; shift 2; done; exit $rc")
            : QStringLiteral("rc=0; while [ $# -ge 2 ]; do mkdir -p -- \"$2\" && cp -a -- \"$1/.\" \"$2/\" || rc=1; shift 2; done; exit $rc"),
        "arento-backup"};
    for (const auto &sp : sources) {
        shArgs << sp.first << QDir(target).filePath(sp.second);
    }
    proc->start("sh", shArgs);
}

void RecoveryCenterWidget::resetSettingsKeepFiles()
{
    if (QMessageBox::warning(this, "Instellingen resetten",
            "Alle Arento OS-instellingen worden hersteld naar fabrieksinstellingen.\nJe persoonlijke bestanden blijven volledig behouden. Doorgaan?",
            QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes)
        return;
    QSettings("Arento", "ArentoOS").clear();
    QDir(QDir::homePath() + "/.config/arento").removeRecursively();
    QMessageBox::information(this, "Arento OS", "Instellingen zijn hersteld naar de standaardwaarden!");
}

void RecoveryCenterWidget::fullFactoryReset()
{
    if (QMessageBox::critical(this, "Volledige fabrieksreset",
            "WAARSCHUWING: Dit wist alle Arento-instellingen, caches, Wine-prefixes, opstart-apps en start de eerste configuratie opnieuw.\n\nPersoonlijke documenten in ~/Documenten blijven ongemoeid tenzij je ze handmatig verwijdert.\n\nWeet je zeker dat je wilt doorgaan?",
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    QSettings("Arento", "ArentoOS").clear();
    QSettings("Arento", "ArentoOS").setValue("oobe/completed", false);
    QDir(QDir::homePath() + "/.config/Arento").removeRecursively();
    QDir(QDir::homePath() + "/.config/arento").removeRecursively();
    QDir(QDir::homePath() + "/.local/share/arento").removeRecursively();
    QDir(QDir::homePath() + "/.cache/thumbnails").removeRecursively();
    // Only remove Arento-owned autostart entries; never wipe third-party user autostart apps.
    QDir autoDir(QDir::homePath() + "/.config/autostart");
    for (const QString &f : autoDir.entryList({"arento*.desktop"}, QDir::Files))
        autoDir.remove(f);
    if (QMessageBox::question(this, "Fabrieksreset voltooid",
            "Je gebruikersomgeving is teruggezet naar fabrieksstaat.\nWil je nu afmelden om Arento OS opnieuw in te stellen?",
            QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes) {
        QProcess::startDetached("loginctl", {"terminate-user", qEnvironmentVariable("USER")});
    }
}
