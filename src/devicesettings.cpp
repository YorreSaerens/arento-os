#include "devicesettings.h"
#include "asyncproc.h"
#include "displaybackend.h"
#include "hardwarepro.h"
#include "settingsui.h"
#include "sysbackends.h"
#include "systemdepth.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>

using namespace SettingsUi;

namespace DeviceSettings {

static const QString kUsbRulePath = QStringLiteral("/etc/udev/rules.d/90-arento-usb-wake.rules");
static const QString kLeAudioPath = QStringLiteral("/etc/systemd/system/bluetooth.service.d/arento-le-audio.conf");

// ---------------------------------------------------------------------------
// Logic
// ---------------------------------------------------------------------------
QString spatialSoundConfig()
{
    return QStringLiteral(
        "# Arento OS: ruimtelijk geluid voor een koptelefoon\n"
        "context.modules = [\n"
        "  { name = libpipewire-module-filter-chain\n"
        "    flags = [ ifexists nofail ]\n"
        "    args = {\n"
        "      node.description = \"Ruimtelijk geluid (koptelefoon)\"\n"
        "      media.name = \"Ruimtelijk geluid (koptelefoon)\"\n"
        "      filter.graph = {\n"
        "        nodes = [\n"
        "          { type = builtin name = inL label = copy }\n"
        "          { type = builtin name = inR label = copy }\n"
        "          { type = builtin name = lowL label = bq_lowpass control = { \"Freq\" = 700.0 \"Q\" = 0.7 } }\n"
        "          { type = builtin name = lowR label = bq_lowpass control = { \"Freq\" = 700.0 \"Q\" = 0.7 } }\n"
        "          { type = builtin name = lateL label = delay config = { \"max-delay\" = 0.01 } control = { \"Delay (s)\" = 0.0003 } }\n"
        "          { type = builtin name = lateR label = delay config = { \"max-delay\" = 0.01 } control = { \"Delay (s)\" = 0.0003 } }\n"
        "          { type = builtin name = outL label = mixer control = { \"Gain 1\" = 0.75 \"Gain 2\" = 0.35 } }\n"
        "          { type = builtin name = outR label = mixer control = { \"Gain 1\" = 0.75 \"Gain 2\" = 0.35 } }\n"
        "        ]\n"
        "        links = [\n"
        "          { output = \"inL:Out\" input = \"outL:In 1\" }\n"
        "          { output = \"inR:Out\" input = \"outR:In 1\" }\n"
        "          { output = \"inL:Out\" input = \"lowL:In\" }\n"
        "          { output = \"inR:Out\" input = \"lowR:In\" }\n"
        "          { output = \"lowL:Out\" input = \"lateL:In\" }\n"
        "          { output = \"lowR:Out\" input = \"lateR:In\" }\n"
        "          { output = \"lateL:Out\" input = \"outR:In 2\" }\n"
        "          { output = \"lateR:Out\" input = \"outL:In 2\" }\n"
        "        ]\n"
        "        inputs = [ \"inL:In\" \"inR:In\" ]\n"
        "        outputs = [ \"outL:Out\" \"outR:Out\" ]\n"
        "      }\n"
        "      audio.channels = 2\n"
        "      audio.position = [ FL FR ]\n"
        "      capture.props = { node.name = \"arento_spatial\" media.class = Audio/Sink }\n"
        "      playback.props = { node.name = \"arento_spatial_out\" node.passive = true }\n"
        "    }\n"
        "  }\n"
        "]\n");
}

QList<BoltDevice> parseBoltctl(const QString &output)
{
    // " ● Dock" starts a device; its own fields are one level deep
    static const QRegularExpression field(QStringLiteral("^\\s*[├└]─ (name|uuid|status):\\s+(.+)$"));
    QList<BoltDevice> out;
    for (const QString &line : output.split('\n')) {
        const QString text = line.trimmed();
        if (text.startsWith(QStringLiteral("● ")) || text.startsWith(QStringLiteral("○ "))) {
            out << BoltDevice{QString(), text.mid(2).trimmed(), QString()};
            continue;
        }
        const auto m = field.match(line);
        if (!m.hasMatch() || out.isEmpty())
            continue;
        const QString value = m.captured(2).trimmed();
        if (m.captured(1) == QLatin1String("uuid"))
            out.last().uuid = value;
        else if (m.captured(1) == QLatin1String("status"))
            out.last().status = value;
        else
            out.last().name = value;
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const BoltDevice &d) { return d.uuid.isEmpty(); }), out.end());
    return out;
}

