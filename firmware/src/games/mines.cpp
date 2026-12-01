// Mines: Diamanten aufdecken, Minen meiden, jederzeit auszahlen. Regeln in mines_rules.h.
#include "mines.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/theme.h"
#include "common.h"
#include "mines_rules.h"

using namespace theme;

namespace mines {
namespace {

constexpr int GRID_X = SAFE + 2, GRID_Y = 44, TILE = 32, GAP = 4;  // Raster endet bei y 220
constexpr uint32_t TILE_BG = 0x1E1C3C, GEM_BG = 0x10343F, MINE_BG = 0x4A1020;

struct State {
  uint32_t stake = 50;
  uint8_t mineIdx = 1;  // 3 Minen
  bool mine[TILES] = {};
  bool open[TILES] = {};
  uint8_t found = 0;
  bool playing = false;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* tiles[TILES] = {};
  lv_obj_t* mineBtns[4] = {};
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* factor = nullptr;
  lv_obj_t* next = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* actionText = nullptr;
  lv_obj_t* status = nullptr;
} st;

uint8_t mineCount() { return MINE_OPTIONS[st.mineIdx]; }

void factorText(char* out, size_t n, uint32_t permille) {
  snprintf(out, n, "×%lu,%02lu", (unsigned long)(permille / 1000), (unsigned long)(permille % 1000 / 10));
}

void refresh() {
  char buf[32];
  uint8_t m = mineCount();
  factorText(buf, sizeof buf, factorPermille(m, st.found));
  lv_label_set_text(st.factor, st.found ? buf : "×1,00");
  if (st.found < TILES - m) {
    char f[16];
    factorText(f, sizeof f, factorPermille(m, st.found + 1));
    snprintf(buf, sizeof buf, "nächstes %s", f);
  } else {
    snprintf(buf, sizeof buf, "alles gefunden");
  }
  lv_label_set_text(st.next, buf);

  if (st.playing && st.found) {
    char num[16];
    games::credits(num, sizeof num, applyFactor(st.stake, factorPermille(m, st.found)));
    snprintf(buf, sizeof buf, "Auszahlen %s", num);
  } else {
    snprintf(buf, sizeof buf, st.playing ? "Feld wählen" : "Start");
  }
  lv_label_set_text(st.actionText, buf);
  games::setEnabled(st.action, !st.playing || st.found > 0);
  games::stakeBarEnable(st.stakeBar, !st.playing);
  for (int i = 0; i < 4; i++) {
    bool on = i == st.mineIdx;
    lv_obj_set_style_bg_color(st.mineBtns[i], col(on ? CYAN : TILE_BG), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(st.mineBtns[i], 0), col(on ? BG0 : TEXT), 0);
    lv_obj_set_style_opa(st.mineBtns[i], st.playing && !on ? LV_OPA_40 : LV_OPA_COVER, 0);
  }
  updateBalance(st.balance);
}

void paintTile(uint8_t i, bool revealAll) {
  lv_obj_t* t = st.tiles[i];
  lv_obj_clean(t);
  bool shown = st.open[i] || revealAll;
  if (!shown) {
    lv_obj_set_style_bg_color(t, col(TILE_BG), 0);
    lv_obj_set_style_opa(t, LV_OPA_COVER, 0);
    return;
  }
  lv_obj_t* im = lv_image_create(t);
  lv_image_set_src(im, st.mine[i] ? &img_bomb_s : &img_gem_s);
  lv_obj_center(im);
  lv_obj_set_style_bg_color(t, col(st.mine[i] ? MINE_BG : GEM_BG), 0);
  lv_obj_set_style_opa(t, st.open[i] ? LV_OPA_COVER : 110, 0);
}

void endRound(bool cashed) {
  st.playing = false;
  for (uint8_t i = 0; i < TILES; i++) paintTile(i, true);
  uint32_t win = cashed ? applyFactor(st.stake, factorPermille(mineCount(), st.found)) : 0;
  if (cashed) store::setBalance(store::balance() + win);
  store::roundDone(games::MINES, st.stake, win);
  if (cashed) {
    char buf[32], num[16];
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Ausgezahlt %s", num);
    lv_label_set_text(st.status, buf);
    sound::play(win >= st.stake * 5 ? sound::BigWin : sound::Win);
    Serial.printf("Mines: %u Diamanten, Gewinn %lu, Konto %lu\n", st.found, (unsigned long)win,
                  (unsigned long)store::balance());
  } else {
    lv_label_set_text(st.status, "Mine erwischt");
    sound::play(sound::Lose);
    Serial.printf("Mines: Mine nach %u Diamanten, Konto %lu\n", st.found, (unsigned long)store::balance());
  }
  refresh();
}

void onTile(lv_event_t* e) {
  uint8_t i = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  if (!st.playing || st.open[i]) return;
  st.open[i] = true;
  paintTile(i, false);
  if (st.mine[i]) {
    endRound(false);
    return;
  }
  st.found++;
  sound::play(sound::Chip);
  char buf[24];
  snprintf(buf, sizeof buf, "%u Diamant%s", st.found, st.found == 1 ? "" : "en");
  lv_label_set_text(st.status, buf);
  if (st.found == TILES - mineCount()) {
    endRound(true);
    return;
  }
  refresh();
}

void onAction(lv_event_t*) {
  if (st.playing) {
    if (st.found) endRound(true);
    return;
  }
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  for (uint8_t i = 0; i < TILES; i++) st.mine[i] = st.open[i] = false;
  // m verschiedene Felder ziehen (Fisher-Yates auf einer Liste der Feldnummern)
  uint8_t idx[TILES];
  for (uint8_t i = 0; i < TILES; i++) idx[i] = i;
  for (uint8_t k = 0; k < mineCount(); k++) {
    uint8_t j = k + games::randomBelow(TILES - k);
    uint8_t t = idx[k];
    idx[k] = idx[j];
    idx[j] = t;
    st.mine[idx[k]] = true;
  }
  st.found = 0;
  st.playing = true;
  for (uint8_t i = 0; i < TILES; i++) paintTile(i, false);
  lv_label_set_text(st.status, "Viel Glück");
  sound::play(sound::Whoosh);
  refresh();
}

void onMines(lv_event_t* e) {
  if (st.playing) return;
  st.mineIdx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  sound::play(sound::Click);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.playing) {
    sound::play(sound::Error);
    lv_label_set_text(st.status, st.found ? "Erst auszahlen" : "Erst ein Feld wählen");
    return;
  }
  games::backToHome(e);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Mines", onLeave);
  st.playing = false;
  st.found = 0;
  for (uint8_t i = 0; i < TILES; i++) st.open[i] = st.mine[i] = false;

