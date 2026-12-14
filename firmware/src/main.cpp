// MiniCasino v12 auf dem 2.8" ESP32-S3 Touch-Display.
#include <Arduino.h>

#include "app/hal.h"
#include "app/funk.h"
#include "app/nfc.h"
#include "app/sound.h"
#include "app/store.h"
#include "app/web.h"
#include "ui/ui.h"

void setup() {
  Serial.begin(115200);
  hal::begin();
  store::begin();
  nfc::begin();
  sound::begin();
  ui::begin();
  web::begin();
  funk::begin();  // ohne Leser am Board: auf den Funk-Kartenleser hoeren
}

void loop() {
  hal::loop();
  uint8_t uid[nfc::UID_MAX], len = 0;
  if (nfc::poll(uid, len) || funk::poll(uid, len)) ui::cardTapped(uid, len);
  web::loop();
  ui::poll();
}
