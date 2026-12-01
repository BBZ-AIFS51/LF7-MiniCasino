// Keno: 40 Zahlen, man waehlt 1 bis 5, gezogen werden 10 verschiedene. Gezahlt wird nach Treffern.
// P(h Treffer bei p Tipps) = C(p,h) * C(40-p, 10-h) / C(40,10) (hypergeometrisch).
// Fuer jede Zahl von Tipps zahlt der Plan im Schnitt 95 bis 98 % zurueck; der Compiler rechnet es nach.
#pragma once
#include <stdint.h>

namespace keno {

constexpr int NUMBERS = 40, DRAWN = 10, MAX_PICKS = 5;

// Faktoren in Zehnteln (39 = 3,9-fach), Zeile = Zahl der Tipps, Spalte = Treffer
constexpr uint16_t PAY[MAX_PICKS + 1][MAX_PICKS + 1] = {
    {0, 0, 0, 0, 0, 0},
    {0, 39, 0, 0, 0, 0},
    {0, 10, 100, 0, 0, 0},
    {0, 0, 25, 520, 0, 0},
    {0, 0, 10, 75, 2000, 0},
    {0, 0, 10, 30, 250, 5500},
};

constexpr uint64_t choose(int n, int k) {
  if (k < 0 || k > n) return 0;
  uint64_t r = 1;
  for (int i = 0; i < k; i++) r = r * (n - i) / (i + 1);
  return r;
}

// Ziehungen mit genau h Treffern bei p Tipps (von C(40,10) gleich wahrscheinlichen)
constexpr uint64_t ways(int picks, int hits) { return choose(picks, hits) * choose(NUMBERS - picks, DRAWN - hits); }

constexpr uint64_t ALL = choose(NUMBERS, DRAWN);

// Auszahlungsquote in Promille
constexpr uint32_t rtpPermille(int picks) {
  uint64_t sum = 0;
  for (int h = 0; h <= picks; h++) sum += ways(picks, h) * PAY[picks][h];
  return (uint32_t)(sum * 1000 / (ALL * 10));
}

constexpr bool waysAddUp(int picks) {
  uint64_t s = 0;
  for (int h = 0; h <= picks; h++) s += ways(picks, h);
  return s == ALL;
}

constexpr uint32_t payout(uint32_t stake, int picks, int hits) { return (uint64_t)stake * PAY[picks][hits] / 10; }

static_assert(ALL == 847660528ull && choose(5, 2) == 10, "Binomialkoeffizienten");
static_assert(waysAddUp(1) && waysAddUp(3) && waysAddUp(5), "Wahrscheinlichkeiten ergeben zusammen 1");
static_assert(ways(1, 1) * 4 == ALL, "ein Tipp trifft in einem Viertel der Ziehungen");
static_assert(rtpPermille(1) >= 950 && rtpPermille(1) <= 980, "1 Tipp: 95..98 %");
static_assert(rtpPermille(2) >= 950 && rtpPermille(2) <= 980, "2 Tipps: 95..98 %");
static_assert(rtpPermille(3) >= 950 && rtpPermille(3) <= 980, "3 Tipps: 95..98 %");
static_assert(rtpPermille(4) >= 950 && rtpPermille(4) <= 980, "4 Tipps: 95..98 %");
static_assert(rtpPermille(5) >= 950 && rtpPermille(5) <= 980, "5 Tipps: 95..98 %");
static_assert(rtpPermille(1) == 975 && rtpPermille(2) == 961 && rtpPermille(3) == 973 && rtpPermille(4) == 969 &&
                  rtpPermille(5) == 965,
              "Quoten wie im Plan");
static_assert(payout(10, 1, 1) == 39 && payout(15, 1, 1) == 58 && payout(10, 5, 5) == 5500, "abrunden");

}  // namespace keno
