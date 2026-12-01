// Huetchenspiel: "Mischen" tauscht die Huetchen ein paar Mal, danach ein Huetchen antippen. Die Kugel wird vorher
// nicht gezeigt: wo sie liegt, entscheidet erst beim Antippen der Zufall (1 zu 3). Mitverfolgen waere sonst
// ein Versprechen, das das Spiel nicht haelt.
// Regeln in cups_rules.h.
#include "cups.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "cups_rules.h"

using namespace theme;

namespace cups {
namespace {

// Huetchen 64 x 72, gehoben 42 px hoeher (oben dann bei y 44); die Kugel liegt unten in der Mitte
constexpr int CUP_W = 64, CUP_H = 72, BODY_X = 8, BODY_W = 48, BODY_H = 58, RIM_H = 10;
constexpr int REST_Y = 86, LIFT = 42, ARC = 18, BALL = 16, BALL_Y = REST_Y + CUP_H - BALL - 2;
constexpr int SLOT_X[COUNT] = {28, 128, 228};
constexpr uint32_t SWAP_MS = 210, PICK_LIFT_MS = 280,
                   OTHERS_AFTER_MS = 200, REVEAL_MS = 520;
constexpr uint8_t SWAPS = 6;  // zusammen gut 2 s

enum Phase : uint8_t { C_IDLE, C_SWAP, C_PICK, C_REVEAL };

struct Cup {
  lv_obj_t* obj = nullptr;
  lv_obj_t* frame = nullptr;  // Neonrahmen des Koerpers
  lv_obj_t* rim = nullptr;    // leuchtender Rand unten
  uint8_t slot = 0;
  float lift = 0, liftFrom = 0, liftTo = 0;  // 0 unten, 1 oben
};

struct State {
  uint32_t stake = 50, bet = 0;
  Phase phase = C_IDLE;
  uint32_t phaseStart = 0;
  Cup cup[COUNT];
  uint8_t swapsLeft = 0, swapA = 0, swapB = 0;  // Plaetze, die gerade tauschen
  uint8_t picked = 0, ballCup = 0;
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* action = nullptr;
  lv_obj_t* ball = nullptr;
  lv_obj_t* status = nullptr;
  lv_timer_t* timer = nullptr;
} st;

// 0..1 ab from ueber dur, weich beschleunigt und gebremst
float progress(uint32_t t, uint32_t from, uint32_t dur) {
  if (t <= from) return 0;
  if (t >= from + dur) return 1;
  float k = (t - from) / (float)dur;
  return k * k * (3 - 2 * k);
}

int cupAt(uint8_t slot) {
  for (int i = 0; i < COUNT; i++)
    if (st.cup[i].slot == slot) return i;
  return 0;
}

int ballX(uint8_t slot) { return SLOT_X[slot] + (CUP_W - BALL) / 2; }

void placeResting(int i) {
  const Cup& c = st.cup[i];
  lv_obj_set_pos(c.obj, SLOT_X[c.slot], REST_Y - (int)(c.lift * LIFT));
}

void paintCup(int i, uint32_t color) {
  if (const lv_image_dsc_t* d = glow::frame(BODY_W, BODY_H, 14, color)) lv_image_set_src(st.cup[i].frame, d);
  if (const lv_image_dsc_t* d = glow::frame(CUP_W, RIM_H, RIM_H / 2, color, true)) lv_image_set_src(st.cup[i].rim, d);
}

void setStatus(const char* text, uint32_t color) {
  lv_label_set_text(st.status, text);
  lv_obj_set_style_text_color(st.status, col(color), 0);
}

void refresh() {
  games::setEnabled(st.action, st.phase == C_IDLE);
  games::stakeBarEnable(st.stakeBar, st.phase == C_IDLE);
}

void startPhase(Phase p) {
  st.phase = p;
  st.phaseStart = millis();
  for (Cup& c : st.cup) c.liftFrom = c.lift;
}

void animateLift(int i, float k) {
  Cup& c = st.cup[i];
  c.lift = c.liftFrom + (c.liftTo - c.liftFrom) * k;
  placeResting(i);
}

void startSwap() {
  st.swapA = games::randomBelow(COUNT);
  st.swapB = (st.swapA + 1 + games::randomBelow(COUNT - 1)) % COUNT;
  lv_obj_move_foreground(st.cup[cupAt(st.swapA)].obj);  // das Huetchen im Bogen liegt vorn
  sound::play(sound::Tick);
  startPhase(C_SWAP);
}

// Platz A wandert im Bogen nach B, Platz B gleitet unten nach A
void animateSwap(uint32_t t) {
  float k = progress(t, 0, SWAP_MS);
  int a = cupAt(st.swapA), b = cupAt(st.swapB);
  int xa = SLOT_X[st.swapA], xb = SLOT_X[st.swapB];
  lv_obj_set_pos(st.cup[a].obj, xa + (int)((xb - xa) * k), REST_Y - (int)(ARC * 4 * k * (1 - k)));
  lv_obj_set_pos(st.cup[b].obj, xb + (int)((xa - xb) * k), REST_Y);
  if (t < SWAP_MS) return;
  st.cup[a].slot = st.swapB;
  st.cup[b].slot = st.swapA;
  placeResting(a);
  placeResting(b);
  if (--st.swapsLeft) {
    startSwap();
  } else {
    st.phase = C_PICK;
    setStatus("Unter welchem Hütchen liegt die Kugel?", TEXT);
  }
}

void finish() {
  st.phase = C_IDLE;
  bool won = wins(st.picked, st.ballCup);
  uint32_t back = payout(won, st.bet);
  games::settle(games::CUPS, st.bet, back, st.balance);
  if (won) {
    char buf[32], num[16];
    games::credits(num, sizeof num, back - st.bet, true);
    snprintf(buf, sizeof buf, "Gefunden! %s", num);
    setStatus(buf, GREEN);
  } else {
    setStatus("Leider daneben", RED);
  }
  refresh();
  Serial.printf("Huetchen: Wahl %u, Kugel %u, Einsatz %lu, zurueck %lu, Konto %lu\n", st.cup[st.picked].slot + 1,
                st.cup[st.ballCup].slot + 1, (unsigned long)st.bet, (unsigned long)back,
                (unsigned long)store::balance());
}

void tick(lv_timer_t*) {
  uint32_t t = millis() - st.phaseStart;
  switch (st.phase) {
    case C_SWAP:
      animateSwap(t);
      break;
    case C_REVEAL:
      // erst das gewaehlte Huetchen, kurz danach die anderen
      for (int i = 0; i < COUNT; i++) animateLift(i, progress(t, i == st.picked ? 0 : OTHERS_AFTER_MS, PICK_LIFT_MS));
      if (t >= REVEAL_MS) finish();
      break;
    default:
      break;
  }
}

void onCup(lv_event_t* e) {
  if (st.phase != C_PICK) return;
  st.picked = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
  st.ballCup = games::randomBelow(COUNT);  // erst jetzt entschieden: reines Glueck, 1 zu 3
  paintCup(st.picked, CYAN);
  lv_obj_set_pos(st.ball, ballX(st.cup[st.ballCup].slot), BALL_Y);
  lv_obj_remove_flag(st.ball, LV_OBJ_FLAG_HIDDEN);
  for (Cup& c : st.cup) c.liftTo = 1;
  sound::play(sound::Click);
  setStatus("", TEXT);
  startPhase(C_REVEAL);
}

void onShuffle(lv_event_t*) {
  if (st.phase != C_IDLE) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    setStatus("Guthaben reicht nicht", MUTED);
    return;
  }
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  st.bet = st.stake;
  for (int i = 0; i < COUNT; i++) {
    paintCup(i, PINK);
    st.cup[i].lift = st.cup[i].liftTo = 0;
    placeResting(i);
  }
  lv_obj_add_flag(st.ball, LV_OBJ_FLAG_HIDDEN);
  setStatus("Die Kugel ist unter einem Hütchen …", MUTED);
  sound::play(sound::Whoosh);
  st.swapsLeft = SWAPS;
  startSwap();
  refresh();
}

void onLeave(lv_event_t* e) {
  if (st.phase != C_IDLE) {
    sound::play(sound::Error);
    toast("Erst die Runde zu Ende spielen", GOLD);
    return;
  }
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  games::backToHome(e);
}

// Bildschirm wird geloescht (auch beim Wechsel zum Nachschub): Zeitgeber mit abbauen
void onDeleted(lv_event_t* e) {
  if (lv_event_get_current_target(e) != st.scr) return;
  if (st.timer) lv_timer_delete(st.timer);
  st.timer = nullptr;
  st.scr = nullptr;
}

// Der Schein der Kinder ragt bis glow::MARGIN ueber das Huetchen hinaus und muss mitgezeichnet werden
void cupExtDraw(lv_event_t* e) { lv_event_set_ext_draw_size(e, glow::MARGIN); }

void solid(lv_obj_t* o, int radius, uint32_t color, lv_opa_t opa = LV_OPA_COVER) {
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_color(o, col(color), 0);
  lv_obj_set_style_bg_opa(o, opa, 0);
}

// Umgedrehter Becher: Knauf oben, Koerper mit Neonrahmen und Streifen, breiter leuchtender Rand unten
void buildCup(int i) {
  Cup& c = st.cup[i];
  c.obj = games::box(st.scr, 0, 0, CUP_W, CUP_H);
  lv_obj_add_flag(c.obj, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_flag(c.obj, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  lv_obj_add_event_cb(c.obj, cupExtDraw, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
  lv_obj_refresh_ext_draw_size(c.obj);
  lv_obj_set_ext_click_area(c.obj, 4);
  lv_obj_add_event_cb(c.obj, onCup, LV_EVENT_CLICKED, (void*)(uintptr_t)i);

  solid(games::box(c.obj, (CUP_W - 20) / 2, 0, 20, 10), 5, VIOLET);
  lv_obj_t* body = games::box(c.obj, BODY_X, 6, BODY_W, BODY_H);
  solid(body, 14, 0x2B1747);
  c.frame = glow::attach(body, BODY_W, BODY_H, 14, PINK);
  solid(games::box(body, 2, 24, BODY_W - 4, 6), 0, PINK, LV_OPA_50);
  c.rim = glow::attach(games::box(c.obj, 0, CUP_H - RIM_H, CUP_W, RIM_H), CUP_W, RIM_H, RIM_H / 2, PINK, true);

  c.slot = i;
  c.lift = c.liftFrom = c.liftTo = 0;
  placeResting(i);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Hütchen", onLeave);
  st.phase = C_IDLE;
  lv_obj_add_event_cb(scr, onDeleted, LV_EVENT_DELETE, nullptr);

  lv_obj_t* table = games::box(scr, SAFE, REST_Y + CUP_H + 2, 320 - 2 * SAFE, 2);
  solid(table, 1, LINE);
  // die Kugel zuerst, damit die Huetchen sie verdecken
  st.ball = games::box(scr, ballX(1), BALL_Y, BALL, BALL);
  glow::attach(st.ball, BALL, BALL, BALL / 2, GOLD, true);
  lv_obj_add_flag(st.ball, LV_OBJ_FLAG_HIDDEN);
  for (int i = 0; i < COUNT; i++) buildCup(i);
  // Rahmen fuer das gewaehlte Huetchen vorab rechnen, damit das Aufdecken nicht hakt
  glow::frame(BODY_W, BODY_H, 14, CYAN);
  glow::frame(CUP_W, RIM_H, RIM_H / 2, CYAN, true);

  st.status = label(scr, "Kugel finden: ×2,91", &font_text14, MUTED);
  lv_obj_set_width(st.status, 320 - 2 * SAFE);
  lv_obj_set_style_text_align(st.status, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(st.status, SAFE, 166);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124);
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  st.action = games::textButton(scr, PINK, 320 - SAFE - 144, ROW_H, "Mischen", &font_bold16, onShuffle);
  lv_obj_set_pos(st.action, 144, ROW_Y);

  refresh();
  st.timer = lv_timer_create(tick, 20, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace cups
