// Kurze Klaenge und Musik von der SD-Karte ueber den ES8311.
// Laeuft in einer eigenen Aufgabe, die Oberflaeche wartet nie darauf.
#pragma once
#include <stdint.h>

namespace sound {
enum Fx : uint8_t { Click, Tick, Whoosh, Start, Win, Lose, Chip, Error, BigWin };
void begin();  // nach hal::begin(), braucht den I2C-Bus; bindet auch die SD-Karte ein
void play(Fx fx);
void setVolume(uint8_t percent);

// Musik von der SD-Karte: MP3 oder WAV (PCM 16 Bit), mono oder stereo, 16 bis 48 kHz.
// Das Format wird am Inhalt erkannt. Ein Klang waehrend der Musik blendet sie aus und spielt dann.
const char* startMusic();  // "/start.mp3" oder "/start.wav", falls vorhanden, sonst nullptr
bool sdReady();
bool fileExists(const char* path);
bool playMusic(const char* path);
void stopMusic();  // sanft ausblenden
bool musicPlaying();
}  // namespace sound
