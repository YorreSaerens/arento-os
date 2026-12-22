#include "gaming.h"
#include "appconnect.h"
#include <memory>
#include "asyncproc.h"
#include "acrylic.h"
#include "popups.h"
#include <QGuiApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QPointer>
#include <QCheckBox>
#include <QDialog>
#include <QFileDialog>
#include <QTimer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <csignal>
#include <QStandardPaths>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include "gamingpro.h"
#include "settingsui.h"
#include <QRegularExpression>
#include <QCryptographicHash>
#include <QPainter>
#include <QKeyEvent>
#include <QJsonDocument>
#include <QJsonObject>

namespace Gaming {

CaptureOptions captureOptions()
{
    const QSettings cfg("Arento", "ArentoOS");
    CaptureOptions o;
    o.fps = qBound(15, cfg.value("gaming/captureFps", o.fps).toInt(), 120);
    o.crf = qBound(15, cfg.value("gaming/captureCrf", o.crf).toInt(), 35);
    o.systemSound = cfg.value("gaming/captureSound", 1).toInt() == 1;
    o.microphone = cfg.value("gaming/captureMic", 0).toInt() == 1;
    o.replaySeconds = qBound(15, cfg.value("gaming/replaySeconds", o.replaySeconds).toInt(), 600);
    return o;
}

QStringList captureArgs(const CaptureOptions &o, const QString &size, const QString &display)
{
    QStringList args{"-y", "-f", "x11grab", "-video_size", size, "-framerate", QString::number(o.fps), "-i", display};
    if (o.systemSound)
        args << "-f" << "pulse" << "-i" << "@DEFAULT_MONITOR@";
    if (o.microphone)
        args << "-f" << "pulse" << "-i" << "default";
    if (o.systemSound && o.microphone)
        args << "-filter_complex" << "[1:a][2:a]amix=inputs=2:duration=longest[geluid]" << "-map" << "0:v" << "-map" << "[geluid]";
    return args << "-pix_fmt" << "yuv420p" << "-c:v" << "libx264" << "-preset" << "veryfast" << "-crf" << QString::number(o.crf);
}

QWidget *captureCards(QWidget *parent)
{
    using namespace SettingsUi;
    auto *box = new QWidget(parent);
    stack(box);
    struct Choice { const char *title; const char *sub; const char *key; QStringList labels; QList<int> values; int now; };
    const CaptureOptions o = captureOptions();
    const QList<Choice> choices{
        {"Beelden per seconde", "", "gaming/captureFps", {"30", "60", "120"}, {30, 60, 120}, o.fps},
        {"Videokwaliteit", "Een hogere kwaliteit geeft grotere bestanden", "gaming/captureCrf", {"Standaard", "Hoog", "Zeer hoog"}, {23, 20, 17}, o.crf},
        {"Geluid van de pc opnemen", "", "gaming/captureSound", {"Uit", "Aan"}, {0, 1}, o.systemSound},
        {"Microfoon opnemen", "", "gaming/captureMic", {"Uit", "Aan"}, {0, 1}, o.microphone},
        {"Achteraf opslaan", "Hoeveel de herhaling van de Game Bar bewaart", "gaming/replaySeconds",
         {"30 seconden", "1 minuut", "2 minuten", "5 minuten"}, {30, 60, 120, 300}, o.replaySeconds},
    };
    for (const Choice &c : choices) {
        auto *cb = addCombo(addCard(box, c.title, c.sub), c.labels, qMax(0, int(c.values.indexOf(c.now))), c.title);
        QObject::connect(cb, &QComboBox::currentIndexChanged, box, [key = QString(c.key), values = c.values](int i) { settings().setValue(key, values.value(i)); });
    }
    return box;
}

void editGameProfile(const QString &gameId, const QString &name, QWidget *parent)
{
    QDialog dlg(parent);
    dlg.setWindowTitle("Spelprofiel: " + name);
    auto *form = new QFormLayout(&dlg);
    auto prof = GamingPro::loadGameLaunchProfile(gameId);
    const QStringList sizes{"1280x720", "1600x900", "1920x1080", "2560x1440", "3840x2160"};
    auto *size = new QComboBox(&dlg);
    size->addItems(sizes);
    size->setCurrentText(QString("%1x%2").arg(prof.gamescopeWidth).arg(prof.gamescopeHeight));
    const QStringList scalers{"none", "fsr", "nis"};
    auto *scaler = new QComboBox(&dlg);
    scaler->addItems({"Geen", "AMD FSR", "NVIDIA NIS"});
    scaler->setCurrentIndex(qMax(0, int(scalers.indexOf(prof.upscaler))));
    const QList<int> limits{0, 30, 60, 90, 120, 144};
    auto *fps = new QComboBox(&dlg);
    fps->addItems({"Geen limiet", "30", "60", "90", "120", "144"});
    fps->setCurrentIndex(qMax(0, int(limits.indexOf(prof.fpsLimit))));
    auto *hdr = new QCheckBox("HDR", &dlg);
    hdr->setChecked(prof.hdrEnabled);
    form->addRow("Resolutie van het spel", size);
    form->addRow("Opschalen", scaler);
    form->addRow("Beelden per seconde", fps);
    form->addRow(hdr);
    auto *hint = new QLabel(probeGamingStack().hasGamescope ? QString("Het spel draait in gamescope, op volledig scherm.")
                                                            : QString("Voor resolutie, opschalen en HDR is gamescope nodig. Zonder gamescope werkt alleen de limiet."), &dlg);
    hint->setWordWrap(true);
    form->addRow(hint);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel | QDialogButtonBox::Reset, &dlg);
    buttons->button(QDialogButtonBox::Save)->setText("Opslaan");
    buttons->button(QDialogButtonBox::Cancel)->setText("Annuleren");
    buttons->button(QDialogButtonBox::Reset)->setText("Geen profiel");
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    QObject::connect(buttons->button(QDialogButtonBox::Reset), &QPushButton::clicked, &dlg, [&dlg, gameId] {
        GamingPro::removeGameLaunchProfile(gameId);
        dlg.reject();
    });
    if (dlg.exec() != QDialog::Accepted)
        return;
    prof.gamescopeWidth = size->currentText().section('x', 0, 0).toInt();
    prof.gamescopeHeight = size->currentText().section('x', 1).toInt();
    prof.upscaler = scalers.value(scaler->currentIndex());
    prof.fpsLimit = limits.value(fps->currentIndex());
    prof.hdrEnabled = hdr->isChecked();
    GamingPro::saveGameLaunchProfile(prof);
}

