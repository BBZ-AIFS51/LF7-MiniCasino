// Regeln Huetchenspiel: drei Huetchen, eine Kugel. Unter welchem Huetchen sie am Ende liegt, entscheidet der
// Zufall erst beim Antippen (1 zu 3); das Mischen davor ist nur Show. Ein Treffer zahlt x2,91, im Schnitt 97 %.
#pragma once
#include <stdint.h>

namespace cups {

constexpr uint8_t COUNT = 3;
constexpr uint32_t FACTOR100 = 291;

constexpr bool wins(uint8_t picked, uint8_t ball) { return picked == ball; }
constexpr uint32_t payout(bool won, uint32_t stake) { return won ? (uint32_t)((uint64_t)stake * FACTOR100 / 100) : 0; }

// ---------- Pruefungen beim Kompilieren ----------
static_assert(payout(true, 100) == 291 && payout(false, 100) == 0 && wins(2, 2) && !wins(0, 1), "Auszahlung");

// Summe der Auszahlungen ueber alle gleich wahrscheinlichen Lagen der Kugel, Einsatz 100
constexpr uint32_t sumPaid() {
  uint32_t s = 0;
  for (uint8_t ball = 0; ball < COUNT; ball++) s += payout(wins(0, ball), 100);
  return s;
}
static_assert(sumPaid() * 100 / COUNT == 9700, "im Schnitt genau 97 %");
static_assert(sumPaid() >= COUNT * 95 && sumPaid() <= COUNT * 98, "95..98 %");

}  // namespace cups
