// Startbildschirm, Spielauswahl und vorlaeufige Spielseiten.
#include <Arduino.h>
#include <esp_random.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "settings.h"
#include "../games/common.h"
#include "../games/roulette.h"
#include "../games/slots.h"
#include "../games/blackjack.h"
#include "../games/crash.h"
#include "../games/hilo.h"
#include "../games/mines.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace ui {

const GameInfo GAMES[GAME_COUNT] = {
    {"Roulette", &img_roulette, PINK, "Rad drehen, auf Farbe oder Zahl setzen", "kommt in Schritt 3"},
    {"Slots", &img_slots, CYAN, "Drei Walzen, fünf Gewinnlinien", "kommt in Schritt 4"},
    {"Blackjack", &img_blackjack, PINK, "Näher an 21 als der Dealer", "kommt in Schritt 4"},
    {"Mines", &img_mines, CYAN, "Diamanten finden, Minen meiden", "kommt in Schritt 4"},
    {"Crash", &img_crash, PINK, "Aussteigen, bevor es kracht", "kommt in Schritt 4"},
    {"Hi-Lo", &img_hilo, CYAN, "Höher oder tiefer?", "kommt in Schritt 4"},
};

namespace {

// ---------- Startbildschirm ----------

void flickerExec(void* obj, int32_t v) {
  // wie eine Leuchtroehre, die anspringt
  static const uint8_t seq[] = {0, 200, 30, 0, 230, 70, 255, 120, 255, 255, 255};
  lv_obj_set_style_opa((lv_obj_t*)obj, seq[v / 100], 0);
}

void pulseExec(void* obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)obj, v, 0); }

// Schriftzug unter dem Logo: flackert ab und zu wie eine Leuchtroehre mit Wackelkontakt
const uint8_t FLICKER_A[] = {255, 30, 220, 0, 0, 190, 50, 255};
const uint8_t FLICKER_B[] = {255, 140, 255, 110, 255, 255, 255, 255};
const uint8_t* flickerSeq = FLICKER_A;

void editionExec(void* obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)obj, flickerSeq[v], 0); }

void flicker(lv_obj_t* obj, uint32_t delay) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, obj);
  lv_anim_set_exec_cb(&a, editionExec);
  lv_anim_set_values(&a, 0, 7);
  lv_anim_set_duration(&a, 380);
  lv_anim_set_delay(&a, delay);
  lv_anim_start(&a);
}

void editionTimer(lv_timer_t* t) {
  flickerSeq = esp_random() % 3 ? FLICKER_B : FLICKER_A;  // meist kurz zucken, manchmal ganz aus
  flicker((lv_obj_t*)lv_timer_get_user_data(t), 0);
  lv_timer_set_period(t, 2200 + esp_random() % 5000);
}

void editionDeleted(lv_event_t* e) { lv_timer_delete((lv_timer_t*)lv_event_get_user_data(e)); }

void onSplashTap(lv_event_t*) {
  sound::play(sound::Whoosh);
  showHome(LV_SCR_LOAD_ANIM_FADE_IN);
}

void showSplash() {
  lv_obj_t* scr = newScreen();
  lv_obj_t* logo = lv_image_create(scr);
  lv_image_set_src(logo, &img_logo);
  lv_obj_align(logo, LV_ALIGN_CENTER, 0, -26);
  lv_obj_set_style_opa(logo, 0, 0);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, logo);
  lv_anim_set_exec_cb(&a, flickerExec);
  lv_anim_set_values(&a, 0, 1000);
  lv_anim_set_duration(&a, 1100);
  lv_anim_set_delay(&a, 250);
  lv_anim_start(&a);

  lv_obj_t* edition = lv_image_create(scr);
  lv_image_set_src(edition, &img_edition);
  lv_obj_align(edition, LV_ALIGN_CENTER, 0, 20);
  lv_obj_set_style_opa(edition, 0, 0);
  flickerSeq = FLICKER_A;
  flicker(edition, 1500);  // springt nach dem Logo an
  lv_timer_t* ft = lv_timer_create(editionTimer, 4500, edition);
  lv_obj_add_event_cb(edition, editionDeleted, LV_EVENT_DELETE, ft);

  lv_obj_t* hint = label(scr, "Tippe, um zu starten", &font_text14, MUTED);
  lv_obj_align(hint, LV_ALIGN_CENTER, 0, 58);
  lv_obj_set_style_opa(hint, 0, 0);
  lv_anim_t p;
  lv_anim_init(&p);
  lv_anim_set_var(&p, hint);
  lv_anim_set_exec_cb(&p, pulseExec);
  lv_anim_set_values(&p, 60, 255);
  lv_anim_set_duration(&p, 1000);
  lv_anim_set_delay(&p, 1300);
  lv_anim_set_playback_duration(&p, 1000);
  lv_anim_set_repeat_count(&p, LV_ANIM_REPEAT_INFINITE);
  lv_anim_set_path_cb(&p, lv_anim_path_ease_in_out);
  lv_anim_start(&p);

  lv_obj_t* ver = label(scr, "von Felix Grad & Nikita Lupalo  ·  LF7  ·  v12", &font_text12, 0x5A5880);
  lv_obj_align(ver, LV_ALIGN_BOTTOM_MID, 0, -10);

  lv_obj_add_flag(scr, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(scr, onSplashTap, LV_EVENT_CLICKED, nullptr);
  lv_screen_load(scr);
  // Laeuft keine Hintergrundmusik (aus oder keine Datei), gibt es den eingebauten Jingle
  if (!store::settings().music || !sound::musicFile()) sound::play(sound::Start);
}

