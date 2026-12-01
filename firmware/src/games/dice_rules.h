// Wuerfel: Gewuerfelt wird eine Zahl von 0 bis 99, alle gleich wahrscheinlich.
// "Unter Z" gewinnt bei Wurf < Z, "Ueber Z" bei Wurf > Z. Der Faktor ist 97 geteilt durch die Zahl
// der Gewinnwuerfe, die Auszahlung also im Schnitt 97 % des Einsatzes, egal welche Grenze.
#pragma once
#include <stdint.h>

namespace dice {

constexpr int FACES = 100, MIN_T = 2, MAX_T = 98;
enum Mode : uint8_t { UNDER, OVER };

constexpr int winning(Mode m, int t) { return m == UNDER ? t : FACES - 1 - t; }
constexpr bool wins(Mode m, int t, int roll) { return m == UNDER ? roll < t : roll > t; }
// Faktor mal 100, abgerundet
constexpr uint32_t factor100(Mode m, int t) { return 9700 / winning(m, t); }
constexpr uint32_t payout(uint32_t stake, Mode m, int t) { return (uint64_t)stake * 97 / winning(m, t); }

static_assert(winning(UNDER, 50) == 50 && winning(OVER, 50) == 49, "Gewinnwuerfe");
static_assert(winning(UNDER, MIN_T) == 2 && winning(OVER, MAX_T) == 1, "kleinste Chance");
static_assert(factor100(UNDER, 50) == 194 && factor100(OVER, MAX_T) == 9700, "Faktor");
static_assert(wins(UNDER, 50, 49) && !wins(UNDER, 50, 50) && wins(OVER, 50, 51) && !wins(OVER, 50, 50), "Grenze");

// Im Schnitt 97 %: Summe der Auszahlungen ueber alle 100 Wuerfe, fuer Einsatz 100
constexpr uint32_t sumPaid(Mode m, int t) {
  uint32_t s = 0;
  for (int r = 0; r < FACES; r++) s += wins(m, t, r) ? payout(100, m, t) : 0;
  return s;
}
static_assert(sumPaid(UNDER, 50) <= 9700 && sumPaid(UNDER, 50) >= 9600, "Unter 50: 96..97 %");
static_assert(sumPaid(OVER, 2) <= 9700 && sumPaid(OVER, 2) >= 9600, "Ueber 2: 96..97 %");
static_assert(sumPaid(UNDER, 2) == 9700, "Unter 2: 97 %");

}  // namespace dice