void launchWindowsBinary(const QString &filePath, QWidget *parent)
{
    const QFileInfo fi(filePath);
    if (!fi.exists())
        return;

    QString slug = fi.completeBaseName().toLower();
    slug.replace(QRegularExpression("[^a-z0-9_-]"), "_");
    if (slug.isEmpty()) slug = "winapp";
    const QString pathHash = QString::fromLatin1(
        QCryptographicHash::hash(fi.canonicalFilePath().toUtf8(), QCryptographicHash::Sha1).toHex()).left(8);

    const QString prefixDir = QDir::homePath() + "/.local/share/arento/wine-prefixes/" + slug + "_" + pathHash;
    QDir().mkpath(prefixDir);

    QSettings cfg("Arento", "ArentoOS");
    const bool useGm = cfg.value("gaming/gamemode", true).toBool()
                    && !QStandardPaths::findExecutable("gamemoderun").isEmpty();
    const bool useMh = cfg.value("gaming/mangohud", false).toBool()
                    && !QStandardPaths::findExecutable("mangohud").isEmpty();
    const bool useDxvk = cfg.value("gaming/dxvk", true).toBool();

    // Optional quick confirmation dialog when invoked from UI with parent
    if (parent) {
        QDialog dlg(parent);
        dlg.setWindowTitle("Windows-app starten (Arento Compat)");
        dlg.setFixedWidth(430);
        auto *vl = new QVBoxLayout(&dlg);
        vl->setContentsMargins(18, 16, 18, 16);
        vl->setSpacing(10);
        vl->addWidget(new QLabel(QString("<b style='font-size:15px;'>%1</b>").arg(fi.fileName().toHtmlEscaped()), &dlg));

        // SmartScreen-style download zone warning for files in ~/Downloads or /tmp
        const QString canon = fi.canonicalFilePath();
        const QString dlDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
        if ((!dlDir.isEmpty() && canon.startsWith(dlDir)) || canon.startsWith("/tmp/")) {
            auto *warn = new QLabel(
                "<b>Arento SmartScreen-waarschuwing:</b> Dit uitvoerbare bestand staat in Downloads of /tmp. "
                "Start alleen .exe/.msi-bestanden van bronnen die je vertrouwt.", &dlg);
            warn->setWordWrap(true);
            warn->setStyleSheet("background: #fef3c7; color: #92400e; border: 1px solid #f59e0b; border-radius: 6px; padding: 8px; font-size: 11px;");
            vl->addWidget(warn);
        }
        auto *sub = new QLabel(QString("Geïsoleerde Wine-prefix: <code>~/.local/share/arento/wine-prefixes/%1</code>").arg(slug), &dlg);
        sub->setWordWrap(true);
        sub->setStyleSheet("font-size: 11px; color: #71717a;");
        vl->addWidget(sub);

        auto *chkDxvk = new QCheckBox("DXVK / VKD3D (DirectX \u2192 Vulkan) en Esync/Fsync inschakelen", &dlg);
        chkDxvk->setChecked(useDxvk);
        const StackStatus st = probeGamingStack();
        auto *chkProton = new QCheckBox(
            st.hasUmu && st.hasProton
                ? "GE-Proton / UMU-Launcher gebruiken (aanbevolen voor games)"
                : "GE-Proton / UMU niet gevonden (systeem-Wine wordt gebruikt)",
            &dlg);
        chkProton->setEnabled(st.hasUmu && st.hasProton);
        chkProton->setChecked(st.hasUmu && st.hasProton && cfg.value("gaming/preferProton", true).toBool());
        auto *chkShortcut = new QCheckBox("Snelkoppeling toevoegen aan Startmenu", &dlg);
        chkShortcut->setChecked(true);
        vl->addWidget(chkDxvk);
        vl->addWidget(chkProton);
        vl->addWidget(chkShortcut);

        if (st.hasWinetricks) {
            auto *wtBtn = new QPushButton("Winetricks: DXVK, VKD3D, VC++ en Corefonts installeren", &dlg);
            wtBtn->setStyleSheet("QPushButton { background: #27272a; color: #f4f4f5; border: 1px solid #3f3f46; border-radius: 6px; padding: 6px 10px; font-size: 11px; }");
            QObject::connect(wtBtn, &QPushButton::clicked, &dlg, [prefixDir, wtBtn] {
                wtBtn->setEnabled(false);
                wtBtn->setText("Winetricks gestart op de achtergrond...");
                QProcessEnvironment wenv = QProcessEnvironment::systemEnvironment();
                wenv.insert("WINEPREFIX", prefixDir);
                QProcess wp;
                wp.setProgram("winetricks");
                wp.setArguments({"-q", "dxvk", "vkd3d", "vcrun2022", "corefonts"});
                wp.setProcessEnvironment(wenv);
                wp.startDetached();
            });
            vl->addWidget(wtBtn);
        }

        auto *row = new QHBoxLayout();
        auto *profileBtn = new QPushButton("Spelprofiel...", &dlg);
        QObject::connect(profileBtn, &QPushButton::clicked, &dlg, [&dlg, prefixDir, fi] {
            editGameProfile(QFileInfo(prefixDir).fileName(), fi.completeBaseName(), &dlg);
        });
        row->addWidget(profileBtn);
        row->addStretch();
        auto *cancelBtn = new QPushButton("Annuleren", &dlg);
        auto *runBtn = new QPushButton("Starten met Wine", &dlg);
        runBtn->setStyleSheet("QPushButton { background: #0067c0; color: white; border: none; border-radius: 6px; padding: 7px 16px; font-weight: bold; }");
        QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
        QObject::connect(runBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
        row->addWidget(cancelBtn);
        row->addWidget(runBtn);
        vl->addLayout(row);

        if (dlg.exec() != QDialog::Accepted)
            return;

        cfg.setValue("gaming/dxvk", chkDxvk->isChecked());
        if (chkProton->isEnabled())
            cfg.setValue("gaming/preferProton", chkProton->isChecked());
        if (chkShortcut->isChecked()) {
            auto stripCtrl = [](QString s) {
                s.remove(QRegularExpression(QStringLiteral("[\\r\\n\\x00]")));
                return s;
            };
            auto escExecArg = [&](QString s) {
                s = stripCtrl(s);
                s.replace('\\', "\\\\").replace('"', "\\\"").replace('$', "\\$").replace('`', "\\`").replace('%', "%%");
                return s;
            };
            const QString deskDir = QDir::homePath() + "/.local/share/applications";
            QDir().mkpath(deskDir);
            const QString pathHash = QString::fromLatin1(
                QCryptographicHash::hash(filePath.toUtf8(), QCryptographicHash::Sha256).toHex().left(8));
            const QString runner = filePath.endsWith(QLatin1String(".msi"), Qt::CaseInsensitive)
                ? QStringLiteral("msiexec /i") : QStringLiteral("wine");
            QFile df(QDir(deskDir).filePath("arento-wine-" + slug + "-" + pathHash + ".desktop"));
            if (df.open(QIODevice::WriteOnly | QIODevice::Text)) {
                df.write(QString(
                    "[Desktop Entry]\n"
                    "Type=Application\n"
                    "Name=%1 (Windows)\n"
                    "Exec=env WINEPREFIX=\"%2\" WINEESYNC=1 WINEFSYNC=1 %3 \"%4\"\n"
                    "Terminal=false\n"
                    "Categories=Game;Utility;\n")
                    .arg(stripCtrl(fi.completeBaseName()), escExecArg(prefixDir), runner, escExecArg(filePath)).toUtf8());
            }
        }
    }

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("WINEPREFIX", prefixDir);
    env.insert("WINEARCH", "win64");
    env.insert("WINEESYNC", "1");
    env.insert("WINEFSYNC", "1");
    if (cfg.value("gaming/dxvk", true).toBool()) {
        env.insert("DXVK_ASYNC", "1");
        env.insert("VKD3D_CONFIG", "dxr");
    }

    const bool isMsi = fi.suffix().compare("msi", Qt::CaseInsensitive) == 0;
    const StackStatus st = probeGamingStack();
    const bool useUmuProton = !isMsi && st.hasUmu && st.hasProton && cfg.value("gaming/preferProton", true).toBool();
    QString program = useUmuProton ? "umu-run" : "wine";
    QStringList args;
    if (useUmuProton) {
        env.insert("PROTONPATH", st.protonPath);
        env.insert("GAMEID", "0");
        args = QStringList{filePath};
    } else {
        args = isMsi ? QStringList{"msiexec", "/i", filePath} : QStringList{filePath};
    }

    const QString profileId = QFileInfo(prefixDir).fileName();
    if (!isMsi && GamingPro::hasGameLaunchProfile(profileId)) {
        const auto prof = GamingPro::loadGameLaunchProfile(profileId);
        for (const QString &pair : GamingPro::buildGameLaunchEnv(prof))
            env.insert(pair.section('=', 0, 0), pair.section('=', 1));
        if (st.hasGamescope) {
            const QScreen *scr = QGuiApplication::primaryScreen();
            const QSize size = scr ? scr->size() * scr->devicePixelRatio() : QSize(1920, 1080);
            args = GamingPro::gamescopeArgs(prof, size) + QStringList{program} + args;
            program = "gamescope";
        }
    }
    const bool measure = cfg.value("gaming/fpsLog", false).toBool() && !QStandardPaths::findExecutable("mangohud").isEmpty();
    if (measure && QDir().mkpath(AppConnect::frameLogFolder()))
        env.insert("MANGOHUD_CONFIG", "read_cfg,autostart_log=5,output_folder=" + AppConnect::frameLogFolder() + (useMh ? "" : ",no_display"));
    if (useMh || measure) {
        args.prepend(program);
        program = "mangohud";
    }
    if (useGm) {
        args.prepend(program);
        program = "gamemoderun";
    }

    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(args);
    proc.setWorkingDirectory(fi.absolutePath());
    proc.setProcessEnvironment(env);
    proc.startDetached();
}

QStringList detectControllers()
{
    QStringList list;
    const auto jsDevs = QDir("/dev/input").entryList({"js*"}, QDir::System);
    for (const QString &js : jsDevs) {
        QString name = js;
        QFile nf(QString("/sys/class/input/%1/device/name").arg(js));
        if (nf.open(QIODevice::ReadOnly)) {
            const QString n = QString::fromUtf8(nf.readAll()).trimmed();
            if (!n.isEmpty()) name = n;
        }
        list << name;
    }
    return list;
}

QMap<QString, int> readControllerBatteries()
{
    QMap<QString, int> out;
    QDir ps("/sys/class/power_supply");
    for (const QString &d : ps.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!d.contains("controller", Qt::CaseInsensitive) && !d.contains("hid", Qt::CaseInsensitive)
            && !d.contains("sony", Qt::CaseInsensitive) && !d.contains("xbox", Qt::CaseInsensitive))
            continue;
        QFile cf(ps.filePath(d + "/capacity"));
        if (cf.open(QIODevice::ReadOnly)) {
            bool ok = false;
            const int pct = QString::fromUtf8(cf.readAll()).trimmed().toInt(&ok);
            if (ok) out.insert(d, qBound(0, pct, 100));
        }
    }
    return out;
}

