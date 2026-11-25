// Ein kleiner Mischer: Musik von der SD-Karte (Dauerschleife) plus bis zu drei Klang-Stimmen.
// Alles wird blockweise gerechnet und als Stereo an den ES8311 geschickt; das Schreiben auf I2S
// gibt den Takt vor.
#include "sound.h"

#include <Arduino.h>
#include <SD_MMC.h>
#include <Wire.h>
#include <math.h>
#include <string.h>

#include "Audio.h"
#include "board.h"
#include "store.h"

// MP3-Decoder minimp3 (gemeinfrei, CC0), nur MP3, ohne SIMD
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include <minimp3.h>

namespace {
Audio audio;
QueueHandle_t queue = nullptr;
bool sdOk = false;
const char* musicPath = nullptr;
volatile bool musicOn = false;  // laeuft gerade Musik
volatile float musicGain = 0.45f, fxGain = 0.8f;

constexpr uint8_t CMD_MUSIC_ON = 200, CMD_MUSIC_OFF = 201;

// ---------- Klaenge als Abfolge von Toenen ----------

enum Kind : uint8_t { TONE, SWEEP, PAUSE };
struct Seg {
  Kind kind;
  float f0, f1;
  uint16_t ms;
  float level;
};

const Seg FX_CLICK[] = {{TONE, 1900, 0, 18, 0.22f}};
const Seg FX_TICK[] = {{TONE, 3200, 0, 8, 0.18f}};
const Seg FX_WHOOSH[] = {{SWEEP, 500, 1400, 90, 0.18f}};
const Seg FX_START[] = {{TONE, 392, 0, 80, 0.3f}, {TONE, 523.25f, 0, 80, 0.3f}, {TONE, 659.25f, 0, 80, 0.3f},
                        {TONE, 783.99f, 0, 80, 0.3f}, {TONE, 1046.5f, 0, 300, 0.3f}};
const Seg FX_WIN[] = {{TONE, 523.25f, 0, 70, 0.32f}, {TONE, 659.25f, 0, 70, 0.32f}, {TONE, 783.99f, 0, 70, 0.32f},
                      {TONE, 1046.5f, 0, 70, 0.32f}, {TONE, 1318.5f, 0, 380, 0.32f}};
const Seg FX_LOSE[] = {{SWEEP, 420, 180, 380, 0.3f}};
const Seg FX_CHIP[] = {{TONE, 2600, 0, 12, 0.22f}, {TONE, 3400, 0, 18, 0.18f}};
const Seg FX_ERROR[] = {{TONE, 220, 0, 70, 0.3f}, {PAUSE, 0, 0, 40, 0}, {TONE, 220, 0, 90, 0.3f}};
const Seg FX_BIGWIN[] = {{TONE, 523.25f, 0, 85, 0.34f}, {TONE, 659.25f, 0, 85, 0.34f}, {TONE, 783.99f, 0, 85, 0.34f},
                         {TONE, 1046.5f, 0, 85, 0.34f}, {TONE, 783.99f, 0, 85, 0.34f}, {TONE, 1046.5f, 0, 85, 0.34f},
                         {TONE, 1318.5f, 0, 85, 0.34f}, {TONE, 1568.0f, 0, 500, 0.34f}};

struct FxDef {
  const Seg* segs;
  uint8_t n;
};
#define FX(a) {a, sizeof(a) / sizeof(a[0])}
const FxDef FXS[] = {FX(FX_CLICK), FX(FX_TICK), FX(FX_WHOOSH), FX(FX_START), FX(FX_WIN),
                     FX(FX_LOSE),  FX(FX_CHIP), FX(FX_ERROR),  FX(FX_BIGWIN)};

struct Voice {
  const Seg* segs = nullptr;
  uint8_t n = 0, i = 0;
  uint32_t pos = 0, len = 0;
  float phase = 0;
  bool active = false;
};
Voice voices[3];

void startVoice(uint8_t fx) {
  if (fx >= sizeof(FXS) / sizeof(FXS[0])) return;
  Voice* v = &voices[0];
  for (Voice& c : voices)
    if (!c.active) {
      v = &c;
      break;
    }
  // alle belegt: die aelteste (erste) Stimme wird ersetzt
  *v = Voice{};
  v->segs = FXS[fx].segs;
  v->n = FXS[fx].n;
  v->active = true;
}

bool voicesActive() {
  for (Voice& v : voices)
    if (v.active) return true;
  return false;
}

// Rechnet alle Stimmen in mix (mono, float) hinein
void renderVoices(float* mix, uint32_t frames, uint32_t rate) {
  for (Voice& v : voices) {
    for (uint32_t k = 0; k < frames && v.active; k++) {
      const Seg& s = v.segs[v.i];
      if (v.pos == 0) v.len = (uint32_t)rate * s.ms / 1000;
      float t = v.len ? (float)v.pos / v.len : 1;
      float sample = 0;
      if (s.kind == TONE) {
        uint32_t attack = rate / 200;  // 5 ms
        float env = v.pos < attack ? (float)v.pos / attack : 1.0f - (float)(v.pos - attack) / (v.len - attack + 1);
        env *= env;
        sample = (sinf(v.phase) * 0.8f + sinf(v.phase * 2) * 0.2f) * env * s.level;
        v.phase += 2.0f * (float)M_PI * s.f0 / rate;
      } else if (s.kind == SWEEP) {
        float env = t < 0.1f ? t / 0.1f : 1.0f - (t - 0.1f) / 0.9f;
        sample = sinf(v.phase) * env * env * s.level;
        v.phase += 2.0f * (float)M_PI * (s.f0 + (s.f1 - s.f0) * t) / rate;
      }
      if (v.phase > 2.0f * (float)M_PI) v.phase -= 2.0f * (float)M_PI;
      mix[k] += sample;
      if (++v.pos >= v.len) {
        v.pos = 0;
        if (++v.i >= v.n) v.active = false;
      }
    }
  }
}

// ---------- Musik: WAV und MP3, in Dauerschleife ----------

uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
uint16_t le16(const uint8_t* p) { return p[0] | (p[1] << 8); }

struct Music {
  File f;
  bool mp3 = false;
  uint32_t dataStart = 0, dataLen = 0, left = 0;  // WAV
  uint16_t channels = 2;
  uint32_t rate = 0;
  mp3dec_t dec;
  uint8_t buf[16384];
  int have = 0;
  bool eof = false;
} mus;

bool wavHeader() {
  uint8_t h[12];
  if (mus.f.read(h, 12) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
  bool fmt = false;
  uint16_t bits = 0;
  for (;;) {
    uint8_t ch[8];
    if (mus.f.read(ch, 8) != 8) return false;
    uint32_t size = le32(ch + 4);
    if (!memcmp(ch, "fmt ", 4)) {
      uint8_t b[16];
      if (size < 16 || mus.f.read(b, 16) != 16 || le16(b) != 1) return false;  // nur unkomprimiertes PCM
      mus.channels = le16(b + 2);
      mus.rate = le32(b + 4);
      bits = le16(b + 14);
      mus.f.seek(mus.f.position() + size - 16 + (size & 1));
      fmt = true;
    } else if (!memcmp(ch, "data", 4)) {
      mus.dataStart = mus.f.position();
      mus.dataLen = mus.left = size;
      break;
    } else {
      mus.f.seek(mus.f.position() + size + (size & 1));
    }
  }
  return fmt && bits == 16 && (mus.channels == 1 || mus.channels == 2) && mus.rate >= 16000 && mus.rate <= 48000;
}

void mp3Rewind() {
  uint8_t h[10];
  mus.f.seek(0);
  mus.dataStart = 0;
  if (mus.f.read(h, 10) == 10 && !memcmp(h, "ID3", 3)) {  // ID3-Kopf (oft mit Cover) ueberspringen
    uint32_t sz = ((h[6] & 0x7f) << 21) | ((h[7] & 0x7f) << 14) | ((h[8] & 0x7f) << 7) | (h[9] & 0x7f);
    mus.dataStart = 10 + sz + ((h[5] & 0x10) ? 10 : 0);
  }
  mus.f.seek(mus.dataStart);
  mp3dec_init(&mus.dec);
  mus.have = 0;
  mus.eof = false;
}

bool musicOpen() {
  if (!musicPath) return false;
  mus.f = SD_MMC.open(musicPath, FILE_READ);
  if (!mus.f) return false;
  uint8_t magic[4] = {};
  mus.f.read(magic, 4);
  mus.f.seek(0);
  mus.mp3 = memcmp(magic, "RIFF", 4) != 0;
  if (mus.mp3) {
    mp3Rewind();
    mus.rate = 0;  // kommt mit dem ersten Frame
    Serial.printf("Musik: %s (MP3), Dauerschleife\n", musicPath);
    return true;
  }
  if (!wavHeader()) {
    mus.f.close();
    Serial.printf("Musik: %s ist weder WAV (PCM 16 Bit) noch MP3\n", musicPath);
    return false;
  }
  Serial.printf("Musik: %s (WAV, %lu Hz), Dauerschleife\n", musicPath, (unsigned long)mus.rate);
  return true;
}

// Naechster Block Musik als Samples; springt am Ende an den Anfang. 0 = Fehler
uint32_t musicRead(int16_t* pcm, uint16_t& channels, uint32_t& rate) {
  if (!mus.mp3) {
    if (mus.left == 0) {
      mus.f.seek(mus.dataStart);
      mus.left = mus.dataLen;
    }
    int got = mus.f.read((uint8_t*)pcm, min<uint32_t>(512 * 2 * mus.channels, mus.left));
    if (got <= 0) return 0;
    mus.left -= got;
    channels = mus.channels;
    rate = mus.rate;
    return got / (2 * mus.channels);
  }
  for (int guard = 0; guard < 64; guard++) {
    if (!mus.eof && mus.have < (int)sizeof mus.buf / 2) {
      int r = mus.f.read(mus.buf + mus.have, sizeof mus.buf - mus.have);
      if (r <= 0) mus.eof = true;
      else mus.have += r;
    }
    if (mus.have == 0 && mus.eof) {
      mp3Rewind();
      continue;
    }
    mp3dec_frame_info_t info;
    int samples = mp3dec_decode_frame(&mus.dec, mus.buf, mus.have, pcm, &info);
    if (info.frame_bytes == 0) {
      if (mus.eof) mp3Rewind();
      else if (mus.have == (int)sizeof mus.buf) mus.have = 0;
      continue;
    }
    memmove(mus.buf, mus.buf + info.frame_bytes, mus.have - info.frame_bytes);
    mus.have -= info.frame_bytes;
    if (!samples || info.hz < 16000) continue;
    channels = info.channels;
    rate = info.hz;
    return samples;
  }
  return 0;
}

void musicStart() {
  if (musicOn || !musicOpen()) return;
  musicOn = true;
}

void musicStop() {
  if (!musicOn) return;
  musicOn = false;
  mus.f.close();
}

// ---------- Aufgabe ----------

void task(void*) {
  static int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
  static int16_t out[MINIMP3_MAX_SAMPLES_PER_FRAME * 2];
  static float fx[MINIMP3_MAX_SAMPLES_PER_FRAME];
  for (;;) {
    uint8_t cmd;
    bool busy = musicOn || voicesActive();
    if (xQueueReceive(queue, &cmd, busy ? 0 : portMAX_DELAY) == pdTRUE) {
      if (cmd == CMD_MUSIC_ON) musicStart();
      else if (cmd == CMD_MUSIC_OFF) musicStop();
      else startVoice(cmd);
      continue;  // erst alle wartenden Befehle annehmen
    }
    uint32_t frames;
    uint16_t channels = 1;
    uint32_t rate = audio.rate();
    if (musicOn) {
      frames = musicRead(pcm, channels, rate);
      if (!frames) {  // Karte weg oder Datei kaputt
        musicStop();
        continue;
      }
      if (rate != audio.rate()) audio.setRate(rate);
    } else {
      if (audio.rate() != Audio::RATE) audio.setRate(Audio::RATE);
      rate = Audio::RATE;
      frames = 256;
    }
    memset(fx, 0, frames * sizeof(float));
    renderVoices(fx, frames, rate);
    const float mg = musicOn ? musicGain : 0, fg = fxGain * 32767.0f;
    for (uint32_t i = 0; i < frames; i++) {
      float l = mg * (musicOn ? pcm[i * channels] : 0);
      float r = mg * (musicOn ? pcm[i * channels + (channels == 2)] : 0);
      float e = fx[i] * fg;
      out[2 * i] = (int16_t)constrain(l + e, -32768.0f, 32767.0f);
      out[2 * i + 1] = (int16_t)constrain(r + e, -32768.0f, 32767.0f);
    }
    audio.write(out, frames);
    if (!musicOn && !voicesActive()) audio.silence(20);  // sauber ausklingen, dann schlafen
  }
}
}  // namespace

namespace sound {

void begin() {
  audio.begin(Wire);
  audio.setVolume(85);
  SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0, pins::SD_D1, pins::SD_D2, pins::SD_D3);
  // 10 MHz statt 20: aeltere Karten (wie die 1-GB-Karte aus dem Kit) brechen sonst beim Lesen ab
  sdOk = SD_MMC.begin("/sdcard", false, false, 10000) && SD_MMC.cardType() != CARD_NONE;
  if (sdOk) {
    for (const char* n : {"/start.mp3", "/start.wav", "/START.MP3", "/START.WAV"})
      if (SD_MMC.exists(n)) {
        musicPath = n;
        break;
      }
  }
  Serial.printf("SD-Karte: %s, Musik: %s\n", sdOk ? "bereit" : "keine", musicPath ? musicPath : "keine");
  const store::Settings& s = store::settings();
  setMusicVolume(s.musicVol);
  setFxVolume(s.fxVol);
  queue = xQueueCreate(12, sizeof(uint8_t));
  // minimp3 legt beim Dekodieren rund 16 KB Arbeitsspeicher auf den Stapel, daher 32 KB
  xTaskCreatePinnedToCore(task, "sound", 32768, nullptr, 3, nullptr, 0);
  if (s.music) setMusic(true);
}

void play(Fx fx) {
  if (!queue) return;
  uint8_t v = fx;
  xQueueSend(queue, &v, 0);
}

const char* musicFile() { return musicPath; }
bool sdReady() { return sdOk; }
bool musicPlaying() { return musicOn; }

void setMusic(bool on) {
  if (!queue) return;
  uint8_t v = on ? CMD_MUSIC_ON : CMD_MUSIC_OFF;
  xQueueSend(queue, &v, 0);
}

// Lautstaerke als Faktor; quadratisch, damit der Regler sich gleichmaessiger anfuehlt
void setMusicVolume(uint8_t pct) { musicGain = 0.8f * (pct / 100.0f) * (pct / 100.0f); }
void setFxVolume(uint8_t pct) { fxGain = 1.2f * (pct / 100.0f) * (pct / 100.0f); }

}  // namespace sound
