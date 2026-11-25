// Kurze Klaenge ueber den ES8311. Laufen in einer eigenen Aufgabe, die Oberflaeche wartet nie darauf.
#pragma once
#include <stdint.h>

namespace sound {
enum Fx : uint8_t { Click, Tick, Whoosh, Start, Win, Lose, Chip, Error, BigWin };
void begin();  // nach hal::begin(), braucht den I2C-Bus
void play(Fx fx);
void setVolume(uint8_t percent);
}  // namespace sound
