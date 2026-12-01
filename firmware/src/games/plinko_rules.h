// Plinko: Die Kugel faellt durch 8 Reihen Stifte, an jedem Stift 50:50 nach links oder rechts,
// und landet in einem von 9 Faechern. Fach k erreicht sie mit Wahrscheinlichkeit C(8,k) / 256.
// Drei Risikostufen mit eigenen Faktoren, jede zahlt im Schnitt 95 bis 98 % zurueck.
#pragma once
#include <stdint.h>

namespace plinko {

constexpr int ROWS = 8, SLOTS = ROWS + 1;
enum Risk : uint8_t { RISK_LOW, RISK_MID, RISK_HIGH, RISKS };  // nicht LOW/HIGH: das sind Arduino-Makros

// Faktoren in Zehnteln (45 = 4,5-fach), symmetrisch von aussen nach innen
constexpr uint16_t MULT[RISKS][SLOTS] = {
    {45, 20, 11, 10, 5, 10, 11, 20, 45},
    {110, 30, 13, 7, 4, 7, 13, 30, 110},
    {260, 40, 15, 3, 2, 3, 15, 40, 260},
};

constexpr uint32_t ways(int k) {  // C(8, k)
  uint32_t r = 1;
  for (int i = 0; i < k; i++) r = r * (ROWS - i) / (i + 1);
  return r;
}

// Erwartete Auszahlung mal 2560 (= 256 Wege mal 10 fuer die Zehntel)
constexpr uint32_t expected(int risk) {
  uint32_t sum = 0;
  for (int k = 0; k < SLOTS; k++) sum += ways(k) * MULT[risk][k];
  return sum;
}

static_assert(ways(4) == 70 && ways(0) == 1 && ways(8) == 1, "Binomialkoeffizienten");
static_assert(expected(RISK_LOW) >= 2560 * 95 / 100 && expected(RISK_LOW) <= 2560 * 98 / 100, "Niedrig: 95..98 %");
static_assert(expected(RISK_MID) >= 2560 * 95 / 100 && expected(RISK_MID) <= 2560 * 98 / 100, "Mittel: 95..98 %");
static_assert(expected(RISK_HIGH) >= 2560 * 95 / 100 && expected(RISK_HIGH) <= 2560 * 98 / 100, "Hoch: 95..98 %");

constexpr uint32_t payout(uint32_t stake, int risk, int slot) { return (uint64_t)stake * MULT[risk][slot] / 10; }
static_assert(payout(10, RISK_HIGH, 0) == 260 && payout(10, RISK_HIGH, 4) == 2 && payout(15, RISK_LOW, 4) == 7, "abrunden");

// Fach aus 8 Zufallsbits: Anzahl der Rechts-Spruenge
constexpr int slotFor(uint8_t bits) {
  int k = 0;
  for (int i = 0; i < ROWS; i++) k += (bits >> i) & 1;
  return k;
}
static_assert(slotFor(0) == 0 && slotFor(0xFF) == 8 && slotFor(0x0F) == 4, "Fach");

}  // namespace plinko