bool launchWithHybridGpu(const QString &program, const QStringList &args)
{
    const bool hasNvidia = QFileInfo::exists("/dev/nvidiactl") || QFileInfo::exists("/proc/driver/nvidia/version");
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (hasNvidia) {
        env.insert("__NV_PRIME_RENDER_OFFLOAD", "1");
        env.insert("__GLX_VENDOR_LIBRARY_NAME", "nvidia");
        env.insert("__VK_LAYER_NV_optimus", "NVIDIA_only");
    } else {
        env.insert("DRI_PRIME", "1");
    }
    QProcess p;
    p.setProgram(program);
    p.setArguments(args);
    p.setProcessEnvironment(env);
    return p.startDetached();
}

namespace {
QString &cachedGpuName()
{
    static QString name; // GUI thread only
    return name;
}
} // namespace

StackStatus probeGamingStack()
{
    StackStatus st;
    st.hasWine = !QStandardPaths::findExecutable("wine").isEmpty();
    st.hasUmu = !QStandardPaths::findExecutable("umu-run").isEmpty();
    st.hasVulkan = !QStandardPaths::findExecutable("vulkaninfo").isEmpty()
                || QFile::exists("/usr/lib/x86_64-linux-gnu/libvulkan.so.1");
    st.hasGameMode = !QStandardPaths::findExecutable("gamemoderun").isEmpty();
    st.hasMangoHud = !QStandardPaths::findExecutable("mangohud").isEmpty();
    st.hasWinetricks = !QStandardPaths::findExecutable("winetricks").isEmpty();
    st.hasGamescope = !QStandardPaths::findExecutable("gamescope").isEmpty();

    // Locate GE-Proton or Valve Proton
    const QStringList protonRoots = {
        QDir::homePath() + "/.steam/root/compatibilitytools.d",
        QDir::homePath() + "/.local/share/Steam/compatibilitytools.d",
        QDir::homePath() + "/.local/share/Steam/steamapps/common",
        QDir::homePath() + "/.var/app/com.valvesoftware.Steam/.local/share/Steam/compatibilitytools.d"
    };
    for (const QString &root : protonRoots) {
        QDir d(root);
        if (!d.exists()) continue;
        for (const QString &sub : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            if (sub.contains("Proton", Qt::CaseInsensitive) && QFile::exists(d.filePath(sub + "/proton"))) {
                st.hasProton = true;
                st.protonPath = d.filePath(sub);
                break;
            }
        }
        if (st.hasProton) break;
    }

    st.gpuName = cachedGpuName().isEmpty() ? QStringLiteral("Standaard grafische adapter") : cachedGpuName();
    return st;
}

