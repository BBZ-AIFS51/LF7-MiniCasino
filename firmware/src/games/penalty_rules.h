// Elfmeter: Schuss nach links, in die Mitte oder nach rechts. Der Torwart springt zufaellig in eine der drei
// Ecken, jede gleich wahrscheinlich. Tor, wenn er falsch liegt (2 von 3): x1,45 (abgerundet), im Schnitt
// 2 x 1,45 / 3 = 96,7 % des Einsatzes, egal wohin. Nach einem Tor kann der ganze Topf erneut geschossen werden,
// jeder Schuss wieder mit 96,7 %. Nach MAX_GOALS Toren wird ausgezahlt.
#pragma once
#include <stdint.h>

namespace penalty {

enum Zone : uint8_t { ZONE_LEFT, ZONE_MID, ZONE_RIGHT, ZONES };
constexpr uint32_t FACTOR100 = 145;  // Faktor mal 100 je Tor
constexpr uint8_t MAX_GOALS = 8;     // hoechstens x1,45 hoch 8 (knapp x19,5)

constexpr bool goal(Zone shot, Zone keeper) { return shot != keeper; }
constexpr uint32_t applyFactor(uint32_t pot) { return (uint32_t)((uint64_t)pot * FACTOR100 / 100); }

static_assert(goal(ZONE_LEFT, ZONE_RIGHT) && !goal(ZONE_MID, ZONE_MID), "Tor oder gehalten");
static_assert(applyFactor(100) == 145 && applyFactor(15) == 21 && applyFactor(145) == 210, "abrunden");

// Summe der Auszahlungen ueber alle 3 Torwart-Ecken, Einsatz 100 je Schuss
constexpr uint32_t sumPaid(Zone shot) {
  uint32_t s = 0;
  for (int k = 0; k < ZONES; k++) s += goal(shot, (Zone)k) ? applyFactor(100) : 0;
  return s;
}
constexpr bool fair(Zone shot) { return sumPaid(shot) >= ZONES * 95 && sumPaid(shot) <= ZONES * 98; }

static_assert(sumPaid(ZONE_LEFT) == 290 && sumPaid(ZONE_MID) == 290 && sumPaid(ZONE_RIGHT) == 290, "96,7 %");
static_assert(fair(ZONE_LEFT) && fair(ZONE_MID) && fair(ZONE_RIGHT), "jeder Schuss zahlt im Schnitt 95 bis 98 %");

// Groesster Topf nach MAX_GOALS Toren, hier fuer Einsatz 1.000
constexpr uint32_t maxPot(uint32_t stake) {
  for (int i = 0; i < MAX_GOALS; i++) stake = applyFactor(stake);
  return stake;
}
static_assert(maxPot(1000) > 19000 && maxPot(1000) < 19600, "Topf nach 8 Toren knapp x19,5");

}  // namespace penalty
