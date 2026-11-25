// Regeln Mines: 25 Felder, darunter m Minen. Jeder Diamant erhoeht den Faktor; eine Mine nimmt alles.
// Faktor nach k Diamanten = 0,97 x Produkt (25 - i) / (25 - m - i) fuer i = 0..k-1, also fair minus 3 %.
#pragma once
#include <stdint.h>

namespace mines {

constexpr uint8_t TILES = 25;
constexpr uint8_t MINE_OPTIONS[] = {1, 3, 5, 10};

// Faktor in Promille nach k sicheren Feldern bei m Minen
constexpr uint32_t factorPermille(uint8_t m, uint8_t k) {
  double f = 0.97;
  for (uint8_t i = 0; i < k; i++) f *= double(TILES - i) / double(TILES - m - i);
  return k == 0 ? 1000 : uint32_t(f * 1000.0 + 1e-6);  // kleiner Zuschlag gegen Rundungsrest von double
}

// Wahrscheinlichkeit (Promille), dass k Felder hintereinander sicher sind
constexpr uint32_t survivePermille(uint8_t m, uint8_t k) {
  double p = 1.0;
  for (uint8_t i = 0; i < k; i++) p *= double(TILES - m - i) / double(TILES - i);
  return uint32_t(p * 1000.0 + 0.5);
}

constexpr uint32_t applyFactor(uint32_t stake, uint32_t permille) { return (uint64_t)stake * permille / 1000; }

// ---------- Pruefungen beim Kompilieren ----------
// Wer nach k Feldern auszahlt, bekommt im Schnitt 97 % zurueck (Ueberleben x Faktor)
constexpr bool fairForAllStops() {
  for (uint8_t mi = 0; mi < 4; mi++) {
    uint8_t m = MINE_OPTIONS[mi];
    for (uint8_t k = 1; k <= TILES - m; k++) {
      double p = 1.0;
      for (uint8_t i = 0; i < k; i++) p *= double(TILES - m - i) / double(TILES - i);
      double ev = p * factorPermille(m, k) / 1000.0;
      if (ev > 0.9701 || ev < 0.96) return false;
    }
  }
  return true;
}
static_assert(fairForAllStops(), "jeder Ausstieg zahlt im Schnitt 96 bis 97 Prozent");
static_assert(factorPermille(3, 1) == 1102, "3 Minen, erstes Feld: x1,10");
static_assert(factorPermille(1, 24) == 24250, "1 Mine, alle 24 Felder: x24,25");

}  // namespace mines
