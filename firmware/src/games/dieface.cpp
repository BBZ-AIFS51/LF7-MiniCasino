#include "dieface.h"

#include "../ui/glow.h"
#include "../ui/theme.h"
#include "common.h"

using namespace theme;

namespace dieface {
namespace {

// Augen je Wert als Bitmaske ueber 7 Plaetze:
// 0 oben links, 1 oben rechts, 2 Mitte links, 3 Mitte, 4 Mitte rechts, 5 unten links, 6 unten rechts
constexpr uint8_t PIPS[7] = {0, 0x08, 0x41, 0x49, 0x63, 0x6B, 0x77};
constexpr int PIP_COL[7] = {0, 2, 0, 1, 2, 0, 2};
constexpr int PIP_ROW[7] = {0, 0, 1, 1, 1, 2, 2};
constexpr uint32_t BODY = 0x1B1A36;

int radiusFor(int size) { return size / 5; }

}  // namespace

lv_obj_t* create(lv_obj_t* parent, int size, int value, uint32_t color) {
  int r = radiusFor(size);
  lv_obj_t* die = games::box(parent, 0, 0, size, size);
  lv_obj_set_style_radius(die, r, 0);
  lv_obj_set_style_bg_color(die, col(BODY), 0);
  lv_obj_set_style_bg_opa(die, LV_OPA_COVER, 0);
  lv_obj_set_style_transform_pivot_x(die, size / 2, 0);
  lv_obj_set_style_transform_pivot_y(die, size / 2, 0);
  glow::attach(die, size, size, r, color);
  // Augen auf einem 3x3-Raster um die Mitte
  int d = size / 6, gap = size * 27 / 100;
  for (int i = 0; i < 7; i++) {
    int cx = size / 2 + (PIP_COL[i] - 1) * gap, cy = size / 2 + (PIP_ROW[i] - 1) * gap;
    lv_obj_t* p = games::box(die, cx - d / 2, cy - d / 2, d, d);
    lv_obj_set_style_radius(p, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(p, col(TEXT), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
  }
  setValue(die, value);
  return die;
}

void setValue(lv_obj_t* die, int value) {
  if (value < 1 || value > 6) value = 1;
  lv_obj_set_user_data(die, (void*)(uintptr_t)value);
  for (int i = 0; i < 7; i++) lv_obj_set_flag(lv_obj_get_child(die, i + 1), LV_OBJ_FLAG_HIDDEN, !(PIPS[value] >> i & 1));
}

int value(lv_obj_t* die) { return (int)(uintptr_t)lv_obj_get_user_data(die); }

void setColor(lv_obj_t* die, uint32_t color) {
  int size = lv_obj_get_style_width(die, LV_PART_MAIN);
  lv_image_set_src(lv_obj_get_child(die, 0), glow::frame(size, size, radiusFor(size), color));
}

void tumble(lv_obj_t* die) {
  setValue(die, 1 + (int)games::randomBelow(6));
  lv_obj_set_style_transform_rotation(die, (int32_t)games::randomBelow(301) - 150, 0);  // bis 15 Grad
  lv_obj_set_style_translate_x(die, (int32_t)games::randomBelow(7) - 3, 0);
  lv_obj_set_style_translate_y(die, -(int32_t)games::randomBelow(8), 0);  // huepft hoch
}

void rest(lv_obj_t* die, int value) {
  lv_obj_set_style_transform_rotation(die, 0, 0);
  lv_obj_set_style_translate_x(die, 0, 0);
  lv_obj_set_style_translate_y(die, 0, 0);
  setValue(die, value);
}

}  // namespace dieface
