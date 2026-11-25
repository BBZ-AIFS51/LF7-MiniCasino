// Klaenge und Hintergrundmusik ueber den ES8311, in einer eigenen Aufgabe.
// Die Musik (MP3 oder WAV von der SD-Karte) laeuft in Dauerschleife; Klaenge werden darueber gemischt.
#pragma once
#include <stdint.h>

namespace sound {
enum Fx : uint8_t { Click, Tick, Whoosh, Start, Win, Lose, Chip, Error, BigWin };

void begin();  // nach hal::begin() und store::begin(); bindet auch die SD-Karte ein
void play(Fx fx);

// Musikdatei auf der Karte: /start.mp3 oder /start.wav (Format wird am Inhalt erkannt)
const char* musicFile();
bool sdReady();
void setMusic(bool on);           // an/aus, startet oder stoppt sofort
void setMusicVolume(uint8_t pct);  // 0..100
void setFxVolume(uint8_t pct);     // 0..100
bool musicPlaying();
}  // namespace sound
