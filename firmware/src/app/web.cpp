// Web-Admin ueber ein eigenes WLAN (Access Point). Alles laeuft in loop(), also im selben Faden wie die
// Oberflaeche: Aenderungen gehen direkt in den Speicher, ui::poll() zieht die Anzeige nach.
#include "web.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_random.h>

#include "../ui/ui.h"
#include "funk.h"
#include "nfc.h"
#include "store.h"
#include "web_page.h"

namespace {
WebServer server(80);
DNSServer dns;
bool running = false;
char ssidBuf[24] = "", passBuf[12] = "";

void loadCredentials() {
  if (ssidBuf[0]) return;
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);  // geht auch, solange das WLAN noch aus ist
  snprintf(ssidBuf, sizeof ssidBuf, "MiniCasino-%02X%02X", mac[4], mac[5]);
  Preferences p;
  p.begin("web", false);
  if (p.getString("pass", passBuf, sizeof passBuf) < 9) {
    // ohne Zeichen, die man verwechselt (0/O, 1/l/I)
    const char* abc = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; i++) passBuf[i] = abc[esp_random() % 31];
    passBuf[8] = 0;
    p.putString("pass", passBuf);
  }
  p.end();
}

// ---------- JSON ----------

void jsonStr(String& o, const char* s) {
  o += '"';
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') o += '\\';
    if ((uint8_t)*s >= 0x20) o += *s;
  }
  o += '"';
}

void jsonNum(String& o, const char* key, unsigned long long v, bool comma = true) {
  char buf[48];
  snprintf(buf, sizeof buf, "\"%s\":%llu%s", key, v, comma ? "," : "");
  o += buf;
}

void handleState() {
  String o;
  o.reserve(14000);
  const store::Settings& cfg = store::settings();
  o += "{";
  jsonNum(o, "cur", store::current());
  o += "\"busy\":";
  o += ui::busy() ? "true," : "false,";
  o += "\"nfc\":";
  o += funk::cardReader() ? "true," : "false,";
  o += "\"settings\":{";
  jsonNum(o, "start", cfg.startBalance);
  jsonNum(o, "taps", cfg.refillTaps);
  jsonNum(o, "reward", cfg.refillReward, false);
  o += "},\"games\":[";
  for (int g = 0; g < ui::GAME_COUNT; g++) {
    if (g) o += ',';
    jsonStr(o, ui::GAMES[g].name);
  }
  o += "],\"accounts\":[";
  bool first = true;
  for (int i = 0; i < store::MAX_ACCOUNTS; i++) {
    if (i == 0 || !store::exists(i)) continue;  // 0 ist "niemand angemeldet", kein Konto
    const store::Account& a = store::account(i);
    const store::Stats& s = a.stats;
    if (!first) o += ',';
    first = false;
    o += "{";
    jsonNum(o, "id", i);
    o += "\"name\":";
    jsonStr(o, a.name);
    char uid[40];
    store::uidText(a, uid, sizeof uid);
    o += ",\"uid\":";
    jsonStr(o, a.uidLen ? uid : "");
    o += ",";
    jsonNum(o, "bal", a.balance);
    jsonNum(o, "rounds", s.rounds);
    jsonNum(o, "wins", s.wins);
    jsonNum(o, "wagered", s.wagered);
    jsonNum(o, "paid", s.paidOut);
    jsonNum(o, "bigWin", s.biggestWin);
    jsonNum(o, "bigWinGame", s.biggestWinGame);
    jsonNum(o, "bigBet", s.biggestBet);
    jsonNum(o, "peak", s.peakBalance);
    jsonNum(o, "bankrupt", s.bankrupt);
    jsonNum(o, "refills", s.refills);
    jsonNum(o, "streak", s.bestStreak);
    o += "\"games\":[";
    for (int g = 0; g < store::GAMES; g++) {
      char buf[64];
      snprintf(buf, sizeof buf, "%s[%lu,%lu,%lu,%lu]", g ? "," : "", (unsigned long)s.game[g].rounds,
               (unsigned long)s.game[g].wins, (unsigned long)s.game[g].bestWin, (unsigned long)s.game[g].bestFactor);
      o += buf;
    }
    o += "]}";
  }
  o += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", o);
}

long argNum(const char* name, long def) {
  if (!server.hasArg(name) || server.arg(name).length() == 0) return def;
  return server.arg(name).toInt();
}

