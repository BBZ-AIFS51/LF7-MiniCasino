// Regeln Video-Poker "Jacks or Better": ein Deck, vor jeder Hand neu gemischt, 5 Karten, einmal tauschen.
// Auszahltabelle 8/5 in Vielfachen des Einsatzes (Einsatz inklusive). Bei guter Spielweise kommen im Schnitt
// etwa 96 % zurueck (die bekannte 8/5-Tabelle mit 800er Royal Flush hat 97,3 %, hier zahlt er 250).
#pragma once
#include <stdint.h>

namespace poker {

constexpr int HAND_SIZE = 5;

enum Hand : uint8_t {
  H_NONE, H_JACKS, H_TWO_PAIR, H_TRIPS, H_STRAIGHT, H_FLUSH, H_FULL, H_QUADS, H_STRAIGHT_FLUSH, H_ROYAL,
  H_COUNT
};
constexpr uint16_t PAY[H_COUNT] = {0, 1, 2, 3, 4, 5, 8, 25, 50, 250};

// rank: 2..14 (11 Bube, 14 Ass), suit: 0..3
constexpr Hand evaluate(const uint8_t* rank, const uint8_t* suit) {
  uint8_t count[15] = {};
  bool flush = true;
  for (int i = 0; i < HAND_SIZE; i++) {
    count[rank[i]]++;
    flush = flush && suit[i] == suit[0];
  }
  uint8_t pairs = 0, trips = 0, quads = 0, distinct = 0, lowest = 0, highest = 0;
  bool jacks = false;  // Paar aus Buben oder hoeher
  for (uint8_t r = 2; r <= 14; r++) {
    if (!count[r]) continue;
    if (!distinct++) lowest = r;
    highest = r;
    if (count[r] == 4) quads++;
    else if (count[r] == 3) trips++;
    else if (count[r] == 2) {
      pairs++;
      jacks = jacks || r >= 11;
    }
  }
  // Strasse: fuenf Raenge am Stueck, das Ass zaehlt auch unten (A-2-3-4-5), aber nicht ueber den Rand
  bool wheel = count[14] && count[2] && count[3] && count[4] && count[5];
  bool straight = distinct == 5 && (highest - lowest == 4 || wheel);
  if (straight && flush) return lowest == 10 ? H_ROYAL : H_STRAIGHT_FLUSH;
  if (quads) return H_QUADS;
  if (trips && pairs) return H_FULL;
  if (flush) return H_FLUSH;
  if (straight) return H_STRAIGHT;
  if (trips) return H_TRIPS;
  if (pairs == 2) return H_TWO_PAIR;
  return jacks ? H_JACKS : H_NONE;
}

constexpr uint32_t payout(Hand h, uint32_t stake) { return (uint32_t)((uint64_t)stake * PAY[h]); }

// ---------- Pruefungen beim Kompilieren ----------
constexpr uint8_t R_WHEEL[] = {14, 2, 3, 4, 5}, R_WRAP[] = {13, 14, 2, 3, 4}, R_ROYAL[] = {12, 10, 14, 11, 13};
constexpr uint8_t R_SF[] = {9, 10, 11, 12, 13}, R_FLUSH[] = {2, 5, 9, 11, 13}, R_FULL[] = {6, 6, 6, 2, 2};
constexpr uint8_t R_QUADS[] = {8, 8, 8, 8, 14}, R_TRIPS[] = {5, 5, 5, 9, 12}, R_TWO[] = {4, 9, 4, 9, 13};
constexpr uint8_t R_JACKS[] = {11, 3, 11, 7, 9}, R_TENS[] = {10, 3, 10, 7, 9}, R_ACES[] = {14, 14, 2, 6, 8};
constexpr uint8_t S_SAME[] = {1, 1, 1, 1, 1}, S_MIX[] = {0, 1, 2, 3, 0};
static_assert(evaluate(R_WHEEL, S_MIX) == H_STRAIGHT, "A-2-3-4-5 ist eine Strasse");
static_assert(evaluate(R_WHEEL, S_SAME) == H_STRAIGHT_FLUSH, "A-2-3-4-5 in einer Farbe ist Straight Flush");
static_assert(evaluate(R_WRAP, S_MIX) == H_NONE, "K-A-2-3-4 ist keine Strasse");
static_assert(evaluate(R_ROYAL, S_SAME) == H_ROYAL && evaluate(R_ROYAL, S_MIX) == H_STRAIGHT, "Royal Flush");
static_assert(evaluate(R_SF, S_SAME) == H_STRAIGHT_FLUSH && evaluate(R_FLUSH, S_SAME) == H_FLUSH, "Flush");
static_assert(evaluate(R_FULL, S_MIX) == H_FULL && evaluate(R_QUADS, S_MIX) == H_QUADS, "Full House, Vierling");
static_assert(evaluate(R_TRIPS, S_MIX) == H_TRIPS && evaluate(R_TWO, S_MIX) == H_TWO_PAIR, "Drilling, zwei Paare");
static_assert(evaluate(R_JACKS, S_MIX) == H_JACKS && evaluate(R_ACES, S_MIX) == H_JACKS, "Buben und Asse zahlen");
static_assert(evaluate(R_TENS, S_MIX) == H_NONE, "ein Paar Zehner zahlt nichts");
static_assert(payout(H_ROYAL, 10) == 2500 && payout(H_JACKS, 10) == 10 && payout(H_NONE, 10) == 0, "Auszahlung");

}  // namespace poker
