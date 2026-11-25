// MiniCasino v12 auf dem 2.8" ESP32-S3 Touch-Display.
#include <Arduino.h>

#include "app/hal.h"
#include "app/sound.h"
#include "app/store.h"
#include "ui/ui.h"

void setup() {
  Serial.begin(115200);
  hal::begin();
  store::begin();
  sound::begin();
  ui::begin();
}

void loop() { hal::loop(); }