QStringList penCurve(double gamma)
{
    const double g = std::isfinite(gamma) ? qBound(0.5, gamma, 2.0) : 1.0;
    const int bend = g < 1.0 ? qRound((1.0 - g) * 100) : qRound((g - 1.0) * 50); // 0..50
    const QString a = QString::number(bend), b = QString::number(100 - bend);
    if (g < 1.0)
        return {"0", a, b, "100"};
    return {a, "0", "100", b};
}

QStringList penButton(const QString &action)
{
    if (action == QLatin1String("RightClick"))
        return {"button", "+3"};
    if (action == QLatin1String("MiddleClick"))
        return {"button", "+2"};
    if (action == QLatin1String("Undo"))
        return {"key", "+ctrl", "z", "-ctrl"};
    return {"button", "0"};
}

QStringList parsePens(const QString &devices)
{
    // "Wacom Intuos S Pen stylus     id: 12  type: STYLUS"
    static const QRegularExpression pen(QStringLiteral("^(.+?)\\s+id:\\s*\\d+\\s+type:\\s*STYLUS\\s*$"));
    QStringList out;
    for (const QString &line : devices.split('\n')) {
        const auto m = pen.match(line.trimmed());
        if (m.hasMatch())
            out << m.captured(1);
    }
    return out;
}

int brightnessForLux(double lux)
{
    // The eye works on a logarithmic scale: 1 lux is a dark room, 1000 a bright office
    if (!std::isfinite(lux) || lux <= 1.0)
        return 15;
    return qBound(15, qRound(15 + 85 * std::log10(lux) / 3.0), 100);
}

QString xrandrRotation(const QString &orientation)
{
    static const QHash<QString, QString> known{{"normal", "normal"}, {"bottom-up", "inverted"}, {"left-up", "left"}, {"right-up", "right"}};
    return known.value(orientation);
}

bool isConvertible(int type)
{
    return type == 30 || type == 31 || type == 32; // tablet, convertible, detachable
}

QString usbWakeRule()
{
    return QStringLiteral("# Arento OS: usb-apparaten maken de pc niet wakker\n"
                          "ACTION==\"add|change\", SUBSYSTEM==\"usb\", ATTR{power/wakeup}==\"enabled\", ATTR{power/wakeup}=\"disabled\"\n");
}

// ---------------------------------------------------------------------------
// Sound
// ---------------------------------------------------------------------------
bool spatialSound()
{
    return SystemDepth::spatialAudioMode() != SystemDepth::SpatialAudioMode::Off;
}

void setSpatialSound(bool on)
{
    const QString dir = QDir::homePath() + "/.config/pipewire/pipewire.conf.d";
    const QString path = dir + "/arento-spatial.conf";
    if (on) {
        QDir().mkpath(dir);
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(spatialSoundConfig().toUtf8()) <= 0)
            return;
    } else {
        QFile::remove(path);
    }
    SystemDepth::setSpatialAudioMode(on ? SystemDepth::SpatialAudioMode::VirtualHrtf : SystemDepth::SpatialAudioMode::Off);
    // The new output exists once PipeWire runs again; without it the session picks the next one
    QProcess::startDetached("sh", {"-c", on ? "systemctl --user restart pipewire pipewire-pulse wireplumber; sleep 2; pactl set-default-sink arento_spatial"
                                            : "systemctl --user restart pipewire pipewire-pulse wireplumber"});
}

