// Keno: Zahlen im Raster antippen (1 bis 5), "Ziehen" zieht 10 von 40, eine nach der anderen.
// Rechts steht der Gewinnplan fuer die aktuelle Zahl der Tipps. Regeln in keno_rules.h.
#include "keno.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "common.h"
#include "keno_rules.h"

using namespace theme;

namespace keno {
namespace {

// Raster 8 x 5 von x 12 bis 226 und y 42 bis 175, darunter eine Zeile Status
constexpr int COLS = 8, CELL = 25, GAP = 2, GRID_X = SAFE, GRID_Y = 42;
constexpr int RX = 234, RW = 320 - SAFE - RX, ROWS_SHOWN = 4;
constexpr uint32_t REVEAL_MS = 120;
constexpr uint32_t CELL_BG = 0x1E1C3C, PICK_BG = 0x5A1A48, DRAWN_BG = 0x2A2260;

struct State {
  uint32_t stake = 20;
  bool picked[NUMBERS] = {};
  bool drawn[NUMBERS] = {};
  uint8_t balls[DRAWN] = {};
  int shown = 0, hits = 0, roundPicks = 0;
  bool drawing = false, result = false;  // result: Ziehung steht noch auf dem Raster
  uint32_t roundStake = 0, nextAt = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* cells[NUMBERS] = {};
  lv_obj_t* rowHits[ROWS_SHOWN] = {};
  lv_obj_t* rowPay[ROWS_SHOWN] = {};
  lv_obj_t* hint = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* randomBtn = nullptr;
  lv_obj_t* clearBtn = nullptr;
  lv_timer_t* timer = nullptr;
} st;

int pickCount() {
  int n = 0;
  for (bool p : st.picked) n += p;
  return n;
}

// n verschiedene Zahlen 0..39 (Fisher-Yates auf der Liste 0..39, nur die ersten n Schritte)
void distinct(uint8_t* out, int n) {
  uint8_t idx[NUMBERS];
  for (int i = 0; i < NUMBERS; i++) idx[i] = (uint8_t)i;
  for (int k = 0; k < n; k++) {
    int j = k + (int)games::randomBelow(NUMBERS - k);
    uint8_t t = idx[k];
    idx[k] = idx[j];
    idx[j] = t;
    out[k] = idx[k];
  }
}

void factorText(char* out, size_t n, uint16_t tenths) {
  if (tenths % 10) snprintf(out, n, "×%u,%u", tenths / 10, tenths % 10);
  else snprintf(out, n, "×%u", tenths / 10);
}

void paintCell(int i) {
  bool hit = st.picked[i] && st.drawn[i];
  uint32_t bg = hit ? GOLD : st.picked[i] ? PICK_BG : st.drawn[i] ? DRAWN_BG : CELL_BG;
  uint32_t border = hit ? GOLD : st.picked[i] ? PINK : st.drawn[i] ? CYAN : VIOLET;
  lv_obj_t* c = st.cells[i];
  lv_obj_set_style_bg_color(c, col(bg), 0);
  lv_obj_set_style_border_color(c, col(border), 0);
  lv_obj_set_style_border_opa(c, st.picked[i] || st.drawn[i] ? LV_OPA_COVER : LV_OPA_20, 0);
  lv_obj_set_style_text_color(lv_obj_get_child(c, 0), col(hit ? BG0 : st.picked[i] || st.drawn[i] ? TEXT : MUTED), 0);
}

// Gewinnplan fuer die aktuelle Zahl der Tipps; nach einer Ziehung leuchtet die getroffene Zeile
void refreshTable() {
  int p = pickCount();
  int row = 0;
  for (int h = 1; h <= p && row < ROWS_SHOWN; h++) {
    if (!PAY[p][h]) continue;
    char buf[12];
    snprintf(buf, sizeof buf, "%d", h);
    lv_label_set_text(st.rowHits[row], buf);
    factorText(buf, sizeof buf, PAY[p][h]);
    lv_label_set_text(st.rowPay[row], buf);
    bool lit = st.result && p == st.roundPicks && h == st.hits;
    lv_obj_set_style_text_color(st.rowHits[row], col(lit ? GOLD : TEXT), 0);
    lv_obj_set_style_text_color(st.rowPay[row], col(lit ? GOLD : CYAN), 0);
    row++;
  }
  for (int r = 0; r < ROWS_SHOWN; r++) {
    lv_obj_t* objs[2] = {st.rowHits[r], st.rowPay[r]};
    for (lv_obj_t* o : objs) {
      if (r < row) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
  }
  if (p) lv_obj_add_flag(st.hint, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_remove_flag(st.hint, LV_OBJ_FLAG_HIDDEN);
}

void refresh() {
  refreshTable();
  games::setEnabled(st.action, !st.drawing);
  games::setEnabled(st.randomBtn, !st.drawing);
  games::setEnabled(st.clearBtn, !st.drawing);
  games::stakeBarEnable(st.stakeBar, !st.drawing);
}

void setStatus(const char* text, uint32_t color = MUTED) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

// Alte Ziehung vom Raster nehmen, sobald der Spieler wieder etwas aendert
void clearDraw() {
  if (!st.result) return;
  st.result = false;
  for (int i = 0; i < NUMBERS; i++) {
    st.drawn[i] = false;
    paintCell(i);
  }
}

void onCell(lv_event_t* e) {
  if (st.drawing) return;
  int i = (int)(uintptr_t)lv_event_get_user_data(e);
  clearDraw();
  if (!st.picked[i] && pickCount() >= MAX_PICKS) {
    sound::play(sound::Error);
    setStatus("Höchstens 5 Zahlen", PINK);
    return;
  }
  st.picked[i] = !st.picked[i];
  sound::play(sound::Click);
  paintCell(i);
  setStatus("");
  refresh();
}

void onRandom(lv_event_t*) {
  if (st.drawing) return;
  int n = pickCount() ? pickCount() : MAX_PICKS;  // so viele wie bisher, sonst 5
  clearDraw();
  uint8_t pick[MAX_PICKS];
  distinct(pick, n);
  for (bool& p : st.picked) p = false;
  for (int k = 0; k < n; k++) st.picked[pick[k]] = true;
  for (int i = 0; i < NUMBERS; i++) paintCell(i);
  sound::play(sound::Chip);
  setStatus("");
  refresh();
}

void onClear(lv_event_t*) {
  if (st.drawing) return;
  clearDraw();
  for (int i = 0; i < NUMBERS; i++) {
    st.picked[i] = false;
    paintCell(i);
  }
  sound::play(sound::Whoosh);
  setStatus("");
  refresh();
}

void finish() {
  st.drawing = false;
  st.result = true;
  uint32_t win = payout(st.roundStake, st.roundPicks, st.hits);
  games::settle(games::KENO, st.roundStake, win, st.balance);
  char buf[40], num[16];
  if (win) {
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "%d von %d getroffen – %s", st.hits, st.roundPicks, num);
    setStatus(buf, GREEN);
  } else {
    snprintf(buf, sizeof buf, "%d von %d getroffen – kein Gewinn", st.hits, st.roundPicks);
    setStatus(buf, MUTED);
  }
  Serial.printf("Keno: %d Tipps, %d Treffer, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.roundPicks, st.hits,
                (unsigned long)st.roundStake, (unsigned long)win, (unsigned long)store::balance());
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.drawing || (int32_t)(millis() - st.nextAt) < 0) return;
  st.nextAt += REVEAL_MS;
  int n = st.balls[st.shown++];
  st.drawn[n] = true;
  paintCell(n);
  if (st.picked[n]) st.hits++;
  sound::play(st.picked[n] ? sound::Chip : sound::Tick);
  if (st.shown == DRAWN) {
    finish();
    return;
  }
  char buf[32];
  snprintf(buf, sizeof buf, "Ziehung %d/%d – %d Treffer", st.shown, DRAWN, st.hits);
  setStatus(buf, TEXT);
}

void onDraw(lv_event_t*) {
  if (st.drawing) return;
  int p = pickCount();
  if (!p) {
    sound::play(sound::Error);
    setStatus("Erst 1 bis 5 Zahlen antippen", PINK);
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
  clearDraw();
  distinct(st.balls, DRAWN);
  st.roundStake = st.stake;
  st.roundPicks = p;
  st.shown = st.hits = 0;
  st.drawing = true;
  st.nextAt = millis() + 200;
  sound::play(sound::Whoosh);
  setStatus("Ziehung läuft …", TEXT);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.drawing) {
    sound::play(sound::Error);
    setStatus("Erst die Ziehung abwarten", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onScreenDelete(lv_event_t*) {
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Keno", onLeave);
  st.drawing = st.result = false;
  for (bool& d : st.drawn) d = false;

  for (int i = 0; i < NUMBERS; i++) {
    lv_obj_t* c = lv_button_create(scr);
    lv_obj_remove_style_all(c);
    lv_obj_set_pos(c, GRID_X + (i % COLS) * (CELL + GAP), GRID_Y + (i / COLS) * (CELL + GAP));
    lv_obj_set_size(c, CELL, CELL);
    lv_obj_set_style_radius(c, 5, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_bg_color(c, col(0x34306A), LV_STATE_PRESSED);
    char buf[4];
    snprintf(buf, sizeof buf, "%d", i + 1);
    lv_obj_center(label(c, buf, &font_text12, MUTED));
    lv_obj_add_event_cb(c, onCell, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    st.cells[i] = c;
    paintCell(i);
  }
  st.status = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.status, SAFE, GRID_Y + 5 * (CELL + GAP));

  // rechte Spalte: Gewinnplan, darunter Zufall und Leeren
  lv_obj_set_pos(label(scr, "Treffer", &font_text10, MUTED), RX, 42);
  lv_obj_t* fl = label(scr, "Faktor", &font_text10, MUTED);
  lv_obj_align(fl, LV_ALIGN_TOP_RIGHT, -SAFE, 42);
  for (int r = 0; r < ROWS_SHOWN; r++) {
    st.rowHits[r] = label(scr, "", &font_text12, TEXT);
    lv_obj_set_pos(st.rowHits[r], RX + 8, 56 + r * 14);
    st.rowPay[r] = label(scr, "", &font_text12, CYAN);
    lv_obj_set_width(st.rowPay[r], RW);
    lv_obj_set_style_text_align(st.rowPay[r], LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(st.rowPay[r], RX, 56 + r * 14);
  }
  st.hint = label(scr, "Bis zu 5 Zahlen antippen", &font_text10, MUTED);
  lv_obj_set_width(st.hint, RW);
  lv_label_set_long_mode(st.hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(st.hint, RX, 58);
  st.randomBtn = games::textButton(scr, VIOLET, RW, 28, "Zufall", &font_text12, onRandom);
  lv_obj_set_pos(st.randomBtn, RX, 116);
  st.clearBtn = games::textButton(scr, VIOLET, RW, 28, "Leeren", &font_text12, onClear);
  lv_obj_set_pos(st.clearBtn, RX, 150);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Ziehen", &font_bold16, onDraw);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_obj_add_event_cb(scr, onScreenDelete, LV_EVENT_DELETE, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace keno
