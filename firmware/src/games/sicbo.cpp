// Sic Bo: Wette waehlen (Klein, Gross, Dreier), "Wuerfeln" antippen, drei Wuerfel rollen. Regeln in sicbo_rules.h.
#include "sicbo.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "common.h"
#include "dieface.h"
#include "sicbo_rules.h"

using namespace theme;

namespace sicbo {
namespace {

constexpr int DIE = 52, DIE_GAP = 18, DIE_Y = 46;
constexpr int DIE_X0 = (320 - DIE_COUNT * DIE - (DIE_COUNT - 1) * DIE_GAP) / 2;
constexpr int PILL_Y = 150, PILL_W = 92, PILL_H = 36, PILL_GAP = 10;
constexpr uint32_t ROLL_MS = 800, STOP_STEP_MS = 120;  // Wuerfel bleiben nacheinander liegen
const char* const NAMES[BETS] = {"Klein", "Groß", "Dreier"};
const char* const INFO[BETS] = {"4–10  ×2", "11–17  ×2", "3 gleiche  ×35"};
const char* const LOG_NAMES[BETS] = {"klein", "gross", "dreier"};

struct State {
  uint32_t stake = 50, roundStake = 0;
  Bet bet = BET_SMALL;
  int roll[DIE_COUNT] = {2, 4, 6};
  bool rolling = false;
  uint8_t landed = 0;  // Bitmaske der Wuerfel, die schon liegen
  uint8_t ticks = 0;
  uint32_t rollStart = 0;
  lv_obj_t* balance = nullptr;
  lv_obj_t* dice[DIE_COUNT] = {};
  lv_obj_t* sum = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* pills[BETS] = {};
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

void refresh() {
  for (int b = 0; b < BETS; b++) {
    bool on = b == st.bet;
    lv_obj_set_style_bg_color(st.pills[b], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(st.pills[b], col(on ? CYAN : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.pills[b], 0), col(on ? TEXT : MUTED), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.pills[b], 1), col(on ? GOLD : MUTED), 0);
  }
  games::setEnabled(st.action, !st.rolling);
  games::stakeBarEnable(st.stakeBar, !st.rolling);
}

void setStatus(const char* text, uint32_t color) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

void showHint() {
  char num[16], buf[32];
  games::credits(num, sizeof num, payout(st.stake, st.bet), true);
  snprintf(buf, sizeof buf, "Gewinn %s", num);
  setStatus(buf, MUTED);
}

void onStake() { showHint(); }

void onBet(lv_event_t* e) {
  if (st.rolling) return;
  sound::play(sound::Click);
  st.bet = (Bet)(uintptr_t)lv_event_get_user_data(e);
  refresh();
  showHint();
}

void finish() {
  st.rolling = false;
  for (int i = 0; i < DIE_COUNT; i++) dieface::rest(st.dice[i], st.roll[i]);
  int a = st.roll[0], b = st.roll[1], c = st.roll[2], sum = a + b + c;
  bool won = wins(st.bet, a, b, c);
  uint32_t win = won ? payout(st.roundStake, st.bet) : 0;
  games::settle(games::SICBO, st.roundStake, win, st.balance);

  char buf[32];
  if (isTriple(a, b, c)) snprintf(buf, sizeof buf, "Dreier – Summe %d", sum);
  else snprintf(buf, sizeof buf, "Summe %d – %s", sum, sum <= 10 ? "Klein" : "Groß");
  lv_label_set_text(st.sum, buf);
  lv_obj_set_style_text_color(st.sum, col(won ? GREEN : RED), 0);
  if (won) {
    char num[16];
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Gewonnen %s", num);
    setStatus(buf, GOLD);
  } else {
    setStatus("Verloren", MUTED);
  }
  for (lv_obj_t* d : st.dice) dieface::setColor(d, won ? GOLD : CYAN);
  Serial.printf("Sic Bo: %s, Wurf %d-%d-%d, Einsatz %lu, Gewinn %lu, Konto %lu\n", LOG_NAMES[st.bet], a, b, c,
                (unsigned long)st.roundStake, (unsigned long)win, (unsigned long)store::balance());
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.rolling) return;
  uint32_t t = millis() - st.rollStart;
  if (t >= ROLL_MS) {
    finish();
    return;
  }
  for (int i = 0; i < DIE_COUNT; i++) {
    if (st.landed >> i & 1) continue;
    if (t >= ROLL_MS - (DIE_COUNT - 1 - i) * STOP_STEP_MS) {
      dieface::rest(st.dice[i], st.roll[i]);
      st.landed |= 1 << i;
      sound::play(sound::Chip);
    } else {
      dieface::tumble(st.dice[i]);
    }
  }
  if (++st.ticks % 2 == 0) sound::play(sound::Tick);
}

void onRoll(lv_event_t*) {
  if (st.rolling) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setStatus("Guthaben reicht nicht", PINK);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.roundStake = st.stake;
  for (int& r : st.roll) r = 1 + (int)games::randomBelow(FACES);
  st.rolling = true;
  st.landed = 0;
  st.rollStart = millis();
  for (lv_obj_t* d : st.dice) dieface::setColor(d, CYAN);
  lv_label_set_text(st.sum, "…");
  lv_obj_set_style_text_color(st.sum, col(TEXT), 0);
  setStatus("", MUTED);
  sound::play(sound::Whoosh);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.rolling) {
    sound::play(sound::Error);
    setStatus("Erst ausrollen lassen", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onDelete(lv_event_t*) {
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.rolling = false;
}

lv_obj_t* pill(lv_obj_t* scr, int x, Bet b) {
  lv_obj_t* p = lv_button_create(scr);
  lv_obj_remove_style_all(p);
  lv_obj_set_pos(p, x, PILL_Y);
  lv_obj_set_size(p, PILL_W, PILL_H);
  lv_obj_set_style_radius(p, 12, 0);
  lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(p, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(p, 1, 0);
  lv_obj_align(label(p, NAMES[b], &font_text14, MUTED), LV_ALIGN_TOP_MID, 0, 2);
  lv_obj_align(label(p, INFO[b], &font_text10, MUTED), LV_ALIGN_BOTTOM_MID, 0, -3);
  lv_obj_add_event_cb(p, onBet, LV_EVENT_CLICKED, (void*)(uintptr_t)b);
  return p;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.balance = header(scr, "Sic Bo", onLeave);
  st.rolling = false;
  lv_obj_add_event_cb(scr, onDelete, LV_EVENT_DELETE, nullptr);

  for (int i = 0; i < DIE_COUNT; i++) {
    st.dice[i] = dieface::create(scr, DIE, st.roll[i], CYAN);
    lv_obj_set_pos(st.dice[i], DIE_X0 + i * (DIE + DIE_GAP), DIE_Y);
  }
  st.sum = label(scr, "Klein, Groß oder Dreier?", &font_bold16, MUTED);
  lv_obj_align(st.sum, LV_ALIGN_TOP_MID, 0, 110);
  st.status = label(scr, "", &font_text12, MUTED);
  lv_obj_align(st.status, LV_ALIGN_TOP_MID, 0, 131);

  for (int b = 0; b < BETS; b++) st.pills[b] = pill(scr, SAFE + b * (PILL_W + PILL_GAP), (Bet)b);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124, onStake);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, CYAN, 320 - SAFE - 144, ROW_H, "Würfeln", &font_bold16, onRoll);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  showHint();
  st.timer = lv_timer_create(tick, 50, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace sicbo
