// Ton ueber den ES8311 (I2C 0x18 + I2S) und den Verstaerker an der Lautsprecherbuchse.
// Die Register-Reihenfolge folgt dem es8311-Treiber von Espressif (esp_codec_dev, Apache 2.0):
// Slave-Modus, MCLK = 256 x Abtastrate vom ESP32, 16 Bit, I2S.
#pragma once
#include <Arduino.h>
#include <ESP_I2S.h>
#include <Wire.h>
#include "board.h"

class Audio {
 public:
  static constexpr uint32_t RATE = 24000;  // Standard fuer Klaenge: 24 kHz, MCLK 6,144 MHz

  bool begin(TwoWire& wire) {
    wire_ = &wire;
    pinMode(pins::AMP_EN, OUTPUT);
    digitalWrite(pins::AMP_EN, HIGH);  // Verstaerker erst mal aus, sonst knackt es

    i2s_.setPins(pins::I2S_BCLK, pins::I2S_LRCK, pins::I2S_DOUT, pins::I2S_DIN, pins::I2S_MCLK);
    if (!i2s_.begin(I2S_MODE_STD, rate_, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;

    uint8_t id1 = 0, id2 = 0;
    readReg(0xFD, id1);
    readReg(0xFE, id2);
    chipId_ = (id1 << 8) | id2;  // ES8311: 0x8311
    if (!initCodec()) return false;
    setVolume(70);
    digitalWrite(pins::AMP_EN, LOW);
    ok_ = true;
    return true;
  }

  // 0..100 %. 0 dB liegt bei 0xBF, jeder Schritt ist 0,5 dB.
  void setVolume(uint8_t percent) {
    if (percent > 100) percent = 100;
    uint8_t reg = percent == 0 ? 0 : 0x7F + (uint16_t)percent * (0xBF - 0x7F) / 100;
    writeReg(0x32, reg);
  }

  // Ein Ton mit weichem Ein- und Ausklang. Blockiert fuer ms Millisekunden.
  void tone(float hz, uint16_t ms, float level = 0.35f) {
    if (!ok_) return;
    const uint32_t total = rate_ * ms / 1000;
    const uint32_t attack = rate_ / 200;  // 5 ms
    int16_t buf[2 * 256];
    uint32_t n = 0;
    while (n < total) {
      uint32_t chunk = min<uint32_t>(256, total - n);
      for (uint32_t i = 0; i < chunk; i++, n++) {
        float env = n < attack ? (float)n / attack : 1.0f - (float)(n - attack) / (total - attack + 1);
        env *= env;
        float s = sinf(phase_) * 0.8f + sinf(phase_ * 2.0f) * 0.2f;  // etwas Oberton klingt runder
        phase_ += 2.0f * PI * hz / rate_;
        if (phase_ > 2.0f * PI) phase_ -= 2.0f * PI;
        int16_t v = (int16_t)(s * env * level * 32767.0f);
        buf[2 * i] = v;
        buf[2 * i + 1] = v;
      }
      i2s_.write((uint8_t*)buf, chunk * 4);
    }
  }

  // Gleitender Ton von hz0 nach hz1, fuer Wisch- und Verlierer-Geraeusche.
  void sweep(float hz0, float hz1, uint16_t ms, float level = 0.3f) {
    if (!ok_) return;
    const uint32_t total = rate_ * ms / 1000;
    int16_t buf[2 * 256];
    uint32_t n = 0;
    while (n < total) {
      uint32_t chunk = min<uint32_t>(256, total - n);
      for (uint32_t i = 0; i < chunk; i++, n++) {
        float t = (float)n / total;
        float env = t < 0.1f ? t / 0.1f : 1.0f - (t - 0.1f) / 0.9f;
        phase_ += 2.0f * PI * (hz0 + (hz1 - hz0) * t) / rate_;
        if (phase_ > 2.0f * PI) phase_ -= 2.0f * PI;
        int16_t v = (int16_t)(sinf(phase_) * env * env * level * 32767.0f);
        buf[2 * i] = v;
        buf[2 * i + 1] = v;
      }
      i2s_.write((uint8_t*)buf, chunk * 4);
    }
  }

  void silence(uint16_t ms) {
    int16_t buf[2 * 256] = {0};
    uint32_t total = rate_ * ms / 1000;
    while (total) {
      uint32_t chunk = min<uint32_t>(256, total);
      i2s_.write((uint8_t*)buf, chunk * 4);
      total -= chunk;
    }
  }

  // Abtastrate wechseln (fuer Musikdateien). Der ES8311 bekommt immer MCLK = 256 x Rate,
  // dann sind seine Teiler fuer 22,05 bis 48 kHz gleich; nur unter 22 kHz braucht er mehr Ueberabtastung.
  bool setRate(uint32_t rate) {
    if (rate == rate_) return true;
    i2s_.end();
    rate_ = rate;
    bool ok = i2s_.begin(I2S_MODE_STD, rate_, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    writeReg(0x04, rate_ < 22050 ? 0x20 : 0x10);
    return ok;
  }
  uint32_t rate() const { return rate_; }

  // Fertige Stereo-Samples (links, rechts, links, ...) ausgeben
  void write(const int16_t* stereo, size_t frames) { i2s_.write((const uint8_t*)stereo, frames * 4); }

  bool ok() const { return ok_; }
  uint16_t chipId() const { return chipId_; }

 private:
  bool writeReg(uint8_t reg, uint8_t val) {
    wire_->beginTransmission(i2c_addr::CODEC);
    wire_->write(reg);
    wire_->write(val);
    return wire_->endTransmission() == 0;
  }

  bool readReg(uint8_t reg, uint8_t& val) {
    wire_->beginTransmission(i2c_addr::CODEC);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom((int)i2c_addr::CODEC, 1) != 1) return false;
    val = wire_->read();
    return true;
  }

  bool initCodec() {
    bool ok = true;
    // open(): Grundzustand
    ok &= writeReg(0x0D, 0xFA);
    ok &= writeReg(0x44, 0x08);  // I2C-Stoerfestigkeit, zweimal laut Espressif
    ok &= writeReg(0x44, 0x08);
    ok &= writeReg(0x01, 0x30);
    ok &= writeReg(0x02, 0x00);
    ok &= writeReg(0x03, 0x10);
    ok &= writeReg(0x16, 0x24);
    ok &= writeReg(0x04, 0x10);
    ok &= writeReg(0x05, 0x00);
    ok &= writeReg(0x0B, 0x00);
    ok &= writeReg(0x0C, 0x00);
    ok &= writeReg(0x10, 0x1F);
    ok &= writeReg(0x11, 0x7F);
    ok &= writeReg(0x00, 0x80);  // Slave-Modus
    ok &= writeReg(0x01, 0x3F);  // alle Takte an, MCLK vom Pin
    ok &= writeReg(0x06, 0x00);
    ok &= writeReg(0x13, 0x10);
    ok &= writeReg(0x1B, 0x0A);
    ok &= writeReg(0x1C, 0x6A);
    ok &= writeReg(0x44, 0x08);

    // set_fs(): 16 Bit, I2S, 24 kHz bei MCLK 6,144 MHz (Teiler-Tabelle von Espressif)
    ok &= writeReg(0x09, 0x0C);
    ok &= writeReg(0x0A, 0x0C);
    ok &= writeReg(0x02, 0x00);  // pre_div 1, pre_multi 1
    ok &= writeReg(0x05, 0x00);  // adc_div 1, dac_div 1
    ok &= writeReg(0x03, 0x10);  // single speed, adc_osr 0x10
    ok &= writeReg(0x04, 0x10);  // dac_osr 0x10
    ok &= writeReg(0x07, 0x00);  // lrck 0x00FF -> 256
    ok &= writeReg(0x08, 0xFF);
    ok &= writeReg(0x06, 0x03);  // bclk = mclk / 4

    // start(): Wiedergabe
    ok &= writeReg(0x00, 0x80);
    ok &= writeReg(0x01, 0x3F);
    ok &= writeReg(0x09, 0x0C);  // Bit 6 aus = Eingang aktiv
    ok &= writeReg(0x0A, 0x0C);
    ok &= writeReg(0x17, 0xBF);
    ok &= writeReg(0x0E, 0x02);
    ok &= writeReg(0x12, 0x00);  // DAC an
    ok &= writeReg(0x14, 0x1A);
    ok &= writeReg(0x0D, 0x01);
    ok &= writeReg(0x15, 0x40);
    ok &= writeReg(0x37, 0x08);
    ok &= writeReg(0x45, 0x00);
    ok &= writeReg(0x31, 0x00);  // nicht stumm
    return ok;
  }

  TwoWire* wire_ = nullptr;
  I2SClass i2s_;
  uint32_t rate_ = RATE;
  float phase_ = 0;
  bool ok_ = false;
  uint16_t chipId_ = 0;
};
