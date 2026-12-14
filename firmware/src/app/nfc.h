// NFC-Leser PN532 V3 an der I2C-Buchse (Adresse 0x24, DIP-Schalter auf I2C: 1 an, 2 aus).
// Ohne Leser laeuft alles wie vorher: dann spielt nur der Gast.
#pragma once
#include <stdint.h>

namespace nfc {
constexpr uint8_t UID_MAX = 10;

void begin();  // Leser suchen und einstellen (nach hal::begin, der I2C-Bus laeuft dann schon)
bool ready();  // Leser gefunden
// In loop() aufrufen. Liefert true, sobald eine Karte neu aufgelegt wird (liegen lassen zaehlt nur einmal).
bool poll(uint8_t* uid, uint8_t& len);
// Nicht mehr am eigenen Bus nach einem Leser suchen (der Funk-Kartenleser uebernimmt)
void stopSearching();
}  // namespace nfc