QString gpuNameFromLspci(const QString &lspciOutput)
{
    for (const QString &ln : lspciOutput.split('\n')) {
        if (ln.contains("VGA", Qt::CaseInsensitive) || ln.contains("3D controller", Qt::CaseInsensitive))
            return ln.section(':', 2).trimmed();
    }
    return QString();
}

void queryGpuName(QObject *context, std::function<void(const QString &)> onName)
{
    if (!cachedGpuName().isEmpty()) {
        onName(cachedGpuName());
        return;
    }
    AsyncProc::run("lspci", {}, context, [onName](int code, const QString &out, const QString &) {
        const QString name = code == 0 ? gpuNameFromLspci(out) : QString();
        if (name.isEmpty())
            return; // keep the generic name
        cachedGpuName() = name;
        onName(name);
    }, 5000);
}

void stopRecorderAsync(QProcess *proc, int graceMs, std::function<void()> onDone)
{
    if (proc->state() == QProcess::NotRunning) {
        onDone();
        return;
    }
    // A recorder that was still starting and fails to start never emits finished()
    auto done = std::make_shared<bool>(false);
    auto finish = [done, onDone] {
        if (*done) return;
        *done = true;
        onDone();
    };
    QObject::connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), proc,
                     [finish](int, QProcess::ExitStatus) { finish(); });
    QObject::connect(proc, &QProcess::errorOccurred, proc, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            finish();
    });
    if (proc->program().contains("wf-recorder") && proc->processId() > 0) {
        ::kill(static_cast<pid_t>(proc->processId()), SIGINT);
    } else {
        proc->write("q\n");
        proc->closeWriteChannel();
    }
    // Timers are children of proc: they vanish with it
    QTimer::singleShot(graceMs, proc, [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->terminate();
    });
    QTimer::singleShot(2 * graceMs, proc, [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });
}

QPair<QString, QString> parseSteamManifest(const QString &acfText)
{
    static const QRegularExpression reId("\"appid\"\\s+\"(\\d+)\"");
    static const QRegularExpression reName("\"name\"\\s+\"([^\"]+)\"");
    const auto mId = reId.match(acfText);
    const auto mName = reName.match(acfText);
    return {mId.hasMatch() ? mId.captured(1) : QString(),
            mName.hasMatch() ? mName.captured(1) : QString()};
}

