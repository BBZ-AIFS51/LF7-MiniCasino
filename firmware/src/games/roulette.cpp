#include "roulette.h"

#include <Arduino.h>
#include <esp_random.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "../ui/ui.h"
#include "common.h"
#include "roulette_rules.h"

using namespace theme;

namespace roulette {
namespace {

// Die ersten drei Chips sind fest, den goldenen setzt man selbst (Tippen auf ihn oeffnet das Ziffernfeld)
constexpr uint32_t CHIP_VALUES[3] = {10, 50, 100};
constexpr uint32_t CHIP_COLORS[4] = {CYAN, PINK, VIOLET, GOLD};
constexpr uint32_t RED_CELL = 0xB81E50, BLACK_CELL = 0x1E1E38, GREEN_CELL = 0x0A9468, OUT_CELL = 0x2A2452;

// Tisch: Null links, Zahlen in 3 Reihen x 12 Spalten, darunter Dutzende und einfache Chancen
// Tisch von x 12 bis 308
constexpr int ZERO_X = SAFE, ZERO_W = 18, COL_X = ZERO_X + ZERO_W + 2, COL_W = 23, GRID_Y = 44, CELL_H = 26;
constexpr int DOZEN_Y = 123, OUT_Y = 147, BAND_H = 22, HIST_Y = 172;

// Rad
constexpr int CX = 110, CY = 140, WHEEL_D = 180;
constexpr float R_TRACK = 85, R_POCKET = 62.5f, STEP = 360.0f / POCKETS;
constexpr uint32_t SPIN_MS = 6500;

struct State {
  uint32_t bets[SLOT_COUNT] = {};
  uint8_t chip = 0;
  uint32_t goldChip = 500;
  uint8_t history[8] = {};
  uint8_t historyLen = 0;
  float wheelAngle = 0;  // bleibt zwischen den Runden stehen

  // Tisch
  lv_obj_t* tableScr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* markers[SLOT_COUNT] = {};
  lv_point_t center[SLOT_COUNT] = {};
  lv_obj_t* chips[4] = {};
  lv_obj_t* goldLabel = nullptr;
  lv_obj_t* total = nullptr;
  lv_obj_t* spin = nullptr;

