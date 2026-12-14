// PC-Simulator fuer die Oberflaeche: rechnet die echten Bildschirme mit LVGL ohne Board.
// Liest ein Skript (tap x y, wait ms, shot name, edges, ...) und schreibt Bilder als PPM.
#include <Arduino.h>
#include <lvgl.h>

#include <fstream>
#include <sstream>
#include <string>

#include "src/misc/lv_event_private.h"

#include "../src/app/hal.h"
#include "../src/app/sound.h"
#include "../src/app/store.h"
#include "../src/ui/ui.h"

// ---------- Ersatz fuer Arduino, ESP und Board ----------
static uint32_t simMs = 0;
uint32_t millis() { return simMs; }
void delay(uint32_t ms) { simMs += ms; }

SimSerial Serial;
int SimSerial::printf(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fputs("  | ", stdout);
  int n = vprintf(fmt, ap);
  va_end(ap);
  return n;
}
void SimSerial::println(const char* s) { ::printf("  | %s\n", s); }
void SimSerial::print(const char* s) { ::printf("  | %s", s); }

static uint64_t rngState = 0x9E3779B97F4A7C15ull;
uint32_t esp_random() {
  rngState ^= rngState << 13;
  rngState ^= rngState >> 7;
  rngState ^= rngState << 17;
  return (uint32_t)(rngState >> 16);
}

namespace sound {
void begin() {}
void play(Fx) {}
const char* musicFile() { return nullptr; }
bool sdReady() { return false; }
void setMusic(bool) {}
void setMusicVolume(uint8_t) {}
void setFxVolume(uint8_t) {}
bool musicPlaying() { return false; }
}  // namespace sound

static constexpr int W = 320, H = 240;
static uint16_t fb[W * H];
static int16_t touchX = 0, touchY = 0;
static bool touchDown = false;
static uint32_t lastTouchSim = 0;

static void flushCb(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
  const uint16_t* src = (const uint16_t*)px;
  for (int y = a->y1; y <= a->y2; y++)
    for (int x = a->x1; x <= a->x2; x++) fb[y * W + x] = *src++;
  lv_display_flush_ready(d);
}

static void touchCb(lv_indev_t*, lv_indev_data_t* data) {
  data->point.x = touchX;
  data->point.y = touchY;
  data->state = touchDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

namespace hal {
void begin() {
  lv_init();
  lv_display_t* disp = lv_display_create(W, H);
  static uint16_t buf[W * 40];
  lv_display_set_buffers(disp, buf, nullptr, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flushCb);
  lv_indev_t* indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touchCb);
}
void loop() {}
void setBacklight(uint8_t) {}
void flipRotation() {}
uint32_t lastTouch() { return touchDown ? millis() : lastTouchSim; }
void touched() { lastTouchSim = millis(); }
}  // namespace hal

// ---------- Skript ----------
static void run(uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 5) {
    simMs += 5;
    lv_tick_inc(5);
    lv_timer_handler();
  }
}

static void shot(const std::string& path) {
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(nullptr);
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return;
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (int i = 0; i < W * H; i++) {
    uint16_t v = fb[i];
    uint8_t rgb[3] = {(uint8_t)(((v >> 11) & 31) * 255 / 31), (uint8_t)(((v >> 5) & 63) * 255 / 63),
                      (uint8_t)((v & 31) * 255 / 31)};
    fwrite(rgb, 1, 3, f);
  }
  fclose(f);
  printf("bild %s\n", path.c_str());
}

