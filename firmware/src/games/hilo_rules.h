// Regeln Hi-Lo: Ist die naechste Karte hoeher oder tiefer? Ass ist hoch (Rang 14).
// Gleicher Rang zaehlt nicht (neue Karte, Gewinn bleibt). Der Faktor ist fair minus 3 % Bankvorteil.
#pragma once
#include <stdint.h>

namespace hilo {

constexpr uint16_t EDGE_PERMILLE = 970;  // 97 % Auszahlung

constexpr uint8_t higherCount(uint8_t rank) { return 14 - rank; }  // Raenge, die hoeher sind
constexpr uint8_t lowerCount(uint8_t rank) { return rank - 2; }

// Faktor in Promille; 0 heisst: diese Wahl ist unmoeglich (z. B. hoeher als Ass)
constexpr uint16_t factorPermille(uint8_t rank, bool higher) {
  uint8_t c = higher ? higherCount(rank) : lowerCount(rank);
  return c ? EDGE_PERMILLE * 12 / c : 0;
}

constexpr bool wins(uint8_t current, uint8_t next, bool higher) { return higher ? next > current : next < current; }

constexpr uint32_t applyFactor(uint32_t pot, uint16_t permille) { return (uint64_t)pot * permille / 1000; }

// ---------- Pruefungen beim Kompilieren ----------
// Erwartungswert je Wahl (ohne Gleichstand) liegt bei 97 % +/- Rundung
constexpr bool fairEverywhere() {
  for (uint8_t r = 2; r <= 14; r++)
    for (int h = 0; h < 2; h++) {
      uint8_t c = h ? higherCount(r) : lowerCount(r);
      if (!c) continue;
      uint32_t ev = (uint32_t)factorPermille(r, h) * c / 12;  // in Promille
      if (ev > 970 || ev < 960) return false;
    }
  return true;
}
static_assert(fairEverywhere(), "jede Wahl zahlt im Schnitt 96 bis 97 Prozent");
static_assert(factorPermille(14, true) == 0 && factorPermille(2, false) == 0, "Unmoegliches ist gesperrt");
static_assert(factorPermille(8, true) == 1940, "Mitte: knapp doppelt");
static_assert(factorPermille(13, true) == 11640, "nur ein Rang hoeher: fast zwoelffach");

}  // namespace hilo
