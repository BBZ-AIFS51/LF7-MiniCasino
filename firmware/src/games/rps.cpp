// Schnick: Schere, Stein oder Papier antippen startet die Runde. "Schnick - Schnack - Schnuck", dann zeigen
// beide ihre Hand. "Nochmal" spielt die letzte Hand erneut. Regeln in rps_rules.h.
#include "rps.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "rps_rules.h"

using namespace theme;

namespace rps {
namespace {

constexpr int TILE_W = 120, TILE_H = 52, TILE_Y = 44, TILE_R = 14, BIG = 40, SMALL = 28;
constexpr int BTN_Y = 140, BTN_W = 92, BTN_H = 42, BTN_GAP = 10;
constexpr uint32_t BEAT_MS = 300, COUNT_MS = 3 * BEAT_MS;  // Schnick, Schnack, Schnuck
const char* const NAMES[HANDS] = {"Schere", "Stein", "Papier"};
const char* const WORDS[3] = {"Schnick", "Schnick – Schnack", "Schnick – Schnack – Schnuck"};

struct State {
  uint32_t stake = 50, roundStake = 0;
  Hand player = HAND_ROCK, house = HAND_ROCK;
  int last = -1;  // zuletzt gespielte Hand fuer "Nochmal"
  bool counting = false;
  int beat = -1;
  uint32_t start = 0;
  lv_obj_t* balance = nullptr;
  lv_obj_t* tiles[2] = {};  // 0 Spieler, 1 Casino
  lv_obj_t* tileGlow[2] = {};
  lv_obj_t* tileIcon[2] = {};
  lv_obj_t* tileName[2] = {};
  lv_obj_t* status = nullptr;
  lv_obj_t* detail = nullptr;
  lv_obj_t* hands[HANDS] = {};
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* again = nullptr;
  lv_timer_t* timer = nullptr;
} st;

lv_obj_t* shape(lv_obj_t* parent, int x, int y, int w, int h, int radius, uint32_t color) {
  lv_obj_t* o = games::box(parent, x, y, w, h);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_color(o, col(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  return o;
}

// Hand als einfache Form in einem Feld s x s
void drawHand(lv_obj_t* box, Hand h) {
  lv_obj_clean(box);
  int s = lv_obj_get_style_width(box, LV_PART_MAIN);
  if (h == HAND_ROCK) {  // runder Stein mit Buckel
    shape(box, s / 10, s * 3 / 10, s * 8 / 10, s * 55 / 100, s / 4, MUTED);
    shape(box, s * 3 / 10, s * 18 / 100, s * 45 / 100, s * 35 / 100, LV_RADIUS_CIRCLE, MUTED);
  } else if (h == HAND_PAPER) {  // Blatt mit drei Zeilen
    int w = s * 56 / 100, hh = s * 84 / 100;
    lv_obj_t* sheet = shape(box, (s - w) / 2, s * 8 / 100, w, hh, 2, TEXT);
    for (int i = 0; i < 3; i++) shape(sheet, w * 15 / 100, hh * (25 + 20 * i) / 100, w * 70 / 100, s > 30 ? 3 : 2, 1, LINE);
  } else {  // zwei gekreuzte Klingen, unten zwei Griffe
    int w = s / 10 > 3 ? s / 10 : 3, len = s * 3 / 4, cx = s / 2, cy = s * 42 / 100;
    int dx = len * 34 / 200, dy = len * 47 / 100, ring = s * 3 / 10;
    for (int side = -1; side <= 1; side += 2) {
      lv_obj_t* blade = shape(box, cx - w / 2, cy - len / 2, w, len, w / 2, TEXT);
      lv_obj_set_style_transform_pivot_x(blade, w / 2, 0);
      lv_obj_set_style_transform_pivot_y(blade, len / 2, 0);
      lv_obj_set_style_transform_rotation(blade, -side * 200, 0);  // 20 Grad
      int rx = cx + side * (dx + ring / 4), ry = cy + dy + ring / 4;
      lv_obj_t* grip = games::box(box, rx - ring / 2, ry - ring / 2, ring, ring);
      lv_obj_set_style_radius(grip, LV_RADIUS_CIRCLE, 0);
      lv_obj_set_style_border_width(grip, s > 30 ? 3 : 2, 0);
      lv_obj_set_style_border_color(grip, col(PINK), 0);
    }
  }
}

void setTile(int i, Hand h, const char* name, uint32_t glowColor) {
  drawHand(st.tileIcon[i], h);
  lv_label_set_text(st.tileName[i], name);
  lv_image_set_src(st.tileGlow[i], glow::frame(TILE_W, TILE_H, TILE_R, glowColor));
}

void setText(lv_obj_t* l, const char* text, uint32_t color) {
  lv_label_set_text(l, text);
  lv_obj_set_style_text_color(l, col(color), 0);
}

void refresh() {
  for (lv_obj_t* b : st.hands) games::setEnabled(b, !st.counting);
  games::setEnabled(st.again, !st.counting && st.last >= 0);
  games::stakeBarEnable(st.stakeBar, !st.counting);
}

void finish() {
  st.counting = false;
  for (lv_obj_t* t : st.tiles) lv_obj_set_style_translate_y(t, 0, 0);
  Outcome o = outcome(st.player, st.house);
  uint32_t win = payout(st.roundStake, o);
  games::settle(games::RPS, st.roundStake, win, st.balance);

  uint32_t mine = o == OUT_WIN ? GREEN : o == OUT_LOSS ? RED : CYAN;
  uint32_t theirs = o == OUT_WIN ? RED : o == OUT_LOSS ? GREEN : CYAN;
  setTile(0, st.player, NAMES[st.player], mine);
  setTile(1, st.house, NAMES[st.house], theirs);
  char buf[40], num[16];
  if (o == OUT_DRAW) {
    snprintf(buf, sizeof buf, "Beide %s", NAMES[st.player]);
    setText(st.status, buf, TEXT);
    setText(st.detail, "Unentschieden – Einsatz zurück", MUTED);
  } else {
    Hand winner = o == OUT_WIN ? st.player : st.house, loser = o == OUT_WIN ? st.house : st.player;
    snprintf(buf, sizeof buf, "%s schlägt %s", NAMES[winner], NAMES[loser]);
    setText(st.status, buf, o == OUT_WIN ? GREEN : RED);
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Gewonnen %s", num);
    setText(st.detail, o == OUT_WIN ? buf : "Verloren", o == OUT_WIN ? GOLD : MUTED);
  }
  Serial.printf("Schnick: %s gegen %s, Einsatz %lu, Gewinn %lu, Konto %lu\n", NAMES[st.player], NAMES[st.house],
                (unsigned long)st.roundStake, (unsigned long)win, (unsigned long)store::balance());
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.counting) return;
  uint32_t t = millis() - st.start;
  if (t >= COUNT_MS) {
    finish();
    return;
  }
  int beat = t / BEAT_MS;
  if (beat != st.beat) {
    st.beat = beat;
    setText(st.status, WORDS[beat], TEXT);
    sound::play(sound::Tick);
  }
  // Faeuste wippen: im Takt hoch und wieder runter
  int f = t % BEAT_MS, half = BEAT_MS / 2;
  int up = (f < half ? f : (int)BEAT_MS - f) * 10 / half;
  for (lv_obj_t* tile : st.tiles) lv_obj_set_style_translate_y(tile, -up, 0);
}

void play(Hand h) {
  if (st.counting) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setText(st.detail, "Guthaben reicht nicht", PINK);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.roundStake = st.stake;
  st.player = h;
  st.house = (Hand)games::randomBelow(HANDS);
  st.last = h;
  st.counting = true;
  st.beat = -1;
  st.start = millis();
  setTile(0, HAND_ROCK, "…", VIOLET);
  setTile(1, HAND_ROCK, "…", VIOLET);
  setText(st.detail, "", MUTED);
  sound::play(sound::Whoosh);
  refresh();
}

void onHand(lv_event_t* e) { play((Hand)(uintptr_t)lv_event_get_user_data(e)); }

void onAgain(lv_event_t*) {
  if (st.last >= 0) play((Hand)st.last);
}

void onLeave(lv_event_t* e) {
  if (st.counting) {
    sound::play(sound::Error);
    setText(st.detail, "Erst zu Ende spielen", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onDelete(lv_event_t*) {
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.counting = false;
}

void makeTile(lv_obj_t* scr, int i, int x, const char* caption) {
  lv_obj_t* t = games::box(scr, x, TILE_Y, TILE_W, TILE_H);
  lv_obj_set_style_radius(t, TILE_R, 0);
  lv_obj_set_style_bg_color(t, col(TILE), 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  st.tileGlow[i] = glow::attach(t, TILE_W, TILE_H, TILE_R, VIOLET);
  st.tileIcon[i] = games::box(t, 8, (TILE_H - BIG) / 2, BIG, BIG);
  lv_obj_set_pos(label(t, caption, &font_text10, MUTED), 56, 8);
  st.tileName[i] = label(t, "?", &font_bold16, TEXT);
  lv_obj_set_pos(st.tileName[i], 56, 24);
  st.tiles[i] = t;
}

lv_obj_t* handButton(lv_obj_t* scr, int x, Hand h) {
  lv_obj_t* b = neonButton(scr, VIOLET, BTN_W, BTN_H, 14);
  lv_obj_set_pos(b, x, BTN_Y);
  drawHand(games::box(b, 8, (BTN_H - SMALL) / 2, SMALL, SMALL), h);
  lv_obj_align(label(b, NAMES[h], &font_text14, TEXT), LV_ALIGN_LEFT_MID, 40, 0);
  lv_obj_add_event_cb(b, onHand, LV_EVENT_CLICKED, (void*)(uintptr_t)h);
  return b;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.balance = header(scr, "Schnick", onLeave);
  st.counting = false;
  lv_obj_add_event_cb(scr, onDelete, LV_EVENT_DELETE, nullptr);

  makeTile(scr, 0, 24, "Du");
  makeTile(scr, 1, 320 - 24 - TILE_W, "Casino");
  lv_obj_align(label(scr, "vs", &font_text12, MUTED), LV_ALIGN_TOP_MID, 0, TILE_Y + 18);
  drawHand(st.tileIcon[0], HAND_ROCK);
  drawHand(st.tileIcon[1], HAND_ROCK);

  st.status = label(scr, "Wähle deine Hand", &font_bold16, TEXT);
  lv_obj_align(st.status, LV_ALIGN_TOP_MID, 0, 100);
  st.detail = label(scr, "Sieg ×1,91 – unentschieden: Einsatz zurück", &font_text12, MUTED);
  lv_obj_align(st.detail, LV_ALIGN_TOP_MID, 0, 120);

  for (int h = 0; h < HANDS; h++) st.hands[h] = handButton(scr, SAFE + h * (BTN_W + BTN_GAP), (Hand)h);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.again = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Nochmal", &font_bold16, onAgain);
  lv_obj_set_pos(st.again, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 30, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace rps
