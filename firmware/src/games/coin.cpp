// Muenzwurf: Kopf oder Zahl waehlen und werfen. Nach einem Treffer den ganzen Topf noch einmal setzen
// ("Verdoppeln") oder auszahlen. Regeln in coin_rules.h.
#include "coin.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "coin_rules.h"
#include "common.h"

using namespace theme;

namespace coin {
namespace {

constexpr int COIN_D = 84, COIN_X = 50, COIN_Y = 64, LIFT = 14;  // Muenze links, Mitte bei (92, 106)
constexpr int RX = 184, RW = 320 - SAFE - RX;                    // rechte Spalte
constexpr uint32_t FLIP_MS = 700, RING_C = 0xB88A1A, FACE_C = 0x4A3600;
const char* const SIDE_NAMES[SIDES] = {"Kopf", "Zahl"};
const char* const SIDE_LETTERS[SIDES] = {"K", "Z"};

struct State {
  uint32_t stake = 50, bet = 0, pot = 0;
  uint8_t streak = 0;    // Treffer in Folge in dieser Runde
  bool inRound = false;  // Einsatz abgezogen, Runde noch nicht abgerechnet
  bool flipping = false;
  Side pick = SIDE_HEAD, shown = SIDE_HEAD, result = SIDE_HEAD;
  uint8_t halfTurns = 5, edges = 0;
  uint32_t flipStart = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* coin = nullptr;
  lv_obj_t* face = nullptr;
  lv_obj_t* sideBtns[SIDES] = {};
  lv_obj_t* potValue = nullptr;
  lv_obj_t* streakText = nullptr;
  lv_obj_t* hint = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* cash = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* actionText = nullptr;
  lv_timer_t* timer = nullptr;
} st;

void setStatus(const char* text, uint32_t color) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

void refresh() {
  char buf[32], num[16];
  for (int s = 0; s < SIDES; s++) {
    bool on = s == st.pick;
    lv_obj_set_style_bg_color(st.sideBtns[s], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(st.sideBtns[s], col(on ? CYAN : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.sideBtns[s], 0), col(on ? TEXT : MUTED), 0);
    games::setEnabled(st.sideBtns[s], !st.flipping);
  }
  games::credits(num, sizeof num, st.pot);
  lv_label_set_text(st.potValue, st.inRound ? num : "–");
  snprintf(buf, sizeof buf, "Serie %u", st.streak);
  lv_label_set_text(st.streakText, buf);
  games::credits(num, sizeof num, potAfterWin(st.inRound ? st.pot : st.stake));
  snprintf(buf, sizeof buf, "Bei Treffer %s", num);
  lv_label_set_text(st.hint, buf);

  lv_label_set_text(st.actionText, st.streak ? "Verdoppeln" : "Werfen");
  games::setEnabled(st.action, !st.flipping);
  if (st.streak && !st.flipping) lv_obj_remove_flag(st.cash, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(st.cash, LV_OBJ_FLAG_HIDDEN);
  games::stakeBarEnable(st.stakeBar, !st.inRound);
}

void endRound(uint32_t win) {
  games::settle(games::COIN, st.bet, win, st.balance);
  Serial.printf("Muenzwurf: %s nach %u Treffern, Einsatz %lu, Gewinn %lu, Konto %lu\n",
                win ? "ausgezahlt" : "verloren", st.streak, (unsigned long)st.bet, (unsigned long)win,
                (unsigned long)store::balance());
  st.inRound = false;
  st.streak = 0;
  st.pot = 0;
  refresh();
}

void cashOut() {
  char buf[32], num[16];
  games::credits(num, sizeof num, st.pot, true);
  snprintf(buf, sizeof buf, "Ausgezahlt %s", num);
  setStatus(buf, GREEN);
  endRound(st.pot);
}

void landed() {
  st.flipping = false;
  st.shown = st.result;
  lv_label_set_text(st.face, SIDE_LETTERS[st.result]);
  lv_obj_set_style_transform_scale_x(st.coin, 256, 0);
  lv_obj_set_style_translate_y(st.coin, 0, 0);
  char buf[32];
  if (!wins(st.pick, st.result)) {
    snprintf(buf, sizeof buf, "%s – verloren", SIDE_NAMES[st.result]);
    setStatus(buf, RED);
    endRound(0);
    return;
  }
  st.pot = potAfterWin(st.pot);
  st.streak++;
  if (st.streak >= MAX_FLIPS) {
    cashOut();
    return;
  }
  snprintf(buf, sizeof buf, "%s! Treffer %u", SIDE_NAMES[st.result], st.streak);
  setStatus(buf, GREEN);
  sound::play(sound::Chip);
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.flipping) return;
  uint32_t t = millis() - st.flipStart;
  if (t >= FLIP_MS) {
    landed();
    return;
  }
  float f = t / (float)FLIP_MS;
  float turns = f * st.halfTurns;  // halbe Umdrehungen bisher
  int s = (int)(fabsf(cosf(turns * (float)M_PI)) * 256);
  lv_obj_set_style_transform_scale_x(st.coin, s < 8 ? 8 : s, 0);
  lv_obj_set_style_translate_y(st.coin, -(int)(LIFT * sinf(f * (float)M_PI)), 0);
  // an jeder Kante (Muenze ganz schmal) wechselt die sichtbare Seite
  uint8_t edges = (uint8_t)(turns + 0.5f);
  if (edges != st.edges) {
    st.edges = edges;
    st.shown = (Side)(1 - st.shown);
    lv_label_set_text(st.face, SIDE_LETTERS[st.shown]);
    sound::play(sound::Tick);
  }
}

void onThrow(lv_event_t*) {
  if (st.flipping) return;
  if (!st.inRound) {
    if (st.stake > store::balance()) {
      if (games::refillIfBroke()) return;
      sound::play(sound::Error);
      setStatus("Guthaben reicht nicht", PINK);
      return;
    }
    store::setBalance(store::balance() - st.stake);
    updateBalance(st.balance);
    st.bet = st.pot = st.stake;
    st.streak = 0;
    st.inRound = true;
  }
  st.result = (Side)games::randomBelow(SIDES);
  // gerade Zahl halber Drehungen landet auf der Seite, die oben liegt, ungerade auf der anderen
  st.halfTurns = st.result == st.shown ? 6 : 5;
  st.edges = 0;
  st.flipping = true;
  st.flipStart = millis();
  setStatus("", MUTED);
  sound::play(sound::Whoosh);
  refresh();
}

void onCash(lv_event_t*) {
  if (st.inRound && st.streak && !st.flipping) cashOut();
}

void onPick(lv_event_t* e) {
  if (st.flipping) return;
  sound::play(sound::Click);
  st.pick = (Side)(uintptr_t)lv_event_get_user_data(e);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.inRound) {
    sound::play(sound::Error);
    setStatus(st.flipping ? "Münze fliegt noch" : "Erst auszahlen", PINK);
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

lv_obj_t* sideButton(lv_obj_t* scr, int x, int w, Side s) {
  lv_obj_t* b = lv_button_create(scr);
  lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, x, 56);
  lv_obj_set_size(b, w, 30);
  lv_obj_set_style_radius(b, 15, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_center(label(b, SIDE_NAMES[s], &font_text14, MUTED));
  lv_obj_add_event_cb(b, onPick, LV_EVENT_CLICKED, (void*)(uintptr_t)s);
  return b;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Münzwurf", onLeave);
  lv_obj_add_event_cb(scr, onGone, LV_EVENT_DELETE, nullptr);
  st.inRound = st.flipping = false;
  st.streak = 0;
  st.pot = 0;

  // Muenze: Leuchtscheibe mit Praegerand, kippt beim Wurf um die senkrechte Achse
  st.coin = games::box(scr, COIN_X, COIN_Y, COIN_D, COIN_D);
  lv_obj_set_style_transform_pivot_x(st.coin, LV_PCT(50), 0);
  lv_obj_set_style_transform_pivot_y(st.coin, LV_PCT(50), 0);
  glow::attach(st.coin, COIN_D, COIN_D, COIN_D / 2, GOLD, true);
  lv_obj_t* ring = games::box(st.coin, 9, 9, COIN_D - 18, COIN_D - 18);
  lv_obj_set_style_radius(ring, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_border_width(ring, 2, 0);
  lv_obj_set_style_border_color(ring, col(RING_C), 0);
  st.face = label(st.coin, SIDE_LETTERS[st.shown], &font_bold40, FACE_C);
  lv_obj_center(st.face);

  st.status = label(scr, "Kopf oder Zahl?", &font_text12, MUTED);
  lv_obj_set_width(st.status, 176);
  lv_obj_set_style_text_align(st.status, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(st.status, 4, 162);

  // rechte Spalte: Wahl, Topf, Serie, Auszahlen
  lv_obj_set_pos(label(scr, "Deine Wahl", &font_text10, MUTED), RX + 2, 42);
  const int pw = (RW - 6) / 2;
  st.sideBtns[SIDE_HEAD] = sideButton(scr, RX, pw, SIDE_HEAD);
  st.sideBtns[SIDE_TAIL] = sideButton(scr, RX + RW - pw, pw, SIDE_TAIL);
  lv_obj_set_pos(label(scr, "Topf", &font_text10, MUTED), RX + 2, 94);
  st.streakText = label(scr, "", &font_text10, MUTED);
  lv_obj_set_width(st.streakText, RW - 2);
  lv_obj_set_style_text_align(st.streakText, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_pos(st.streakText, RX, 94);
  st.potValue = label(scr, "–", &font_bold20, GOLD);
  lv_obj_set_pos(st.potValue, RX + 2, 106);
  st.hint = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.hint, RX + 2, 130);
  st.cash = games::textButton(scr, GOLD, RW, 32, "Auszahlen", &font_text14, onCash);
  lv_obj_set_pos(st.cash, RX, 146);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124, refresh);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Werfen", &font_bold16, onThrow);
  lv_obj_set_pos(st.action, 144, ROW_Y);
  st.actionText = lv_obj_get_child(st.action, 1);  // Kind 0 ist der Neonrahmen

  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace coin
