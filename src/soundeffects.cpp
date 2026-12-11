#include "soundeffects.h"
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QVector>
#include <QtMath>
#include <cmath>

namespace SoundEffects {

namespace {

constexpr int kSampleRate = 44100;

// One struck tone: start time, pitch, decay time (seconds to ~-40 dB), gain.
struct Tone {
    double start;
    double freq;
    double decay;
    double gain;
};

struct Recipe {
    QString fileName;
    QList<Tone> tones;
    double length;      // total length in seconds (tail included)
    double brightness;  // weight of the upper partials (0 = pure sine)
    double room;        // amount of the soft echo tail
};

// Hand-written note recipes. Pitches are plain equal-tempered frequencies;
// the melodies are Arento's own.
Recipe recipeFor(Event ev)
{
    switch (ev) {
    case Event::Startup:
        return {"startup-v2.wav",
                {{0.00, 207.65, 2.20, 0.30},   // G#3 pad
                 {0.00, 415.30, 1.60, 0.42},   // G#4
                 {0.11, 523.25, 1.50, 0.38},   // C5
                 {0.22, 622.25, 1.40, 0.36},   // D#5
                 {0.36, 830.61, 1.70, 0.34}},  // G#5
                2.4, 0.18, 0.28};
    case Event::Notify:
        return {"notify-v2.wav",
                {{0.00, 880.00, 0.55, 0.50},   // A5
                 {0.09, 1318.51, 0.75, 0.42}}, // E6
                0.95, 0.22, 0.22};
    case Event::Error:
        return {"error-v2.wav",
                {{0.00, 392.00, 0.45, 0.50},   // G4
                 {0.13, 311.13, 0.70, 0.50}},  // D#4
                0.95, 0.10, 0.18};
    case Event::Screenshot:
        return {"screenshot-v2.wav",
                {{0.00, 1567.98, 0.12, 0.40},  // G6
                 {0.035, 2093.00, 0.18, 0.32}},// C7
                0.30, 0.30, 0.10};
    case Event::UsbPlug:
        return {"usb-connect-v2.wav",
                {{0.00, 587.33, 0.40, 0.46},   // D5
                 {0.10, 880.00, 0.60, 0.42}},  // A5
                0.80, 0.20, 0.20};
    case Event::UsbUnplug:
        return {"usb-disconnect-v2.wav",
                {{0.00, 880.00, 0.40, 0.42},   // A5
                 {0.10, 587.33, 0.60, 0.46}},  // D5
                0.80, 0.20, 0.20};
    case Event::Unlock:
        return {"unlock-v2.wav",
                {{0.00, 659.26, 0.60, 0.36},   // E5
                 {0.07, 830.61, 0.65, 0.34},   // G#5
                 {0.14, 987.77, 0.80, 0.34}},  // B5
                1.10, 0.15, 0.25};
    }
    return {"notify-v2.wav", {{0.0, 880.0, 0.5, 0.5}}, 0.8, 0.2, 0.2};
}

QVector<float> renderPcm(const Recipe &r)
{
    const int frames = qMax(1, int(r.length * kSampleRate));
    QVector<float> mix(frames, 0.0f);

    for (const Tone &t : r.tones) {
        const int first = int(t.start * kSampleRate);
        // exp(-k * dur) = 0.01  ->  k = ln(100) / dur
        const double k = std::log(100.0) / qMax(0.02, t.decay);
        for (int i = first; i < frames; ++i) {
            const double s = double(i - first) / kSampleRate;
            const double attack = qMin(1.0, s / 0.006);          // 6 ms soft attack, no click
            const double env = attack * std::exp(-k * s);
            if (env < 1e-4 && s > 0.01)
                break;
            const double w = 2.0 * M_PI * t.freq * s;
            // Bell-ish partials: fundamental, octave, and a slightly stretched
            // twelfth that dies away faster; keeps the tone round and soft.
            const double v = std::sin(w)
                           + r.brightness * std::sin(2.0 * w) * std::exp(-2.0 * k * s)
                           + 0.5 * r.brightness * std::sin(3.01 * w) * std::exp(-3.0 * k * s);
            mix[i] += float(t.gain * env * v);
        }
    }

    // Small "room": two feedback-free echo taps blended under the dry signal.
    if (r.room > 0.0) {
        const int d1 = int(0.043 * kSampleRate);
        const int d2 = int(0.071 * kSampleRate);
        QVector<float> wet(frames, 0.0f);
        for (int i = 0; i < frames; ++i) {
            float acc = 0.0f;
            if (i >= d1) acc += 0.55f * mix[i - d1];
            if (i >= d2) acc += 0.35f * mix[i - d2];
            wet[i] = acc;
        }
        for (int i = 0; i < frames; ++i)
            mix[i] += float(r.room) * wet[i];
    }

    // Normalise to a quiet peak (about -8 dBFS) and fade the last 30 ms.
    float peak = 0.0f;
    for (float v : mix)
        peak = qMax(peak, std::fabs(v));
    const float scale = peak > 0.0f ? 0.40f / peak : 0.0f;
    const int fade = qMin(frames, int(0.030 * kSampleRate));
    for (int i = 0; i < frames; ++i) {
        float g = scale;
        const int fromEnd = frames - 1 - i;
        if (fromEnd < fade)
            g *= float(fromEnd) / float(qMax(1, fade));
        mix[i] *= g;
    }
    return mix;
}

void appendLe32(QByteArray &b, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b.append(char((v >> (8 * i)) & 0xff));
}

void appendLe16(QByteArray &b, quint16 v)
{
    b.append(char(v & 0xff));
    b.append(char((v >> 8) & 0xff));
}

} // namespace

QList<Event> allEvents()
{
    return {Event::Startup, Event::Notify, Event::Error, Event::Screenshot,
            Event::UsbPlug, Event::UsbUnplug, Event::Unlock};
}

QByteArray synthesizeWav(Event ev)
{
    const QVector<float> pcm = renderPcm(recipeFor(ev));
    const quint16 channels = 1;
    const quint16 bitsPerSample = 16;
    const quint16 blockAlign = quint16(channels * bitsPerSample / 8);
    const quint32 byteRate = quint32(kSampleRate) * blockAlign;
    const quint32 dataSize = quint32(pcm.size()) * blockAlign;

    QByteArray wav;
    wav.reserve(int(44 + dataSize));
    wav.append("RIFF", 4);
    appendLe32(wav, 36 + dataSize);
    wav.append("WAVEfmt ", 8);
    appendLe32(wav, 16);
    appendLe16(wav, 1); // PCM
    appendLe16(wav, channels);
    appendLe32(wav, quint32(kSampleRate));
    appendLe32(wav, byteRate);
    appendLe16(wav, blockAlign);
    appendLe16(wav, bitsPerSample);
    wav.append("data", 4);
    appendLe32(wav, dataSize);
    for (float v : pcm) {
        const int s = qBound(-32767, int(std::lround(double(v) * 32767.0)), 32767);
        appendLe16(wav, quint16(qint16(s)));
    }
    return wav;
}

QString ensureWavFile(Event ev)
{
    const QString dir = QDir::homePath() + "/.cache/arento/sounds";
    QDir().mkpath(dir);
    const QString path = QDir(dir).filePath(recipeFor(ev).fileName);
    if (!QFile::exists(path)) {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(synthesizeWav(ev));
    }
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
