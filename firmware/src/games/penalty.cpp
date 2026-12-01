// Elfmeter: links, Mitte oder rechts ins Tor tippen schiesst. Der Torwart springt zufaellig. Nach einem Tor
// schiesst ein weiterer Tipp ins Tor mit dem ganzen Topf, "Auszahlen" nimmt ihn. Regeln in penalty_rules.h.
#include "penalty.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "penalty_rules.h"

using namespace theme;

namespace penalty {
namespace {

// Tor: Pfosten bei GOAL_L und GOAL_R, Latte bei BAR_Y, Torlinie bei LINE_Y
constexpr int GOAL_L = 24, GOAL_R = 296, BAR_Y = 46, LINE_Y = 122, POST = 4;
constexpr int ZONE_X0 = 30, ZONE_W = 84, ZONE_GAP = 4, ZONE_Y = 52, ZONE_H = 66;
// Torwart: Rahmen mit Platz fuer den Leuchtschein, Koerper unten auf der Torlinie
constexpr int KEEP_W = 64, KEEP_H = 72, BODY_W = 40, BODY_H = 34, BODY_Y = 22;
constexpr int KEEP_X = 160 - KEEP_W / 2, KEEP_Y = LINE_Y - BODY_Y - BODY_H;
constexpr int BALL = 14, SPOT_X = 160, SPOT_Y = 140, GOAL_Y = 72;
constexpr uint32_t SHOT_MS = 600, DIVE_FROM = 80, DIVE_MS = 400;
const char* const ZONE_NAMES[ZONES] = {"links", "Mitte", "rechts"};

struct State {
  uint32_t stake = 50, roundStake = 0, pot = 0;
  uint8_t goals = 0;
  bool inRound = false;  // Einsatz gesetzt, Topf noch offen
  bool shooting = false;
  Zone shot = ZONE_MID, dive = ZONE_MID;
  uint32_t start = 0;
  lv_obj_t* balance = nullptr;
  lv_obj_t* keeper = nullptr;
  lv_obj_t* ball = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* detail = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* cash = nullptr;
  lv_timer_t* timer = nullptr;
} st;

int zoneCenter(Zone z) { return ZONE_X0 + z * (ZONE_W + ZONE_GAP) + ZONE_W / 2; }

void setText(lv_obj_t* l, const char* text, uint32_t color) {
  lv_label_set_text(l, text);
  lv_obj_set_style_text_color(l, col(color), 0);
}

void refresh() {
  games::setEnabled(st.cash, st.inRound && st.goals > 0 && !st.shooting);
  games::stakeBarEnable(st.stakeBar, !st.inRound && !st.shooting);
}

// f von 0 bis 1: Torwart springt in Ecke z (Mitte: hoch), Ball fliegt zum Ziel
void placeKeeper(Zone z, float f) {
  int side = (int)z - ZONE_MID;
  lv_obj_set_style_translate_x(st.keeper, (int)(side * (ZONE_W + ZONE_GAP) * f), 0);
  lv_obj_set_style_translate_y(st.keeper, (int)((side ? 8 : -12) * f), 0);
  lv_obj_set_style_transform_rotation(st.keeper, (int)(side * 350 * f), 0);
}

void placeBall(float f) {
  bool saved = !goal(st.shot, st.dive);
  int tx = zoneCenter(st.shot);
  int ty = !saved ? GOAL_Y : KEEP_Y + BODY_Y + BODY_H / 2 + (st.shot == ZONE_MID ? -12 : 8);
  float e = 1 - (1 - f) * (1 - f);  // schnell los, dann langsamer
  int x = SPOT_X + (int)((tx - SPOT_X) * f), y = SPOT_Y + (int)((ty - SPOT_Y) * e);
  lv_obj_set_pos(st.ball, x - BALL / 2, y - BALL / 2);
  lv_obj_set_style_transform_scale(st.ball, 256 - (int)(80 * f), 0);  // fliegt weg, wird kleiner
}

void endRound(uint32_t win) {
  st.inRound = false;
  games::settle(games::PENALTY, st.roundStake, win, st.balance);
  Serial.printf("Elfmeter: %u Tore, %s, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.goals,
                win ? "ausgezahlt" : "gehalten", (unsigned long)st.roundStake, (unsigned long)win,
                (unsigned long)store::balance());
}

void cashOut() {
  char num[16], buf[48];
  games::credits(num, sizeof num, st.pot, true);
  snprintf(buf, sizeof buf, "%s nach %u %s", num, st.goals, st.goals == 1 ? "Tor" : "Toren");
  setText(st.status, "Ausgezahlt", GOLD);
  setText(st.detail, buf, MUTED);
  endRound(st.pot);
}

void finish() {
  st.shooting = false;
  placeKeeper(st.dive, 1);
  placeBall(1);
  if (goal(st.shot, st.dive)) {
    st.pot = applyFactor(st.pot);
    st.goals++;
    if (st.goals >= MAX_GOALS) {
      cashOut();
    } else {
      char num[16], buf[64];
      games::credits(num, sizeof num, st.pot);
      snprintf(buf, sizeof buf, "Topf %s – weiter schießen oder auszahlen", num);
      setText(st.status, "Tor!", GREEN);
      setText(st.detail, buf, TEXT);
      sound::play(sound::Win);
    }
  } else {
    setText(st.status, "Gehalten", RED);
    setText(st.detail, st.goals ? "Topf verloren" : "Verloren", MUTED);
    endRound(0);
  }
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.shooting) return;
  uint32_t t = millis() - st.start;
  if (t >= SHOT_MS) {
    finish();
    return;
  }
  placeBall(t / (float)SHOT_MS);
  float k = t < DIVE_FROM ? 0 : (t - DIVE_FROM) / (float)DIVE_MS;
  if (k > 1) k = 1;
  placeKeeper(st.dive, 1 - (1 - k) * (1 - k));
}

void onZone(lv_event_t* e) {
  if (st.shooting) return;
  if (!st.inRound) {
    if (st.stake > store::balance()) {
      if (games::refillIfBroke()) return;
      sound::play(sound::Error);
      setText(st.detail, "Guthaben reicht nicht", PINK);
      return;
    }
    store::setBalance(store::balance() - st.stake);
    updateBalance(st.balance);
    st.roundStake = st.pot = st.stake;
    st.goals = 0;
    st.inRound = true;
  }
  st.shot = (Zone)(uintptr_t)lv_event_get_user_data(e);
  st.dive = (Zone)games::randomBelow(ZONES);
  st.shooting = true;
  st.start = millis();
  placeKeeper(ZONE_MID, 0);
  placeBall(0);
  setText(st.status, "…", TEXT);
  setText(st.detail, "", MUTED);
  sound::play(sound::Whoosh);
  refresh();
}

void onCash(lv_event_t*) {
  if (!st.inRound || st.shooting || !st.goals) return;
  cashOut();
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.shooting || st.inRound) {
    sound::play(sound::Error);
    setText(st.detail, st.shooting ? "Schuss läuft noch" : "Erst auszahlen", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onDelete(lv_event_t*) {
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.shooting = st.inRound = false;
}

// Leuchtende Linie (Pfosten oder Latte)
void neonBar(lv_obj_t* scr, int x, int y, int w, int h) {
  lv_obj_t* b = games::box(scr, x, y, w, h);
  glow::attach(b, w, h, 2, CYAN, true);
}

void drawGoal(lv_obj_t* scr) {
  lv_obj_t* ground = games::box(scr, 8, LINE_Y, 320 - 16, 2);
  lv_obj_set_style_bg_color(ground, col(LINE), 0);
  lv_obj_set_style_bg_opa(ground, LV_OPA_COVER, 0);
  // Netz: duenne Linien hinter den Zielfeldern
  for (int x = GOAL_L + 20; x < GOAL_R - 8; x += 22) {
    lv_obj_t* l = games::box(scr, x, BAR_Y + POST, 1, LINE_Y - BAR_Y - POST);
    lv_obj_set_style_bg_color(l, col(LINE), 0);
    lv_obj_set_style_bg_opa(l, 140, 0);
  }
  for (int y = BAR_Y + 20; y < LINE_Y - 8; y += 19) {
    lv_obj_t* l = games::box(scr, GOAL_L + POST, y, GOAL_R - GOAL_L - 2 * POST, 1);
    lv_obj_set_style_bg_color(l, col(LINE), 0);
    lv_obj_set_style_bg_opa(l, 140, 0);
  }
  neonBar(scr, GOAL_L, BAR_Y, GOAL_R - GOAL_L, POST);
  neonBar(scr, GOAL_L, BAR_Y, POST, LINE_Y - BAR_Y);
  neonBar(scr, GOAL_R - POST, BAR_Y, POST, LINE_Y - BAR_Y);

  for (int z = 0; z < ZONES; z++) {
    lv_obj_t* b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, ZONE_X0 + z * (ZONE_W + ZONE_GAP), ZONE_Y);
    lv_obj_set_size(b, ZONE_W, ZONE_H);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, col(VIOLET), 0);
    lv_obj_set_style_border_opa(b, 110, 0);
    lv_obj_set_style_bg_color(b, col(CYAN), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, 60, LV_STATE_PRESSED);
    lv_obj_align(label(b, ZONE_NAMES[z], &font_text10, MUTED), LV_ALIGN_TOP_MID, 0, 3);
    lv_obj_add_event_cb(b, onZone, LV_EVENT_CLICKED, (void*)(uintptr_t)z);
  }
}

void drawKeeper(lv_obj_t* scr) {
  st.keeper = games::box(scr, KEEP_X, KEEP_Y, KEEP_W, KEEP_H);
  lv_obj_set_style_transform_pivot_x(st.keeper, KEEP_W / 2, 0);
  lv_obj_set_style_transform_pivot_y(st.keeper, BODY_Y + BODY_H / 2, 0);
  lv_obj_t* head = games::box(st.keeper, (KEEP_W - 16) / 2, BODY_Y - 18, 16, 16);
  lv_obj_set_style_radius(head, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(head, col(TEXT), 0);
  lv_obj_set_style_bg_opa(head, LV_OPA_COVER, 0);
  lv_obj_t* body = games::box(st.keeper, (KEEP_W - BODY_W) / 2, BODY_Y, BODY_W, BODY_H);
  lv_obj_set_style_radius(body, 10, 0);
  lv_obj_set_style_bg_color(body, col(0x2A2260), 0);
  lv_obj_set_style_bg_opa(body, LV_OPA_COVER, 0);
  glow::attach(body, BODY_W, BODY_H, 10, PINK);
  for (int side = 0; side < 2; side++) {  // Handschuhe
    lv_obj_t* g = games::box(st.keeper, side ? KEEP_W - 14 : 4, BODY_Y + 4, 10, 10);
    lv_obj_set_style_radius(g, 4, 0);
    lv_obj_set_style_bg_color(g, col(GOLD), 0);
    lv_obj_set_style_bg_opa(g, LV_OPA_COVER, 0);
  }
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.balance = header(scr, "Elfmeter", onLeave);
  st.shooting = st.inRound = false;
  lv_obj_add_event_cb(scr, onDelete, LV_EVENT_DELETE, nullptr);

  drawGoal(scr);
  drawKeeper(scr);
  lv_obj_t* spot = games::box(scr, SPOT_X - 3, SPOT_Y - 3, 6, 6);
  lv_obj_set_style_radius(spot, 3, 0);
  lv_obj_set_style_bg_color(spot, col(LINE), 0);
  lv_obj_set_style_bg_opa(spot, LV_OPA_COVER, 0);
  st.ball = games::box(scr, 0, 0, BALL, BALL);
  lv_obj_set_style_transform_pivot_x(st.ball, BALL / 2, 0);
  lv_obj_set_style_transform_pivot_y(st.ball, BALL / 2, 0);
  glow::attach(st.ball, BALL, BALL, BALL / 2, 0xFFFFFF, true);
  placeBall(0);

  st.status = label(scr, "Wohin schießt du?", &font_bold16, TEXT);
  lv_obj_align(st.status, LV_ALIGN_TOP_MID, 0, 150);
  st.detail = label(scr, "Ins Tor tippen – Tor zahlt ×1,45", &font_text12, MUTED);
  lv_obj_align(st.detail, LV_ALIGN_TOP_MID, 0, 170);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.cash = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Auszahlen", &font_bold16, onCash);
  lv_obj_set_pos(st.cash, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace penalty
