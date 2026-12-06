#include "soundeffects.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QtMath>
#include <cstring>

namespace SoundEffects {

static void writePcmWav(const QString &path, const QList<QPair<double, double>> &notes, int sampleRate = 22050)
{
    // Concatenate soft sine-wave notes with gentle exponential decay
    QByteArray pcm;
    for (const auto &n : notes) {
        const double freq = n.first;
        const double dur  = n.second;
        const int frames = qMax(1, int(sampleRate * dur));
        for (int i = 0; i < frames; ++i) {
            const double t = double(i) / sampleRate;
            const double env = qExp(-4.5 * (t / dur)) * qMin(1.0, t / 0.012);
            const double val = (qSin(2.0 * M_PI * freq * t) + 0.35 * qSin(4.0 * M_PI * freq * t)) * 0.30 * env;
            const qint16 s = static_cast<qint16>(qBound(-32000, int(val * 32767.0), 32000));
            pcm.append(reinterpret_cast<const char *>(&s), sizeof(s));
        }
    }

    const quint32 dataSize = static_cast<quint32>(pcm.size());
    const quint32 riffSize = 36 + dataSize;
    const quint16 audioFmt = 1, channels = 1, bitsPerSample = 16;
    const quint32 byteRate = sampleRate * channels * bitsPerSample / 8;
    const quint16 blockAlign = channels * bitsPerSample / 8;
    const quint32 sr = static_cast<quint32>(sampleRate);

    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write("RIFF", 4);
    f.write(reinterpret_cast<const char *>(&riffSize), 4);
    f.write("WAVEfmt ", 8);
    const quint32 fmtSize = 16;
    f.write(reinterpret_cast<const char *>(&fmtSize), 4);
    f.write(reinterpret_cast<const char *>(&audioFmt), 2);
    f.write(reinterpret_cast<const char *>(&channels), 2);
    f.write(reinterpret_cast<const char *>(&sr), 4);
    f.write(reinterpret_cast<const char *>(&byteRate), 4);
    f.write(reinterpret_cast<const char *>(&blockAlign), 2);
    f.write(reinterpret_cast<const char *>(&bitsPerSample), 2);
    f.write("data", 4);
    f.write(reinterpret_cast<const char *>(&dataSize), 4);
    f.write(pcm);
}

QString ensureWavFile(Event ev)
{
    const QString dir = QDir::homePath() + "/.cache/arento/sounds";
    QDir().mkpath(dir);
    QString name;
    QList<QPair<double, double>> notes;
    switch (ev) {
    case Event::Startup:
        name = "startup.wav";
        notes = {{523.25, 0.16}, {659.25, 0.16}, {783.99, 0.20}, {1046.50, 0.35}};
        break;
    case Event::Notify:
        name = "notify.wav";
        notes = {{659.25, 0.10}, {880.00, 0.20}};
        break;
    case Event::Error:
        name = "error.wav";
        notes = {{311.13, 0.14}, {233.08, 0.22}};
        break;
    case Event::Screenshot:
        name = "screenshot.wav";
        notes = {{1174.66, 0.06}, {1567.98, 0.09}};
        break;
    case Event::UsbPlug:
        name = "usb.wav";
        notes = {{440.00, 0.09}, {587.33, 0.14}};
        break;
    }
    const QString path = QDir(dir).filePath(name);
    if (!QFile::exists(path))
        writePcmWav(path, notes);
    return path;
}

bool isEnabled()
{
    return QSettings("Arento", "ArentoOS").value("ui/sounds", true).toBool();
}

void setEnabled(bool on)
{
    QSettings("Arento", "ArentoOS").setValue("ui/sounds", on);
}

void play(Event ev)
{
    if (!isEnabled()) return;
    const QString wav = ensureWavFile(ev);
    if (!QStandardPaths::findExecutable("paplay").isEmpty())
        QProcess::startDetached("paplay", {wav});
    else if (!QStandardPaths::findExecutable("aplay").isEmpty())
        QProcess::startDetached("aplay", {"-q", wav});
}

} // namespace SoundEffects
