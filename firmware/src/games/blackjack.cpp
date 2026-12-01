// Blackjack gegen den Dealer mit einem Schuh aus 6 Decks. Regeln in blackjack_rules.h.
#include "blackjack.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "blackjack_rules.h"
#include "cards.h"
#include "common.h"

using namespace theme;

namespace blackjack {
namespace {

// Kartenreihen links, Punktzahl in einer Spalte daneben (BADGE_X), Knoepfe rechts
constexpr int CARD_X = SAFE, DEALER_Y = 44, PLAYER_Y = 118, STEP = 26, MAX_CARDS = 8, BADGE_X = 178;
constexpr int DECK_X = 330, DECK_Y = -70;  // Karten kommen von oben rechts

enum Phase : uint8_t { IDLE, DEALING, PLAYER, DEALER, DONE };
enum Step : uint8_t { S_PLAYER, S_DEALER_UP, S_DEALER_HOLE, S_CHECK, S_REVEAL, S_DEALER_DRAW, S_RESOLVE };

struct Hand {
  cards::Card c[MAX_CARDS];
  lv_obj_t* obj[MAX_CARDS];
  uint8_t n = 0;
  uint8_t ranks[MAX_CARDS];
  HandValue value() const { return handValue(ranks, n); }
};

struct State {
  cards::Shoe shoe{6};
  uint32_t stake = 50, bet = 0;
  Phase phase = IDLE;
  Hand player, dealer;
  bool doubled = false;

  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* dealerValue = nullptr;
  lv_obj_t* playerValue = nullptr;
  lv_obj_t* result = nullptr;
  lv_obj_t* resultSub = nullptr;
  lv_obj_t* btnDeal = nullptr;
  lv_obj_t* btnHit = nullptr;
  lv_obj_t* btnStand = nullptr;
  lv_obj_t* btnDouble = nullptr;
  lv_obj_t* status = nullptr;

