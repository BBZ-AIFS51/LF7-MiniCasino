// Bildschirme des Casinos und die Liste der Spiele.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace ui {
struct GameInfo {
  const char* name;
  const lv_image_dsc_t* icon;
  uint32_t accent;
};
constexpr int GAME_COUNT = 24;
extern const GameInfo GAMES[GAME_COUNT];

void begin();  // Theme laden, Startbildschirm zeigen
void showHome(lv_screen_load_anim_t anim);
void showGame(int id);
void showRefill();   // Konto leer: 250-mal tippen fuer neue Chips
void showProfile();  // Statistik, Rekorde, Bestenliste
void showLogin();    // "Karte an den Leser halten": ohne Karte wird nicht gespielt
void refreshScreen();  // Vollfarben im Wechsel gegen Nachbilder (LCD), Tippen beendet
void saverBegin();     // Bildschirmschoner nach 3 min, nach 15 min Licht aus und abmelden
void saverWake();      // Karte aufgelegt: Schoner weg

// Wo man gerade ist: mitten im Spiel wechselt eine Karte nicht das Konto
enum class Where : uint8_t { Splash, Login, Home, Game, Other };
void setWhere(Where w);
bool busy();  // gerade in einem Spiel

// NFC: eine Karte wurde aufgelegt
void cardTapped(const uint8_t* uid, uint8_t len);
// In loop() aufrufen: zieht nach, wenn der Web-Admin Konten geaendert hat
void poll();
}  // namespace ui
