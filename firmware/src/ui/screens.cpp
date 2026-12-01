// Startbildschirm, Spielauswahl, Anmelden per Karte.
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
#include "../games/plinko.h"
#include "../games/dice.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace ui {

// Reihenfolge wie games::GameId (Statistik)
const GameInfo GAMES[GAME_COUNT] = {
    {"Roulette", &img_roulette, PINK}, {"Slots", &img_slots, CYAN},   {"Blackjack", &img_blackjack, PINK},
    {"Mines", &img_mines, CYAN},       {"Crash", &img_crash, PINK},   {"Hi-Lo", &img_hilo, CYAN},
    {"Plinko", &img_plinko, PINK},     {"Würfel", &img_dice, CYAN},
};

namespace {
Where where = Where::Splash;
uint32_t seenRevision = 0;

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
  where = Where::Splash;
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

void onBroke(lv_event_t*) {
  if (!games::broke()) return;
  sound::play(sound::Click);
  showRefill();
}

void onPlayer(lv_event_t*) {
  sound::play(sound::Click);
  showProfile();
}

}  // namespace

void showHome(lv_screen_load_anim_t anim) {
  where = Where::Home;
  seenRevision = store::revision();
  lv_obj_t* scr = newScreen();
  header(scr, nullptr, nullptr, onOpenSettings, onBroke, onPlayer);

  if (games::broke()) {
    // Konto leer: Hinweis statt "Spiel wählen", pulsiert und fuehrt zum Nachschub
    lv_obj_t* row = lv_button_create(scr);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 320 - 2 * SAFE, 20);
    lv_obj_set_pos(row, SAFE, 39);
    lv_obj_t* l = label(row, "Pleite! Hier tippen für neue Chips  →", &font_text12, PINK);
    lv_obj_align(l, LV_ALIGN_LEFT_MID, 0, 0);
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
    lv_obj_set_pos(hint, SAFE, 42);
  }

  // 4 x 2 Kacheln, 12 px vom Rand weg
  constexpr int COLS = 4, GAP = 8, TW = (320 - 2 * SAFE - (COLS - 1) * GAP) / COLS, TH = 78, TY = 60;
  for (int i = 0; i < GAME_COUNT; i++) {
    const GameInfo& g = GAMES[i];
    lv_obj_t* tile = neonButton(scr, g.accent, TW, TH);
    lv_obj_set_pos(tile, SAFE + (i % COLS) * (TW + GAP), TY + (i / COLS) * (TH + GAP));

    lv_obj_t* icon = lv_image_create(tile);
    lv_image_set_src(icon, g.icon);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 5);

    lv_obj_t* name = label(tile, g.name, &font_text14, TEXT);
    lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -7);

    lv_obj_add_event_cb(tile, onTile, LV_EVENT_CLICKED, (void*)(intptr_t)i);
  }
  lv_screen_load_anim(scr, anim, 240, 0, true);
}

void showGame(int id) {
  where = Where::Game;
  switch (id) {
    case games::ROULETTE: roulette::show(); break;
    case games::SLOTS: slots::show(); break;
    case games::BLACKJACK: blackjack::show(); break;
    case games::MINES: mines::show(); break;
    case games::CRASH: crash::show(); break;
    case games::HILO: hilo::show(); break;
    case games::PLINKO: plinko::show(); break;
    case games::DICE: dice::show(); break;
    default: showHome(LV_SCR_LOAD_ANIM_FADE_IN); break;
  }
}

void setWhere(Where w) { where = w; }
bool busy() { return where == Where::Game; }

void cardTapped(const uint8_t* uid, uint8_t len) {
  char buf[64];
  int idx = store::findCard(uid, len);
  bool fresh = idx < 0;
  if (fresh) idx = store::addCard(uid, len);
  if (idx < 0) {
    sound::play(sound::Error);
    toast("Kein Platz mehr für neue Karten", RED);
    return;
  }
  const char* name = store::account(idx).name;
  Serial.printf("Karte: Konto %d (%s)%s\n", idx, name, fresh ? ", neu" : "");
  if (idx == store::current()) {
    sound::play(sound::Click);
    snprintf(buf, sizeof buf, "Du bist schon angemeldet, %s", name);
    toast(buf, CYAN);
    return;
  }
  if (where == Where::Game) {
    // mitten in einer Runde nicht das Konto unter den Fuessen wegziehen
    sound::play(sound::Error);
    toast("Erst zurück zur Spielauswahl, dann die Karte auflegen", GOLD);
    seenRevision = store::revision();
    return;
  }
  store::select(idx);
  sound::play(sound::Chip);
  if (fresh) {
    char num[16];
    formatCredits(num, sizeof num, store::balance());
    snprintf(buf, sizeof buf, "Neue Karte: %s mit %s Chips", name, num);
  } else {
    snprintf(buf, sizeof buf, "Hallo, %s!", name);
  }
  showHome(LV_SCR_LOAD_ANIM_FADE_IN);
  toast(buf, GREEN);
}

void poll() {
  if (store::revision() == seenRevision) return;
  seenRevision = store::revision();
  refreshHeaderBalance();
  // Name oder Kontostand vom Web-Admin geaendert: Startseite neu aufbauen
  if (where == Where::Home) showHome(LV_SCR_LOAD_ANIM_NONE);
}

void begin() {
  theme::init();
  showSplash();
}

}  // namespace ui
