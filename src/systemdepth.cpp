#include "systemdepth.h"
#include "asyncproc.h"
#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QtMath>
#include <atomic>

namespace SystemDepth {

// ============================================================================
// 1. Visual Multi-Monitor Arrangement + Identify + Rotation + Clone/Extend + Hz
// ============================================================================
QList<MonitorConfig> detectMonitors()
{
    QList<MonitorConfig> list;
    const auto screens = QGuiApplication::screens();
    const QScreen *prim = QGuiApplication::primaryScreen();
    for (int i = 0; i < screens.size(); ++i) {
        QScreen *s = screens[i];
        MonitorConfig mc;
        mc.name = s->name().isEmpty() ? QString("Monitor-%1").arg(i + 1) : s->name();
        const QRect g = s->geometry();
        mc.x = g.x();
        mc.y = g.y();
        mc.width = qMax(640, g.width());
        mc.height = qMax(480, g.height());
        mc.refreshHz = s->refreshRate() > 10.0 ? s->refreshRate() : 60.0;
        mc.primary = (s == prim) || (i == 0 && !prim);
        if (!mc.availableHz.contains(qRound(mc.refreshHz)))
            mc.availableHz.prepend(qRound(mc.refreshHz));
        list << mc;
    }
    if (list.isEmpty()) {
        MonitorConfig fallback;
        fallback.name = "HDMI-1";
        fallback.primary = true;
        list << fallback;
    }
    return list;
}

QStringList buildXrandrArgs(const QList<MonitorConfig> &monitors, bool cloneMode)
{
    QStringList args;
    QString primaryName;
    for (const auto &m : monitors) {
        if (m.primary) { primaryName = m.name; break; }
    }
    if (primaryName.isEmpty() && !monitors.isEmpty())
        primaryName = monitors.first().name;

    for (const auto &m : monitors) {
        args << "--output" << m.name
             << "--mode" << QString("%1x%2").arg(m.width).arg(m.height)
             << "--rate" << QString::number(m.refreshHz, 'f', 2);
        QString rot = "normal";
        if (m.rotation == 90) rot = "right";
        else if (m.rotation == 180) rot = "inverted";
        else if (m.rotation == 270) rot = "left";
        args << "--rotate" << rot;
        if (m.primary)
            args << "--primary";
        if (cloneMode && m.name != primaryName)
            args << "--same-as" << primaryName;
        else
            args << "--pos" << QString("%1x%2").arg(m.x).arg(m.y);
    }
    return args;
}

void applyMonitorConfigs(const QList<MonitorConfig> &monitors, bool cloneMode)
{
    const QStringList xArgs = buildXrandrArgs(monitors, cloneMode);
    if (!QStandardPaths::findExecutable("xrandr").isEmpty() && !xArgs.isEmpty()) {
        QProcess::startDetached("xrandr", xArgs);
    }
    if (!QStandardPaths::findExecutable("wlr-randr").isEmpty()) {
        for (const auto &m : monitors) {
            QStringList wArgs = {"--output", m.name,
                                 "--pos", QString("%1,%2").arg(m.x).arg(m.y),
                                 "--transform", m.rotation == 0 ? "normal" : QString::number(m.rotation)};
            QProcess::startDetached("wlr-randr", wArgs);
        }
    }
}

void showMonitorIdentifyOverlays(const QList<MonitorConfig> &monitors, int durationMs)
{
    for (int i = 0; i < monitors.size(); ++i) {
        const auto &m = monitors[i];
        auto *badge = new QLabel(QString::number(i + 1));
        badge->setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        badge->setAttribute(Qt::WA_DeleteOnClose, true);
        badge->setAlignment(Qt::AlignCenter);
        badge->setFixedSize(160, 140);
        badge->setStyleSheet(
            "QLabel { background: rgba(15, 23, 42, 230); color: #ffffff; "
            "font-size: 64px; font-weight: bold; border-radius: 16px; border: 2px solid #60cdff; }");
        badge->move(m.x + 60, m.y + m.height - 220);
        badge->show();
        QTimer::singleShot(qMax(500, durationMs), badge, &QWidget::close);
    }
}

MonitorArrangementWidget::MonitorArrangementWidget(const QList<MonitorConfig> &monitors, QWidget *parent)
    : QWidget(parent), m_monitors(monitors)
{
    setMinimumHeight(175);
    setCursor(Qt::OpenHandCursor);
}

void MonitorArrangementWidget::setMonitors(const QList<MonitorConfig> &monitors)
{
    m_monitors = monitors;
    if (m_selected >= m_monitors.size()) m_selected = 0;
    update();
}

void MonitorArrangementWidget::selectMonitor(int idx)
{
    if (idx >= 0 && idx < m_monitors.size()) {
        m_selected = idx;
        update();
        emit monitorSelected(idx);
    }
}

QRectF MonitorArrangementWidget::monitorWidgetRect(int idx) const
{
    if (idx < 0 || idx >= m_monitors.size()) return {};
    const double scale = 0.055;
    int minX = 0, minY = 0;
    for (const auto &m : m_monitors) {
        minX = qMin(minX, m.x);
        minY = qMin(minY, m.y);
    }
    double totalW = 0;
    for (const auto &m : m_monitors)
        totalW = qMax(totalW, (m.x - minX + m.width) * scale);
    const double offsetX = qMax(16.0, (width() - totalW) * 0.5);
    const double offsetY = 26.0;
    const auto &m = m_monitors[idx];
    const double w = (m.rotation == 90 || m.rotation == 270) ? m.height * scale : m.width * scale;
    const double h = (m.rotation == 90 || m.rotation == 270) ? m.width * scale : m.height * scale;
    return QRectF(offsetX + (m.x - minX) * scale, offsetY + (m.y - minY) * scale,
                  qMax(54.0, w), qMax(36.0, h));
}

void MonitorArrangementWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor(32, 36, 44));
    p.setPen(QColor(70, 78, 92));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 10, 10);

    for (int i = 0; i < m_monitors.size(); ++i) {
        const QRectF r = monitorWidgetRect(i);
        const bool sel = (i == m_selected);
        p.setBrush(sel ? QColor("#0067c0") : QColor("#3a4252"));
        p.setPen(QPen(sel ? QColor("#60cdff") : QColor("#64748b"), sel ? 2.5 : 1.2));
        p.drawRoundedRect(r, 8, 8);

        p.setPen(Qt::white);
        QFont f = font();
        f.setPointSize(16);
        f.setBold(true);
        p.setFont(f);
        p.drawText(r.adjusted(0, 0, 0, -14), Qt::AlignCenter, QString::number(i + 1));

        f.setPointSize(8);
        f.setBold(false);
        p.setFont(f);
        const QString sub = m_monitors[i].name + (m_monitors[i].primary ? " \u2605" : "");
        p.drawText(r.adjusted(4, 0, -4, -4), Qt::AlignBottom | Qt::AlignHCenter, sub);
    }
}

void MonitorArrangementWidget::mousePressEvent(QMouseEvent *event)
{
    for (int i = m_monitors.size() - 1; i >= 0; --i) {
        if (monitorWidgetRect(i).contains(event->pos())) {
            m_selected = i;
            m_dragging = i;
            m_dragStartPos = event->pos();
            m_dragOrigMonitorPos = QPoint(m_monitors[i].x, m_monitors[i].y);
            setCursor(Qt::ClosedHandCursor);
            update();
            emit monitorSelected(i);
            return;
        }
    }
}

