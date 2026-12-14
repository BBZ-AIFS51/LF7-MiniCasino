// Externer Kartenleser per Funk (ESP-NOW). Laeuft, wenn am Board selbst kein PN532 steckt.
#pragma once
#include <stdint.h>

namespace funk {
void begin();        // nach web::begin(): WLAN-Chip fuer ESP-NOW vorbereiten
bool active();       // hoert auf einen Kartenleser
bool connected();    // in den letzten Sekunden etwas vom Leser gehoert
bool cardReader();   // irgendein Kartenleser da: am Board (nfc) oder per Funk
// In loop() aufrufen. Liefert true, wenn der Leser eine Karte gemeldet hat.
bool poll(uint8_t* uid, uint8_t& len);
void wifiChanged();  // der Web-Admin hat das WLAN umgeschaltet: Kanal und ESP-NOW neu setzen
}  // namespace funk
