// Sieben (Unter/Ueber 7): Zwei Wuerfel, 36 gleich wahrscheinliche Wuerfe.
// "Unter 7" (Summe 2 bis 6) und "Ueber 7" (8 bis 12) treffen je 15 von 36 und zahlen x2,30: 95,8 %.
// "Genau 7" trifft 6 von 36 und zahlt x5,80: 96,7 %. Die Auszahlung wird abgerundet.
#pragma once
#include <stdint.h>

namespace seven {

constexpr int FACES = 6, OUTCOMES = FACES * FACES;
enum Bet : uint8_t { BET_UNDER, BET_SEVEN, BET_OVER, BETS };
constexpr uint32_t FACTOR100[BETS] = {230, 580, 230};  // Faktor mal 100, Auszahlung samt Einsatz

constexpr bool wins(Bet bet, int a, int b) {
  return bet == BET_UNDER ? a + b < 7 : bet == BET_OVER ? a + b > 7 : a + b == 7;
}
constexpr uint32_t payout(uint32_t stake, Bet bet) { return (uint32_t)((uint64_t)stake * FACTOR100[bet] / 100); }

static_assert(wins(BET_UNDER, 3, 3) && !wins(BET_UNDER, 3, 4) && wins(BET_OVER, 4, 4) && !wins(BET_OVER, 3, 4), "Grenze");
static_assert(wins(BET_SEVEN, 1, 6) && !wins(BET_SEVEN, 2, 6), "Genau 7");
static_assert(payout(10, BET_UNDER) == 23 && payout(15, BET_SEVEN) == 87 && payout(15, BET_OVER) == 34, "abrunden");

// Gewinnwuerfe und Summe der Auszahlungen ueber alle 36 Wuerfe, Einsatz 100 je Wurf
constexpr int winning(Bet bet) {
  int n = 0;
  for (int a = 1; a <= FACES; a++)
    for (int b = 1; b <= FACES; b++) n += wins(bet, a, b);
  return n;
}
constexpr uint32_t sumPaid(Bet bet) {
  uint32_t s = 0;
  for (int a = 1; a <= FACES; a++)
    for (int b = 1; b <= FACES; b++) s += wins(bet, a, b) ? payout(100, bet) : 0;
  return s;
}
constexpr bool fair(Bet bet) { return sumPaid(bet) >= OUTCOMES * 95 && sumPaid(bet) <= OUTCOMES * 98; }

static_assert(winning(BET_UNDER) == 15 && winning(BET_OVER) == 15 && winning(BET_SEVEN) == 6, "Gewinnwuerfe");
static_assert(sumPaid(BET_UNDER) == 3450 && sumPaid(BET_OVER) == 3450 && sumPaid(BET_SEVEN) == 3480, "95,8 / 96,7 %");
static_assert(fair(BET_UNDER) && fair(BET_SEVEN) && fair(BET_OVER), "jede Wette zahlt im Schnitt 95 bis 98 %");

}  // namespace seven