void MonitorArrangementWidget::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging < 0 || m_dragging >= m_monitors.size()) return;
    const QPoint delta = event->pos() - m_dragStartPos;
    const int dx = qRound(delta.x() / 0.055 / 40.0) * 40;
    const int dy = qRound(delta.y() / 0.055 / 40.0) * 40;
    m_monitors[m_dragging].x = m_dragOrigMonitorPos.x() + dx;
    m_monitors[m_dragging].y = m_dragOrigMonitorPos.y() + dy;
    update();
}

void MonitorArrangementWidget::mouseReleaseEvent(QMouseEvent *)
{
    if (m_dragging >= 0) {
        m_dragging = -1;
        setCursor(Qt::OpenHandCursor);
        emit arrangementChanged(m_monitors);
    }
}

// ============================================================================
// 2, 3, 4. PipeWire RNNoise / Voice Clarity, Per-App Audio, Spatial + Balance + Test
// ============================================================================
QString generatePipeWireVoiceClarityConfig(bool rnnoiseEnabled, bool echoCancelEnabled)
{
    QString out = "# Arento OS PipeWire Voice Clarity (RNNoise + Echo Cancellation)\ncontext.modules = [\n";
    if (rnnoiseEnabled) {
        out += "  { name = libpipewire-module-filter-chain\n"
               "    flags = [ ifexists nofail ]\n"
               "    args = {\n"
               "      node.description = \"Arento RNNoise Microfoon\"\n"
               "      media.name = \"Arento RNNoise Microfoon\"\n"
               "      filter.graph = {\n"
               "        nodes = [ { type = ladspa name = rnnoise plugin = librnnoise_ladspa label = noise_suppressor_mono } ]\n"
               "      }\n"
               "      capture.props = { node.passive = true audio.rate = 48000 }\n"
               "      playback.props = { media.class = Audio/Source audio.rate = 48000 }\n"
               "    }\n"
               "  }\n";
    }
    if (echoCancelEnabled) {
        out += "  { name = libpipewire-module-echo-cancel\n"
               "    flags = [ ifexists nofail ]\n"
               "    args = {\n"
               "      library.name = aec/libspa-aec-webrtc\n"
               "      node.description = \"Arento Voice Clarity Echo Cancel\"\n"
               "      aec.args = { webrtc.gain_control = true webrtc.noise_suppression = true }\n"
               "    }\n"
               "  }\n";
    }
    out += "]\n";
    return out;
}

bool applyPipeWireVoiceClarity(bool rnnoiseEnabled, bool echoCancelEnabled)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("audio/rnnoise", rnnoiseEnabled);
    cfg.setValue("audio/echoCancel", echoCancelEnabled);

    const QString confDir = QDir::homePath() + "/.config/pipewire/pipewire.conf.d";
    QDir().mkpath(confDir);
    const QString confPath = confDir + "/arento-voice-clarity.conf";
    if (!rnnoiseEnabled && !echoCancelEnabled) {
        QFile::remove(confPath);
    } else {
        QFile f(confPath);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return false;
        f.write(generatePipeWireVoiceClarityConfig(rnnoiseEnabled, echoCancelEnabled).toUtf8());
    }
    if (!QStandardPaths::findExecutable("systemctl").isEmpty())
        QProcess::startDetached("systemctl", {"--user", "try-restart", "pipewire"});
    return true;
}

bool isRnnoiseEnabled()
{
    return QSettings("Arento", "ArentoOS").value("audio/rnnoise", false).toBool();
}

bool isEchoCancelEnabled()
{
    return QSettings("Arento", "ArentoOS").value("audio/echoCancel", false).toBool();
}

QList<AudioDeviceInfo> listAudioDevices(bool inputs)
{
    QList<AudioDeviceInfo> out;
    if (!QStandardPaths::findExecutable("pactl").isEmpty()) {
        QProcess p;
        p.start("pactl", {"list", "short", inputs ? "sources" : "sinks"});
        if (p.waitForFinished(1200) && p.exitCode() == 0) {
            for (const QString &line : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const QStringList cols = line.split('\t');
                if (cols.size() >= 2) {
                    if (inputs && cols[1].contains(".monitor")) continue;
                    out << AudioDeviceInfo{cols[1], cols[1], inputs};
                }
            }
        }
    }
    if (out.isEmpty()) {
        out << AudioDeviceInfo{inputs ? "default_mic" : "default_speakers",
                               inputs ? "Standaard microfoon" : "Standaard luidsprekers", inputs};
    }
    return out;
}

QList<AudioAppStream> listPerAppAudioStreams()
{
    QList<AudioAppStream> out;
    if (QStandardPaths::findExecutable("pactl").isEmpty())
        return out;
    auto parseKind = [&](bool isInput) {
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
        p.setProcessEnvironment(env);
        p.start("pactl", {"list", isInput ? "source-outputs" : "sink-inputs"});
        if (!p.waitForFinished(1200) || p.exitCode() != 0) return;
        int curId = -1;
        QString curApp, curDev;
        const auto lines = QString::fromUtf8(p.readAllStandardOutput()).split('\n');
        auto flush = [&]() {
            if (curId >= 0 && !curApp.isEmpty())
                out << AudioAppStream{curId, curApp, curDev, isInput};
            curId = -1; curApp.clear(); curDev.clear();
        };
        for (const QString &ln : lines) {
            const QString t = ln.trimmed();
            if (t.startsWith("Sink Input #") || t.startsWith("Source Output #")) {
                flush();
                curId = t.section('#', 1).toInt();
            } else if (t.startsWith("application.name = ")) {
                curApp = t.section('=', 1).trimmed().remove('"');
            } else if (t.startsWith("Sink:") || t.startsWith("Source:")) {
                curDev = t.section(':', 1).trimmed();
            }
        }
        flush();
    };
    parseKind(false);
    parseKind(true);
    return out;
}

bool routeAppAudioStream(int streamId, const QString &targetDevice, bool isInput)
{
    if (streamId < 0 || targetDevice.isEmpty()) return false;
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue(QString("audio/route_%1_%2").arg(isInput ? "in" : "out").arg(streamId), targetDevice);
    if (!QStandardPaths::findExecutable("pactl").isEmpty()) {
        QProcess::startDetached("pactl", {isInput ? "move-source-output" : "move-sink-input",
                                          QString::number(streamId), targetDevice});
    }
    return true;
}

void setSpatialAudioMode(SpatialAudioMode mode)
{
    QSettings("Arento", "ArentoOS").setValue("audio/spatialMode", static_cast<int>(mode));
}

SpatialAudioMode spatialAudioMode()
{
    return static_cast<SpatialAudioMode>(
        qBound(0, QSettings("Arento", "ArentoOS").value("audio/spatialMode", 0).toInt(), 2));
}

