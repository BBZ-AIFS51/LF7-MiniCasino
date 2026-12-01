// Regeln Turm: 6 Etagen, jede mit N Tueren, hinter genau einer (zufaellig) steckt die Falle.
// Nach k sicheren Etagen ist der Faktor 0,97 x (N / (N - 1))^k, also fair minus 3 %: wer nach k Etagen
// auszahlt, bekommt im Schnitt 97 % zurueck, egal wann. Die Falle nimmt alles.
#pragma once
#include <stdint.h>

namespace tower {

constexpr int FLOORS = 6;  // 6 statt 8: so werden die Tueren 22 px hoch und lassen sich gut treffen
enum Mode : uint8_t { MODE_EASY, MODE_MID, MODE_HARD, MODES };
constexpr uint8_t DOORS[MODES] = {4, 3, 2};

// Faktor in Promille nach k sicheren Etagen: 970 x N^k / (N-1)^k, exakt abgerundet
constexpr uint32_t calcFactor(uint8_t n, int k) {
  uint64_t num = 970, den = 1;
  for (int i = 0; i < k; i++) num *= n, den *= n - 1;
  return (uint32_t)(num / den);
}

struct Table {
  uint32_t f[MODES][FLOORS + 1];
};
constexpr Table makeTable() {
  Table t{};
  for (int m = 0; m < MODES; m++)
    for (int k = 0; k <= FLOORS; k++) t.f[m][k] = calcFactor(DOORS[m], k);
  return t;
}
constexpr Table FACTORS = makeTable();

constexpr uint32_t factorPermille(Mode m, int k) { return FACTORS.f[m][k]; }
constexpr uint32_t payout(uint32_t stake, Mode m, int k) { return (uint64_t)stake * factorPermille(m, k) / 1000; }

// ---------- Pruefungen beim Kompilieren ----------
static_assert(factorPermille(MODE_EASY, 1) == 1293 && factorPermille(MODE_MID, 1) == 1455, "erste Etage");
static_assert(factorPermille(MODE_HARD, 1) == 1940 && factorPermille(MODE_HARD, FLOORS) == 62080, "Schwer");
static_assert(factorPermille(MODE_EASY, FLOORS) == 5450 && factorPermille(MODE_MID, FLOORS) == 11048, "Spitze");
static_assert(payout(50, MODE_EASY, 1) == 64 && payout(10, MODE_HARD, 3) == 77, "abrunden");

// Auszahlen nach k Etagen: Ueberleben ((N-1)/N)^k mal Faktor liegt bei 95 bis 98 %
constexpr bool fairForAllStops() {
  for (int m = 0; m < MODES; m++)
    for (int k = 1; k <= FLOORS; k++) {
      uint64_t alive = 1, all = 1;
      for (int i = 0; i < k; i++) alive *= DOORS[m] - 1, all *= DOORS[m];
      uint64_t ev = alive * factorPermille((Mode)m, k) / all;  // in Promille
      if (ev < 950 || ev > 980) return false;
    }
  return true;
}
static_assert(fairForAllStops(), "jeder Ausstieg zahlt im Schnitt 95 bis 98 %");

}  // namespace tower
