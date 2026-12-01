// Web-Admin: das Casino macht ein eigenes WLAN auf, im Browser lassen sich Konten verwalten.
// Aus, bis man es in den Einstellungen einschaltet; der Zustand wird gespeichert.
#pragma once

namespace web {
void begin();  // startet das WLAN, falls es zuletzt an war
void loop();   // in loop() aufrufen: Anfragen beantworten
bool on();
void setOn(bool on);
const char* ssid();      // "MiniCasino-1A2B"
const char* password();  // einmal zufaellig erzeugt, bleibt gespeichert
const char* url();       // "http://192.168.4.1"
int clients();           // verbundene Geraete
}  // namespace web
