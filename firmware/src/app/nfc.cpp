// PN532 ueber I2C, ohne Bibliothek und ohne Warten: poll() schaut nur kurz nach und kommt sofort zurueck.
// Ablauf je Durchgang: Befehl "InListPassiveTarget" schicken, auf ACK warten, auf Antwort warten, auswerten.
// Der Leser sucht nur kurz (MaxRetries), meldet also auch "keine Karte"; so merken wir das Abnehmen.
#include "nfc.h"

#include <Arduino.h>
#include <Wire.h>
#include <string.h>

#include "board.h"

namespace {
constexpr uint8_t ADDR = i2c_addr::NFC;
constexpr uint8_t CMD_FIRMWARE = 0x02, CMD_SAM = 0x14, CMD_RFCONFIG = 0x32, CMD_LIST = 0x4A;
constexpr uint32_t POLL_MS = 180;      // so oft wird nach einer Karte gesucht
constexpr uint32_t ACK_TIMEOUT = 60, RESP_TIMEOUT = 400;
constexpr uint8_t MISSES_GONE = 5;     // so oft (etwa 1 s) keine Karte, dann gilt sie als abgenommen
constexpr uint32_t RETRY_FIND_MS = 5000;

enum State : uint8_t { OFF, IDLE, WAIT_ACK, WAIT_RESP };
State state = OFF;
bool found = false;
uint32_t since = 0, lastCheck = 0, lastFind = 0;
uint8_t lastUid[nfc::UID_MAX];
uint8_t lastLen = 0, misses = MISSES_GONE;
bool present = false;
bool sawCurrentLast = false;  // die letzte Abfrage hat die zuletzt gemeldete Karte gesehen
bool searching = true;  // ohne Leser alle 5 s nachsehen, ob doch einer angesteckt wurde

// Rahmen: 00 00 FF LEN LCS D4 CMD DATA.. DCS 00
bool send(uint8_t cmd, const uint8_t* data, uint8_t n) {
  uint8_t len = n + 2;
  uint8_t sum = 0xD4 + cmd;
  Wire.beginTransmission(ADDR);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0xFF);
  Wire.write(len);
  Wire.write((uint8_t)(~len + 1));
  Wire.write((uint8_t)0xD4);
  Wire.write(cmd);
  for (uint8_t i = 0; i < n; i++) {
    Wire.write(data[i]);
    sum += data[i];
  }
  Wire.write((uint8_t)(~sum + 1));
  Wire.write((uint8_t)0x00);
  return Wire.endTransmission() == 0;
}

// Jedes Lesen beginnt mit einem Statusbyte: 0x01 = Antwort liegt bereit
bool readyByte() {
  if (Wire.requestFrom((int)ADDR, 1) != 1) return false;
  return Wire.read() == 0x01;
}

int readRaw(uint8_t* buf, uint8_t n) {
  int got = Wire.requestFrom((int)ADDR, (int)n + 1);
  if (got <= 0) return 0;
  uint8_t status = Wire.read();
  int k = 0;
  while (Wire.available() && k < n) buf[k++] = Wire.read();
  return status == 0x01 ? k : 0;
}

bool readAck() {
  static const uint8_t ACK[6] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};
  uint8_t buf[6];
  return readRaw(buf, 6) == 6 && !memcmp(buf, ACK, 6);
}

// Antwortrahmen lesen; data zeigt danach auf die Bytes hinter D5 CMD+1, liefert deren Anzahl oder -1
int readResponse(uint8_t cmd, uint8_t* frame, uint8_t cap, const uint8_t*& data) {
  int got = readRaw(frame, cap);
  // Vorspann ueberspringen (00 00 FF)
  int i = 0;
  while (i + 2 < got && !(frame[i] == 0x00 && frame[i + 1] == 0xFF)) i++;
  if (i + 5 >= got) return -1;
  uint8_t len = frame[i + 2], lcs = frame[i + 3];
  if ((uint8_t)(len + lcs) != 0 || len < 2 || i + 4 + len >= got) return -1;
  const uint8_t* body = frame + i + 4;
  if (body[0] != 0xD5 || body[1] != (uint8_t)(cmd + 1)) return -1;
  uint8_t sum = 0;
  for (uint8_t k = 0; k < len; k++) sum += body[k];
  if ((uint8_t)(sum + body[len]) != 0) return -1;
  data = body + 2;
  return len - 2;
}