QList<GameEntry> scanInstalledGames()
{
    QList<GameEntry> games;
    QSet<QString> seen;

    // 1. Steam manifests (native + Flatpak)
    const QStringList steamDirs = {
        QDir::homePath() + "/.local/share/Steam/steamapps",
        QDir::homePath() + "/.steam/steam/steamapps",
        QDir::homePath() + "/.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps"
    };
    for (const QString &sd : steamDirs) {
        QDir d(sd);
        if (!d.exists()) continue;
        for (const QString &fn : d.entryList({"appmanifest_*.acf"}, QDir::Files)) {
            QFile f(d.filePath(fn));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
            const auto pair = parseSteamManifest(QString::fromUtf8(f.readAll()));
            if (pair.first.isEmpty() || pair.second.isEmpty()) continue;
            if (pair.second.contains("Proton", Qt::CaseInsensitive) || pair.second.contains("Steam Linux Runtime", Qt::CaseInsensitive))
                continue;
            const QString key = "steam:" + pair.first;
            if (seen.contains(key)) continue;
            seen.insert(key);
            games.append({key, pair.second, "Steam", "xdg-open", {"steam://rungameid/" + pair.first}, sd});
        }
    }

    // 2. Heroic Games Launcher (Epic / Legendary — native & Flatpak)
    const QStringList heroicJsons = {
        QDir::homePath() + "/.config/heroic/legendaryConfig/legendary/installed.json",
        QDir::homePath() + "/.var/app/com.heroicgameslauncher.hgl/config/heroic/legendaryConfig/legendary/installed.json"
    };
    for (const QString &heroicJson : heroicJsons) {
        QFile hf(heroicJson);
        if (hf.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(hf.readAll()).object();
            for (auto it = root.begin(); it != root.end(); ++it) {
                const QJsonObject obj = it.value().toObject();
                const QString title = obj.value("title").toString(it.key());
                const QString key = "heroic:" + it.key();
                if (seen.contains(key)) continue;
                seen.insert(key);
                games.append({key, title, "Heroic", "xdg-open", {"heroic://launch/" + it.key()}, obj.value("install_path").toString()});
            }
        }
    }

    // 3. Arento isolated Wine prefixes (<slug>_<8hex>)
    QDir wdir(QDir::homePath() + "/.local/share/arento/wine-prefixes");
    if (wdir.exists()) {
        for (const QString &sub : wdir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            const QString key = "wine:" + sub;
            const QString name = sub.contains('_') ? sub.section('_', 0, -2) : sub;
            games.append({key, name.isEmpty() ? sub : name, "Wine", "winecfg", {}, wdir.filePath(sub)});
        }
    }
    return games;
}

} // namespace Gaming

