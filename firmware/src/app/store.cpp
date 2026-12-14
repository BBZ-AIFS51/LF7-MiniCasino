#include "store.h"

#include <Arduino.h>
#include <Preferences.h>
#include <nvs_flash.h>
#include <stdio.h>
#include <string.h>

namespace {
// Im Flash, eigener NVS-Bereich "konten" (partitions.csv): m<i> Karte und Name, b<i> Kontostand, s<i> Statistik,
// dazu die Einstellungen. Beim ersten Start wird alles aus dem kleinen Standard-NVS uebernommen.
constexpr uint8_t STATS_VERSION = 1;

struct Meta {
  uint8_t uidLen;
  uint8_t uid[store::UID_MAX];
  char name[store::NAME_LEN];
};

Preferences prefs;
store::Account accounts[store::MAX_ACCOUNTS];
bool used[store::MAX_ACCOUNTS];
int cur = 0;
uint32_t rev = 0;
store::Settings cfg;

void key(char* out, char kind, int i) { snprintf(out, 6, "%c%d", kind, i); }

void saveMeta(int i) {
  Meta m{};
  m.uidLen = accounts[i].uidLen;
  memcpy(m.uid, accounts[i].uid, sizeof m.uid);
  memcpy(m.name, accounts[i].name, sizeof m.name);
  char k[6];
  key(k, 'm', i);
  prefs.putBytes(k, &m, sizeof m);
}

void saveBalance(int i) {
  char k[6];
  key(k, 'b', i);
  prefs.putULong(k, accounts[i].balance);
}

void saveStats(int i) {
  static uint8_t buf[1 + sizeof(store::Stats)];
  buf[0] = STATS_VERSION;
  memcpy(buf + 1, &accounts[i].stats, sizeof(store::Stats));
  char k[6];
  key(k, 's', i);
  prefs.putBytes(k, buf, sizeof buf);
}

void load(int i) {
  char k[6];
  store::Account& a = accounts[i];
  a = store::Account{};
  key(k, 'm', i);
  Meta m{};
  if (prefs.getBytes(k, &m, sizeof m) == sizeof m) {
    a.uidLen = m.uidLen <= store::UID_MAX ? m.uidLen : 0;
    memcpy(a.uid, m.uid, sizeof a.uid);
    memcpy(a.name, m.name, sizeof a.name);
    a.name[store::NAME_LEN - 1] = 0;
  }
  key(k, 'b', i);
  if (prefs.isKey(k)) a.balance = prefs.getULong(k, store::START_BALANCE);
  else a.balance = i == 0 ? prefs.getULong("bal", store::START_BALANCE) : cfg.startBalance;
  key(k, 's', i);
  // Neue Spiele kommen hinten an GameStats dran: ein kuerzerer Block von frueher passt also vorne hinein
  static uint8_t buf[1 + sizeof(store::Stats)];
  size_t got = prefs.getBytesLength(k);
  if (got > 1 && got <= sizeof buf && prefs.getBytes(k, buf, got) == got && buf[0] == STATS_VERSION)
    memcpy(&a.stats, buf + 1, got - 1);
  if (a.stats.peakBalance < a.balance) a.stats.peakBalance = a.balance;
}

// Eigenen Bereich einrichten; war dort vorher etwas anderes (SPIFFS), wird er einmal geleert
bool openPartition() {
  esp_err_t e = nvs_flash_init_partition("konten");
  if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase_partition("konten");
    e = nvs_flash_init_partition("konten");
  }
  return e == ESP_OK;
}

// Alles aus dem alten Ort (Standard-NVS, Namensraum "casino") in den neuen Bereich kopieren
void migrate() {
  Preferences old;
  if (!old.begin("casino", true)) return;
  for (const char* k : {"bal", "rbonus", "start"})
    if (old.isKey(k)) prefs.putULong(k, old.getULong(k, 0));
  for (const char* k : {"music", "web"})
    if (old.isKey(k)) prefs.putBool(k, old.getBool(k, false));
  for (const char* k : {"mvol", "fxvol"})
    if (old.isKey(k)) prefs.putUChar(k, old.getUChar(k, 0));
  if (old.isKey("rtaps")) prefs.putUShort("rtaps", old.getUShort("rtaps", 250));
  static uint8_t buf[1 + sizeof(store::Stats)];
  for (int i = 0; i < store::MAX_ACCOUNTS; i++) {
    char k[6];
    key(k, 'b', i);
    if (old.isKey(k)) prefs.putULong(k, old.getULong(k, 0));
    for (char kind : {'m', 's'}) {
      key(k, kind, i);
      size_t n = old.getBytesLength(k);
      if (n && n <= sizeof buf && old.getBytes(k, buf, n) == n) prefs.putBytes(k, buf, n);
    }
  }
  old.end();
  Serial.println("Konten in den eigenen Speicherbereich uebernommen");
}

