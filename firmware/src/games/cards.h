// Spielkarten fuer Blackjack und Hi-Lo: Datentyp, Schuh mit mehreren Decks und das Aussehen.
#pragma once
#include <lvgl.h>
#include <stdint.h>

namespace cards {

enum Suit : uint8_t { SPADE, HEART, DIAMOND, CLUB };
struct Card {
  uint8_t rank;  // 2..10, 11 Bube, 12 Dame, 13 Koenig, 14 Ass
  uint8_t suit;
};

constexpr bool isRedSuit(uint8_t s) { return s == HEART || s == DIAMOND; }
const char* rankText(uint8_t rank);  // "2".."10", "B", "D", "K", "A"

// Mehrere gemischte Decks; mischt neu, wenn weniger als ein Deck uebrig ist
class Shoe {
 public:
  explicit Shoe(uint8_t decks) : decks_(decks) {}
  void shuffle();
  Card draw();
  uint16_t left() const { return size_ - pos_; }

 private:
  uint8_t decks_;
  uint8_t cards_[8 * 52] = {};
  uint16_t size_ = 0, pos_ = 0;
};

// Eine Karte aus einem unendlichen Deck (jede Karte gleich wahrscheinlich)
Card randomCard();

constexpr int SMALL_W = 44, SMALL_H = 62, LARGE_W = 62, LARGE_H = 86;

// Karte als Objekt. Verdeckt zeigt sie die Rueckseite.
lv_obj_t* create(lv_obj_t* parent, Card c, bool faceUp, bool large = false);
// Umdrehen mit kurzer Animation
void reveal(lv_obj_t* card, Card c);
// Von (fromX, fromY) nach (x, y) gleiten
void slideIn(lv_obj_t* card, int x, int y, int fromX, int fromY, uint32_t delay = 0);

}  // namespace cards