QWidget *soundCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    auto *spatial = addCombo(addCard(box, "Ruimtelijk geluid", "Voor een koptelefoon: het geluid klinkt minder in je hoofd. Lopend geluid stopt even bij het omschakelen."),
                             {"Uit", "Koptelefoon"}, spatialSound() ? 1 : 0, "Ruimtelijk geluid");
    QObject::connect(spatial, &QComboBox::currentIndexChanged, box, [](int i) { setSpatialSound(i == 1); });

    // Two outputs at once, for example two pairs of headphones
    QLabel *status = nullptr;
    auto *row = addCard(box, "Geluid delen", "Speel hetzelfde geluid af op twee apparaten", &status);
    auto *first = addCombo(row, {"Zoeken..."}, 0, "Eerste apparaat");
    auto *second = addCombo(row, {"Zoeken..."}, 0, "Tweede apparaat");
    auto *start = addButton(row, "Delen", "actionBtn");
    auto *stop = addButton(row, "Stoppen");
    start->setEnabled(false);
    AsyncProc::run("env", {"LC_ALL=C", "pactl", "list", "sinks"}, box, [=](int code, const QString &out, const QString &) {
        first->clear();
        second->clear();
        for (const auto &device : code == 0 ? SystemDepth::parseAudioDevices(out, false) : decltype(SystemDepth::parseAudioDevices(out, false))()) {
            if (device.id.startsWith("arento_"))
                continue;
            first->addItem(device.description, device.id);
            second->addItem(device.description, device.id);
        }
        const int count = first->count();
        second->setCurrentIndex(count > 1 ? 1 : 0);
        start->setEnabled(count > 1);
        for (QWidget *w : {static_cast<QWidget *>(first), static_cast<QWidget *>(second), static_cast<QWidget *>(start), static_cast<QWidget *>(stop)})
            w->setVisible(count > 1);
        if (count < 2)
            status->setText("Hiervoor zijn twee geluidsapparaten nodig");
    }, 5000);
    static const QString stopScript = QStringLiteral(
        "for m in $(pactl list short modules | awk '/sink_name=arento_samen/ {print $1}'); do pactl unload-module \"$m\"; done; ");
    QObject::connect(start, &QPushButton::clicked, box, [=] {
        if (first->currentData() == second->currentData()) {
            status->setText("Kies twee verschillende apparaten");
            return;
        }
        AsyncProc::run("sh", {"-c", stopScript + "pactl load-module module-combine-sink sink_name=arento_samen \"slaves=$1,$2\" && pactl set-default-sink arento_samen",
                              "sh", first->currentData().toString(), second->currentData().toString()}, box, [status](int code, const QString &, const QString &err) {
            status->setText(code == 0 ? QString("Het geluid speelt nu op beide apparaten") : firstLine(err, "Delen is niet gelukt"));
        }, 10000);
    });
    QObject::connect(stop, &QPushButton::clicked, box, [=] {
        AsyncProc::run("sh", {"-c", stopScript + "true"}, box, [status](int, const QString &, const QString &) { status->setText("Delen is gestopt"); }, 10000);
    });
    return box;
}

QWidget *bluetoothCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *status = nullptr;
    const bool le = QFile::exists(kLeAudioPath);
    auto *cb = addCombo(addCard(box, "LE Audio en hoortoestellen", "Experimenteel. Bluetooth start opnieuw, verbindingen vallen even weg.", &status),
                        {"Uit", "Aan"}, le ? 1 : 0, "LE Audio en hoortoestellen");
    QObject::connect(cb, &QComboBox::currentIndexChanged, box, [box, status](int i) {
        const auto done = [status, i](bool ok, const QString &err) {
            if (ok) {
                SystemDepth::setBluetoothLeAudioEnabled(i == 1);
                SystemDepth::setHearingAidSupportEnabled(i == 1);
            }
            status->setText(ok ? QString(i == 1 ? "Ingeschakeld. Koppel je oordopjes opnieuw." : "Uitgeschakeld") : firstLine(err, "Aanpassen is niet gelukt"));
        };
        const QString restart = QStringLiteral("systemctl daemon-reload && systemctl restart bluetooth");
        if (i == 1) {
            // The daemon path of Debian; the UUID switches the ISO sockets of the kernel on
            writeSystemFile(box, kLeAudioPath,
                            "[Service]\nExecStart=\nExecStart=/usr/libexec/bluetooth/bluetoothd --experimental --kernel=6fbaf188-05e0-496a-9885-d6ddfdb4e03e\n",
                            "if [ ! -x /usr/libexec/bluetooth/bluetoothd ]; then rm -f \"$1\"; echo 'Deze versie van Bluetooth kan dit niet' >&2; exit 1; fi && " + restart, done);
        } else {
            AsyncProc::run("pkexec", {"sh", "-c", "rm -f -- \"$1\" && " + restart, "sh", kLeAudioPath}, box,
                           [done](int code, const QString &, const QString &err) { done(code == 0, err); }, 120000);
        }
    });

    auto *nearby = addCombo(addCard(box, "Melding bij een nieuw apparaat in de buurt", "Zoekt af en toe naar koptelefoons, muizen en toetsenborden. Kost een beetje accu."),
                            {"Uit", "Aan"}, SystemDepth::isSwiftPairEnabled() ? 1 : 0, "Melding bij een nieuw apparaat in de buurt");
    QObject::connect(nearby, &QComboBox::currentIndexChanged, box, [](int i) { SystemDepth::setSwiftPairEnabled(i == 1); });
    return box;
}

