#include "sound.h"

#include <Arduino.h>
#include <SD_MMC.h>
#include <Wire.h>
#include <string.h>

#include "Audio.h"
#include "board.h"

// MP3-Decoder minimp3 (gemeinfrei, CC0), nur MP3, ohne SIMD
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

namespace {
Audio audio;
QueueHandle_t queue = nullptr;
bool sdOk = false;

// Befehle an die Sound-Aufgabe: die Klaenge (Fx) und zwei fuer Musik
constexpr uint8_t CMD_MUSIC_START = 200, CMD_MUSIC_STOP = 201;
constexpr uint8_t MUSIC_FAILED = 254, MUSIC_END = 255;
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

// ---------- Musik: WAV und MP3 ----------
// Das Format wird am Inhalt erkannt, nicht an der Endung: "RIFF" = WAV, sonst MP3.

// Gemeinsame Ausgabe: Lautstaerke, mono -> stereo, Ausblenden und Befehle waehrend der Musik
struct Player {
  float gain = 0.7f;
  uint32_t fade = 0, fadeFrames = 6000;  // fade 0 = nicht ausblenden
  uint8_t pending = MUSIC_END;
  bool done = false;  // fertig ausgeblendet oder neue Musik

  // true = sofort aufhoeren (neue Musik)
  bool poll() {
    uint8_t cmd;
    if (fade || xQueueReceive(queue, &cmd, 0) != pdTRUE) return false;
    pending = cmd;
    if (cmd == CMD_MUSIC_START) return done = true;
    fade = fadeFrames;  // Klang oder Stopp: erst ausblenden
    return false;
  }

  void emit(const int16_t* in, uint32_t frames, uint8_t channels) {
    static int16_t out[MINIMP3_MAX_SAMPLES_PER_FRAME * 2];
    for (uint32_t i = 0; i < frames; i++) {
      float g = gain;
      if (fade) {
        g *= (float)fade / fadeFrames;
        if (fade > 1) fade--;
        else done = true;
      }
      int16_t l = in[i * channels], r = channels == 2 ? in[i * 2 + 1] : l;
      out[2 * i] = (int16_t)(l * g);
      out[2 * i + 1] = (int16_t)(r * g);
    }
    audio.write(out, frames);
  }
};

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return p[0] | (p[1] << 8); }

