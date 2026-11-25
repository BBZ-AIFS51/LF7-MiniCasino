// Bildschirme des Casinos und die Liste der Spiele.
#pragma once
#include <lvgl.h>

namespace ui {
struct GameInfo {
  const char* name;
  const lv_image_dsc_t* icon;
  uint32_t accent;
  const char* teaser;
  const char* comesIn;
};
constexpr int GAME_COUNT = 6;
extern const GameInfo GAMES[GAME_COUNT];

void begin();              // Theme laden, Startbildschirm zeigen
void showHome(lv_screen_load_anim_t anim);
void showGame(int id);
void showRefill();         // Konto leer: 1000-mal tippen fuer neue Chips
}  // namespace ui
