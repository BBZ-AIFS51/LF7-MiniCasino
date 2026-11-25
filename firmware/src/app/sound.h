// Kurze Klaenge und Musik von der SD-Karte ueber den ES8311.
// Laeuft in einer eigenen Aufgabe, die Oberflaeche wartet nie darauf.
#pragma once
#include <stdint.h>

namespace sound {
enum Fx : uint8_t { Click, Tick, Whoosh, Start, Win, Lose, Chip, Error, BigWin };
void begin();  // nach hal::begin(), braucht den I2C-Bus; bindet auch die SD-Karte ein
void play(Fx fx);
void setVolume(uint8_t percent);

// Musik: WAV-Datei (PCM, 16 Bit, mono oder stereo, 16 bis 48 kHz) auf der SD-Karte.
// Ein Klang waehrend der Musik blendet die Musik kurz aus und spielt dann den Klang.
constexpr const char* START_MUSIC = "/start.wav";
bool sdReady();
bool fileExists(const char* path);
bool playMusic(const char* path);
void stopMusic();  // sanft ausblenden
bool musicPlaying();
}  // namespace sound
