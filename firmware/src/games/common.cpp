#include "common.h"

#include <esp_random.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

uint32_t clampStake(uint32_t stake, uint32_t step) {
  uint32_t s = stake < store::balance() ? stake : store::balance();
  s -= s % step;
  return s < MIN_STAKE ? MIN_STAKE : s;
}

bool broke() { return store::balance() < MIN_STAKE; }

bool refillIfBroke() {
  if (!broke()) return false;
  sound::play(sound::Error);
  ui::showRefill();
  return true;
}

// ---------- Ziffernfeld ----------

namespace {
struct Pad {
  uint32_t min, max, step;
  AmountCb cb;
  void* user;
  char digits[8];
  bool fresh;  // erste Taste ersetzt den vorgeschlagenen Betrag
  lv_obj_t* value;
  lv_obj_t* hint;
};

uint32_t padValue(const Pad* p) { return (uint32_t)strtoul(p->digits, nullptr, 10); }

uint32_t roundStep(const Pad* p, uint32_t v) { return v - v % p->step; }

void padShow(Pad* p, uint32_t v) {
  snprintf(p->digits, sizeof p->digits, "%lu", (unsigned long)v);
  p->fresh = true;
}

void padRefresh(Pad* p, bool warn = false) {
  char buf[16];
  if (p->digits[0]) formatCredits(buf, sizeof buf, padValue(p));
  else snprintf(buf, sizeof buf, "0");
  lv_label_set_text(p->value, buf);
  lv_obj_set_style_text_color(p->value, col(p->digits[0] ? TEXT : MUTED), 0);
  char lo[16], hi[16], h[48];
  formatCredits(lo, sizeof lo, p->min);
  formatCredits(hi, sizeof hi, p->max);
  if (p->step > 1) snprintf(h, sizeof h, "%s bis %s, in %lu-er Schritten", lo, hi, (unsigned long)p->step);
  else snprintf(h, sizeof h, "%s bis %s", lo, hi);
  lv_label_set_text(p->hint, h);
  lv_obj_set_style_text_color(p->hint, col(warn ? PINK : MUTED), 0);
}

lv_obj_t* padRoot(lv_event_t* e) { return (lv_obj_t*)lv_event_get_user_data(e); }
Pad* padOf(lv_obj_t* root) { return (Pad*)lv_obj_get_user_data(root); }

void padDelete(lv_event_t* e) { delete padOf((lv_obj_t*)lv_event_get_current_target(e)); }

void padClose(lv_obj_t* root) { lv_obj_delete_async(root); }

void onDigit(lv_event_t* e) {
  lv_obj_t* btn = (lv_obj_t*)lv_event_get_current_target(e);
  Pad* p = padOf(padRoot(e));
  char d = (char)(uintptr_t)lv_obj_get_user_data(btn);
  size_t n = p->fresh ? 0 : strlen(p->digits);
  p->fresh = false;
  if (n == 0 && d == '0') {  // keine fuehrenden Nullen
    p->digits[0] = 0;
  } else if (n < 6) {
    p->digits[n] = d;
    p->digits[n + 1] = 0;
  } else {
    sound::play(sound::Error);
    return;
  }
  sound::play(sound::Tick);
  padRefresh(p, padValue(p) > p->max);
}

void onErase(lv_event_t* e) {
  Pad* p = padOf(padRoot(e));
  size_t n = strlen(p->digits);
  if (p->fresh) n = 0;  // vorgeschlagener Betrag: ganz loeschen
  else if (n) n--;
  p->digits[n] = 0;
  p->fresh = false;
  sound::play(sound::Tick);
  padRefresh(p);
}

void onQuick(lv_event_t* e) {
  lv_obj_t* btn = (lv_obj_t*)lv_event_get_current_target(e);
  Pad* p = padOf(padRoot(e));
  uint32_t v = padValue(p);
  switch ((char)(uintptr_t)lv_obj_get_user_data(btn)) {
    case 'h': v /= 2; break;
    case 'd': v *= 2; break;
    default: v = p->max; break;
  }
  if (v > p->max) v = p->max;
  v = roundStep(p, v);
  if (v < p->min) v = p->min;
  padShow(p, v);
  sound::play(sound::Click);
  padRefresh(p);
}

void onOk(lv_event_t* e) {
  lv_obj_t* root = padRoot(e);
  Pad* p = padOf(root);
  uint32_t v = padValue(p);
  if (v > p->max) {  // zu viel: auf das Maximum setzen und zeigen, nicht einfach schliessen
    padShow(p, roundStep(p, p->max));
    sound::play(sound::Error);
    padRefresh(p, true);
    return;
  }
  v = roundStep(p, v);
  if (v < p->min) {
    sound::play(sound::Error);
    padRefresh(p, true);
    return;
  }
  sound::play(sound::Chip);
  AmountCb cb = p->cb;
  void* user = p->user;
  padClose(root);
  cb(v, user);
}

void onCancel(lv_event_t* e) {
  sound::play(sound::Click);
  padClose(padRoot(e));
}

lv_obj_t* key(lv_obj_t* root, int x, int y, int w, int h, uint32_t accent, const char* text, const lv_font_t* font,
              lv_event_cb_t cb, char tag) {
  lv_obj_t* b = neonButton(root, accent, w, h, 12);
  lv_obj_set_pos(b, x, y);
  lv_obj_center(label(b, text, font, TEXT));
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, root);
  lv_obj_set_user_data(b, (void*)(uintptr_t)tag);
  return b;
}
}  // namespace

