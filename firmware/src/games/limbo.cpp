// Limbo: Zielfaktor mit - und + waehlen (oder antippen und eintippen), starten. Das Ergebnis zaehlt schnell hoch;
// erreicht es das Ziel, wird es gruen und zahlt Einsatz x Ziel. Regeln in limbo_rules.h.
#include "limbo.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "limbo_rules.h"

using namespace theme;

namespace limbo {
namespace {

constexpr int PX = SAFE, PY = 44, PW = 212, PH = 68;  // Ergebnisfeld
constexpr int TY = 120, TH = 36, BW = 38;             // Zielzeile darunter
constexpr int HX = 236, HISTORY = 5;                  // rechts: die letzten Ergebnisse
constexpr uint32_t COUNT_MS = 600;

struct Past {
  uint32_t result;
  bool won;
};

struct State {
  uint32_t stake = 50, bet = 0;
  uint32_t target = 200, result = 100;  // mal 100
  bool running = false;
  float logResult = 0;
  uint32_t start = 0;
  uint8_t ticks = 0;
  Past past[HISTORY] = {};
  uint8_t pastLen = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* big = nullptr;
  lv_obj_t* minus = nullptr;
  lv_obj_t* plus = nullptr;
  lv_obj_t* field = nullptr;
  lv_obj_t* targetLabel = nullptr;
  lv_obj_t* chance = nullptr;
  lv_obj_t* winHint = nullptr;
  lv_obj_t* hist[HISTORY] = {};
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

// "x2,37", ab x1000 ohne Nachkommastellen: "x12.345"
void factorText(char* out, size_t n, uint32_t f100) {
  if (f100 >= 100000) {
    char num[16];
    formatCredits(num, sizeof num, f100 / 100);
    snprintf(out, n, "×%s", num);
  } else {
    snprintf(out, n, "×%lu,%02lu", (unsigned long)(f100 / 100), (unsigned long)(f100 % 100));
  }
}

// Ziele ab x10 sind ganze Zahlen und brauchen kein ",00"
void targetText(char* out, size_t n, uint32_t t100) {
  if (t100 >= 1000 && t100 % 100 == 0) {
    char num[16];
    formatCredits(num, sizeof num, t100 / 100);
    snprintf(out, n, "×%s", num);
  } else {
    factorText(out, n, t100);
  }
}

// c in Hundertstel Prozent: ab 10 % eine Nachkommastelle, darunter zwei
void chanceText(char* out, size_t n, uint32_t c) {
  if (c >= 1000) {
    uint32_t d = (c + 5) / 10;
    snprintf(out, n, "Chance %lu,%lu %%", (unsigned long)(d / 10), (unsigned long)(d % 10));
  } else {
    snprintf(out, n, "Chance %lu,%02lu %%", (unsigned long)(c / 100), (unsigned long)(c % 100));
  }
}

void showResult(uint32_t r, uint32_t color) {
  char buf[24];
  factorText(buf, sizeof buf, r);
  lv_obj_set_style_text_font(st.big, r >= 10000000 ? &font_bold28 : &font_bold40, 0);
  lv_label_set_text(st.big, buf);
  lv_obj_set_style_text_color(st.big, col(color), 0);
}

void setHint(const char* text, uint32_t color) {
  lv_label_set_text(st.winHint, text);
  lv_obj_set_style_text_color(st.winHint, col(color), 0);
}

void refresh() {
  char buf[32], num[16];
  targetText(buf, sizeof buf, st.target);
  lv_label_set_text(st.targetLabel, buf);
  chanceText(buf, sizeof buf, chance100(st.target));
  lv_label_set_text(st.chance, buf);
  games::credits(num, sizeof num, payout(st.stake, st.target));
  snprintf(buf, sizeof buf, "Gewinn %s", num);
  setHint(buf, MUTED);
  bool idle = !st.running;
  games::setEnabled(st.minus, idle);
  games::setEnabled(st.plus, idle);
  games::setEnabled(st.field, idle);
  games::setEnabled(st.action, idle);
  games::stakeBarEnable(st.stakeBar, idle);
}

void showHistory() {
  for (int i = 0; i < HISTORY; i++) {
    if (i >= st.pastLen) {
      lv_label_set_text(st.hist[i], "");
      continue;
    }
    char buf[24];
    factorText(buf, sizeof buf, st.past[i].result);
    lv_label_set_text(st.hist[i], buf);
    lv_obj_set_style_text_color(st.hist[i], col(st.past[i].won ? GREEN : RED), 0);
  }
}

void finish() {
  st.running = false;
  bool won = wins(st.result, st.target);
  uint32_t win = won ? payout(st.bet, st.target) : 0;
  showResult(st.result, won ? GREEN : RED);
  games::settle(games::LIMBO, st.bet, win, st.balance);
  for (int i = HISTORY - 1; i > 0; i--) st.past[i] = st.past[i - 1];
  st.past[0] = Past{st.result, won};
  if (st.pastLen < HISTORY) st.pastLen++;
  showHistory();
  refresh();
  if (won) {
    char buf[32], num[16];
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Gewonnen %s", num);
    setHint(buf, GREEN);
  }
  Serial.printf("Limbo: Ziel %lu, Ergebnis %lu, Einsatz %lu, Gewinn %lu, Konto %lu\n", (unsigned long)st.target,
                (unsigned long)st.result, (unsigned long)st.bet, (unsigned long)win, (unsigned long)store::balance());
}

void tick(lv_timer_t*) {
  if (!st.running) return;
  uint32_t t = millis() - st.start;
  if (t >= COUNT_MS) {
    finish();
    return;
  }
  // im Faktor exponentiell, zum Ende hin langsamer, damit man das Ergebnis kommen sieht
  float f = t / (float)COUNT_MS;
  float e = 1.0f - (1.0f - f) * (1.0f - f);
  uint32_t shown = (uint32_t)(100.0f * expf(st.logResult * e));
  showResult(shown, shown >= st.target ? GREEN : TEXT);
  if (++st.ticks % 3 == 0) sound::play(sound::Tick);
}

void onStart(lv_event_t*) {
  if (st.running) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setHint("Guthaben reicht nicht", PINK);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  // u = 1 - randomUnit() liegt in (0, 1]; k = u * 2^24 ist exakt eine ganze Zahl 1 .. 2^24
  uint32_t k = (uint32_t)((1.0f - games::randomUnit()) * (float)TICKS);
  if (k == 0) k = 1;
  if (k > TICKS) k = TICKS;
  st.result = resultFor(k);
  st.logResult = logf(st.result / 100.0f);
  st.running = true;
  st.start = millis();
  st.ticks = 0;
  sound::play(sound::Whoosh);
  refresh();
  showResult(100, TEXT);
}

void onStep(lv_event_t* e) {
  if (st.running) return;
  bool up = (bool)(uintptr_t)lv_event_get_user_data(e);
  uint32_t next = st.target;
  if (up) {
    for (uint32_t t : PRESETS)
      if (t > st.target) {
        next = t;
        break;
      }
  } else {
    for (uint32_t t : PRESETS)
      if (t < st.target) next = t;
  }
  if (next == st.target) {
    sound::play(sound::Error);
    return;
  }
  sound::play(sound::Click);
  st.target = next;
  refresh();
}

void onTyped(uint32_t value, void*) {
  st.target = value * 100;
  refresh();
}

void onField(lv_event_t*) {
  if (st.running) return;
  sound::play(sound::Click);
  uint32_t cur = st.target / 100;
  games::askAmount("Ziel-Faktor", cur < MIN_TYPED ? MIN_TYPED : cur, MIN_TYPED, MAX_TYPED, 1, onTyped);
}

void onLeave(lv_event_t* e) {
  if (st.running) {
    sound::play(sound::Error);
    setHint("Erst abwarten", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onGone(lv_event_t* e) {
  if (lv_event_get_current_target(e) != st.scr) return;  // alter Bildschirm, der neue laeuft schon
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Limbo", onLeave);
  lv_obj_add_event_cb(scr, onGone, LV_EVENT_DELETE, nullptr);
  st.running = false;

  lv_obj_t* panel = games::box(scr, PX, PY, PW, PH);
  lv_obj_set_style_radius(panel, 12, 0);
  lv_obj_set_style_bg_color(panel, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(panel, PW, PH, 12, VIOLET), 120, 0);
  st.big = label(panel, "", &font_bold40, TEXT);
  lv_obj_center(st.big);
  showResult(st.pastLen ? st.past[0].result : 100, st.pastLen ? (st.past[0].won ? GREEN : RED) : MUTED);

  // Zielzeile: -  [Ziel]  +
  st.minus = games::textButton(scr, VIOLET, BW, TH, "–", &font_bold20, onStep, (void*)0);
  lv_obj_set_pos(st.minus, PX, TY);
  st.plus = games::textButton(scr, VIOLET, BW, TH, "+", &font_bold20, onStep, (void*)1);
  lv_obj_set_pos(st.plus, PX + PW - BW, TY);
  st.field = lv_button_create(scr);
  lv_obj_remove_style_all(st.field);
  lv_obj_set_pos(st.field, PX + BW + 6, TY);
  lv_obj_set_size(st.field, PW - 2 * BW - 12, TH);
  lv_obj_set_style_radius(st.field, TH / 2, 0);
  lv_obj_set_style_bg_color(st.field, col(BG0), 0);
  lv_obj_set_style_bg_opa(st.field, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(st.field, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(st.field, 1, 0);
  lv_obj_set_style_border_color(st.field, col(LINE), 0);
  lv_obj_add_event_cb(st.field, onField, LV_EVENT_CLICKED, nullptr);
  st.targetLabel = label(st.field, "", &font_bold28, GOLD);
  lv_obj_center(st.targetLabel);

  st.chance = label(scr, "", &font_text12, CYAN);
  lv_obj_set_pos(st.chance, PX + 2, 162);
  st.winHint = label(scr, "", &font_text12, MUTED);
  lv_obj_set_width(st.winHint, 150);
  lv_obj_set_style_text_align(st.winHint, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_pos(st.winHint, PX + PW - 150, 162);

  lv_obj_set_pos(label(scr, "Zuletzt", &font_text12, MUTED), HX, 44);
  for (int i = 0; i < HISTORY; i++) {
    st.hist[i] = label(scr, "", &font_text14, MUTED);
    lv_obj_set_pos(st.hist[i], HX, 62 + i * 20);
  }

  st.stakeBar = games::stakeBar(scr, &st.stake, 124, refresh);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Start", &font_bold16, onStart);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  showHistory();
  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace limbo
