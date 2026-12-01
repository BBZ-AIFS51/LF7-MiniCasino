// Baccarat: Seite waehlen (Spieler, Bank oder Unentschieden), geben, die dritte Karte folgt festen Regeln.
// Regeln in baccarat_rules.h. Die Hand wird beim Geben ganz gezogen, die Anzeige spielt sie nur nach.
#include "baccarat.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "baccarat_rules.h"
#include "cards.h"
#include "common.h"

using namespace theme;

namespace baccarat {
namespace {

// links Name und Punkte, daneben die Karten (bis x 204), rechts die Wahl der Seite
constexpr int CARD_X = 68, CARD_STEP = 46, MAX_CARDS = 3;
constexpr int ROW_TOP[2] = {46, 118};
constexpr int PILL_X = 214, PILL_W = 94, PILL_H = 32, PILL_Y = 44, PILL_GAP = 4;
constexpr uint32_t TICK_MS = 420;

const char* const SIDE_NAMES[] = {"Spieler", "Bank", "Unentschieden"};
const char* const FACTOR_TEXT[] = {"×2", "×1,95", "×10"};
const uint32_t ACCENT[] = {CYAN, PINK, GOLD};

struct Row {
  cards::Card c[MAX_CARDS] = {};
  uint8_t ranks[MAX_CARDS] = {};
  lv_obj_t* obj[MAX_CARDS] = {};
  uint8_t n = 0, shown = 0;  // gezogen, schon auf dem Tisch
};

struct State {
  cards::Shoe shoe{6};
  uint32_t stake = 50, bet = 0;
  Side side = SIDE_PLAYER;
  bool dealing = false;
  Row row[2];  // 0 Spieler, 1 Bank
  uint8_t order[2 * MAX_CARDS] = {};  // Reihe jeder Karte in Ausgabereihenfolge
  uint8_t orderN = 0, shownN = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* result = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* name[2] = {};
  lv_obj_t* points[2] = {};
  lv_obj_t* pill[3] = {};
  lv_timer_t* timer = nullptr;
} st;

void give(uint8_t r) {
  Row& w = st.row[r];
  cards::Card c = st.shoe.draw();
  w.c[w.n] = c;
  w.ranks[w.n++] = c.rank;
  st.order[st.orderN++] = r;
}

// Die ganze Hand nach den Regeln ziehen
void playHand() {
  st.orderN = st.shownN = 0;
  give(0), give(1), give(0), give(1);
  uint8_t p = total(st.row[0].ranks, 2), b = total(st.row[1].ranks, 2);
  if (isNatural(p) || isNatural(b)) return;
  uint8_t third = NO_THIRD;
  if (playerDraws(p)) {
    give(0);
    third = point(st.row[0].ranks[2]);
  }
  if (bankerDraws(b, third)) give(1);
}

void showPoints(uint8_t r) {
  const Row& w = st.row[r];
  char buf[4] = "";
  if (w.shown) snprintf(buf, sizeof buf, "%u", total(w.ranks, w.shown));
  lv_label_set_text(st.points[r], buf);
}

void markRows(bool player, bool bank) {
  for (uint8_t r = 0; r < 2; r++) {
    bool on = r ? bank : player;
    lv_obj_set_style_text_color(st.name[r], col(on ? GOLD : MUTED), 0);
    lv_obj_set_style_text_color(st.points[r], col(on ? GOLD : TEXT), 0);
  }
}

void setResult(const char* big, uint32_t color, const char* small) {
  lv_label_set_text(st.result, big);
  lv_obj_set_style_text_color(st.result, col(color), 0);
  lv_label_set_text(st.status, small);
}

void refresh() {
  for (int s = 0; s < 3; s++) {
    bool on = s == st.side;
    lv_obj_t* p = st.pill[s];
    lv_obj_set_style_bg_color(p, col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(p, col(on ? ACCENT[s] : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(p, 0), col(on ? TEXT : MUTED), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(p, 1), col(on ? GOLD : MUTED), 0);
    lv_obj_set_style_opa(p, st.dealing && !on ? LV_OPA_40 : LV_OPA_COVER, 0);
  }
  games::setEnabled(st.action, !st.dealing);
  games::stakeBarEnable(st.stakeBar, !st.dealing);
}

void onSide(lv_event_t* e) {
  if (st.dealing) return;
  sound::play(sound::Click);
  st.side = (Side)(uintptr_t)lv_event_get_user_data(e);
  refresh();
}

void resolve() {
  st.dealing = false;
  uint8_t p = total(st.row[0].ranks, st.row[0].n), b = total(st.row[1].ranks, st.row[1].n);
  Side won = winner(p, b);
  uint32_t back = payout(st.side, won, st.bet);
  games::settle(games::BACCARAT, st.bet, back, st.balance);
  markRows(won != SIDE_BANKER, won != SIDE_PLAYER);
  const char* text = won == SIDE_PLAYER ? "Spieler gewinnt" : won == SIDE_BANKER ? "Bank gewinnt" : "Unentschieden";
  char buf[24], num[16];
  if (back > st.bet) {
    games::credits(buf, sizeof buf, back - st.bet, true);
    setResult(buf, GREEN, text);
  } else if (back) {
    setResult("± 0", TEXT, text);
  } else {
    games::credits(num, sizeof num, st.bet);
    snprintf(buf, sizeof buf, "–%s", num);
    setResult(buf, RED, text);
  }
  refresh();
  Serial.printf("Baccarat: Spieler %u, Bank %u, Wette %s, Einsatz %lu, zurueck %lu, Konto %lu\n", p, b,
                SIDE_NAMES[st.side], (unsigned long)st.bet, (unsigned long)back, (unsigned long)store::balance());
}

// Je Takt eine Karte auf den Tisch, danach abrechnen
void tick(lv_timer_t*) {
  if (st.shownN >= st.orderN) {
    lv_timer_pause(st.timer);
    resolve();
    return;
  }
  uint8_t r = st.order[st.shownN++];
  Row& w = st.row[r];
  uint8_t i = w.shown++;
  w.obj[i] = cards::create(st.scr, w.c[i], true);
  cards::slideIn(w.obj[i], CARD_X + i * CARD_STEP, ROW_TOP[r], 330, -70);
  showPoints(r);
  if (i == 2) lv_label_set_text(st.status, r ? "Bank zieht" : "Spieler zieht");
  sound::play(sound::Chip);
}

void clearTable() {
  for (Row& w : st.row) {
    for (uint8_t i = 0; i < w.shown; i++) lv_obj_delete(w.obj[i]);
    w.n = w.shown = 0;
  }
  showPoints(0);
  showPoints(1);
  markRows(false, false);
}

void onDeal(lv_event_t*) {
  if (st.dealing) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  clearTable();
  bool fresh = st.shoe.left() < 52;
  if (fresh) st.shoe.shuffle();
  playHand();
  setResult("", TEXT, fresh ? "Neu gemischt" : "");
  st.dealing = true;
  refresh();
  lv_timer_resume(st.timer);
  lv_timer_reset(st.timer);
  tick(nullptr);  // erste Karte sofort
}

void onLeave(lv_event_t* e) {
  if (st.dealing) {
    sound::play(sound::Error);
    toast("Erst die Hand zu Ende spielen", GOLD);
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

lv_obj_t* makePill(int s) {
  lv_obj_t* b = lv_button_create(st.scr);
  lv_obj_remove_style_all(b);
  lv_obj_set_pos(b, PILL_X, PILL_Y + s * (PILL_H + PILL_GAP));
  lv_obj_set_size(b, PILL_W, PILL_H);
  lv_obj_set_style_radius(b, PILL_H / 2, 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b, col(0x24224A), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_align(label(b, SIDE_NAMES[s], &font_text12, MUTED), LV_ALIGN_CENTER, 0, -6);
  lv_obj_align(label(b, FACTOR_TEXT[s], &font_text10, MUTED), LV_ALIGN_CENTER, 0, 8);
  lv_obj_add_event_cb(b, onSide, LV_EVENT_CLICKED, (void*)(uintptr_t)s);
  return b;
}

lv_obj_t* columnLabel(const lv_font_t* font, int y) {
  lv_obj_t* l = label(st.scr, "", font, TEXT);
  lv_obj_set_width(l, 104);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(l, PILL_X + PILL_W / 2 - 52, y);
  return l;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Baccarat", onLeave);
  st.dealing = false;
  lv_obj_add_event_cb(scr, onDeleted, LV_EVENT_DELETE, nullptr);

  for (uint8_t r = 0; r < 2; r++) {
    st.name[r] = label(scr, r ? "Bank" : "Spieler", &font_text12, MUTED);
    lv_obj_set_pos(st.name[r], SAFE, ROW_TOP[r] + 4);
    st.points[r] = label(scr, "", &font_bold28, TEXT);
    lv_obj_set_pos(st.points[r], SAFE, ROW_TOP[r] + 20);
    // zwei verdeckte Karten bis zum ersten Geben; clearTable raeumt sie mit ab
    Row& w = st.row[r];
    w.n = 0;
    for (w.shown = 0; w.shown < 2; w.shown++) {
      w.obj[w.shown] = cards::create(scr, cards::Card{2, 0}, false);
      lv_obj_set_pos(w.obj[w.shown], CARD_X + w.shown * CARD_STEP, ROW_TOP[r]);
    }
  }
  lv_obj_t* divider = games::box(scr, SAFE, 112, 194, 1);
  lv_obj_set_style_bg_color(divider, col(LINE), 0);
  lv_obj_set_style_bg_opa(divider, LV_OPA_COVER, 0);

  for (int s = 0; s < 3; s++) st.pill[s] = makePill(s);
  st.result = columnLabel(&font_bold16, 152);
  st.status = columnLabel(&font_text10, 173);
  lv_obj_set_style_text_color(st.status, col(MUTED), 0);
  lv_label_set_text(st.status, "Seite wählen");

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Geben", &font_bold16, onDeal);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  st.timer = lv_timer_create(tick, TICK_MS, nullptr);
  lv_timer_pause(st.timer);
  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace baccarat