void setAudioBalance(int balance)
{
    const int b = qBound(-100, balance, 100);
    QSettings("Arento", "ArentoOS").setValue("audio/balance", b);
    static std::atomic<int> latestBalance{0};
    latestBalance.store(b);
    if (!QStandardPaths::findExecutable("pactl").isEmpty() && QCoreApplication::instance()) {
        // Scale left/right asynchronously relative to current sink volume; never assume 100% on 0% or failure.
        AsyncProc::run("pactl", {"get-sink-volume", "@DEFAULT_SINK@"}, QCoreApplication::instance(),
                       [](int code, const QString &out, const QString &) {
            if (code != 0) return;
            static const QRegularExpression volRe(QStringLiteral("(\\d+)%"));
            int maxCh = -1;
            auto it = volRe.globalMatch(out);
            while (it.hasNext())
                maxCh = qMax(maxCh, it.next().captured(1).toInt());
            if (maxCh < 0) return;
            const int baseVol = qBound(0, maxCh, 150);
            const int curB = latestBalance.load();
            const int leftPct = curB > 0 ? qRound(baseVol * (100 - curB) / 100.0) : baseVol;
            const int rightPct = curB < 0 ? qRound(baseVol * (100 + curB) / 100.0) : baseVol;
            QProcess::startDetached("pactl", {"set-sink-volume", "@DEFAULT_SINK@",
                                              QString("%1%").arg(leftPct), QString("%1%").arg(rightPct)});
        }, 1500);
    }
}

int audioBalance()
{
    return qBound(-100, QSettings("Arento", "ArentoOS").value("audio/balance", 0).toInt(), 100);
}

QStringList buildChannelTestCommand(const QString &channelName)
{
    int ch = 1;
    if (channelName.compare("Right", Qt::CaseInsensitive) == 0) ch = 2;
    else if (channelName.compare("Center", Qt::CaseInsensitive) == 0) ch = 3;
    else if (channelName.compare("LFE", Qt::CaseInsensitive) == 0) ch = 4;
    else if (channelName.compare("RearLeft", Qt::CaseInsensitive) == 0) ch = 5;
    else if (channelName.compare("RearRight", Qt::CaseInsensitive) == 0) ch = 6;
    return {"speaker-test", "-t", "sine", "-f", "440", "-c", ch > 2 ? "6" : "2", "-s", QString::number(ch), "-l", "1"};
}

void testSpeakerChannel(const QString &channelName)
{
    const QStringList cmd = buildChannelTestCommand(channelName);
    if (!QStandardPaths::findExecutable(cmd.first()).isEmpty())
        QProcess::startDetached(cmd.first(), cmd.mid(1));
}

// ============================================================================
// 5, 6. Bluetooth Codecs + LE Audio / Hearing Aid + Swift Pair
// ============================================================================
QStringList supportedBluetoothCodecs()
{
    return {"SBC", "AAC", "aptX", "aptX HD", "LDAC", "LC3"};
}

void setPreferredBluetoothCodec(const QString &codec)
{
    static const QMap<QString, QString> kAllowedCodecs = {
        {"sbc", "sbc"}, {"aac", "aac"}, {"aptx", "aptx"},
        {"aptx_hd", "aptx_hd"}, {"ldac", "ldac"}, {"lc3", "lc3"}
    };
    const QString norm = codec.trimmed().toLower().replace(' ', '_');
    const QString safeCodec = kAllowedCodecs.value(norm, QStringLiteral("aac"));
    QSettings("Arento", "ArentoOS").setValue("bluetooth/codec", codec);

    // Write WirePlumber 0.5+ SPA-JSON config (Debian 13) with SBC fallback
    const QString wpDir = QDir::homePath() + "/.config/wireplumber/wireplumber.conf.d";
    QDir().mkpath(wpDir);
    QFile f(wpDir + "/51-arento-bt-codec.conf");
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        const QString codecsList = (safeCodec == QLatin1String("sbc"))
            ? QStringLiteral("[ \"sbc\" \"sbc_xq\" ]")
            : QStringLiteral("[ \"%1\" \"sbc_xq\" \"sbc\" ]").arg(safeCodec);
        const QString spa = QString(
            "monitor.bluez.properties = {\n"
            "  bluez5.codecs = %1\n"
            "  bluez5.enable-sbc-xq = true\n"
            "  bluez5.enable-msbc = true\n"
            "  bluez5.enable-hw-volume = true\n"
            "}\n").arg(codecsList);
        f.write(spa.toUtf8());
    }
    if (!QStandardPaths::findExecutable("systemctl").isEmpty())
        QProcess::startDetached("systemctl", {"--user", "try-restart", "wireplumber"});
}

QString preferredBluetoothCodec()
{
    return QSettings("Arento", "ArentoOS").value("bluetooth/codec", "AAC").toString();
}

void setBluetoothLeAudioEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("bluetooth/leAudio", enabled);
}

bool isBluetoothLeAudioEnabled()
{
    return QSettings("Arento", "ArentoOS").value("bluetooth/leAudio", true).toBool();
}

void setHearingAidSupportEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("bluetooth/hearingAid", enabled);
}

bool isHearingAidSupportEnabled()
{
    return QSettings("Arento", "ArentoOS").value("bluetooth/hearingAid", false).toBool();
}

void setSwiftPairEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("bluetooth/swiftPair", enabled);
}

bool isSwiftPairEnabled()
{
    return QSettings("Arento", "ArentoOS").value("bluetooth/swiftPair", true).toBool();
}

SwiftPairMonitor::SwiftPairMonitor(QObject *parent) : QObject(parent)
{
    m_enabled = isSwiftPairEnabled();
}

void SwiftPairMonitor::setEnabled(bool enabled)
{
    m_enabled = enabled;
    setSwiftPairEnabled(enabled);
}

void SwiftPairMonitor::simulateNearbyDevice(const QString &name, const QString &mac, int rssi)
{
    if (!m_enabled || mac.isEmpty() || rssi < -75)
        return;
    if (m_seenMacs.contains(mac))
        return;
    m_seenMacs << mac;
    emit nearbyPairableDeviceFound(name, mac, rssi);
}

// ============================================================================
// 7, 8, 9, 10. PAM-PIN (Brute-force + TPM2), Howdy + Dark Room, FIDO2, Dynamic Lock
// ============================================================================
namespace {
QByteArray stretchPinHash(const QByteArray &salt, const QString &user, const QString &pin)
{
    QByteArray cur = salt + ":arento-pin-v2:" + user.toUtf8() + ":" + pin.toUtf8();
    for (int i = 0; i < 100000; ++i)
        cur = QCryptographicHash::hash(cur, QCryptographicHash::Sha256);
    return cur.toHex();
}

bool constantTimeEquals(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}
} // namespace