// WAV: Kopfdaten lesen, dann die Samples ausgeben
bool streamWav(File& f, Player& pl) {
  uint8_t h[12];
  if (f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  uint16_t channels = 0, bits = 0;
  uint32_t rate = 0, left = 0;
  bool fmt = false;
  for (;;) {
    uint8_t ch[8];
    if (f.read(ch, 8) != 8) return false;
    uint32_t size = le32(ch + 4);
    if (!memcmp(ch, "fmt ", 4)) {
      uint8_t b[16];
      if (size < 16 || f.read(b, 16) != 16 || le16(b) != 1) return false;  // nur unkomprimiertes PCM
      channels = le16(b + 2);
      rate = le32(b + 4);
      bits = le16(b + 14);
      f.seek(f.position() + size - 16 + (size & 1));
      fmt = true;
    } else if (!memcmp(ch, "data", 4)) {
      left = size;
      break;
    } else {
      f.seek(f.position() + size + (size & 1));
    }
  }
  if (!fmt || bits != 16 || (channels != 1 && channels != 2) || rate < 16000 || rate > 48000) return false;
  audio.setRate(rate);
  pl.fadeFrames = rate / 4;
  Serial.printf("Musik: WAV, %lu Hz, %u Kanal/Kanaele, %lu s\n", (unsigned long)rate, channels,
                (unsigned long)(left / (rate * channels * 2)));
  static int16_t in[512 * 2];
  while (left > 0 && !pl.done) {
    if (pl.poll()) break;
    int got = f.read((uint8_t*)in, min<uint32_t>(512 * 2 * channels, left));
    if (got <= 0) break;
    left -= got;
    pl.emit(in, got / (2 * channels), channels);
  }
  return true;
}

// MP3: ein ID3-Kopf (oft mit Cover) wird uebersprungen, dann Frame fuer Frame dekodieren
bool streamMp3(File& f, Player& pl) {
  static mp3dec_t dec;
  static uint8_t buf[16384];
  static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
  uint8_t h[10];
  f.seek(0);
  if (f.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) {
    uint32_t sz = ((h[6] & 0x7f) << 21) | ((h[7] & 0x7f) << 14) | ((h[8] & 0x7f) << 7) | (h[9] & 0x7f);
    f.seek(10 + sz + ((h[5] & 0x10) ? 10 : 0));
  } else {
    f.seek(0);
  }
  mp3dec_init(&dec);
  int have = 0, frames = 0;
  bool eof = false;
  while (!pl.done) {
    if (pl.poll()) break;
    if (!eof && have < (int)sizeof buf / 2) {
      int r = f.read(buf + have, sizeof buf - have);
      if (r <= 0) eof = true;
      else have += r;
    }
    if (have == 0) break;
    mp3dec_frame_info_t info;
    int samples = mp3dec_decode_frame(&dec, buf, have, pcm, &info);
    if (info.frame_bytes == 0) {  // nichts Brauchbares im Puffer
      if (eof) break;
      if (have == (int)sizeof buf) have = 0;  // voller Puffer ohne Frame: verwerfen
      continue;
    }
    memmove(buf, buf + info.frame_bytes, have - info.frame_bytes);
    have -= info.frame_bytes;
    if (!samples) continue;
    if (info.hz < 16000) return frames > 0;  // so tiefe Raten kann der Ausgang nicht
    if (audio.rate() != (uint32_t)info.hz) {
      audio.setRate(info.hz);
      pl.fadeFrames = info.hz / 4;
    }
    // gemessen: 44,1 kHz Stereo mit 320 kbit/s braucht nur rund 17 % der Zeit zum Dekodieren
    if (frames++ == 0)
      Serial.printf("Musik: MP3, %d Hz, %d Kanal/Kanaele, %d kbit/s\n", info.hz, info.channels, info.bitrate_kbps);
    pl.emit(pcm, samples, info.channels);
  }
  return frames > 0;
}

// Spielt die Datei, bis sie zu Ende ist oder ein Befehl kommt. Gibt den Befehl zurueck,
// MUSIC_END am Ende, MUSIC_FAILED wenn die Datei nicht lesbar war.
uint8_t streamMusic(const char* path) {
  File f = SD_MMC.open(path, FILE_READ);
  if (!f) return MUSIC_FAILED;
  uint8_t magic[4] = {};
  f.read(magic, 4);
  f.seek(0);
  Player pl;
  bool ok = !memcmp(magic, "RIFF", 4) ? streamWav(f, pl) : streamMp3(f, pl);
  f.close();
  audio.silence(20);
  if (!ok) {
    Serial.printf("Musik: %s ist weder WAV (PCM 16 Bit) noch MP3\n", path);
    return MUSIC_FAILED;
  }
  return pl.pending;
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
    if (cmd == MUSIC_FAILED) cmd = sound::Start;  // unlesbare Datei: dann eben der Jingle
    if (cmd == MUSIC_END || cmd == CMD_MUSIC_STOP) {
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
  // 10 MHz statt 20: aeltere Karten (wie die 1-GB-Karte aus dem Kit) brechen sonst beim Lesen ab
  sdOk = SD_MMC.begin("/sdcard", false, false, 10000) && SD_MMC.cardType() != CARD_NONE;
  Serial.printf("SD-Karte: %s\n", sdOk ? "bereit" : "keine");
  queue = xQueueCreate(8, sizeof(uint8_t));
  // minimp3 legt beim Dekodieren rund 16 KB Arbeitsspeicher auf den Stapel, daher 32 KB
  xTaskCreatePinnedToCore(task, "sound", 32768, nullptr, 3, nullptr, 0);
}

void play(Fx fx) {
  if (!queue) return;
  uint8_t v = fx;
  xQueueSend(queue, &v, 0);
}

void setVolume(uint8_t percent) { audio.setVolume(percent); }

bool sdReady() { return sdOk; }

bool fileExists(const char* path) { return sdOk && SD_MMC.exists(path); }

const char* startMusic() {
  static const char* names[] = {"/start.mp3", "/start.wav", "/START.MP3", "/START.WAV"};
  for (const char* n : names)
    if (fileExists(n)) return n;
  return nullptr;
}

bool playMusic(const char* path) {
  if (!queue || !path || !fileExists(path)) return false;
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
