#pragma once
#include <QString>

// 100% original synthesized open-source Fluent system sound effects (pure PCM WAV, zero external assets)
namespace SoundEffects {

enum class Event {
    Startup,
    Notify,
    Error,
    Screenshot,
    UsbPlug
};

QString ensureWavFile(Event ev);
void play(Event ev);
bool isEnabled();
void setEnabled(bool on);

} // namespace SoundEffects
