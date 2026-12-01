// Turm: Start druecken, dann von unten nach oben je Etage eine Tuer antippen. Sicher: eine Etage hoeher,
// Falle: alles weg. Ab der ersten Etage kann man auszahlen, oben angekommen wird von selbst ausgezahlt.
// Regeln in tower_rules.h.
#include "tower.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "common.h"
#include "tower_rules.h"

using namespace theme;

namespace tower {
namespace {

// Etagen links, Etage 0 unten. Tueren in DX..DX+DW, Faktoren daneben, Modus rechts.
constexpr int DX = SAFE, DW = 168, GAP = 4, PITCH = 24, DOOR_H = 22, TOP_Y = 42;  // 6 Etagen bis y 186
constexpr int FX = DX + DW + 6, RX = 238, RW = 320 - SAFE - RX;
constexpr int MAX_DOORS = 4;
constexpr uint32_t DOOR_BG = 0x1E1C3C, ACTIVE_BG = 0x2A2260, SAFE_BG = 0x10343F, TRAP_BG = 0x4A1020,
                   HIT_BG = 0x8A1A30;
const char* const MODE_NAMES[MODES] = {"Leicht", "Mittel", "Schwer"};

struct State {
  uint32_t stake = 50, bet = 0;
  Mode mode = MODE_EASY;
  bool playing = false;
  bool revealed = false;  // Runde vorbei: Fallen zeigen
  int level = 0;          // sichere Etagen bisher = aktuelle Etage
  uint8_t trap[FLOORS] = {};
  int8_t chosen[FLOORS] = {};
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* doors[FLOORS][MAX_DOORS] = {};
  lv_obj_t* factors[FLOORS] = {};
  lv_obj_t* glowBar = nullptr;
  lv_obj_t* modeBtns[MODES] = {};
  lv_obj_t* status = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* actionText = nullptr;
} st;

int floorY(int f) { return TOP_Y + (FLOORS - 1 - f) * PITCH; }

void factorText(char* out, size_t n, uint32_t permille) {
  snprintf(out, n, "×%lu,%02lu", (unsigned long)(permille / 1000), (unsigned long)(permille % 1000 / 10));
}

void setStatus(const char* text, uint32_t color) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

// Tueren auf die Anzahl des Modus verteilen
void layoutDoors() {
  int n = DOORS[st.mode], w = (DW - (n - 1) * GAP) / n;
  for (int f = 0; f < FLOORS; f++)
    for (int d = 0; d < MAX_DOORS; d++) {
      lv_obj_t* o = st.doors[f][d];
      if (d >= n) {
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
        continue;
      }
      lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
      lv_obj_set_pos(o, DX + d * (w + GAP), floorY(f));
      lv_obj_set_size(o, w, DOOR_H);
    }
}

void paintDoor(int f, int d) {
  lv_obj_t* o = st.doors[f][d];
  bool picked = st.chosen[f] == d, trap = st.trap[f] == d;
  bool active = st.playing && f == st.level;
  uint32_t bg = DOOR_BG, border = LINE;
  lv_opa_t opa = st.playing || st.revealed ? LV_OPA_50 : LV_OPA_COVER;
  if (st.revealed && trap) bg = picked ? HIT_BG : TRAP_BG, border = RED, opa = LV_OPA_COVER;
  else if (picked) bg = SAFE_BG, border = GREEN, opa = LV_OPA_COVER;
  else if (active) bg = ACTIVE_BG, border = CYAN, opa = LV_OPA_COVER;
  lv_obj_set_style_bg_color(o, col(bg), 0);
  lv_obj_set_style_border_color(o, col(border), 0);
  lv_obj_set_style_opa(o, opa, 0);
  if (active) lv_obj_remove_state(o, LV_STATE_DISABLED);  // nur die aktuelle Etage reagiert
  else lv_obj_add_state(o, LV_STATE_DISABLED);
}

void refresh() {
  char buf[32], num[16];
  int n = DOORS[st.mode];
  for (int f = 0; f < FLOORS; f++) {
    for (int d = 0; d < n; d++) paintDoor(f, d);
    factorText(buf, sizeof buf, factorPermille(st.mode, f + 1));
    lv_label_set_text(st.factors[f], buf);
    bool reached = f < st.level && (st.playing || st.revealed);
    lv_obj_set_style_text_color(st.factors[f], col(reached ? GREEN : st.playing && f == st.level ? GOLD : MUTED), 0);
  }
  if (st.playing) {
    lv_obj_remove_flag(st.glowBar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_y(st.glowBar, floorY(st.level) - 1);
  } else {
    lv_obj_add_flag(st.glowBar, LV_OBJ_FLAG_HIDDEN);
  }
  for (int m = 0; m < MODES; m++) {
    bool on = m == st.mode;
    lv_obj_set_style_bg_color(st.modeBtns[m], col(on ? ACTIVE_BG : TILE), 0);
    lv_obj_set_style_border_color(st.modeBtns[m], col(on ? PINK : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.modeBtns[m], 0), col(on ? TEXT : MUTED), 0);
    lv_obj_set_style_opa(st.modeBtns[m], st.playing && !on ? LV_OPA_40 : LV_OPA_COVER, 0);
  }
  if (st.playing && st.level) {
    games::credits(num, sizeof num, payout(st.bet, st.mode, st.level), true);
    snprintf(buf, sizeof buf, "Auszahlen %s", num);
  } else {
    snprintf(buf, sizeof buf, st.playing ? "Tür wählen" : "Start");
  }
  lv_label_set_text(st.actionText, buf);
  lv_obj_set_style_text_font(st.actionText, strlen(buf) > 17 ? &font_text14 : &font_bold16, 0);
  games::setEnabled(st.action, !st.playing || st.level > 0);
  games::stakeBarEnable(st.stakeBar, !st.playing);
}

void endRound(uint32_t win) {
  st.playing = false;
  st.revealed = true;
  games::settle(games::TOWER, st.bet, win, st.balance);
  char buf[32], num[16];
  if (win) {
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Ausgezahlt %s", num);
    setStatus(buf, GREEN);
  } else {
    setStatus("Falle! Alles weg", RED);
  }
  Serial.printf("Turm: %s, Modus %s, %d Etagen, Einsatz %lu, Gewinn %lu, Konto %lu\n", win ? "ausgezahlt" : "Falle",
                MODE_NAMES[st.mode], st.level, (unsigned long)st.bet, (unsigned long)win,
                (unsigned long)store::balance());
  refresh();
}

void onDoor(lv_event_t* e) {
  int i = (int)(uintptr_t)lv_event_get_user_data(e), f = i / MAX_DOORS, d = i % MAX_DOORS;
  if (!st.playing || f != st.level) return;
  st.chosen[f] = (int8_t)d;
  if (st.trap[f] == d) {
    endRound(0);
    return;
  }
  st.level++;
  if (st.level == FLOORS) {
    endRound(payout(st.bet, st.mode, st.level));  // ganz oben: von selbst auszahlen
    return;
  }
  sound::play(sound::Chip);
  char buf[24];
  snprintf(buf, sizeof buf, "Etage %d von %d", st.level, FLOORS);
  setStatus(buf, TEXT);
  refresh();
}

void onAction(lv_event_t*) {
  if (st.playing) {
    if (st.level) endRound(payout(st.bet, st.mode, st.level));
    return;
  }
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setStatus("Guthaben reicht nicht", PINK);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  for (int f = 0; f < FLOORS; f++) {
    st.trap[f] = (uint8_t)games::randomBelow(DOORS[st.mode]);
    st.chosen[f] = -1;
  }
  st.level = 0;
  st.playing = true;
  st.revealed = false;
  setStatus("Unten eine Tür wählen", MUTED);
  sound::play(sound::Whoosh);
  refresh();
}

void onMode(lv_event_t* e) {
  if (st.playing) return;
  sound::play(sound::Click);
  st.mode = (Mode)(uintptr_t)lv_event_get_user_data(e);
  st.revealed = false;
  st.level = 0;
  for (int f = 0; f < FLOORS; f++) st.chosen[f] = -1;
  layoutDoors();
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.playing) {
    sound::play(sound::Error);
    setStatus(st.level ? "Erst auszahlen" : "Erst eine Tür wählen", PINK);
    return;
  }
  games::backToHome(e);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Turm", onLeave);
  st.playing = st.revealed = false;
  st.level = 0;
  for (int f = 0; f < FLOORS; f++) st.chosen[f] = -1;

  // Leuchtband hinter der aktuellen Etage (liegt unter den Tueren)
  st.glowBar = games::box(scr, DX - 4, 0, FX + 46 - DX, PITCH);
  lv_obj_set_style_radius(st.glowBar, 6, 0);
  lv_obj_set_style_bg_color(st.glowBar, col(VIOLET), 0);
  lv_obj_set_style_bg_opa(st.glowBar, LV_OPA_30, 0);

  for (int f = 0; f < FLOORS; f++) {
    for (int d = 0; d < MAX_DOORS; d++) {
      lv_obj_t* o = lv_button_create(scr);
      lv_obj_remove_style_all(o);
      lv_obj_set_style_radius(o, 4, 0);
      lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
      lv_obj_set_style_border_width(o, 1, 0);
      lv_obj_set_style_bg_color(o, col(0x34306A), LV_STATE_PRESSED);
      lv_obj_add_event_cb(o, onDoor, LV_EVENT_CLICKED, (void*)(uintptr_t)(f * MAX_DOORS + d));
      st.doors[f][d] = o;
    }
    st.factors[f] = label(scr, "", &font_text10, MUTED);
    lv_obj_set_pos(st.factors[f], FX, floorY(f) + 2);
  }

  lv_obj_set_pos(label(scr, "Modus", &font_text10, MUTED), RX + 2, 42);
  for (int m = 0; m < MODES; m++) {
    lv_obj_t* b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, RX, 56 + m * 30);
    lv_obj_set_size(b, RW, 26);
    lv_obj_set_style_radius(b, 13, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_center(label(b, MODE_NAMES[m], &font_text12, MUTED));
    lv_obj_add_event_cb(b, onMode, LV_EVENT_CLICKED, (void*)(uintptr_t)m);
    st.modeBtns[m] = b;
  }
  st.status = label(scr, "Modus wählen, dann Start", &font_text12, MUTED);
  lv_obj_set_width(st.status, 320 - RX - 4);
  lv_label_set_long_mode(st.status, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(st.status, RX + 2, 148);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Start", &font_bold16, onAction);
  lv_obj_set_pos(st.action, 144, ROW_Y);
  st.actionText = lv_obj_get_child(st.action, 1);  // Kind 0 ist der Neonrahmen

  layoutDoors();
  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace tower