QString generatePamPinScript(bool tpmBound)
{
    const QString tpmSnippet = tpmBound
        ? "if [ -f \"/var/lib/arento-pin/${USER}.tpm.ctx\" ] && command -v tpm2_unseal >/dev/null 2>&1; then\n"
          "  TPM_PEPPER=$(tpm2_unseal -c \"/var/lib/arento-pin/${USER}.tpm.ctx\" 2>/dev/null) || exit 1\n"
          "else\n"
          "  TPM_PEPPER=\"\"\n"
          "fi\n"
        : "TPM_PEPPER=\"\"\n";
    return QString(
        "#!/bin/bash\n"
        "# Arento OS PAM-PIN authenticator (pam_exec for GDM3, LightDM & sudo)\n"
        "set -euo pipefail\n"
        "USER=\"${PAM_USER:-}\"\n"
        "# Reject path traversal or invalid usernames before accessing /var/lib/arento-pin\n"
        "[[ \"$USER\" =~ ^[a-z_][a-z0-9_-]{0,31}$ ]] || exit 1\n"
        "# pam_exec expose_authtok sends a NUL-terminated token without a trailing newline\n"
        "IFS= read -r -d '' PIN || [ -n \"${PIN:-}\" ] || exit 1\n"
        "FAIL_FILE=\"/var/lib/arento-pin/${USER}.fails\"\n"
        "HASH_FILE=\"/var/lib/arento-pin/${USER}.sha256\"\n"
        "[ -f \"$HASH_FILE\" ] || exit 1\n"
        "FAILS=$(cat \"$FAIL_FILE\" 2>/dev/null || echo 0)\n"
        "if [ \"$FAILS\" -ge 5 ]; then sleep $(( FAILS * 5 )); fi\n"
        "%1"
        "EXPECTED=$(cat \"$HASH_FILE\")\n"
        "MATCH=0\n"
        "if [[ \"$EXPECTED\" == v2:*:* ]]; then\n"
        "  SALT=$(printf '%s' \"$EXPECTED\" | cut -d: -f2)\n"
        "  WANT=$(printf '%s' \"$EXPECTED\" | cut -d: -f3)\n"
        "  if ARENTO_SALT=\"$SALT\" ARENTO_USER=\"$USER\" ARENTO_PIN=\"$PIN\" ARENTO_WANT=\"$WANT\" python3 -c '\n"
        "import hashlib, hmac, os, sys\n"
        "cur = (os.environ[\"ARENTO_SALT\"] + \":arento-pin-v2:\" + os.environ[\"ARENTO_USER\"] + \":\" + os.environ[\"ARENTO_PIN\"]).encode()\n"
        "for _ in range(100000):\n"
        "    cur = hashlib.sha256(cur).digest()\n"
        "sys.exit(0 if hmac.compare_digest(cur.hex(), os.environ[\"ARENTO_WANT\"]) else 1)\n"
        "'; then MATCH=1; fi\n"
        "else\n"
        "  ACTUAL=$(printf '%s' \"arento-pin:${USER}:${PIN}\" | sha256sum | awk '{print $1}')\n"
        "  if [ \"$ACTUAL\" = \"$EXPECTED\" ]; then MATCH=1; fi\n"
        "fi\n"
        "if [ \"$MATCH\" -eq 1 ]; then echo 0 > \"$FAIL_FILE\" 2>/dev/null || true; exit 0; fi\n"
        "echo $((FAILS + 1)) > \"$FAIL_FILE\" 2>/dev/null || true\n"
        "sleep 2\n"
        "exit 1\n")
        .arg(tpmSnippet);
}

QString generatePamExecConfigLine()
{
    return "auth sufficient pam_exec.so expose_authtok quiet /usr/local/bin/arento-pam-pin";
}

bool hasTpm2Device()
{
    return QFileInfo::exists("/dev/tpmrm0") || QFileInfo::exists("/dev/tpm0");
}

bool setUserPin(const QString &user, const QString &pin, bool tpmBound)
{
    static const QRegularExpression userRe(QStringLiteral("^[a-z_][a-z0-9_-]{0,31}$"));
    if (!userRe.match(user).hasMatch() || pin.size() < 4) return false;
    QByteArray salt(16, '\0');
    for (int i = 0; i < salt.size(); ++i)
        salt[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xFF);
    const QByteArray saltHex = salt.toHex();
    const QByteArray hash = stretchPinHash(saltHex, user, pin);
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("security/pinHash/" + user, QString::fromLatin1("v2:" + saltHex + ":" + hash));
    cfg.setValue("security/pinTpmBound/" + user, tpmBound);
    cfg.setValue("security/pinFails/" + user, 0);
    cfg.setValue("security/pinLockUntil/" + user, 0);
    return true;
}

bool verifyUserPin(const QString &user, const QString &pin, int *lockoutSecondsOut)
{
    QSettings cfg("Arento", "ArentoOS");
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    const qint64 lockUntil = cfg.value("security/pinLockUntil/" + user, 0).toLongLong();
    if (lockUntil > now) {
        if (lockoutSecondsOut) *lockoutSecondsOut = static_cast<int>(lockUntil - now);
        return false;
    }
    const QString expected = cfg.value("security/pinHash/" + user).toString();
    if (expected.isEmpty()) return false;
    bool matched = false;
    if (expected.startsWith("v2:")) {
        const QStringList parts = expected.split(':');
        if (parts.size() == 3) {
            const QByteArray actual = stretchPinHash(parts[1].toLatin1(), user, pin);
            matched = constantTimeEquals(actual, parts[2].toLatin1());
        }
    } else {
        const QByteArray actual = QCryptographicHash::hash(
            QString("arento-pin:%1:%2").arg(user, pin).toUtf8(), QCryptographicHash::Sha256).toHex();
        matched = constantTimeEquals(actual, expected.toLatin1());
    }
    if (matched) {
        cfg.setValue("security/pinFails/" + user, 0);
        cfg.setValue("security/pinLockUntil/" + user, 0);
        if (lockoutSecondsOut) *lockoutSecondsOut = 0;
        return true;
    }
    const int fails = cfg.value("security/pinFails/" + user, 0).toInt() + 1;
    cfg.setValue("security/pinFails/" + user, fails);
    int delaySec = 0;
    if (fails >= 3) {
        delaySec = qMin(300, (1 << qMin(6, fails - 3)) * 15); // 15s, 30s, 60s, 120s, 240s, 300s
        cfg.setValue("security/pinLockUntil/" + user, now + delaySec);
    }
    if (lockoutSecondsOut) *lockoutSecondsOut = delaySec;
    return false;
}

void resetPinLockout(const QString &user)
{
    QSettings cfg("Arento", "ArentoOS");
    cfg.setValue("security/pinFails/" + user, 0);
    cfg.setValue("security/pinLockUntil/" + user, 0);
}

void setHowdyEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("security/howdyEnabled", enabled);
}

bool isHowdyEnabled()
{
    return QSettings("Arento", "ArentoOS").value("security/howdyEnabled", false).toBool();
}

void setDarkRoomBrightnessEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("security/darkRoomBrightness", enabled);
}

bool isDarkRoomBrightnessEnabled()
{
    return QSettings("Arento", "ArentoOS").value("security/darkRoomBrightness", true).toBool();
}

int computeDarkRoomBoostPercent(int currentAmbientLux)
{
    if (currentAmbientLux <= 5) return 90;
    if (currentAmbientLux <= 20) return 75;
    return 0; // bright enough, no boost needed
}

void triggerDarkRoomBrightnessBoost()
{
    if (!isDarkRoomBrightnessEnabled()) return;
    if (!QStandardPaths::findExecutable("brightnessctl").isEmpty())
        QProcess::startDetached("brightnessctl", {"set", "85%"});
}

QString fido2KeysFilePath()
{
    return QDir::homePath() + "/.config/Yubico/u2f_keys";
}

bool isFido2KeyEnrolled()
{
    const QFileInfo fi(fido2KeysFilePath());
    return fi.exists() && fi.size() > 16;
}

