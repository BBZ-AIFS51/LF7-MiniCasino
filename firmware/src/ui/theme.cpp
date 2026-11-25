#include "theme.h"

#include <stdio.h>
#include <string.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "glow.h"

namespace {
lv_style_t stScreen, stHeader, stTile, stTilePressed;
lv_style_transition_dsc_t trans;
const lv_style_prop_t transProps[] = {LV_STYLE_BG_COLOR, LV_STYLE_PROP_INV};
bool ready = false;

constexpr lv_opa_t GLOW_IDLE = 165, GLOW_PRESSED = 255;

// Der Neon-Rahmen ist das erste Kind des Knopfs und leuchtet beim Druecken voll auf.
void onNeonPress(lv_event_t* e) {
  lv_obj_t* b = (lv_obj_t*)lv_event_get_current_target(e);
  lv_obj_t* frame = lv_obj_get_child(b, 0);
  if (!frame) return;
  bool down = lv_event_get_code(e) == LV_EVENT_PRESSED;
  lv_obj_set_style_opa(frame, down ? GLOW_PRESSED : GLOW_IDLE, 0);
}

void onRefill(lv_event_t* e) {
  if (store::balance() >= 10) return;
  store::setBalance(store::START_BALANCE);
  theme::updateBalance((lv_obj_t*)lv_event_get_user_data(e));
  sound::play(sound::Start);
}
}  // namespace

namespace theme {

void init() {
  if (ready) return;
  ready = true;

  lv_style_init(&stScreen);
  lv_style_set_bg_color(&stScreen, col(BG0));
  lv_style_set_bg_opa(&stScreen, LV_OPA_COVER);
  lv_style_set_bg_image_src(&stScreen, &img_bg);  // fertig gerasterter Verlauf, ohne Stufen
  lv_style_set_text_color(&stScreen, col(TEXT));
  lv_style_set_text_font(&stScreen, &font_text14);

  lv_style_init(&stHeader);
  lv_style_set_bg_color(&stHeader, col(BG1));
  lv_style_set_bg_opa(&stHeader, LV_OPA_80);
  lv_style_set_border_width(&stHeader, 0);
  lv_style_set_radius(&stHeader, 0);
  lv_style_set_pad_all(&stHeader, 0);

  lv_style_transition_dsc_init(&trans, transProps, lv_anim_path_ease_out, 140, 0, nullptr);

  lv_style_init(&stTile);
  lv_style_set_bg_color(&stTile, col(TILE));
  lv_style_set_bg_opa(&stTile, LV_OPA_COVER);
  lv_style_set_border_width(&stTile, 0);
  lv_style_set_pad_all(&stTile, 0);
  lv_style_set_transition(&stTile, &trans);

  lv_style_init(&stTilePressed);
  lv_style_set_bg_color(&stTilePressed, col(0x24224A));
}

lv_obj_t* newScreen() {
  lv_obj_t* scr = lv_obj_create(nullptr);
  lv_obj_add_style(scr, &stScreen, 0);
  lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  return scr;
}

lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color) {
  lv_obj_t* l = lv_label_create(parent);
  lv_label_set_text(l, text);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, col(color), 0);
  return l;
}

