// Nachschub, wenn das Konto leer ist: zur Strafe 250-mal tippen, dann gibt es wieder 1.000 Chips.
// Beide Zahlen stehen in den Einstellungen (Web-Admin).
#include <Arduino.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../games/common.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace ui {
namespace {

uint16_t taps = 0;     // bleibt, auch wenn man zwischendurch rausgeht
int tapsAccount = -1;  // fuer wen gezaehlt wird; bei einem anderen Konto faengt es von vorn an

uint16_t goal() { return store::settings().refillTaps ? store::settings().refillTaps : 1; }
uint32_t reward() { return store::settings().refillReward; }

struct {
  lv_obj_t* balance;
  lv_obj_t* title;
  lv_obj_t* text;
  lv_obj_t* arc;
  lv_obj_t* count;
  lv_obj_t* sub;
  const char* stage;
  bool done;
  uint32_t doneAt;
} rs;

const char* stageText(uint16_t n) {
  static char first[96];
  uint32_t g = goal();
  if (n == 0) {
    char num[16];
    formatCredits(num, sizeof num, reward());
    snprintf(first, sizeof first, "Zur Strafe %u-mal auf den Kreis tippen. Dann gibt es wieder %s Chips.",
             (unsigned)g, num);
    return first;
  }
  if (n * 4 < g) return "Ganz ruhig weitertippen. Jeder Tipper zählt.";
  if (n * 2 < g) return "Ein Viertel ist geschafft.";
  if (n * 4 < g * 3) return "Halbzeit! Die Finger halten durch.";
  if (n * 10 < g * 9) return "Drei Viertel. Jetzt nicht aufhören.";
  return "Gleich geschafft!";
}

void refresh() {
  char buf[8];
  snprintf(buf, sizeof buf, "%u", taps);
  lv_label_set_text(rs.count, buf);
  lv_arc_set_value(rs.arc, taps);
  const char* s = stageText(taps);
  if (s != rs.stage) {
    rs.stage = s;
    lv_label_set_text(rs.text, s);
  }
}

void finish() {
  uint16_t n = taps;
  taps = 0;
  rs.done = true;
  rs.doneAt = millis();
  store::refilled(reward(), n);
  updateBalance(rs.balance);
  lv_arc_set_value(rs.arc, goal());
  lv_obj_set_style_arc_color(rs.arc, col(GREEN), LV_PART_INDICATOR);
  lv_label_set_text(rs.title, "Geschafft!");
  lv_obj_set_style_text_color(rs.title, col(GREEN), 0);
  char num[16], buf[80];
  formatCredits(num, sizeof num, reward());
  snprintf(buf, sizeof buf, "%s Chips sind wieder auf dem Konto. Diesmal mit Plan setzen.", num);
  lv_label_set_text(rs.text, buf);
  lv_label_set_text(rs.count, "Weiter");
  lv_obj_set_style_text_font(rs.count, &font_bold20, 0);
  lv_label_set_text(rs.sub, "zur Spielauswahl");
  sound::play(sound::BigWin);
  Serial.printf("Nachschub: +%lu, Konto %lu\n", (unsigned long)reward(), (unsigned long)store::balance());
}

void onTap(lv_event_t*) {
  if (rs.done) {
    // kurz warten, damit der Schwung vom Tippen nicht gleich weiterschaltet
    if (millis() - rs.doneAt < 1200) return;
    sound::play(sound::Click);
    showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
    return;
  }
  taps++;
  if (taps >= goal()) {
    refresh();
    finish();
    return;
  }
  sound::play(taps % 50 == 0 ? sound::Chip : sound::Tick);
  refresh();
}

void onBack(lv_event_t*) {
  sound::play(sound::Click);
  showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

}  // namespace

void showRefill() {
  lv_obj_t* scr = newScreen();
  setWhere(Where::Other);
  rs = {};
  rs.balance = header(scr, "Nachschub", onBack);
  if (tapsAccount != store::current()) taps = 0;
  tapsAccount = store::current();
  if (taps >= goal()) taps = goal() - 1;  // Ziel wurde im Admin kleiner gemacht

  rs.title = label(scr, "Pleite!", &font_bold28, PINK);
  lv_obj_set_pos(rs.title, 14, 52);
  rs.text = label(scr, "", &font_text12, MUTED);
  lv_obj_set_width(rs.text, 138);
  lv_label_set_long_mode(rs.text, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(rs.text, 14, 92);
  lv_obj_t* gl = label(scr, "Gutschrift", &font_text10, MUTED);
  lv_obj_set_pos(gl, 14, 176);
  char plus[16];
  games::credits(plus, sizeof plus, reward(), true);
  lv_obj_t* gv = label(scr, plus, &font_bold20, GOLD);
  lv_obj_set_pos(gv, 14, 190);

  // Fortschrittsring um den Tipp-Kreis
  constexpr int CX = 228, CY = 134, RING = 156, BTN = 120;  // Ring bleibt 14 px vom Rand weg
  rs.arc = lv_arc_create(scr);
  lv_obj_remove_style_all(rs.arc);  // sonst liegt ein weisses Feld hinter dem Ring
  lv_obj_set_size(rs.arc, RING, RING);
  lv_obj_set_pos(rs.arc, CX - RING / 2, CY - RING / 2);
  lv_arc_set_rotation(rs.arc, 270);
  lv_arc_set_bg_angles(rs.arc, 0, 360);
  lv_arc_set_range(rs.arc, 0, goal());
  lv_obj_remove_flag(rs.arc, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_opa(rs.arc, LV_OPA_TRANSP, LV_PART_KNOB);
  lv_obj_set_style_arc_width(rs.arc, 7, LV_PART_MAIN);
  lv_obj_set_style_arc_color(rs.arc, col(LINE), LV_PART_MAIN);
  lv_obj_set_style_arc_width(rs.arc, 7, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(rs.arc, col(CYAN), LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(rs.arc, true, LV_PART_INDICATOR);

  lv_obj_t* btn = neonButton(scr, PINK, BTN, BTN, BTN / 2);
  lv_obj_set_pos(btn, CX - BTN / 2, CY - BTN / 2);
  // schon beim Aufsetzen zaehlen, nicht erst beim Loslassen: schnelles Tippen geht so besser
  lv_obj_add_event_cb(btn, onTap, LV_EVENT_PRESSED, nullptr);
  rs.count = label(btn, "", &font_bold40, TEXT);
  lv_obj_align(rs.count, LV_ALIGN_CENTER, 0, -8);
  char of[24], gnum[16];
  formatCredits(gnum, sizeof gnum, goal());
  snprintf(of, sizeof of, "von %s", gnum);
  rs.sub = label(btn, of, &font_text12, MUTED);
  lv_obj_align(rs.sub, LV_ALIGN_CENTER, 0, 24);

  refresh();
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace ui
