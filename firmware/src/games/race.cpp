// Rennen: Bahn antippen (darauf setzen), "Start". Der Sieger steht schon vor dem Start fest; die Fahrt ist so
// geplant, dass er als Erster die Ziellinie kreuzt und die anderen knapp dahinter. Regeln in race_rules.h.
#include "race.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "race_rules.h"

using namespace theme;

namespace race {
namespace {

// Bahnen von y 58 bis 184, Start links, Ziellinie bei x 214, rechts Faktor und Chance.
// Im Ziel ist ein Renner, sobald seine Vorderkante die Linie beruehrt (Mitte bei LINE_X).
constexpr int LANE_Y = 58, LANE_H = 30, LANE_STEP = 32, LANE_W = 320 - 2 * SAFE;
constexpr int DOT = 20, START_X = SAFE + 16, FINISH_X = 214, LINE_X = FINISH_X - DOT / 2, RUN_OUT = DOT + 4;
constexpr uint32_t RUN_OUT_MS = 900;  // Auslauf hinter der Linie, etwa im Renntempo
constexpr float RAMP = 0.1f;  // Anteil der Strecke, auf dem beschleunigt wird
const uint32_t COLORS[RACERS] = {CYAN, PINK, GOLD, GREEN};

struct Racer {
  uint32_t finishMs = 0;   // Zeitpunkt an der Ziellinie
  float wob[3] = {};       // Tempo-Schwankung (Anteile der Oberschwingungen)
  uint8_t place = 0;       // 0 = Erster
  bool crossed = false;
};

struct State {
  uint32_t stake = 20;
  int bet = -1, winner = 0;
  Racer racers[RACERS];
  bool racing = false;
  uint32_t roundStake = 0, start = 0, endMs = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* lanes[RACERS] = {};
  lv_obj_t* dots[RACERS] = {};
  lv_obj_t* places[RACERS] = {};
  lv_obj_t* status = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_timer_t* timer = nullptr;
} st;

void setStatus(const char* text, uint32_t color = MUTED) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

void factorText(char* out, size_t n, uint16_t f100) { snprintf(out, n, "×%u,%02u", f100 / 100, f100 % 100); }

void betHint() {
  if (st.bet < 0) {
    setStatus("Tippe auf eine Bahn, um zu setzen");
    return;
  }
  char buf[48], f[12];
  factorText(f, sizeof f, FACTOR100[st.bet]);
  snprintf(buf, sizeof buf, "Gesetzt auf Nr. %d – %u %% Chance, %s", st.bet + 1, CHANCE_PCT[st.bet], f);
  setStatus(buf, TEXT);
}

void paintLanes() {
  for (int i = 0; i < RACERS; i++) {
    bool on = i == st.bet;
    lv_obj_set_style_bg_color(st.lanes[i], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(st.lanes[i], col(on ? COLORS[i] : LINE), 0);
    lv_obj_set_style_border_width(st.lanes[i], on ? 2 : 1, 0);
  }
}

void refresh() {
  games::setEnabled(st.action, !st.racing);
  games::stakeBarEnable(st.stakeBar, !st.racing);
}

void placeDot(int i, int cx) { lv_obj_set_pos(st.dots[i], cx - DOT / 2, LANE_Y + i * LANE_STEP + (LANE_H - DOT) / 2); }

// Weg 0..1 zum Zeitanteil u: Schwankung (bleibt monoton, Summe |a_j| * j * pi < 1), dann sanfter Start
float progress(const Racer& r, float u) {
  float h = u;
  for (int j = 0; j < 3; j++) h += r.wob[j] * sinf((j + 1) * (float)M_PI * u);
  const float v = 1.0f / (1.0f - RAMP / 2);
  return h < RAMP ? v * h * h / (2 * RAMP) : v * (h - RAMP / 2);
}

// Abrechnen, sobald der Sieger im Ziel ist; die anderen laufen noch ein
void settleRound() {
  uint32_t win = payout(st.roundStake, st.bet, st.winner);
  games::settle(games::RACE, st.roundStake, win, st.balance);
  char buf[48], num[16];
  if (win) {
    games::credits(num, sizeof num, win, true);
    snprintf(buf, sizeof buf, "Nr. %d gewinnt! %s", st.winner + 1, num);
    setStatus(buf, GREEN);
  } else {
    snprintf(buf, sizeof buf, "Nr. %d gewinnt – Nr. %d wurde %u.", st.winner + 1, st.bet + 1,
             st.racers[st.bet].place + 1);
    setStatus(buf, MUTED);
  }
  Serial.printf("Rennen: Tipp %d, Sieger %d, Einsatz %lu, Gewinn %lu, Konto %lu\n", st.bet + 1, st.winner + 1,
                (unsigned long)st.roundStake, (unsigned long)win, (unsigned long)store::balance());
}

void tick(lv_timer_t*) {
  if (!st.racing) return;
  uint32_t t = millis() - st.start;
  for (int i = 0; i < RACERS; i++) {
    Racer& r = st.racers[i];
    if (t < r.finishMs) {
      placeDot(i, START_X + (int)lroundf((LINE_X - START_X) * progress(r, t / (float)r.finishMs)));
      continue;
    }
    float k = (t - r.finishMs) / (float)RUN_OUT_MS;
    if (k > 1) k = 1;
    placeDot(i, LINE_X + (int)lroundf(RUN_OUT * (1 - (1 - k) * (1 - k))));
    if (!r.crossed) {
      r.crossed = true;
      char buf[4];
      snprintf(buf, sizeof buf, "%u.", r.place + 1);
      lv_label_set_text(st.places[i], buf);
      lv_obj_set_style_text_color(st.places[i], col(r.place == 0 ? GOLD : MUTED), 0);
      lv_obj_remove_flag(st.places[i], LV_OBJ_FLAG_HIDDEN);
      if (r.place == 0) settleRound();  // spielt auch den Klang
      else sound::play(sound::Tick);
    }
  }
  if (t >= st.endMs) {
    st.racing = false;
    refresh();
  }
}

void onLane(lv_event_t* e) {
  if (st.racing) return;
  st.bet = (int)(uintptr_t)lv_event_get_user_data(e);
  sound::play(sound::Click);
  paintLanes();
  betHint();
}

void onStart(lv_event_t*) {
  if (st.racing) return;
  if (st.bet < 0) {
    sound::play(sound::Error);
    setStatus("Erst auf eine Bahn tippen", PINK);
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
  st.roundStake = st.stake;
  st.winner = winnerFor(games::randomBelow(100));

  // Zieleinlauf planen: Sieger zuerst, die anderen in zufaelliger Reihenfolge knapp dahinter
  int order[RACERS], n = 0;
  order[n++] = st.winner;
  for (int i = 0; i < RACERS; i++)
    if (i != st.winner) order[n++] = i;
  for (int k = RACERS - 1; k > 1; k--) {
    int j = 1 + (int)games::randomBelow(k);
    int t = order[k];
    order[k] = order[j];
    order[j] = t;
  }
  uint32_t at = 3300 + games::randomBelow(400);
  for (int p = 0; p < RACERS; p++) {
    Racer& r = st.racers[order[p]];
    if (p) at += 70 + games::randomBelow(250);
    r.finishMs = at;
    r.place = (uint8_t)p;
    r.crossed = false;
    const float amp[3] = {0.10f, 0.05f, 0.025f};  // 0,1*pi + 0,05*2pi + 0,025*3pi = 0,86 < 1
    for (int j = 0; j < 3; j++) r.wob[j] = amp[j] * (2 * games::randomUnit() - 1);
  }
  st.endMs = at + RUN_OUT_MS;
  for (int i = 0; i < RACERS; i++) {
    placeDot(i, START_X);
    lv_obj_add_flag(st.places[i], LV_OBJ_FLAG_HIDDEN);
  }
  st.start = millis();
  st.racing = true;
  setStatus("Rennen läuft …", TEXT);
  sound::play(sound::Whoosh);
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.racing) {
    sound::play(sound::Error);
    setStatus("Erst ins Ziel kommen lassen", PINK);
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
  st.balance = header(scr, "Rennen", onLeave);
  st.racing = false;

  st.status = label(scr, "", &font_text12, MUTED);
  lv_obj_set_pos(st.status, SAFE, 40);
  for (int i = 0; i < RACERS; i++) {
    lv_obj_t* l = lv_button_create(scr);
    lv_obj_remove_style_all(l);
    lv_obj_set_pos(l, SAFE, LANE_Y + i * LANE_STEP);
    lv_obj_set_size(l, LANE_W, LANE_H);
    lv_obj_set_style_radius(l, 8, 0);
    lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(l, col(0x34306A), LV_STATE_PRESSED);
    lv_obj_add_event_cb(l, onLane, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    char buf[12];
    factorText(buf, sizeof buf, FACTOR100[i]);
    lv_obj_align(label(l, buf, &font_text12, TEXT), LV_ALIGN_TOP_RIGHT, -8, 0);
    snprintf(buf, sizeof buf, "%u %%", CHANCE_PCT[i]);
    lv_obj_align(label(l, buf, &font_text10, MUTED), LV_ALIGN_BOTTOM_RIGHT, -8, -2);
    st.places[i] = label(l, "", &font_bold16, MUTED);
    lv_obj_align(st.places[i], LV_ALIGN_LEFT_MID, LINE_X + RUN_OUT + DOT / 2 + 4 - SAFE, 0);
    lv_obj_add_flag(st.places[i], LV_OBJ_FLAG_HIDDEN);
    st.lanes[i] = l;
  }
  lv_obj_t* line = games::box(scr, FINISH_X - 1, LANE_Y - 2, 2, 4 * LANE_STEP);
  lv_obj_set_style_bg_color(line, col(TEXT), 0);
  lv_obj_set_style_bg_opa(line, 150, 0);

  for (int i = 0; i < RACERS; i++) {
    lv_obj_t* d = games::box(scr, 0, 0, DOT, DOT);
    glow::attach(d, DOT, DOT, DOT / 2, COLORS[i], true);
    char buf[4];
    snprintf(buf, sizeof buf, "%d", i + 1);
    lv_obj_center(label(d, buf, &font_bold16, BG0));
    st.dots[i] = d;
    placeDot(i, START_X);
  }

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Start", &font_bold16, onStart);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  paintLanes();
  betHint();
  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_obj_add_event_cb(scr, onScreenDelete, LV_EVENT_DELETE, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace race
