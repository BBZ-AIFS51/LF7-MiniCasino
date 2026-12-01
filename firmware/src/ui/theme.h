// Stil "Neon-Nacht": Farben, Schriften und die wiederkehrenden Bausteine der Oberflaeche.
#pragma once
#include <lvgl.h>
#include <stddef.h>

#include "../assets/assets.h"

namespace theme {
constexpr uint32_t BG0 = 0x0B0B16, BG1 = 0x12122A, BG2 = 0x17112E, TILE = 0x17172E, LINE = 0x2A2A50;
constexpr uint32_t PINK = 0xFF4FA3, CYAN = 0x36E2FF, VIOLET = 0x9B6BFF, TEXT = 0xEDEBFF, MUTED = 0x8E8BB8;
constexpr uint32_t GOLD = 0xFFD84D, GREEN = 0x3DFFA0, RED = 0xFF4D6D;

inline lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }

// Im Gehaeuse trifft man den aeussersten Bildschirmrand schlecht. Knoepfe bleiben mindestens SAFE px davon weg,
// die untere Knopfreihe liegt bei ROW_Y..ROW_Y+ROW_H.
constexpr int SAFE = 12;
constexpr int ROW_Y = 190, ROW_H = 32;

void init();

// Neuer Bildschirm mit dem dunklen Verlauf als Hintergrund.
lv_obj_t* newScreen();

// Kopfzeile. Mit onBack gibt es links einen Zurueck-Knopf (Wischen nach rechts geht auch), sonst den Spieler.
// Rechts der Kontostand; zurueck kommt dessen Label, damit Spiele ihn aktualisieren koennen.
// Mit onSettings gibt es neben dem Kontostand ein Zahnrad, mit onBalance ist der Kontostand antippbar,
// mit onPlayer der Spielername (fuehrt zum Profil).
lv_obj_t* header(lv_obj_t* scr, const char* title, lv_event_cb_t onBack, lv_event_cb_t onSettings = nullptr,
                 lv_event_cb_t onBalance = nullptr, lv_event_cb_t onPlayer = nullptr);

// Kontostand in der Kopfzeile neu zeigen (nach Aenderungen vom Web-Admin)
void refreshHeaderBalance();

// Kurze Meldung oben in der Mitte, verschwindet von selbst
void toast(const char* text, uint32_t color = TEXT);

// Flaeche mit Leuchtrand in der Akzentfarbe, leuchtet beim Druecken auf. Kind 0 ist der Rahmen.
lv_obj_t* neonButton(lv_obj_t* parent, uint32_t accent, int w, int h, int radius = 14);

lv_obj_t* label(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color);

void formatCredits(char* out, size_t n, uint32_t value);  // 12500 -> "12.500"
void updateBalance(lv_obj_t* balanceLabel);                // zeigt den gespeicherten Kontostand
void showCredits(lv_obj_t* balanceLabel, uint32_t value);  // zeigt einen beliebigen Betrag
}  // namespace theme