lv_obj_t* header(lv_obj_t* scr, const char* title, lv_event_cb_t onBack, lv_event_cb_t onSettings) {
  lv_obj_t* bar = lv_obj_create(scr);
  lv_obj_add_style(bar, &stHeader, 0);
  lv_obj_set_size(bar, 320, 36);
  lv_obj_set_pos(bar, 0, 0);
  lv_obj_remove_flag(bar, LV_OBJ_FLAG_SCROLLABLE);

  // duenne Neonlinie von Pink nach Cyan unter der Kopfzeile
  lv_obj_t* line = lv_obj_create(scr);
  lv_obj_remove_style_all(line);
  lv_obj_set_size(line, 320, 2);
  lv_obj_set_pos(line, 0, 36);
  lv_obj_set_style_bg_opa(line, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(line, col(PINK), 0);
  lv_obj_set_style_bg_grad_color(line, col(CYAN), 0);
  lv_obj_set_style_bg_grad_dir(line, LV_GRAD_DIR_HOR, 0);
  lv_obj_set_style_opa(line, LV_OPA_70, 0);

  if (onBack) {
    lv_obj_t* back = lv_button_create(bar);
    lv_obj_remove_style_all(back);
    lv_obj_set_size(back, 44, 36);
    lv_obj_set_pos(back, 0, 0);
    lv_obj_set_ext_click_area(back, 6);
    lv_obj_t* icon = lv_image_create(back);
    lv_image_set_src(icon, &img_back);
    lv_obj_center(icon);
    lv_obj_set_style_opa(back, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_add_event_cb(back, onBack, LV_EVENT_CLICKED, nullptr);
  } else {
    lv_obj_t* avatar = lv_obj_create(bar);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, 24, 24);
    lv_obj_set_pos(avatar, 9, 6);
    glow::attach(avatar, 24, 24, 12, PINK, true);
    char initial[2] = {store::playerName()[0], 0};
    lv_obj_t* l = label(avatar, initial, &font_text14, 0x2A0716);
    lv_obj_center(l);
    lv_obj_t* name = label(bar, store::playerName(), &font_text14, TEXT);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 41, 0);
  }

  if (title) {
    lv_obj_t* t = label(bar, title, &font_text16, TEXT);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 0);
  }

  lv_obj_t* pill = lv_obj_create(bar);
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, 96, 24);
  lv_obj_align(pill, LV_ALIGN_RIGHT_MID, -8, 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_opa(glow::attach(pill, 96, 24, 12, CYAN), 150, 0);
  lv_obj_t* chip = lv_image_create(pill);
  lv_image_set_src(chip, &img_chip);
  lv_obj_align(chip, LV_ALIGN_LEFT_MID, -2, 0);
  lv_obj_t* bal = label(pill, "", &font_text14, TEXT);
  lv_obj_align(bal, LV_ALIGN_RIGHT_MID, -10, 1);
  updateBalance(bal);
  if (onSettings) {
    lv_obj_t* gear = lv_button_create(bar);
    lv_obj_remove_style_all(gear);
    lv_obj_set_size(gear, 34, 34);
    lv_obj_align(gear, LV_ALIGN_RIGHT_MID, -110, 0);
    lv_obj_set_ext_click_area(gear, 6);
    lv_obj_t* icon = lv_image_create(gear);
    lv_image_set_src(icon, &img_gear);
    lv_obj_center(icon);
    lv_obj_set_style_opa(gear, LV_OPA_60, LV_STATE_PRESSED);
    lv_obj_add_event_cb(gear, onSettings, LV_EVENT_CLICKED, nullptr);
  }

  // Gast pleite: lange auf den Kontostand druecken fuellt wieder auf (bis es Karten und Admin gibt)
  lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(pill, onRefill, LV_EVENT_LONG_PRESSED, bal);
  return bal;
}

lv_obj_t* neonButton(lv_obj_t* parent, uint32_t accent, int w, int h, int radius) {
  lv_obj_t* b = lv_button_create(parent);
  lv_obj_add_style(b, &stTile, 0);
  lv_obj_add_style(b, &stTilePressed, LV_STATE_PRESSED);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, radius, 0);
  lv_obj_remove_flag(b, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_opa(glow::attach(b, w, h, radius, accent), GLOW_IDLE, 0);
  lv_obj_add_event_cb(b, onNeonPress, LV_EVENT_PRESSED, nullptr);
  lv_obj_add_event_cb(b, onNeonPress, LV_EVENT_RELEASED, nullptr);
  lv_obj_add_event_cb(b, onNeonPress, LV_EVENT_PRESS_LOST, nullptr);
  return b;
}

void formatCredits(char* out, size_t n, uint32_t value) {
  char digits[12];
  snprintf(digits, sizeof digits, "%lu", (unsigned long)value);
  size_t len = strlen(digits), o = 0;
  for (size_t i = 0; i < len && o + 1 < n; i++) {
    if (i && (len - i) % 3 == 0 && o + 2 < n) out[o++] = '.';
    out[o++] = digits[i];
  }
  out[o] = 0;
}

void showCredits(lv_obj_t* balanceLabel, uint32_t value) {
  char buf[16];
  formatCredits(buf, sizeof buf, value);
  lv_label_set_text(balanceLabel, buf);
}

void updateBalance(lv_obj_t* balanceLabel) { showCredits(balanceLabel, store::balance()); }

}  // namespace theme
