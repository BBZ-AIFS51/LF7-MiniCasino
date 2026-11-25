// MiniCasino v12, Schritt 1: Hardwaretest im Querformat (320 x 240).
// Prueft Display, Touch, Audio-Chip, SD-Karte, Speicher, Akku, BOOT-Taste und sucht den NFC-Leser.
// Beim ersten Start: Touch-Kalibrierung mit zwei Punkten. Danach unten vier Knoepfe:
// Ton spielt eine Melodie, LED wechselt die Farbe, Drehen dreht das Bild um 180 Grad,
// Touch startet die Kalibrierung neu.
#include <Arduino.h>
#include <Preferences.h>
#include <SD_MMC.h>
#include <Wire.h>

#include "Audio.h"
#include "Display.h"
#include "Touch.h"
#include "board.h"

static Display lcd;
static LGFX_Sprite canvas(&lcd);
static Touch touch;
static Audio audio;
static Preferences prefs;
static QueueHandle_t soundQueue;

static constexpr int W = 320, H = 240;

namespace col {
constexpr uint32_t bg = 0x0D1411, card = 0x16211C, line = 0x243329, text = 0xE8EEE9, muted = 0x8A9A91;
constexpr uint32_t gold = 0xE8B64C, ok = 0x3DDC84, bad = 0xFF5A5F, info = 0x6CA8FF, idle = 0x55635B;
}  // namespace col

enum class St : uint8_t { Wait, Ok, Bad, Info };
struct Row {
  const char* label;
  String value;
  St st;
};
enum RowId { R_DISPLAY, R_TOUCH, R_AUDIO, R_NFC, R_SD, R_MEM, R_BAT, R_BOOT, ROWS };
static Row rows[ROWS] = {
    {"Display", "", St::Ok}, {"Touch", "", St::Wait}, {"Audio-Chip", "", St::Wait}, {"NFC-Leser", "", St::Wait},
    {"SD-Karte", "", St::Wait}, {"Speicher", "", St::Wait}, {"Akku", "", St::Wait}, {"BOOT-Taste", "", St::Info},
};

struct Button {
  int16_t x, y, w, h;
  const char* label;
};
static const Button buttons[4] = {
    {8, 198, 70, 36, "Ton"}, {86, 198, 70, 36, "LED"}, {164, 198, 70, 36, "Drehen"}, {242, 198, 70, 36, "Touch"}};
static int pressedButton = -1;
static uint32_t pressedUntil = 0;

struct TrailPoint {
  int16_t x, y;
  uint32_t t;
};
static TrailPoint trail[32];
static uint8_t trailHead = 0;
static bool fingerDown = false;
static int16_t lastX = -1, lastY = -1;

static uint8_t rotation = 1;
static uint8_t ledMode = 1;  // 0 aus, 1 Regenbogen, 2 rot, 3 gruen, 4 blau
static const char* ledNames[] = {"aus", "Regenbogen", "rot", "gruen", "blau"};

// Kalibrierung: oben links und unten rechts antippen
static bool calibrating = false;
static uint8_t calStep = 0;
static int16_t calRaw[2][2];
static const int16_t calTarget[2][2] = {{30, 30}, {W - 30, H - 30}};

// ---------- Hilfen ----------

static uint32_t mix(uint32_t a, uint32_t b, float t) {
  auto ch = [&](int s) {
    int ca = (a >> s) & 0xFF, cb = (b >> s) & 0xFF;
    return (uint32_t)(ca + (cb - ca) * t) << s;
  };
  return ch(16) | ch(8) | ch(0);
}

static uint32_t statusColor(St st) {
  switch (st) {
    case St::Ok: return col::ok;
    case St::Bad: return col::bad;
    case St::Info: return col::info;
    default: return col::idle;
  }
}

static void logRows() {
  Serial.println(F("---- MiniCasino Hardwaretest ----"));
  for (auto& r : rows) {
    const char* s = r.st == St::Ok ? "OK  " : r.st == St::Bad ? "FEHL" : "    ";
    Serial.printf("[%s] %-11s %s\n", s, r.label, r.value.c_str());
  }
  Serial.printf("Drehung %u, Touch gespiegelt x=%d y=%d\n", rotation, touch.flipX, touch.flipY);
}

// ---------- Ton ----------

enum Sound : uint8_t { SND_CLICK, SND_JINGLE, SND_OK };