  Step queue[16];
  uint8_t qHead = 0, qTail = 0;
  lv_timer_t* timer = nullptr;
} st;

// ---------- Ablaufsteuerung: Schritte nacheinander mit kleiner Pause ----------

void runStep(Step s);

void push(Step s) { st.queue[st.qTail++ % 16] = s; }

void tick(lv_timer_t*) {
  if (st.qHead == st.qTail) {
    lv_timer_pause(st.timer);
    return;
  }
  runStep(st.queue[st.qHead++ % 16]);
}

void startQueue() {
  lv_timer_resume(st.timer);
  lv_timer_reset(st.timer);
}

// ---------- Anzeige ----------

void showValue(lv_obj_t* l, const Hand& h, bool hideHole) {
  if (h.n == 0) {
    lv_label_set_text(l, "");
    return;
  }
  char buf[16];
  if (hideHole) {
    snprintf(buf, sizeof buf, "%u", cardValue(h.ranks[0]));
  } else {
    HandValue v = h.value();
    if (v.soft && v.total < 21) snprintf(buf, sizeof buf, "%u/%u", v.total - 10, v.total);
    else snprintf(buf, sizeof buf, "%u", v.total);
  }
  lv_label_set_text(l, buf);
}

void showButtons() {
  bool playing = st.phase == PLAYER;
  bool idle = st.phase == IDLE || st.phase == DONE;
  lv_obj_t* actions[3] = {st.btnHit, st.btnStand, st.btnDouble};
  for (auto* b : actions) {
    if (playing) lv_obj_remove_flag(b, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(b, LV_OBJ_FLAG_HIDDEN);
  }
  bool canDouble = playing && st.player.n == 2 && store::balance() >= st.bet;
  games::setEnabled(st.btnDouble, canDouble);
  if (idle) lv_obj_remove_flag(st.btnDeal, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(st.btnDeal, LV_OBJ_FLAG_HIDDEN);
  games::stakeBarEnable(st.stakeBar, idle);
}

void setResult(const char* big, uint32_t color, const char* small) {
  lv_label_set_text(st.result, big);
  lv_obj_set_style_text_color(st.result, col(color), 0);
  lv_label_set_text(st.resultSub, small);
}

void dealTo(Hand& h, int y, bool faceUp) {
  cards::Card c = st.shoe.draw();
  uint8_t i = h.n++;
  h.c[i] = c;
  h.ranks[i] = c.rank;
  lv_obj_t* o = cards::create(st.scr, c, faceUp);
  cards::slideIn(o, CARD_X + i * STEP, y, DECK_X, DECK_Y);
  h.obj[i] = o;
  sound::play(sound::Chip);
}

// ---------- Spielablauf ----------

void resolve() {
  HandValue p = st.player.value(), d = st.dealer.value();
  bool pBJ = isBlackjack(st.player.ranks, st.player.n) && !st.doubled;
  bool dBJ = isBlackjack(st.dealer.ranks, st.dealer.n);
  Outcome o;
  const char* text;
  if (p.total > 21) o = LOSE, text = "Überkauft";
  else if (pBJ && dBJ) o = PUSH, text = "Beide Blackjack";
  else if (pBJ) o = BLACKJACK, text = "Blackjack!";
  else if (dBJ) o = LOSE, text = "Dealer Blackjack";
  else if (d.total > 21) o = WIN, text = "Dealer überkauft";
  else if (p.total > d.total) o = WIN, text = "Gewonnen";
  else if (p.total == d.total) o = PUSH, text = "Unentschieden";
  else o = LOSE, text = "Dealer gewinnt";

  uint32_t back = payout(o, st.bet);
  store::setBalance(store::balance() + back);
  store::roundDone(games::BLACKJACK, st.bet, back);
  updateBalance(st.balance);
  char buf[24];
  if (o == LOSE) {
    games::credits(buf, sizeof buf, st.bet);
    char lost[28];
    snprintf(lost, sizeof lost, "–%s", buf);
    setResult(lost, RED, text);
    sound::play(sound::Lose);
  } else if (o == PUSH) {
    setResult("± 0", TEXT, text);
    sound::play(sound::Click);
  } else {
    games::credits(buf, sizeof buf, back - st.bet, true);
    setResult(buf, GREEN, text);
    sound::play(o == BLACKJACK ? sound::BigWin : sound::Win);
  }
  st.phase = DONE;
  lv_label_set_text(st.status, "Nochmal?");
  showButtons();
  Serial.printf("Blackjack: Spieler %u, Dealer %u, Einsatz %lu, zurueck %lu, Konto %lu\n", p.total, d.total,
                (unsigned long)st.bet, (unsigned long)back, (unsigned long)store::balance());
}

void runStep(Step s) {
  switch (s) {
    case S_PLAYER:
      dealTo(st.player, PLAYER_Y, true);
      showValue(st.playerValue, st.player, false);
      break;
    case S_DEALER_UP:
      dealTo(st.dealer, DEALER_Y, true);
      showValue(st.dealerValue, st.dealer, false);
      break;
    case S_DEALER_HOLE:
      dealTo(st.dealer, DEALER_Y, false);
      showValue(st.dealerValue, st.dealer, true);
      break;
    case S_CHECK: {
      // Dealer schaut bei Ass oder Zehnerwert nach Blackjack; Spieler-Blackjack endet sofort
      bool dBJ = isBlackjack(st.dealer.ranks, st.dealer.n);
      bool pBJ = isBlackjack(st.player.ranks, st.player.n);
      if (dBJ || pBJ) {
        push(S_REVEAL);
        push(S_RESOLVE);
      } else {
        st.phase = PLAYER;
        lv_label_set_text(st.status, "Karte oder stehen?");
        showButtons();
      }
      break;
    }
    case S_REVEAL:
      cards::reveal(st.dealer.obj[1], st.dealer.c[1]);
      showValue(st.dealerValue, st.dealer, false);
      sound::play(sound::Whoosh);
      break;
    case S_DEALER_DRAW:
      if (dealerMustDraw(st.dealer.ranks, st.dealer.n) && st.dealer.n < MAX_CARDS) {
        dealTo(st.dealer, DEALER_Y, true);
        showValue(st.dealerValue, st.dealer, false);
        push(S_DEALER_DRAW);
      } else {
        push(S_RESOLVE);
      }
      break;
    case S_RESOLVE:
      resolve();
      break;
  }
}

void clearTable() {
  for (Hand* h : {&st.player, &st.dealer}) {
    for (uint8_t i = 0; i < h->n; i++) lv_obj_delete(h->obj[i]);
    h->n = 0;
  }
  showValue(st.playerValue, st.player, false);
  showValue(st.dealerValue, st.dealer, false);
  setResult("", TEXT, "");
}

void onDeal(lv_event_t*) {
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  clearTable();
  if (st.shoe.left() < 52) {
    st.shoe.shuffle();
    lv_label_set_text(st.status, "Neu gemischt");
  } else {
    lv_label_set_text(st.status, "");
  }
  st.bet = st.stake;
  st.doubled = false;
  store::setBalance(store::balance() - st.bet);
  updateBalance(st.balance);
  st.phase = DEALING;
  showButtons();
  st.qHead = st.qTail = 0;
  push(S_PLAYER);
  push(S_DEALER_UP);
  push(S_PLAYER);
  push(S_DEALER_HOLE);
  push(S_CHECK);
  startQueue();
}

void dealerTurn() {
  st.phase = DEALER;
  showButtons();
  lv_label_set_text(st.status, "Dealer zieht");
  push(S_REVEAL);
  push(S_DEALER_DRAW);
  startQueue();
}

void onHit(lv_event_t*) {
  if (st.phase != PLAYER) return;
  dealTo(st.player, PLAYER_Y, true);
  showValue(st.playerValue, st.player, false);
  HandValue v = st.player.value();
  if (v.total > 21) {
    st.phase = DEALER;
    showButtons();
    push(S_REVEAL);
    push(S_RESOLVE);
    startQueue();
  } else if (v.total == 21 || st.player.n == MAX_CARDS) {
    dealerTurn();
  } else {
    showButtons();
  }
}

void onStand(lv_event_t*) {
  if (st.phase != PLAYER) return;
  sound::play(sound::Click);
  dealerTurn();
}

void onDouble(lv_event_t*) {
  if (st.phase != PLAYER || st.player.n != 2 || store::balance() < st.bet) {
    sound::play(sound::Error);
    return;
  }
  store::setBalance(store::balance() - st.bet);
  st.bet *= 2;
  st.doubled = true;
  updateBalance(st.balance);
  dealTo(st.player, PLAYER_Y, true);
  showValue(st.playerValue, st.player, false);
  if (st.player.value().total > 21) {
    st.phase = DEALER;
    showButtons();
    push(S_REVEAL);
    push(S_RESOLVE);
    startQueue();
  } else {
    dealerTurn();
  }
}

void onLeave(lv_event_t* e) {
  if (st.phase == DEALING || st.phase == PLAYER || st.phase == DEALER) {
    sound::play(sound::Error);  // erst die Runde zu Ende spielen
    return;
  }
  lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

lv_obj_t* valueBadge(int x, int y, const char* title) {
  lv_obj_t* t = label(st.scr, title, &font_text12, MUTED);
  lv_obj_set_pos(t, x, y);
  lv_obj_t* v = label(st.scr, "", &font_bold20, TEXT);
  lv_obj_set_pos(v, x, y + 15);
  return v;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Blackjack", onLeave);
  st.phase = IDLE;
  st.player.n = st.dealer.n = 0;

  st.dealerValue = valueBadge(BADGE_X, DEALER_Y + 12, "Dealer");
  st.playerValue = valueBadge(BADGE_X, PLAYER_Y + 12, "Du");

  st.result = label(scr, "", &font_bold20, TEXT);
  lv_obj_set_width(st.result, 76);
  lv_obj_set_style_text_align(st.result, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(st.result, 232, 44);
  st.resultSub = label(scr, "", &font_text10, MUTED);
  lv_obj_set_width(st.resultSub, 76);
  lv_obj_set_style_text_align(st.resultSub, LV_TEXT_ALIGN_CENTER, 0);
  lv_label_set_long_mode(st.resultSub, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(st.resultSub, 232, 68);

  constexpr int BX = 320 - SAFE - 74;
  st.btnHit = games::textButton(scr, CYAN, 74, 32, "Karte", &font_text14, onHit);
  lv_obj_set_pos(st.btnHit, BX, 104);
  st.btnStand = games::textButton(scr, PINK, 74, 32, "Stehen", &font_text14, onStand);
  lv_obj_set_pos(st.btnStand, BX, 146);
  st.btnDouble = games::textButton(scr, GOLD, 74, ROW_H, "Doppeln", &font_text14, onDouble);
  lv_obj_set_pos(st.btnDouble, BX, ROW_Y);
  st.btnDeal = games::textButton(scr, PINK, 74, 56, "Austeilen", &font_text14, onDeal);
  lv_obj_set_pos(st.btnDeal, BX, 116);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.status = label(scr, "Einsatz wählen", &font_text12, MUTED);
  lv_obj_set_pos(st.status, SAFE + 132, ROW_Y + 8);

  st.timer = lv_timer_create(tick, 420, nullptr);
  lv_timer_pause(st.timer);
  st.qHead = st.qTail = 0;
  showButtons();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace blackjack
