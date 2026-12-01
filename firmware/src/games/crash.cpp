// Crash: der Faktor steigt, bis er abstuerzt. Rechtzeitig auszahlen. Regeln in crash_rules.h.
#include "crash.h"

#include <Arduino.h>
#include <esp_random.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "crash_rules.h"

using namespace theme;

namespace crash {

constexpr float GROWTH = 0.00012f;  // pro Millisekunde

uint32_t centiAt(uint32_t ms) { return (uint32_t)(100.0f * expf(GROWTH * ms)); }
uint32_t msFor(uint32_t centi) { return (uint32_t)(logf(centi / 100.0f) / GROWTH); }

namespace {

constexpr int GX = SAFE, GY = 44, GW = 206, GH = 140, PTS = 48;
enum Phase : uint8_t { IDLE, RUNNING, DONE };

struct State {
  uint32_t stake = 50;
  Phase phase = IDLE;
  uint32_t start = 0, crashAt = 0, now = 100, cashedAt = 0;
  uint32_t history[6] = {};
  uint8_t historyLen = 0;
  lv_point_precise_t pts[PTS];
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* graph = nullptr;
  lv_obj_t* lineGlow = nullptr;
  lv_obj_t* line = nullptr;
  lv_obj_t* rocket = nullptr;
  lv_obj_t* cashMark = nullptr;
  lv_obj_t* big = nullptr;
  lv_obj_t* sub = nullptr;
  lv_obj_t* axis[3] = {};
  lv_obj_t* hist[6] = {};
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* actionText = nullptr;
  lv_timer_t* timer = nullptr;
} st;

void factorText(char* out, size_t n, uint32_t centi, const char* suffix = "×") {
  snprintf(out, n, "%lu,%02lu%s", (unsigned long)(centi / 100), (unsigned long)(centi % 100), suffix);
}

void drawCurve(uint32_t ms, uint32_t centi) {
  float tMax = fmaxf(6000.0f, ms * 1.15f);
  float mMax = fmaxf(200.0f, centi * 1.2f);
  auto px = [&](float t) { return 8 + t / tMax * (GW - 24); };
  auto py = [&](float m) { return GH - 10 - (m - 100) / (mMax - 100) * (GH - 24); };
  for (int i = 0; i < PTS; i++) {
    float t = ms * i / (float)(PTS - 1);
    float m = i == PTS - 1 ? centi : 100.0f * expf(GROWTH * t);
    st.pts[i].x = px(t);
    st.pts[i].y = py(m);
  }
  lv_line_set_points(st.line, st.pts, PTS);
  lv_line_set_points(st.lineGlow, st.pts, PTS);
  lv_obj_set_pos(st.rocket, (int)st.pts[PTS - 1].x - 6, (int)st.pts[PTS - 1].y - 6);

  // Achsenbeschriftung: drei Stufen zwischen 1 und mMax
  for (int k = 0; k < 3; k++) {
    float m = 100 + (mMax - 100) * (k + 1) / 4.0f;
    char buf[12];
    factorText(buf, sizeof buf, (uint32_t)m);
    lv_label_set_text(st.axis[k], buf);
    lv_obj_set_pos(st.axis[k], 6, (int)py(m) - 6);
  }
  if (st.cashedAt) {
    float t = msFor(st.cashedAt);
    lv_obj_set_pos(st.cashMark, (int)px(t) - 5, (int)py(st.cashedAt) - 5);
  }
}

void showHistory() {
  for (int i = 0; i < 6; i++) {
    if (i >= st.historyLen) {
      lv_label_set_text(st.hist[i], "");
      continue;
    }
    char buf[12];
    factorText(buf, sizeof buf, st.history[i]);
    lv_label_set_text(st.hist[i], buf);
    lv_obj_set_style_text_color(st.hist[i], col(st.history[i] >= 200 ? GREEN : st.history[i] < 120 ? RED : MUTED), 0);
  }
}

void refreshControls() {
  char buf[32];
  if (st.phase == RUNNING && !st.cashedAt) {
    char num[16];
    games::credits(num, sizeof num, payout(st.stake, st.now));
    snprintf(buf, sizeof buf, "Auszahlen %s", num);
  } else if (st.phase == RUNNING) {
    snprintf(buf, sizeof buf, "Ausgezahlt");
  } else {
    snprintf(buf, sizeof buf, "Start");
  }
  lv_label_set_text(st.actionText, buf);
  games::setEnabled(st.action, st.phase != RUNNING || !st.cashedAt);
  games::stakeBarEnable(st.stakeBar, st.phase != RUNNING);
}

void setColor(uint32_t c) {
  lv_obj_set_style_line_color(st.line, col(c), 0);
  lv_obj_set_style_line_color(st.lineGlow, col(c), 0);
  lv_obj_set_style_text_color(st.big, col(c == PINK ? TEXT : c), 0);
}

void crashed() {
  st.phase = DONE;
  st.now = st.crashAt;
  drawCurve(msFor(st.crashAt), st.crashAt);
  setColor(RED);
  lv_obj_add_flag(st.rocket, LV_OBJ_FLAG_HIDDEN);
  char buf[40], f[16];
  factorText(f, sizeof f, st.crashAt);
  lv_label_set_text(st.big, f);
  if (!st.cashedAt) {
    snprintf(buf, sizeof buf, "Abgestürzt");
    lv_label_set_text(st.sub, buf);
    sound::play(sound::Lose);
    store::roundDone(games::CRASH, st.stake, 0);
  }
  for (int i = 5; i > 0; i--) st.history[i] = st.history[i - 1];
  st.history[0] = st.crashAt;
  if (st.historyLen < 6) st.historyLen++;
  showHistory();
  refreshControls();
  updateBalance(st.balance);
  Serial.printf("Crash: bei %lu, ausgezahlt bei %lu, Konto %lu\n", (unsigned long)st.crashAt,
                (unsigned long)st.cashedAt, (unsigned long)store::balance());
}

void tick(lv_timer_t*) {
  if (st.phase != RUNNING) return;
  uint32_t ms = millis() - st.start;
  uint32_t c = centiAt(ms);
  if (c >= st.crashAt) {
    crashed();
    return;
  }
  st.now = c;
  drawCurve(ms, c);
  char buf[16];
  factorText(buf, sizeof buf, c);
  lv_label_set_text(st.big, buf);
  if (!st.cashedAt) refreshControls();
}

void onAction(lv_event_t*) {
  if (st.phase == RUNNING) {
    if (st.cashedAt) return;
    st.cashedAt = st.now;
    uint32_t win = payout(st.stake, st.now);
    store::setBalance(store::balance() + win);
    store::roundDone(games::CRASH, st.stake, win);  // die Runde ist fuer den Spieler hier entschieden
    updateBalance(st.balance);
    char buf[40], f[16], num[16];
    factorText(f, sizeof f, st.cashedAt);
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Ausgezahlt bei %s  %s", f, num);
    lv_label_set_text(st.sub, buf);
    lv_obj_set_style_text_color(st.sub, col(GREEN), 0);
    lv_obj_remove_flag(st.cashMark, LV_OBJ_FLAG_HIDDEN);
    sound::play(sound::Win);
    refreshControls();
    return;
  }
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.sub, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.crashAt = crashCenti(esp_random() >> (32 - RAND_BITS));
  st.start = millis();
  st.now = 100;
  st.cashedAt = 0;
  st.phase = RUNNING;
  setColor(PINK);
  lv_obj_remove_flag(st.rocket, LV_OBJ_FLAG_HIDDEN);
  lv_obj_add_flag(st.cashMark, LV_OBJ_FLAG_HIDDEN);
  lv_label_set_text(st.sub, "");
  lv_obj_set_style_text_color(st.sub, col(MUTED), 0);
  sound::play(sound::Whoosh);
  refreshControls();
  tick(nullptr);
}

void onLeave(lv_event_t* e) {
  if (st.phase == RUNNING && !st.cashedAt) {
    sound::play(sound::Error);
    lv_label_set_text(st.sub, "Erst auszahlen");
    return;
  }
  lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.phase = IDLE;
  games::backToHome(e);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Crash", onLeave);
  st.phase = IDLE;
  st.cashedAt = 0;

  st.graph = games::box(scr, GX, GY, GW, GH);
  lv_obj_set_style_radius(st.graph, 10, 0);
  lv_obj_set_style_bg_color(st.graph, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(st.graph, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(st.graph, GW, GH, 10, VIOLET), 120, 0);
  for (int k = 0; k < 3; k++) {
    st.axis[k] = label(st.graph, "", &font_text10, 0x4A4870);
  }
  lv_obj_t* inner = games::box(st.graph, 0, 0, GW, GH);  // Linien und Rakete, damit sie ueber den Achsen liegen
  st.lineGlow = lv_line_create(inner);
  lv_obj_set_style_line_width(st.lineGlow, 9, 0);
  lv_obj_set_style_line_opa(st.lineGlow, LV_OPA_30, 0);
  lv_obj_set_style_line_rounded(st.lineGlow, true, 0);
  st.line = lv_line_create(inner);
  lv_obj_set_style_line_width(st.line, 3, 0);
  lv_obj_set_style_line_rounded(st.line, true, 0);
  st.rocket = games::box(inner, 0, 0, 12, 12);
  glow::attach(st.rocket, 12, 12, 6, PINK, true);
  st.cashMark = games::box(inner, 0, 0, 10, 10);
  glow::attach(st.cashMark, 10, 10, 5, GREEN, true);
  lv_obj_add_flag(st.cashMark, LV_OBJ_FLAG_HIDDEN);

  st.big = label(st.graph, "1,00×", &font_bold40, TEXT);
  lv_obj_align(st.big, LV_ALIGN_CENTER, 10, -14);
  st.sub = label(st.graph, "Rechtzeitig auszahlen", &font_text12, MUTED);
  lv_obj_align(st.sub, LV_ALIGN_CENTER, 10, 22);

  lv_obj_t* hl = label(scr, "Zuletzt", &font_text12, MUTED);
  lv_obj_set_pos(hl, 232, 44);
  for (int i = 0; i < 6; i++) {
    st.hist[i] = label(scr, "", &font_text14, MUTED);
    lv_obj_set_pos(st.hist[i], 232, 62 + i * 20);
  }

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Start", &font_bold16, onAction);
  lv_obj_set_pos(st.action, 144, ROW_Y);
  st.actionText = lv_obj_get_child(st.action, 1);

  setColor(PINK);
  drawCurve(0, 100);
  showHistory();
  refreshControls();
  st.timer = lv_timer_create(tick, 33, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace crash
