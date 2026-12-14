// Konten, Statistik und Einstellungen im Flash (NVS).
// Konto 0 ist der Gast (ohne Karte). Mit NFC-Leser bekommt jede Karte beim ersten Auflegen ein eigenes Konto.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace store {
constexpr uint32_t START_BALANCE = 1000;
constexpr uint32_t MIN_STAKE = 10;  // kleinster Einsatz; wer weniger hat, ist pleite
constexpr int MAX_ACCOUNTS = 24;    // Gast + 23 Karten
constexpr int GAMES = 24;           // so viele Spiele zaehlt die Statistik (ui::GAME_COUNT)
constexpr int NAME_LEN = 16;        // mit Nullbyte
constexpr int UID_MAX = 10;

struct GameStats {
  uint32_t rounds = 0, wins = 0;
  uint32_t bestWin = 0;     // groesster Reingewinn einer Runde
  uint32_t bestFactor = 0;  // beste Auszahlung im Verhaeltnis zum Einsatz, mal 100
};

struct Stats {
  uint32_t rounds = 0, wins = 0, losses = 0;
  uint64_t wagered = 0, paidOut = 0;  // Summe aller Einsaetze und Auszahlungen
  uint32_t biggestWin = 0;            // Reingewinn
  uint8_t biggestWinGame = 0;
  uint32_t biggestBet = 0;
  uint32_t peakBalance = 0;
  uint16_t bankrupt = 0;  // wie oft pleite gegangen
  uint16_t refills = 0;   // wie oft Nachschub erspielt
  uint16_t streak = 0, bestStreak = 0;
  uint32_t taps = 0;  // Tipper beim Nachschub, alle zusammen
  GameStats game[GAMES];
};

struct Account {
  uint8_t uid[UID_MAX] = {};
  uint8_t uidLen = 0;  // 0 = Gast
  char name[NAME_LEN] = {};
  uint32_t balance = 0;
  Stats stats;
};

struct Settings {
  bool music = true;      // Hintergrundmusik in Dauerschleife
  uint8_t musicVol = 55;  // 0..100
  uint8_t fxVol = 80;     // 0..100
  bool web = false;       // Web-Admin (eigenes WLAN) an
  uint16_t refillTaps = 250;
  uint32_t refillReward = 1000;
  uint32_t startBalance = START_BALANCE;  // fuer neue Karten
};

void begin();

// ---------- aktuelles Konto ----------
int current();
const char* playerName();
uint32_t balance();
void setBalance(uint32_t value);
const Stats& stats();
// Eine Runde ist vorbei: stake = alle Einsaetze der Runde, payout = alles, was zurueckkam (0 bei Verlust).
void roundDone(uint8_t game, uint32_t stake, uint32_t payout);
// Nachschub erspielt: Gutschrift aufs Konto und in die Statistik
void refilled(uint32_t reward, uint32_t taps);

// ---------- alle Konten ----------
bool exists(int i);
const Account& account(int i);
int accountCount();
int findCard(const uint8_t* uid, uint8_t len);  // -1, wenn unbekannt
int addCard(const uint8_t* uid, uint8_t len);   // neues Konto, -1 wenn alles voll
void select(int i);                             // anmelden (0 = Gast)
bool rename(int i, const char* name);
void setBalanceOf(int i, uint32_t value);
void resetStats(int i);
bool remove(int i);  // den Gast gibt es immer
// Alles auf Anfang: alle Kartenkonten weg, Gast mit Startguthaben und leerer Statistik, Einstellungen
// auf Standard. Nur ob das WLAN des Web-Admins an ist, bleibt, damit man nicht ausgesperrt wird.
void factoryReset();
void uidText(const Account& a, char* out, size_t n);  // "04:A2:..." oder "–"

// zaehlt bei jeder Aenderung von aussen (Web-Admin, Karte) hoch, damit die Oberflaeche nachziehen kann
uint32_t revision();
void touch();

Settings& settings();
void saveSettings();
}  // namespace store
