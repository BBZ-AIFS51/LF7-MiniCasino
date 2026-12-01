// Regeln Limbo: Gezogen wird R = 0,97 / u mit u gleichverteilt in (0, 1], hoechstens x1.000.000.
// Gewonnen, wenn R das gewaehlte Ziel T erreicht; dann gibt es Einsatz x T. Weil P(R >= T) = 0,97 / T ist,
// zahlt jedes Ziel im Schnitt 97 % zurueck. Alle Faktoren sind hier mal 100 gespeichert (200 = x2,00).
#pragma once
#include <stdint.h>

namespace limbo {

constexpr uint32_t TICKS = 1u << 24;        // Aufloesung von u: u = k / 2^24 mit k = 1 .. 2^24
constexpr uint32_t MAX_RESULT = 100000000;  // Ergebnis hoechstens x1.000.000
constexpr uint32_t PRESETS[] = {110, 125, 150, 200, 300, 500, 1000, 2500, 5000, 10000, 100000};
constexpr int PRESET_COUNT = sizeof PRESETS / sizeof PRESETS[0];
constexpr uint32_t MIN_TYPED = 2, MAX_TYPED = 1000;  // eingetippte Ziele: ganze Faktoren

// Ergebnis aus k (1 .. 2^24), abgerundet und gedeckelt
constexpr uint32_t resultFor(uint32_t k) {
  uint64_t r = 97ull * TICKS / (k ? k : 1);
  return r > MAX_RESULT ? MAX_RESULT : (uint32_t)r;
}
constexpr bool wins(uint32_t result, uint32_t target) { return result >= target; }
constexpr uint32_t payout(uint32_t stake, uint32_t target) { return (uint64_t)stake * target / 100; }

// So viele k gewinnen: resultFor(k) >= T genau fuer k <= 97 * 2^24 / T
constexpr uint32_t winTicks(uint32_t target) {
  uint64_t n = 97ull * TICKS / target;
  return n > TICKS ? TICKS : (uint32_t)n;
}
// Gewinnchance in Hundertstel Prozent, gerundet (x2,00 -> 4850 = 48,5 %)
constexpr uint32_t chance100(uint32_t target) { return (970000 + target / 2) / target; }

// ---------- Pruefungen beim Kompilieren ----------
static_assert(resultFor(TICKS) == 97 && resultFor(TICKS / 2) == 194 && resultFor(1) == MAX_RESULT, "Ergebnis");
static_assert(wins(resultFor(winTicks(200)), 200) && !wins(resultFor(winTicks(200) + 1), 200), "Grenze x2");
static_assert(wins(resultFor(winTicks(125)), 125) && !wins(resultFor(winTicks(125) + 1), 125), "Grenze x1,25");
static_assert(chance100(200) == 4850 && chance100(110) == 8818 && chance100(100000) == 10, "Chance");
static_assert(PRESETS[PRESET_COUNT - 1] <= MAX_RESULT && MAX_TYPED * 100 <= MAX_RESULT, "Deckel trifft kein Ziel");

// Erwartete Auszahlung in Promille des Einsatzes
constexpr uint32_t evPermille(uint32_t stake, uint32_t target) {
  return (uint32_t)((uint64_t)winTicks(target) * payout(stake, target) * 1000 / ((uint64_t)TICKS * stake));
}
constexpr bool fairEverywhere() {
  for (uint32_t t : PRESETS)
    if (evPermille(100, t) < 950 || evPermille(100, t) > 980) return false;
  for (uint32_t f = MIN_TYPED; f <= MAX_TYPED; f++)
    if (evPermille(100, f * 100) < 950 || evPermille(100, f * 100) > 980) return false;
  return true;
}
static_assert(fairEverywhere(), "jedes Ziel zahlt im Schnitt 95 bis 98 %");
static_assert(evPermille(100, 200) == 969 && evPermille(1000, 110) == 969, "knapp 97 %");

}  // namespace limbo
