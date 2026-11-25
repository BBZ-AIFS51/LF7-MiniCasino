#include "glow.h"

#include <esp_heap_caps.h>
#include <math.h>
#include <string.h>

#include <vector>

namespace {

struct Entry {
  int w, h, r;
  uint32_t color;
  bool fill;
  lv_image_dsc_t dsc;
};
std::vector<Entry*> cache;

// Abstand eines Punktes zum Rand eines abgerundeten Rechtecks (negativ = innen).
float roundRectDist(float px, float py, float hw, float hh, float r) {
  float qx = fabsf(px) - (hw - r), qy = fabsf(py) - (hh - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float outside = sqrtf(ox * ox + oy * oy);
  float inside = fminf(fmaxf(qx, qy), 0.0f);
  return outside + inside - r;
}

// Drei Durchgaenge Kastenunschaerfe kommen einer Gaussschen Unschaerfe sehr nahe.
void boxBlur(float* data, float* tmp, int w, int h, int radius) {
  for (int pass = 0; pass < 3; pass++) {
    float norm = 1.0f / (2 * radius + 1);
    for (int y = 0; y < h; y++) {
      float* row = data + y * w;
      float acc = 0;
      for (int x = -radius; x <= radius; x++) acc += row[x < 0 ? 0 : (x >= w ? w - 1 : x)];
      for (int x = 0; x < w; x++) {
        tmp[y * w + x] = acc * norm;
        int add = x + radius + 1, sub = x - radius;
        acc += row[add >= w ? w - 1 : add] - row[sub < 0 ? 0 : sub];
      }
    }
    for (int x = 0; x < w; x++) {
      float acc = 0;
      for (int y = -radius; y <= radius; y++) acc += tmp[(y < 0 ? 0 : (y >= h ? h - 1 : y)) * w + x];
      for (int y = 0; y < h; y++) {
        data[y * w + x] = acc * norm;
        int add = y + radius + 1, sub = y - radius;
        acc += tmp[(add >= h ? h - 1 : add) * w + x] - tmp[(sub < 0 ? 0 : sub) * w + x];
      }
    }
  }
}

}  // namespace

namespace glow {

const lv_image_dsc_t* frame(int w, int h, int radius, uint32_t color, bool fill, float line) {
  for (Entry* e : cache)
    if (e->w == w && e->h == h && e->r == radius && e->color == color && e->fill == fill) return &e->dsc;

  const int W = w + 2 * MARGIN, H = h + 2 * MARGIN, N = W * H;
  float* core = (float*)heap_caps_malloc(N * sizeof(float), MALLOC_CAP_SPIRAM);
  float* near = (float*)heap_caps_malloc(N * sizeof(float), MALLOC_CAP_SPIRAM);
  float* tmp = (float*)heap_caps_malloc(N * sizeof(float), MALLOC_CAP_SPIRAM);
  uint8_t* px = (uint8_t*)heap_caps_malloc(N * 4, MALLOC_CAP_SPIRAM);
  if (!core || !near || !tmp || !px) {
    free(core), free(near), free(tmp), free(px);
    return nullptr;
  }

  // 1. scharfe Linie (oder Flaeche) mit weicher Kante
  const float hw = w / 2.0f - 0.5f, hh = h / 2.0f - 0.5f, cx = W / 2.0f - 0.5f, cy = H / 2.0f - 0.5f;
  const float r = fminf((float)radius, fminf(hw, hh));
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float d = roundRectDist(x - cx, y - cy, hw, hh, r);
      float a = fill ? 0.5f - d : line / 2 + 0.5f - fabsf(d + line / 2);
      core[y * W + x] = a < 0 ? 0 : (a > 1 ? 1 : a);
    }

  // 2. naher und weiter Schein
  memcpy(near, core, N * sizeof(float));
  boxBlur(near, tmp, W, H, 2);
  float* wide = tmp;  // tmp wird hier wiederverwendet
  float* scratch = (float*)heap_caps_malloc(N * sizeof(float), MALLOC_CAP_SPIRAM);
  memcpy(wide, core, N * sizeof(float));
  if (scratch) boxBlur(wide, scratch, W, H, 4);
  free(scratch);

  // 3. zusammensetzen: Kern etwas heller als die Farbe, Schein in der Farbe
  const float cr = (color >> 16) & 0xFF, cg = (color >> 8) & 0xFF, cb = color & 0xFF;
  const float lr = cr + (255 - cr) * 0.35f, lg = cg + (255 - cg) * 0.35f, lb = cb + (255 - cb) * 0.35f;
  const float glowGain = fill ? 0.9f : 2.2f;
  for (int i = 0; i < N; i++) {
    float c = core[i];
    float g = fminf(1.0f, near[i] * glowGain * 0.8f + wide[i] * glowGain * 0.55f);
    float a = c + g * (1 - c);
    if (a < 0.03f) a = 0;  // fast unsichtbare Reste wuerden den Hintergrund in 16 Bit abdunkeln
    float rr = a > 0 ? (lr * c + cr * g * (1 - c)) / a : 0;
    float gg = a > 0 ? (lg * c + cg * g * (1 - c)) / a : 0;
    float bb = a > 0 ? (lb * c + cb * g * (1 - c)) / a : 0;
    px[4 * i + 0] = (uint8_t)bb;
    px[4 * i + 1] = (uint8_t)gg;
    px[4 * i + 2] = (uint8_t)rr;
    px[4 * i + 3] = (uint8_t)(a * 255);
  }
  free(core), free(near), free(tmp);

  Entry* e = new Entry{w, h, radius, color, fill, {}};
  e->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
  e->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
  e->dsc.header.w = W;
  e->dsc.header.h = H;
  e->dsc.header.stride = W * 4;
  e->dsc.data_size = N * 4;
  e->dsc.data = px;
  cache.push_back(e);
  return &e->dsc;
}

// LVGL schneidet Kinder am Rand des Elternteils plus dessen Zusatzflaeche ab. Die Zusatzflaeche
// muss also den Schein mit abdecken, sonst bleibt aussen nichts davon uebrig.
static void extDrawSize(lv_event_t* e) { lv_event_set_ext_draw_size(e, MARGIN); }

lv_obj_t* attach(lv_obj_t* parent, int w, int h, int radius, uint32_t color, bool fill) {
  lv_obj_add_event_cb(parent, extDrawSize, LV_EVENT_REFR_EXT_DRAW_SIZE, nullptr);
  lv_obj_refresh_ext_draw_size(parent);
  const lv_image_dsc_t* dsc = frame(w, h, radius, color, fill);
  lv_obj_t* img = lv_image_create(parent);
  if (dsc) lv_image_set_src(img, dsc);
  lv_obj_add_flag(img, LV_OBJ_FLAG_IGNORE_LAYOUT);
  lv_obj_remove_flag(img, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_pos(img, -MARGIN, -MARGIN);
  lv_obj_add_flag(parent, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
  return img;
}

}  // namespace glow
