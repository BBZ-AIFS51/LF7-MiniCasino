// Hi-Lo: hoeher oder tiefer raten, der Gewinn waechst mit jeder richtigen Antwort. Regeln in hilo_rules.h.
#include "hilo.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "cards.h"
#include "common.h"
#include "hilo_rules.h"

using namespace theme;

namespace hilo {
namespace {

constexpr int BIG_X = 78, BIG_Y = 56, PREV_X = 14, PREV_Y = 68;

struct State {
  uint32_t stake = 50, pot = 0;
  bool playing = false;
  uint8_t streak = 0;
  cards::Card cur{};
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* big = nullptr;
  lv_obj_t* prev = nullptr;
  lv_obj_t* potValue = nullptr;
  lv_obj_t* potHint = nullptr;
  lv_obj_t* btnHigh = nullptr;
  lv_obj_t* btnLow = nullptr;
  lv_obj_t* btnCash = nullptr;
  lv_obj_t* btnStart = nullptr;
  lv_obj_t* highFactor = nullptr;
  lv_obj_t* lowFactor = nullptr;
  lv_obj_t* status = nullptr;
} st;

void factorText(char* out, size_t n, uint16_t permille) {
  if (!permille) snprintf(out, n, "–");
  else snprintf(out, n, "×%u,%02u", permille / 1000, permille % 1000 / 10);
}

void refresh() {
  char buf[24];
  games::credits(buf, sizeof buf, st.pot);
  lv_label_set_text(st.potValue, st.playing ? buf : "–");
  uint16_t hi = factorPermille(st.cur.rank, true), lo = factorPermille(st.cur.rank, false);
  factorText(buf, sizeof buf, st.playing ? hi : 0);
  lv_label_set_text(st.highFactor, buf);
  factorText(buf, sizeof buf, st.playing ? lo : 0);
  lv_label_set_text(st.lowFactor, buf);
  games::setEnabled(st.btnHigh, st.playing && hi);
  games::setEnabled(st.btnLow, st.playing && lo);
  games::setEnabled(st.btnCash, st.playing && st.streak > 0);
  games::setEnabled(st.btnStart, !st.playing);
  games::stakeBarEnable(st.stakeBar, !st.playing);
  updateBalance(st.balance);
}

void showCard(cards::Card c, bool animate) {
  if (st.prev) lv_obj_delete(st.prev);
  st.prev = nullptr;
  if (st.big) {
    lv_obj_delete(st.big);
    if (st.playing) {
      st.prev = cards::create(st.scr, st.cur, true);
      lv_obj_set_pos(st.prev, PREV_X, PREV_Y);
      lv_obj_set_style_opa(st.prev, 150, 0);
    }
  }
  st.big = cards::create(st.scr, c, true, true);
  if (animate) cards::slideIn(st.big, BIG_X, BIG_Y, 330, BIG_Y);
  else lv_obj_set_pos(st.big, BIG_X, BIG_Y);
  st.cur = c;
  sound::play(sound::Chip);
}

void endRound(bool cashed) {
  st.playing = false;
  if (cashed) store::setBalance(store::balance() + st.pot);
  store::roundDone(games::HILO, st.stake, cashed ? st.pot : 0);
  if (cashed) {
    char buf[32], num[16];
    games::credits(num, sizeof num, st.pot - 0, true);
    snprintf(buf, sizeof buf, "Ausgezahlt %s", num);
    lv_label_set_text(st.status, buf);
    sound::play(st.pot >= st.stake * 10 ? sound::BigWin : sound::Win);
  } else {
    lv_label_set_text(st.status, "Falsch geraten");
    sound::play(sound::Lose);
  }
  Serial.printf("Hi-Lo: %s, Serie %u, Topf %lu, Konto %lu\n", cashed ? "ausgezahlt" : "verloren", st.streak,
                (unsigned long)st.pot, (unsigned long)store::balance());
  refresh();
}

void guess(bool higher) {
  if (!st.playing || !factorPermille(st.cur.rank, higher)) return;
  uint16_t f = factorPermille(st.cur.rank, higher);
  cards::Card next = cards::randomCard();
  uint8_t was = st.cur.rank;
  showCard(next, true);
  if (next.rank == was) {
    lv_label_set_text(st.status, "Gleich hoch, zählt nicht");
  } else if (wins(was, next.rank, higher)) {
    st.pot = applyFactor(st.pot, f);
    st.streak++;
    char buf[32];
    snprintf(buf, sizeof buf, "Richtig! Serie %u", st.streak);
    lv_label_set_text(st.status, buf);
  } else {
    endRound(false);
    return;
  }
  refresh();
}

void onHigh(lv_event_t*) { guess(true); }
void onLow(lv_event_t*) { guess(false); }
void onCash(lv_event_t*) {
  if (st.playing && st.streak > 0) endRound(true);
}

void onStart(lv_event_t*) {
  if (st.playing) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  st.pot = st.stake;
  st.streak = 0;
  if (st.prev) {
    lv_obj_delete(st.prev);
    st.prev = nullptr;
  }
  st.playing = false;  // alte Karte nicht nach links schieben
  showCard(cards::randomCard(), true);
  st.playing = true;
  lv_label_set_text(st.status, "Höher oder tiefer?");
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.playing) {
    sound::play(sound::Error);  // erst auszahlen oder verlieren
    lv_label_set_text(st.status, "Erst auszahlen");
    return;
  }
  games::backToHome(e);
}

lv_obj_t* choice(const char* text, uint32_t color, int y, lv_event_cb_t cb, lv_obj_t** factor) {
  lv_obj_t* b = games::textButton(st.scr, color, 92, 44, text, &font_text14, cb);
  lv_obj_set_pos(b, 320 - SAFE - 92, y);
  lv_obj_t* l = lv_obj_get_child(b, 1);  // Kind 0 ist der Neonrahmen
  lv_obj_align(l, LV_ALIGN_CENTER, 0, -7);
  *factor = label(b, "", &font_text12, color);
  lv_obj_align(*factor, LV_ALIGN_CENTER, 0, 10);
  return b;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Hi-Lo", onLeave);
  st.playing = false;
  st.big = st.prev = nullptr;

  // verdeckte Karte, bis gestartet wird
  st.big = cards::create(scr, cards::Card{8, 0}, false, true);
  lv_obj_set_pos(st.big, BIG_X, BIG_Y);

  lv_obj_t* pl = label(scr, "Gewinn", &font_text12, MUTED);
  lv_obj_set_pos(pl, 152, 58);
  st.potValue = label(scr, "–", &font_bold20, GOLD);
  lv_obj_set_pos(st.potValue, 152, 74);
  st.potHint = label(scr, "Ass ist hoch", &font_text10, MUTED);
  lv_obj_set_pos(st.potHint, 152, 102);

  st.btnHigh = choice("Höher", CYAN, 46, onHigh, &st.highFactor);
  st.btnLow = choice("Tiefer", PINK, 96, onLow, &st.lowFactor);
  st.btnCash = games::textButton(scr, GOLD, 92, 34, "Auszahlen", &font_text14, onCash);
  lv_obj_set_pos(st.btnCash, 320 - SAFE - 92, 146);

  st.status = label(scr, "Einsatz wählen und starten", &font_text12, MUTED);
  lv_obj_set_pos(st.status, 14, 158);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.btnStart = games::textButton(scr, PINK, 82, ROW_H, "Start", &font_bold16, onStart);
  lv_obj_set_pos(st.btnStart, 144, ROW_Y);

  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace hilo
