// Spielstand und Einstellungen im Flash (NVS). Bis der NFC-Leser kommt, gibt es einen Gast-Spieler.
#pragma once
#include <stdint.h>

namespace store {
constexpr uint32_t START_BALANCE = 1000;
void begin();
const char* playerName();
uint32_t balance();
void setBalance(uint32_t value);

struct Settings {
  bool music = true;       // Hintergrundmusik in Dauerschleife
  uint8_t musicVol = 55;   // 0..100
  uint8_t fxVol = 80;      // 0..100
};
Settings& settings();
void saveSettings();
}  // namespace store