// ---------------------------------------------------------------------------
// Sensors
// ---------------------------------------------------------------------------
static bool turnsByDefault()
{
    QFile f("/sys/class/dmi/id/chassis_type");
    return f.open(QIODevice::ReadOnly) && isConvertible(f.readAll().trimmed().toInt());
}

bool rotationLocked()
{
    return settings().value("display/rotationLock", !turnsByDefault()).toBool();
}

void setRotationLocked(bool locked)
{
    settings().setValue("display/rotationLock", locked);
}

QWidget *sensorCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    stack(box);
    QLabel *rotationNote = nullptr, *lightNote = nullptr;
    auto *lock = addCombo(addCard(box, "Draaivergrendeling", "Uit: het beeld draait mee als je het scherm draait", &rotationNote),
                          {"Uit", "Aan"}, rotationLocked() ? 1 : 0, "Draaivergrendeling");
    QObject::connect(lock, &QComboBox::currentIndexChanged, box, [](int i) { setRotationLocked(i == 1); });
    auto *light = addCombo(addCard(box, "Helderheid aanpassen aan het licht", "Gebruikt de lichtsensor van je laptop", &lightNote),
                           {"Uit", "Aan"}, settings().value("display/adaptiveBrightness", false).toBool() ? 1 : 0, "Helderheid aanpassen aan het licht");
    QObject::connect(light, &QComboBox::currentIndexChanged, box, [](int i) { settings().setValue("display/adaptiveBrightness", i == 1); });

    QDBusMessage ask = QDBusMessage::createMethodCall("net.hadess.SensorProxy", "/net/hadess/SensorProxy", "org.freedesktop.DBus.Properties", "GetAll");
    ask << QStringLiteral("net.hadess.SensorProxy");
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(ask, 3000), box);
    QObject::connect(w, &QDBusPendingCallWatcher::finished, box, [=] {
        const QDBusPendingReply<QVariantMap> reply = *w;
        const QVariantMap has = reply.isError() ? QVariantMap() : reply.value();
        w->deleteLater();
        if (!has.value("HasAccelerometer").toBool()) {
            lock->setEnabled(false);
            rotationNote->setText("Geen draaisensor gevonden (pakket iio-sensor-proxy)");
        }
        if (!has.value("HasAmbientLight").toBool()) {
            light->setEnabled(false);
            lightNote->setText("Geen lichtsensor gevonden (pakket iio-sensor-proxy)");
        }
    });
    return box;
}

// ---------------------------------------------------------------------------
// Wake-up
// ---------------------------------------------------------------------------
QWidget *wakeCards(QWidget *parent)
{
    auto *box = new QWidget(parent);
    auto *vl = stack(box);
    QLabel *status = nullptr;
    auto *usb = addCombo(addCard(box, "Wekken met usb-apparaten", "Een muis of toetsenbord haalt de pc uit de slaapstand", &status),
                         {"Uit", "Aan"}, QFile::exists(kUsbRulePath) ? 0 : 1, "Wekken met usb-apparaten");
    QObject::connect(usb, &QComboBox::currentIndexChanged, box, [box, status](int i) {
        const auto done = [status, i](bool ok, const QString &err) {
            status->setText(ok ? QString(i == 1 ? "Ingeschakeld, geldt na opnieuw opstarten" : "Uitgeschakeld") : firstLine(err, "Aanpassen is niet gelukt"));
        };
        if (i == 0) {
            writeSystemFile(box, kUsbRulePath, usbWakeRule(), "udevadm control --reload && udevadm trigger --subsystem-match=usb --action=change", done);
        } else {
            AsyncProc::run("pkexec", {"sh", "-c", "rm -f -- \"$1\" && udevadm control --reload", "sh", kUsbRulePath}, box,
                           [done](int code, const QString &, const QString &err) { done(code == 0, err); }, 120000);
        }
    });

    auto *cables = new QWidget(box);
    stack(cables)->setContentsMargins(0, 0, 0, 0);
    vl->addWidget(cables);
    AsyncProc::run("nmcli", {"-t", "-f", "NAME,UUID,TYPE", "connection", "show"}, cables, [cables](int, const QString &out, const QString &) {
        for (const QString &line : out.split('\n', Qt::SkipEmptyParts)) {
            const QStringList f = SysBackends::splitNmcliTerse(line);
            if (f.value(2) != QLatin1String("802-3-ethernet"))
                continue;
            const QString uuid = f.value(1);
            AsyncProc::run("nmcli", {"-g", "802-3-ethernet.wake-on-lan", "connection", "show", uuid}, cables, [cables, uuid, name = f.value(0)](int code, const QString &now, const QString &) {
                if (code != 0)
                    return;
                QLabel *note = nullptr;
                auto *cb = addCombo(addCard(cables, "Wekken via het netwerk: " + name, "Een andere computer kan deze pc aanzetten. Zet Wake-on-LAN ook aan in de UEFI.", &note),
                                    {"Uit", "Aan"}, now.contains("magic") ? 1 : 0, "Wekken via het netwerk");
                QObject::connect(cb, &QComboBox::currentIndexChanged, cables, [cables, note, uuid](int i) {
                    AsyncProc::run("nmcli", {"connection", "modify", uuid, "802-3-ethernet.wake-on-lan", i == 1 ? "magic" : "ignore"}, cables,
                                   [note](int result, const QString &, const QString &err) {
                        note->setText(result == 0 ? QString("Opgeslagen, geldt vanaf de volgende verbinding") : firstLine(err, "Opslaan is niet gelukt"));
                    }, 30000);
                });
            }, 5000);
        }
    }, 5000);
    return box;
}

