// Kartenleser: ein zweiter ESP32-S3 (z. B. aus dem Freenove-Kit) mit dem PN532 an I2C.
// Liest Karten und schickt sie per ESP-NOW ans Casino. Kein Display, kein Router noetig.
//
//   pio run -e leser -t upload
//
// Verkabelung: PN532 VCC -> 3V3, GND -> GND, SDA -> GPIO 4, SCL -> GPIO 5. DIP am PN532: 1 an, 2 aus (I2C).
// LED an GPIO 2: blinkt kurz bei jeder Karte, leuchtet 1 s, wenn das Casino sie bestaetigt hat.
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <string.h>

#include "../app/funk_proto.h"
#include "../app/nfc.h"

namespace {
constexpr int SDA_PIN = 4, SCL_PIN = 5, LED_PIN = 2;
constexpr uint32_t HELLO_MS = 2000;
const uint8_t BROADCAST[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

volatile bool acked = false;
volatile uint32_t ackedSeq = 0;  // jede Karte kommt dreimal an, also auch drei Quittungen: nur die erste zaehlt
uint32_t seq = 0, lastHello = 0, ledOff = 0, lastStatus = 0;

void onRecv(const esp_now_recv_info_t*, const uint8_t* data, int n) {
  if (n != (int)sizeof(funk::Packet)) return;
  funk::Packet p;
  memcpy(&p, data, sizeof p);
  if (p.magic == funk::MAGIC && p.kind == funk::KIND_ACK && p.seq == seq && ackedSeq != seq) {
    ackedSeq = seq;
    acked = true;
  }
}

void send(uint8_t kind, const uint8_t* uid, uint8_t len) {
  funk::Packet p = {funk::MAGIC, kind, len, {}, seq};
  if (uid) memcpy(p.uid, uid, len);
  esp_now_send(BROADCAST, (const uint8_t*)&p, sizeof p);
}

void led(bool on, uint32_t ms) {
  digitalWrite(LED_PIN, on ? HIGH : LOW);
  ledOff = on ? millis() + ms : 0;
}
}  // namespace

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  Wire.begin(SDA_PIN, SCL_PIN, 400000);
  nfc::begin();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  esp_wifi_set_channel(funk::CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) Serial.println("Leser: ESP-NOW startet nicht");
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, BROADCAST, 6);
  peer.channel = funk::CHANNEL;
  peer.ifidx = WIFI_IF_STA;
  esp_now_add_peer(&peer);
  esp_now_register_recv_cb(onRecv);
  Serial.printf("Leser bereit, Funk auf Kanal %u, PN532 %s\n", funk::CHANNEL, nfc::ready() ? "gefunden" : "fehlt");
  seq = esp_random();  // nach einem Neustart nicht mit alten Nummern verwechseln
  led(true, 300);
}

void loop() {
  uint32_t now = millis();
  uint8_t uid[funk::UID_MAX], len = 0;
  if (nfc::poll(uid, len)) {
    seq++;
    acked = false;
    // Dreimal senden: Rundfunk hat keine Quittung, das Casino zaehlt die Karte nur einmal
    for (int i = 0; i < 3; i++) {
      send(funk::KIND_CARD, uid, len);
      delay(15);
    }
    led(true, 120);
    Serial.print("Karte ");
    for (uint8_t k = 0; k < len; k++) Serial.printf(k ? ":%02X" : "%02X", uid[k]);
    Serial.println();
  }
  if (acked) {
    acked = false;
    led(true, 1000);  // das Casino hat die Karte bekommen
    Serial.println("vom Casino bestaetigt");
  }
  if (now - lastHello > HELLO_MS) {
    lastHello = now;
    send(funk::KIND_HELLO, nullptr, 0);  // "ich bin da", fuer die Anzeige im Casino
  }
  if (!nfc::ready() && now - lastStatus > 5000) {
    lastStatus = now;
    Serial.println("PN532 nicht gefunden: Kabel und DIP-Schalter pruefen (1 an, 2 aus)");
    led(true, 60);  // kurzes Blinken alle 5 s heisst: Leser fehlt
  }
  if (ledOff && now > ledOff) led(false, 0);
  delay(2);
}
