// Rennen: 4 Renner, jeder mit fester Siegchance und festem Faktor. Der Sieger wird vor dem Start gezogen,
// das Rennen zeigt ihn nur noch. Chance mal Faktor ist bei allen 96,8 bis 97 %: egal auf wen man setzt,
// im Schnitt kommen 96,8 bis 97 % des Einsatzes zurueck.
#pragma once
#include <stdint.h>

namespace race {

constexpr int RACERS = 4;
constexpr uint8_t CHANCE_PCT[RACERS] = {40, 30, 20, 10};
constexpr uint16_t FACTOR100[RACERS] = {242, 323, 485, 970};  // Faktor mal 100: 2,42 / 3,23 / 4,85 / 9,70

// Erwartete Auszahlung je 100 Einsatz, in Hundertsteln (9680 = 96,80 %)
constexpr uint32_t expected100(int r) { return (uint32_t)CHANCE_PCT[r] * FACTOR100[r]; }

constexpr int chanceSum() {
  int s = 0;
  for (uint8_t c : CHANCE_PCT) s += c;
  return s;
}

// Sieger aus einer Zufallszahl 0..99
constexpr int winnerFor(uint32_t r) {
  for (int i = 0; i < RACERS; i++) {
    if (r < CHANCE_PCT[i]) return i;
    r -= CHANCE_PCT[i];
  }
  return RACERS - 1;
}

constexpr uint32_t payout(uint32_t stake, int bet, int winner) {
  return bet == winner ? (uint64_t)stake * FACTOR100[bet] / 100 : 0;
}

constexpr bool winnersMatchChances() {
  int seen[RACERS] = {};
  for (uint32_t r = 0; r < 100; r++) seen[winnerFor(r)]++;
  for (int i = 0; i < RACERS; i++)
    if (seen[i] != CHANCE_PCT[i]) return false;
  return true;
}

static_assert(chanceSum() == 100, "Chancen ergeben 100 %");
static_assert(winnersMatchChances(), "Zufallszahl 0..99 verteilt sich wie die Chancen");
static_assert(expected100(0) == 9680 && expected100(1) == 9690 && expected100(2) == 9700 && expected100(3) == 9700,
              "96,8 / 96,9 / 97,0 / 97,0 %");
static_assert(expected100(0) >= 9500 && expected100(0) <= 9800 && expected100(1) >= 9500 && expected100(1) <= 9800 &&
                  expected100(2) >= 9500 && expected100(2) <= 9800 && expected100(3) >= 9500 && expected100(3) <= 9800,
              "Auszahlungsquote zwischen 95 und 98 Prozent");
static_assert(payout(100, 0, 0) == 242 && payout(10, 3, 3) == 97 && payout(15, 1, 1) == 48 && payout(100, 1, 0) == 0,
              "abrunden");

}  // namespace race
