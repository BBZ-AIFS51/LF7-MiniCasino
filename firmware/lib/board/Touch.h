// FT6336G, kapazitiver Touch. Liest einen Finger per I2C (Adresse 0x38).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include "board.h"

class Touch {
 public:
  bool begin(TwoWire& wire) {
    wire_ = &wire;
    pinMode(pins::TOUCH_INT, INPUT_PULLUP);
    pinMode(pins::TOUCH_RST, OUTPUT);
    digitalWrite(pins::TOUCH_RST, LOW);
    delay(10);
    digitalWrite(pins::TOUCH_RST, HIGH);
    delay(300);  // der Controller braucht nach dem Reset etwas Zeit
    uint8_t id = 0;
    ok_ = readRegs(0xA3, &id, 1);  // Chip-ID, beim FT6336G 0x64
    chipId_ = id;
    return ok_;
  }

  // Gleiche Zahl wie Display::setRotation: 0/2 Hochformat, 1/3 Querformat.
  void setRotation(uint8_t r) { rotation_ = r & 3; }

  // true, solange ein Finger liegt. x und y in Bildschirmpunkten der aktuellen Drehung.
  bool read(int16_t& x, int16_t& y) {
    if (!ok_) return false;
    uint8_t buf[5];
    if (!readRegs(0x02, buf, 5)) return false;
    uint8_t count = buf[0] & 0x0F;
    if (count == 0 || count > 2) return false;
    rawX = ((buf[1] & 0x0F) << 8) | buf[2];  // Rohwerte im Hochformat, eigentlich 0..239
    rawY = ((buf[3] & 0x0F) << 8) | buf[4];  // 0..319
    if (rawX > 400 || rawY > 500) return false;  // Unsinn
    // Am Rand meldet der Controller gern knapp mehr als erlaubt: festhalten statt verwerfen,
    // sonst geht ein Tipper in die Ecke einfach verloren.
    if (rawX < minX) minX = rawX;
    if (rawX > maxX) maxX = rawX;
    if (rawY < minY) minY = rawY;
    if (rawY > maxY) maxY = rawY;
    mapPoint(constrain(rawX, 0, 239), constrain(rawY, 0, 319), flipX, flipY, x, y);
    return true;
  }

  // Rohwert -> Bildschirmpunkt, mit waehlbarer Spiegelung (fuer die Kalibrierung).
  void mapPoint(int16_t tx, int16_t ty, bool fx, bool fy, int16_t& x, int16_t& y) const {
    if (fx) tx = 239 - tx;
    if (fy) ty = 319 - ty;
    switch (rotation_) {
      case 0: x = tx, y = ty; break;
      case 1: x = ty, y = 239 - tx; break;
      case 2: x = 239 - tx, y = 319 - ty; break;
      default: x = 319 - ty, y = tx; break;
    }
  }

  bool ok() const { return ok_; }
  uint8_t chipId() const { return chipId_; }
  bool flipX = false, flipY = false;  // falls der Touch spiegelverkehrt zum Bild liegt
  int16_t rawX = -1, rawY = -1;
  int16_t minX = 999, maxX = -1, minY = 999, maxY = -1;  // kleinste und groesste Rohwerte seit dem Start

 private:
  bool readRegs(uint8_t reg, uint8_t* out, size_t len) {
    wire_->beginTransmission(i2c_addr::TOUCH);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom((int)i2c_addr::TOUCH, (int)len) != (int)len) return false;
    for (size_t i = 0; i < len; i++) out[i] = wire_->read();
    return true;
  }

  TwoWire* wire_ = nullptr;
  uint8_t rotation_ = 0;
  bool ok_ = false;
  uint8_t chipId_ = 0;
};