void handleAccount() {
  int id = argNum("id", -1);
  String action = server.arg("action");
  if (id == 0 || !store::exists(id)) {
    server.send(404, "text/plain", "Konto gibt es nicht");
    return;
  }
  bool changesWho = action == "login" || action == "logout" || (action == "delete" && id == store::current());
  if (changesWho && ui::busy()) {
    server.send(409, "text/plain", "Gerade läuft ein Spiel. Erst am Casino zurück zur Auswahl.");
    return;
  }
  if (action == "save") {
    if (server.hasArg("name") && server.arg("name") != store::account(id).name) {
      if (!store::rename(id, server.arg("name").c_str())) {
        server.send(400, "text/plain", "Name ungültig");
        return;
      }
    }
    long add = argNum("add", 0);
    long bal = argNum("bal", -1);
    constexpr long long LIMIT = 2000000000LL;
    long long next = add ? (long long)store::account(id).balance + add : bal;
    if (next > LIMIT) next = LIMIT;
    if (next >= 0 && (uint32_t)next != store::account(id).balance) store::setBalanceOf(id, (uint32_t)next);
    else if (add && next < 0) store::setBalanceOf(id, 0);
    server.send(200, "text/plain", "Gespeichert");
  } else if (action == "reset") {
    store::resetStats(id);
    server.send(200, "text/plain", "Statistik zurückgesetzt");
  } else if (action == "delete") {
    if (!store::remove(id)) {
      server.send(400, "text/plain", "Den Gast gibt es immer");
      return;
    }
    server.send(200, "text/plain", "Gelöscht");
  } else if (action == "login") {
    store::select(id);
    server.send(200, "text/plain", "Angemeldet");
  } else if (action == "logout") {
    store::select(0);
    server.send(200, "text/plain", "Abgemeldet");
  } else {
    server.send(400, "text/plain", "Unbekannte Aktion");
  }
}

void handleReset() {
  if (server.arg("confirm") != "RESET") {
    server.send(400, "text/plain", "Zum Bestätigen RESET eintippen");
    return;
  }
  if (ui::busy()) {
    server.send(409, "text/plain", "Gerade läuft ein Spiel. Erst am Casino zurück zur Auswahl.");
    return;
  }
  store::factoryReset();
  ui::showHome(LV_SCR_LOAD_ANIM_FADE_IN);  // Profil oder Einstellungen zeigen sonst noch alte Werte
  server.send(200, "text/plain", "Alles zurückgesetzt");
}

void handleSettings() {
  store::Settings& cfg = store::settings();
  long start = argNum("start", cfg.startBalance), taps = argNum("taps", cfg.refillTaps),
       reward = argNum("reward", cfg.refillReward);
  if (start < 0 || start > 100000000L || taps < 1 || taps > 10000 || reward < 0 || reward > 100000000L) {
    server.send(400, "text/plain", "Werte außerhalb des Bereichs");
    return;
  }
  cfg.startBalance = start;
  cfg.refillTaps = taps;
  cfg.refillReward = reward;
  store::saveSettings();
  store::touch();
  server.send(200, "text/plain", "Einstellungen gespeichert");
}

void handlePage() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html; charset=utf-8", WEB_PAGE);
}

// Handys fragen beim Verbinden eine Testseite ab; die Umleitung oeffnet die Admin-Seite von selbst
void handleOther() {
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/");
  server.send(302, "text/plain", "");
}

void start() {
  loadCredentials();
  WiFi.mode(funk::active() ? WIFI_AP_STA : WIFI_AP);  // mit Funk-Kartenleser bleibt dessen Empfang an
  WiFi.softAP(ssidBuf, passBuf, 6, 0, 4);
  funk::wifiChanged();
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());
  server.on("/", HTTP_GET, handlePage);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/account", HTTP_POST, handleAccount);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.on("/api/reset", HTTP_POST, handleReset);
  server.onNotFound(handleOther);
  server.begin();
  running = true;
  Serial.printf("Web-Admin: WLAN %s, http://%s\n", ssidBuf, WiFi.softAPIP().toString().c_str());
}

void stop() {
  server.stop();
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(funk::active() ? WIFI_STA : WIFI_OFF);  // der Kartenleser funkt weiter
  funk::wifiChanged();
  running = false;
  Serial.println("Web-Admin aus");
}
}  // namespace

namespace web {

void begin() {
  if (store::settings().web) start();
}

void loop() {
  if (!running) return;
  dns.processNextRequest();
  server.handleClient();
}

bool on() { return running; }

void setOn(bool want) {
  if (want == running) return;
  if (want) start();
  else stop();
  store::settings().web = want;
  store::saveSettings();
}

const char* ssid() {
  loadCredentials();
  return ssidBuf;
}

const char* password() {
  loadCredentials();
  return passBuf;
}

const char* url() { return "http://192.168.4.1"; }

int clients() { return running ? WiFi.softAPgetStationNum() : 0; }

}  // namespace web
