// Bausteine, die mehrere Spiele brauchen: Zufall, Einsatzwahl, einfache Flaechen und Knoepfe.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace games {

// Gleichverteilt 0..n-1 aus dem Hardware-Zufallsgenerator, ohne Verzerrung durch den Rest
uint32_t randomBelow(uint32_t n);
// Gleichverteilt in [0, 1)
float randomUnit();

constexpr uint32_t STAKES[] = {10, 20, 50, 100, 200, 500, 1000, 2000};

// Einsatzwahl "−  50  +". Aendert *stake direkt; onChange (optional) wird danach aufgerufen.
lv_obj_t* stakeBar(lv_obj_t* parent, uint32_t* stake, int w, lv_event_cb_t onChange = nullptr);
void stakeBarEnable(lv_obj_t* bar, bool on);
void stakeBarRefresh(lv_obj_t* bar);
// Einsatz auf das Guthaben begrenzen (kleinste Stufe bleibt, auch wenn das Geld nicht reicht)
uint32_t clampStake(uint32_t stake);

// Flaeche ohne Stil, nicht anklickbar
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h);
// Neon-Knopf mit Text
lv_obj_t* textButton(lv_obj_t* parent, uint32_t accent, int w, int h, const char* text, const lv_font_t* font,
                     lv_event_cb_t cb, void* user = nullptr);
void setEnabled(lv_obj_t* obj, bool on);

// Zurueck zur Spielauswahl (als Ereignis fuer den Zurueck-Pfeil)
void backToHome(lv_event_t*);

// "+1.250" oder "1.250"
void credits(char* out, size_t n, uint32_t value, bool plus = false);

}  // namespace games
