// Krieg: je eine Karte fuer dich und die Bank, verdeckt ausgeteilt und nacheinander umgedreht.
// Die hoehere Karte gewinnt. Regeln in war_rules.h.
#include "war.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "cards.h"
#include "common.h"
#include "war_rules.h"

using namespace theme;

namespace war {
namespace {

// zwei grosse Karten links und rechts, das Ergebnis in der Mitte
constexpr int CARD_XS[2] = {40, 218};
constexpr int CARD_Y = 64, MID_X = 104, MID_W = 112;
constexpr uint32_t TICK_MS = 400;

struct State {
  uint32_t stake = 50, bet = 0;
  bool running = false;
  uint8_t step = 0;
  cards::Card hand[2] = {};  // 0 du, 1 Bank
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* card[2] = {};
  lv_obj_t* name[2] = {};
  lv_obj_t* result = nullptr;
  lv_obj_t* sub = nullptr;
  lv_timer_t* timer = nullptr;
} st;

void setResult(const char* big, uint32_t color, const char* small) {
  lv_label_set_text(st.result, big);
  lv_obj_set_style_text_color(st.result, col(color), 0);
  lv_label_set_text(st.sub, small);
}

void refresh() {
  games::setEnabled(st.action, !st.running);
  games::stakeBarEnable(st.stakeBar, !st.running);
}

void finish() {
  st.running = false;
  Outcome o = outcome(st.hand[0].rank, st.hand[1].rank);
  uint32_t back = payout(o, st.bet);
  games::settle(games::WAR, st.bet, back, st.balance);
  char buf[24], num[16];
  if (o == O_WIN) {
    games::credits(buf, sizeof buf, back - st.bet, true);
    setResult(buf, GREEN, "Gewonnen");
  } else if (o == O_PUSH) {
    setResult("± 0", TEXT, "Gleichstand, Einsatz zurück");
  } else {
    games::credits(num, sizeof num, st.bet);
    snprintf(buf, sizeof buf, "–%s", num);
    setResult(buf, RED, "Die Bank gewinnt");
  }
  // Gewinner leuchtet, die schwaechere Karte tritt zurueck
  for (int i = 0; i < 2; i++) {
    bool winner = o == O_PUSH || (o == O_WIN) == (i == 0);
    lv_obj_set_style_text_color(st.name[i], col(winner ? GOLD : MUTED), 0);
    if (!winner) lv_obj_set_style_opa(st.card[i], 120, 0);
  }
  refresh();
  Serial.printf("Krieg: Du %s, Bank %s, Einsatz %lu, zurueck %lu, Konto %lu\n", cards::rankText(st.hand[0].rank),
                cards::rankText(st.hand[1].rank), (unsigned long)st.bet, (unsigned long)back,
                (unsigned long)store::balance());
}

// Takt 0: deine Karte umdrehen, Takt 1: die der Bank, Takt 2: abrechnen
void tick(lv_timer_t*) {
  if (st.step < 2) {
    cards::reveal(st.card[st.step], st.hand[st.step]);
    sound::play(sound::Whoosh);
    st.step++;
    return;
  }
  lv_timer_pause(st.timer);
  finish();
}

void dealBacks(bool animate) {
  for (int i = 0; i < 2; i++) {
    if (st.card[i]) lv_obj_delete(st.card[i]);
    st.card[i] = cards::create(st.scr, cards::Card{2, 0}, false, true);
    if (animate) cards::slideIn(st.card[i], CARD_XS[i], CARD_Y, CARD_XS[i], -100, i * 80);
    else lv_obj_set_pos(st.card[i], CARD_XS[i], CARD_Y);
    lv_obj_set_style_text_color(st.name[i], col(TEXT), 0);
  }
}

void onDraw(lv_event_t*) {
  if (st.running) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.sub, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  st.hand[0] = cards::randomCard();
  st.hand[1] = cards::randomCard();
  dealBacks(true);
  setResult("", TEXT, "");
  sound::play(sound::Chip);
  st.running = true;
  st.step = 0;
  refresh();
  lv_timer_resume(st.timer);
  lv_timer_reset(st.timer);
}

void onLeave(lv_event_t* e) {
  if (st.running) {
    sound::play(sound::Error);
    toast("Erst die Runde zu Ende spielen", GOLD);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

// Bildschirm wird geloescht (auch beim Wechsel zum Nachschub): Zeitgeber mit abbauen
void onDeleted(lv_event_t* e) {
  if (lv_event_get_current_target(e) != st.scr) return;
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.scr = nullptr;
}

lv_obj_t* centered(const char* text, const lv_font_t* font, uint32_t color, int x, int w, int y) {
  lv_obj_t* l = label(st.scr, text, font, color);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(l, x, y);
  return l;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Krieg", onLeave);
  st.running = false;
  lv_obj_add_event_cb(scr, onDeleted, LV_EVENT_DELETE, nullptr);

  for (int i = 0; i < 2; i++) {
    st.name[i] = centered(i ? "Bank" : "Du", &font_text14, TEXT, CARD_XS[i], cards::LARGE_W, 44);
    st.card[i] = nullptr;
  }
  dealBacks(false);

  st.result = centered("×1,94", &font_bold28, GOLD, MID_X, MID_W, 80);
  st.sub = centered("Höhere Karte gewinnt", &font_text12, MUTED, MID_X, MID_W, 118);
  lv_label_set_long_mode(st.sub, LV_LABEL_LONG_WRAP);
  centered("Ass ist hoch  ·  Gleichstand: Einsatz zurück", &font_text10, MUTED, SAFE, 320 - 2 * SAFE, 164);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, CYAN, 320 - SAFE - 144, ROW_H, "Ziehen", &font_bold16, onDraw);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  st.timer = lv_timer_create(tick, TICK_MS, nullptr);
  lv_timer_pause(st.timer);
  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace war