static void audioTask(void*) {
  uint8_t snd;
  for (;;) {
    if (xQueueReceive(soundQueue, &snd, portMAX_DELAY) != pdTRUE) continue;
    if (snd == SND_CLICK) {
      audio.tone(1800, 25, 0.25f);
    } else if (snd == SND_OK) {
      audio.tone(880, 70);
      audio.tone(1318.5f, 140);
    } else {
      const float notes[] = {523.25f, 659.25f, 783.99f, 1046.5f};
      for (int i = 0; i < 4; i++) audio.tone(notes[i], i == 3 ? 320 : 110);
    }
    audio.silence(30);
  }
}

static void playSound(Sound s) {
  uint8_t v = s;
  xQueueSend(soundQueue, &v, 0);
}

// ---------- Pruefungen ----------

static bool i2cPresent(uint8_t addr) {
  Wire.beginTransmission(addr);
  return Wire.endTransmission() == 0;
}

static void checkSd() {
  SD_MMC.setPins(pins::SD_CLK, pins::SD_CMD, pins::SD_D0, pins::SD_D1, pins::SD_D2, pins::SD_D3);
  if (SD_MMC.begin("/sdcard", false, false) && SD_MMC.cardType() != CARD_NONE) {
    float gb = SD_MMC.cardSize() / 1073741824.0f;
    rows[R_SD].value = String(gb, 1) + " GB";
    rows[R_SD].st = St::Ok;
  } else {
    rows[R_SD].value = "keine Karte";
    rows[R_SD].st = St::Info;
  }
}

static void checkBattery() {
  float v = analogReadMilliVolts(pins::BAT_ADC) * 2 / 1000.0f;
  if (v < 2.5f) {
    rows[R_BAT].value = "kein Akku";
    rows[R_BAT].st = St::Info;
  } else {
    rows[R_BAT].value = String(v, 2) + " V";
    rows[R_BAT].st = v > 3.3f ? St::Ok : St::Bad;
  }
}

static void checkNfc() {
  bool found = i2cPresent(i2c_addr::NFC);
  rows[R_NFC].value = found ? "PN532 gefunden" : "nicht angesteckt";
  rows[R_NFC].st = found ? St::Ok : St::Info;
}

// ---------- LED ----------

static void updateLed(uint32_t now) {
  uint8_t r = 0, g = 0, b = 0;
  switch (ledMode) {
    case 1: {
      float h = (now % 3000) / 3000.0f * 6.0f;
      float f = h - (int)h;
      uint8_t up = f * 40, down = (1 - f) * 40;
      switch ((int)h) {
        case 0: r = 40, g = up; break;
        case 1: r = down, g = 40; break;
        case 2: g = 40, b = up; break;
        case 3: g = down, b = 40; break;
        case 4: r = up, b = 40; break;
        default: r = 40, b = down; break;
      }
      break;
    }
    case 2: r = 50; break;
    case 3: g = 50; break;
    case 4: b = 50; break;
  }
  rgbLedWrite(pins::RGB_LED, r, g, b);
}

// ---------- Drehen ----------

static void applyRotation() {
  lcd.setRotation(rotation);
  touch.setRotation(rotation);
}

// ---------- Zeichnen ----------

static void drawChip(int cx, int cy, int r) {
  canvas.fillCircle(cx, cy, r, col::gold);
  for (int i = 0; i < 8; i++) {
    float a = i * PI / 4;
    canvas.fillCircle(cx + cosf(a) * (r - 3), cy + sinf(a) * (r - 3), 2, col::card);
  }
  canvas.fillCircle(cx, cy, r - 6, col::card);
  canvas.fillCircle(cx, cy, r - 8, col::gold);
}

static void drawTrail(uint32_t now) {
  for (auto& p : trail) {
    if (!p.t || now - p.t > 600) continue;
    float age = (now - p.t) / 600.0f;
    canvas.fillCircle(p.x, p.y, 3 + (1 - age) * 7, mix(col::gold, col::bg, age));
  }
}

