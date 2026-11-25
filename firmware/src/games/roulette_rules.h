// Regeln des europaeischen Roulettes (eine Null). Reine Rechnung ohne Hardware, alles constexpr,
// damit der Compiler die wichtigsten Eigenschaften schon beim Bauen prueft (static_assert unten).
#pragma once
#include <stdint.h>

namespace roulette {

constexpr uint8_t POCKETS = 37;

// Reihenfolge der Faecher auf dem Rad, im Uhrzeigersinn ab der Null
constexpr uint8_t WHEEL[POCKETS] = {0,  32, 15, 19, 4,  21, 2,  25, 17, 34, 6,  27, 13,
                                    36, 11, 30, 8,  23, 10, 5,  24, 16, 33, 1,  20, 14,
                                    31, 9,  22, 18, 29, 7,  28, 12, 35, 3,  26};

constexpr uint64_t RED_MASK = (1ULL << 1) | (1ULL << 3) | (1ULL << 5) | (1ULL << 7) | (1ULL << 9) | (1ULL << 12) |
                              (1ULL << 14) | (1ULL << 16) | (1ULL << 18) | (1ULL << 19) | (1ULL << 21) |
                              (1ULL << 23) | (1ULL << 25) | (1ULL << 27) | (1ULL << 30) | (1ULL << 32) |
                              (1ULL << 34) | (1ULL << 36);

constexpr bool isRed(uint8_t n) { return n < POCKETS && (RED_MASK >> n) & 1; }
constexpr bool isBlack(uint8_t n) { return n > 0 && n < POCKETS && !isRed(n); }

// Wettfelder: 0..36 sind die Zahlen selbst, danach die Aussenwetten
enum Slot : uint8_t {
  SLOT_RED = POCKETS,
  SLOT_BLACK,
  SLOT_EVEN,
  SLOT_ODD,
  SLOT_LOW,     // 1 bis 18
  SLOT_HIGH,    // 19 bis 36
  SLOT_DOZEN1,  // 1 bis 12
  SLOT_DOZEN2,  // 13 bis 24
  SLOT_DOZEN3,  // 25 bis 36
  SLOT_COUNT
};

// Was ein Einsatz von 1 auf diesem Feld bei diesem Ergebnis zurueckbringt (Einsatz eingerechnet).
// Die Null verliert alle Aussenwetten.
constexpr uint8_t multiplier(uint8_t slot, uint8_t result) {
  if (result >= POCKETS) return 0;
  if (slot < POCKETS) return slot == result ? 36 : 0;
  if (result == 0) return 0;
  switch (slot) {
    case SLOT_RED: return isRed(result) ? 2 : 0;
    case SLOT_BLACK: return isBlack(result) ? 2 : 0;
    case SLOT_EVEN: return result % 2 == 0 ? 2 : 0;
    case SLOT_ODD: return result % 2 == 1 ? 2 : 0;
    case SLOT_LOW: return result <= 18 ? 2 : 0;
    case SLOT_HIGH: return result >= 19 ? 2 : 0;
    case SLOT_DOZEN1: return result <= 12 ? 3 : 0;
    case SLOT_DOZEN2: return result >= 13 && result <= 24 ? 3 : 0;
    case SLOT_DOZEN3: return result >= 25 ? 3 : 0;
    default: return 0;
  }
}

// Stelle einer Zahl auf dem Rad (0..36), fuer die Animation
constexpr uint8_t wheelIndex(uint8_t number) {
  for (uint8_t i = 0; i < POCKETS; i++)
    if (WHEEL[i] == number) return i;
  return 0;
}

// ---------- Pruefungen beim Kompilieren ----------

constexpr uint8_t countRed() {
  uint8_t c = 0;
  for (uint8_t n = 0; n < POCKETS; n++) c += isRed(n);
  return c;
}

constexpr bool wheelHasEveryNumberOnce() {
  for (uint8_t n = 0; n < POCKETS; n++) {
    uint8_t seen = 0;
    for (uint8_t i = 0; i < POCKETS; i++) seen += WHEEL[i] == n;
    if (seen != 1) return false;
  }
  return true;
}

// Ueber alle 37 Ergebnisse zusammengezaehlt bringt jedes Feld genau 36 zurueck.
// Bei 37 gleich wahrscheinlichen Faechern behaelt die Bank also 1/37 (2,7 %), bei jeder Wette gleich.
constexpr bool everySlotPays36() {
  for (uint8_t s = 0; s < SLOT_COUNT; s++) {
    uint16_t sum = 0;
    for (uint8_t r = 0; r < POCKETS; r++) sum += multiplier(s, r);
    if (sum != 36) return false;
  }
  return true;
}

constexpr bool colorsAlternateOnWheel() {
  for (uint8_t i = 1; i + 1 < POCKETS; i++)
    if (isRed(WHEEL[i]) == isRed(WHEEL[i + 1])) return false;
  return true;
}

static_assert(countRed() == 18, "18 rote Zahlen");
static_assert(wheelHasEveryNumberOnce(), "jede Zahl genau einmal auf dem Rad");
static_assert(everySlotPays36(), "jede Wette hat denselben Bankvorteil von 1/37");
static_assert(colorsAlternateOnWheel(), "Rot und Schwarz wechseln sich auf dem Rad ab");
static_assert(multiplier(SLOT_RED, 0) == 0 && multiplier(0, 0) == 36, "Null: Aussenwetten verlieren, die 0 selbst gewinnt");
static_assert(multiplier(SLOT_DOZEN2, 24) == 3 && multiplier(SLOT_DOZEN3, 24) == 0, "Dutzend-Grenzen");
static_assert(wheelIndex(26) == 36 && wheelIndex(0) == 0, "Radposition");

}  // namespace roulette
