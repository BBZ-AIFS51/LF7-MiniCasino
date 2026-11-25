#include "common.h"

#include <esp_random.h>
#include <stdio.h>

#include "../app/sound.h"
#include "../app/store.h"
#include "../ui/glow.h"
#include "../ui/theme.h"
#include "../ui/ui.h"

using namespace theme;

namespace games {

uint32_t randomBelow(uint32_t n) {
  if (n <= 1) return 0;
  const uint32_t limit = UINT32_MAX - UINT32_MAX % n;
  uint32_t r;
  do r = esp_random();
  while (r >= limit);
  return r % n;
}

float randomUnit() { return (esp_random() >> 8) / 16777216.0f; }

void credits(char* out, size_t n, uint32_t value, bool plus) {
  char num[16];
  formatCredits(num, sizeof num, value);
  snprintf(out, n, plus ? "+%s" : "%s", num);
}

uint32_t clampStake(uint32_t stake) {
  uint32_t bal = store::balance();
  uint32_t best = STAKES[0];
  for (uint32_t s : STAKES)
    if (s <= bal && s <= stake) best = s;
  return best;
}

// ---------- Einsatzwahl ----------

namespace {
struct StakeData {
  uint32_t* stake;
  lv_obj_t* label;
  lv_event_cb_t onChange;
};

void stakeDelete(lv_event_t* e) { delete (StakeData*)lv_event_get_user_data(e); }

void stakeStep(lv_event_t* e) {
  lv_obj_t* btn = (lv_obj_t*)lv_event_get_current_target(e);
  lv_obj_t* bar = lv_obj_get_parent(btn);
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  bool up = (bool)(uintptr_t)lv_event_get_user_data(e);
  uint32_t cur = *d->stake, next = cur;
  if (up) {
    for (uint32_t s : STAKES)
      if (s > cur) {
        next = s;
        break;
      }
    if (next == cur || next > store::balance()) {
      sound::play(sound::Error);
      return;
    }
  } else {
    for (uint32_t s : STAKES)
      if (s < cur) next = s;
    if (next == cur) {
      sound::play(sound::Error);
      return;
    }
  }
  *d->stake = next;
  sound::play(sound::Click);
  stakeBarRefresh(bar);
  if (d->onChange) d->onChange(e);
}

lv_obj_t* stepButton(lv_obj_t* bar, const char* text, bool up, int x) {
  lv_obj_t* b = lv_button_create(bar);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, 30, 30);
  lv_obj_set_pos(b, x, 2);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_ext_click_area(b, 4);
  lv_obj_center(label(b, text, &font_bold20, TEXT));
  lv_obj_add_event_cb(b, stakeStep, LV_EVENT_CLICKED, (void*)(uintptr_t)up);
  return b;
}
}  // namespace

lv_obj_t* stakeBar(lv_obj_t* parent, uint32_t* stake, int w, lv_event_cb_t onChange) {
  *stake = clampStake(*stake);
  lv_obj_t* bar = box(parent, 0, 0, w, 34);
  lv_obj_set_style_radius(bar, 17, 0);
  lv_obj_set_style_bg_color(bar, col(TILE), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(bar, w, 34, 17, VIOLET), 150, 0);
  stepButton(bar, "–", false, 2);
  stepButton(bar, "+", true, w - 32);
  StakeData* d = new StakeData{stake, label(bar, "", &font_bold16, TEXT), onChange};
  lv_obj_align(d->label, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_user_data(bar, d);
  lv_obj_add_event_cb(bar, stakeDelete, LV_EVENT_DELETE, d);
  stakeBarRefresh(bar);
  return bar;
}

void stakeBarRefresh(lv_obj_t* bar) {
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  char buf[16];
  credits(buf, sizeof buf, *d->stake);
  lv_label_set_text(d->label, buf);
}

void stakeBarEnable(lv_obj_t* bar, bool on) { setEnabled(bar, on); }

void setEnabled(lv_obj_t* obj, bool on) {
  lv_obj_set_style_opa(obj, on ? LV_OPA_COVER : LV_OPA_40, 0);
  if (on) lv_obj_remove_state(obj, LV_STATE_DISABLED);
  else lv_obj_add_state(obj, LV_STATE_DISABLED);
  // Kinder (die Knoepfe) mitsperren
  for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
    lv_obj_t* c = lv_obj_get_child(obj, i);
    if (on) lv_obj_remove_state(c, LV_STATE_DISABLED);
    else lv_obj_add_state(c, LV_STATE_DISABLED);
  }
}

// ---------- Kleinteile ----------

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t* textButton(lv_obj_t* parent, uint32_t accent, int w, int h, const char* text, const lv_font_t* font,
                     lv_event_cb_t cb, void* user) {
  lv_obj_t* b = neonButton(parent, accent, w, h, h / 2);
  lv_obj_t* l = label(b, text, font, TEXT);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, user);
  return b;
}

void backToHome(lv_event_t*) {
  sound::play(sound::Click);
  ui::showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

}  // namespace games