static void drawCalibration(uint32_t now) {
  canvas.fillScreen(col::bg);
  canvas.setTextDatum(textdatum_t::middle_center);
  canvas.setFont(&fonts::DejaVu18);
  canvas.setTextColor(col::text);
  canvas.drawString("Touch einstellen", W / 2, H / 2 - 16);
  canvas.setFont(&fonts::DejaVu12);
  canvas.setTextColor(col::muted);
  canvas.drawString(calStep == 0 ? "Tippe auf den Punkt oben links" : "Jetzt auf den Punkt unten rechts", W / 2,
                    H / 2 + 10);
  canvas.drawString(String(calStep + 1) + " / 2", W / 2, H / 2 + 32);
  int tx = calTarget[calStep][0], ty = calTarget[calStep][1];
  float pulse = 0.5f + 0.5f * sinf(now / 150.0f);
  canvas.drawCircle(tx, ty, 14 + pulse * 4, col::gold);
  canvas.fillCircle(tx, ty, 6, col::gold);
  canvas.drawFastHLine(tx - 22, ty, 44, col::gold);
  canvas.drawFastVLine(tx, ty - 22, 44, col::gold);
}

static void drawScreen(uint32_t now) {
  canvas.fillScreen(col::bg);

  // Kopf
  canvas.fillRect(0, 0, W, 36, col::card);
  drawChip(20, 18, 12);
  canvas.setTextColor(col::text);
  canvas.setFont(&fonts::DejaVu18);
  canvas.setTextDatum(textdatum_t::middle_left);
  canvas.drawString("MiniCasino", 40, 18);
  canvas.setFont(&fonts::DejaVu9);
  canvas.setTextColor(col::muted);
  canvas.setTextDatum(textdatum_t::middle_right);
  canvas.drawString("Hardwaretest  -  Schritt 1", W - 8, 18);

  // Farbbalken: rot, gruen, blau, weiss, gold
  const uint32_t bars[5] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, col::gold};
  for (int i = 0; i < 5; i++) canvas.fillRoundRect(8 + i * 61, 42, 57, 14, 4, bars[i]);

  // Statusliste in zwei Spalten
  canvas.fillRoundRect(8, 62, W - 16, 112, 10, col::card);
  for (int i = 0; i < ROWS; i++) {
    int cx = i < 4 ? 14 : 164, cy = 66 + (i % 4) * 26;
    if (i % 4) canvas.drawFastHLine(cx + 4, cy - 1, 138, col::line);
    canvas.fillCircle(cx + 9, cy + 12, 4, statusColor(rows[i].st));
    canvas.setTextDatum(textdatum_t::middle_left);
    canvas.setFont(&fonts::DejaVu12);
    canvas.setTextColor(col::text);
    canvas.drawString(rows[i].label, cx + 20, cy + 7);
    canvas.setFont(&fonts::DejaVu9);
    canvas.setTextColor(rows[i].st == St::Bad ? col::bad : col::muted);
    canvas.drawString(rows[i].value, cx + 20, cy + 19);
  }

  // Touch-Zeile
  canvas.setFont(&fonts::DejaVu9);
  canvas.setTextDatum(textdatum_t::middle_center);
  canvas.setTextColor(col::muted);
  if (lastX < 0) {
    canvas.drawString("Tippe irgendwo hin, die goldene Spur folgt deinem Finger", W / 2, 186);
  } else {
    char buf[64];
    snprintf(buf, sizeof buf, "Touch x %d  y %d   |   LED %s", lastX, lastY, ledNames[ledMode]);
    canvas.drawString(buf, W / 2, 186);
  }

  // Knoepfe
  canvas.setFont(&fonts::DejaVu12);
  for (int i = 0; i < 4; i++) {
    const Button& b = buttons[i];
    bool on = i == pressedButton && now < pressedUntil;
    canvas.fillRoundRect(b.x, b.y, b.w, b.h, 10, on ? col::gold : col::line);
    canvas.setTextColor(on ? col::bg : col::text);
    canvas.drawString(b.label, b.x + b.w / 2, b.y + b.h / 2 + 1);
  }
}

// ---------- Ablauf ----------

static void finishCalibration() {
  // Probiert alle vier Spiegelungen und nimmt die, bei der beide Tipps am naechsten am Ziel liegen.
  long best = LONG_MAX;
  bool bestX = false, bestY = false;
  for (int f = 0; f < 4; f++) {
    bool fx = f & 1, fy = f & 2;
    long err = 0;
    for (int i = 0; i < 2; i++) {
      int16_t x, y;
      touch.mapPoint(calRaw[i][0], calRaw[i][1], fx, fy, x, y);
      long dx = x - calTarget[i][0], dy = y - calTarget[i][1];
      err += dx * dx + dy * dy;
    }
    if (err < best) best = err, bestX = fx, bestY = fy;
  }
  touch.flipX = bestX;
  touch.flipY = bestY;
  prefs.putBool("fx", bestX);
  prefs.putBool("fy", bestY);
  prefs.putBool("cal", true);
  calibrating = false;
  Serial.printf("Kalibriert: gespiegelt x=%d y=%d, Restfehler %ld\n", bestX, bestY, best);
  playSound(SND_OK);
}

