// Wuerfel fuer Sic Bo und Sieben: abgerundetes Quadrat mit Augen und Leuchtrand, aus LVGL-Objekten.
// Kind 0 ist der Leuchtrand, Kinder 1..7 sind die Augen; die Augenzahl steht in den Nutzerdaten.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace dieface {

// Neuer Wuerfel (size x size px) bei (0, 0) mit Augenzahl value (1..6) und Leuchtrand in color
lv_obj_t* create(lv_obj_t* parent, int size, int value, uint32_t color);
void setValue(lv_obj_t* die, int value);
int value(lv_obj_t* die);
// Leuchtrand umfaerben, z. B. fuer Gewinn
void setColor(lv_obj_t* die, uint32_t color);
// Ein Schritt "Rollen": zufaellige Augenzahl, leicht gedreht und versetzt
void tumble(lv_obj_t* die);
// Gerade hinlegen mit der echten Augenzahl
void rest(lv_obj_t* die, int value);

}  // namespace dieface
