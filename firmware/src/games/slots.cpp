// Slots: drei Walzen, fuenf Gewinnlinien. Regeln und Quote in slots_rules.h.
#include "slots.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"
#include "slots_rules.h"

using namespace theme;

namespace slots {
namespace {

constexpr int WIN_X = SAFE + 4, WIN_Y = 46, REEL_W = 68, REEL_GAP = 6, SYM_H = 44;  // Fenster endet bei y 178
constexpr int WIN_W = REELS * REEL_W + (REELS - 1) * REEL_GAP, WIN_H = ROWS * SYM_H;

const lv_image_dsc_t* const ICONS[SYM_COUNT] = {&img_sym_seven, &img_sym_gem,    &img_sym_bell,
                                                 &img_sym_star,  &img_sym_clover, &img_sym_cherry};
const uint32_t SYM_COLORS[SYM_COUNT] = {PINK, CYAN, GOLD, VIOLET, GREEN, RED};

struct Reel {
  lv_obj_t* box = nullptr;
  lv_obj_t* img[4] = {};
  float q = 0;  // Position in Symbolen, sinkt beim Drehen
  float q0 = 0, q1 = 0;
  uint8_t stop = 0;
};

struct State {
  uint32_t stake = 50;
  uint8_t stops[REELS] = {0, 7, 13};
  Reel reels[REELS];
  lv_obj_t* scr = nullptr;
  lv_obj_t* balance = nullptr;
  lv_obj_t* stakeBar = nullptr;
  lv_obj_t* spin = nullptr;
  lv_obj_t* winValue = nullptr;
  lv_obj_t* info = nullptr;
  lv_obj_t* lines = nullptr;  // Ebene fuer die Gewinnlinien
  uint8_t stopped = 0;
  bool spinning = false;
} st;

int wrap(int v) { return ((v % STRIP) + STRIP) % STRIP; }

void drawReel(uint8_t r) {
  Reel& rl = st.reels[r];
  float fl = floorf(rl.q), frac = rl.q - fl;
  for (int k = 0; k < 4; k++) {
    uint8_t sym = STRIPS[r][wrap((int)fl + k)];
    lv_image_set_src(rl.img[k], ICONS[sym]);
    lv_obj_set_pos(rl.img[k], (REEL_W - 44) / 2, (int)lroundf((k - frac) * SYM_H) + (SYM_H - 44) / 2);
  }
}

void finishSpin();

// Abbremsen und am Ende ein kleines Stueck ueber das Ziel hinaus und zurueck, wie eine Walze, die einrastet
void reelExec(void* var, int32_t v) {
  uint8_t r = (uint8_t)(uintptr_t)var;
  Reel& rl = st.reels[r];
  float t = v / 1000.0f;
  float d = rl.q1 - rl.q0;
  float bump = t < 0.75f ? 0 : sinf((float)M_PI * (t - 0.75f) / 0.25f);
  rl.q = rl.q0 + d * (1 - powf(1 - t, 3)) + copysignf(0.3f, d) * bump;
  drawReel(r);
}

void reelDone(lv_anim_t* a) {
  uint8_t r = (uint8_t)(uintptr_t)a->var;
  st.reels[r].q = st.reels[r].q1;
  drawReel(r);
  sound::play(sound::Chip);
  if (++st.stopped == REELS) finishSpin();
}

void addLine(uint8_t line, uint32_t color) {
  static lv_point_precise_t pts[LINES][REELS];
  for (int r = 0; r < REELS; r++) {
    pts[line][r].x = r * (REEL_W + REEL_GAP) + REEL_W / 2;
    pts[line][r].y = LINE_ROWS[line][r] * SYM_H + SYM_H / 2;
  }
  // breite, durchsichtige Linie als Schein, darueber die helle Linie
  for (int pass = 0; pass < 2; pass++) {
    lv_obj_t* l = lv_line_create(st.lines);
    lv_line_set_points(l, pts[line], REELS);
    lv_obj_set_style_line_width(l, pass ? 3 : 10, 0);
    lv_obj_set_style_line_color(l, col(color), 0);
    lv_obj_set_style_line_opa(l, pass ? LV_OPA_COVER : LV_OPA_30, 0);
    lv_obj_set_style_line_rounded(l, true, 0);
  }
}

void finishSpin() {
  st.spinning = false;
  uint8_t grid[REELS][ROWS];
  for (int r = 0; r < REELS; r++)
    for (int row = 0; row < ROWS; row++) grid[r][row] = STRIPS[r][wrap(st.reels[r].stop + row)];

  uint32_t win = 0;
  for (uint8_t l = 0; l < LINES; l++) {
    uint8_t a = grid[0][LINE_ROWS[l][0]], b = grid[1][LINE_ROWS[l][1]], c = grid[2][LINE_ROWS[l][2]];
    uint16_t pay = linePay(a, b, c);
    if (!pay) continue;
    win += lineWin(pay, st.stake);
    addLine(l, pay >= PAY3[CHERRY] ? SYM_COLORS[a] : GOLD);
  }

  if (win) store::setBalance(store::balance() + win);
  store::roundDone(games::SLOTS, st.stake, win);
  char buf[32];
  if (win) {
    games::credits(buf, sizeof buf, win, true);
    lv_label_set_text(st.winValue, buf);
    lv_obj_set_style_text_color(st.winValue, col(win >= st.stake ? GREEN : GOLD), 0);
    lv_label_set_text(st.info, win >= st.stake * 20 ? "Riesengewinn!" : win >= st.stake ? "Gewonnen" : "Kleiner Trostpreis");
    sound::play(win >= st.stake * 20 ? sound::BigWin : sound::Win);
  } else {
    lv_label_set_text(st.winValue, "0");
    lv_obj_set_style_text_color(st.winValue, col(MUTED), 0);
    lv_label_set_text(st.info, "Leider nichts");
  }
  updateBalance(st.balance);
  games::setEnabled(st.spin, true);
  games::stakeBarEnable(st.stakeBar, true);
  Serial.printf("Slots: Einsatz %lu, Gewinn %lu, Konto %lu\n", (unsigned long)st.stake, (unsigned long)win,
                (unsigned long)store::balance());
}

void onSpin(lv_event_t*) {
  if (st.spinning) return;
  if (st.stake > store::balance()) {
    if (games::refillIfBroke()) return;
    sound::play(sound::Error);
    lv_label_set_text(st.info, "Guthaben reicht nicht");
    return;
  }
  st.spinning = true;
  store::setBalance(store::balance() - st.stake);
  updateBalance(st.balance);
  games::setEnabled(st.spin, false);
  games::stakeBarEnable(st.stakeBar, false);
  lv_obj_clean(st.lines);
  lv_label_set_text(st.winValue, "…");
  lv_obj_set_style_text_color(st.winValue, col(MUTED), 0);
  lv_label_set_text(st.info, "Viel Glück");
  sound::play(sound::Whoosh);

  st.stopped = 0;
  for (uint8_t r = 0; r < REELS; r++) {
    Reel& rl = st.reels[r];
    rl.stop = (uint8_t)games::randomBelow(STRIP);
    st.stops[r] = rl.stop;
    rl.q0 = rl.q;
    // Ziel: ganzzahlige Position mit Rest = stop, mindestens (3 + r) volle Umdrehungen weiter unten
    float base = floorf(rl.q0) - STRIP * (3 + r);
    float target = base - wrap((int)base - rl.stop);
    rl.q1 = target;

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, (void*)(uintptr_t)r);
    lv_anim_set_exec_cb(&a, reelExec);
    lv_anim_set_values(&a, 0, 1000);
    lv_anim_set_duration(&a, 1300 + r * 380);
    lv_anim_set_completed_cb(&a, reelDone);
    lv_anim_start(&a);
  }
}

// ---------- Gewinnplan ----------

void closeOverlay(lv_event_t* e) { lv_obj_delete((lv_obj_t*)lv_event_get_user_data(e)); }

void onPaytable(lv_event_t*) {
  sound::play(sound::Click);
  lv_obj_t* ov = games::box(st.scr, 0, 0, 320, 240);
  lv_obj_set_style_bg_color(ov, col(BG0), 0);
  lv_obj_set_style_bg_opa(ov, 235, 0);
  lv_obj_add_flag(ov, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(ov, closeOverlay, LV_EVENT_CLICKED, ov);

  lv_obj_t* t = label(ov, "Gewinnplan", &font_bold20, TEXT);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 8);
  for (int s = 0; s < SYM_COUNT; s++) {
    int x = 14 + (s % 2) * 150, y = 40 + (s / 2) * 46;
    for (int k = 0; k < 3; k++) {
      lv_obj_t* im = lv_image_create(ov);
      lv_image_set_src(im, ICONS[s]);
      lv_image_set_scale(im, 160);
      lv_obj_set_pos(im, x - 10 + k * 28, y - 8);
    }
    char buf[12];
    snprintf(buf, sizeof buf, "×%u", PAY3[s]);
    lv_obj_t* l = label(ov, buf, &font_bold16, SYM_COLORS[s]);
    lv_obj_set_pos(l, x + 84, y + 4);
  }
  lv_obj_t* c1 = label(ov, "Kirsche, Kirsche ×2    Kirsche links ×1", &font_text12, TEXT);
  lv_obj_align(c1, LV_ALIGN_TOP_MID, 0, 178);
  lv_obj_t* c2 = label(ov, "5 Linien, je Linie ein Fünftel des Einsatzes. Quote 96,6 %", &font_text10, MUTED);
  lv_obj_align(c2, LV_ALIGN_TOP_MID, 0, 198);
  lv_obj_t* c3 = label(ov, "Tippen zum Schließen", &font_text10, MUTED);
  lv_obj_align(c3, LV_ALIGN_TOP_MID, 0, 218);
}

}  // namespace