  // Rad
  lv_obj_t* wheel = nullptr;
  lv_obj_t* ball = nullptr;
  lv_obj_t* panel = nullptr;
  lv_obj_t* wheelBalance = nullptr;
  uint8_t result = 0;
  uint32_t stake = 0, win = 0;
  float wheelStart = 0, wheelTurn = 0, ballEnd = 0, ballTurn = 0;
  int lastPocket = -1;
  uint32_t lastTick = 0;
} st;

void showTable(lv_screen_load_anim_t anim);

// ---------- Hilfen ----------

uint32_t chipValue(uint8_t i) { return i < 3 ? CHIP_VALUES[i] : st.goldChip; }

uint32_t totalBet() {
  uint32_t t = 0;
  for (uint32_t b : st.bets) t += b;
  return t;
}

uint32_t cellColor(uint8_t n) { return n == 0 ? GREEN_CELL : isRed(n) ? RED_CELL : BLACK_CELL; }

// Echter Zufall aus dem Hardware-Zufallsgenerator, ohne Verzerrung durch den Rest
uint8_t drawPocket() {
  const uint32_t limit = UINT32_MAX - UINT32_MAX % POCKETS;
  uint32_t r;
  do r = esp_random();
  while (r >= limit);
  return r % POCKETS;
}

void shortAmount(char* out, size_t n, uint32_t v) {
  if (v < 1000) snprintf(out, n, "%lu", (unsigned long)v);
  else if (v < 10000 && v % 1000) snprintf(out, n, "%lu.%luk", (unsigned long)(v / 1000), (unsigned long)(v % 1000 / 100));
  else snprintf(out, n, "%luk", (unsigned long)(v / 1000));
}

uint32_t markerColor(uint32_t amount) {
  return amount >= 500 ? GOLD : amount >= 100 ? VIOLET : amount >= 50 ? PINK : CYAN;
}

lv_obj_t* plain(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

// ---------- Tisch ----------

void refreshTableInfo() {
  uint32_t t = totalBet();
  showCredits(st.balance, store::balance() - t);
  char buf[32], num[16];
  formatCredits(num, sizeof num, t);
  snprintf(buf, sizeof buf, t ? "Einsatz %s" : "Chips setzen", num);
  lv_label_set_text(st.total, buf);
  lv_obj_set_style_opa(st.spin, t ? LV_OPA_COVER : LV_OPA_40, 0);
}

void refreshMarker(uint8_t slot) {
  uint32_t amount = st.bets[slot];
  if (st.markers[slot]) {
    lv_obj_delete(st.markers[slot]);
    st.markers[slot] = nullptr;
  }
  if (!amount) return;
  lv_obj_t* m = plain(st.tableScr, st.center[slot].x - 9, st.center[slot].y - 9, 18, 18);
  glow::attach(m, 18, 18, 9, markerColor(amount), true);
  char buf[8];
  shortAmount(buf, sizeof buf, amount);
  lv_obj_t* l = label(m, buf, &font_text10, BG0);
  lv_obj_center(l);
  st.markers[slot] = m;
}

void onCell(lv_event_t* e) {
  uint8_t slot = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  uint32_t value = chipValue(st.chip);
  if (totalBet() + value > store::balance()) {
    if (!totalBet() && games::refillIfBroke()) return;
    sound::play(sound::Error);
    return;
  }
  st.bets[slot] += value;
  sound::play(sound::Chip);
  refreshMarker(slot);
  refreshTableInfo();
}

lv_obj_t* cell(lv_obj_t* scr, int x, int y, int w, int h, uint32_t bg, const char* text, const lv_font_t* font,
               uint8_t slot) {
  lv_obj_t* c = lv_button_create(scr);
  lv_obj_remove_style_all(c);
  lv_obj_set_pos(c, x, y);
  lv_obj_set_size(c, w, h);
  lv_obj_set_style_radius(c, 4, 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(c, col(bg), 0);
  lv_obj_set_style_bg_color(c, lv_color_lighten(col(bg), 70), LV_STATE_PRESSED);
  lv_obj_t* l = label(c, text, font, TEXT);
  lv_obj_center(l);
  lv_obj_add_event_cb(c, onCell, LV_EVENT_CLICKED, (void*)(uintptr_t)slot);
  st.center[slot] = {(int32_t)(x + w / 2), (int32_t)(y + h / 2)};
  return c;
}

void refreshChips() {
  for (int i = 0; i < 4; i++) {
    bool on = i == st.chip;
    lv_obj_set_style_opa(st.chips[i], on ? LV_OPA_COVER : 130, 0);
    lv_obj_set_style_translate_y(st.chips[i], on ? -5 : 0, 0);
  }
}

void goldTyped(uint32_t value, void*) {
  st.goldChip = value;
  st.chip = 3;
  char v[8];
  shortAmount(v, sizeof v, value);
  lv_label_set_text(st.goldLabel, v);
  refreshChips();
}

void onChip(lv_event_t* e) {
  uint8_t i = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (i == 3) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Click);
    games::askAmount("Gold-Chip", st.goldChip, games::MIN_STAKE, store::balance(), 1, goldTyped);
    return;
  }
  st.chip = i;
  sound::play(sound::Click);
  refreshChips();
}

void onClear(lv_event_t*) {
  if (!totalBet()) return;
  for (int s = 0; s < SLOT_COUNT; s++) {
    st.bets[s] = 0;
    refreshMarker(s);
  }
  sound::play(sound::Whoosh);
  refreshTableInfo();
}

void onBack(lv_event_t*) {
  sound::play(sound::Click);
  ui::showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

void startSpin();

void onSpin(lv_event_t*) {
  uint32_t t = totalBet();
  if (!t || t > store::balance()) {
    if (!t && games::refillIfBroke()) return;
    sound::play(sound::Error);
    return;
  }
  startSpin();
}

void drawHistory(lv_obj_t* scr) {
  for (int i = 0; i < st.historyLen; i++) {
    uint8_t n = st.history[i];
    lv_obj_t* d = plain(scr, SAFE + i * 21, HIST_Y, 18, 18);
    lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(d, col(cellColor(n)), 0);
    lv_obj_set_style_opa(d, i == 0 ? LV_OPA_COVER : 200 - i * 15, 0);
    char buf[4];
    snprintf(buf, sizeof buf, "%u", n);
    lv_obj_center(label(d, buf, &font_text10, TEXT));
  }
}

void showTable(lv_screen_load_anim_t anim) {
  lv_obj_t* scr = newScreen();
  st.tableScr = scr;
  st.balance = header(scr, "Roulette", onBack);
  for (auto& m : st.markers) m = nullptr;

  char buf[4];
  cell(scr, ZERO_X, GRID_Y, ZERO_W, 3 * CELL_H - 1, GREEN_CELL, "0", &font_text12, 0);
  for (int c = 0; c < 12; c++)
    for (int r = 0; r < 3; r++) {
      uint8_t n = 3 * (c + 1) - r;
      snprintf(buf, sizeof buf, "%u", n);
      cell(scr, COL_X + c * COL_W, GRID_Y + r * CELL_H, COL_W - 1, CELL_H - 1, cellColor(n), buf, &font_text12, n);
    }
  const char* dozens[3] = {"1. Dutzend", "2. Dutzend", "3. Dutzend"};
  for (int d = 0; d < 3; d++)
    cell(scr, COL_X + d * 4 * COL_W, DOZEN_Y, 4 * COL_W - 1, BAND_H, OUT_CELL, dozens[d], &font_text12, SLOT_DOZEN1 + d);
  struct Out {
    const char* text;
    uint32_t bg;
    uint8_t slot;
  } outs[6] = {{"1–18", OUT_CELL, SLOT_LOW},  {"Gerade", OUT_CELL, SLOT_EVEN},  {"Rot", RED_CELL, SLOT_RED},
               {"Schwarz", BLACK_CELL, SLOT_BLACK}, {"Ungerade", OUT_CELL, SLOT_ODD}, {"19–36", OUT_CELL, SLOT_HIGH}};
  for (int k = 0; k < 6; k++)
    cell(scr, COL_X + k * 2 * COL_W, OUT_Y, 2 * COL_W - 1, BAND_H, outs[k].bg, outs[k].text, &font_text10, outs[k].slot);

  drawHistory(scr);
  st.total = label(scr, "", &font_text12, MUTED);
  lv_obj_align(st.total, LV_ALIGN_TOP_RIGHT, -SAFE, HIST_Y + 2);

  for (int i = 0; i < 4; i++) {
    lv_obj_t* chip = lv_obj_create(scr);
    lv_obj_remove_style_all(chip);
    lv_obj_set_pos(chip, SAFE + i * 36, ROW_Y + 1);
    lv_obj_set_size(chip, 30, 30);
    lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(chip, 3);
    glow::attach(chip, 30, 30, 15, CHIP_COLORS[i], true);
    char v[8];
    shortAmount(v, sizeof v, chipValue(i));
    lv_obj_t* l = label(chip, v, &font_text12, BG0);
    lv_obj_center(l);
    if (i == 3) st.goldLabel = l;
    lv_obj_add_event_cb(chip, onChip, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    st.chips[i] = chip;
  }
  refreshChips();

  lv_obj_t* clear = neonButton(scr, VIOLET, 68, ROW_H, 16);
  lv_obj_set_pos(clear, 156, ROW_Y);
  lv_obj_center(label(clear, "Löschen", &font_text12, TEXT));
  lv_obj_add_event_cb(clear, onClear, LV_EVENT_CLICKED, nullptr);

  st.spin = neonButton(scr, PINK, 320 - SAFE - 232, ROW_H, 16);
  lv_obj_set_pos(st.spin, 232, ROW_Y);
  lv_obj_center(label(st.spin, "Drehen", &font_bold16, TEXT));
  lv_obj_add_event_cb(st.spin, onSpin, LV_EVENT_CLICKED, nullptr);

  // gesetzte Chips der letzten Runde bleiben liegen, wie am echten Tisch
  for (int s = 0; s < SLOT_COUNT; s++) refreshMarker(s);
  refreshTableInfo();
  lv_screen_load_anim(scr, anim, 240, 0, true);
}

// ---------- Rad ----------

float easeOut(float t, float p) { return 1.0f - powf(1.0f - t, p); }

void placeBall(float angleDeg, float r) {
  float a = angleDeg * (float)M_PI / 180.0f;
  lv_obj_set_pos(st.ball, (int)lroundf(CX + r * sinf(a)) - 5, (int)lroundf(CY - r * cosf(a)) - 5);
}

void spinExec(void*, int32_t v) {
  float t = v / 10000.0f;
  float wheel = st.wheelStart + st.wheelTurn * easeOut(t, 3);
  float ball = st.ballEnd + st.ballTurn * (1.0f - easeOut(t, 3.6f));
  lv_image_set_rotation(st.wheel, (int32_t)lroundf(fmodf(wheel, 360.0f) * 10));

  float r;
  if (t < 0.55f) {
    r = R_TRACK;
  } else if (t < 0.76f) {
    float k = (t - 0.55f) / 0.21f;
    r = R_TRACK - (R_TRACK - R_POCKET) * k * k;
  } else {
    float k = (t - 0.76f) / 0.24f;
    r = R_POCKET + 6.0f * fabsf(sinf(k * (float)M_PI * 3.0f)) * (1 - k) * (1 - k);
  }
  placeBall(ball, r);

  // Klicken, wenn die Kugel ueber die Stege springt
  if (t > 0.55f) {
    float rel = fmodf(ball - wheel + STEP / 2 + 3600.0f, 360.0f);
    int pocket = (int)(rel / STEP);
    uint32_t now = millis();
    if (pocket != st.lastPocket && now - st.lastTick > 45) {
      sound::play(sound::Tick);
      st.lastTick = now;
    }
    st.lastPocket = pocket;
  }
}

void onContinue(lv_event_t*) {
  sound::play(sound::Click);
  showTable(LV_SCR_LOAD_ANIM_MOVE_BOTTOM);
}

void showResult(lv_anim_t*) {
  st.wheelAngle = fmodf(st.wheelStart + st.wheelTurn, 360.0f);
  store::setBalance(store::balance() + st.win);
  store::roundDone(games::ROULETTE, st.stake, st.win);
  updateBalance(st.wheelBalance);

  for (int i = 7; i > 0; i--) st.history[i] = st.history[i - 1];
  st.history[0] = st.result;
  if (st.historyLen < 8) st.historyLen++;

  lv_obj_clean(st.panel);
  uint8_t n = st.result;
  lv_obj_t* disc = plain(st.panel, 23, 4, 56, 56);
  glow::attach(disc, 56, 56, 28, n == 0 ? GREEN : isRed(n) ? RED_CELL : 0x34345C, true);
  char buf[24];
  snprintf(buf, sizeof buf, "%u", n);
  lv_obj_center(label(disc, buf, &font_bold28, TEXT));
  lv_obj_t* word = label(st.panel, n == 0 ? "Null" : isRed(n) ? "Rot" : "Schwarz", &font_text14, MUTED);
  lv_obj_align(word, LV_ALIGN_TOP_MID, 0, 70);

  if (st.win) {
    char num[16];
    formatCredits(num, sizeof num, st.win);
    snprintf(buf, sizeof buf, "+%s", num);
    lv_obj_t* w = label(st.panel, buf, &font_bold20, GREEN);
    lv_obj_align(w, LV_ALIGN_TOP_MID, 0, 96);
    lv_obj_t* l = label(st.panel, "gewonnen", &font_text12, MUTED);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 122);
    sound::play(st.win >= st.stake * 10 ? sound::BigWin : sound::Win);
  } else {
    lv_obj_t* l = label(st.panel, "Kein Gewinn", &font_text14, MUTED);
    lv_obj_align(l, LV_ALIGN_TOP_MID, 0, 100);
    sound::play(sound::Lose);
  }

  lv_obj_t* again = neonButton(st.panel, CYAN, 90, 32, 16);
  lv_obj_align(again, LV_ALIGN_TOP_MID, 0, ROW_Y - 44);  // gleiche Hoehe wie die untere Knopfreihe
  lv_obj_center(label(again, "Weiter", &font_text14, TEXT));
  lv_obj_add_event_cb(again, onContinue, LV_EVENT_CLICKED, nullptr);
  Serial.printf("Roulette: %u, Einsatz %lu, Gewinn %lu, Konto %lu\n", n, (unsigned long)st.stake,
                (unsigned long)st.win, (unsigned long)store::balance());
}

void startSpin() {
  st.stake = totalBet();
  store::setBalance(store::balance() - st.stake);
  st.result = drawPocket();
  st.win = 0;
  for (int s = 0; s < SLOT_COUNT; s++) st.win += st.bets[s] * multiplier(s, st.result);

  lv_obj_t* scr = newScreen();
  st.wheelBalance = header(scr, "Roulette", nullptr);

  lv_obj_t* bowl = plain(scr, CX - 94, CY - 94, 188, 188);
  lv_obj_set_style_radius(bowl, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(bowl, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(bowl, col(0x08080F), 0);
  glow::attach(bowl, 188, 188, 94, VIOLET);

  st.wheel = lv_image_create(scr);
  lv_image_set_src(st.wheel, &img_wheel);
  lv_obj_set_pos(st.wheel, CX - WHEEL_D / 2, CY - WHEEL_D / 2);
  lv_image_set_pivot(st.wheel, WHEEL_D / 2, WHEEL_D / 2);
  lv_image_set_antialias(st.wheel, true);
  lv_image_set_rotation(st.wheel, (int32_t)(st.wheelAngle * 10));

  st.ball = plain(scr, 0, 0, 10, 10);
  glow::attach(st.ball, 10, 10, 5, 0xFFFFFF, true);

  st.panel = plain(scr, 210, 44, 320 - SAFE - 210, 186);
  lv_obj_add_flag(st.panel, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_t* l1 = label(st.panel, "Nichts geht", &font_text14, TEXT);
  lv_obj_align(l1, LV_ALIGN_TOP_MID, 0, 40);
  lv_obj_t* l2 = label(st.panel, "mehr", &font_text14, TEXT);
  lv_obj_align(l2, LV_ALIGN_TOP_MID, 0, 58);
  char num[16], buf[32];
  formatCredits(num, sizeof num, st.stake);
  snprintf(buf, sizeof buf, "Einsatz %s", num);
  lv_obj_t* l3 = label(st.panel, buf, &font_text12, MUTED);
  lv_obj_align(l3, LV_ALIGN_TOP_MID, 0, 90);

  // Bewegung so planen, dass die Kugel am Ende genau im gezogenen Fach liegt
  st.wheelStart = st.wheelAngle;
  st.wheelTurn = 540.0f + (esp_random() % 90);
  float wheelEnd = st.wheelStart + st.wheelTurn;
  st.ballEnd = wheelEnd + wheelIndex(st.result) * STEP;
  st.ballTurn = 5 * 360.0f + (esp_random() % 180);
  st.lastPocket = -1;
  placeBall(st.ballEnd + st.ballTurn, R_TRACK);

  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_TOP, 260, 0, true);
  sound::play(sound::Whoosh);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, st.wheel);
  lv_anim_set_exec_cb(&a, spinExec);
  lv_anim_set_values(&a, 0, 10000);
  lv_anim_set_duration(&a, SPIN_MS);
  lv_anim_set_delay(&a, 300);
  lv_anim_set_completed_cb(&a, showResult);
  lv_anim_start(&a);
}

}  // namespace

void show() { showTable(LV_SCR_LOAD_ANIM_MOVE_LEFT); }

}  // namespace roulette
