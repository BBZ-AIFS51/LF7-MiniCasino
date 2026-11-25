// Neon-Rahmen als fertig gerechnetes Bild: Linie plus weicher Leuchtschein, beliebige Groesse und Farbe.
// Wird einmal je Groesse und Farbe im PSRAM berechnet und dann wiederverwendet.
#pragma once
#include <lvgl.h>

namespace glow {
constexpr int MARGIN = 12;  // so weit leuchtet es ueber den Rand hinaus

// w, h und radius beschreiben die Flaeche selbst; das Bild ist rundherum MARGIN groesser.
// fill = true fuellt die Flaeche (fuer Punkte und Avatare), sonst nur die Randlinie.
const lv_image_dsc_t* frame(int w, int h, int radius, uint32_t color, bool fill = false, float line = 1.5f);

// Setzt das Bild als Kind von parent so, dass es genau um parent herum liegt.
lv_obj_t* attach(lv_obj_t* parent, int w, int h, int radius, uint32_t color, bool fill = false);
}  // namespace glow
