#include "sound.h"

#include <Arduino.h>
#include <SD_MMC.h>
#include <Wire.h>
#include <string.h>

#include "Audio.h"
#include "board.h"

namespace {
Audio audio;
QueueHandle_t queue = nullptr;
bool sdOk = false;

// Befehle an die Sound-Aufgabe: die Klaenge (Fx) und zwei fuer Musik
constexpr uint8_t CMD_MUSIC_START = 200, CMD_MUSIC_STOP = 201;
char musicPath[64];
volatile bool musicOn = false;

// ---------- Klaenge ----------

void playFx(uint8_t fx) {
  if (audio.rate() != Audio::RATE) audio.setRate(Audio::RATE);
  switch (fx) {
    case sound::Click: audio.tone(1900, 18, 0.22f); break;
    case sound::Tick: audio.tone(3200, 8, 0.18f); break;
    case sound::Whoosh: audio.sweep(500, 1400, 90, 0.18f); break;
    case sound::Start: {
      const float n[] = {392.0f, 523.25f, 659.25f, 783.99f, 1046.5f};
      for (int i = 0; i < 5; i++) audio.tone(n[i], i == 4 ? 300 : 80, 0.3f);
      break;
    }
    case sound::Win: {
      const float n[] = {523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f};
      for (int i = 0; i < 5; i++) audio.tone(n[i], i == 4 ? 380 : 70, 0.32f);
      break;
    }
    case sound::Lose: audio.sweep(420, 180, 380, 0.3f); break;
    case sound::Chip:
      audio.tone(2600, 12, 0.22f);
      audio.tone(3400, 18, 0.18f);
      break;
    case sound::Error:
      audio.tone(220, 70, 0.3f);
      audio.silence(40);
      audio.tone(220, 90, 0.3f);
      break;
    case sound::BigWin: {
      const float n[] = {523.25f, 659.25f, 783.99f, 1046.5f, 783.99f, 1046.5f, 1318.5f, 1568.0f};
      for (int i = 0; i < 8; i++) audio.tone(n[i], i == 7 ? 500 : 85, 0.34f);
      break;
    }
  }
  audio.silence(20);
}

// ---------- WAV ----------

struct Wav {
  File file;
  uint16_t channels = 0, bits = 0;
  uint32_t rate = 0, dataLeft = 0;
};

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// Liest die Kopfdaten einer WAV-Datei und steht danach am Anfang der Samples
bool openWav(const char* path, Wav& w) {
  w.file = SD_MMC.open(path, FILE_READ);
  if (!w.file) return false;
  uint8_t h[12];
  if (w.file.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  bool fmt = false;
  for (;;) {
    uint8_t ch[8];
    if (w.file.read(ch, 8) != 8) return false;
    uint32_t size = le32(ch + 4);
    if (!memcmp(ch, "fmt ", 4)) {
      uint8_t f[16];
      if (size < 16 || w.file.read(f, 16) != 16) return false;
      if (le16(f) != 1) return false;  // nur unkomprimiertes PCM
      w.channels = le16(f + 2);
      w.rate = le32(f + 4);
      w.bits = le16(f + 14);
      w.file.seek(w.file.position() + size - 16 + (size & 1));
      fmt = true;
    } else if (!memcmp(ch, "data", 4)) {
      w.dataLeft = size;
      return fmt && w.bits == 16 && (w.channels == 1 || w.channels == 2) && w.rate >= 16000 && w.rate <= 48000;
    } else {
      w.file.seek(w.file.position() + size + (size & 1));
    }
  }
}

// Spielt die Datei, bis sie zu Ende ist oder ein Befehl kommt. Gibt den Befehl zurueck (oder 255).
uint8_t streamMusic(const char* path) {
  Wav w;
  if (!openWav(path, w)) {
    Serial.printf("Musik: %s nicht lesbar (WAV, PCM 16 Bit, 16-48 kHz)\n", path);
    return 255;
  }
  audio.setRate(w.rate);
  Serial.printf("Musik: %s, %lu Hz, %u Kanal/Kanaele, %lu s\n", path, (unsigned long)w.rate, w.channels,
                (unsigned long)(w.dataLeft / (w.rate * w.channels * 2)));
  static int16_t in[512 * 2], out[512 * 2];
  const uint32_t fadeFrames = w.rate / 4;  // 250 ms ausblenden
  uint32_t fade = 0;                        // 0 = kein Ausblenden
  uint8_t pending = 255;
  const float gain = 0.8f;

  while (w.dataLeft > 0) {
    uint8_t cmd;
    if (!fade && xQueueReceive(queue, &cmd, 0) == pdTRUE) {
      if (cmd == CMD_MUSIC_START) {
        pending = cmd;
        break;  // neue Musik: sofort wechseln
      }
      pending = cmd;  // Klang oder Stopp: erst ausblenden
      fade = fadeFrames;
    }
    uint32_t frameBytes = 2 * w.channels;
    uint32_t want = min<uint32_t>(512 * frameBytes, w.dataLeft);
    int got = w.file.read((uint8_t*)in, want);
    if (got <= 0) break;
    w.dataLeft -= got;
    uint32_t frames = got / frameBytes;
    for (uint32_t i = 0; i < frames; i++) {
      float g = gain;
      if (fade) {
        g *= (float)fade / fadeFrames;
        if (--fade == 0) fade = 1;  // bleibt bei 1, bis der Block fertig ist
      }
      int16_t l = in[i * w.channels], r = w.channels == 2 ? in[i * 2 + 1] : l;
      out[2 * i] = (int16_t)(l * g);
      out[2 * i + 1] = (int16_t)(r * g);
    }
    audio.write(out, frames);
    if (fade == 1) break;
  }
  w.file.close();
  audio.silence(20);
  return pending;
}

void task(void*) {
  uint8_t cmd;
  for (;;) {
    if (xQueueReceive(queue, &cmd, portMAX_DELAY) != pdTRUE) continue;
    // Musik kann von einem Befehl unterbrochen werden, der dann gleich danach dran ist
    while (cmd == CMD_MUSIC_START) {
      musicOn = true;
      cmd = streamMusic(musicPath);
      musicOn = false;
    }
    if (cmd == 255 || cmd == CMD_MUSIC_STOP) {
      audio.setRate(Audio::RATE);
      continue;
    }
    playFx(cmd);
  }
}
}  // namespace

namespace sound {

void begin() {
  audio.begin(Wire);
  SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0, pins::SD_D1, pins::SD_D2, pins::SD_D3);
  sdOk = SD_MMC.begin("/sdcard", false, false) && SD_MMC.cardType() != CARD_NONE;
  Serial.printf("SD-Karte: %s\n", sdOk ? "bereit" : "keine");
  queue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreatePinnedToCore(task, "sound", 6144, nullptr, 3, nullptr, 0);
}

void play(Fx fx) {
  if (!queue) return;
  uint8_t v = fx;
  xQueueSend(queue, &v, 0);
}

void setVolume(uint8_t percent) { audio.setVolume(percent); }

bool sdReady() { return sdOk; }

bool fileExists(const char* path) { return sdOk && SD_MMC.exists(path); }

bool playMusic(const char* path) {
  if (!queue || !fileExists(path)) return false;
  strncpy(musicPath, path, sizeof musicPath - 1);
  uint8_t v = CMD_MUSIC_START;
  return xQueueSend(queue, &v, 0) == pdTRUE;
}

void stopMusic() {
  if (!queue || !musicOn) return;
  uint8_t v = CMD_MUSIC_STOP;
  xQueueSend(queue, &v, 0);
}

bool musicPlaying() { return musicOn; }

}  // namespace sound
