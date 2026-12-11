#pragma once
#include <QByteArray>
#include <QList>
#include <QString>

// Arento OS system sounds: short, soft chimes in the spirit of Windows 11,
// synthesised procedurally (additive sine/bell partials, PCM WAV). No sound
// files are shipped or copied; every sound is generated in code.
namespace SoundEffects {

enum class Event {
    Startup,      // soft rising chord when the session starts
    Notify,       // two-note "ding" for toasts
    Error,        // gentle low descending pair
    Screenshot,   // quick bright tick
    UsbPlug,      // device connected: rising pair
    UsbUnplug,    // device disconnected: falling pair
    Unlock        // light airy arpeggio after signing in / unlocking
};

QList<Event> allEvents();

// Complete 16-bit mono PCM WAV file (RIFF header + data) for an event.
QByteArray synthesizeWav(Event ev);

QString ensureWavFile(Event ev);
void play(Event ev);
bool isEnabled();
void setEnabled(bool on);

} // namespace SoundEffects
