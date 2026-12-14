// Ersatz fuer NFC-Leser und WLAN im Simulator, dazu die Befehle "card", "nfc", "web" und "poll".
#include <stdio.h>
#include <stdlib.h>

#include <sstream>
#include <string>

#include "../src/app/funk.h"
#include "../src/app/nfc.h"
#include "../src/app/web.h"
#include "../src/ui/ui.h"

static bool simNfc = true, simWeb = false;

namespace nfc {
void begin() {}
bool ready() { return simNfc; }
bool poll(uint8_t*, uint8_t&) { return false; }
}  // namespace nfc

namespace funk {
void begin() {}
bool active() { return simNfc; }
bool connected() { return simNfc; }
bool cardReader() { return simNfc; }
bool poll(uint8_t*, uint8_t&) { return false; }
void wifiChanged() {}
}  // namespace funk

namespace web {
void begin() {}
void loop() {}
bool on() { return simWeb; }
void setOn(bool v) { simWeb = v; }
const char* ssid() { return "MiniCasino-1A2B"; }
const char* password() { return "kx7mq2wr"; }
const char* url() { return "http://192.168.4.1"; }
int clients() { return simWeb ? 1 : 0; }
}  // namespace web

void simCommand(const std::string& cmd, std::istringstream& in) {
  if (cmd == "card") {  // card 04A1B2C3D4: Karte auflegen
    std::string hex;
    in >> hex;
    uint8_t uid[10];
    uint8_t n = 0;
    for (size_t i = 0; i + 1 < hex.size() && n < 10; i += 2) uid[n++] = (uint8_t)strtoul(hex.substr(i, 2).c_str(), nullptr, 16);
    ui::cardTapped(uid, n);
  } else if (cmd == "nfc") {
    int v;
    in >> v;
    simNfc = v;
  } else if (cmd == "web") {
    int v;
    in >> v;
    simWeb = v;
  } else if (cmd == "game") {  // game 12: Spiel direkt oeffnen, nur von der Startseite aus
    int id;
    in >> id;
    if (ui::busy()) printf("FEHLER: noch im Spiel, game %d ausgelassen\n", id);
    else ui::showGame(id);
  } else if (cmd == "poll") {
    ui::poll();
  } else {
    printf("unbekannter Befehl %s\n", cmd.c_str());
  }
}
