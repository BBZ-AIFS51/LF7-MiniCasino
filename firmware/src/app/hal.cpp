#include "hal.h"

#include <Arduino.h>
#include <Preferences.h>
#include <Wire.h>
#include <esp_heap_caps.h>

#include "Display.h"
#include "Touch.h"
#include "board.h"
#include "store.h"
#include "../ui/ui.h"

namespace {
constexpr int W = 320, H = 240, BUF_LINES = 40;

Display lcd;
Touch touch;
lv_display_t* disp = nullptr;

uint32_t tickCb() { return millis(); }

// LVGL rechnet in kleinen Streifen; jeder Streifen geht per DMA raus, waehrend LVGL am naechsten rechnet.
void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  uint32_t w = lv_area_get_width(a), h = lv_area_get_height(a);
  lv_draw_sw_rgb565_swap(px, w * h);  // das Panel will die Bytes andersherum
  lcd.waitDMA();
  lcd.pushImageDMA(a->x1, a->y1, w, h, (lgfx::swap565_t*)px);
  lv_display_flush_ready(d);
}

// Tippen ueber USB ("t x y"), damit Screenshots aller Bildschirme ohne Finger gehen. "k 5" setzt das Konto,
// "c 04A1B2C3" tut so, als laege diese Karte auf dem NFC-Leser, "loeschen" entfernt alle Kartenkonten.
int16_t fakeX = 0, fakeY = 0;
uint32_t fakeUntil = 0;
char cmd[24];
uint8_t cmdLen = 0;

// Die letzten Tipper (Bildschirmpunkt beim Aufsetzen), fuer den Befehl "m"
struct Tap { int16_t rx, ry, x, y; };
Tap taps[12];
uint8_t tapCount = 0;
bool wasDown = false;
uint32_t lastTouchAt = 0;

// Im Gehaeuse reicht der Finger nicht ganz bis an den Rand, und der Touch meldet dort ungenau.
// Die aeusseren EDGE px werden deshalb auf die Haelfte gestaucht: ein Tipper ganz am Rand landet
// EDGE/2 px weiter innen und trifft so noch den Knopf, der dort beginnt (Knoepfe halten theme::SAFE Abstand).
constexpr int EDGE = 20;
int16_t pullIn(int16_t v, int16_t max) {
  if (v < EDGE) return EDGE - (EDGE - v) / 2;
  if (v > max - EDGE) return max - EDGE + (v - (max - EDGE)) / 2;
  return v;
}

void touchCb(lv_indev_t*, lv_indev_data_t* data) {
  int16_t x, y;
  if (millis() < fakeUntil) {
    data->point.x = fakeX;
    data->point.y = fakeY;
    data->state = LV_INDEV_STATE_PRESSED;
    lastTouchAt = millis();
  } else if (touch.read(x, y)) {
    lastTouchAt = millis();
    data->point.x = pullIn(x, W - 1);
    data->point.y = pullIn(y, H - 1);
    data->state = LV_INDEV_STATE_PRESSED;
    if (!wasDown) taps[tapCount++ % 12] = {touch.rawX, touch.rawY, x, y};
    wasDown = true;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
    wasDown = false;
  }
}

// Drehung und Touch-Spiegelung: erst "board", sonst vom Hardwaretest, sonst die Werte von Felix' Board.
void loadCalibration(uint8_t& rot, bool& fx, bool& fy) {
  rot = 1, fx = true, fy = true;
  Preferences p;
  // "board" anlegen, falls es fehlt (sonst meldet NVS beim Lesen einen Fehler)
  p.begin("board", false);
  bool haveBoard = p.isKey("rot");
  p.end();
  for (const char* ns : {"hwtest", "board"}) {
    if (!strcmp(ns, "board") && !haveBoard) continue;
    if (!p.begin(ns, true)) continue;
    rot = p.getUChar("rot", rot);
    fx = p.getBool("fx", fx);
    fy = p.getBool("fy", fy);
    p.end();
  }
}

// Befehl "s" ueber USB: Bild des aktuellen Bildschirms als RGB565 schicken (tools/screenshot.py).
void sendScreenshot() {
  lv_draw_buf_t* shot = lv_snapshot_take(lv_screen_active(), LV_COLOR_FORMAT_RGB565);
  if (!shot) {
    Serial.println("SHOT FAIL");
    return;
  }
  Serial.printf("SHOT %u %u %u\n", shot->header.w, shot->header.h, shot->header.stride);
  Serial.write(shot->data, shot->header.stride * shot->header.h);
  Serial.println();
  Serial.println("END");
  lv_draw_buf_destroy(shot);
}

