// Verbindet LVGL mit Display und Touch. Dazu Helligkeit und ein Screenshot ueber USB.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace hal {
void begin();             // Display, I2C, Touch, LVGL
void loop();              // LVGL arbeiten lassen, Befehle von USB lesen
void setBacklight(uint8_t level);
void flipRotation();  // Bild und Touch um 180 Grad drehen, wird gespeichert
uint32_t lastTouch();  // millis() der letzten Beruehrung (fuer den Bildschirmschoner)
void touched();        // zaehlt als Beruehrung, z. B. wenn eine Karte aufgelegt wird
}  // namespace hal
