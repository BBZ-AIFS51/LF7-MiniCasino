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

namespace {
lv_obj_t* liveBalance = nullptr;  // Kontostand der aktuellen Kopfzeile

void onBalanceDeleted(lv_event_t* e) {
  if (lv_event_get_target(e) == liveBalance) liveBalance = nullptr;
}

// Wischen nach rechts wirkt wie der Zurueck-Knopf
void onGesture(lv_event_t* e) {
  lv_indev_t* in = lv_indev_active();
  if (!in || lv_indev_get_gesture_dir(in) != LV_DIR_RIGHT) return;
  lv_event_cb_t back = (lv_event_cb_t)lv_event_get_user_data(e);
  lv_indev_wait_release(in);
  back(e);
}

lv_obj_t* iconButton(lv_obj_t* bar, const lv_image_dsc_t* img, int w, lv_event_cb_t cb) {
  lv_obj_t* b = lv_button_create(bar);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, w, 28);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_bg_color(b, col(TILE), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(b, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(b, 1, 0);
  lv_obj_set_style_border_color(b, col(LINE), 0);
  lv_obj_set_ext_click_area(b, 8);  // die Ecke zaehlt mit
  lv_obj_t* icon = lv_image_create(b);
  lv_image_set_src(icon, img);
  lv_obj_center(icon);
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, nullptr);
  return b;
}
}  // namespace

lv_obj_t* header(lv_obj_t* scr, const char* title, lv_event_cb_t onBack, lv_event_cb_t onSettings,
                 lv_event_cb_t onBalance, lv_event_cb_t onPlayer) {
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
    // als Knopf sichtbar und etwas vom Rand weg, damit man ihn im Gehaeuse gut trifft
    lv_obj_t* back = iconButton(bar, &img_back, 46, onBack);
    lv_obj_set_pos(back, SAFE, 4);
    lv_obj_add_event_cb(scr, onGesture, LV_EVENT_GESTURE, (void*)onBack);
  } else {
    lv_obj_t* who = lv_button_create(bar);
    lv_obj_remove_style_all(who);
    lv_obj_set_size(who, 132, 30);
    lv_obj_set_pos(who, SAFE, 3);
    lv_obj_set_style_radius(who, 15, 0);
    lv_obj_set_style_bg_color(who, col(0x2A2850), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(who, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_t* avatar = lv_obj_create(who);
    lv_obj_remove_style_all(avatar);
    lv_obj_set_size(avatar, 24, 24);
    lv_obj_set_pos(avatar, 3, 3);
    glow::attach(avatar, 24, 24, 12, PINK, true);
    char initial[3] = {store::playerName()[0], 0, 0};
    if ((uint8_t)initial[0] >= 0xC2) initial[1] = store::playerName()[1];  // Umlaut am Anfang
    lv_obj_t* l = label(avatar, initial, &font_text14, 0x2A0716);
    lv_obj_center(l);
    lv_obj_t* name = label(who, store::playerName(), &font_text14, TEXT);
    lv_obj_set_width(name, 100);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_align(name, LV_ALIGN_LEFT_MID, 33, 0);
    if (onPlayer) {
      lv_obj_set_ext_click_area(who, 6);
      lv_obj_add_event_cb(who, onPlayer, LV_EVENT_CLICKED, nullptr);
    } else {
      lv_obj_remove_flag(who, LV_OBJ_FLAG_CLICKABLE);
    }
  }

  if (title) {
    lv_obj_t* t = label(bar, title, &font_text16, TEXT);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 0);
  }

  lv_obj_t* pill = lv_obj_create(bar);
  lv_obj_remove_style_all(pill);
  lv_obj_set_size(pill, 96, 24);
  lv_obj_align(pill, LV_ALIGN_RIGHT_MID, -SAFE, 0);
  lv_obj_remove_flag(pill, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_opa(glow::attach(pill, 96, 24, 12, CYAN), 150, 0);
  lv_obj_t* chip = lv_image_create(pill);
  lv_image_set_src(chip, &img_chip);
  lv_obj_align(chip, LV_ALIGN_LEFT_MID, -2, 0);
  lv_obj_t* bal = label(pill, "", &font_text14, TEXT);
  lv_obj_align(bal, LV_ALIGN_RIGHT_MID, -10, 1);
  updateBalance(bal);
  liveBalance = bal;
  if (store::current() == 0) lv_obj_add_flag(pill, LV_OBJ_FLAG_HIDDEN);  // niemand angemeldet: kein Kontostand
  lv_obj_add_event_cb(bal, onBalanceDeleted, LV_EVENT_DELETE, nullptr);
  if (onSettings) {
    lv_obj_t* gear = iconButton(bar, &img_gear, 36, onSettings);
    lv_obj_align(gear, LV_ALIGN_RIGHT_MID, -SAFE - 96 - 8, 0);
  }

  if (onBalance) {
    lv_obj_add_flag(pill, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(pill, 6);
    lv_obj_add_event_cb(pill, onBalance, LV_EVENT_CLICKED, nullptr);
  }
  return bal;
}

void refreshHeaderBalance() {
  if (liveBalance) updateBalance(liveBalance);
}

namespace {
lv_obj_t* toastObj = nullptr;
void toastGone(lv_anim_t*) {
  if (toastObj) lv_obj_delete(toastObj);
  toastObj = nullptr;
}
void toastFade(void* obj, int32_t v) { lv_obj_set_style_opa((lv_obj_t*)obj, v, 0); }
}  // namespace

void toast(const char* text, uint32_t color) {
  if (toastObj) {
    lv_anim_delete(toastObj, toastFade);
    lv_obj_delete(toastObj);
  }
  lv_obj_t* t = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(t);
  lv_obj_set_style_bg_color(t, col(BG1), 0);
  lv_obj_set_style_bg_opa(t, 245, 0);
  lv_obj_set_style_radius(t, 16, 0);
  lv_obj_set_style_border_width(t, 1, 0);
  lv_obj_set_style_border_color(t, col(color), 0);
  lv_obj_set_style_pad_hor(t, 14, 0);
  lv_obj_set_style_pad_ver(t, 7, 0);
  lv_obj_set_size(t, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* l = label(t, text, &font_text14, color);
  lv_obj_set_style_max_width(l, 270, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_align(t, LV_ALIGN_TOP_MID, 0, 44);
  toastObj = t;
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, t);
  lv_anim_set_exec_cb(&a, toastFade);
  lv_anim_set_values(&a, 255, 0);
  lv_anim_set_duration(&a, 400);
  lv_anim_set_delay(&a, 2200);
  lv_anim_set_completed_cb(&a, toastGone);
  lv_anim_start(&a);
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
