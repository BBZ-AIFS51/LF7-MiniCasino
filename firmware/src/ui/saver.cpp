// Anmeldebildschirm, Bildschirmschoner und "Auffrischen".
// Das Display ist ein LCD (IPS): zeigt es lange dasselbe Bild, bleibt ein schwaches Nachbild. Dagegen hilft,
// nichts lange stehen zu lassen (Schoner mit wanderndem Logo, Licht gedimmt, spaeter aus) und das Bild ab und zu
// mit wechselnden Vollfarben aufzufrischen.
#include <Arduino.h>
#include <stdio.h>

#include "../app/funk.h"
#include "../app/hal.h"
#include "../app/sound.h"
#include "../app/store.h"
#include "../games/common.h"
#include "settings.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace ui {
namespace {

constexpr uint32_t SAVER_MS = 3 * 60 * 1000;    // so lange ohne Beruehrung, dann Schoner
constexpr uint32_t OFF_MS = 15 * 60 * 1000;     // dann Licht aus und abmelden
constexpr uint32_t REFRESH_MS = 2 * 60 * 1000;  // so lange laeuft "Auffrischen"
constexpr uint8_t LIGHT_ON = 210, LIGHT_DIM = 40;

struct {
  lv_obj_t* overlay = nullptr;  // Schoner oder Auffrischen, liegt ueber allem
  lv_obj_t* logo = nullptr;
  lv_obj_t* hint = nullptr;
  bool refreshing = false, dark = false;
  uint32_t started = 0;
  int16_t x = 40, y = 60, dx = 1, dy = 1;
  uint8_t colorStep = 0;
  lv_obj_t* readerState = nullptr;  // Anmeldebildschirm: Kartenleser da?
} sv;

void closeOverlay() {
  if (sv.overlay) lv_obj_delete(sv.overlay);
  sv.overlay = sv.logo = sv.hint = nullptr;
  sv.refreshing = sv.dark = false;
  hal::setBacklight(LIGHT_ON);
}

void onOverlayTap(lv_event_t*) {
  closeOverlay();
  hal::touched();  // der Tipper zaehlt als Aktivitaet, sonst kommt der Schoner sofort wieder
}

lv_obj_t* overlay(uint32_t color) {
  lv_obj_t* o = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, 320, 240);
  lv_obj_set_style_bg_color(o, col(color), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_event_cb(o, onOverlayTap, LV_EVENT_PRESSED, nullptr);
  return o;
}

void showSaver() {
  sv.overlay = overlay(0x000000);
  sv.logo = lv_image_create(sv.overlay);
  lv_image_set_src(sv.logo, &img_logo);
  lv_obj_set_style_opa(sv.logo, 150, 0);
  sv.hint = label(sv.overlay, "Tippen oder Karte auflegen", &font_text12, 0x5A5880);
  sv.started = millis();
  hal::setBacklight(LIGHT_DIM);
}

// Vollfarben im Wechsel: jeder Bildpunkt muss mal ganz hell und ganz dunkel sein
const uint32_t REFRESH_COLORS[] = {0x000000, 0xFFFFFF, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF, 0x000000, 0x808080};

void tick(lv_timer_t*) {
  uint32_t now = millis(), idle = now - hal::lastTouch();
  if (sv.readerState) {
    bool ok = funk::cardReader();
    lv_label_set_text(sv.readerState, ok ? "Kartenleser verbunden" : "Kartenleser nicht gefunden");
    lv_obj_set_style_text_color(sv.readerState, col(ok ? GREEN : PINK), 0);
  }
  if (sv.refreshing) {
    lv_obj_set_style_bg_color(sv.overlay, col(REFRESH_COLORS[sv.colorStep++ % 8]), 0);
    if (now - sv.started > REFRESH_MS) closeOverlay();
    return;
  }
  if (!sv.overlay && idle > SAVER_MS) showSaver();
  if (sv.overlay && !sv.dark && idle > OFF_MS) {
    // lange niemand da: Licht aus und abmelden, damit keiner mit fremdem Konto weiterspielt
    sv.dark = true;
    hal::setBacklight(0);
    if (store::current() != 0 && !busy()) {
      store::select(0);
      showHome(LV_SCR_LOAD_ANIM_NONE);  // fuehrt zur Anmeldung
    }
  }
}

void move(lv_timer_t*) {
  if (!sv.overlay || sv.refreshing || !sv.logo) return;
  // Logo wandert langsam und prallt an den Raendern ab: kein Bildpunkt bleibt lange gleich
  sv.x += sv.dx;
  sv.y += sv.dy;
  if (sv.x < 0 || sv.x > 320 - 227) sv.dx = -sv.dx;
  if (sv.y < 0 || sv.y > 240 - 100) sv.dy = -sv.dy;
  lv_obj_set_pos(sv.logo, sv.x, sv.y);
  lv_obj_set_pos(sv.hint, sv.x + 40, sv.y + 80);
}

void onLoginSettings(lv_event_t*) {
  sound::play(sound::Click);
  settings::show();
}

void onLoginGone(lv_event_t*) { sv.readerState = nullptr; }

void pulseExec(void* obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)obj, v, 0); }

}  // namespace

