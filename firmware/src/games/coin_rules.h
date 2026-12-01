// Regeln Muenzwurf: Kopf und Zahl sind gleich wahrscheinlich. Ein Treffer macht aus dem Topf das 1,94-fache
// (abgerundet), im Schnitt also 97 % dessen, was auf dem Wurf liegt. Verdoppeln setzt den ganzen Topf erneut,
// jeder weitere Wurf zahlt wieder 97 % des Topfs. Ein Fehlwurf nimmt alles.
#pragma once
#include <stdint.h>

namespace coin {

enum Side : uint8_t { SIDE_HEAD, SIDE_TAIL, SIDES };
constexpr uint32_t FACTOR100 = 194;  // Faktor mal 100
constexpr uint8_t MAX_FLIPS = 10;    // nach so vielen Treffern wird von selbst ausgezahlt (x754)

constexpr bool wins(Side pick, Side result) { return pick == result; }

// Topf nach einem Treffer, abgerundet und ohne Ueberlauf
constexpr uint32_t potAfterWin(uint32_t pot) {
  uint64_t p = (uint64_t)pot * FACTOR100 / 100;
  return p > UINT32_MAX ? UINT32_MAX : (uint32_t)p;
}

static_assert(potAfterWin(100) == 194 && potAfterWin(50) == 97 && potAfterWin(10) == 19, "abrunden");
static_assert(potAfterWin(potAfterWin(100)) == 376, "Serie: 194 x 1,94 = 376,36");

// Summe der Auszahlungen ueber beide Seiten fuer einen Wurf mit Einsatz stake
constexpr uint32_t sumPaid(uint32_t stake) {
  uint32_t s = 0;
  for (int r = 0; r < SIDES; r++) s += wins(SIDE_HEAD, (Side)r) ? potAfterWin(stake) : 0;
  return s;
}
// Im Schnitt 95 bis 98 % (bei 10 genau 95 % wegen Abrunden, sonst 97 %)
constexpr bool fair(uint32_t stake) {
  return sumPaid(stake) * 100 >= 95 * SIDES * stake && sumPaid(stake) * 100 <= 98 * SIDES * stake;
}
static_assert(fair(10) && fair(50) && fair(100) && fair(1000), "ein Wurf zahlt im Schnitt 95 bis 98 %");
static_assert(sumPaid(100) == 194, "Einsatz 100: genau 97 %");

}  // namespace coin
