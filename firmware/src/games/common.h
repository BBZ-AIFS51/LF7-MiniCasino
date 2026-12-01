// Bausteine, die mehrere Spiele brauchen: Zufall, Einsatzwahl, einfache Flaechen und Knoepfe.
#pragma once
#include <lvgl.h>
#include <stdint.h>

#include "../app/store.h"

namespace games {

// Gleichverteilt 0..n-1 aus dem Hardware-Zufallsgenerator, ohne Verzerrung durch den Rest
uint32_t randomBelow(uint32_t n);
// Gleichverteilt in [0, 1)
float randomUnit();

constexpr uint32_t MIN_STAKE = store::MIN_STAKE;  // kleinster Einsatz; wer weniger hat, ist pleite

// Nummern der Spiele, wie in ui::GAMES und in der Statistik
enum GameId : uint8_t {
  ROULETTE, SLOTS, BLACKJACK, MINES, CRASH, HILO, PLINKO, DICE,
  COIN, LIMBO, TOWER, BALLOON, KENO, SCRATCH, WHEEL, RACE,
  POKER, BACCARAT, WAR, CUPS, SICBO, SEVEN, RPS, PENALTY,
  GAME_IDS
};
static_assert(GAME_IDS == store::GAMES, "Statistik braucht einen Platz je Spiel");

// Runde abrechnen: Gewinn gutschreiben, Statistik, Kontostand in der Kopfzeile, passender Klang.
// stake = alles, was in der Runde gesetzt wurde (schon abgezogen), payout = was zurueckkommt (0 bei Verlust).
void settle(GameId game, uint32_t stake, uint32_t payout, lv_obj_t* balanceLabel);
constexpr uint32_t STAKES[] = {10, 20, 50, 100, 200, 500, 1000, 2000};  // Stufen fuer + und −

// Einsatzwahl "−  50  +". + und − springen zur naechsten Stufe, Tippen auf den Betrag oeffnet das Ziffernfeld.
// Aendert *stake direkt; onChange (optional) wird danach aufgerufen. step: Einsatz muss durch step teilbar sein.
lv_obj_t* stakeBar(lv_obj_t* parent, uint32_t* stake, int w, void (*onChange)() = nullptr, uint32_t step = 1);
void stakeBarEnable(lv_obj_t* bar, bool on);
void stakeBarRefresh(lv_obj_t* bar);
// Einsatz auf das Guthaben begrenzen und auf step abrunden (MIN_STAKE bleibt, auch wenn das Geld nicht reicht)
uint32_t clampStake(uint32_t stake, uint32_t step = 1);
bool broke();          // weniger als MIN_STAKE auf dem Konto
bool refillIfBroke();  // pleite: zum Nachschub wechseln und true liefern (nur zwischen zwei Runden aufrufen)

// Ziffernfeld ueber dem aktuellen Bildschirm. cb kommt nur bei "OK", mit einem Betrag in [min, max], durch step teilbar.
using AmountCb = void (*)(uint32_t value, void* user);
void askAmount(const char* title, uint32_t current, uint32_t min, uint32_t max, uint32_t step, AmountCb cb,
               void* user = nullptr);

// Flaeche ohne Stil, nicht anklickbar
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h);
// Neon-Knopf mit Text
lv_obj_t* textButton(lv_obj_t* parent, uint32_t accent, int w, int h, const char* text, const lv_font_t* font,
                     lv_event_cb_t cb, void* user = nullptr);
void setEnabled(lv_obj_t* obj, bool on);

// Zurueck zur Spielauswahl (als Ereignis fuer den Zurueck-Pfeil)
void backToHome(lv_event_t*);

// "+1.250" oder "1.250"
void credits(char* out, size_t n, uint32_t value, bool plus = false);

}  // namespace games