Fido2EnrollDialog::Fido2EnrollDialog(bool dark, QWidget *parent) : QDialog(parent)
{
    setWindowTitle("FIDO2 / WebAuthn / YubiKey registreren (pam_u2f)");
    setFixedSize(470, 290);
    setStyleSheet(dark ? "QDialog { background: #1e1e22; color: #f3f3f3; }" : "QDialog { background: #ffffff; color: #1a1a1a; }");
    auto *vl = new QVBoxLayout(this);
    vl->setContentsMargins(18, 16, 18, 16);
    vl->setSpacing(10);

    vl->addWidget(new QLabel("<b>Beveiligingssleutel registreren (pam_u2f)</b>", this));
    auto *info = new QLabel(
        "Steek je FIDO2 / WebAuthn-sleutel (bijv. YubiKey) in de USB-poort en klik op 'Sleutel registreren'. "
        "Raak de sleutel aan zodra het lampje knippert.\n\n"
        "Sleutelbestand: " + fido2KeysFilePath(), this);
    info->setWordWrap(true);
    vl->addWidget(info);

    auto *status = new QLabel(isFido2KeyEnrolled() ? "\u2713 Er is al een FIDO2-sleutel geregistreerd."
                                                   : "Nog geen FIDO2-sleutel geregistreerd.", this);
    status->setStyleSheet("color: #0067c0; font-weight: bold;");
    vl->addWidget(status);

    auto *enrollBtn = new QPushButton("Sleutel registreren (pamu2fcfg)", this);
    enrollBtn->setStyleSheet("background: #0067c0; color: white; border: none; border-radius: 6px; padding: 8px 14px; font-weight: bold;");
    connect(enrollBtn, &QPushButton::clicked, this, [this, enrollBtn, status] {
        if (QStandardPaths::findExecutable("pamu2fcfg").isEmpty()) {
            status->setText("Installeer eerst 'pamu2fcfg' (sudo apt install pamu2fcfg libpam-u2f).");
            return;
        }
        const QString keysPath = fido2KeysFilePath();
        const QString keysDir = QFileInfo(keysPath).absolutePath();
        QDir().mkpath(keysDir);
        QFile::setPermissions(keysDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

        const QString user = qEnvironmentVariable("USER");
        QByteArray existing;
        if (QFileInfo::exists(keysPath)) {
            QFile rf(keysPath);
            if (!rf.open(QIODevice::ReadOnly)) {
                status->setText("Kan bestaand u2f_keys-bestand niet lezen (controleer bestandsrechten).");
                return;
            }
            existing = rf.readAll();
        }
        const QByteArray userPrefix = (user + ":").toUtf8();
        const bool hasUserLine = !user.isEmpty() && (existing.startsWith(userPrefix) || existing.contains("\n" + userPrefix));
        const QStringList args = hasUserLine ? QStringList{"-n"} : QStringList{};

        enrollBtn->setEnabled(false);
        status->setText("Raak je FIDO2-sleutel aan om te registreren...");
        QPointer<QPushButton> btnGuard(enrollBtn);
        QPointer<QLabel> statusGuard(status);
        AsyncProc::run("pamu2fcfg", args, this,
                       [keysPath, userPrefix, hasUserLine, btnGuard, statusGuard](int code, const QString &out, const QString &) {
            if (btnGuard) btnGuard->setEnabled(true);
            if (!statusGuard) return;
            const QByteArray keyData = out.trimmed().toUtf8();
            if (code != 0 || keyData.isEmpty()) {
                statusGuard->setText("Registratie mislukt of geannuleerd (controleer of de sleutel is aangesloten).");
                return;
            }
            QByteArray cur;
            if (QFileInfo::exists(keysPath)) {
                QFile rf(keysPath);
                if (!rf.open(QIODevice::ReadOnly)) {
                    statusGuard->setText("Kan bestaand u2f_keys-bestand niet lezen; registratie afgebroken om sleutels te behouden.");
                    return;
                }
                cur = rf.readAll();
            }
            QByteArray updated;
            if (hasUserLine) {
                QList<QByteArray> lines = cur.split('\n');
                bool patched = false;
                for (QByteArray &ln : lines) {
                    if (!patched && ln.startsWith(userPrefix)) {
                        ln += keyData;
                        patched = true;
                    }
                }
                if (patched) {
                    updated = lines.join('\n');
                    if (!updated.endsWith('\n')) updated.append('\n');
                } else {
                    // User line was removed while pamu2fcfg was waiting: recreate it with userPrefix + suffix
                    updated = cur;
                    if (!updated.isEmpty() && !updated.endsWith('\n')) updated.append('\n');
                    const QByteArray suffix = keyData.startsWith(':') ? keyData.mid(1) : keyData;
                    updated.append(userPrefix).append(suffix).append('\n');
                }
            } else {
                updated = cur;
                if (!updated.isEmpty() && !updated.endsWith('\n')) updated.append('\n');
                updated.append(keyData).append('\n');
            }
            QSaveFile sf(keysPath);
            if (sf.open(QIODevice::WriteOnly)) {
                sf.write(updated);
                if (sf.commit()) {
                    QFile::setPermissions(keysPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                    statusGuard->setText("\u2713 FIDO2-sleutel succesvol opgeslagen in u2f_keys!");
                    return;
                }
            }
            statusGuard->setText("Kon u2f_keys niet veilig opslaan.");
        }, 20000);
    });
    vl->addWidget(enrollBtn, 0, Qt::AlignLeft);
    vl->addStretch();

    auto *bb = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    vl->addWidget(bb);
}

DynamicLockMonitor::DynamicLockMonitor(QObject *parent) : QObject(parent)
{
    m_enabled = QSettings("Arento", "ArentoOS").value("security/dynamicLock", false).toBool();
    m_phoneMac = QSettings("Arento", "ArentoOS").value("security/dynamicLockMac", "").toString();
    m_graceTimer.setSingleShot(true);
    connect(&m_graceTimer, &QTimer::timeout, this, &DynamicLockMonitor::autoLockTriggered);
}

void DynamicLockMonitor::setEnabled(bool enabled)
{
    m_enabled = enabled;
    QSettings("Arento", "ArentoOS").setValue("security/dynamicLock", enabled);
    if (!enabled) m_graceTimer.stop();
}

void DynamicLockMonitor::setPairedPhoneMac(const QString &mac)
{
    m_phoneMac = mac;
    QSettings("Arento", "ArentoOS").setValue("security/dynamicLockMac", mac);
}

void DynamicLockMonitor::reportDevicePresence(bool inRange)
{
    emit presenceChanged(inRange);
    if (!m_enabled) {
        m_graceTimer.stop();
        return;
    }
    if (inRange) {
        m_graceTimer.stop();
    } else if (!m_graceTimer.isActive()) {
        m_graceTimer.start(m_graceSeconds * 1000);
    }
}

// ============================================================================
// 11. Family Accounts & Ephemeral Guest Account
// ============================================================================
QString generateGuestSessionScript()
{
    return "#!/bin/bash\n"
           "# Arento OS Ephemeral Guest Session (wipes everything on logout)\n"
           "set -euo pipefail\n"
           "GUEST_HOME=$(mktemp -d /tmp/arento-guest-XXXXXX)\n"
           "trap 'rm -rf \"$GUEST_HOME\"' EXIT\n"
           "export HOME=\"$GUEST_HOME\" XDG_CONFIG_HOME=\"$GUEST_HOME/.config\" XDG_DATA_HOME=\"$GUEST_HOME/.local/share\"\n"
           "mkdir -p \"$XDG_CONFIG_HOME\" \"$XDG_DATA_HOME\"\n"
           "# No 'exec': it would replace this shell and discard the EXIT trap, so the\n"
           "# guest home would never be wiped.\n"
           "/usr/local/bin/arento || true\n";
}

bool isGuestAccountEnabled()
{
    return QSettings("Arento", "ArentoOS").value("accounts/guestEnabled", false).toBool();
}

void setGuestAccountEnabled(bool enabled)
{
    QSettings("Arento", "ArentoOS").setValue("accounts/guestEnabled", enabled);
}

void saveChildAccountConfig(const ChildAccountConfig &cfg)
{
    if (cfg.username.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QStringList kids = s.value("accounts/children").toStringList();
    if (!kids.contains(cfg.username)) {
        kids << cfg.username;
        s.setValue("accounts/children", kids);
    }
    s.setValue("accounts/child/" + cfg.username + "/limitMin", cfg.dailyLimitMinutes);
    s.setValue("accounts/child/" + cfg.username + "/startHour", cfg.allowedStartHour);
    s.setValue("accounts/child/" + cfg.username + "/endHour", cfg.allowedEndHour);
}

ChildAccountConfig loadChildAccountConfig(const QString &username)
{
    QSettings s("Arento", "ArentoOS");
    ChildAccountConfig c;
    c.username = username;
    c.dailyLimitMinutes = s.value("accounts/child/" + username + "/limitMin", 120).toInt();
    c.allowedStartHour = s.value("accounts/child/" + username + "/startHour", 8).toInt();
    c.allowedEndHour = s.value("accounts/child/" + username + "/endHour", 20).toInt();
    return c;
}

QStringList listChildAccounts()
{
    return QSettings("Arento", "ArentoOS").value("accounts/children").toStringList();
}

bool isChildWithinAllowedHours(const ChildAccountConfig &cfg, int currentHour)
{
    return currentHour >= cfg.allowedStartHour && currentHour < cfg.allowedEndHour;
}

// ============================================================================
// 12, 13, 14. World Timezone Map, Custom NTP, Regional Formats, IBus/Fcitx5, Live Language Switch
// ============================================================================
WorldTimezoneMapWidget::WorldTimezoneMapWidget(const QString &currentTz, QWidget *parent)
    : QWidget(parent), m_selectedTz(currentTz)
{
    setMinimumHeight(165);
    setCursor(Qt::PointingHandCursor);
    m_pins = {
        {"America/Los_Angeles", "Los Angeles (UTC-8)", 0.16, 0.42},
        {"America/New_York",    "New York (UTC-5)",    0.29, 0.40},
        {"America/Sao_Paulo",   "S\u00E3o Paulo (UTC-3)", 0.36, 0.72},
        {"Europe/London",       "Londen (UTC+0)",      0.49, 0.32},
        {"Europe/Brussels",     "Brussel / Amsterdam (UTC+1)", 0.52, 0.34},
        {"Asia/Dubai",          "Dubai (UTC+4)",       0.65, 0.47},
        {"Asia/Shanghai",       "Shanghai (UTC+8)",    0.81, 0.43},
        {"Asia/Tokyo",          "Tokio (UTC+9)",       0.88, 0.41},
        {"Australia/Sydney",    "Sydney (UTC+10)",     0.91, 0.76}
    };
}

void WorldTimezoneMapWidget::setSelectedTimezone(const QString &tz)
{
    m_selectedTz = tz;
    update();
}

void WorldTimezoneMapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), QColor("#0f172a"));

    // Draw 24 vertical UTC bands
    const double bandW = width() / 24.0;
    for (int i = 0; i < 24; ++i) {
        if (i % 2 == 0)
            p.fillRect(QRectF(i * bandW, 0, bandW, height()), QColor(255, 255, 255, 10));
        p.setPen(QColor(255, 255, 255, 18));
        p.drawLine(QPointF(i * bandW, 0), QPointF(i * bandW, height()));
    }

    // Stylized continent silhouettes
    p.setBrush(QColor("#1e3a5f"));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(width() * 0.11, height() * 0.22, width() * 0.22, height() * 0.30), 16, 16); // N-America
    p.drawRoundedRect(QRectF(width() * 0.28, height() * 0.56, width() * 0.11, height() * 0.32), 14, 14); // S-America
    p.drawRoundedRect(QRectF(width() * 0.46, height() * 0.20, width() * 0.14, height() * 0.24), 12, 12); // Europe
    p.drawRoundedRect(QRectF(width() * 0.48, height() * 0.46, width() * 0.13, height() * 0.35), 14, 14); // Africa
    p.drawRoundedRect(QRectF(width() * 0.61, height() * 0.22, width() * 0.29, height() * 0.34), 16, 16); // Asia
    p.drawRoundedRect(QRectF(width() * 0.82, height() * 0.64, width() * 0.12, height() * 0.22), 12, 12); // Oceania

    // Clickable timezone pins
    for (const auto &pin : m_pins) {
        const QPointF pt(pin.lonFrac * width(), pin.latFrac * height());
        const bool sel = (pin.id == m_selectedTz);
        if (sel) {
            p.setBrush(QColor(96, 205, 255, 70));
            p.setPen(Qt::NoPen);
            p.drawEllipse(pt, 12, 12);
        }
        p.setBrush(sel ? QColor("#60cdff") : QColor("#e2e8f0"));
        p.setPen(QPen(QColor("#0f172a"), 1.5));
        p.drawEllipse(pt, sel ? 6 : 4.5, sel ? 6 : 4.5);
        if (sel) {
            p.setPen(Qt::white);
            QFont f = font();
            f.setPointSize(9);
            f.setBold(true);
            p.setFont(f);
            p.drawText(QRectF(8, height() - 24, width() - 16, 20), Qt::AlignLeft | Qt::AlignVCenter,
                       "Geselecteerde tijdzone: " + pin.label);
        }
    }
}