void askAmount(const char* title, uint32_t current, uint32_t min, uint32_t max, uint32_t step, AmountCb cb,
               void* user) {
  if (!step) step = 1;
  Pad* p = new Pad{min, max, step, cb, user, {}, true, nullptr, nullptr};
  padShow(p, current);

  // deckt den Bildschirm ab und faengt alle Beruehrungen ab
  lv_obj_t* root = lv_obj_create(lv_screen_active());
  lv_obj_remove_style_all(root);
  lv_obj_set_size(root, 320, 240);
  lv_obj_set_style_bg_color(root, col(BG0), 0);
  lv_obj_set_style_bg_opa(root, 244, 0);
  lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(root, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_user_data(root, p);
  lv_obj_add_event_cb(root, padDelete, LV_EVENT_DELETE, nullptr);

  // links: Titel, Betrag, Bereich, Schnellwahl, Abbrechen
  lv_obj_t* t = label(root, title, &font_text14, MUTED);
  lv_obj_set_pos(t, 14, 14);
  lv_obj_t* field = box(root, 12, 38, 132, 56);
  lv_obj_set_style_radius(field, 16, 0);
  lv_obj_set_style_bg_color(field, col(TILE), 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  glow::attach(field, 132, 56, 16, CYAN);
  p->value = label(field, "", &font_bold28, TEXT);
  lv_obj_align(p->value, LV_ALIGN_RIGHT_MID, -12, 1);
  p->hint = label(root, "", &font_text10, MUTED);
  lv_obj_set_width(p->hint, 132);
  lv_label_set_long_mode(p->hint, LV_LABEL_LONG_MODE_WRAP);
  lv_obj_set_pos(p->hint, 14, 100);

  key(root, 12, 136, 40, 36, VIOLET, "½", &font_bold16, onQuick, 'h');
  key(root, 58, 136, 40, 36, VIOLET, "×2", &font_bold16, onQuick, 'd');
  key(root, 104, 136, 40, 36, GOLD, "Max", &font_text14, onQuick, 'm');
  key(root, 12, 186, 132, 38, LINE, "Abbrechen", &font_text14, onCancel, 0);

  // rechts: Ziffern 1-9, darunter Loeschen, 0, OK
  constexpr int KX = 154, KY = 16, KW = 46, KH = 46, KG = 6;  // rechts bleiben 16 px bis zum Rand
  for (int i = 0; i < 9; i++) {
    char txt[2] = {(char)('1' + i), 0};
    key(root, KX + (i % 3) * (KW + KG), KY + (i / 3) * (KH + KG), KW, KH, CYAN, txt, &font_bold20, onDigit,
        (char)('1' + i));
  }
  constexpr int LY = KY + 3 * (KH + KG);
  key(root, KX, LY, KW, KH, VIOLET, "←", &font_bold20, onErase, 0);
  key(root, KX + KW + KG, LY, KW, KH, CYAN, "0", &font_bold20, onDigit, '0');
  key(root, KX + 2 * (KW + KG), LY, KW, KH, PINK, "OK", &font_bold16, onOk, 0);

  padRefresh(p);
}

// ---------- Einsatzwahl ----------

namespace {
struct StakeData {
  uint32_t* stake;
  lv_obj_t* label;
  void (*onChange)();
  uint32_t step;
};

void stakeDelete(lv_event_t* e) { delete (StakeData*)lv_event_get_user_data(e); }

void stakeSet(lv_obj_t* bar, uint32_t value) {
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  *d->stake = value;
  stakeBarRefresh(bar);
  if (d->onChange) d->onChange();
}

void stakeStep(lv_event_t* e) {
  lv_obj_t* btn = (lv_obj_t*)lv_event_get_current_target(e);
  lv_obj_t* bar = lv_obj_get_parent(btn);
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  bool up = (bool)(uintptr_t)lv_event_get_user_data(e);
  uint32_t cur = *d->stake, next = cur;
  uint32_t top = store::balance() - store::balance() % d->step;
  if (up) {
    for (uint32_t s : STAKES)
      if (s > cur) {
        next = s;
        break;
      }
    if (next > top) next = top;  // letzte Stufe: alles, was da ist
    if (next <= cur) {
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
  sound::play(sound::Click);
  stakeSet(bar, next);
}

void stakeTyped(uint32_t value, void* bar) { stakeSet((lv_obj_t*)bar, value); }

void stakeEdit(lv_event_t* e) {
  lv_obj_t* bar = lv_obj_get_parent((lv_obj_t*)lv_event_get_current_target(e));
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  if (refillIfBroke()) return;
  sound::play(sound::Click);
  askAmount("Einsatz", *d->stake, MIN_STAKE, store::balance() - store::balance() % d->step, d->step, stakeTyped, bar);
}

lv_obj_t* stepButton(lv_obj_t* bar, const char* text, bool up, int x) {
  lv_obj_t* b = lv_button_create(bar);
  lv_obj_remove_style_all(b);
  lv_obj_set_size(b, 28, 28);
  lv_obj_set_pos(b, x, 3);
  lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(b, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
  lv_obj_set_ext_click_area(b, 4);
  lv_obj_center(label(b, text, &font_bold20, TEXT));
  lv_obj_add_event_cb(b, stakeStep, LV_EVENT_CLICKED, (void*)(uintptr_t)up);
  return b;
}
}  // namespace

lv_obj_t* stakeBar(lv_obj_t* parent, uint32_t* stake, int w, void (*onChange)(), uint32_t step) {
  if (!step) step = 1;
  *stake = clampStake(*stake, step);
  lv_obj_t* bar = box(parent, 0, 0, w, 34);
  lv_obj_set_style_radius(bar, 17, 0);
  lv_obj_set_style_bg_color(bar, col(TILE), 0);
  lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
  lv_obj_set_style_opa(glow::attach(bar, w, 34, 17, VIOLET), 150, 0);
  stepButton(bar, "–", false, 2);
  stepButton(bar, "+", true, w - 30);

  // Betrag in einem dunklen Feld: sieht aus wie zum Eintippen, und ist es auch
  lv_obj_t* field = lv_button_create(bar);
  lv_obj_remove_style_all(field);
  lv_obj_set_size(field, w - 62, 26);
  lv_obj_align(field, LV_ALIGN_CENTER, 0, 0);
  lv_obj_set_style_radius(field, 13, 0);
  lv_obj_set_style_bg_color(field, col(BG0), 0);
  lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(field, col(0x2A2850), LV_STATE_PRESSED);
  lv_obj_set_style_border_width(field, 1, 0);
  lv_obj_set_style_border_color(field, col(LINE), 0);
  lv_obj_add_event_cb(field, stakeEdit, LV_EVENT_CLICKED, nullptr);

  StakeData* d = new StakeData{stake, label(field, "", &font_bold16, TEXT), onChange, step};
  lv_obj_center(d->label);
  lv_obj_set_user_data(bar, d);
  lv_obj_add_event_cb(bar, stakeDelete, LV_EVENT_DELETE, d);
  stakeBarRefresh(bar);
  return bar;
}

void stakeBarRefresh(lv_obj_t* bar) {
  StakeData* d = (StakeData*)lv_obj_get_user_data(bar);
  char buf[16];
  credits(buf, sizeof buf, *d->stake);
  lv_obj_set_style_text_font(d->label, strlen(buf) > 5 ? &font_text12 : &font_bold16, 0);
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

void settle(GameId game, uint32_t stake, uint32_t payout, lv_obj_t* balanceLabel) {
  if (payout) store::setBalance(store::balance() + payout);
  store::roundDone(game, stake, payout);
  if (balanceLabel) updateBalance(balanceLabel);
  if (payout >= stake * 10 && payout) sound::play(sound::BigWin);
  else if (payout > stake) sound::play(sound::Win);
  else if (payout == stake && payout) sound::play(sound::Chip);
  else sound::play(sound::Lose);
}

void backToHome(lv_event_t*) {
  sound::play(sound::Click);
  ui::showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

}  // namespace games