// Befehl "p": den Bildspeicher des Displays selbst zuruecklesen, also genau das, was zu sehen ist.
void sendPanel() {
  static lgfx::rgb565_t rows[W * 8];
  lcd.waitDMA();
  lcd.endWrite();
  Serial.printf("SHOT %u %u %u\n", W, H, W * 2);
  for (int y = 0; y < H; y += 8) {
    lcd.readRect(0, y, W, 8, rows);
    Serial.write((const uint8_t*)rows, sizeof rows);
  }
  Serial.println();
  Serial.println("END");
  lcd.startWrite();
}
}  // namespace

namespace hal {

void begin() {
  uint8_t rot;
  bool fx, fy;
  loadCalibration(rot, fx, fy);

  lcd.init();
  lcd.setRotation(rot);
  lcd.fillScreen(0x0000);
  lcd.setBrightness(210);
  lcd.startWrite();  // SPI gehoert nur dem Display, die Verbindung bleibt offen

  Wire.begin(pins::I2C_SDA, pins::I2C_SCL, 400000);
  touch.begin(Wire);
  touch.setRotation(rot);
  touch.flipX = fx;
  touch.flipY = fy;

  lv_init();
  lv_tick_set_cb(tickCb);
  disp = lv_display_create(W, H);
  size_t bytes = W * BUF_LINES * 2;
  void* b1 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  void* b2 = heap_caps_malloc(bytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  lv_display_set_buffers(disp, b1, b2, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flushCb);

  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchCb);

  Serial.printf("Display bereit, Drehung %u, Touch %s\n", rot, touch.ok() ? "ok" : "fehlt");
}

void loop() {
  lv_timer_handler();
  while (Serial.available()) {
    char c = Serial.read();
    if (c == 's' && cmdLen == 0) {
      sendScreenshot();
    } else if (c == 'p' && cmdLen == 0) {
      sendPanel();
    } else if (c == '\n' || c == '\r') {
      cmd[cmdLen] = 0;
      int x, y;
      unsigned long k;
      if (cmdLen && sscanf(cmd, "t %d %d", &x, &y) == 2) {
        fakeX = x, fakeY = y;
        fakeUntil = millis() + 120;
      } else if (cmdLen == 1 && cmd[0] == 'm') {  // Touch-Statistik: Randwerte und die letzten Tipper
        Serial.printf("Touch roh x %d..%d  y %d..%d\n", touch.minX, touch.maxX, touch.minY, touch.maxY);
        uint8_t n = tapCount < 12 ? tapCount : 12;
        for (uint8_t i = 0; i < n; i++) {
          const Tap& t = taps[(tapCount - n + i) % 12];
          Serial.printf("  roh %3d,%3d -> %3d,%3d\n", t.rx, t.ry, t.x, t.y);
        }
      } else if (cmdLen && sscanf(cmd, "k %lu", &k) == 1) {  // Kontostand setzen, zum Testen
        store::setBalance(k);
        store::touch();
        Serial.printf("Konto %lu\n", k);
      } else if (!strcmp(cmd, "loeschen")) {  // alle Kartenkonten loeschen, der Gast bleibt
        int n = 0;
        for (int i = 1; i < store::MAX_ACCOUNTS; i++) n += store::remove(i);
        store::select(0);
        Serial.printf("%d Konten geloescht, es spielt der Gast\n", n);
      } else if (cmdLen > 2 && cmd[0] == 'c' && cmd[1] == ' ') {  // Karte vortaeuschen: "c 04A1B2C3"
        uint8_t uid[10], n = 0;
        for (const char* q = cmd + 2; q[0] && q[1] && n < sizeof uid; q += 2) {
          char h[3] = {q[0], q[1], 0};
          uid[n++] = (uint8_t)strtoul(h, nullptr, 16);
        }
        if (n) ui::cardTapped(uid, n);
      }
      cmdLen = 0;
    } else if (cmdLen < sizeof cmd - 1) {
      cmd[cmdLen++] = c;
    }
  }
  delay(2);
}

void setBacklight(uint8_t level) { lcd.setBrightness(level); }

uint32_t lastTouch() { return lastTouchAt; }
void touched() { lastTouchAt = millis(); }

void flipRotation() {
  uint8_t rot = lcd.getRotation() == 1 ? 3 : 1;
  lcd.waitDMA();
  lcd.setRotation(rot);
  touch.setRotation(rot);
  Preferences p;
  p.begin("board", false);
  p.putUChar("rot", rot);
  p.putBool("fx", touch.flipX);
  p.putBool("fy", touch.flipY);
  p.end();
  lv_obj_invalidate(lv_screen_active());
}

}  // namespace hal
