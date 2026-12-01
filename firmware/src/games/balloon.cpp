// Ballon: "Aufpumpen" startet die Runde und pumpt weiter, jeder Stoss erhoeht den Faktor. Platzt er, ist der
// Einsatz weg; "Auszahlen" nimmt den Gewinn mit. Regeln in balloon_rules.h.
#include "balloon.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "balloon_rules.h"
#include "common.h"

using namespace theme;

namespace balloon {
namespace {

// Ballon links, Mitte (BX, BY), Radius MIN_R..MAX_R; das Leuchtbild hat volle Groesse und wird skaliert
constexpr int BX = 100, BY = 112, MIN_R = 18, MAX_R = 64, IMG = 2 * MAX_R + 2 * glow::MARGIN, STRING_END = 184;
constexpr int RX = 204, RW = 320 - SAFE - RX;  // rechte Spalte
constexpr uint32_t POP_MS = 380;

struct State {
  uint32_t stake = 50, bet = 0;
  int pumps = 0;
  bool inRound = false;
  bool popping = false;  // Platz-Animation laeuft
  bool gone = false;     // geplatzt, bis zur naechsten Runde kein Ballon
  float r = MIN_R;       // gezeigter Radius, laeuft dem Ziel hinterher
  float kick = 0;        // Nachwippen nach einem Pumpstoss
  uint32_t popStart = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* balloon = nullptr;
  lv_obj_t* shine = nullptr;
  lv_obj_t* knot = nullptr;
  lv_obj_t* cord = nullptr;
  lv_obj_t* flash = nullptr;
  lv_obj_t* burst = nullptr;
  lv_obj_t* status = nullptr;
  lv_obj_t* factor = nullptr;
  lv_obj_t* payoutValue = nullptr;
  lv_obj_t* pumpText = nullptr;
  lv_obj_t* nextText = nullptr;
  lv_obj_t* cash = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

float radiusFor(int pumps) { return MIN_R + (MAX_R - MIN_R) * sqrtf(pumps / (float)MAX_PUMPS); }

void factorText(char* out, size_t n, uint32_t permille) {
  snprintf(out, n, "×%lu,%02lu", (unsigned long)(permille / 1000), (unsigned long)(permille % 1000 / 10));
}

void setStatus(const char* text, uint32_t color) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

void setVisible(lv_obj_t* o, bool on) {
  if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// Ballon mit Radius r zeichnen, sx/sy quetschen ihn leicht
void drawBalloon(float r, float sx, float sy) {
  float base = 256.0f * r / MAX_R;
  lv_image_set_scale_x(st.balloon, (uint32_t)(base * sx) + 1);
  lv_image_set_scale_y(st.balloon, (uint32_t)(base * sy) + 1);
  int rx = (int)(r * sx), ry = (int)(r * sy);
  int sw = rx * 3 / 10 + 1, sh = ry * 4 / 10 + 1;
  lv_obj_set_size(st.shine, sw, sh);
  lv_obj_set_pos(st.shine, BX - rx / 2 - sw / 2, BY - ry / 2 - sh / 2);
  lv_obj_set_pos(st.knot, BX - 4, BY + ry - 2);
  int top = BY + ry + 3;
  lv_obj_set_pos(st.cord, BX - 1, top);
  lv_obj_set_height(st.cord, top < STRING_END ? STRING_END - top : 0);
}

void showBalloon(bool on) {
  setVisible(st.balloon, on);
  setVisible(st.shine, on);
  setVisible(st.knot, on);
  setVisible(st.cord, on);
}

void refresh() {
  char buf[32], num[16];
  factorText(buf, sizeof buf, st.inRound ? factorPermille(st.pumps) : 1000);
  lv_label_set_text(st.factor, buf);
  games::credits(num, sizeof num, payout(st.bet, st.pumps));
  lv_label_set_text(st.payoutValue, st.inRound ? num : "–");
  snprintf(buf, sizeof buf, "Stöße: %d von %d", st.inRound ? st.pumps : 0, MAX_PUMPS);
  lv_label_set_text(st.pumpText, buf);
  char f[16];
  factorText(f, sizeof f, factorPermille((st.inRound ? st.pumps : 0) + 1));
  snprintf(buf, sizeof buf, "Nächster: %s", f);
  lv_label_set_text(st.nextText, buf);
  games::setEnabled(st.cash, st.inRound && st.pumps > 0);
  games::setEnabled(st.action, !st.popping);
  games::stakeBarEnable(st.stakeBar, !st.inRound && !st.popping);
}

void cashOut() {
  uint32_t win = payout(st.bet, st.pumps);
  games::settle(games::BALLOON, st.bet, win, st.balance);
  Serial.printf("Ballon: ausgezahlt nach %d Pumpstoessen, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.pumps,
                (unsigned long)st.bet, (unsigned long)win, (unsigned long)store::balance());
  char buf[32], num[16];
  games::credits(num, sizeof num, win, true);
  snprintf(buf, sizeof buf, "Ausgezahlt %s", num);
  setStatus(buf, GREEN);
  st.inRound = false;
  st.pumps = 0;  // Luft raus: schrumpft auf die Startgroesse
  refresh();
}

// Platzen: Blitz waechst und verblasst, der Ballon schrumpft schnell weg
void popFrame(uint32_t t) {
  if (t >= POP_MS) {
    st.popping = false;
    st.gone = true;
    st.pumps = 0;
    showBalloon(false);
    setVisible(st.flash, false);
    setVisible(st.burst, true);
    refresh();
    return;
  }
  float f = t / (float)POP_MS, s = 1.0f - 3.0f * f;
  setVisible(st.balloon, s > 0.05f);
  setVisible(st.shine, s > 0.05f);
  if (s > 0.05f) drawBalloon(st.r * s, 1.0f, 1.0f);
  int d = (int)(2 * st.r * (1.0f + 0.6f * f));
  lv_obj_set_size(st.flash, d, d);
  lv_obj_set_pos(st.flash, BX - d / 2, BY - d / 2);
  lv_obj_set_style_opa(st.flash, (lv_opa_t)(255 * (1.0f - f)), 0);
}

void pop() {
  games::settle(games::BALLOON, st.bet, 0, st.balance);
  Serial.printf("Ballon: geplatzt nach %d Pumpstoessen, Einsatz %lu, Gewinn 0, Konto %lu\n", st.pumps,
                (unsigned long)st.bet, (unsigned long)store::balance());
  st.inRound = false;
  st.popping = true;
  st.popStart = millis();
  setVisible(st.knot, false);
  setVisible(st.cord, false);
  setVisible(st.flash, true);
  popFrame(0);
  refresh();
}

void tick(lv_timer_t*) {
  uint32_t now = millis();
  if (st.popping) {
    popFrame(now - st.popStart);
    return;
  }
  if (st.gone) return;
  float target = radiusFor(st.inRound ? st.pumps : 0);
  if (!st.inRound && st.kick < 0.02f && fabsf(target - st.r) < 0.25f) {  // in Ruhe: einmal gerade hinstellen
    if (st.r != target) {
      st.r = target;
      drawBalloon(st.r, 1.0f, 1.0f);
    }
    return;
  }
  st.r += (target - st.r) * 0.25f;
  st.kick *= 0.88f;
  float w = sinf((now % 6283) * 0.009f) * (0.025f + 0.09f * st.kick);  // leichtes Wabern, nach dem Pumpen staerker
  drawBalloon(st.r, 1.0f + w, 1.0f - w);
}

void onPump(lv_event_t*) {
  if (st.popping) return;
  if (!st.inRound) {
    if (st.stake > store::balance()) {
      if (games::refillIfBroke()) return;
      sound::play(sound::Error);
      setStatus("Guthaben reicht nicht", PINK);
      return;
    }
    store::setBalance(store::balance() - st.stake);
    updateBalance(st.balance);
    st.bet = st.stake;
    st.pumps = 0;
    st.inRound = true;
    if (st.gone) {  // neuer Ballon nach dem Platzen
      st.gone = false;
      st.r = MIN_R;
      showBalloon(true);
      setVisible(st.burst, false);
    }
    setStatus("", MUTED);
  }
  if (pops(games::randomBelow(ODDS))) {
    pop();
    return;
  }
  st.pumps++;
  st.kick = 1.0f;
  sound::play(sound::Whoosh);
  if (st.pumps >= MAX_PUMPS) {
    cashOut();  // dicker wird er nicht: von selbst auszahlen
    return;
  }
  refresh();
}

void onCash(lv_event_t*) {
  if (st.inRound && st.pumps > 0 && !st.popping) cashOut();
}

void onLeave(lv_event_t* e) {
  if (st.inRound || st.popping) {
    sound::play(sound::Error);
    if (st.inRound) setStatus("Erst auszahlen", PINK);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

void onGone(lv_event_t* e) {
  if (lv_event_get_current_target(e) != st.scr) return;  // alter Bildschirm, der neue laeuft schon
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
}

lv_obj_t* disc(lv_obj_t* parent, int w, int h, uint32_t color, lv_opa_t opa) {
  lv_obj_t* o = games::box(parent, 0, 0, w, h);
  lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(o, col(color), 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
  return o;
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Ballon", onLeave);
  lv_obj_add_event_cb(scr, onGone, LV_EVENT_DELETE, nullptr);
  st.inRound = st.popping = st.gone = false;
  st.pumps = 0;
  st.r = MIN_R;
  st.kick = 0;

  // Schnur und Knoten unter dem Ballon, der Ballon selbst als skaliertes Leuchtbild
  st.cord = games::box(scr, BX - 1, BY, 2, 10);
  lv_obj_set_style_bg_color(st.cord, col(MUTED), 0);
  lv_obj_set_style_bg_opa(st.cord, LV_OPA_70, 0);
  st.knot = games::box(scr, BX - 4, BY, 8, 6);
  lv_obj_set_style_radius(st.knot, 2, 0);
  lv_obj_set_style_bg_color(st.knot, col(PINK), 0);
  lv_obj_set_style_bg_opa(st.knot, LV_OPA_COVER, 0);
  st.balloon = lv_image_create(scr);
  lv_image_set_src(st.balloon, glow::frame(2 * MAX_R, 2 * MAX_R, MAX_R, PINK, true));
  lv_obj_set_pos(st.balloon, BX - IMG / 2, BY - IMG / 2);
  lv_image_set_pivot(st.balloon, IMG / 2, IMG / 2);
  lv_obj_remove_flag(st.balloon, LV_OBJ_FLAG_CLICKABLE);
  st.shine = disc(scr, 8, 10, 0xFFFFFF, 90);
  st.flash = disc(scr, 10, 10, 0xFFE3F1, LV_OPA_COVER);
  lv_obj_set_style_border_width(st.flash, 3, 0);
  lv_obj_set_style_border_color(st.flash, col(PINK), 0);
  setVisible(st.flash, false);
  st.burst = label(scr, "Geplatzt!", &font_bold28, RED);
  lv_obj_set_width(st.burst, 128);
  lv_obj_set_pos(st.burst, BX - 64, BY - 16);
  lv_obj_set_style_text_align(st.burst, LV_TEXT_ALIGN_CENTER, 0);
  setVisible(st.burst, false);
  drawBalloon(st.r, 1.0f, 1.0f);

  st.status = label(scr, "Jeder Stoß platzt mit 10 %", &font_text12, MUTED);
  lv_obj_set_width(st.status, 2 * (BX - 8));
  lv_obj_set_style_text_align(st.status, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(st.status, 8, 42);

  // rechte Spalte: Faktor, Auszahlung, Stoesse, Auszahlen
  lv_obj_set_pos(label(scr, "Faktor", &font_text10, MUTED), RX + 2, 42);
  st.factor = label(scr, "", &font_bold28, GOLD);
  lv_obj_set_pos(st.factor, RX + 2, 54);
  lv_obj_set_pos(label(scr, "Auszahlung", &font_text10, MUTED), RX + 2, 88);
  st.payoutValue = label(scr, "–", &font_bold16, TEXT);
  lv_obj_set_pos(st.payoutValue, RX + 2, 100);
  st.pumpText = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.pumpText, RX + 2, 120);
  st.nextText = label(scr, "", &font_text10, MUTED);
  lv_obj_set_pos(st.nextText, RX + 2, 132);
  st.cash = games::textButton(scr, GOLD, RW, 32, "Auszahlen", &font_text14, onCash);
  lv_obj_set_pos(st.cash, RX, 148);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Aufpumpen", &font_bold16, onPump);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 30, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace balloon
