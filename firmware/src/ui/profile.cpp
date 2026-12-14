// Profil: wer spielt, Statistik seit Anfang, Rekorde, je Spiel und die Bestenliste aller Karten.
#include <stdio.h>
#include <string.h>

#include "../app/funk.h"
#include "../app/sound.h"
#include "../app/store.h"
#include "../games/common.h"
#include "glow.h"
#include "theme.h"
#include "ui.h"

using namespace theme;

namespace ui {
namespace {

enum Tab : uint8_t { TOTAL, RECORDS, PER_GAME, BOARD, TAB_COUNT };
const char* const TAB_NAMES[TAB_COUNT] = {"Gesamt", "Rekorde", "Spiele", "Bestenliste"};

constexpr int TAB_Y = 84, TAB_H = 26, BODY_Y = 116, BODY_H = 226 - BODY_Y;

struct {
  uint8_t tab = TOTAL;
  lv_obj_t* tabs[TAB_COUNT] = {};
  lv_obj_t* body = nullptr;
} ps;

// 12.345.678, auch ueber 4 Milliarden
void big(char* out, size_t n, uint64_t v) {
  char digits[24];
  snprintf(digits, sizeof digits, "%llu", (unsigned long long)v);
  size_t len = strlen(digits), o = 0;
  for (size_t i = 0; i < len && o + 1 < n; i++) {
    if (i && (len - i) % 3 == 0 && o + 2 < n) out[o++] = '.';
    out[o++] = digits[i];
  }
  out[o] = 0;
}

void factor(char* out, size_t n, uint32_t f100) {
  snprintf(out, n, "×%lu,%02lu", (unsigned long)(f100 / 100), (unsigned long)(f100 % 100));
}

const char* gameName(uint8_t g) { return g < GAME_COUNT ? GAMES[g].name : "–"; }

// Kachel mit kleiner Ueberschrift und grossem Wert
void tile(int i, const char* title, const char* value, uint32_t color, const char* note = nullptr) {
  constexpr int W = 146, H = 34, GAP = 4;
  int x = SAFE + (i % 2) * (W + GAP), y = (i / 2) * (H + GAP);
  lv_obj_t* t = lv_obj_create(ps.body);
  lv_obj_remove_style_all(t);
  lv_obj_set_pos(t, x - SAFE, y);
  lv_obj_set_size(t, W, H);
  lv_obj_set_style_radius(t, 9, 0);
  lv_obj_set_style_bg_color(t, col(TILE), 0);
  lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_remove_flag(t, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_t* l = label(t, title, &font_text10, MUTED);
  lv_obj_set_pos(l, 9, 3);
  lv_obj_t* v = label(t, value, &font_bold16, color);
  lv_obj_set_pos(v, 9, 15);
  if (note) {
    lv_obj_t* nl = label(t, note, &font_text10, MUTED);
    lv_obj_align(nl, LV_ALIGN_BOTTOM_RIGHT, -8, -4);
  }
}

void showTotal() {
  const store::Stats& s = store::stats();
  char a[32], b[32];
  big(a, sizeof a, s.rounds);
  tile(0, "Runden gespielt", a, TEXT);
  big(a, sizeof a, s.wins);
  snprintf(b, sizeof b, "%lu %%", (unsigned long)(s.rounds ? (uint64_t)s.wins * 100 / s.rounds : 0));
  tile(1, "Gewonnen", a, GREEN, b);
  big(a, sizeof a, s.wagered);
  tile(2, "Eingesetzt", a, TEXT);
  int64_t net = (int64_t)s.paidOut - (int64_t)s.wagered;
  big(b, sizeof b, net < 0 ? -net : net);
  snprintf(a, sizeof a, "%s%s", net < 0 ? "–" : net > 0 ? "+" : "", b);
  tile(3, "Bilanz", a, net < 0 ? RED : net > 0 ? GREEN : TEXT);
  snprintf(a, sizeof a, "%u-mal", s.bankrupt);
  tile(4, "Pleite gegangen", a, s.bankrupt ? PINK : TEXT);
  snprintf(a, sizeof a, "%u-mal", s.refills);
  big(b, sizeof b, s.taps);
  char note[32];
  snprintf(note, sizeof note, "%s Tipper", b);
  tile(5, "Nachschub geholt", a, TEXT, s.taps ? note : nullptr);
}

void showRecords() {
  const store::Stats& s = store::stats();
  char a[32], b[32];
  if (s.biggestWin) {
    big(b, sizeof b, s.biggestWin);
    snprintf(a, sizeof a, "+%s", b);
    tile(0, "Größter Gewinn", a, GREEN, gameName(s.biggestWinGame));
  } else {
    tile(0, "Größter Gewinn", "–", MUTED);
  }
  big(a, sizeof a, s.peakBalance);
  tile(1, "Höchster Kontostand", a, GOLD);
  big(a, sizeof a, s.biggestBet);
  tile(2, "Höchster Einsatz", s.biggestBet ? a : "–", TEXT);
  snprintf(a, sizeof a, "%u Siege", s.bestStreak);
  tile(3, "Längste Siegesserie", s.bestStreak ? a : "–", CYAN);
  uint32_t bestF = 0;
  uint8_t bestFG = 0, fav = 0;
  for (uint8_t g = 0; g < store::GAMES; g++) {
    if (s.game[g].bestFactor > bestF) bestF = s.game[g].bestFactor, bestFG = g;
    if (s.game[g].rounds > s.game[fav].rounds) fav = g;
  }
  factor(a, sizeof a, bestF);
  tile(4, "Bester Faktor", bestF ? a : "–", VIOLET, bestF ? gameName(bestFG) : nullptr);
  snprintf(b, sizeof b, "%lu Runden", (unsigned long)s.game[fav].rounds);
  tile(5, "Lieblingsspiel", s.game[fav].rounds ? gameName(fav) : "–", PINK, s.game[fav].rounds ? b : nullptr);
}

void cell(int row, int x, const char* text, uint32_t color, bool right, int w) {
  lv_obj_t* l = label(ps.body, text, row ? &font_text12 : &font_text10, color);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, right ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT, 0);
  lv_obj_set_pos(l, x, row ? 13 + (row - 1) * 15 : 0);
}

void showPerGame() {
  const store::Stats& s = store::stats();
  cell(0, 0, "Spiel", MUTED, false, 90);
  cell(0, 90, "Runden", MUTED, true, 60);
  cell(0, 150, "Siege", MUTED, true, 50);
  cell(0, 200, "Bester Gewinn", MUTED, true, 90);
  for (int g = 0; g < GAME_COUNT && g < store::GAMES; g++) {
    const store::GameStats& gs = s.game[g];
    char a[24], b[24];
    cell(g + 1, 0, GAMES[g].name, gs.rounds ? TEXT : MUTED, false, 90);
    big(a, sizeof a, gs.rounds);
    cell(g + 1, 90, a, gs.rounds ? TEXT : MUTED, true, 60);
    snprintf(a, sizeof a, "%lu %%", (unsigned long)(gs.rounds ? (uint64_t)gs.wins * 100 / gs.rounds : 0));
    cell(g + 1, 150, gs.rounds ? a : "–", MUTED, true, 50);
    big(b, sizeof b, gs.bestWin);
    snprintf(a, sizeof a, "+%s", b);
    cell(g + 1, 200, gs.bestWin ? a : "–", gs.bestWin ? GREEN : MUTED, true, 90);
  }
}

void showBoard() {
  int order[store::MAX_ACCOUNTS], n = 0;
  for (int i = 1; i < store::MAX_ACCOUNTS; i++)  // 0 ist "niemand angemeldet"
    if (store::exists(i)) order[n++] = i;
  if (n < 2) {
    lv_obj_t* l = label(ps.body,
                        funk::cardReader() ? "Noch niemand mit Karte dabei. Karte auflegen, dann gibt es eine Bestenliste."
                                     : "Mit NFC-Karten bekommt jeder sein eigenes Konto. Dann gibt es hier eine Bestenliste.",
                        &font_text12, MUTED);
    lv_obj_set_width(l, 296);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
    return;
  }
  // nach Kontostand sortieren (wenige Eintraege, einfaches Einfuegen reicht)
  for (int i = 1; i < n; i++)
    for (int k = i; k > 0 && store::account(order[k]).balance > store::account(order[k - 1]).balance; k--) {
      int t = order[k];
      order[k] = order[k - 1];
      order[k - 1] = t;
    }
  int rows = n < 5 ? n : 5;
  for (int r = 0; r < rows; r++) {
    const store::Account& a = store::account(order[r]);
    bool me = order[r] == store::current();
    char rank[4], num[20];
    snprintf(rank, sizeof rank, "%d.", r + 1);
    lv_obj_t* rl = label(ps.body, rank, &font_bold16, r == 0 ? GOLD : MUTED);
    lv_obj_set_pos(rl, 2, r * 18);
    lv_obj_t* nl = label(ps.body, a.name, &font_text14, me ? CYAN : TEXT);
    lv_obj_set_pos(nl, 28, r * 18 + 1);
    big(num, sizeof num, a.balance);
    lv_obj_t* bl = label(ps.body, num, &font_bold16, r == 0 ? GOLD : TEXT);
    lv_obj_set_width(bl, 110);
    lv_obj_set_style_text_align(bl, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(bl, 186, r * 18);
  }
  // Rekordhalter unten drunter
  int bestWin = -1, broke = -1;
  for (int i = 0; i < n; i++) {
    const store::Stats& s = store::account(order[i]).stats;
    if (s.biggestWin && (bestWin < 0 || s.biggestWin > store::account(bestWin).stats.biggestWin)) bestWin = order[i];
    if (s.bankrupt && (broke < 0 || s.bankrupt > store::account(broke).stats.bankrupt)) broke = order[i];
  }
  char line[64], num[20];
  int y = rows * 18 + 4;
  if (bestWin >= 0) {
    big(num, sizeof num, store::account(bestWin).stats.biggestWin);
    snprintf(line, sizeof line, "Größter Gewinn: %s, +%s", store::account(bestWin).name, num);
    lv_obj_set_pos(label(ps.body, line, &font_text10, GREEN), 2, y);
    y += 13;
  }
  if (broke >= 0) {
    snprintf(line, sizeof line, "Am öftesten pleite: %s, %u-mal", store::account(broke).name,
             store::account(broke).stats.bankrupt);
    lv_obj_set_pos(label(ps.body, line, &font_text10, PINK), 2, y);
  }
}

void showTab(uint8_t t) {
  ps.tab = t;
  for (uint8_t i = 0; i < TAB_COUNT; i++) {
    bool on = i == t;
    lv_obj_set_style_bg_color(ps.tabs[i], col(on ? 0x2A2260 : TILE), 0);
    lv_obj_set_style_border_color(ps.tabs[i], col(on ? CYAN : LINE), 0);
    lv_obj_set_style_text_color(lv_obj_get_child(ps.tabs[i], 0), col(on ? TEXT : MUTED), 0);
  }
  lv_obj_clean(ps.body);
  lv_obj_scroll_to_y(ps.body, 0, LV_ANIM_OFF);
  // nur die Spiele-Liste ist laenger als der Platz
  if (t == PER_GAME) lv_obj_add_flag(ps.body, LV_OBJ_FLAG_SCROLLABLE);
  else lv_obj_remove_flag(ps.body, LV_OBJ_FLAG_SCROLLABLE);
  switch (t) {
    case TOTAL: showTotal(); break;
    case RECORDS: showRecords(); break;
    case PER_GAME: showPerGame(); break;
    default: showBoard(); break;
  }
}

void onTab(lv_event_t* e) {
  sound::play(sound::Click);
  showTab((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

void onBack(lv_event_t*) {
  sound::play(sound::Click);
  showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

void onLogout(lv_event_t*) {
  sound::play(sound::Whoosh);
  char buf[48];
  snprintf(buf, sizeof buf, "Tschüss, %s!", store::playerName());
  store::select(0);
  toast(buf, CYAN);
  showHome(LV_SCR_LOAD_ANIM_MOVE_RIGHT);
}

}  // namespace

void showProfile() {
  setWhere(Where::Other);
  lv_obj_t* scr = newScreen();
  header(scr, "Profil", onBack);
  const store::Account& me = store::account(store::current());

  lv_obj_t* avatar = lv_obj_create(scr);
  lv_obj_remove_style_all(avatar);
  lv_obj_set_size(avatar, 32, 32);
  lv_obj_set_pos(avatar, SAFE + 2, 44);
  glow::attach(avatar, 32, 32, 16, PINK, true);
  char initial[3] = {me.name[0], 0, 0};
  if ((uint8_t)initial[0] >= 0xC2) initial[1] = me.name[1];
  lv_obj_center(label(avatar, initial, &font_bold20, 0x2A0716));
  lv_obj_t* name = label(scr, me.name, &font_bold20, TEXT);
  lv_obj_set_width(name, 170);
  lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_set_pos(name, 56, 42);
  char info[48], uid[32];
  if (me.uidLen) {
    store::uidText(me, uid, sizeof uid);
    snprintf(info, sizeof info, "Karte %s", uid);
  } else {
    snprintf(info, sizeof info, funk::cardReader() ? "Gast. Karte auflegen zum Anmelden" : "Gast, ohne Karte");
  }
  lv_obj_set_pos(label(scr, info, &font_text10, MUTED), 56, 66);

  if (store::current() != 0) {
    lv_obj_t* out = games::textButton(scr, VIOLET, 84, 30, "Abmelden", &font_text12, onLogout);
    lv_obj_set_pos(out, 320 - SAFE - 84, 46);
  }

  constexpr int TW = (320 - 2 * SAFE - 3 * 4) / TAB_COUNT;
  for (uint8_t i = 0; i < TAB_COUNT; i++) {
    lv_obj_t* b = lv_button_create(scr);
    lv_obj_remove_style_all(b);
    lv_obj_set_pos(b, SAFE + i * (TW + 4), TAB_Y);
    lv_obj_set_size(b, TW, TAB_H);
    lv_obj_set_style_radius(b, 13, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_center(label(b, TAB_NAMES[i], &font_text12, MUTED));
    lv_obj_add_event_cb(b, onTab, LV_EVENT_CLICKED, (void*)(uintptr_t)i);
    ps.tabs[i] = b;
  }
  ps.body = lv_obj_create(scr);
  lv_obj_remove_style_all(ps.body);
  lv_obj_set_pos(ps.body, SAFE, BODY_Y);
  lv_obj_set_size(ps.body, 320 - 2 * SAFE, BODY_H);
  lv_obj_remove_flag(ps.body, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_scroll_dir(ps.body, LV_DIR_VER);
  lv_obj_set_style_width(ps.body, 3, LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_color(ps.body, col(CYAN), LV_PART_SCROLLBAR);
  lv_obj_set_style_bg_opa(ps.body, LV_OPA_60, LV_PART_SCROLLBAR);
  showTab(ps.tab);
  lv_screen_load_anim(scr, LV_SCR_LOAD_ANIM_MOVE_LEFT, 240, 0, true);
}

}  // namespace ui
