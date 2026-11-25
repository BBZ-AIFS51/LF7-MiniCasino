// Regeln Blackjack: Werte der Hand und Auszahlung. Dealer steht auf 17 (auch weich),
// Blackjack zahlt 3 zu 2, Verdoppeln nur auf die ersten zwei Karten, kein Teilen.
#pragma once
#include <stdint.h>

namespace blackjack {

constexpr uint8_t cardValue(uint8_t rank) { return rank == 14 ? 11 : rank > 10 ? 10 : rank; }

struct HandValue {
  uint8_t total;
  bool soft;  // ein Ass zaehlt noch als 11
};

// ranks: Raenge 2..14 (14 = Ass)
constexpr HandValue handValue(const uint8_t* ranks, uint8_t n) {
  uint8_t total = 0, aces = 0;
  for (uint8_t i = 0; i < n; i++) {
    total += cardValue(ranks[i]);
    aces += ranks[i] == 14;
  }
  while (total > 21 && aces) {
    total -= 10;
    aces--;
  }
  return HandValue{total, aces > 0};
}

constexpr bool isBlackjack(const uint8_t* ranks, uint8_t n) { return n == 2 && handValue(ranks, n).total == 21; }

// Dealer zieht bis mindestens 17 und bleibt auch auf weicher 17 stehen
constexpr bool dealerMustDraw(const uint8_t* ranks, uint8_t n) { return handValue(ranks, n).total < 17; }

enum Outcome : uint8_t { LOSE, PUSH, WIN, BLACKJACK };

// Rueckzahlung in Halben des Einsatzes (Blackjack = 5 Halbe = 2,5-fach)
constexpr uint32_t payout(Outcome o, uint32_t stake) {
  return o == BLACKJACK ? stake * 5 / 2 : o == WIN ? stake * 2 : o == PUSH ? stake : 0;
}

// ---------- Pruefungen beim Kompilieren ----------
constexpr uint8_t AK[] = {14, 13}, AA9[] = {14, 14, 9}, K75[] = {13, 7, 5}, A6[] = {14, 6}, A6K[] = {14, 6, 13};
static_assert(handValue(AK, 2).total == 21 && isBlackjack(AK, 2), "Ass und Koenig sind Blackjack");
static_assert(handValue(AA9, 3).total == 21 && handValue(AA9, 3).soft, "Ass, Ass, 9 sind weiche 21");
static_assert(handValue(K75, 3).total == 22, "ueberkauft");
static_assert(handValue(A6, 2).total == 17 && handValue(A6, 2).soft && !dealerMustDraw(A6, 2), "Dealer steht auf weicher 17");
static_assert(handValue(A6K, 3).total == 17 && !handValue(A6K, 3).soft, "Ass zaehlt dann als 1");
static_assert(payout(BLACKJACK, 10) == 25 && payout(WIN, 10) == 20 && payout(PUSH, 10) == 10, "Auszahlungen");

}  // namespace blackjack
