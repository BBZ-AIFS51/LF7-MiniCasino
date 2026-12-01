// Regeln Ballon: Jeder Pumpstoss laesst den Ballon mit 9 zu 10 heil (Zufallszahl 0..9, nur die 0 platzt).
// Nach k Pumpstoessen ist der Faktor 0,97 / 0,9^k: wer dann auszahlt, bekommt im Schnitt 97 % zurueck,
// egal wann. Platzt er, ist der Einsatz weg. Nach 40 Pumpstoessen wird von selbst ausgezahlt (x65,62).
#pragma once
#include <stdint.h>

namespace balloon {

constexpr uint32_t ODDS = 10;  // randomBelow(ODDS) == 0 laesst ihn platzen
constexpr int MAX_PUMPS = 40;

constexpr bool pops(uint32_t draw) { return draw == 0; }

// Faktor in Promille nach k Pumpstoessen: 970 x (10/9)^k, abgerundet
constexpr uint32_t calcFactor(int k) {
  double f = 970.0;
  for (int i = 0; i < k; i++) f = f * ODDS / (ODDS - 1);
  return (uint32_t)(f + 1e-6);  // nie ganzzahlig, der Zuschlag faengt nur Rundungsreste von double ab
}

struct Table {
  uint32_t f[MAX_PUMPS + 1];
};
constexpr Table makeTable() {
  Table t{};
  for (int k = 0; k <= MAX_PUMPS; k++) t.f[k] = calcFactor(k);
  return t;
}
constexpr Table FACTORS = makeTable();

constexpr uint32_t factorPermille(int k) { return FACTORS.f[k]; }
constexpr uint32_t payout(uint32_t stake, int k) { return (uint64_t)stake * factorPermille(k) / 1000; }

// ---------- Pruefungen beim Kompilieren ----------
static_assert(factorPermille(1) == 1077 && factorPermille(2) == 1197 && factorPermille(10) == 2781, "Faktoren");
static_assert(factorPermille(MAX_PUMPS) == 65625, "40 Pumpstoesse: x65,62");
static_assert(payout(50, 1) == 53 && payout(100, 10) == 278, "abrunden");
static_assert(pops(0) && !pops(1) && !pops(ODDS - 1), "nur die 0 platzt");

// Auszahlen nach k Pumpstoessen: Ueberleben 0,9^k mal Faktor liegt bei 95 bis 98 %
constexpr bool fairForAllStops() {
  for (int k = 1; k <= MAX_PUMPS; k++) {
    double alive = 1.0;
    for (int i = 0; i < k; i++) alive = alive * (ODDS - 1) / ODDS;
    double ev = alive * factorPermille(k) / 1000.0;
    if (ev < 0.95 || ev > 0.98) return false;
  }
  return true;
}
static_assert(fairForAllStops(), "jeder Ausstieg zahlt im Schnitt 95 bis 98 %");

}  // namespace balloon