// ---------- Spielauswahl ----------

void onTile(lv_event_t* e) {
  int id = (int)(intptr_t)lv_event_get_user_data(e);
  Serial.printf("Spiel %s\n", GAMES[id].name);
  sound::play(sound::Click);
  showGame(id);
}

void onOpenSettings(lv_event_t*) {
  sound::play(sound::Click);
  settings::show();
}

void onBackHome(lv_event_t*) {
  sound::play(sound::Click);
  showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

void onBroke(lv_event_t*) {
  if (!games::broke()) return;
  sound::play(sound::Click);
  showRefill();
}

}  // namespace

void showHome(lv_screen_load_anim_t anim) {
  lv_obj_t* scr = newScreen();
  header(scr, nullptr, nullptr, onOpenSettings, onBroke);

  if (games::broke()) {
    // Konto leer: Hinweis statt "Spiel wählen", pulsiert und fuehrt zum Nachschub
    lv_obj_t* row = lv_button_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 320, 20);
    lv_obj_set_pos(row, 0, 39);
    lv_obj_t* l = label(row, "Pleite! Hier tippen für neue Chips  →", &font_text12, PINK);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 12, 0);
    lv_obj_add_event_cb(row, onBroke, LV_EVENT_CLICKED, nullptr);
    lv_anim_t p;
    lv_anim_init(&p);
    lv_anim_set_var(&p, l);
    lv_anim_set_exec_cb(&p, pulseExec);
    lv_anim_set_values(&p, 110, 255);
    lv_anim_set_duration(&p, 700);
    lv_anim_set_playback_duration(&p, 700);
    lv_anim_set_repeat_count(&p, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&p);
  } else {
    lv_obj_t* hint = label(scr, "Spiel wählen", &font_text12, MUTED);
    lv_obj_set_pos(hint, 12, 42);
  }

  for (int i = 0; i < GAME_COUNT; i++) {
    const GameInfo& g = GAMES[i];
    lv_obj_t* tile = neonButton(scr, g.accent, 93, 84);
    lv_obj_set_pos(tile, 12 + (i % 3) * 101, 60 + (i / 3) * 90);

    lv_obj_t* icon = lv_image_create(tile);
    lv_image_set_src(icon, g.icon);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 2);

    lv_obj_t* name = label(tile, g.name, &font_text14, TEXT);
    lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -8);

    lv_obj_add_event_cb(tile, onTile, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  lv_screen_load_anim(scr, anim, 240, 0, true);
}

// Fertige Spiele starten direkt, die anderen zeigen vorerst eine Vorschau.
void showGame(int id) {
  switch (id) {
    case 0: roulette::show(); return;
    case 1: slots::show(); return;
    case 2: blackjack::show(); return;
    case 3: mines::show(); return;
    case 4: crash::show(); return;
    case 5: hilo::show(); return;
    default: break;
  }
  const GameInfo& g = GAMES[id];
  lv_obj_t* scr = newScreen();
  header(scr, g.name, onBackHome);

  lv_obj_t* icon = lv_image_create(scr);
  lv_image_set_src(icon, g.icon);
  lv_obj_align(icon, LV_ALIGN_CENTER, 0, -22);

  lv_obj_t* teaser = label(scr, g.teaser, &font_text16, TEXT);
  lv_obj_align(teaser, LV_ALIGN_CENTER, 0, 40);
  lv_obj_t* soon = label(scr, g.comesIn, &font_text12, g.accent);
  lv_obj_align(soon, LV_ALIGN_CENTER, 0, 64);

  lv_obj_t* back = neonButton(scr, g.accent, 140, 36, 18);
  lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -14);
  lv_obj_t* bl = label(back, "Zur Auswahl", &font_text14, TEXT);
  lv_obj_center(bl);
  lv_obj_add_event_cb(back, onBackHome, LV_EVENT_CLICKED, nullptr);

  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

void begin() {
  theme::init();
  showSplash();
}

}  // namespace ui