// Alles Antippbare auflisten, das naeher als margin am Bildschirmrand liegt.
static int edgeHits = 0;
static void edgeWalk(lv_obj_t* o, int margin) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
  // nur, was auf Tippen reagiert (der Leuchtrahmen haengt auch ein Ereignis an, das zaehlt nicht)
  bool tappable = false;
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE) && o != lv_screen_active())
    for (uint32_t i = 0; i < lv_obj_get_event_count(o); i++) {
      uint32_t c = lv_obj_get_event_dsc(o, i)->filter & ~LV_EVENT_PREPROCESS;
      if (c == LV_EVENT_CLICKED || c == LV_EVENT_PRESSED || c == LV_EVENT_VALUE_CHANGED) tappable = true;
    }
  // nur der sichtbare Teil zaehlt: an jedem Elternteil abschneiden (Scrollbereiche)
  lv_area_t a;
  lv_obj_get_coords(o, &a);
  for (lv_obj_t* p = lv_obj_get_parent(o); p && tappable; p = lv_obj_get_parent(p)) {
    lv_area_t pa;
    lv_obj_get_coords(p, &pa);
    a.x1 = a.x1 > pa.x1 ? a.x1 : pa.x1;
    a.y1 = a.y1 > pa.y1 ? a.y1 : pa.y1;
    a.x2 = a.x2 < pa.x2 ? a.x2 : pa.x2;
    a.y2 = a.y2 < pa.y2 ? a.y2 : pa.y2;
    tappable = a.x1 <= a.x2 && a.y1 <= a.y2;
  }
  if (tappable) {
    // Kopfzeile: oben geht es nicht anders, da zaehlt nur der Abstand links und rechts
    int d = a.x1;
    if (W - 1 - a.x2 < d) d = W - 1 - a.x2;
    if (H - 1 - a.y2 < d) d = H - 1 - a.y2;
    if (a.y1 >= 36 && a.y1 < d) d = a.y1;
    if (d < margin) {
      const char* text = "";
      for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) {
        lv_obj_t* c = lv_obj_get_child(o, i);
        if (lv_obj_check_type(c, &lv_label_class)) {
          text = lv_label_get_text(c);
          break;
        }
      }
      printf("  RAND %2d px: %3d,%3d .. %3d,%3d  %s\n", d, a.x1, a.y1, a.x2, a.y2, text);
      edgeHits++;
    }
  }
  for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) edgeWalk(lv_obj_get_child(o, i), margin);
}

extern void simCommand(const std::string& cmd, std::istringstream& in);  // weitere Befehle (sim_extra.cpp)

int main(int argc, char** argv) {
  if (argc < 2) {
    fprintf(stderr, "sim <skript>\n");
    return 2;
  }
  hal::begin();
  store::begin();
  sound::begin();
  ui::begin();
  run(100);

  std::ifstream script(argv[1]);
  std::string line;
  while (std::getline(script, line)) {
    std::istringstream in(line);
    std::string cmd;
    if (!(in >> cmd) || cmd[0] == '#') continue;
    if (cmd == "tap") {
      int x, y;
      in >> x >> y;
      touchX = x, touchY = y, touchDown = true;
      run(60);
      touchDown = false;
      lastTouchSim = millis();
      run(240);
    } else if (cmd == "hold") {
      int x, y, ms;
      in >> x >> y >> ms;
      touchX = x, touchY = y, touchDown = true;
      run(ms);
      touchDown = false;
      run(240);
    } else if (cmd == "swipe") {
      int x1, y1, x2, y2;
      in >> x1 >> y1 >> x2 >> y2;
      touchDown = true;
      for (int i = 0; i <= 10; i++) {
        touchX = x1 + (x2 - x1) * i / 10, touchY = y1 + (y2 - y1) * i / 10;
        run(15);
      }
      touchDown = false;
      run(300);
    } else if (cmd == "wait") {
      int ms;
      in >> ms;
      run(ms);
    } else if (cmd == "shot") {
      std::string p;
      in >> p;
      shot(p);
    } else if (cmd == "edges") {
      int margin = 10;
      in >> margin;
      edgeWalk(lv_screen_active(), margin);
    } else if (cmd == "seed") {
      in >> rngState;
    } else if (cmd == "bal") {
      unsigned long v;
      in >> v;
      store::setBalance(v);
    } else if (cmd == "echo") {
      std::string rest;
      std::getline(in, rest);
      printf("==%s\n", rest.c_str());
    } else {
      simCommand(cmd, in);
    }
  }
  printf("RAND-TREFFER %d\n", edgeHits);
  return 0;
}
