// Video-Poker "Jacks or Better": geben, Karten zum Halten antippen, ziehen. Regeln in poker_rules.h.
// Rechts steht die Auszahltabelle, die Zeile der aktuellen Hand leuchtet auf.
#include "poker.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "cards.h"
#include "common.h"
#include "poker_rules.h"

using namespace theme;

namespace poker {
namespace {

// Karten links, leicht ueberlappend (x 12..220), die Tabelle rechts daneben
constexpr int CARD_X = SAFE, CARD_STEP = 41, CARD_Y = 60, TAG_Y = 46;
constexpr int PAY_X = 224, PAY_Y = 42, PAY_W = 318 - PAY_X, PAY_ROW = 15, PAY_ROWS = H_COUNT - 1;
constexpr uint32_t TICK_MS = 120;

const char* const NAMES[H_COUNT] = {"Nichts",   "Bube oder besser", "Zwei Paare", "Drilling",       "Straße",
                                    "Flush",    "Full House",       "Vierling",   "Straight Flush", "Royal Flush"};

enum Phase : uint8_t { P_IDLE, P_DEALING, P_HOLD, P_DRAWING };

struct State {
  cards::Shoe shoe{1};
  uint32_t stake = 50, bet = 0;
  Phase phase = P_IDLE;
  cards::Card hand[HAND_SIZE] = {};
  bool held[HAND_SIZE] = {};
  uint8_t next = 0;  // naechster Platz, der eine Karte bekommt
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* actionText = nullptr;
  lv_obj_t* result = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* card[HAND_SIZE] = {};
  lv_obj_t* tag[HAND_SIZE] = {};
  lv_obj_t* rowMark = nullptr;
  lv_obj_t* rowName[PAY_ROWS] = {};
  lv_obj_t* rowPay[PAY_ROWS] = {};
  lv_timer_t* timer = nullptr;
} st;

int cardX(int i) { return CARD_X + i * CARD_STEP; }

Hand current() {
  uint8_t r[HAND_SIZE], s[HAND_SIZE];
  for (int i = 0; i < HAND_SIZE; i++) r[i] = st.hand[i].rank, s[i] = st.hand[i].suit;
  return evaluate(r, s);
}

// Zeile der Tabelle hervorheben, H_NONE: keine
void markRow(Hand h, uint32_t color) {
  for (int i = 0; i < PAY_ROWS; i++) {
    bool on = h == H_ROYAL - i;
    lv_obj_set_style_text_color(st.rowName[i], col(on ? color : MUTED), 0);
    lv_obj_set_style_text_color(st.rowPay[i], col(on ? color : TEXT), 0);
  }
  if (h == H_NONE) {
    lv_obj_add_flag(st.rowMark, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_remove_flag(st.rowMark, LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_y(st.rowMark, 2 + (H_ROYAL - h) * PAY_ROW);
  lv_obj_set_style_border_color(st.rowMark, col(color), 0);
}

void setResult(const char* big, uint32_t color, const char* small) {
  lv_label_set_text(st.result, big);
  lv_obj_set_style_text_color(st.result, col(color), 0);
  lv_label_set_text(st.status, small);
}

void refresh() {
  lv_label_set_text(st.actionText, st.phase == P_HOLD ? "Ziehen" : "Geben");
  games::setEnabled(st.action, st.phase == P_IDLE || st.phase == P_HOLD);
  games::stakeBarEnable(st.stakeBar, st.phase == P_IDLE);
  for (int i = 0; i < HAND_SIZE; i++) {
    if (st.held[i]) lv_obj_remove_flag(st.tag[i], LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(st.tag[i], LV_OBJ_FLAG_HIDDEN);
  }
}

void onCard(lv_event_t* e) {
  if (st.phase != P_HOLD) return;
  int i = (int)(uintptr_t)lv_event_get_user_data(e);
  st.held[i] = !st.held[i];
  sound::play(sound::Click);
  refresh();
}

void removeCard(int i) {
  if (st.card[i]) lv_obj_delete(st.card[i]);
  st.card[i] = nullptr;
}

void placeCard(int i, int fromX) {
  removeCard(i);
  lv_obj_t* o = cards::create(st.scr, st.hand[i], true);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(o, onCard, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
  cards::slideIn(o, cardX(i), CARD_Y, fromX, -70);
  st.card[i] = o;
  // rechte Nachbarn wieder nach vorn, damit die Ueberlappung gleich bleibt
  for (int j = i + 1; j < HAND_SIZE; j++)
    if (st.card[j]) lv_obj_move_foreground(st.card[j]);
  sound::play(sound::Chip);
}

void dealt() {
  st.phase = P_HOLD;
  Hand h = current();
  markRow(h, CYAN);
  setResult(h == H_NONE ? "" : NAMES[h], CYAN, "Karten zum Halten antippen");
  refresh();
}

void finish() {
  st.phase = P_IDLE;
  Hand h = current();
  uint32_t back = payout(h, st.bet);
  games::settle(games::POKER, st.bet, back, st.balance);
  markRow(h, GOLD);
  char buf[32], num[16];
  if (back > st.bet) {
    games::credits(num, sizeof num, back - st.bet, true);
    snprintf(buf, sizeof buf, "Gewonnen %s", num);
  } else {
    snprintf(buf, sizeof buf, back ? "Einsatz zurück" : "Leider verloren");
  }
  setResult(NAMES[h], h == H_NONE ? RED : GOLD, buf);
  refresh();
  Serial.printf("Poker: Hand %u (x%u), Einsatz %lu, zurueck %lu, Konto %lu\n", h, PAY[h], (unsigned long)st.bet,
                (unsigned long)back, (unsigned long)store::balance());
}

// Ein Takt legt eine Karte; ist alles gelegt, folgt ein Takt Pause, dann geht es weiter
void tick(lv_timer_t*) {
  if (st.phase == P_DRAWING)
    while (st.next < HAND_SIZE && st.held[st.next]) st.next++;
  if (st.next < HAND_SIZE) {
    int i = st.next++;
    placeCard(i, st.phase == P_DEALING ? 330 : cardX(i));
    return;
  }
  if (st.next++ == HAND_SIZE) return;
  lv_timer_pause(st.timer);
  if (st.phase == P_DEALING) dealt();
  else finish();
}

void startDealing(Phase p) {
  st.phase = p;
  st.next = 0;
  markRow(H_NONE, GOLD);
  setResult("", TEXT, "");
  sound::play(sound::Whoosh);
  refresh();
  lv_timer_resume(st.timer);
  lv_timer_reset(st.timer);
}

void onAction(lv_event_t*) {
  if (st.phase == P_HOLD) {
    // nicht gehaltene Karten abwerfen und aus demselben Deck nachziehen
    for (int i = 0; i < HAND_SIZE; i++) {
      if (st.held[i]) continue;
      st.hand[i] = st.shoe.draw();
      removeCard(i);
    }
    startDealing(P_DRAWING);
    return;
  }
  if (st.phase != P_IDLE) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  st.shoe.shuffle();  // jede Hand mit frisch gemischtem Deck
  for (int i = 0; i < HAND_SIZE; i++) {
    st.hand[i] = st.shoe.draw();
    st.held[i] = false;
    removeCard(i);
  }
  startDealing(P_DEALING);
}

void onLeave(lv_event_t* e) {
  if (st.phase != P_IDLE) {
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

void buildPaytable(lv_obj_t* scr) {
  lv_obj_t* t = games::box(scr, PAY_X, PAY_Y, PAY_W, 4 + PAY_ROWS * PAY_ROW);
  lv_obj_set_style_radius(t, 8, 0);
  lv_obj_set_style_bg_color(t, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(t, 1, 0);
  lv_obj_set_style_border_color(t, col(LINE), 0);
  st.rowMark = games::box(t, 1, 2, PAY_W - 2, PAY_ROW);
  lv_obj_set_style_radius(st.rowMark, 4, 0);
  lv_obj_set_style_bg_color(st.rowMark, col(0x2A2260), 0);
  lv_obj_set_style_bg_opa(st.rowMark, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(st.rowMark, 1, 0);
  for (int i = 0; i < PAY_ROWS; i++) {
    Hand h = (Hand)(H_ROYAL - i);
    int y = 2 + i * PAY_ROW + 1;
    st.rowName[i] = label(t, NAMES[h], &font_text10, MUTED);
    lv_obj_set_pos(st.rowName[i], 4, y);
    char buf[8];
    snprintf(buf, sizeof buf, "%u", PAY[h]);
    st.rowPay[i] = label(t, buf, &font_text10, TEXT);
    lv_obj_set_width(st.rowPay[i], 26);
    lv_obj_set_style_text_align(st.rowPay[i], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(st.rowPay[i], PAY_W - 30, y);
  }
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Poker", onLeave);
  st.phase = P_IDLE;
  lv_obj_add_event_cb(scr, onDeleted, LV_EVENT_DELETE, nullptr);

  // Rueckseiten bis zum ersten Geben, darueber die Halten-Marken
  for (int i = 0; i < HAND_SIZE; i++) {
    st.held[i] = false;
    st.tag[i] = label(scr, "HALTEN", &font_text10, GOLD);
    lv_obj_set_width(st.tag[i], cards::SMALL_W);
    lv_obj_set_style_text_align(st.tag[i], LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(st.tag[i], cardX(i), TAG_Y);
    st.card[i] = cards::create(scr, cards::Card{2, 0}, false);
    lv_obj_set_pos(st.card[i], cardX(i), CARD_Y);
  }
  buildPaytable(scr);
  markRow(H_NONE, GOLD);

  st.result = label(scr, "", &font_bold20, TEXT);
  lv_obj_set_pos(st.result, SAFE, 128);
  st.status = label(scr, "Einsatz wählen und geben", &font_text12, MUTED);
  lv_obj_set_pos(st.status, SAFE, 156);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Geben", &font_bold16, onAction);
  lv_obj_set_pos(st.action, 144, ROW_Y);
  st.actionText = lv_obj_get_child(st.action, 1);  // Kind 0 ist der Neonrahmen

  st.timer = lv_timer_create(tick, TICK_MS, nullptr);
  lv_timer_pause(st.timer);
  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace poker