void show() {
  lv_obj_t* scr = newScreen();
  st.scr = scr;
  st.balance = header(scr, "Slots", games::backToHome);
  st.spinning = false;

  // Walzenfenster mit Neonrahmen
  lv_obj_t* frame = games::box(scr, WIN_X - 4, WIN_Y - 4, WIN_W + 8, WIN_H + 8);
  lv_obj_set_style_radius(frame, 12, 0);
  lv_obj_set_style_bg_color(frame, col(0x0E0D20), 0);
  lv_obj_set_style_bg_opa(frame, LV_OPA_COVER, 0);
  glow::attach(frame, WIN_W + 8, WIN_H + 8, 12, CYAN);

  for (uint8_t r = 0; r < REELS; r++) {
    Reel& rl = st.reels[r];
    rl.box = games::box(scr, WIN_X + r * (REEL_W + REEL_GAP), WIN_Y, REEL_W, WIN_H);
    lv_obj_set_style_radius(rl.box, 8, 0);
    lv_obj_set_style_clip_corner(rl.box, true, 0);
    lv_obj_set_style_bg_color(rl.box, col(0x16152E), 0);
    lv_obj_set_style_bg_opa(rl.box, LV_OPA_COVER, 0);
    for (int k = 0; k < 4; k++) rl.img[k] = lv_image_create(rl.box);
    rl.stop = st.stops[r];
    rl.q = rl.stop;
    drawReel(r);
  }
  // Schatten oben und unten, damit die Walzen rund wirken
  for (int k = 0; k < 2; k++) {
    lv_obj_t* sh = games::box(scr, WIN_X, k ? WIN_Y + WIN_H - 18 : WIN_Y, WIN_W, 18);
    lv_obj_set_style_bg_color(sh, col(0x0E0D20), 0);
    lv_obj_set_style_bg_opa(sh, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_grad_color(sh, col(0x0E0D20), 0);
    lv_obj_set_style_bg_main_opa(sh, k ? LV_OPA_TRANSP : 200, 0);
    lv_obj_set_style_bg_grad_opa(sh, k ? 200 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_dir(sh, LV_GRAD_DIR_VER, 0);
  }
  st.lines = games::box(scr, WIN_X, WIN_Y, WIN_W, WIN_H);

  // rechte Spalte
  lv_obj_t* wl = label(scr, "Gewinn", &font_text12, MUTED);
  constexpr int RX = 242, RW = 320 - SAFE - RX;  // rechte Spalte
  lv_obj_set_pos(wl, RX + 2, 44);
  st.winValue = label(scr, "–", &font_bold20, MUTED);
  lv_obj_set_pos(st.winValue, RX + 2, 60);
  st.info = label(scr, "5 Linien", &font_text10, MUTED);
  lv_obj_set_pos(st.info, RX + 2, 86);
  lv_label_set_long_mode(st.info, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(st.info, RW);

  st.spin = games::textButton(scr, PINK, RW, 70, "Drehen", &font_bold16, onSpin);
  lv_obj_set_pos(st.spin, RX, 110);

  st.stakeBar = games::stakeBar(scr, &st.stake, 124, nullptr, LINES);  // Einsatz verteilt sich auf 5 Linien
  lv_obj_set_pos(st.stakeBar, SAFE, ROW_Y);
  lv_obj_t* hint = label(scr, "Einsatz", &font_text10, MUTED);
  lv_obj_set_pos(hint, SAFE + 130, ROW_Y + 10);

  lv_obj_t* help = games::textButton(scr, VIOLET, RW, ROW_H, "Gewinne", &font_text12, onPaytable);
  lv_obj_set_pos(help, RX, ROW_Y);

  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace slots
