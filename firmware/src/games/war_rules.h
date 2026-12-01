// Regeln Krieg: Du und die Bank bekommt je eine Karte aus einem unendlichen Deck, Ass ist hoch (Rang 2..14).
// Hoehere Karte gewinnt x1,94, gleicher Rang gibt den Einsatz zurueck.
// Im Schnitt: (12/13) / 2 * 1,94 + 1/13 = 12,64 / 13 = 97,2 %.
#pragma once
#include <stdint.h>

namespace war {

constexpr uint8_t RANK_MIN = 2, RANK_MAX = 14, RANKS = RANK_MAX - RANK_MIN + 1;
constexpr uint32_t FACTOR100 = 194;

enum Outcome : uint8_t { O_LOSE, O_PUSH, O_WIN };

constexpr Outcome outcome(uint8_t you, uint8_t bank) { return you > bank ? O_WIN : you == bank ? O_PUSH : O_LOSE; }

constexpr uint32_t payout(Outcome o, uint32_t stake) {
  return o == O_WIN ? (uint32_t)((uint64_t)stake * FACTOR100 / 100) : o == O_PUSH ? stake : 0;
}

// ---------- Pruefungen beim Kompilieren ----------
static_assert(outcome(14, 13) == O_WIN && outcome(2, 14) == O_LOSE && outcome(9, 9) == O_PUSH, "Ass ist hoch");
static_assert(payout(O_WIN, 100) == 194 && payout(O_PUSH, 100) == 100 && payout(O_LOSE, 100) == 0, "Auszahlung");

// Summe der Auszahlungen ueber alle 13 x 13 gleich wahrscheinlichen Rangpaare, Einsatz 100
constexpr uint32_t sumPaid() {
  uint32_t s = 0;
  for (uint8_t a = RANK_MIN; a <= RANK_MAX; a++)
    for (uint8_t b = RANK_MIN; b <= RANK_MAX; b++) s += payout(outcome(a, b), 100);
  return s;
}
static_assert(sumPaid() == 78 * 194 + 13 * 100, "78 Gewinne, 13 Gleichstaende");
static_assert(sumPaid() >= RANKS * RANKS * 95 && sumPaid() <= RANKS * RANKS * 98, "im Schnitt 95..98 % (97,2 %)");

}  // namespace war
