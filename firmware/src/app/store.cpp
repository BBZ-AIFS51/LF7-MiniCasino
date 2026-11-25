#include "store.h"

#include <Preferences.h>

namespace {
Preferences prefs;
uint32_t bal = 0;
}  // namespace

namespace store {

void begin() {
  prefs.begin("casino", false);
  bal = prefs.getULong("bal", START_BALANCE);
}

const char* playerName() { return "Gast"; }

uint32_t balance() { return bal; }

void setBalance(uint32_t value) {
  bal = value;
  prefs.putULong("bal", value);
}

}  // namespace store
