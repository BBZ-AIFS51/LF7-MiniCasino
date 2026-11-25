// Pinbelegung des 2.8" ESP32-S3 Displays (diymore / LCDwiki ES3C28P).
// Quelle: Schaltplan "2.8inch_ESP32-S3_Display_Schematic.pdf" von lcdwiki.com.
#pragma once
#include <stdint.h>

namespace pins {
// Display ILI9341V, 4-Draht-SPI
constexpr int LCD_SCK = 12, LCD_MOSI = 11, LCD_MISO = 13, LCD_CS = 10, LCD_DC = 46;
constexpr int LCD_BL = 45;  // high = Hintergrundlicht an

// Ein I2C-Bus fuer Touch (0x38), Audio-Chip (0x18) und die I2C-Buchse (spaeter NFC 0x24)
constexpr int I2C_SDA = 16, I2C_SCL = 15;
constexpr int TOUCH_RST = 18, TOUCH_INT = 17;

// Audio: ES8311 per I2S, Verstaerker SC8002B
constexpr int I2S_MCLK = 4, I2S_BCLK = 5, I2S_LRCK = 7, I2S_DOUT = 8, I2S_DIN = 6;
constexpr int AMP_EN = 1;  // low = Verstaerker an

constexpr int RGB_LED = 42;  // eine WS2812B
constexpr int SD_CLK = 38, SD_CMD = 40, SD_D0 = 39, SD_D1 = 41, SD_D2 = 48, SD_D3 = 47;
constexpr int BAT_ADC = 9;   // Akku ueber 200k/200k, also mal 2
constexpr int BOOT_KEY = 0;  // low = gedrueckt

// Erweiterungsbuchse (1,25 mm, 4 Pins, ohne Strom): IO2, IO3, IO14, IO21
constexpr int EXT_A = 2, EXT_B = 3, EXT_C = 14, EXT_D = 21;
}  // namespace pins

namespace i2c_addr {
constexpr uint8_t TOUCH = 0x38, CODEC = 0x18, NFC = 0x24;
}