// ---------------------------------------------------------------------------
// Docks, firmware and external graphics cards
// ---------------------------------------------------------------------------
static void addFirmware(QWidget *box)
{
    QLabel *status = nullptr;
    auto *check = addButton(addCard(box, "Firmware", "Updates voor de hardware zelf, zoals het UEFI, een dock of een ssd", &status), "Zoeken");
    auto *list = new QWidget(box);
    stack(list)->setContentsMargins(0, 0, 0, 0);
    box->layout()->addWidget(list);
    if (QStandardPaths::findExecutable("fwupdmgr").isEmpty()) {
        status->setText("Hiervoor is het pakket fwupd nodig");
        check->setEnabled(false);
        return;
    }
    QObject::connect(check, &QPushButton::clicked, box, [=] {
        check->setEnabled(false);
        status->setText("Zoeken naar updates...");
        // refresh fails when it already ran today: the list of then is still good
        AsyncProc::run("sh", {"-c", "fwupdmgr refresh >/dev/null 2>&1; fwupdmgr get-updates --json"}, list, [=](int, const QString &out, const QString &) {
            check->setEnabled(true);
            clearLayout(list->layout());
            const auto updates = HardwarePro::parseFwupdUpdatesJson(out.toUtf8());
            status->setText(updates.isEmpty() ? QString("Er zijn geen updates gevonden") : QString("%1 gevonden").arg(updates.size()));
            for (const auto &u : updates) {
                QLabel *note = nullptr;
                auto *btn = addButton(addCard(list, u.deviceName, u.currentVersion + " wordt " + u.newVersion, &note), "Bijwerken", "actionBtn");
                btn->setEnabled(!u.deviceId.isEmpty());
                QObject::connect(btn, &QPushButton::clicked, list, [=] {
                    if (QMessageBox::warning(list, "Firmware bijwerken",
                                             "Sluit de lader aan, sla je werk op en zet de pc niet uit tijdens het bijwerken.",
                                             QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok)
                        return;
                    btn->setEnabled(false);
                    note->setText("Bezig met bijwerken. Zet de pc niet uit.");
                    QStringList cmd = HardwarePro::buildFwupdUpdateCommand(u.deviceId) + QStringList{"--no-reboot-check"};
                    const QString program = cmd.takeFirst();
                    // Not tied to the page: closing Instellingen must not stop a firmware update
                    const QPointer<QLabel> label(note);
                    AsyncProc::run(program, cmd, nullptr, [label](int code, const QString &, const QString &err) {
                        if (label)
                            label->setText(code == 0 ? QString("Klaar. Start de pc opnieuw op om het bijwerken af te ronden.") : firstLine(err, "Bijwerken is niet gelukt"));
                    });
                });
            }
        }, 120000);
    });
}

static void addThunderbolt(QWidget *box)
{
    QLabel *status = nullptr;
    addCard(box, "Thunderbolt en USB4", "Docks en schijven die je goedkeurt, werken voortaan meteen", &status);
    auto *list = new QWidget(box);
    stack(list)->setContentsMargins(0, 0, 0, 0);
    box->layout()->addWidget(list);
    AsyncProc::run("env", {"LC_ALL=C.UTF-8", "boltctl", "list"}, list, [list, status](int code, const QString &out, const QString &) {
        const auto devices = parseBoltctl(out);
        if (code != 0 || devices.isEmpty()) {
            status->setText(code != 0 ? "Geen Thunderbolt gevonden (pakket bolt)" : "Er is geen Thunderbolt-apparaat aangesloten");
            return;
        }
        for (const BoltDevice &d : devices) {
            const bool ready = d.status == QLatin1String("authorized");
            QLabel *note = nullptr;
            auto *row = addCard(list, d.name, ready ? "Goedgekeurd" : d.status == QLatin1String("connected") ? "Wacht op goedkeuring" : "Niet aangesloten", &note);
            if (ready || d.status == QLatin1String("disconnected"))
                continue;
            auto *btn = addButton(row, "Goedkeuren", "actionBtn");
            QObject::connect(btn, &QPushButton::clicked, list, [=] {
                if (QMessageBox::question(list, "Apparaat goedkeuren", "Keur alleen een apparaat goed dat van jou is. Het krijgt directe toegang tot de pc.") != QMessageBox::Yes)
                    return;
                QStringList cmd = HardwarePro::buildBoltAuthorizeCommand(d.uuid);
                const QString program = cmd.takeFirst();
                AsyncProc::run(program, cmd, list, [note, btn](int result, const QString &, const QString &err) {
                    note->setText(result == 0 ? QString("Goedgekeurd") : firstLine(err, "Goedkeuren is niet gelukt"));
                    btn->setEnabled(result != 0);
                }, 60000);
            });
        }
    }, 10000);
}

static void addExternalGraphics(QWidget *box)
{
    const QDir pci("/sys/bus/pci/devices");
    for (const QString &address : pci.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile kind(pci.filePath(address + "/class")), removable(pci.filePath(address + "/removable"));
        if (!kind.open(QIODevice::ReadOnly) || !kind.readAll().startsWith("0x03") || !removable.open(QIODevice::ReadOnly)
            || removable.readAll().trimmed() != "removable")
            continue;
        QLabel *status = nullptr;
        auto *btn = addButton(addCard(box, "Externe grafische kaart", address, &status), "Loskoppelen");
        QObject::connect(btn, &QPushButton::clicked, box, [=] {
            if (QMessageBox::warning(box, "Grafische kaart loskoppelen", "Sluit eerst games en andere apps die de kaart gebruiken.",
                                     QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok)
                return;
            QStringList cmd = HardwarePro::buildEgpuSafeEjectCommand(address);
            if (cmd.isEmpty())
                return;
            const QString program = cmd.takeFirst();
            AsyncProc::run(program, cmd, box, [status, btn](int code, const QString &, const QString &err) {
                status->setText(code == 0 ? QString("Je kunt de kaart nu loskoppelen") : firstLine(err, "Loskoppelen is niet gelukt"));
                btn->setEnabled(code != 0);
            }, 60000);
        });
    }
}

QWidget *connectedPage()
{
    auto *box = new QWidget;
    auto *vl = stack(box);
    addThunderbolt(box);
    addExternalGraphics(box);
    addFirmware(box);
    vl->addStretch();
    return box;
}

// ---------------------------------------------------------------------------
// Pen
// ---------------------------------------------------------------------------
void applyPenSettings()
{
    if (!DisplayBackend::isX11() || QStandardPaths::findExecutable("xsetwacom").isEmpty() || !settings().contains("stylus/gamma"))
        return; // nothing chosen yet: the pen keeps its own settings
    AsyncProc::run("xsetwacom", {"--list", "devices"}, nullptr, [](int, const QString &out, const QString &) {
        const auto cfg = HardwarePro::loadStylusConfig();
        for (const QString &pen : parsePens(out)) {
            QProcess::startDetached("xsetwacom", QStringList{"set", pen, "PressureCurve"} + penCurve(cfg.pressureGamma));
            QProcess::startDetached("xsetwacom", QStringList{"set", pen, "Button", "2"} + penButton(cfg.button1Action));
            QProcess::startDetached("xsetwacom", QStringList{"set", pen, "Button", "3"} + penButton(cfg.button2Action));
            QScreen *primary = QGuiApplication::primaryScreen();
            const bool all = cfg.mappedMonitor == QLatin1String("Alle") || !primary;
            QProcess::startDetached("xsetwacom", {"set", pen, "MapToOutput", all ? QString("desktop") : primary->name()});
        }
    }, 5000);
}

QWidget *penPage()
{
    auto *box = new QWidget;
    auto *vl = stack(box);
    if (!DisplayBackend::isX11() || QStandardPaths::findExecutable("xsetwacom").isEmpty()) {
        addCard(box, "Pen", DisplayBackend::isX11() ? "Hiervoor is het pakket xserver-xorg-input-wacom nodig" : "Deze instellingen werken alleen in de gewone sessie, niet op Wayland");
        vl->addStretch();
        return box;
    }
    const auto cfg = HardwarePro::loadStylusConfig();
    const auto change = [](const std::function<void(HardwarePro::StylusConfig &)> &edit) {
        auto c = HardwarePro::loadStylusConfig();
        edit(c);
        HardwarePro::saveStylusConfig(c);
        applyPenSettings();
    };
    const QList<double> gammas{0.5, 0.75, 1.0, 1.5, 2.0};
    int current = 2;
    for (int i = 0; i < gammas.size(); ++i) {
        if (std::fabs(gammas.at(i) - cfg.pressureGamma) < 0.01)
            current = i;
    }
    auto *pressure = addCombo(addCard(box, "Pendruk", "Hoe hard je moet drukken voor een dikke lijn"), {"Heel zacht", "Zacht", "Normaal", "Stevig", "Heel stevig"}, current, "Pendruk");
    QObject::connect(pressure, &QComboBox::currentIndexChanged, box, [change, gammas](int i) { change([&](HardwarePro::StylusConfig &c) { c.pressureGamma = gammas.value(i, 1.0); }); });

    const QStringList names{"Rechtermuisknop", "Middelste muisknop", "Ongedaan maken", "Niets"}, ids{"RightClick", "MiddleClick", "Undo", "None"};
    auto *lower = addCombo(addCard(box, "Onderste penknop", "Wat de knop bij de punt doet"), names, qMax(0, int(ids.indexOf(cfg.button1Action))), "Onderste penknop");
    QObject::connect(lower, &QComboBox::currentIndexChanged, box, [change, ids](int i) { change([&](HardwarePro::StylusConfig &c) { c.button1Action = ids.value(i); }); });
    const int upperIndex = int(ids.indexOf(cfg.button2Action));
    auto *upper = addCombo(addCard(box, "Bovenste penknop", "Alleen bij pennen met twee knoppen"), names, upperIndex < 0 ? 3 : upperIndex, "Bovenste penknop");
    QObject::connect(upper, &QComboBox::currentIndexChanged, box, [change, ids](int i) { change([&](HardwarePro::StylusConfig &c) { c.button2Action = ids.value(i); }); });
    auto *area = addCombo(addCard(box, "Tekentablet hoort bij", "Het tablet beslaat één scherm of alle schermen samen"), {"Hoofdscherm", "Alle schermen"},
                          cfg.mappedMonitor == QLatin1String("Alle") ? 1 : 0, "Tekentablet hoort bij");
    QObject::connect(area, &QComboBox::currentIndexChanged, box, [change](int i) { change([&](HardwarePro::StylusConfig &c) { c.mappedMonitor = i == 1 ? "Alle" : "Primary"; }); });
    vl->addStretch();
    return box;
}

} // namespace DeviceSettings

// ---------------------------------------------------------------------------
// DeviceWatcher
// ---------------------------------------------------------------------------
static const QString kSensorName = QStringLiteral("net.hadess.SensorProxy");
static const QString kSensorPath = QStringLiteral("/net/hadess/SensorProxy");

DeviceWatcher::DeviceWatcher(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, &DeviceWatcher::check);
    m_timer->start(10000);
    QTimer::singleShot(4000, this, [this] {
        DeviceSettings::applyPenSettings();
        check();
    });
}

