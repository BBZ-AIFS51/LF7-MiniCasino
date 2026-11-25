#include "cards.h"

#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"

using namespace theme;

namespace cards {

const char* rankText(uint8_t rank) {
  static const char* names[] = {"", "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "B", "D", "K", "A"};
  return rank <= 14 ? names[rank] : "?";
}

void Shoe::shuffle() {
  size_ = decks_ * 52;
  for (uint16_t i = 0; i < size_; i++) cards_[i] = i % 52;
  // Fisher-Yates mit dem Hardware-Zufall
  for (uint16_t i = size_ - 1; i > 0; i--) {
    uint16_t j = games::randomBelow(i + 1);
    uint8_t t = cards_[i];
    cards_[i] = cards_[j];
    cards_[j] = t;
  }
  pos_ = 0;
}

Card Shoe::draw() {
  if (size_ == 0 || pos_ >= size_) shuffle();
  uint8_t v = cards_[pos_++];
  return Card{(uint8_t)(v % 13 + 2), (uint8_t)(v / 13)};
}

Card randomCard() {
  uint8_t v = games::randomBelow(52);
  return Card{(uint8_t)(v % 13 + 2), (uint8_t)(v / 13)};
}

namespace {

const lv_image_dsc_t* suitImage(uint8_t s, bool large) {
  static const lv_image_dsc_t* const small[] = {&img_suit_spade_s, &img_suit_heart_s, &img_suit_diamond_s,
                                                &img_suit_club_s};
  static const lv_image_dsc_t* const big[] = {&img_suit_spade_l, &img_suit_heart_l, &img_suit_diamond_l,
                                              &img_suit_club_l};
  return large ? big[s & 3] : small[s & 3];
}

void drawFace(lv_obj_t* card, Card c, bool large) {
  int w = large ? LARGE_W : SMALL_W, h = large ? LARGE_H : SMALL_H;
  uint32_t color = isRedSuit(c.suit) ? PINK : CYAN;
  lv_obj_set_style_bg_color(card, col(0x1B1A36), 0);
  lv_obj_set_style_opa(glow::attach(card, w, h, 7, color), 210, 0);
  lv_obj_t* r = label(card, rankText(c.rank), large ? &font_bold20 : &font_bold16, color);
  lv_obj_set_pos(r, large ? 7 : 5, large ? 4 : 2);
  lv_obj_t* s = lv_image_create(card);
  lv_image_set_src(s, suitImage(c.suit, false));
  lv_obj_set_pos(s, large ? 7 : 5, large ? 28 : 21);
  lv_obj_t* big = lv_image_create(card);
  lv_image_set_src(big, suitImage(c.suit, true));
  lv_obj_align(big, LV_ALIGN_BOTTOM_RIGHT, large ? -7 : -3, large ? -7 : -3);
}

void drawBack(lv_obj_t* card, bool large) {
  int w = large ? LARGE_W : SMALL_W, h = large ? LARGE_H : SMALL_H;
  lv_obj_set_style_bg_color(card, col(0x2B2163), 0);
  lv_obj_set_style_opa(glow::attach(card, w, h, 7, VIOLET), 220, 0);
  lv_obj_t* inner = games::box(card, 5, 5, w - 10, h - 10);
  lv_obj_set_style_radius(inner, 4, 0);
  lv_obj_set_style_border_width(inner, 1, 0);
  lv_obj_set_style_border_color(inner, col(VIOLET), 0);
  lv_obj_set_style_border_opa(inner, LV_OPA_50, 0);
  lv_obj_t* chip = lv_image_create(card);
  lv_image_set_src(chip, &img_chip);
  lv_obj_center(chip);
}

struct FlipData {
  Card card;
  bool large;
  bool swapped;
};

void flipExec(void* var, int32_t v) {
  lv_obj_t* o = (lv_obj_t*)var;
  // v: 0..512, bis 256 zuklappen, dann mit der Vorderseite wieder aufklappen
  FlipData* d = (FlipData*)lv_obj_get_user_data(o);
  if (v >= 256 && d && !d->swapped) {
    d->swapped = true;
    lv_obj_clean(o);
    drawFace(o, d->card, d->large);
  }
  int32_t s = v < 256 ? 256 - v : v - 256;
  lv_obj_set_style_transform_scale_x(o, s < 8 ? 8 : s, 0);
}

void flipDone(lv_anim_t* a) {
  lv_obj_t* o = (lv_obj_t*)a->var;
  lv_obj_set_style_transform_scale_x(o, 256, 0);
  delete (FlipData*)lv_obj_get_user_data(o);
  lv_obj_set_user_data(o, nullptr);
}

void moveX(void* var, int32_t v) { lv_obj_set_x((lv_obj_t*)var, v); }
void moveY(void* var, int32_t v) { lv_obj_set_y((lv_obj_t*)var, v); }

}  // namespace

lv_obj_t* create(lv_obj_t* parent, Card c, bool faceUp, bool large) {
  lv_obj_t* card = games::box(parent, 0, 0, large ? LARGE_W : SMALL_W, large ? LARGE_H : SMALL_H);
  lv_obj_set_style_radius(card, 7, 0);
  lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
  lv_obj_set_style_transform_pivot_x(card, LV_PCT(50), 0);
  lv_obj_set_style_transform_pivot_y(card, LV_PCT(50), 0);
  if (faceUp) drawFace(card, c, large);
  else drawBack(card, large);
  return card;
}

void reveal(lv_obj_t* card, Card c) {
  bool large = lv_obj_get_width(card) == LARGE_W;
  lv_obj_set_user_data(card, new FlipData{c, large, false});
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, card);
  lv_anim_set_exec_cb(&a, flipExec);
  lv_anim_set_values(&a, 0, 512);
  lv_anim_set_duration(&a, 320);
  lv_anim_set_completed_cb(&a, flipDone);
  lv_anim_start(&a);
}

void slideIn(lv_obj_t* card, int x, int y, int fromX, int fromY, uint32_t delay) {
  lv_obj_set_pos(card, fromX, fromY);
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, card);
  lv_anim_set_duration(&a, 260);
  lv_anim_set_delay(&a, delay);
  lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
  lv_anim_set_exec_cb(&a, moveX);
  lv_anim_set_values(&a, fromX, x);
  lv_anim_start(&a);
  lv_anim_set_exec_cb(&a, moveY);
  lv_anim_set_values(&a, fromY, y);
  lv_anim_start(&a);
}

}  // namespace cards