// Nur beim Start: Befehl schicken und kurz blockierend auf die Antwort warten
int command(uint8_t cmd, const uint8_t* in, uint8_t n, uint8_t* frame, uint8_t cap, const uint8_t*& data) {
  if (!send(cmd, in, n)) return -1;
  uint32_t t0 = millis();
  while (!readyByte())
    if (millis() - t0 > 30) return -1;
    else delay(2);
  if (!readAck()) return -1;
  t0 = millis();
  while (!readyByte())
    if (millis() - t0 > 100) return -1;
    else delay(2);
  return readResponse(cmd, frame, cap, data);
}

bool configure() {
  uint8_t frame[24];
  const uint8_t* data;
  int n = -1;
  // Der PN532 wacht am I2C erst beim ersten Ansprechen auf: ein paar Versuche
  for (int tries = 0; tries < 3 && n < 4; tries++) {
    n = command(CMD_FIRMWARE, nullptr, 0, frame, sizeof frame, data);
    if (n < 4) delay(20);
  }
  if (n < 4) return false;
  Serial.printf("NFC: PN5%02X Firmware %u.%u\n", data[0], data[1], data[2]);
  const uint8_t sam[] = {0x01, 0x14, 0x01};  // normaler Modus, ohne IRQ-Leitung
  if (command(CMD_SAM, sam, sizeof sam, frame, sizeof frame, data) < 0) return false;
  const uint8_t retries[] = {0x05, 0xFF, 0x01, 0x02};  // nur kurz suchen, dann "keine Karte" melden
  if (command(CMD_RFCONFIG, retries, sizeof retries, frame, sizeof frame, data) < 0) return false;
  return true;
}

void lost() {
  state = IDLE;
  since = millis();
}
}  // namespace

namespace nfc {

void begin() {
  found = configure();
  state = found ? IDLE : OFF;
  lastFind = millis();
  if (!found) Serial.println("NFC: kein Leser an 0x24, es spielt der Gast");
}

bool ready() { return found; }

void stopSearching() { searching = false; }

bool poll(uint8_t* uid, uint8_t& len) {
  uint32_t now = millis();
  switch (state) {
    case OFF:
      // Leser spaeter eingesteckt? Ab und zu nachsehen.
      if (searching && now - lastFind > RETRY_FIND_MS) {
        lastFind = now;
        found = configure();
        if (found) state = IDLE;
      }
      return false;
    case IDLE:
      if (now - since < POLL_MS) return false;
      {
        const uint8_t args[] = {0x01, 0x00};  // eine Karte, ISO 14443 A (106 kbit/s)
        if (!send(CMD_LIST, args, sizeof args)) {
          lost();
          return false;
        }
      }
      state = WAIT_ACK;
      since = lastCheck = now;
      return false;
    case WAIT_ACK:
      if (now - lastCheck < 3) return false;
      lastCheck = now;
      if (readyByte()) {
        if (readAck()) {
          state = WAIT_RESP;
          since = now;
        } else {
          lost();
        }
      } else if (now - since > ACK_TIMEOUT) {
        lost();
      }
      return false;
    case WAIT_RESP: {
      if (now - lastCheck < 8) return false;
      lastCheck = now;
      if (!readyByte()) {
        if (now - since > RESP_TIMEOUT) lost();
        return false;
      }
      uint8_t frame[64];  // Handys und Bankkarten schicken noch ATS mit
      const uint8_t* d;
      int n = readResponse(CMD_LIST, frame, sizeof frame, d);
      lost();
      // d: NbTg, Tg, SENS_RES(2), SEL_RES, NFCIDLength, NFCID...
      if (n >= 6 && d[0] >= 1 && d[5] > 0 && d[5] <= UID_MAX && n >= 6 + d[5]) {
        uint8_t l = d[5];
        misses = 0;
        bool current = present && l == lastLen && !memcmp(lastUid, d + 6, l);
        if (current) {  // liegt noch: zaehlt erst wieder, wenn sie etwa 1 s weg war
          sawCurrentLast = true;
          return false;
        }
        // Eine andere Karte zaehlt sofort, nur nicht direkt im Wechsel mit der alten: liegen zwei Karten
        // zugleich im Feld, meldet der Leser sie abwechselnd, und das Konto wuerde hin und her springen.
        if (present && sawCurrentLast) {
          sawCurrentLast = false;
          return false;
        }
        sawCurrentLast = true;
        present = true;
        memcpy(lastUid, d + 6, l);
        lastLen = l;
        memcpy(uid, d + 6, l);
        len = l;
        return true;
      }
      if (n >= 1) sawCurrentLast = false;
      if (n >= 1 && misses < MISSES_GONE && ++misses >= MISSES_GONE) present = false;
      return false;
    }
  }
  return false;
}

}  // namespace nfc