void DeviceWatcher::check()
{
    claim("Accelerometer", !DeviceSettings::rotationLocked());
    claim("Light", QSettings("Arento", "ArentoOS").value("display/adaptiveBrightness", false).toBool());
    if (++m_ticks % 12 == 0) // every two minutes
        lookForDevices();
}

void DeviceWatcher::claim(const QString &sensor, bool on)
{
    if (m_claimed.contains(sensor) == on)
        return;
    QDBusConnection bus = QDBusConnection::systemBus();
    if (!bus.isConnected())
        return;
    if (m_claimed.isEmpty() && on)
        bus.connect(kSensorName, kSensorPath, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(sensorChanged(QDBusMessage)));
    if (on)
        m_claimed.insert(sensor);
    else
        m_claimed.remove(sensor);
    auto *w = new QDBusPendingCallWatcher(
        bus.asyncCall(QDBusMessage::createMethodCall(kSensorName, kSensorPath, kSensorName, (on ? "Claim" : "Release") + sensor), 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, on] {
        // Without a sensor the claim stays noted, so it is not asked again every ten seconds
        if (on && !w->isError())
            readSensors();
        w->deleteLater();
    });
}

void DeviceWatcher::readSensors()
{
    QDBusMessage ask = QDBusMessage::createMethodCall(kSensorName, kSensorPath, "org.freedesktop.DBus.Properties", "GetAll");
    ask << kSensorName;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(ask, 5000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        const QDBusPendingReply<QVariantMap> reply = *w;
        w->deleteLater();
        if (reply.isError())
            return;
        const QVariantMap now = reply.value();
        rotate(now.value("AccelerometerOrientation").toString());
        if (now.contains("LightLevel"))
            adaptBrightness(now.value("LightLevel").toDouble());
    });
}

