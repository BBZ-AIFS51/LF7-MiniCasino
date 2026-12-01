// Rubbellos: 3 x 3 Felder, drei gleiche Symbole gewinnen. Das Ergebnis steht beim Kauf fest:
// Zuerst wird die Gewinnstufe gezogen (Promille-Tabelle), dann ein passendes Feld gebaut.
// Gewinn: genau ein Drilling, die anderen Symbole hoechstens doppelt. Niete: gar kein Drilling.
#pragma once
#include <stdint.h>

namespace scratch {

enum Sym : uint8_t { SYM_SEVEN, SYM_GEM, SYM_BELL, SYM_STAR, SYM_CLOVER, SYM_CHERRY, SYM_COUNT };
constexpr int CELLS = 9, NO_WIN = SYM_COUNT;

// Chance je Gewinnstufe in Promille und Faktor; der Rest (585 Promille) ist eine Niete
constexpr uint16_t CHANCE[SYM_COUNT] = {1, 4, 15, 30, 100, 265};
constexpr uint16_t FACTOR[SYM_COUNT] = {100, 25, 10, 5, 2, 1};

constexpr uint32_t winPermille() {
  uint32_t s = 0;
  for (int t = 0; t < SYM_COUNT; t++) s += CHANCE[t];
  return s;
}

// Auszahlungsquote in Promille
constexpr uint32_t rtpPermille() {
  uint32_t s = 0;
  for (int t = 0; t < SYM_COUNT; t++) s += CHANCE[t] * FACTOR[t];
  return s;
}

// Stufe aus einer Zufallszahl 0..999
constexpr int tierFor(uint32_t r) {
  for (int t = 0; t < SYM_COUNT; t++) {
    if (r < CHANCE[t]) return t;
    r -= CHANCE[t];
  }
  return NO_WIN;
}

constexpr uint32_t payout(uint32_t stake, int tier) { return tier < SYM_COUNT ? (uint64_t)stake * FACTOR[tier] : 0; }

// Feld zur Stufe bauen. rnd(n) liefert 0..n-1. Die uebrigen Felder kommen aus einem Vorrat,
// der jedes andere Symbol genau zweimal enthaelt; so entsteht nie ein zweiter Drilling.
template <class Rng>
constexpr void makeField(uint8_t (&field)[CELLS], int tier, Rng& rnd) {
  uint8_t pool[2 * SYM_COUNT] = {};
  int n = 0, k = 0;
  for (int s = 0; s < SYM_COUNT; s++)
    if (s != tier) pool[n++] = (uint8_t)s, pool[n++] = (uint8_t)s;
  if (tier < SYM_COUNT)
    while (k < 3) field[k++] = (uint8_t)tier;
  while (k < CELLS) {
    int j = (int)rnd((uint32_t)n);
    field[k++] = pool[j];
    pool[j] = pool[--n];
  }
  for (int i = CELLS - 1; i > 0; i--) {  // mischen
    int j = (int)rnd((uint32_t)(i + 1));
    uint8_t t = field[i];
    field[i] = field[j];
    field[j] = t;
  }
}

// Symbol des einzigen Drillings, NO_WIN ohne Drilling, -1 wenn das Feld kaputt ist
constexpr int tripleOf(const uint8_t (&field)[CELLS]) {
  int found = NO_WIN;
  for (int s = 0; s < SYM_COUNT; s++) {
    int c = 0;
    for (uint8_t f : field) c += f == s;
    if (c < 3) continue;
    if (c > 3 || found != NO_WIN) return -1;
    found = s;
  }
  return found;
}

// ---------- Pruefungen beim Kompilieren ----------

struct TestRng {  // einfacher LCG, nur fuer die Pruefungen
  uint32_t s;
  constexpr uint32_t operator()(uint32_t n) {
    s = s * 1103515245u + 12345u;
    return (s >> 16) % n;
  }
};

constexpr bool fieldsMatchTiers() {
  for (int tier = 0; tier <= NO_WIN; tier++)
    for (uint32_t seed = 1; seed <= 40; seed++) {
      TestRng r{seed * 7919u};
      uint8_t f[CELLS] = {};
      makeField(f, tier, r);
      if (tripleOf(f) != tier) return false;
    }
  return true;
}

constexpr bool tiersMatchChances() {
  uint32_t seen[SYM_COUNT + 1] = {};
  for (uint32_t r = 0; r < 1000; r++) seen[tierFor(r)]++;
  for (int t = 0; t < SYM_COUNT; t++)
    if (seen[t] != CHANCE[t]) return false;
  return seen[NO_WIN] == 1000 - winPermille();
}

static_assert(winPermille() == 415, "Gewinnchance 41,5 %");
static_assert(rtpPermille() == 965, "Quote 96,5 %");
static_assert(rtpPermille() >= 950 && rtpPermille() <= 980, "Auszahlungsquote zwischen 95 und 98 Prozent");
static_assert(tiersMatchChances(), "Stufen passen zur Promille-Tabelle");
static_assert(fieldsMatchTiers(), "Feld passt immer zur gezogenen Stufe");
static_assert(payout(50, SYM_SEVEN) == 5000 && payout(50, SYM_CHERRY) == 50 && payout(50, NO_WIN) == 0, "Auszahlung");

}  // namespace scratch