void WorldTimezoneMapWidget::mousePressEvent(QMouseEvent *event)
{
    double bestDist = 1e9;
    QString bestTz;
    for (const auto &pin : m_pins) {
        const QPointF pt(pin.lonFrac * width(), pin.latFrac * height());
        const double d = QLineF(pt, event->pos()).length();
        if (d < bestDist) {
            bestDist = d;
            bestTz = pin.id;
        }
    }
    if (!bestTz.isEmpty()) {
        m_selectedTz = bestTz;
        update();
        emit timezoneSelected(bestTz);
    }
}

QString generateTimesyncdConfig(const QStringList &ntpServers)
{
    const QString joined = ntpServers.isEmpty() ? "pool.ntp.org" : ntpServers.join(' ');
    return QString("[Time]\nNTP=%1\nFallbackNTP=0.debian.pool.ntp.org 1.debian.pool.ntp.org\n").arg(joined);
}

void setCustomNtpServers(const QStringList &ntpServers)
{
    QSettings("Arento", "ArentoOS").setValue("region/ntpServers", ntpServers);
}

QStringList customNtpServers()
{
    return QSettings("Arento", "ArentoOS").value("region/ntpServers", QStringList{"be.pool.ntp.org", "pool.ntp.org"}).toStringList();
}

void saveRegionalFormat(const RegionalFormat &fmt)
{
    QSettings s("Arento", "ArentoOS");
    s.setValue("region/firstDayOfWeek", fmt.firstDayOfWeek);
    s.setValue("region/shortDate", fmt.shortDateFormat);
    s.setValue("region/longDate", fmt.longDateFormat);
    s.setValue("region/decimal", fmt.decimalSeparator);
    s.setValue("region/currency", fmt.currencySymbol);
}

