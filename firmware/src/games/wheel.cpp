// Gluecksrad: "Drehen" zieht zuerst das Feld, dann dreht sich das Rad etwa 4 s lang und bleibt genau
// darauf stehen. Das Rad sind 20 Boegen (lv_arc), gedreht wird ueber deren Rotation. Regeln in wheel_rules.h.
#include "wheel.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "wheel_rules.h"

using namespace theme;

namespace wheel {
namespace {

// Rad links: Ring von Radius 44 bis 68 um (88, 116), Zeiger oben
constexpr int CX = 88, CY = 116, R_OUT = 68, RING_W = 24, R_LABEL = R_OUT - RING_W / 2, HUB = 72;
constexpr int RX = 172, HIST = 5;
constexpr uint32_t SPIN_MS = 4200, TICK_GAP_MS = 40;
const lv_point_precise_t POINTER[3] = {{1, 1}, {8, 13}, {15, 1}};

struct State {
  uint32_t stake = 20;
  int32_t angle = landingAngle(0, 0);  // Drehwinkel im Uhrzeigersinn, bleibt zwischen den Runden stehen
  int32_t from = 0, turn = 0, shown = -1;
  int seg = 0, lastSeg = -1;
  uint8_t history[HIST] = {};
  int historyLen = 0;
  bool spinning = false;
  uint32_t roundStake = 0, start = 0, lastTick = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* arcs[SEGMENTS] = {};
  lv_obj_t* texts[SEGMENTS] = {};
  lv_obj_t* hub = nullptr;
  lv_obj_t* factor = nullptr;
  lv_obj_t* win = nullptr;
  lv_obj_t* pills[HIST] = {};
  lv_obj_t* status = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

uint32_t segColor(uint16_t m) {
  if (m >= 50) return GOLD;
  if (m >= 30) return VIOLET;
  if (m >= 20) return PINK;
  if (m >= 15) return CYAN;
  return m >= 13 ? 0x1C8AA0 : m ? 0x4B3F86 : 0x23213F;
}
uint32_t textOn(uint16_t m) { return m >= 13 ? BG0 : m ? TEXT : MUTED; }

void multText(char* out, size_t n, uint16_t m, bool times) {
  const char* x = times ? "×" : "";
  if (m % 10) snprintf(out, n, "%s%u,%u", x, m / 10, m % 10);
  else snprintf(out, n, "%s%u", x, m / 10);
}

// Rad auf einen ganzen Winkel stellen: Boegen drehen, Beschriftung mitfuehren
void setAngle(int32_t a) {
  a = (a % 360 + 360) % 360;
  if (a == st.shown) return;
  st.shown = a;
  for (int i = 0; i < SEGMENTS; i++) {
    lv_arc_set_rotation(st.arcs[i], (270 + i * SEG_DEG + a) % 360);
    float t = (i * SEG_DEG + SEG_DEG / 2 + a) * (float)M_PI / 180.0f;
    lv_obj_set_pos(st.texts[i], (int)lroundf(CX + R_LABEL * sinf(t)) - 13, (int)lroundf(CY - R_LABEL * cosf(t)) - 6);
  }
  int seg = segmentAt(a);
  if (seg != st.lastSeg) {
    st.lastSeg = seg;
    char buf[12];
    multText(buf, sizeof buf, MULT[seg], true);
    lv_label_set_text(st.hub, buf);
    uint32_t now = millis();
    if (st.spinning && now - st.lastTick > TICK_GAP_MS) {
      sound::play(sound::Tick);
      st.lastTick = now;
    }
  }
}

void paintHistory() {
  for (int k = 0; k < HIST; k++) {
    lv_obj_t* p = st.pills[k];
    if (k >= st.historyLen) {
      lv_obj_add_flag(p, LV_OBJ_FLAG_HIDDEN);
      continue;
    }
    uint16_t m = MULT[st.history[k]];
    char buf[8];
    multText(buf, sizeof buf, m, false);
    lv_obj_remove_flag(p, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(p, col(segColor(m)), 0);
    lv_obj_set_style_opa(p, k == 0 ? LV_OPA_COVER : 200 - k * 25, 0);
    lv_obj_t* l = lv_obj_get_child(p, 0);
    lv_label_set_text(l, buf);
    lv_obj_set_style_text_color(l, col(textOn(m)), 0);
  }
}

void refresh() {
  games::setEnabled(st.action, !st.spinning);
  games::stakeBarEnable(st.stakeBar, !st.spinning);
}

void finish() {
  st.spinning = false;
  st.angle = ((st.from + st.turn) % 360 + 360) % 360;
  setAngle(st.angle);
  uint16_t m = MULT[st.seg];
  uint32_t win = payout(st.roundStake, st.seg);
  games::settle(games::WHEEL, st.roundStake, win, st.balance);

  char buf[16], num[16];
  multText(buf, sizeof buf, m, true);
  lv_label_set_text(st.factor, buf);
  lv_obj_set_style_text_color(st.factor, col(m ? segColor(m) : MUTED), 0);
  lv_obj_set_style_text_color(st.hub, col(GOLD), 0);
  if (win) {
    games::credits(num, sizeof num, win, true);
    lv_label_set_text(st.win, num);
    lv_obj_set_style_text_color(st.win, col(win > st.roundStake ? GREEN : win == st.roundStake ? TEXT : MUTED), 0);
  } else {
    lv_label_set_text(st.win, "Kein Gewinn");
    lv_obj_set_style_text_color(st.win, col(MUTED), 0);
  }
  for (int k = HIST - 1; k > 0; k--) st.history[k] = st.history[k - 1];
  st.history[0] = (uint8_t)st.seg;
  if (st.historyLen < HIST) st.historyLen++;
  paintHistory();
  Serial.printf("Gluecksrad: Feld %d (%u/10), Einsatz %lu, Gewinn %lu, Konto %lu\n", st.seg, m,
                (unsigned long)st.roundStake, (unsigned long)win, (unsigned long)store::balance());
  refresh();
}

void tick(lv_timer_t*) {
  if (!st.spinning) return;
  uint32_t t = millis() - st.start;
  if (t >= SPIN_MS) {
    finish();
    return;
  }
  float k = 1.0f - t / (float)SPIN_MS;
  setAngle(st.from + (int32_t)lroundf(st.turn * (1.0f - k * k * k)));  // bremst gleichmaessig aus
}

void onSpin(lv_event_t*) {
  if (st.spinning) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Guthaben reicht nicht");
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.roundStake = st.stake;
  st.seg = (int)games::randomBelow(SEGMENTS);
  // 3 bis 4 volle Runden, dann genau auf das gezogene Feld (etwas neben der Mitte)
  int32_t end = landingAngle(st.seg, (int)games::randomBelow(13) - 6);
  st.from = st.angle;
  st.turn = (int32_t)(3 + games::randomBelow(2)) * 360 + ((end - st.from) % 360 + 360) % 360;
  st.start = millis();
  st.spinning = true;
  lv_obj_set_style_text_color(st.hub, col(TEXT), 0);
  lv_label_set_text(st.status, "");
  lv_label_set_text(st.win, "");
  lv_label_set_text(st.factor, "…");
  lv_obj_set_style_text_color(st.factor, col(MUTED), 0);
  sound::play(sound::Whoosh);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.spinning) {
    sound::play(sound::Error);
    lv_label_set_text(st.status, "Erst anhalten lassen");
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
  st.balance = header(scr, "Glücksrad", onLeave);
  st.spinning = false;
  st.shown = st.lastSeg = -1;

  lv_obj_t* rim = games::box(scr, CX - R_OUT - 2, CY - R_OUT - 2, 2 * R_OUT + 4, 2 * R_OUT + 4);
  lv_obj_set_style_opa(glow::attach(rim, 2 * R_OUT + 4, 2 * R_OUT + 4, R_OUT + 2, VIOLET), 150, 0);
  for (int i = 0; i < SEGMENTS; i++) {
    lv_obj_t* a = lv_arc_create(scr);
    lv_obj_remove_style_all(a);  // kein Knopf, kein Hintergrund
    lv_obj_set_size(a, 2 * R_OUT, 2 * R_OUT);
    lv_obj_set_pos(a, CX - R_OUT, CY - R_OUT);
    lv_obj_remove_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_arc_set_bg_angles(a, 0, SEG_DEG - 1);  // 1 Grad Fuge zum Nachbarn
    lv_obj_set_style_arc_width(a, RING_W, LV_PART_MAIN);
    lv_obj_set_style_arc_color(a, col(segColor(MULT[i])), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_INDICATOR);
    st.arcs[i] = a;
  }
  for (int i = 0; i < SEGMENTS; i++) {
    char buf[8];
    multText(buf, sizeof buf, MULT[i], false);
    lv_obj_t* l = label(scr, buf, &font_text10, textOn(MULT[i]));
    lv_obj_set_size(l, 26, 12);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    st.texts[i] = l;
  }
  lv_obj_t* hubBox = games::box(scr, CX - HUB / 2, CY - HUB / 2, HUB, HUB);
  lv_obj_set_style_radius(hubBox, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(hubBox, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(hubBox, LV_OPA_COVER, 0);
  glow::attach(hubBox, HUB, HUB, HUB / 2, VIOLET);
  st.hub = label(hubBox, "", &font_bold20, TEXT);
  lv_obj_center(st.hub);

  lv_obj_t* ptr = lv_line_create(scr);
  lv_line_set_points(ptr, POINTER, 3);
  lv_obj_set_style_line_width(ptr, 4, 0);
  lv_obj_set_style_line_color(ptr, col(GOLD), 0);
  lv_obj_set_style_line_rounded(ptr, true, 0);
  lv_obj_set_pos(ptr, CX - 8, CY - R_OUT - 8);
  setAngle(st.angle);

  // rechte Spalte: Faktor und Gewinn der Runde, darunter die letzten Felder
  lv_obj_set_pos(label(scr, "Faktor", &font_text10, MUTED), RX, 44);
  st.factor = label(scr, "–", &font_bold28, MUTED);
  lv_obj_set_pos(st.factor, RX, 56);
  st.win = label(scr, "", &font_bold20, GREEN);
  lv_obj_set_pos(st.win, RX, 92);
  lv_obj_set_pos(label(scr, "Zuletzt", &font_text10, MUTED), RX, 124);
  for (int k = 0; k < HIST; k++) {
    lv_obj_t* p = games::box(scr, RX + k * 27, 138, 24, 18);
    lv_obj_set_style_radius(p, 9, 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_center(label(p, "", &font_text10, TEXT));
    st.pills[k] = p;
  }
  paintHistory();
  st.status = label(scr, "", &font_text10, PINK);
  lv_obj_set_pos(st.status, RX, 164);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Drehen", &font_bold16, onSpin);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_obj_add_event_cb(scr, onScreenDelete, LV_EVENT_DELETE, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace wheel