void DeviceWatcher::sensorChanged(const QDBusMessage &)
{
    readSensors();
}

void DeviceWatcher::rotate(const QString &orientation)
{
    const QString turn = DeviceSettings::xrandrRotation(orientation);
    if (DeviceSettings::rotationLocked() || turn.isEmpty() || turn == m_orientation)
        return;
    // Only the built-in screen turns
    static const QRegularExpression builtIn(QStringLiteral("^(eDP|LVDS|DSI)"));
    QString output;
    for (const QScreen *s : QGuiApplication::screens()) {
        if (builtIn.match(s->name()).hasMatch())
            output = s->name();
    }
    if (output.isEmpty())
        return;
    const bool first = m_orientation.isEmpty();
    m_orientation = turn;
    if (first && turn == QLatin1String("normal"))
        return; // already upright at sign-in
    if (DisplayBackend::isWayland()) {
        const int degrees = HardwarePro::orientationToRotationDegrees(orientation);
        QProcess::startDetached("wlr-randr", {"--output", output, "--transform", degrees == 0 ? QString("normal") : QString::number(degrees)});
        return;
    }
    AsyncProc::run("xrandr", {"--output", output, "--rotate", turn}, this, [output](int code, const QString &, const QString &) {
        if (code != 0)
            return;
        // Touch and pen positions have to turn along with the picture
        QProcess::startDetached("sh", {"-c", "xinput list --name-only | grep -iE 'touchscreen|finger|stylus' | while IFS= read -r d; do xinput map-to-output \"$d\" \"$1\"; done", "sh", output});
    }, 10000);
}

