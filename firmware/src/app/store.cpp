#include "store.h"

#include <Preferences.h>

namespace {
Preferences prefs;
uint32_t bal = 0;
store::Settings cfg;
}  // namespace

namespace store {

void begin() {
  prefs.begin("casino", false);
  bal = prefs.getULong("bal", START_BALANCE);
  cfg.music = prefs.getBool("music", cfg.music);
  cfg.musicVol = prefs.getUChar("mvol", cfg.musicVol);
  cfg.fxVol = prefs.getUChar("fxvol", cfg.fxVol);
}

const char* playerName() { return "Gast"; }

uint32_t balance() { return bal; }

void setBalance(uint32_t value) {
  bal = value;
  prefs.putULong("bal", value);
}

Settings& settings() { return cfg; }

void saveSettings() {
  prefs.putBool("music", cfg.music);
  prefs.putUChar("mvol", cfg.musicVol);
  prefs.putUChar("fxvol", cfg.fxVol);
}

}  // namespace store
