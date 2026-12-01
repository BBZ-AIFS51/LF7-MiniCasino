// Rubbellos: "Kaufen" zieht das Ergebnis und legt 9 verdeckte Felder hin. Antippen rubbelt ein Feld frei,
// "Alle aufdecken" den Rest. Abgerechnet wird, wenn das letzte Feld offen ist. Regeln in scratch_rules.h.
#include "scratch.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "scratch_rules.h"

using namespace theme;

namespace scratch {
namespace {

// Los links von x 12 bis 156 und y 42 bis 186, Felder 42 px
constexpr int TX = SAFE, TY = 42, CELL = 42, GAP = 4, PAD = 5, TW = 2 * PAD + 3 * CELL + 2 * GAP;
constexpr int RX = 168, RW = 320 - SAFE - RX;
constexpr uint32_t CELL_BG = 0x16142E, WIN_BG = 0x3A3010, COVER_TOP = 0x5C5A94, COVER_BOTTOM = 0x302E5A;
constexpr uint32_t LOCK_MS = 500;  // Doppeltippen: "Kaufen" deckt nicht gleich auf, "Alle aufdecken" kauft nicht neu

const lv_image_dsc_t* const ICONS[SYM_COUNT] = {&img_sym_seven, &img_sym_gem,    &img_sym_bell,
                                                 &img_sym_star,  &img_sym_clover, &img_sym_cherry};
const char* const NAMES[SYM_COUNT] = {"Sieben", "Diamant", "Glocke", "Stern", "Kleeblatt", "Kirsche"};
const uint32_t SYM_COLORS[SYM_COUNT] = {PINK, CYAN, GOLD, VIOLET, GREEN, RED};

struct HwRng {
  uint32_t operator()(uint32_t n) { return games::randomBelow(n); }
};

struct State {
  uint32_t stake = 20;
  uint8_t field[CELLS] = {};
  bool revealed[CELLS] = {};
  int tier = NO_WIN;
  bool open = false;    // Los gekauft, noch nicht ganz aufgedeckt
  bool bought = false;  // es liegt ein Los (offen oder fertig)
  uint32_t roundStake = 0, lockedUntil = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* cells[CELLS] = {};
  lv_obj_t* icons[CELLS] = {};
  lv_obj_t* covers[CELLS] = {};
  lv_obj_t* status = nullptr;
  lv_obj_t* win = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
} st;

void refresh() {
  lv_label_set_text(lv_obj_get_child(st.action, 1), st.open ? "Alle aufdecken" : "Kaufen");
  games::stakeBarEnable(st.stakeBar, !st.open);
}

void setStatus(const char* text, uint32_t color = MUTED) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

// Feld verdeckt (neues Los) oder offen zeichnen; nach dem Abrechnen leuchtet der Drilling
void paintCell(int i, bool done) {
  bool winner = done && st.tier != NO_WIN && st.field[i] == st.tier;
  lv_obj_set_style_bg_color(st.cells[i], col(winner ? WIN_BG : CELL_BG), 0);
  lv_obj_set_style_border_color(st.cells[i], col(winner ? GOLD : VIOLET), 0);
  lv_obj_set_style_border_opa(st.cells[i], winner ? LV_OPA_COVER : LV_OPA_30, 0);
  lv_obj_set_style_border_width(st.cells[i], winner ? 2 : 1, 0);
  lv_obj_set_style_image_opa(st.icons[i], done && !winner && st.tier != NO_WIN ? 110 : LV_OPA_COVER, 0);
}

void cover(int i) {
  lv_anim_delete(st.covers[i], nullptr);
  lv_obj_set_style_opa(st.covers[i], LV_OPA_COVER, 0);
  lv_obj_remove_flag(st.covers[i], LV_OBJ_FLAG_HIDDEN);
}

void reveal(int i, uint32_t delay) {
  st.revealed[i] = true;
  lv_image_set_src(st.icons[i], ICONS[st.field[i]]);
  lv_obj_remove_flag(st.icons[i], LV_OBJ_FLAG_HIDDEN);
  lv_obj_fade_out(st.covers[i], 180, delay);
}

void finish() {
  st.open = false;
  st.lockedUntil = millis() + LOCK_MS;
  uint32_t win = payout(st.roundStake, st.tier);
  games::settle(games::SCRATCH, st.roundStake, win, st.balance);
  for (int i = 0; i < CELLS; i++) paintCell(i, true);
  char buf[40], num[16];
  if (win) {
    if (FACTOR[st.tier] == 1) snprintf(buf, sizeof buf, "3× %s – Einsatz zurück", NAMES[st.tier]);
    else snprintf(buf, sizeof buf, "3× %s – ×%u", NAMES[st.tier], FACTOR[st.tier]);
    setStatus(buf, TEXT);
    games::credits(num, sizeof num, win, true);
    lv_label_set_text(st.win, num);
    lv_obj_set_style_text_color(st.win, col(win > st.roundStake ? GREEN : TEXT), 0);
  } else {
    setStatus("Leider kein Drilling");
    lv_label_set_text(st.win, "");
  }
  Serial.printf("Rubbellos: Stufe %d, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.tier, (unsigned long)st.roundStake,
                (unsigned long)win, (unsigned long)store::balance());
  refresh();
}

bool allRevealed() {
  for (bool r : st.revealed)
    if (!r) return false;
  return true;
}

void onCell(lv_event_t* e) {
  int i = (int)(uintptr_t)lv_event_get_user_data(e);
  if (!st.open) {
    if (!st.bought) {
      sound::play(sound::Error);
      setStatus("Erst ein Los kaufen", PINK);
    }
    return;
  }
  if (st.revealed[i]) return;
  reveal(i, 0);
  if (allRevealed()) finish();  // finish() spielt den Klang der Abrechnung
  else sound::play(sound::Tick);
}

void buy() {
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setStatus("Guthaben reicht nicht", PINK);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.roundStake = st.stake;
  st.tier = tierFor(games::randomBelow(1000));
  HwRng rng;
  makeField(st.field, st.tier, rng);
  for (int i = 0; i < CELLS; i++) {
    st.revealed[i] = false;
    lv_obj_add_flag(st.icons[i], LV_OBJ_FLAG_HIDDEN);
    cover(i);
    paintCell(i, false);
  }
  st.open = st.bought = true;
  st.lockedUntil = millis() + LOCK_MS;
  setStatus("Felder antippen", TEXT);
  lv_label_set_text(st.win, "");
  sound::play(sound::Whoosh);
  refresh();
}

void onAction(lv_event_t*) {
  if ((int32_t)(millis() - st.lockedUntil) < 0) return;
  if (!st.open) {
    buy();
    return;
  }
  uint32_t delay = 0;
  for (int i = 0; i < CELLS; i++)
    if (!st.revealed[i]) {
      reveal(i, delay);
      delay += 60;
    }
  finish();
}

void onLeave(lv_event_t* e) {
  if (st.open) {
    sound::play(sound::Error);
    setStatus("Erst alles aufdecken", PINK);
    return;
  }
  games::backToHome(e);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Rubbellos", onLeave);
  st.open = st.bought = false;
  st.lockedUntil = millis();

  lv_obj_t* ticket = games::box(scr, TX, TY, TW, TW);
  lv_obj_set_style_radius(ticket, 12, 0);
  lv_obj_set_style_bg_color(ticket, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(ticket, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(ticket, TW, TW, 12, GOLD), 120, 0);
  for (int i = 0; i < CELLS; i++) {
    lv_obj_t* c = lv_button_create(scr);
    lv_obj_remove_style_all(c);
    lv_obj_set_pos(c, TX + PAD + (i % 3) * (CELL + GAP), TY + PAD + (i / 3) * (CELL + GAP));
    lv_obj_set_size(c, CELL, CELL);
    lv_obj_set_style_radius(c, 8, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(c, onCell, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    st.cells[i] = c;

    st.icons[i] = lv_image_create(c);
    lv_image_set_scale(st.icons[i], 224);
    lv_obj_center(st.icons[i]);
    lv_obj_add_flag(st.icons[i], LV_OBJ_FLAG_HIDDEN);

    // Rubbelschicht: silbrig-violetter Verlauf mit Fragezeichen
    lv_obj_t* cv = games::box(c, 0, 0, CELL, CELL);
    lv_obj_set_style_radius(cv, 8, 0);
    lv_obj_set_style_bg_opa(cv, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cv, col(COVER_TOP), 0);
    lv_obj_set_style_bg_grad_color(cv, col(COVER_BOTTOM), 0);
    lv_obj_set_style_bg_grad_dir(cv, LV_GRAD_DIR_VER, 0);
    lv_obj_center(label(cv, "?", &font_bold20, 0xB8B4E8));
    st.covers[i] = cv;
    paintCell(i, false);
  }

  // rechte Spalte: Gewinnplan (drei gleiche) und Ergebnis
  lv_obj_set_pos(label(scr, "Drei gleiche gewinnen", &font_text10, MUTED), RX, 42);
  for (int s = 0; s < SYM_COUNT; s++) {
    int x = RX + (s % 2) * 72, y = 60 + (s / 2) * 24;
    lv_obj_t* im = lv_image_create(scr);
    lv_image_set_src(im, ICONS[s]);
    lv_image_set_scale(im, 104);  // 44 px auf etwa 18 px
    lv_obj_set_pos(im, x - 13, y - 13);
    char buf[8];
    snprintf(buf, sizeof buf, "×%u", FACTOR[s]);
    lv_obj_set_pos(label(scr, buf, &font_bold16, SYM_COLORS[s]), x + 22, y - 1);
  }
  st.status = label(scr, "Los kaufen und freirubbeln", &font_text12, MUTED);
  lv_obj_set_width(st.status, RW);
  lv_label_set_long_mode(st.status, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(st.status, RX, 128);
  st.win = label(scr, "", &font_bold20, GREEN);
  lv_obj_set_pos(st.win, RX, 160);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Kaufen", &font_bold16, onAction);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace scratch
