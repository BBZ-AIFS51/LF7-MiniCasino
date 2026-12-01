// Gluecksrad: 20 gleich grosse Felder, jedes mit einem Faktor. Gezogen wird ein Feld (alle gleich
// wahrscheinlich), danach wird die Drehung so geplant, dass der Zeiger oben genau darauf stehen bleibt.
// Der Schnitt der 20 Faktoren ist 0,965: im Mittel kommen 96,5 % des Einsatzes zurueck.
#pragma once
#include <stdint.h>

namespace wheel {

constexpr int SEGMENTS = 20, SEG_DEG = 360 / SEGMENTS;

// Faktoren in Zehnteln, im Uhrzeigersinn ab dem Feld, das bei Winkel 0 unter dem Zeiger liegt
constexpr uint16_t MULT[SEGMENTS] = {50, 0, 15, 5, 0, 20, 0, 13, 5, 0, 30, 0, 15, 0, 20, 5, 0, 15, 0, 0};

constexpr uint32_t multSum() {
  uint32_t s = 0;
  for (uint16_t m : MULT) s += m;
  return s;
}

// Auszahlungsquote in Promille
constexpr uint32_t RTP_PERMILLE = multSum() * 1000 / (SEGMENTS * 10);

constexpr uint32_t payout(uint32_t stake, int seg) { return (uint64_t)stake * MULT[seg] / 10; }

// Feld unter dem Zeiger, wenn das Rad um "angle" Grad im Uhrzeigersinn gedreht ist
constexpr int segmentAt(int32_t angle) {
  int32_t rel = ((-angle) % 360 + 360) % 360;
  return rel / SEG_DEG;
}

// Endwinkel 0..359, bei dem der Zeiger auf Feld seg steht, off Grad neben dessen Mitte (|off| <= 7)
constexpr int32_t landingAngle(int seg, int off) {
  return ((360 - (seg * SEG_DEG + SEG_DEG / 2 + off)) % 360 + 360) % 360;
}

constexpr bool landingsHit() {
  for (int s = 0; s < SEGMENTS; s++)
    for (int off = -7; off <= 7; off++)
      if (segmentAt(landingAngle(s, off)) != s) return false;
  return true;
}

constexpr int count(uint16_t m) {
  int c = 0;
  for (uint16_t x : MULT) c += x == m;
  return c;
}

static_assert(SEGMENTS * SEG_DEG == 360, "Felder fuellen den Kreis");
static_assert(multSum() == 193, "Summe der Faktoren 19,3");
static_assert(RTP_PERMILLE >= 960 && RTP_PERMILLE <= 970, "Schnitt der Faktoren 0,96 bis 0,97");
static_assert(RTP_PERMILLE >= 950 && RTP_PERMILLE <= 980, "Auszahlungsquote zwischen 95 und 98 Prozent");
static_assert(count(0) == 9 && count(50) == 1, "9 Nullen, eine Fuenf");
static_assert(landingsHit(), "geplanter Endwinkel trifft das gezogene Feld");
static_assert(segmentAt(0) == 0 && segmentAt(-1) == 0 && segmentAt(1) == SEGMENTS - 1, "Zeiger oben");
static_assert(payout(10, 0) == 50 && payout(15, 3) == 7 && payout(100, 1) == 0, "abrunden");

}  // namespace wheel