RegionalFormat loadRegionalFormat()
{
    QSettings s("Arento", "ArentoOS");
    RegionalFormat f;
    f.firstDayOfWeek = s.value("region/firstDayOfWeek", 1).toInt();
    f.shortDateFormat = s.value("region/shortDate", "dd-MM-yyyy").toString();
    f.longDateFormat = s.value("region/longDate", "dddd d MMMM yyyy").toString();
    f.decimalSeparator = s.value("region/decimal", ",").toString();
    f.currencySymbol = s.value("region/currency", "\u20AC").toString();
    return f;
}

QString formatSampleCurrency(double amount, const RegionalFormat &fmt)
{
    QString num = QString::number(amount, 'f', 2);
    if (fmt.decimalSeparator != ".")
        num.replace('.', fmt.decimalSeparator);
    return fmt.currencySymbol + " " + num;
}

QList<InputMethodSpec> availableInputMethods()
{
    return {
        {"zh-pinyin", "Chinees (Pinyin)", "libpinyin", "pinyin"},
        {"ja-mozc",   "Japans (Mozc / Kana)", "mozc-jp", "mozc"},
        {"ko-hangul", "Koreaans (Hangul)", "hangul", "hangul"},
        {"ar",        "Arabisch (RTL)", "xkb:ara::ara", "keyboard-ara"},
        {"he",        "Hebreeuws (RTL)", "xkb:il::heb", "keyboard-il"},
        {"compose",   "Samengestelde accenten (Compose-toets)", "xkb:us:intl:eng", "keyboard-us-intl"}
    };
}

void setInputMethodFramework(const QString &fw)
{
    const QString norm = (fw == "fcitx5") ? "fcitx5" : "ibus";
    QSettings("Arento", "ArentoOS").setValue("input/framework", norm);
}

QString inputMethodFramework()
{
    return QSettings("Arento", "ArentoOS").value("input/framework", "ibus").toString();
}

void setEnabledInputMethods(const QStringList &ids)
{
    QSettings("Arento", "ArentoOS").setValue("input/methods", ids);
    const QString fw = inputMethodFramework();
    if (fw == "ibus" && !QStandardPaths::findExecutable("ibus").isEmpty() && !ids.isEmpty()) {
        for (const auto &spec : availableInputMethods()) {
            if (spec.id == ids.first()) {
                QProcess::startDetached("ibus", {"engine", spec.ibusEngine});
                break;
            }
        }
    } else if (fw == "fcitx5" && !QStandardPaths::findExecutable("fcitx5-remote").isEmpty()) {
        QProcess::startDetached("fcitx5-remote", {"-r"});
    }
}

QStringList enabledInputMethods()
{
    return QSettings("Arento", "ArentoOS").value("input/methods", QStringList{"compose"}).toStringList();
}

LanguageManager &LanguageManager::instance()
{
    static LanguageManager inst;
    return inst;
}

LanguageManager::LanguageManager(QObject *parent)
    : QObject(parent)
    , m_lang(QSettings("Arento", "ArentoOS").value("region/language", "nl_NL").toString())
{
}

void LanguageManager::setLanguage(const QString &langCode)
{
    if (langCode.isEmpty()) return;
    m_lang = langCode;
    QSettings("Arento", "ArentoOS").setValue("region/language", langCode);
    emit languageChanged(langCode);

    // Broadcast QEvent::LanguageChange to all open widgets for live language switching without restart
    QEvent ev(QEvent::LanguageChange);
    for (QWidget *w : QApplication::allWidgets()) {
        if (w) QCoreApplication::sendEvent(w, &ev);
    }
}

QString LanguageManager::translate(const QString &key) const
{
    static const QMap<QString, QMap<QString, QString>> dict = {
        {"settings.title", {
            {"nl_NL", "Instellingen"}, {"en_US", "Settings"}, {"fr_FR", "Param\u00E8tres"},
            {"de_DE", "Einstellungen"}, {"es_ES", "Configuraci\u00F3n"}
        }},
        {"settings.search", {
            {"nl_NL", "Een instelling zoeken"}, {"en_US", "Find a setting"}, {"fr_FR", "Rechercher un param\u00E8tre"},
            {"de_DE", "Einstellung suchen"}, {"es_ES", "Buscar una configuraci\u00F3n"}
        }},
        {"nav.home", {{"nl_NL", "Start"}, {"en_US", "Home"}, {"fr_FR", "Accueil"}, {"de_DE", "Start"}, {"es_ES", "Inicio"}}},
        {"nav.system", {{"nl_NL", "Systeem"}, {"en_US", "System"}, {"fr_FR", "Syst\u00E8me"}, {"de_DE", "System"}, {"es_ES", "Sistema"}}},
        {"nav.bluetooth", {{"nl_NL", "Bluetooth en apparaten"}, {"en_US", "Bluetooth & devices"}, {"fr_FR", "Bluetooth et appareils"}, {"de_DE", "Bluetooth und Ger\u00E4te"}, {"es_ES", "Bluetooth y dispositivos"}}},
        {"nav.network", {{"nl_NL", "Netwerk en internet"}, {"en_US", "Network & internet"}, {"fr_FR", "R\u00E9seau et Internet"}, {"de_DE", "Netzwerk und Internet"}, {"es_ES", "Red e Internet"}}},
        {"nav.personalization", {{"nl_NL", "Persoonlijke instellingen"}, {"en_US", "Personalization"}, {"fr_FR", "Personnalisation"}, {"de_DE", "Personalisierung"}, {"es_ES", "Personalizaci\u00F3n"}}},
        {"nav.apps", {{"nl_NL", "Apps"}, {"en_US", "Apps"}, {"fr_FR", "Applications"}, {"de_DE", "Apps"}, {"es_ES", "Aplicaciones"}}},
        {"nav.accounts", {{"nl_NL", "Accounts"}, {"en_US", "Accounts"}, {"fr_FR", "Comptes"}, {"de_DE", "Konten"}, {"es_ES", "Cuentas"}}},
        {"nav.time", {{"nl_NL", "Tijd en taal"}, {"en_US", "Time & language"}, {"fr_FR", "Heure et langue"}, {"de_DE", "Zeit und Sprache"}, {"es_ES", "Hora e idioma"}}},
        {"nav.gaming", {{"nl_NL", "Gaming"}, {"en_US", "Gaming"}, {"fr_FR", "Jeux"}, {"de_DE", "Spiele"}, {"es_ES", "Juegos"}}},
        {"nav.accessibility", {{"nl_NL", "Toegankelijkheid"}, {"en_US", "Accessibility"}, {"fr_FR", "Accessibilit\u00E9"}, {"de_DE", "Barrierefreiheit"}, {"es_ES", "Accesibilidad"}}},
        {"nav.update", {{"nl_NL", "Arento Update"}, {"en_US", "Arento Update"}, {"fr_FR", "Mise \u00E0 jour Arento"}, {"de_DE", "Arento Update"}, {"es_ES", "Actualizaci\u00F3n de Arento"}}},
        {"nav.privacy", {{"nl_NL", "Privacy en beveiliging"}, {"en_US", "Privacy & security"}, {"fr_FR", "Confidentialit\u00E9 et s\u00E9curit\u00E9"}, {"de_DE", "Datenschutz und Sicherheit"}, {"es_ES", "Privacidad y seguridad"}}}
    };
    if (dict.contains(key)) {
        const auto &m = dict[key];
        if (m.contains(m_lang)) return m[m_lang];
        if (m.contains("nl_NL")) return m["nl_NL"];
    }
    return key;
}

