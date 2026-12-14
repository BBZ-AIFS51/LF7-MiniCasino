// Empfang der Karten vom externen Leser. Der Empfang laeuft im WLAN-Task: dort nur in einen kleinen
// Ringpuffer schreiben, ausgewertet wird in loop() (wegen LVGL und dem Speicher).
#include "funk.h"

#include <Arduino.h>
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <string.h>

#include "funk_proto.h"
#include "nfc.h"
#include "web.h"

namespace {
constexpr uint32_t ALIVE_MS = 8000;  // der Leser meldet sich alle 2 s

struct Item {
  uint8_t uid[funk::UID_MAX];
  uint8_t len;
  uint32_t seq;
  uint8_t mac[6];
};
Item ring[4];
volatile uint8_t head = 0, tail = 0;
volatile uint32_t lastHeard = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
bool on = false;
uint32_t lastSeq = 0;
uint8_t lastMac[6] = {};

void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int n) {
  if (n != (int)sizeof(funk::Packet)) return;
  funk::Packet p;
  memcpy(&p, data, sizeof p);
  if (p.magic != funk::MAGIC) return;
  lastHeard = millis();
  if (p.kind != funk::KIND_CARD || p.len == 0 || p.len > funk::UID_MAX) return;
  portENTER_CRITICAL(&mux);
  uint8_t next = (head + 1) % 4;
  if (next != tail) {
    Item& it = ring[head];
    memcpy(it.uid, p.uid, p.len);
    it.len = p.len;
    it.seq = p.seq;
    memcpy(it.mac, info->src_addr, 6);
    head = next;
  }
  portEXIT_CRITICAL(&mux);
}

// Quittung an den Leser, damit er gruen blinken kann
void ack(const uint8_t* mac, uint32_t seq) {
  if (!esp_now_is_peer_exist(mac)) {
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = 0;  // aktueller Kanal
    peer.ifidx = WIFI_IF_STA;
    esp_now_add_peer(&peer);
  }
  funk::Packet p = {funk::MAGIC, funk::KIND_ACK, 0, {}, seq};
  esp_now_send(mac, (const uint8_t*)&p, sizeof p);
}

void setChannel() {
  WiFi.setSleep(false);  // sonst verschlaeft der Funk einzelne Karten
  esp_wifi_set_channel(funk::CHANNEL, WIFI_SECOND_CHAN_NONE);
}
}  // namespace

namespace funk {

void begin() {
  if (nfc::ready()) return;  // Leser steckt am Board: kein Funk noetig
  WiFi.mode(web::on() ? WIFI_AP_STA : WIFI_STA);  // laeuft der Web-Admin schon, bleibt sein WLAN an
  setChannel();
  if (esp_now_init() != ESP_OK) {
    Serial.println("Funk: ESP-NOW startet nicht");
    return;
  }
  esp_now_register_recv_cb(onRecv);
  nfc::stopSearching();  // sonst fragt es alle 5 s ins Leere und schreibt Fehler ins Protokoll
  on = true;
  Serial.printf("Funk: warte auf Kartenleser (ESP-NOW, Kanal %u)\n", CHANNEL);
}

bool active() { return on; }
bool connected() { return on && lastHeard && millis() - lastHeard < ALIVE_MS; }
bool cardReader() { return nfc::ready() || connected(); }

bool poll(uint8_t* uid, uint8_t& len) {
  if (!on || head == tail) return false;
  Item it;
  portENTER_CRITICAL(&mux);
  it = ring[tail];
  tail = (tail + 1) % 4;
  portEXIT_CRITICAL(&mux);
  ack(it.mac, it.seq);
  // Jede Karte kommt dreimal (Funk ohne Quittung kann verloren gehen): nur das erste Mal zaehlt
  if (it.seq == lastSeq && !memcmp(it.mac, lastMac, 6)) return false;
  lastSeq = it.seq;
  memcpy(lastMac, it.mac, 6);
  memcpy(uid, it.uid, it.len);
  len = it.len;
  return true;
}

void wifiChanged() {
  if (on) setChannel();
}

}  // namespace funk