// ============================================================================
// GameBarOverlay (Windows 11 Xbox Game Bar-style HUD — Win + G)
// ============================================================================
GameBarOverlay::GameBarOverlay(QWidget *parent)
    : QWidget(parent)
    , m_timer(new QTimer(this))
{
    setFixedSize(760, 290);
    setFocusPolicy(Qt::StrongFocus);
    hide();

    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(20, 16, 20, 16);
    vl->setSpacing(12);

    // Top bar
    auto *hdr = new QHBoxLayout();
    auto *title = new QLabel("<b style='font-size:16px; color:white;'>Arento Game Bar</b>  <span style='font-size:11px; color:#60cdff;'>Win + G</span>", this);
    title->setStyleSheet("background: transparent;");
    auto *closeBtn = new QPushButton("\u2715", this);
    closeBtn->setFixedSize(28, 28);
    closeBtn->setFocusPolicy(Qt::NoFocus);
    closeBtn->setStyleSheet("QPushButton { background: rgba(255,255,255,18); color: white; border: none; border-radius: 6px; }"
                            "QPushButton:hover { background: #c42b1c; }");
    connect(closeBtn, &QPushButton::clicked, this, &QWidget::hide);
    hdr->addWidget(title);
    hdr->addStretch();
    hdr->addWidget(closeBtn);
    vl->addLayout(hdr);

    // 3 Glass HUD Cards: Prestaties | Opnemen & Audio | Snel starten
    auto *cards = new QHBoxLayout();
    cards->setSpacing(12);

    auto makeCard = [&](const QString &heading) {
        auto *c = new QWidget(this);
        c->setStyleSheet("QWidget { background: rgba(255,255,255,14); border: 1px solid rgba(255,255,255,26); border-radius: 10px; }"
                         "QLabel { color: #f4f4f5; background: transparent; border: none; }"
                         "QPushButton { background: rgba(255,255,255,18); color: white; border: 1px solid rgba(255,255,255,28); border-radius: 6px; padding: 6px 10px; font-size: 11px; }"
                         "QPushButton:hover { background: #0067c0; border-color: #60cdff; }"
                         "QPushButton:checked { background: #16a34a; border-color: #22c55e; font-weight: bold; }");
        auto *cl = new QVBoxLayout(c);
        cl->setContentsMargins(14, 12, 14, 12);
        cl->setSpacing(8);
        auto *hl = new QLabel("<b>" + heading + "</b>", c);
        hl->setStyleSheet("font-size: 13px; color: #60cdff;");
        cl->addWidget(hl);
        return c;
    };

    // Card 1: Live Performance + GameMode + MangoHud
    auto *perfCard = makeCard("Prestaties & Game Mode");
    auto *pl = qobject_cast<QVBoxLayout *>(perfCard->layout());
    m_cpuLbl = new QLabel("CPU: meten...", perfCard);
    m_ramLbl = new QLabel("RAM: meten...", perfCard);
    m_ctrlLbl = new QLabel("Controllers: scannen...", perfCard);
    m_ctrlLbl->setStyleSheet("font-size: 11px; color: #a1a1aa;");

    QSettings cfg("Arento", "ArentoOS");
    m_gmBtn = new QPushButton("Game Mode: AAN", perfCard);
    m_gmBtn->setCheckable(true);
    m_gmBtn->setChecked(cfg.value("gaming/gamemode", true).toBool());
    m_gmBtn->setText(m_gmBtn->isChecked() ? "Game Mode: AAN" : "Game Mode: UIT");
    connect(m_gmBtn, &QPushButton::toggled, this, [this](bool on) {
        QSettings("Arento", "ArentoOS").setValue("gaming/gamemode", on);
        QSettings("Arento", "ArentoOS").setValue("notifications/dnd", on);
        m_gmBtn->setText(on ? "Game Mode: AAN" : "Game Mode: UIT");
        if (on) QProcess::startDetached("pkill", {"-x", "picom"});
        else QProcess::startDetached("picom", {"--config", "/etc/xdg/arento/picom.conf", "--backend", "xrender", "--blur-method", "none", "-b"});
        emit toastRequested("Game Mode", on ? "Game Mode actief (Niet storen + lage latentie)." : "Game Mode uitgeschakeld.");
    });

    m_mhBtn = new QPushButton("FPS Overlay (MangoHud)", perfCard);
    m_mhBtn->setCheckable(true);
    m_mhBtn->setChecked(cfg.value("gaming/mangohud", false).toBool());
    connect(m_mhBtn, &QPushButton::toggled, this, [](bool on) {
        QSettings("Arento", "ArentoOS").setValue("gaming/mangohud", on);
    });

    pl->addWidget(m_cpuLbl);
    pl->addWidget(m_ramLbl);
    pl->addWidget(m_ctrlLbl);
    pl->addWidget(m_gmBtn);
    pl->addWidget(m_mhBtn);
    pl->addStretch();

    // Card 2: Capture & Audio
    auto *capCard = makeCard("Opnemen & Audio");
    auto *cl2 = qobject_cast<QVBoxLayout *>(capCard->layout());
    auto *shotBtn = new QPushButton("\U0001F4F7  Screenshot maken", capCard);
    connect(shotBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit screenshotRequested();
    });
    m_recBtn = new QPushButton("\u23FA  Gameplay opnemen (MP4)", capCard);
    connect(m_recBtn, &QPushButton::clicked, this, &GameBarOverlay::toggleRecording);
    m_replayBtn = new QPushButton("\u21BA  Herhaling: UIT", capCard);
    connect(m_replayBtn, &QPushButton::clicked, this, &GameBarOverlay::toggleReplayBuffer);
    auto *saveReplayBtn = new QPushButton("Herhaling opslaan", capCard);
    connect(saveReplayBtn, &QPushButton::clicked, this, &GameBarOverlay::saveReplayClip);

    auto *volLbl = new QLabel("Master volume", capCard);
    auto *volSl = new QSlider(Qt::Horizontal, capCard);
    volSl->setRange(0, 100);
    // Real default-sink volume (pactl / wpctl); disabled with a hint when neither exists
    volSl->setObjectName("gameBarVolume");
    volLbl->setObjectName("gameBarVolumeLabel");
    SystemVolume::bindSlider(volSl);
    connect(volSl, &QSlider::valueChanged, this, [volLbl](int v) {
        volLbl->setText(QString("Master volume: %1%").arg(v));
    });
    if (SystemVolume::availableTool() == SystemVolume::Tool::None)
        volLbl->setText("Master volume (installeer pulseaudio-utils)");
    cl2->addWidget(shotBtn);
    cl2->addWidget(m_recBtn);
    cl2->addWidget(m_replayBtn);
    cl2->addWidget(saveReplayBtn);
    cl2->addSpacing(6);
    cl2->addWidget(volLbl);
    cl2->addWidget(volSl);
    cl2->addStretch();

    // Card 3: Quick Game Launchers & .exe Runner
    auto *launchCard = makeCard("Games & Windows .exe");
    auto *ll = qobject_cast<QVBoxLayout *>(launchCard->layout());
    auto *exeBtn = new QPushButton("Windows .exe / .msi starten...", launchCard);
    connect(exeBtn, &QPushButton::clicked, this, [this] {
        hide();
        const QString p = QFileDialog::getOpenFileName(this, "Windows-app of game kiezen",
            QDir::homePath(), "Windows-bestanden (*.exe *.msi)");
        if (!p.isEmpty()) Gaming::launchWindowsBinary(p, parentWidget());
    });
    auto *bottlesBtn = new QPushButton("Bottles (Windows prefixes)", launchCard);
    connect(bottlesBtn, &QPushButton::clicked, this, [this] {
        hide();
        QProcess::startDetached("flatpak", {"run", "com.usebottles.bottles"});
    });
    auto *steamBtn = new QPushButton("Steam / Heroic (Store)", launchCard);
    connect(steamBtn, &QPushButton::clicked, this, [this] {
        hide();
        emit openStoreGamingRequested();
    });
    ll->addWidget(exeBtn);
    ll->addWidget(bottlesBtn);
    ll->addWidget(steamBtn);
    ll->addStretch();

    cards->addWidget(perfCard, 1);
    cards->addWidget(capCard, 1);
    cards->addWidget(launchCard, 1);
    vl->addLayout(cards, 1);

    connect(m_timer, &QTimer::timeout, this, &GameBarOverlay::refreshLiveStats);
}

GameBarOverlay::~GameBarOverlay()
{
    auto stopGracefully = [](QProcess *p) {
        if (!p) return;
        if (p->state() == QProcess::Running) {
            p->write("q\n");
            p->closeWriteChannel();
            if (!p->waitForFinished(1500)) {
                p->terminate();
                p->waitForFinished(500);
            }
        }
    };
    stopGracefully(m_recProc);
    stopGracefully(m_replayProc);
    // Recorders still finishing an earlier asynchronous stop have already been asked to quit
    for (QProcess *p : findChildren<QProcess *>()) {
        p->disconnect(); // no callbacks into the closing overlay
        if (p->state() != QProcess::NotRunning && !p->waitForFinished(1500)) {
            p->terminate();
            p->waitForFinished(500);
        }
    }
}

void GameBarOverlay::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

void GameBarOverlay::toggleVisible(const QSize &desktopSize)
{
    if (isVisible()) {
        m_timer->stop();
        hide();
        return;
    }
    // Floating (Wayland) overlays are placed in screen coordinates
    move(PopupHost::desktopOrigin(this) + QPoint((desktopSize.width() - width()) / 2, 56));
    refreshLiveStats();
    m_timer->start(1500);
    show();
    raise();
    setFocus();
}

