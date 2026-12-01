// LVGL-Einstellungen fuer das MiniCasino. Alles, was hier fehlt, nimmt LVGL aus lv_conf_internal.h.
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16

// malloc der C-Bibliothek: grosse Bloecke landen automatisch im PSRAM
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD 15
#define LV_DPI_DEF 130
#define LV_USE_LOG 0

// Neon-Schein: Schatten bis 48 px (Breite + Radius) zwischenspeichern
#define LV_DRAW_SW_SHADOW_CACHE_SIZE 0
#define LV_DRAW_SW_CIRCLE_CACHE_SIZE 8

// Eigenes Theme statt des Standard-Themes
#define LV_USE_THEME_DEFAULT 0
#define LV_USE_THEME_SIMPLE 0

// Screenshot ueber USB
#define LV_USE_SNAPSHOT 1

// QR-Code zum Verbinden mit dem WLAN des Web-Admins
#define LV_USE_QRCODE 1

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#endif
