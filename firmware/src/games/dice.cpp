// Wuerfel: Grenze mit dem Regler waehlen, "Unter" oder "Ueber" antippen, wuerfeln. Regeln in dice_rules.h.
// Der Regler zeigt gleich, was gewinnt: gruen ist der Gewinnbereich, rot der Rest.
#include "dice.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "dice_rules.h"

using namespace theme;

namespace dice {
namespace {

constexpr int BAR_X = SAFE, BAR_W = 320 - 2 * SAFE, BAR_Y = 104;
constexpr uint32_t ROLL_MS = 700;
constexpr uint32_t WIN_C = 0x1FA86A, LOSE_C = 0x7A1E3A;

struct State {
  uint32_t stake = 50;
  int target = 50;
  Mode mode = UNDER;
  bool rolling = false;
  int roll = -1;
  uint32_t rollStart = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* number = nullptr;
  lv_obj_t* marker = nullptr;
  lv_obj_t* slider = nullptr;
  lv_obj_t* modeBtns[2] = {};
  lv_obj_t* chance = nullptr;
  lv_obj_t* factor = nullptr;
  lv_obj_t* winHint = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

int xFor(int value) { return BAR_X + value * BAR_W / (FACES - 1); }

void placeMarker(int value) { lv_obj_set_x(st.marker, xFor(value) - 6); }

void refresh() {
  char buf[32];
  // Gewinnbereich gruen: bei "Unter" links vom Knopf (Indikator), bei "Ueber" rechts davon (Hintergrund)
  lv_obj_set_style_bg_color(st.slider, col(st.mode == UNDER ? LOSE_C : WIN_C), LV_PART_MAIN);
  lv_obj_set_style_bg_color(st.slider, col(st.mode == UNDER ? WIN_C : LOSE_C), LV_PART_INDICATOR);
  for (int m = 0; m < 2; m++) {
    bool on = m == st.mode;
    snprintf(buf, sizeof buf, "%s %d", m == UNDER ? "Unter" : "Über", st.target);
    lv_obj_t* l = lv_obj_get_child(st.modeBtns[m], 0);
    lv_label_set_text(l, buf);
    lv_obj_set_style_text_color(l, col(on ? TEXT : MUTED), 0);
    lv_obj_set_style_bg_color(st.modeBtns[m], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(st.modeBtns[m], col(on ? CYAN : LINE), 0);
  }
  snprintf(buf, sizeof buf, "%d %%", winning(st.mode, st.target));
  lv_label_set_text(st.chance, buf);
  uint32_t f = factor100(st.mode, st.target);
  snprintf(buf, sizeof buf, "×%lu,%02lu", (unsigned long)(f / 100), (unsigned long)(f % 100));
  lv_label_set_text(st.factor, buf);
  char num[16];
  games::credits(num, sizeof num, payout(st.stake, st.mode, st.target), true);
  snprintf(buf, sizeof buf, "Gewinn %s", num);
  lv_label_set_text(st.winHint, buf);
  games::setEnabled(st.action, !st.rolling);
  games::stakeBarEnable(st.stakeBar, !st.rolling);
}

void onStake() { refresh(); }

void onSlider(lv_event_t*) {
  int v = lv_slider_get_value(st.slider);
  if (v < MIN_T || v > MAX_T) {
    v = v < MIN_T ? MIN_T : MAX_T;
    lv_slider_set_value(st.slider, v, LV_ANIM_OFF);
  }
  if (v == st.target) return;
  st.target = v;
  refresh();
}

void onMode(lv_event_t* e) {
  if (st.rolling) return;
  sound::play(sound::Click);
  st.mode = (Mode)(uintptr_t)lv_event_get_user_data(e);
  refresh();
}

void finish() {
  st.rolling = false;
  bool won = wins(st.mode, st.target, st.roll);
  uint32_t win = won ? payout(st.stake, st.mode, st.target) : 0;
  if (win) store::setBalance(store::balance() + win);
  store::roundDone(games::DICE, st.stake, win);
  updateBalance(st.balance);
  char buf[8];
  snprintf(buf, sizeof buf, "%02d", st.roll);
  lv_label_set_text(st.number, buf);
  lv_obj_set_style_text_color(st.number, col(won ? GREEN : RED), 0);
  placeMarker(st.roll);
  if (won) {
    char num[16], line[32];
    games::credits(num, sizeof num, win, true);
    snprintf(line, sizeof line, "Gewonnen %s", num);
    lv_label_set_text(st.winHint, line);
  }
  sound::play(won ? (factor100(st.mode, st.target) >= 1000 ? sound::BigWin : sound::Win) : sound::Lose);
  Serial.printf("Wuerfel: %s %d, Wurf %d, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.mode == UNDER ? "unter" : "ueber",
                st.target, st.roll, (unsigned long)st.stake, (unsigned long)win, (unsigned long)store::balance());
  games::setEnabled(st.action, true);
  games::stakeBarEnable(st.stakeBar, true);
  if (!won) {
    // Hinweis wieder auf den moeglichen Gewinn stellen, die Zahl bleibt rot stehen
    char num[16], line[32];
    games::credits(num, sizeof num, payout(st.stake, st.mode, st.target), true);
    snprintf(line, sizeof line, "Gewinn %s", num);
    lv_label_set_text(st.winHint, line);
  }
}

void tick(lv_timer_t*) {
  if (!st.rolling) return;
  uint32_t t = millis() - st.rollStart;
  if (t >= ROLL_MS) {
    finish();
    return;
  }
  int shown = (int)games::randomBelow(FACES);
  char buf[8];
  snprintf(buf, sizeof buf, "%02d", shown);
  lv_label_set_text(st.number, buf);
  placeMarker(shown);
  static uint8_t n = 0;
  if (++n % 2 == 0) sound::play(sound::Tick);  // jedes zweite Mal klackern
}

void onRoll(lv_event_t*) {
  if (st.rolling) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.winHint, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.roll = (int)games::randomBelow(FACES);
  st.rolling = true;
  st.rollStart = millis();
  lv_obj_set_style_text_color(st.number, col(TEXT), 0);
  lv_obj_remove_flag(st.marker, LV_OBJ_FLAG_HIDDEN);
  sound::play(sound::Whoosh);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.rolling) {
    sound::play(sound::Error);
    return;
  }
  lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

lv_obj_t* modeButton(lv_obj_t* scr, int x, Mode m) {
  lv_obj_t* b = lv_button_create(scr);
  lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, x, 140);
  lv_obj_set_size(b, 82, 30);
  lv_obj_set_style_radius(b, 15, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_center(label(b, "", &font_text14, MUTED));
  lv_obj_add_event_cb(b, onMode, LV_EVENT_CLICKED, (void*)(uintptr_t)m);
  return b;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Würfel", onLeave);
  st.rolling = false;

  st.number = label(scr, st.roll < 0 ? "––" : "", &font_bold40, TEXT);
  if (st.roll >= 0) {
    char buf[8];
    snprintf(buf, sizeof buf, "%02d", st.roll);
    lv_label_set_text(st.number, buf);
  }
  lv_obj_align(st.number, LV_ALIGN_TOP_MID, 0, 42);

  st.marker = games::box(scr, 0, 88, 12, 12);
  glow::attach(st.marker, 12, 12, 6, GOLD, true);
  placeMarker(st.roll < 0 ? 50 : st.roll);
  if (st.roll < 0) lv_obj_add_flag(st.marker, LV_OBJ_FLAG_HIDDEN);

  st.slider = lv_slider_create(scr);
  lv_obj_remove_style_all(st.slider);
  lv_obj_set_pos(st.slider, BAR_X, BAR_Y);
  lv_obj_set_size(st.slider, BAR_W, 12);
  lv_obj_set_style_bg_opa(st.slider, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_radius(st.slider, 6, LV_PART_MAIN);
  lv_obj_set_style_bg_opa(st.slider, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_radius(st.slider, 6, LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(st.slider, LV_OPA_COVER, LV_PART_KNOB);
  lv_obj_set_style_bg_color(st.slider, col(TEXT), LV_PART_KNOB);
  lv_obj_set_style_radius(st.slider, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  lv_obj_set_style_pad_all(st.slider, 6, LV_PART_KNOB);
  lv_obj_set_ext_click_area(st.slider, 14);
  lv_slider_set_range(st.slider, 0, FACES - 1);
  lv_slider_set_value(st.slider, st.target, LV_ANIM_OFF);
  lv_obj_add_event_cb(st.slider, onSlider, LV_EVENT_VALUE_CHANGED, nullptr);
  const int ticks[] = {0, 25, 50, 75, 99};
  for (int v : ticks) {
    char buf[4];
    snprintf(buf, sizeof buf, "%d", v);
    lv_obj_t* l = label(scr, buf, &font_text10, MUTED);
    lv_obj_set_width(l, 24);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(l, xFor(v) - 12, BAR_Y + 18);
  }

  st.modeBtns[UNDER] = modeButton(scr, SAFE, UNDER);
  st.modeBtns[OVER] = modeButton(scr, SAFE + 88, OVER);

  constexpr int IX = 196;
  lv_obj_set_pos(label(scr, "Chance", &font_text10, MUTED), IX, 136);
  st.chance = label(scr, "", &font_bold16, CYAN);
  lv_obj_set_pos(st.chance, IX, 148);
  lv_obj_set_pos(label(scr, "Faktor", &font_text10, MUTED), IX + 60, 136);
  st.factor = label(scr, "", &font_bold16, GOLD);
  lv_obj_set_pos(st.factor, IX + 60, 148);
  st.winHint = label(scr, "", &font_text12, MUTED);
  lv_obj_set_pos(st.winHint, SAFE, 174);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124, onStake);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, CYAN, 320 - SAFE - 144, ROW_H, "Würfeln", &font_bold16, onRoll);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 45, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace dice
