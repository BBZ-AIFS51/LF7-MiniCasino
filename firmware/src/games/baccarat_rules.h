// Regeln Baccarat (Punto Banco) mit 6 Decks. Zaehlt nur die Einerstelle der Summe: 10, B, D, K = 0, Ass = 1.
// Spieler und Bank bekommen je 2 Karten; 8 oder 9 ("natuerlich") beendet die Hand. Sonst zieht der Spieler
// bei 0-5 und steht bei 6-7, die Bank zieht nach der Tabelle unten.
// Auszahlung (Einsatz inklusive) und Rueckgabe im Schnitt, exakt fuer 6 Decks gerechnet:
//   Spieler x2      44,63 % Gewinn, bei Unentschieden Einsatz zurueck -> 98,76 %
//   Bank x1,95      45,87 % Gewinn (5 % Abzug), bei Unentschieden zurueck -> 98,94 %
//   Unentschieden x10   9,51 % -> 95,07 %
#pragma once
#include <stdint.h>

namespace baccarat {

enum Side : uint8_t { SIDE_PLAYER, SIDE_BANKER, SIDE_TIE };
constexpr uint32_t FACTOR100[] = {200, 195, 1000};

// Punktwert einer Karte, rank 2..14 (14 = Ass)
constexpr uint8_t point(uint8_t rank) { return rank == 14 ? 1 : rank >= 10 ? 0 : rank; }

constexpr uint8_t total(const uint8_t* ranks, uint8_t n) {
  uint8_t sum = 0;
  for (uint8_t i = 0; i < n; i++) sum += point(ranks[i]);
  return sum % 10;
}

constexpr bool isNatural(uint8_t points) { return points >= 8; }
constexpr bool playerDraws(uint8_t playerTotal) { return playerTotal <= 5; }

// third: Punktwert der dritten Spielerkarte, NO_THIRD wenn der Spieler stehen blieb
constexpr uint8_t NO_THIRD = 0xFF;
constexpr bool bankerDraws(uint8_t bank, uint8_t third) {
  return third == NO_THIRD ? bank <= 5
         : bank <= 2       ? true
         : bank == 3       ? third != 8
         : bank == 4       ? third >= 2 && third <= 7
         : bank == 5       ? third >= 4 && third <= 7
         : bank == 6       ? third == 6 || third == 7
                           : false;
}

constexpr Side winner(uint8_t player, uint8_t bank) {
  return player > bank ? SIDE_PLAYER : bank > player ? SIDE_BANKER : SIDE_TIE;
}

// Rueckzahlung; bei Unentschieden bekommen Wetten auf Spieler oder Bank den Einsatz zurueck
constexpr uint32_t payout(Side bet, Side won, uint32_t stake) {
  return bet == won ? (uint32_t)((uint64_t)stake * FACTOR100[bet] / 100) : won == SIDE_TIE ? stake : 0;
}

// ---------- Pruefungen beim Kompilieren ----------
static_assert(point(10) == 0 && point(11) == 0 && point(12) == 0 && point(13) == 0, "Zehner und Bilder zaehlen 0");
static_assert(point(14) == 1 && point(2) == 2 && point(9) == 9, "Ass zaehlt 1");
constexpr uint8_t K9A[] = {9, 14, 13}, S78[] = {7, 8}, KD[] = {13, 12};
static_assert(total(K9A, 3) == 0 && total(S78, 2) == 5 && total(KD, 2) == 0, "nur die Einerstelle zaehlt");
static_assert(isNatural(8) && isNatural(9) && !isNatural(7), "natuerlich");
static_assert(playerDraws(5) && !playerDraws(6), "Spieler zieht bis 5");
static_assert(bankerDraws(5, NO_THIRD) && !bankerDraws(6, NO_THIRD), "Spieler stand: Bank zieht bis 5");
static_assert(bankerDraws(2, 9) && bankerDraws(3, 9) && !bankerDraws(3, 8), "Bank 0-2 zieht, 3 nicht gegen eine 8");
static_assert(bankerDraws(4, 2) && !bankerDraws(4, 1) && !bankerDraws(4, 8), "Bank 4 zieht gegen 2-7");
static_assert(bankerDraws(5, 4) && !bankerDraws(5, 3) && bankerDraws(5, 7), "Bank 5 zieht gegen 4-7");
static_assert(bankerDraws(6, 6) && !bankerDraws(6, 5) && !bankerDraws(7, 6), "Bank 6 nur gegen 6-7, 7 steht");
static_assert(payout(SIDE_BANKER, SIDE_BANKER, 100) == 195 && payout(SIDE_PLAYER, SIDE_PLAYER, 100) == 200,
              "Bank zahlt 1,95, Spieler 2");
static_assert(payout(SIDE_TIE, SIDE_TIE, 100) == 1000 && payout(SIDE_TIE, SIDE_BANKER, 100) == 0, "Unentschieden");
static_assert(payout(SIDE_PLAYER, SIDE_TIE, 100) == 100 && payout(SIDE_BANKER, SIDE_PLAYER, 100) == 0, "zurueck");

}  // namespace baccarat