// ============================================================================
// 15. Granular Per-App Permissions (24H2/25H2: xdg-desktop-portal + flatpak override)
// ============================================================================
QString permissionKey(AppPermission p)
{
    switch (p) {
    case AppPermission::Camera:        return "camera";
    case AppPermission::Microphone:    return "microphone";
    case AppPermission::Location:      return "location";
    case AppPermission::Notifications: return "notifications";
    case AppPermission::Background:    return "background";
    case AppPermission::Filesystem:    return "filesystem";
    case AppPermission::Network:       return "network";
    }
    return "network";
}

QString permissionLabel(AppPermission p)
{
    switch (p) {
    case AppPermission::Camera:        return "Camera";
    case AppPermission::Microphone:    return "Microfoon";
    case AppPermission::Location:      return "Locatie";
    case AppPermission::Notifications: return "Meldingen";
    case AppPermission::Background:    return "Achtergrondactiviteit";
    case AppPermission::Filesystem:    return "Bestandssysteem";
    case AppPermission::Network:       return "Netwerk";
    }
    return "Netwerk";
}

QStringList buildFlatpakOverrideArgs(const QString &appId, AppPermission perm, bool granted)
{
    switch (perm) {
    // Camera and Microphone are portal-gated via xdg-desktop-portal PermissionStore.
    // Never pass --device=all / --nodevice=all (breaks GPU / weakens sandbox) or
    // --nosocket=pulseaudio (kills audio output as well as microphone input).
    case AppPermission::Camera:
        return {"permission-set", "devices", "camera", appId, granted ? "yes" : "no"};
    case AppPermission::Microphone:
        return {"permission-set", "devices", "microphone", appId, granted ? "yes" : "no"};
    case AppPermission::Location:
        return {"permission-set", "location", "location", appId, granted ? "yes" : "no"};
    case AppPermission::Notifications:
        return {"permission-set", "notifications", "notification", appId, granted ? "yes" : "no"};
    case AppPermission::Background:
        return {"permission-set", "background", "background", appId, granted ? "yes" : "no"};
    case AppPermission::Filesystem:
        return {"override", "--user", granted ? "--filesystem=home" : "--nofilesystem=home", appId};
    case AppPermission::Network:
        return {"override", "--user", granted ? "--share=network" : "--unshare=network", appId};
    }
    return {"override", "--user", granted ? "--share=network" : "--unshare=network", appId};
}

QList<AppPermissionEntry> listInstalledPermissionApps()
{
    QList<AppPermissionEntry> out;
    auto addApp = [&](const QString &id, const QString &name) {
        AppPermissionEntry e;
        e.appId = id;
        e.displayName = name;
        for (int i = 0; i <= static_cast<int>(AppPermission::Network); ++i) {
            const auto perm = static_cast<AppPermission>(i);
            e.grants.insert(perm, isAppPermissionGranted(id, perm));
        }
        out << e;
    };
    if (!QStandardPaths::findExecutable("flatpak").isEmpty()) {
        QProcess p;
        p.start("flatpak", {"list", "--app", "--columns=application,name"});
        if (p.waitForFinished(1500) && p.exitCode() == 0) {
            for (const QString &ln : QString::fromUtf8(p.readAllStandardOutput()).split('\n', Qt::SkipEmptyParts)) {
                const QStringList cols = ln.split('\t');
                if (cols.size() >= 2)
                    addApp(cols[0].trimmed(), cols[1].trimmed());
            }
        }
    }
    return out;
}

namespace {
// Parse semicolon-delimited GKeyFile list values under [Context] without treating ';' as a comment.
QStringList readFlatpakContextList(const QString &appId, const QString &keyName)
{
    QFile f(QDir::homePath() + "/.local/share/flatpak/overrides/" + appId);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    bool inContext = false;
    const QString prefix = keyName + QLatin1Char('=');
    while (!f.atEnd()) {
        const QString ln = QString::fromUtf8(f.readLine()).trimmed();
        if (ln.isEmpty() || ln.startsWith('#')) continue;
        if (ln.startsWith('[') && ln.endsWith(']')) {
            inContext = (ln == QLatin1String("[Context]"));
            continue;
        }
        if (inContext && ln.startsWith(prefix)) {
            const QString raw = ln.mid(prefix.size());
            QStringList tokens;
            QString cur;
            bool escaped = false;
            for (const QChar ch : raw) {
                if (escaped) {
                    cur.append(ch);
                    escaped = false;
                } else if (ch == '\\') {
                    escaped = true;
                } else if (ch == ';') {
                    if (!cur.trimmed().isEmpty())
                        tokens.append(cur.trimmed());
                    cur.clear();
                } else {
                    cur.append(ch);
                }
            }
            if (!cur.trimmed().isEmpty())
                tokens.append(cur.trimmed());
            return tokens;
        }
    }
    return {};
}
} // namespace

void setAppPermission(const QString &appId, AppPermission perm, bool granted)
{
    if (appId.isEmpty()) return;
    QSettings s("Arento", "ArentoOS");
    QVariantMap all = s.value("privacy/appPermissionsMap").toMap();
    all.insert(appId + "|" + permissionKey(perm), granted);
    s.setValue("privacy/appPermissionsMap", all);

    if (!QStandardPaths::findExecutable("flatpak").isEmpty()) {
        QProcess::startDetached("flatpak", buildFlatpakOverrideArgs(appId, perm, granted));
        // Migrate legacy overrides written by older Arento versions without clobbering unrelated user overrides
        if (perm == AppPermission::Camera && !granted) {
            const QStringList devs = readFlatpakContextList(appId, QStringLiteral("devices"));
            if (devs.contains(QStringLiteral("all"))) {
                QProcess::startDetached("flatpak", {"override", "--user", "--nodevice=all", "--device=dri", appId});
            }
        } else if (perm == AppPermission::Microphone && granted) {
            const QStringList socks = readFlatpakContextList(appId, QStringLiteral("sockets"));
            if (socks.contains(QStringLiteral("!pulseaudio"))) {
                QProcess::startDetached("flatpak", {"override", "--user", "--socket=pulseaudio", appId});
            }
        }
    }
}

bool isAppPermissionGranted(const QString &appId, AppPermission perm)
{
    // Check real Flatpak user override file first for override-backed permissions
    if (perm == AppPermission::Filesystem) {
        const QStringList fsTokens = readFlatpakContextList(appId, QStringLiteral("filesystems"));
        int homeState = -1; // -1 = unspecified, 0 = denied, 1 = granted
        for (const QString &tok : fsTokens) {
            const bool negated = tok.startsWith('!');
            const QString base = (negated ? tok.mid(1) : tok).section(':', 0, 0);
            if (base == QLatin1String("home"))
                homeState = negated ? 0 : 1;
        }
        if (homeState >= 0) return homeState == 1;
    } else if (perm == AppPermission::Network) {
        const QStringList shTokens = readFlatpakContextList(appId, QStringLiteral("shared"));
        int netState = -1;
        for (const QString &tok : shTokens) {
            if (tok == QLatin1String("!network")) netState = 0;
            else if (tok == QLatin1String("network")) netState = 1;
        }
        if (netState >= 0) return netState == 1;
    }
    QSettings s("Arento", "ArentoOS");
    const QVariantMap all = s.value("privacy/appPermissionsMap").toMap();
    const QString k = appId + "|" + permissionKey(perm);
    if (all.contains(k)) return all.value(k).toBool();
    return perm == AppPermission::Network || perm == AppPermission::Notifications;
}

} // namespace SystemDepth
