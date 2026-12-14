#include "settings.h"

#include <Arduino.h>
#include <stdio.h>

#include "../app/hal.h"
#include "../app/sound.h"
#include "../app/store.h"
#include "../app/web.h"
#include "../games/common.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace settings {
namespace {

lv_style_t stTrack, stIndicator, stKnob, stSwitchOn;
bool stylesReady = false;
lv_obj_t* musicNote = nullptr;

struct {
  lv_obj_t* qr = nullptr;
  lv_obj_t* info = nullptr;
  lv_obj_t* clients = nullptr;
  lv_timer_t* timer = nullptr;
} wv;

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

lv_obj_t* toggle(lv_obj_t* scr, int x, int y, bool on, lv_event_cb_t cb) {
  lv_obj_t* sw = lv_switch_create(scr);
  lv_obj_remove_style_all(sw);
  lv_obj_add_style(sw, &stTrack, LV_PART_MAIN);
  lv_obj_add_style(sw, &stSwitchOn, (lv_style_selector_t)LV_PART_INDICATOR | LV_STATE_CHECKED);
  lv_obj_add_style(sw, &stTrack, LV_PART_INDICATOR);
  lv_obj_add_style(sw, &stKnob, LV_PART_KNOB);
  lv_obj_set_style_pad_all(sw, -3, LV_PART_KNOB);  // Knopf innen im Schalter
  lv_obj_set_size(sw, 50, 26);
  lv_obj_set_pos(sw, x, y);
  lv_obj_set_ext_click_area(sw, 8);
  if (on) lv_obj_add_state(sw, LV_STATE_CHECKED);
  lv_obj_add_event_cb(sw, cb, LV_EVENT_VALUE_CHANGED, nullptr);
  return sw;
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

void onRefresh(lv_event_t*) {
  sound::play(sound::Click);
  ui::refreshScreen();
}

// ---------- Web-Admin ----------

void webRefresh() {
  char buf[160];
  bool on = web::on();
  if (on) {
    snprintf(buf, sizeof buf, "WLAN  %s\nPasswort  %s\n\nDann im Browser:\n%s", web::ssid(), web::password(),
             web::url());
    // Zum Verbinden mit der Handy-Kamera: WLAN-QR-Code
    char qr[96];
    snprintf(qr, sizeof qr, "WIFI:T:WPA;S:%s;P:%s;;", web::ssid(), web::password());
    lv_qrcode_update(wv.qr, qr, strlen(qr));
    lv_obj_remove_flag(wv.qr, LV_OBJ_FLAG_HIDDEN);
  } else {
    snprintf(buf, sizeof buf, "Aus. Einschalten, dann das Handy mit dem WLAN des Casinos verbinden "
                              "(QR-Code scannen) und die Adresse im Browser öffnen.");
    lv_obj_add_flag(wv.qr, LV_OBJ_FLAG_HIDDEN);
  }
  lv_label_set_text(wv.info, buf);
  int n = web::clients();
  if (on) snprintf(buf, sizeof buf, n == 1 ? "1 Gerät verbunden" : "%d Geräte verbunden", n);
  else buf[0] = 0;
  lv_label_set_text(wv.clients, buf);
}

void webTick(lv_timer_t*) { webRefresh(); }

void onWebSwitch(lv_event_t* e) {
  bool on = lv_obj_has_state((lv_obj_t*)lv_event_get_current_target(e), LV_STATE_CHECKED);
  sound::play(sound::Click);
  web::setOn(on);
  webRefresh();
}

void onWebBack(lv_event_t*) {
  sound::play(sound::Click);
  show();
}

// Der Bildschirm kann auch anders verschwinden (Karte aufgelegt): Zeitgeber immer mit ihm loeschen
void onWebGone(lv_event_t*) {
  if (wv.timer) lv_timer_delete(wv.timer);
  wv.timer = nullptr;
}

void showWeb() {
  lv_obj_t* scr = newScreen();
  header(scr, "Web-Admin", onWebBack);

  // QR-Code auf hellem Grund, sonst erkennt ihn die Kamera schlecht
  wv.qr = lv_qrcode_create(scr);
  lv_qrcode_set_size(wv.qr, 112);
  lv_qrcode_set_dark_color(wv.qr, col(BG0));
  lv_qrcode_set_light_color(wv.qr, col(0xFFFFFF));
  lv_obj_set_style_border_color(wv.qr, col(0xFFFFFF), 0);
  lv_obj_set_style_border_width(wv.qr, 6, 0);
  lv_obj_set_pos(wv.qr, SAFE + 2, 52);

  lv_obj_t* t = label(scr, "WLAN", &font_text16, TEXT);
  lv_obj_set_pos(t, 146, 50);
  toggle(scr, 320 - SAFE - 52, 48, web::on(), onWebSwitch);

  wv.info = label(scr, "", &font_text12, MUTED);
  lv_obj_set_width(wv.info, 320 - SAFE - 146);
  lv_label_set_long_mode(wv.info, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(wv.info, 146, 84);
  wv.clients = label(scr, "", &font_text10, CYAN);
  lv_obj_set_pos(wv.clients, 146, 200);

  lv_obj_t* note = label(scr, "Konten, Kontostände, Namen und Statistik im Browser verwalten.", &font_text10, MUTED);
  lv_obj_set_width(note, 128);
  lv_label_set_long_mode(note, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(note, SAFE + 2, 186);

  webRefresh();
  wv.timer = lv_timer_create(webTick, 1500, nullptr);
  lv_obj_add_event_cb(scr, onWebGone, LV_EVENT_DELETE, nullptr);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

void onOpenWeb(lv_event_t*) {
  sound::play(sound::Click);
  showWeb();
}

lv_obj_t* slider(lv_obj_t* scr, int y, uint8_t value, lv_event_cb_t cb) {
  lv_obj_t* s = lv_slider_create(scr);
  lv_obj_remove_style_all(s);
  lv_obj_add_style(s, &stTrack, LV_PART_MAIN);
  lv_obj_add_style(s, &stIndicator, LV_PART_INDICATOR);
  lv_obj_add_style(s, &stKnob, LV_PART_KNOB);
  lv_obj_set_size(s, 124, 8);
  lv_obj_set_pos(s, 320 - SAFE - 4 - 124, y + 10);  // Knopf steht 4 px ueber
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
  ui::setWhere(ui::Where::Other);
  const store::Settings& cfg = store::settings();
  lv_obj_t* scr = newScreen();
  header(scr, "Einstellungen", onBack);

  char buf[48];
  const char* file = sound::musicFile();
  if (file) snprintf(buf, sizeof buf, "%s von der SD-Karte, in Schleife", file + 1);
  else snprintf(buf, sizeof buf, sound::sdReady() ? "keine start.mp3 auf der Karte" : "keine SD-Karte gefunden");
  musicNote = row(scr, 44, "Musik", buf);
  toggle(scr, 320 - SAFE - 52, 46, cfg.music, onMusic);

  row(scr, 82, "Musik-Lautstärke", nullptr);
  slider(scr, 82, cfg.musicVol, onMusicVol);
  row(scr, 114, "Klänge", nullptr);
  slider(scr, 114, cfg.fxVol, onFxVol);

  row(scr, 146, "Bildschirm", "Nachbild löschen");
  lv_obj_t* fresh = games::textButton(scr, CYAN, 104, 30, "Auffrischen", &font_text14, onRefresh);
  lv_obj_set_pos(fresh, 320 - SAFE - 104, 148);
  lv_obj_t* flip = games::textButton(scr, VIOLET, 76, 30, "Drehen", &font_text14, onFlip);
  lv_obj_set_pos(flip, 320 - SAFE - 104 - 8 - 76, 148);

  row(scr, 186, "Web-Admin", web::on() ? "WLAN ist an" : "Konten im Browser verwalten");
  lv_obj_t* open = games::textButton(scr, CYAN, 96, 30, "Öffnen", &font_text14, onOpenWeb);
  lv_obj_set_pos(open, 320 - SAFE - 96, 188);

  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace settings