void saverBegin() {
  lv_timer_create(tick, 1000, nullptr);
  lv_timer_create(move, 60, nullptr);
}

void saverWake() {
  hal::touched();
  if (sv.overlay && !sv.refreshing) closeOverlay();
}

void refreshScreen() {
  closeOverlay();
  sv.overlay = overlay(0x000000);
  lv_obj_t* l = label(sv.overlay, "Bildschirm wird aufgefrischt …\nTippen beendet", &font_text14, 0x808080);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_center(l);
  sv.refreshing = true;
  sv.started = millis();
  sv.colorStep = 0;
  hal::setBacklight(255);
}

void showLogin() {
  setWhere(Where::Login);
  lv_obj_t* scr = newScreen();
  lv_obj_t* logo = lv_image_create(scr);
  lv_image_set_src(logo, &img_logo);
  lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 18);

  // Karten-Zeichen: Rechteck mit Funkwellen, pulsiert
  lv_obj_t* cardIcon = lv_obj_create(scr);
  lv_obj_remove_style_all(cardIcon);
  lv_obj_set_size(cardIcon, 46, 32);
  lv_obj_align(cardIcon, LV_ALIGN_TOP_MID, 0, 100);
  lv_obj_set_style_radius(cardIcon, 6, 0);
  lv_obj_set_style_border_width(cardIcon, 2, 0);
  lv_obj_set_style_border_color(cardIcon, col(CYAN), 0);
  lv_obj_t* chipMark = lv_obj_create(cardIcon);  // Chip auf der Karte
  lv_obj_remove_style_all(chipMark);
  lv_obj_set_size(chipMark, 10, 8);
  lv_obj_set_pos(chipMark, 7, 9);
  lv_obj_set_style_radius(chipMark, 2, 0);
  lv_obj_set_style_bg_color(chipMark, col(CYAN), 0);
  lv_obj_set_style_bg_opa(chipMark, LV_OPA_COVER, 0);
  lv_obj_t* t = label(scr, "Karte an den Leser halten", &font_text16, TEXT);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 142);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, cardIcon);
  lv_anim_set_exec_cb(&a, pulseExec);
  lv_anim_set_values(&a, 80, 255);
  lv_anim_set_duration(&a, 800);
  lv_anim_set_playback_duration(&a, 800);
  lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
  lv_anim_start(&a);

  sv.readerState = label(scr, "", &font_text12, MUTED);
  lv_obj_align(sv.readerState, LV_ALIGN_TOP_MID, 0, 166);
  lv_obj_add_event_cb(sv.readerState, onLoginGone, LV_EVENT_DELETE, nullptr);

  lv_obj_t* gear = games::textButton(scr, VIOLET, 120, 30, "Einstellungen", &font_text12, onLoginSettings);
  lv_obj_align(gear, LV_ALIGN_BOTTOM_MID, 0, -SAFE - 4);

  tick(nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_FADE_IN, 240, 0, true);
}

}  // namespace ui
