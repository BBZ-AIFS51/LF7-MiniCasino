// Sic Bo: Drei Wuerfel, 216 gleich wahrscheinliche Wuerfe.
// "Klein" gewinnt bei Summe 4 bis 10, "Gross" bei 11 bis 17, beide verlieren bei jedem Dreier (drei gleiche).
// "Dreier" gewinnt bei jedem Dreier. Klein und Gross zahlen x2 (105 von 216), Dreier x35 (6 von 216):
// im Schnitt jeweils 210 / 216 = 97,2 % des Einsatzes.
#pragma once
#include <stdint.h>

namespace sicbo {

constexpr int DIE_COUNT = 3, FACES = 6, OUTCOMES = FACES * FACES * FACES;
enum Bet : uint8_t { BET_SMALL, BET_BIG, BET_TRIPLE, BETS };
constexpr uint32_t FACTOR[BETS] = {2, 2, 35};  // Auszahlung samt Einsatz

constexpr bool isTriple(int a, int b, int c) { return a == b && b == c; }
constexpr bool wins(Bet bet, int a, int b, int c) {
  return bet == BET_TRIPLE ? isTriple(a, b, c)
         : isTriple(a, b, c) ? false
         : bet == BET_SMALL  ? a + b + c <= 10
                             : a + b + c >= 11;
}
constexpr uint32_t payout(uint32_t stake, Bet bet) { return (uint32_t)((uint64_t)stake * FACTOR[bet]); }

static_assert(wins(BET_SMALL, 1, 1, 2) && wins(BET_SMALL, 2, 3, 5) && !wins(BET_SMALL, 2, 2, 2), "Klein");
static_assert(wins(BET_BIG, 6, 6, 5) && wins(BET_BIG, 1, 4, 6) && !wins(BET_BIG, 6, 6, 6), "Gross");
static_assert(wins(BET_TRIPLE, 1, 1, 1) && !wins(BET_TRIPLE, 1, 1, 2), "Dreier");

// Gewinnwuerfe und Summe der Auszahlungen ueber alle 216 Wuerfe, Einsatz 100 je Wurf
constexpr int winning(Bet bet) {
  int n = 0;
  for (int a = 1; a <= FACES; a++)
    for (int b = 1; b <= FACES; b++)
      for (int c = 1; c <= FACES; c++) n += wins(bet, a, b, c);
  return n;
}
constexpr uint32_t sumPaid(Bet bet) {
  uint32_t s = 0;
  for (int a = 1; a <= FACES; a++)
    for (int b = 1; b <= FACES; b++)
      for (int c = 1; c <= FACES; c++) s += wins(bet, a, b, c) ? payout(100, bet) : 0;
  return s;
}
constexpr bool fair(Bet bet) { return sumPaid(bet) >= OUTCOMES * 95 && sumPaid(bet) <= OUTCOMES * 98; }

static_assert(winning(BET_SMALL) == 105 && winning(BET_BIG) == 105 && winning(BET_TRIPLE) == 6, "Gewinnwuerfe");
static_assert(sumPaid(BET_SMALL) == 21000 && sumPaid(BET_BIG) == 21000 && sumPaid(BET_TRIPLE) == 21000, "97,2 %");
static_assert(fair(BET_SMALL) && fair(BET_BIG) && fair(BET_TRIPLE), "jede Wette zahlt im Schnitt 95 bis 98 %");

}  // namespace sicbo