void erase(int i) {
  char k[6];
  for (char kind : {'m', 'b', 's'}) {
    key(k, kind, i);
    if (prefs.isKey(k)) prefs.remove(k);
  }
}
}  // namespace

namespace store {

void begin() {
  if (openPartition() && prefs.begin("casino", false, "konten")) {
    if (!prefs.isKey("init")) {
      migrate();
      prefs.putBool("init", true);
    }
  } else {
    prefs.begin("casino", false);  // ohne eigenen Bereich (alte Partitionstabelle): wie bisher
  }
  cfg.music = prefs.getBool("music", cfg.music);
  cfg.musicVol = prefs.getUChar("mvol", cfg.musicVol);
  cfg.fxVol = prefs.getUChar("fxvol", cfg.fxVol);
  cfg.web = prefs.getBool("web", cfg.web);
  cfg.refillTaps = prefs.getUShort("rtaps", cfg.refillTaps);
  cfg.refillReward = prefs.getULong("rbonus", cfg.refillReward);
  cfg.startBalance = prefs.getULong("start", cfg.startBalance);

  for (int i = 0; i < MAX_ACCOUNTS; i++) {
    char k[6];
    key(k, 'm', i);
    used[i] = i == 0 || prefs.isKey(k);
    if (used[i]) load(i);
  }
  if (!accounts[0].name[0]) strcpy(accounts[0].name, "Gast");
  accounts[0].uidLen = 0;
  cur = 0;  // nach dem Start spielt der Gast, bis jemand seine Karte auflegt
}

int current() { return cur; }
const char* playerName() { return accounts[cur].name; }
uint32_t balance() { return accounts[cur].balance; }
const Stats& stats() { return accounts[cur].stats; }

void setBalance(uint32_t value) {
  Account& a = accounts[cur];
  a.balance = value;
  if (value > a.stats.peakBalance) a.stats.peakBalance = value;
  saveBalance(cur);
}

void roundDone(uint8_t game, uint32_t stake, uint32_t payout) {
  Stats& s = accounts[cur].stats;
  s.rounds++;
  s.wagered += stake;
  s.paidOut += payout;
  if (stake > s.biggestBet) s.biggestBet = stake;
  GameStats* g = game < GAMES ? &s.game[game] : nullptr;
  if (g) {
    g->rounds++;
    uint32_t factor = stake ? (uint32_t)((uint64_t)payout * 100 / stake) : 0;
    if (factor > g->bestFactor) g->bestFactor = factor;
  }
  if (payout > stake) {
    uint32_t net = payout - stake;
    s.wins++;
    s.streak++;
    if (s.streak > s.bestStreak) s.bestStreak = s.streak;
    if (net > s.biggestWin) {
      s.biggestWin = net;
      s.biggestWinGame = game;
    }
    if (g) {
      g->wins++;
      if (net > g->bestWin) g->bestWin = net;
    }
  } else if (payout < stake) {
    s.losses++;
    s.streak = 0;
  }
  if (accounts[cur].balance < MIN_STAKE) s.bankrupt++;  // Runde vorbei und nichts mehr zum Setzen: pleite
  if (accounts[cur].balance > s.peakBalance) s.peakBalance = accounts[cur].balance;
  saveStats(cur);
}

void refilled(uint32_t reward, uint32_t taps) {
  Stats& s = accounts[cur].stats;
  s.refills++;
  s.taps += taps;
  setBalance(accounts[cur].balance + reward);
  saveStats(cur);
}

bool exists(int i) { return i >= 0 && i < MAX_ACCOUNTS && used[i]; }
const Account& account(int i) { return accounts[exists(i) ? i : 0]; }

int accountCount() {
  int n = 0;
  for (bool u : used) n += u;
  return n;
}

int findCard(const uint8_t* uid, uint8_t len) {
  for (int i = 1; i < MAX_ACCOUNTS; i++)
    if (used[i] && accounts[i].uidLen == len && !memcmp(accounts[i].uid, uid, len)) return i;
  return -1;
}

int addCard(const uint8_t* uid, uint8_t len) {
  if (len == 0 || len > UID_MAX) return -1;
  for (int i = 1; i < MAX_ACCOUNTS; i++) {
    if (used[i]) continue;
    used[i] = true;
    Account& a = accounts[i];
    a = Account{};
    a.uidLen = len;
    memcpy(a.uid, uid, len);
    snprintf(a.name, NAME_LEN, "Spieler %d", i);
    a.balance = cfg.startBalance;
    a.stats.peakBalance = a.balance;
    saveMeta(i);
    saveBalance(i);
    saveStats(i);
    rev++;
    return i;
  }
  return -1;
}

void select(int i) {
  cur = exists(i) ? i : 0;
  rev++;
}

bool rename(int i, const char* name) {
  if (!exists(i) || !name || !name[0]) return false;
  // Nur, was die Schrift auf dem Display kann: ASCII und Latin-1 (Umlaute, ß), sonst nichts
  char out[NAME_LEN] = {};
  size_t o = 0;
  for (const uint8_t* p = (const uint8_t*)name; *p && o < NAME_LEN - 1;) {
    if (*p >= 0x20 && *p < 0x7F) {
      out[o++] = (char)*p++;
    } else if ((*p == 0xC2 || *p == 0xC3) && (p[1] & 0xC0) == 0x80) {
      if (o + 2 > NAME_LEN - 1) break;
      out[o++] = (char)p[0];
      out[o++] = (char)p[1];
      p += 2;
    } else {
      p++;  // Emoji und Co. fallen weg
    }
  }
  while (o && out[o - 1] == ' ') out[--o] = 0;
  if (!o) return false;
  memcpy(accounts[i].name, out, NAME_LEN);
  saveMeta(i);
  rev++;
  return true;
}

void setBalanceOf(int i, uint32_t value) {
  if (!exists(i)) return;
  accounts[i].balance = value;
  if (value > accounts[i].stats.peakBalance) accounts[i].stats.peakBalance = value;
  saveBalance(i);
  saveStats(i);
  rev++;
}

void resetStats(int i) {
  if (!exists(i)) return;
  accounts[i].stats = Stats{};
  accounts[i].stats.peakBalance = accounts[i].balance;
  saveStats(i);
  rev++;
}

bool remove(int i) {
  if (i <= 0 || !exists(i)) return false;
  erase(i);
  used[i] = false;
  accounts[i] = Account{};
  if (cur == i) cur = 0;
  rev++;
  return true;
}

void uidText(const Account& a, char* out, size_t n) {
  if (!a.uidLen) {
    snprintf(out, n, "–");
    return;
  }
  size_t o = 0;
  for (uint8_t k = 0; k < a.uidLen && o + 3 < n; k++) o += snprintf(out + o, n - o, k ? ":%02X" : "%02X", a.uid[k]);
}

void factoryReset() {
  bool web = cfg.web;
  prefs.clear();
  prefs.putBool("init", true);  // sonst holt der naechste Start die alten Daten aus dem Standard-NVS zurueck
  Preferences old;
  if (old.begin("casino", false)) {  // und dort auch aufraeumen
    old.clear();
    old.end();
  }
  for (int i = 0; i < MAX_ACCOUNTS; i++) {
    accounts[i] = Account{};
    used[i] = i == 0;
  }
  cfg = Settings{};
  cfg.web = web;
  strcpy(accounts[0].name, "Gast");
  accounts[0].balance = cfg.startBalance;
  accounts[0].stats.peakBalance = accounts[0].balance;
  saveMeta(0);
  saveBalance(0);
  saveStats(0);
  saveSettings();
  cur = 0;
  rev++;
  Serial.println("Alles zurueckgesetzt");
}

uint32_t revision() { return rev; }
void touch() { rev++; }

Settings& settings() { return cfg; }

void saveSettings() {
  prefs.putBool("music", cfg.music);
  prefs.putUChar("mvol", cfg.musicVol);
  prefs.putUChar("fxvol", cfg.fxVol);
  prefs.putBool("web", cfg.web);
  prefs.putUShort("rtaps", cfg.refillTaps);
  prefs.putULong("rbonus", cfg.refillReward);
  prefs.putULong("start", cfg.startBalance);
}

}  // namespace store