// Re-read the volume each time the bar opens: the label follows the value, and a first query
// that failed (audio server not up yet) no longer leaves the slider disabled for good
void GameBarOverlay::showEvent(QShowEvent *e)
{
    QWidget::showEvent(e);
    if (SystemVolume::availableTool() == SystemVolume::Tool::None)
        return;
    QPointer<QSlider> slider(findChild<QSlider *>("gameBarVolume"));
    QPointer<QLabel> label(findChild<QLabel *>("gameBarVolumeLabel"));
    const int gen = slider ? slider->property("volGen").toInt() : 0;
    SystemVolume::query(this, [slider, label, gen](int pct) {
        if (!slider || pct < 0 || slider->property("volGen").toInt() != gen)
            return;
        {
            const QSignalBlocker block(slider);
            slider->setValue(qMin(pct, slider->maximum()));
        }
        slider->setEnabled(true);
        slider->setToolTip(QString("Volume: %1%").arg(pct));
        if (label)
            label->setText(QString("Master volume: %1%").arg(slider->value()));
    });
}

void GameBarOverlay::refreshLiveStats()
{
    QFile sf("/proc/stat");
    if (sf.open(QIODevice::ReadOnly)) {
        const QStringList p = QString::fromUtf8(sf.readLine()).trimmed().split(QRegularExpression("\\s+"));
        if (p.size() >= 5) {
            const qint64 idle = p[4].toLongLong();
            qint64 total = 0;
            for (int i = 1; i < p.size(); ++i) total += p[i].toLongLong();
            if (m_prevTotal > 0 && total > m_prevTotal) {
                const int pct = qBound(0, qRound(100.0 * (1.0 - double(idle - m_prevIdle) / double(total - m_prevTotal))), 100);
                m_cpuLbl->setText(QString("CPU-gebruik: <b>%1%</b>").arg(pct));
            }
            m_prevIdle = idle;
            m_prevTotal = total;
        }
    }
    QFile mf("/proc/meminfo");
    if (mf.open(QIODevice::ReadOnly)) {
        qint64 tot = 0, avail = 0;
        for (const QString &ln : QString::fromUtf8(mf.readAll()).split('\n', Qt::SkipEmptyParts)) {
            if (ln.startsWith("MemTotal:")) tot = ln.split(QRegularExpression("\\s+")).value(1).toLongLong();
            else if (ln.startsWith("MemAvailable:")) avail = ln.split(QRegularExpression("\\s+")).value(1).toLongLong();
        }
        if (tot > 0) {
            const double used = (tot - avail) / (1024.0 * 1024.0);
            const double tgb = tot / (1024.0 * 1024.0);
            m_ramLbl->setText(QString("Geheugen: <b>%1 / %2 GB</b>").arg(used, 0, 'f', 1).arg(tgb, 0, 'f', 1));
        }
    }
    const QStringList ctrls = Gaming::detectControllers();
    m_ctrlLbl->setText(ctrls.isEmpty() ? "Controller: geen aangesloten" : ("Controller: " + ctrls.join(", ")));
}

void GameBarOverlay::toggleRecording()
{
    if (m_recProc) {
        QProcess *proc = m_recProc;
        m_recProc = nullptr;
        proc->disconnect(this);
        m_recBtn->setText("\u23F3  Opname afronden...");
        m_recBtn->setEnabled(false);
        const int graceMs = proc->program().contains("ffmpeg") ? 5000 : 3000;
        Gaming::stopRecorderAsync(proc, graceMs, [this, proc, path = m_recPath] {
            const bool ok = proc->exitStatus() == QProcess::NormalExit && proc->exitCode() == 0
                            && QFileInfo(path).size() > 0;
            proc->deleteLater();
            m_recBtn->setEnabled(true);
            m_recBtn->setText("\u23FA  Gameplay opnemen (MP4)");
            emit toastRequested("Arento Game Bar", ok ? "Gameplay-opname opgeslagen in Video's."
                                                      : "Gameplay-opname afgebroken of mislukt.");
        });
        return;
    }
    const bool isWayland = !qEnvironmentVariable("WAYLAND_DISPLAY").isEmpty();
    const bool hasWfRec = !QStandardPaths::findExecutable("wf-recorder").isEmpty();
    const bool hasFfmpeg = !QStandardPaths::findExecutable("ffmpeg").isEmpty();
    if (!(isWayland && hasWfRec) && !hasFfmpeg) {
        emit toastRequested("Arento Game Bar", "Installeer ffmpeg (of wf-recorder op Wayland) voor gameplay-opnames.");
        return;
    }
    const QString vdir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    QDir().mkpath(vdir);
    m_recPath = QDir(vdir).filePath("Gameplay_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".mp4");
    m_recProc = new QProcess(this);
    QProcess *proc = m_recProc;
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || m_recProc != proc) return;
        m_recProc = nullptr;
        proc->deleteLater();
        m_recBtn->setText("\u23FA  Gameplay opnemen (MP4)");
        emit toastRequested("Arento Game Bar", "Gameplay-opname kon niet worden gestart.");
    });
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, proc](int code, QProcess::ExitStatus st) {
        if (m_recProc != proc) return;
        m_recProc = nullptr;
        proc->deleteLater();
        m_recBtn->setText("\u23FA  Gameplay opnemen (MP4)");
        emit toastRequested("Arento Game Bar",
                            (st == QProcess::NormalExit && code == 0 && QFileInfo(m_recPath).size() > 0)
                                ? "Gameplay-opname opgeslagen in Video's."
                                : QString("Gameplay-opname onverwacht gestopt (foutcode %1).").arg(code));
    });
    QScreen *scr = QGuiApplication::primaryScreen();
    if (isWayland && hasWfRec) {
        QStringList wfArgs;
        if (scr && !scr->name().isEmpty())
            wfArgs << "-o" << scr->name();
        wfArgs << "-f" << m_recPath;
        m_recProc->start("wf-recorder", wfArgs);
    } else {
        const QString disp = qEnvironmentVariable("DISPLAY", ":0.0");
        const QRect sg = scr ? scr->geometry() : QRect(0, 0, 1920, 1080);
        const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
        const QString sz = QString("%1x%2").arg(qRound(sg.width() * dpr)).arg(qRound(sg.height() * dpr));
        const QString dispIn = QString("%1+%2,%3").arg(disp).arg(sg.x()).arg(sg.y());
        m_recProc->start("ffmpeg", Gaming::captureArgs(Gaming::captureOptions(), sz, dispIn) + QStringList{m_recPath});
    }
    m_recBtn->setText("\u23F9  Opname stoppen");
    emit toastRequested("Arento Game Bar", "Gameplay-opname gestart!");
}

