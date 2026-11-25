// Regeln Crash: Ein Faktor steigt von 1,00 an, bis er zufaellig abstuerzt. Wer vorher auszahlt, bekommt
// Einsatz x Faktor. Absturzpunkt so verteilt, dass P(Absturz >= x) = 0,97 / x: jeder Ausstiegspunkt
// zahlt im Schnitt 97 %. In 3 % der Runden stuerzt es sofort bei 1,00 ab.
#pragma once
#include <stdint.h>

namespace crash {

constexpr uint32_t RAND_BITS = 24, RAND_RANGE = 1u << RAND_BITS;
constexpr uint32_t MAX_CENTI = 100000;  // hoechstens x1000

// r gleichverteilt in 0 .. 2^24-1 -> Absturzpunkt in Hundertsteln (100 = x1,00)
constexpr uint32_t crashCenti(uint32_t r) {
  uint64_t c = 97ull * RAND_RANGE / (RAND_RANGE - r);
  if (c < 100) c = 100;
  if (c > MAX_CENTI) c = MAX_CENTI;
  return (uint32_t)c;
}

// Faktor nach t Millisekunden in Hundertsteln: e^(0,12 t / s), also x2 nach 5,8 s, x10 nach 19 s
uint32_t centiAt(uint32_t ms);
// Wie lange es bis zu diesem Faktor dauert
uint32_t msFor(uint32_t centi);

constexpr uint32_t payout(uint32_t stake, uint32_t centi) { return (uint64_t)stake * centi / 100; }

static_assert(crashCenti(0) == 100, "kleinste Zufallszahl: sofortiger Absturz bei x1,00");
static_assert(crashCenti(RAND_RANGE / 2) == 194, "Mitte: x1,94");
static_assert(crashCenti(RAND_RANGE - 1) == MAX_CENTI, "Obergrenze x1000");
static_assert(payout(50, 237) == 118, "50 bei x2,37 ergibt 118");

}  // namespace crash
