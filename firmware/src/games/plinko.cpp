// Plinko: Kugeln fallen durch 8 Reihen Stifte in 9 Faecher. Mehrere Kugeln duerfen gleichzeitig fallen,
// jede wird einzeln abgerechnet. Regeln und Faktoren in plinko_rules.h.
#include "plinko.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "plinko_rules.h"

using namespace theme;

namespace plinko {
namespace {

// Brett links: Stifte im Abstand DX, Reihen im Abstand DY, Mitte bei CX
constexpr int CX = SAFE + 108, DX = 24, PEG_Y0 = 56, DY = 14, SLOT_Y = 166, SLOT_H = 18;
constexpr int START_Y = 40, MAX_BALLS = 6;
constexpr uint32_t FIRST_MS = 170, ROW_MS = 135, LAST_MS = 190;
constexpr uint32_t FALL_MS = FIRST_MS + (ROWS - 1) * ROW_MS + LAST_MS;
const char* const RISK_NAMES[RISKS] = {"Niedrig", "Mittel", "Hoch"};

struct Ball {
  lv_obj_t* obj = nullptr;
  uint8_t bits = 0, slot = 0, risk = 0;
  int8_t seg = -1;
  uint32_t start = 0, stake = 0;
};

struct State {
  uint32_t stake = 20;
  uint8_t risk = RISK_MID;
  Ball balls[MAX_BALLS];
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* slots[SLOTS] = {};
  lv_obj_t* slotText[SLOTS] = {};
  lv_obj_t* riskBtns[RISKS] = {};
  lv_obj_t* lastWin = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_timer_t* timer = nullptr;
  uint32_t lastTick = 0;
} st;

int activeBalls() {
  int n = 0;
  for (const Ball& b : st.balls) n += b.obj != nullptr;
  return n;
}

// Position nach "rights" Spruengen nach rechts von "done" Stiften
int xAfter(int rights, int done) { return CX + (2 * rights - done) * DX / 2; }

int rightsUntil(uint8_t bits, int n) {
  int r = 0;
  for (int i = 0; i < n; i++) r += (bits >> i) & 1;
  return r;
}

uint32_t slotColor(uint16_t m) { return m >= 100 ? GOLD : m >= 30 ? PINK : m >= 13 ? VIOLET : m >= 10 ? CYAN : LINE; }

void multText(char* out, size_t n, uint16_t m) {
  if (m % 10) snprintf(out, n, "%u,%u", m / 10, m % 10);
  else snprintf(out, n, "%u", m / 10);
}

void paintSlots() {
  for (int k = 0; k < SLOTS; k++) {
    uint16_t m = MULT[st.risk][k];
    uint32_t c = slotColor(m);
    lv_obj_set_style_bg_color(st.slots[k], col(c), 0);
    char buf[8];
    multText(buf, sizeof buf, m);
    lv_label_set_text(st.slotText[k], buf);
    lv_obj_set_style_text_color(st.slotText[k], col(c == LINE ? MUTED : BG0), 0);
  }
  for (int r = 0; r < RISKS; r++) {
    bool on = r == st.risk;
    lv_obj_set_style_bg_color(st.riskBtns[r], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(st.riskBtns[r], col(on ? PINK : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.riskBtns[r], 0), col(on ? TEXT : MUTED), 0);
  }
}

void flash(int k) {
  lv_obj_set_style_translate_y(st.slots[k], 6, 0);  // kurz einsinken, tick() hebt es wieder an
}

void land(Ball& b) {
  uint32_t win = payout(b.stake, b.risk, b.slot);
  if (win) store::setBalance(store::balance() + win);
  store::roundDone(games::PLINKO, b.stake, win);
  updateBalance(st.balance);
  flash(b.slot);
  char buf[24], num[16];
  if (win >= b.stake) {
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "%s", num);
  } else {
    games::credits(buf, sizeof buf, win);
  }
  lv_label_set_text(st.lastWin, buf);
  lv_obj_set_style_text_color(st.lastWin, col(win > b.stake ? GREEN : win == b.stake ? TEXT : MUTED), 0);
  uint16_t m = MULT[b.risk][b.slot];
  sound::play(m >= 100 ? sound::BigWin : win > b.stake ? sound::Win : sound::Chip);
  Serial.printf("Plinko: Fach %u (%u/10), Einsatz %lu, Gewinn %lu, Konto %lu\n", b.slot, m, (unsigned long)b.stake,
                (unsigned long)win, (unsigned long)store::balance());
  lv_obj_delete(b.obj);
  b.obj = nullptr;
}

void tick(lv_timer_t*) {
  uint32_t now = millis();
  for (int k = 0; k < SLOTS; k++) {  // aufgeleuchtete Faecher wieder zuruecksetzen
    int32_t ty = lv_obj_get_style_translate_y(st.slots[k], LV_PART_MAIN);
    if (ty > 0) lv_obj_set_style_translate_y(st.slots[k], ty - 1, 0);
  }
  for (Ball& b : st.balls) {
    if (!b.obj) continue;
    uint32_t t = now - b.start;
    if (t >= FALL_MS) {
      land(b);
      continue;
    }
    // Abschnitt 0: vom Start auf den ersten Stift, dann Stift zu Stift, zuletzt ins Fach
    int seg;
    uint32_t t0, len;
    if (t < FIRST_MS) seg = 0, t0 = 0, len = FIRST_MS;
    else if (t < FIRST_MS + (ROWS - 1) * ROW_MS) seg = 1 + (t - FIRST_MS) / ROW_MS, t0 = FIRST_MS + (seg - 1) * ROW_MS, len = ROW_MS;
    else seg = ROWS, t0 = FIRST_MS + (ROWS - 1) * ROW_MS, len = LAST_MS;
    float f = (t - t0) / (float)len;
    float xs, ys, xe, ye;
    if (seg == 0) {
      xs = CX, ys = START_Y;
    } else {
      xs = xAfter(rightsUntil(b.bits, seg - 1), seg - 1);
      ys = PEG_Y0 + (seg - 1) * DY - 7;
    }
    xe = xAfter(rightsUntil(b.bits, seg), seg);
    ye = seg < ROWS ? PEG_Y0 + seg * DY - 7 : SLOT_Y + 2;
    float x = xs + (xe - xs) * f;
    float y = ys + (ye - ys) * f * f - (seg ? 6.0f * sinf(f * (float)M_PI) : 0);
    lv_obj_set_pos(b.obj, (int)lroundf(x) - 5, (int)lroundf(y) - 5);
    if (seg != b.seg) {
      b.seg = seg;
      if (seg > 0 && now - st.lastTick > 35) {
        sound::play(sound::Tick);
        st.lastTick = now;
      }
    }
  }
}

void onDrop(lv_event_t*) {
  if (st.stake > store::balance()) {
    if (!activeBalls() && games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  Ball* free = nullptr;
  for (Ball& b : st.balls)
    if (!b.obj) {
      free = &b;
      break;
    }
  if (!free) {
    sound::play(sound::Error);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  free->bits = (uint8_t)games::randomBelow(256);
  free->slot = slotFor(free->bits);
  free->risk = st.risk;
  free->stake = st.stake;
  free->start = millis();
  free->seg = -1;
  free->obj = games::box(st.scr, CX - 5, START_Y - 5, 10, 10);
  glow::attach(free->obj, 10, 10, 5, 0xFFFFFF, true);
  lv_label_set_text(st.status, "");
  sound::play(sound::Whoosh);
}

void onRisk(lv_event_t* e) {
  uint8_t r = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (activeBalls()) {
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Erst landen lassen");
    return;
  }
  sound::play(sound::Click);
  st.risk = r;
  paintSlots();
}

void onLeave(lv_event_t* e) {
  if (activeBalls()) {
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Erst landen lassen");
    return;
  }
  lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Plinko", onLeave);
  for (Ball& b : st.balls) b = Ball{};

  // Brett
  lv_obj_t* board = games::box(scr, SAFE - 4, 42, 224, 148);
  lv_obj_set_style_radius(board, 12, 0);
  lv_obj_set_style_bg_color(board, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(board, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(board, 224, 148, 12, VIOLET), 110, 0);
  for (int r = 0; r < ROWS; r++)
    for (int j = 0; j < r + 3; j++) {
      int x = CX + (2 * j - r - 2) * DX / 2, y = PEG_Y0 + r * DY;
      lv_obj_t* p = games::box(scr, x - 3, y - 3, 6, 6);
      lv_obj_set_style_radius(p, 3, 0);
      lv_obj_set_style_bg_color(p, col(TEXT), 0);
      lv_obj_set_style_bg_opa(p, 190, 0);
    }
  for (int k = 0; k < SLOTS; k++) {
    lv_obj_t* s = games::box(scr, CX + (k - 4) * DX - 11, SLOT_Y, 22, SLOT_H);
    lv_obj_set_style_radius(s, 5, 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    st.slots[k] = s;
    st.slotText[k] = label(s, "", &font_text10, BG0);
    lv_obj_center(st.slotText[k]);
  }

  // rechte Spalte: Risiko (die drei Spielarten) und letzter Gewinn
  constexpr int RX = 240, RW = 320 - SAFE - RX;
  lv_obj_set_pos(label(scr, "Risiko", &font_text12, MUTED), RX + 2, 42);
  for (int r = 0; r < RISKS; r++) {
    lv_obj_t* b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, RX, 60 + r * 32);
    lv_obj_set_size(b, RW, 28);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_center(label(b, RISK_NAMES[r], &font_text12, MUTED));
    lv_obj_add_event_cb(b, onRisk, LV_EVENT_CLICKED, (void*)(uintptr_t)r);
    st.riskBtns[r] = b;
  }
  lv_obj_set_pos(label(scr, "Zuletzt", &font_text10, MUTED), RX + 2, 158);
  st.lastWin = label(scr, "–", &font_bold16, MUTED);
  lv_obj_set_pos(st.lastWin, RX + 2, 170);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  lv_obj_t* drop = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Fallen lassen", &font_bold16, onDrop);
  lv_obj_set_pos(drop, 144, ROW_Y);
  st.status = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.status, SAFE, 44);

  paintSlots();
  st.timer = lv_timer_create(tick, 16, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace plinko