void DeviceWatcher::adaptBrightness(double lux)
{
    if (!QSettings("Arento", "ArentoOS").value("display/adaptiveBrightness", false).toBool())
        return;
    const int percent = DeviceSettings::brightnessForLux(lux);
    if (m_brightness >= 0 && qAbs(percent - m_brightness) < 10)
        return; // small changes would only make the screen flicker
    m_brightness = percent;
    QProcess::startDetached("brightnessctl", {"-q", "set", QString("%1%").arg(percent)});
}

void DeviceWatcher::lookForDevices()
{
    if (m_scanning || !SystemDepth::isSwiftPairEnabled() || QStandardPaths::findExecutable("bluetoothctl").isEmpty())
        return;
    m_scanning = true;
    AsyncProc::run("bluetoothctl", {"--timeout", "6", "scan", "on"}, this, [this](int, const QString &, const QString &) {
        SysBackends::listBluezDevicesAsync(this, [this](const QList<SysBackends::BluetoothDevice> &devices) {
            m_scanning = false;
            QSettings cfg("Arento", "ArentoOS");
            QStringList seen = cfg.value("bluetooth/seenNearby").toStringList();
            for (const auto &d : devices) {
                const bool wanted = d.icon.startsWith("audio-") || d.icon.startsWith("input-");
                if (!wanted || d.paired || d.connected || seen.contains(d.address))
                    continue;
                seen << d.address; // told once
                emit toastRequested("Nieuw apparaat in de buurt", d.name + " kun je koppelen bij Instellingen, Bluetooth en apparaten.");
                break;
            }
            cfg.setValue("bluetooth/seenNearby", seen.mid(qMax(0, int(seen.size()) - 200)));
        });
    }, 15000);
}
