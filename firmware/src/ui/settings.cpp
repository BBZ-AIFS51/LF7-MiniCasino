#include "settings.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/hal.h"
#include "../app/sound.h"
#include "../app/store.h"
#include "../games/common.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace settings {
namespace {

lv_style_t stTrack, stIndicator, stKnob, stSwitchOn;
bool stylesReady = false;
lv_obj_t* musicNote = nullptr;

void initStyles() {
  if (stylesReady) return;
  stylesReady = true;
  lv_style_init(&stTrack);
  lv_style_set_bg_opa(&stTrack, LV_OPA_COVER);
  lv_style_set_bg_color(&stTrack, col(LINE));
  lv_style_set_radius(&stTrack, LV_RADIUS_CIRCLE);
  lv_style_init(&stIndicator);
  lv_style_set_bg_opa(&stIndicator, LV_OPA_COVER);
  lv_style_set_bg_color(&stIndicator, col(CYAN));
  lv_style_set_radius(&stIndicator, LV_RADIUS_CIRCLE);
  lv_style_init(&stKnob);
  lv_style_set_bg_opa(&stKnob, LV_OPA_COVER);
  lv_style_set_bg_color(&stKnob, col(TEXT));
  lv_style_set_radius(&stKnob, LV_RADIUS_CIRCLE);
  lv_style_set_pad_all(&stKnob, 3);
  lv_style_init(&stSwitchOn);
  lv_style_set_bg_color(&stSwitchOn, col(PINK));
}

lv_obj_t* row(lv_obj_t* scr, int y, const char* title, const char* sub) {
  lv_obj_t* t = label(scr, title, &font_text16, TEXT);
  lv_obj_set_pos(t, 14, y);
  lv_obj_t* s = nullptr;
  if (sub) {
    s = label(scr, sub, &font_text10, MUTED);
    lv_obj_set_pos(s, 14, y + 20);
  }
  return s;
}

void onMusic(lv_event_t* e) {
  lv_obj_t* sw = (lv_obj_t*)lv_event_get_current_target(e);
  bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
  store::settings().music = on;
  store::saveSettings();
  sound::setMusic(on);
  sound::play(sound::Click);
}

void onMusicVol(lv_event_t* e) {
  uint8_t v = lv_slider_get_value((lv_obj_t*)lv_event_get_current_target(e));
  store::settings().musicVol = v;
  sound::setMusicVolume(v);
}

void onFxVol(lv_event_t* e) {
  uint8_t v = lv_slider_get_value((lv_obj_t*)lv_event_get_current_target(e));
  store::settings().fxVol = v;
  sound::setFxVolume(v);
}

// Beim Loslassen speichern und zur Probe einen Klang spielen
void onRelease(lv_event_t*) {
  store::saveSettings();
  sound::play(sound::Chip);
}

void onFlip(lv_event_t*) {
  hal::flipRotation();
  sound::play(sound::Whoosh);
}

void onBack(lv_event_t*) {
  sound::play(sound::Click);
  ui::showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

lv_obj_t* slider(lv_obj_t* scr, int y, uint8_t value, lv_event_cb_t cb) {
  lv_obj_t* s = lv_slider_create(scr);
  lv_obj_remove_style_all(s);
  lv_obj_add_style(s, &stTrack, LV_PART_MAIN);
  lv_obj_add_style(s, &stIndicator, LV_PART_INDICATOR);
  lv_obj_add_style(s, &stKnob, LV_PART_KNOB);
  lv_obj_set_size(s, 130, 8);
  lv_obj_set_pos(s, 172, y + 10);
  lv_obj_set_ext_click_area(s, 14);
  lv_slider_set_range(s, 0, 100);
  lv_slider_set_value(s, value, LV_ANIM_OFF);
  lv_obj_add_event_cb(s, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  lv_obj_add_event_cb(s, onRelease, LV_EVENT_RELEASED, nullptr);
  return s;
}

}  // namespace

void show() {
  initStyles();
  const store::Settings& cfg = store::settings();
  lv_obj_t* scr = newScreen();
  header(scr, "Einstellungen", onBack);

  char buf[48];
  const char* file = sound::musicFile();
  if (file) snprintf(buf, sizeof buf, "%s von der SD-Karte, in Schleife", file + 1);
  else snprintf(buf, sizeof buf, sound::sdReady() ? "keine start.mp3 auf der Karte" : "keine SD-Karte gefunden");
  musicNote = row(scr, 50, "Musik", buf);
  lv_obj_t* sw = lv_switch_create(scr);
  lv_obj_remove_style_all(sw);
  lv_obj_add_style(sw, &stTrack, LV_PART_MAIN);
  lv_obj_add_style(sw, &stSwitchOn, LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_style(sw, &stTrack, LV_PART_INDICATOR);
  lv_obj_add_style(sw, &stKnob, LV_PART_KNOB);
  lv_obj_set_style_pad_all(sw, -3, LV_PART_KNOB);  // Knopf innen im Schalter
  lv_obj_set_size(sw, 50, 26);
  lv_obj_set_pos(sw, 254, 52);
  lv_obj_set_ext_click_area(sw, 8);
  if (cfg.music) lv_obj_add_state(sw, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw, onMusic, LV_EVENT_VALUE_CHANGED, nullptr);

  row(scr, 96, "Musik-Lautstärke", nullptr);
  slider(scr, 96, cfg.musicVol, onMusicVol);
  row(scr, 134, "Klänge", nullptr);
  slider(scr, 134, cfg.fxVol, onFxVol);

  row(scr, 174, "Bild drehen", "falls das Display im Gehäuse kopfsteht");
  lv_obj_t* flip = games::textButton(scr, VIOLET, 96, 32, "Drehen", &font_text14, onFlip);
  lv_obj_set_pos(flip, 208, 176);

  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace settings
