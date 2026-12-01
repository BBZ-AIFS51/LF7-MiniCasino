// Schnick (Schere, Stein, Papier): Das Casino waehlt zufaellig, jede Hand gleich wahrscheinlich.
// Sieg zahlt x1,91 (abgerundet), Gleichstand gibt den Einsatz zurueck, Niederlage 0.
// Egal welche Hand: im Schnitt (1,91 + 1 + 0) / 3 = 97 % des Einsatzes.
#pragma once
#include <stdint.h>

namespace rps {

enum Hand : uint8_t { HAND_SCISSORS, HAND_ROCK, HAND_PAPER, HANDS };
enum Outcome : uint8_t { OUT_DRAW, OUT_WIN, OUT_LOSS };
constexpr uint32_t WIN_FACTOR100 = 191;  // Faktor mal 100, Auszahlung samt Einsatz

// Jede Hand schlaegt die vor ihr: Stein > Schere, Papier > Stein, Schere > Papier
constexpr Outcome outcome(Hand player, Hand house) { return (Outcome)((player - house + HANDS) % HANDS); }
constexpr uint32_t payout(uint32_t stake, Outcome o) {
  return o == OUT_WIN ? (uint32_t)((uint64_t)stake * WIN_FACTOR100 / 100) : o == OUT_DRAW ? stake : 0;
}

static_assert(outcome(HAND_ROCK, HAND_SCISSORS) == OUT_WIN && outcome(HAND_PAPER, HAND_ROCK) == OUT_WIN &&
                  outcome(HAND_SCISSORS, HAND_PAPER) == OUT_WIN, "Siege");
static_assert(outcome(HAND_SCISSORS, HAND_ROCK) == OUT_LOSS && outcome(HAND_ROCK, HAND_PAPER) == OUT_LOSS &&
                  outcome(HAND_PAPER, HAND_SCISSORS) == OUT_LOSS, "Niederlagen");
static_assert(outcome(HAND_ROCK, HAND_ROCK) == OUT_DRAW, "Gleichstand");
static_assert(payout(100, OUT_WIN) == 191 && payout(15, OUT_WIN) == 28 && payout(15, OUT_DRAW) == 15, "abrunden");

// Summe der Auszahlungen ueber alle 3 Casino-Haende, Einsatz 100 je Spiel
constexpr uint32_t sumPaid(Hand player) {
  uint32_t s = 0;
  for (int h = 0; h < HANDS; h++) s += payout(100, outcome(player, (Hand)h));
  return s;
}
constexpr bool fair(Hand player) { return sumPaid(player) >= HANDS * 95 && sumPaid(player) <= HANDS * 98; }

static_assert(sumPaid(HAND_SCISSORS) == 291 && sumPaid(HAND_ROCK) == 291 && sumPaid(HAND_PAPER) == 291, "97 %");
static_assert(fair(HAND_SCISSORS) && fair(HAND_ROCK) && fair(HAND_PAPER), "jede Hand zahlt im Schnitt 95 bis 98 %");

}  // namespace rps