  for (uint8_t i = 0; i < TILES; i++) {
    lv_obj_t* t = lv_button_create(scr);
    lv_obj_remove_style_all(t);
    lv_obj_set_pos(t, GRID_X + (i % 5) * (TILE + GAP), GRID_Y + (i / 5) * (TILE + GAP));
    lv_obj_set_size(t, TILE, TILE);
    lv_obj_set_style_radius(t, 7, 0);
    lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(t, col(TILE_BG), 0);
    lv_obj_set_style_bg_color(t, col(0x34306A), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(t, 1, 0);
    lv_obj_set_style_border_color(t, col(VIOLET), 0);
    lv_obj_set_style_border_opa(t, LV_OPA_20, 0);
    lv_obj_add_event_cb(t, onTile, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    st.tiles[i] = t;
  }

  constexpr int PX = 200, PW = 320 - SAFE - PX;
  lv_obj_t* ml = label(scr, "Minen", &font_text12, MUTED);
  lv_obj_set_pos(ml, PX, 42);
  for (int i = 0; i < 4; i++) {
    lv_obj_t* b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, PX + i * 27, 58);
    lv_obj_set_size(b, 24, 24);
    lv_obj_set_style_radius(b, 6, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    char v[4];
    snprintf(v, sizeof v, "%u", MINE_OPTIONS[i]);
    lv_obj_center(label(b, v, &font_text12, TEXT));
    lv_obj_add_event_cb(b, onMines, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    st.mineBtns[i] = b;
  }

  lv_obj_t* fl = label(scr, "Faktor", &font_text12, MUTED);
  lv_obj_set_pos(fl, PX, 90);
  st.factor = label(scr, "×1,00", &font_bold20, GOLD);
  lv_obj_set_pos(st.factor, PX, 104);
  st.next = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.next, PX, 130);

  st.stakeBar = games::stakeBar(scr, &st.stake, PW);
  lv_obj_set_pos(st.stakeBar, PX, 146);

  st.action = games::textButton(scr, PINK, PW, 34, "Start", &font_text14, onAction);
  lv_obj_set_pos(st.action, PX, 186);
  st.actionText = lv_obj_get_child(st.action, 1);

  st.status = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.status, PX, 223);

  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace mines