static void onTap(int16_t x, int16_t y) {
  if (calibrating) {
    calRaw[calStep][0] = touch.rawX;
    calRaw[calStep][1] = touch.rawY;
    playSound(SND_CLICK);
    if (++calStep == 2) finishCalibration();
    return;
  }
  for (int i = 0; i < 4; i++) {
    const Button& b = buttons[i];
    if (x < b.x || x >= b.x + b.w || y < b.y || y >= b.y + b.h) continue;
    pressedButton = i;
    pressedUntil = millis() + 180;
    if (i == 0) {
      playSound(SND_JINGLE);
    } else {
      playSound(SND_CLICK);
      if (i == 1) ledMode = (ledMode + 1) % 5;
      if (i == 2) {
        rotation = rotation == 1 ? 3 : 1;
        prefs.putUChar("rot", rotation);
        applyRotation();
      }
      if (i == 3) calibrating = true, calStep = 0;
    }
    Serial.printf("Knopf %s\n", b.label);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(pins::BOOT_KEY, INPUT_PULLUP);
  prefs.begin("hwtest", false);
  rotation = prefs.getUChar("rot", 1);

  lcd.init();
  lcd.setBrightness(200);
  applyRotation();

  canvas.setColorDepth(16);
  canvas.setPsram(true);
  if (!canvas.createSprite(W, H)) {
    lcd.fillScreen(TFT_RED);  // ohne PSRAM geht der Bildpuffer nicht
    Serial.println(F("Bildpuffer fehlt, PSRAM pruefen"));
  }
  rows[R_DISPLAY].value = "320 x 240 quer";

  Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);

  if (touch.begin(Wire)) {
    rows[R_TOUCH].value = "FT6336 (ID " + String(touch.chipId(), HEX) + ")";
    rows[R_TOUCH].st = St::Ok;
  } else {
    rows[R_TOUCH].value = "antwortet nicht";
    rows[R_TOUCH].st = St::Bad;
  }
  touch.flipX = prefs.getBool("fx", false);
  touch.flipY = prefs.getBool("fy", false);
  calibrating = touch.ok() && !prefs.getBool("cal", false);

  if (audio.begin(Wire)) {
    rows[R_AUDIO].value = "ES" + String(audio.chipId(), HEX);
    rows[R_AUDIO].st = St::Ok;
  } else {
    rows[R_AUDIO].value = "antwortet nicht";
    rows[R_AUDIO].st = St::Bad;
  }
  soundQueue = xQueueCreate(8, sizeof(uint8_t));
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3, nullptr, 0);

  uint32_t psramMb = ESP.getPsramSize() / 1048576, flashMb = ESP.getFlashChipSize() / 1048576;
  rows[R_MEM].value = String(psramMb) + " MB RAM, " + String(flashMb) + " MB Flash";
  rows[R_MEM].st = psramMb >= 7 && flashMb >= 16 ? St::Ok : St::Bad;

  checkSd();
  checkBattery();
  checkNfc();
  logRows();
  playSound(SND_JINGLE);
}

void loop() {
  static uint32_t lastSlow = 0, lastLog = 0;
  static bool lastBoot = false;
  uint32_t now = millis();

  int16_t x, y;
  bool down = touch.read(x, y);
  if (down) {
    lastX = x, lastY = y;
    if (!calibrating) {
      trail[trailHead] = {x, y, now};
      trailHead = (trailHead + 1) % 32;
    }
    if (!fingerDown) onTap(x, y);
  }
  fingerDown = down;

  bool boot = digitalRead(pins::BOOT_KEY) == LOW;
  rows[R_BOOT].value = boot ? "gehalten" : "loslassen ok";
  rows[R_BOOT].st = boot ? St::Ok : St::Info;
  if (boot && !lastBoot) playSound(SND_CLICK);
  lastBoot = boot;

  if (now - lastSlow > 1000) {
    lastSlow = now;
    checkBattery();
    checkNfc();
  }
  if (now - lastLog > 10000) {
    lastLog = now;
    logRows();
  }

  updateLed(now);
  if (calibrating) {
    drawCalibration(now);
  } else {
    drawScreen(now);
    drawTrail(now);
  }
  canvas.pushSprite(0, 0);
}
