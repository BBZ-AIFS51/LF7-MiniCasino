// Regeln der Slots: drei Walzen mit je 20 Feldern, drei sichtbare Reihen, fuenf Gewinnlinien.
// Alles constexpr; der Compiler rechnet die Auszahlungsquote beim Bauen nach.
#pragma once
#include <stdint.h>

namespace slots {

enum Sym : uint8_t { SEVEN, GEM, BELL, STAR, CLOVER, CHERRY, SYM_COUNT };

constexpr uint8_t REELS = 3, ROWS = 3, LINES = 5, STRIP = 20;

// Jede Walze: 1x Sieben, 2x Diamant, 2x Glocke, 3x Stern, 5x Kleeblatt, 7x Kirsche, nur anders gemischt
constexpr uint8_t STRIPS[REELS][STRIP] = {
    {CHERRY, CLOVER, STAR, CHERRY, BELL, CLOVER, CHERRY, GEM, CHERRY, STAR, CLOVER, SEVEN, CHERRY, CLOVER, BELL,
     CHERRY, STAR, GEM, CLOVER, CHERRY},
    {CLOVER, CHERRY, GEM, CLOVER, CHERRY, STAR, CHERRY, BELL, CLOVER, CHERRY, SEVEN, STAR, CHERRY, CLOVER, GEM,
     CHERRY, BELL, CLOVER, STAR, CHERRY},
    {STAR, CHERRY, CLOVER, BELL, CHERRY, CLOVER, GEM, CHERRY, STAR, CLOVER, CHERRY, SEVEN, CLOVER, CHERRY, BELL,
     STAR, CHERRY, GEM, CLOVER, CHERRY},
};

// Gewinnlinien als Reihe je Walze: oben, Mitte, unten, Diagonale runter, Diagonale hoch
constexpr uint8_t LINE_ROWS[LINES][REELS] = {{0, 0, 0}, {1, 1, 1}, {2, 2, 2}, {0, 1, 2}, {2, 1, 0}};

// Dreimal dasselbe Symbol auf einer Linie, als Vielfaches des Linieneinsatzes
constexpr uint16_t PAY3[SYM_COUNT] = {200, 60, 30, 15, 10, 6};
constexpr uint16_t PAY_TWO_CHERRIES = 2;  // Kirsche, Kirsche, etwas anderes (von links)
constexpr uint16_t PAY_ONE_CHERRY = 1;    // Kirsche ganz links, dann keine Kirsche

constexpr uint16_t linePay(uint8_t a, uint8_t b, uint8_t c) {
  if (a == b && b == c) return PAY3[a];
  if (a == CHERRY && b == CHERRY) return PAY_TWO_CHERRIES;
  if (a == CHERRY && b != CHERRY) return PAY_ONE_CHERRY;
  return 0;
}

// Linieneinsatz = Einsatz / 5, deshalb sind alle Einsaetze Vielfache von 5
constexpr uint32_t lineWin(uint16_t pay, uint32_t stake) { return pay * (stake / LINES); }

// ---------- Pruefungen beim Kompilieren ----------

constexpr uint8_t count(uint8_t reel, uint8_t sym) {
  uint8_t c = 0;
  for (uint8_t i = 0; i < STRIP; i++) c += STRIPS[reel][i] == sym;
  return c;
}

constexpr bool reelsHaveSameMix() {
  for (uint8_t s = 0; s < SYM_COUNT; s++)
    if (count(0, s) != count(1, s) || count(1, s) != count(2, s)) return false;
  return true;
}

// Summe aller Linienauszahlungen ueber alle 20 x 20 x 20 Stopps. Geteilt durch 8000 ist das die
// Rueckzahlung je eingesetzter Linieneinheit, also die Auszahlungsquote.
constexpr uint32_t totalPayAllStops() {
  uint32_t sum = 0;
  for (uint8_t a = 0; a < STRIP; a++)
    for (uint8_t b = 0; b < STRIP; b++)
      for (uint8_t c = 0; c < STRIP; c++) sum += linePay(STRIPS[0][a], STRIPS[1][b], STRIPS[2][c]);
  return sum;
}

constexpr uint32_t RTP_PER_MILLE = totalPayAllStops() * 1000 / (STRIP * STRIP * STRIP);

static_assert(reelsHaveSameMix(), "alle Walzen haben dieselbe Symbolmischung");
static_assert(count(0, SEVEN) == 1 && count(0, CHERRY) == 7, "Sieben selten, Kirsche haeufig");
static_assert(totalPayAllStops() == 7727, "Auszahlung je 8000 Stopps");
static_assert(RTP_PER_MILLE >= 950 && RTP_PER_MILLE < 980, "Auszahlungsquote zwischen 95 und 98 Prozent");

}  // namespace slots