void GameBarOverlay::toggleReplayBuffer()
{
    if (m_replayProc) {
        QProcess *proc = m_replayProc;
        m_replayProc = nullptr;
        m_replayStopping = proc;
        Gaming::stopRecorderAsync(proc, 3000, [proc] { proc->deleteLater(); });
        m_replayBtn->setText("\u21BA  Herhaling: UIT");
        emit toastRequested("Arento Game Bar", "De herhaling is gestopt.");
        return;
    }
    if (QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
        emit toastRequested("Arento Game Bar", "Installeer ffmpeg voor de Replay Buffer.");
        return;
    }
    if (m_replayStopping && m_replayStopping->state() != QProcess::NotRunning) {
        // The previous buffer is still closing its last segment in the same files: start the new
        // one when it is done (it gets its own grace period, nothing is killed here)
        if (!m_replayBtn->isEnabled())
            return; // a restart is already waiting
        m_replayBtn->setEnabled(false);
        auto restarted = std::make_shared<bool>(false);
        auto restart = [this, restarted] {
            if (*restarted) return;
            *restarted = true;
            m_replayBtn->setEnabled(true);
            toggleReplayBuffer();
        };
        connect(m_replayStopping.data(), QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [restart](int, QProcess::ExitStatus) { restart(); });
        connect(m_replayStopping.data(), &QProcess::errorOccurred, this, [restart](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart)
                restart();
        });
        emit toastRequested("Arento Game Bar", "Vorige Replay Buffer wordt afgerond...");
        return;
    }
    const QString runtimeBase = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString ringDir = (runtimeBase.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        : runtimeBase) + "/arento-replay";
    QDir().mkpath(ringDir);
    QFile::setPermissions(ringDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    const QString disp = qEnvironmentVariable("DISPLAY", ":0.0");
    QScreen *scr = QGuiApplication::primaryScreen();
    const QRect sg = scr ? scr->geometry() : QRect(0, 0, 1920, 1080);
    const qreal dpr = scr ? qMax<qreal>(1.0, scr->devicePixelRatio()) : 1.0;
    const QString sz = QString("%1x%2").arg(qRound(sg.width() * dpr)).arg(qRound(sg.height() * dpr));
    const QString dispIn = QString("%1+%2,%3").arg(disp).arg(sg.x()).arg(sg.y());
    m_replayProc = new QProcess(this);
    // Pieces of five seconds; one more than asked, because the newest is still being written.
    // Pieces of an earlier, longer setting would come back in the clip.
    for (const QString &old : QDir(ringDir).entryList({"seg_*.mp4"}, QDir::Files))
        QFile::remove(ringDir + '/' + old);
    const auto options = Gaming::captureOptions();
    m_replayProc->start("ffmpeg", Gaming::captureArgs(options, sz, dispIn)
        + QStringList{"-g", QString::number(options.fps * 5), "-f", "segment", "-segment_time", "5", "-segment_wrap",
                      QString::number(options.replaySeconds / 5 + 1), "-reset_timestamps", "1", ringDir + "/seg_%03d.mp4"});
    m_replayBtn->setText(QString("\u21BA  Herhaling (%1 s): AAN").arg(options.replaySeconds));
    emit toastRequested("Arento Game Bar", QString("De laatste %1 seconden worden steeds bewaard.").arg(options.replaySeconds));
}

void GameBarOverlay::saveReplayClip()
{
    const QString runtimeBase = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    const QString ringDir = (runtimeBase.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        : runtimeBase) + "/arento-replay";
    QDir rdir(ringDir);
    QFileInfoList segs = rdir.entryInfoList({"seg_*.mp4"}, QDir::Files | QDir::NoSymLinks, QDir::Time | QDir::Reversed);
    // Exclude the newest (currently open/actively written) segment while the replay buffer is running
    const bool writing = (m_replayProc && m_replayProc->state() == QProcess::Running)
                         || (m_replayStopping && m_replayStopping->state() != QProcess::NotRunning);
    if (writing && !segs.isEmpty())
        segs.removeLast();
    if (segs.isEmpty()) {
        emit toastRequested("Arento Game Bar", "Geen voltooide replay-segmenten gevonden.");
        return;
    }

    QFile listFile(rdir.filePath("list.txt"));
    if (!listFile.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return;
    for (const QFileInfo &fi : segs) {
        // Use safe relative filenames inside the private 0700 ringDir (no -safe 0, no sh -c).
        listFile.write(QString("file '%1'\n").arg(fi.fileName()).toUtf8());
    }
    listFile.close();

    const QString outDir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    QDir().mkpath(outDir);
    const QString out = QDir(outDir).filePath("ArentoReplay_" + QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".mp4");
    QProcess::startDetached("ffmpeg", {"-y", "-f", "concat", "-i", "list.txt", "-c", "copy", out}, ringDir);
    emit toastRequested("Arento Game Bar", "De herhaling is opgeslagen als " + QFileInfo(out).fileName());
}

void GameBarOverlay::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    // Game Bar is always sleek dark frosted Acrylic HUD like Windows 11 Xbox Game Bar
    Acrylic::paintSurface(p, this, rect(), 14, true, false);
}

void GameBarOverlay::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape) hide();
    else QWidget::keyPressEvent(e);
}
