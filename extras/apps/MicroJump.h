// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Jump: платформер для MicroOF. Подключать из скетча после PiMicroOS_RP2040.h, один раз.
// Управление одним пальцем (тач у вас одноточечный):
//   палец левее/правее героя: бег в ту сторону
//   палец выше головы героя: прыжок (держите: выше, отпустите раньше: ниже)
//   выше и сбоку: бег и прыжок вместе
#pragma once
#include <stdio.h>
#include <string.h>
#if __has_include(<PiMicroOS.h>)
#include <PiMicroOS.h>
#elif __has_include(<MicroOF.h>)
#include <MicroOF.h>
#endif
#include "jump_sprites.h"

namespace jump {

enum { COLS = 20, ROWS = 12, LW = 320, LH = 208 };  // логическое поле 320x208, строка HUD сверху
enum State { TITLE, PLAY, DEAD, CLEAR, OVER, WON };

// . пусто  # земля  B кирпич  ? блок с монетой  o монета  c облако
// S старт героя  e враг  F/p флаг. Земля: ряды 10 и 11, герой стоит в ряду 9.
static const int LEVEL_COUNT = 3;
static const char* const LEVELS[LEVEL_COUNT][ROWS] = {
    {".c..........c.......", "....................", "..................F.", "..................p.",
     "..................p.", "...?B?B.....BBB...p.", "....oo.......oo...p.", "..................p.",
     "..................p.", "S......e......e.e.p.", "####..#####..#######", "####..#####..#######"},
    {"..c........c......c.", "....................", "..................F.", "..................p.",
     "..................p.", "....?B?.....BBB...p.", ".....ooo..o.......p.", "..................p.",
     "..................p.", "S.....e.....e...e.p.", "###..###..####..####", "###..###..####..####"},
    {".c.......c.....c....", "....................", "..................F.", "..................p.",
     "..................p.", "........?.........p.", "...ooo.....ooo....p.", "..................p.",
     "..................p.", "S...e...e.........p.", "##..##..###..##..###", "##..##..###..##..###"}};

static const int GRAV = 9, JUMP = 128, MAXFALL = 150, MAXRUN = 40, ACC = 5;  // 1/16 пикселя на кадр
static const uint16_t SKY = 0x65BF, HUDC = 0x2104;

struct Enemy { int x, y, dir, state, timer; };  // x, y в 1/16 пикселя; state 0 идёт, 1 раздавлен, 2 нет

class Game : public mof::App {
 public:
  const char* id() const override { return "jump"; }
  const char* name() const override { return "Jump"; }
  uint16_t color() const override { return mof::rgb(30, 190, 190); }
  const uint8_t* icon() const override {
    static const uint8_t i[8] = {0x3C, 0x7E, 0x5A, 0x7E, 0x24, 0x7E, 0x42, 0x66};
    return i;
  }
  int ram() const override { return 24; }
  bool fullscreen() const override { return true; }

  void draw(mof::System& os, mof::Rect a) override {
    area = a;
    layout();
    drawn = true;
    redrawAll(os);
  }
  void tap(mof::System& os, mof::Rect, int x, int y) override {
    if (st == TITLE || st == OVER || st == WON) {
      newGame();
      st = PLAY;
      last = os.hal.millis();
    }
    touch(os, x, y);
  }
  bool drag(mof::System& os, mof::Rect, int x, int y) override {
    touch(os, x, y);
    return true;
  }

  // Вызывать из loop() после os.poll()
  void frame(mof::System& os) {
    bool active = os.active() >= 0 && &os.app(os.active()) == this && os.screen == mof::System::DESKTOP && !os.typing();
    if (!active) { drawn = false; return; }
    if (!drawn || st == TITLE || st == OVER || st == WON || small) return;
    uint32_t now = os.hal.millis();
    if (now - last < 33) return;
    last = now - last > 100 ? now : last + 33;
    int before = st;
    step(os);
    if (full || before != st) redrawAll(os);
    else flush(os);
  }

  bool playing(mof::System& os) const { return os.active() >= 0 && &os.app(os.active()) == this; }  // не спать в loop()

  // Для проверки на компьютере
  int state() const { return st; }
  int coinsNow() const { return coins; }
  int livesNow() const { return lives; }
  int levelNow() const { return level; }
  void cheat(int x, int y) { hx = x << 4; hy = y << 4; }
  int heroX() const { return hx >> 4; }
  int heroY() const { return hy >> 4; }

 private:
  mof::Rect area = {0, 0, 320, 208};
  int s = 0, ox = 0, oy = 0;  // сдвиг масштаба (0: 16 px плитка, 1: 8 px), начало поля на экране
  bool small = false, drawn = false, full = true;
  int st = TITLE, level = 0, coins = 0, lives = 3, timer = 0, fr = 0;
  uint32_t last = 0, touchAt = 0;
  int tx = 0, ty = 0, jumpY = 0, cause = 0;
  char map[ROWS][COLS + 1] = {};
  Enemy en[8] = {};
  int ne = 0;
  int hx = 0, hy = 0, hvx = 0, hvy = 0, sx0 = 0, sy0 = 0;
  bool ground = false, left = false;
  struct R { int x0, y0, x1, y1; } dirty[24] = {};
  int nd = 0;
  bool hudDirty = true;
  uint16_t buf[48 * 48];

  // ---------- поле ----------
  void layout() {
    small = !(area.w >= 160 && area.h >= 104);
    s = (area.w >= LW && area.h >= LH) ? 0 : 1;
    ox = area.x + (area.w - (LW >> s)) / 2;
    oy = area.y + (area.h - (LH >> s)) / 2;
  }
  char at(int c, int r) const {  // r: ряд экрана, ряд 0 занят HUD
    if (c < 0 || c >= COLS || r < 1 || r > ROWS) return ' ';
    return map[r - 1][c];
  }
  bool solid(int c, int r) const {
    if (c < 0 || c >= COLS) return true;
    char k = at(c, r);
    return k == '#' || k == 'B' || k == '?' || k == 'U';
  }
  void loadLevel() {
    ne = 0;
    nd = 0;
    for (int r = 0; r < ROWS; r++) {
      for (int c = 0; c < COLS; c++) {
        char k = LEVELS[level][r][c];
        if (k == 'S') { hx = c * 16 * 16; hy = (r + 1) * 16 * 16; k = '.'; }
        if (k == 'e' && ne < 8) en[ne++] = {c * 16 * 16, (r + 1) * 16 * 16, -1, 0, 0};
        if (k == 'e') k = '.';
        map[r][c] = k;
      }
      map[r][COLS] = 0;
    }
    hvx = hvy = 0;
    ground = false;
    left = false;
    full = true;
    hudDirty = true;
  }
  void newGame() {
    level = 0; coins = 0; lives = 3;
    loadLevel();
  }

  // ---------- рисование ----------
  int spriteAt(int c, int r) const {  // -1: нет картинки
    switch (at(c, r)) {
      case '#': return solid(c, r - 1) ? jump::SP_DIRT : jump::SP_GRASS;
      case 'B': return jump::SP_BRICK;
      case '?': return jump::SP_QBLOCK;
      case 'U': return jump::SP_USED;
      case 'o': return jump::SP_COIN;
      case 'F': return jump::SP_FLAG;
      case 'p': return jump::SP_POLE;
      case 'c': return jump::SP_CLOUD;
    }
    return -1;
  }
  uint16_t samp(int sp, int x, int y, bool flip) const {
    if (!s) {
      if (x < 0 || y < 0 || x > 15 || y > 15) return jump::TR;
      return jump::ART[sp][y * 16 + (flip ? 15 - x : x)];
    }
    for (int j = 0; j < 2; j++)
      for (int i = 0; i < 2; i++) {
        int xx = x + i, yy = y + j;
        if (xx < 0 || yy < 0 || xx > 15 || yy > 15) continue;
        uint16_t c = jump::ART[sp][yy * 16 + (flip ? 15 - xx : xx)];
        if (c != jump::TR) return c;
      }
    return jump::TR;
  }
  void put(int x0, int y0, int pw, int ph, int sp, int ex, int ey, bool flip) {
    for (int py = 0; py < ph; py++) {
      int ly = y0 + (py << s) - ey;
      if (ly < 0 || ly > 15) continue;
      for (int px = 0; px < pw; px++) {
        int lx = x0 + (px << s) - ex;
        if (lx < 0 || lx > 15) continue;
        uint16_t c = samp(sp, lx, ly, flip);
        if (c != jump::TR) buf[py * pw + px] = c;
      }
    }
  }
  void chunk(mof::System& os, int x0, int y0, int x1, int y1) {
    int pw = (x1 - x0) >> s, ph = (y1 - y0) >> s;
    for (int py = 0; py < ph; py++) {
      int ly = y0 + (py << s);
      for (int px = 0; px < pw; px++) {
        int lx = x0 + (px << s);
        uint16_t c = HUDC;
        if (ly >= 16) {
          c = SKY;
          int sp = spriteAt(lx >> 4, ly >> 4);
          if (sp >= 0) {
            uint16_t t = samp(sp, lx & 15, ly & 15, false);
            if (t != jump::TR) c = t;
          }
        }
        buf[py * pw + px] = c;
      }
    }
    for (int i = 0; i < ne; i++)
      if (en[i].state < 2) put(x0, y0, pw, ph, en[i].state ? (int)jump::SP_FLAT : ((fr >> 3) & 1 ? (int)jump::SP_WALK1 : (int)jump::SP_WALK0), en[i].x >> 4, en[i].y >> 4, false);
    put(x0, y0, pw, ph, heroSprite(), hx >> 4, hy >> 4, left);
    os.hal.blit(ox + (x0 >> s), oy + (y0 >> s), pw, ph, buf);
  }
  int heroSprite() const {
    if (st == DEAD || !ground) return jump::SP_HERO3;
    if (hvx > -8 && hvx < 8) return jump::SP_HERO0;
    return (fr >> 2) & 1 ? jump::SP_HERO1 : jump::SP_HERO2;
  }
  void render(mof::System& os, int x0, int y0, int x1, int y1) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > LW) x1 = LW;
    if (y1 > LH) y1 = LH;
    x0 &= ~1; y0 &= ~1; x1 = (x1 + 1) & ~1; y1 = (y1 + 1) & ~1;
    for (int cy = y0; cy < y1; cy += 48)
      for (int cx = x0; cx < x1; cx += 48) chunk(os, cx, cy, cx + 48 < x1 ? cx + 48 : x1, cy + 48 < y1 ? cy + 48 : y1);
  }
  void mark(int x0, int y0, int x1, int y1) {
    if (nd < 24) dirty[nd++] = {x0 - 2, y0 - 2, x1 + 2, y1 + 2};
    else full = true;
  }
  void flush(mof::System& os) {
    for (int i = 0; i < nd; i++) render(os, dirty[i].x0, dirty[i].y0, dirty[i].x1, dirty[i].y1);
    nd = 0;
    if (hudDirty) hud(os);
  }
  void hud(mof::System& os) {
    char t[40];
    snprintf(t, sizeof t, "COINS %02d  LIFE %d  LEVEL %d", coins, lives, level + 1);
    os.hal.fill({ox, oy, LW >> s, 16 >> s}, HUDC, 0);
    os.hal.text(ox + 4, oy + ((16 >> s) - 8) / 2, t, 0xFFFF);
    hudDirty = false;
  }
  void banner(mof::System& os, const char* a, const char* b, const char* c) {
    int n = (int)strlen(a), m = (int)strlen(b), k = (int)strlen(c);
    int w = 6 * (n > m ? (n > k ? n : k) : (m > k ? m : k)) + 16, h = 3 * 12 + 8;
    int x = ox + ((LW >> s) - w) / 2, y = oy + ((LH >> s) - h) / 2;
    os.hal.fill({x, y, w, h}, 0x2104, 6);
    os.hal.text(x + (w - 6 * n) / 2, y + 6, a, 0xFFE0);
    os.hal.text(x + (w - 6 * m) / 2, y + 20, b, 0xFFFF);
    os.hal.text(x + (w - 6 * k) / 2, y + 32, c, 0xFFFF);
  }
  void redrawAll(mof::System& os) {
    if (small) {
      os.hal.fill(area, 0, 0);
      os.hal.text(area.x + 4, area.y + 4, "Screen too small", 0xFFFF);
      return;
    }
    if (ox > area.x) { os.hal.fill({area.x, area.y, ox - area.x, area.h}, 0, 0); }
    if (ox + (LW >> s) < area.x + area.w) os.hal.fill({ox + (LW >> s), area.y, area.x + area.w - ox - (LW >> s), area.h}, 0, 0);
    if (oy > area.y) os.hal.fill({area.x, area.y, area.w, oy - area.y}, 0, 0);
    if (oy + (LH >> s) < area.y + area.h) os.hal.fill({area.x, oy + (LH >> s), area.w, area.y + area.h - oy - (LH >> s)}, 0, 0);
    render(os, 0, 0, LW, LH);
    nd = 0;
    full = false;
    hud(os);
    char t[24];
    switch (st) {
      case TITLE: banner(os, "JUMP", "Finger beside: run", "Finger above: jump"); break;
      case CLEAR: banner(os, "LEVEL CLEAR", "", ""); break;
      case OVER: snprintf(t, sizeof t, "Coins: %d", coins); banner(os, "GAME OVER", t, "Tap to retry"); break;
      case WON: snprintf(t, sizeof t, "Coins: %d", coins); banner(os, "YOU WIN!", t, "Tap to play again"); break;
    }
  }

  // ---------- игра ----------
  void touch(mof::System& os, int x, int y) {
    touchAt = os.hal.millis();
    tx = (x - ox) << s;
    ty = (y - oy) << s;
  }
  void beep(mof::System& os, int hz, int ms) {
    if (os.audio()) os.audio()->beep(hz, ms);
  }
  bool overlap(int ax0, int ay0, int ax1, int ay1, int bx0, int by0, int bx1, int by1) const {
    return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
  }
  void die(mof::System& os, int why = 0) {
    cause = why;
    st = DEAD;
    timer = 50;
    hvy = -90;
    hvx = 0;
    beep(os, 220, 80);
  }
  void step(mof::System& os) {
    fr++;
    sx0 = hx >> 4;
    sy0 = hy >> 4;
    int oldE[8][2];
    for (int i = 0; i < ne; i++) { oldE[i][0] = en[i].x >> 4; oldE[i][1] = en[i].y >> 4; }
    if (st == PLAY) play(os);
    else if (st == DEAD) {
      hvy += GRAV;
      hy += hvy;
      if (--timer <= 0) {
        if (--lives <= 0) st = OVER;
        else { loadLevel(); st = PLAY; }
        hudDirty = true;
        full = true;
      }
    } else if (st == CLEAR) {
      if (--timer <= 0) {
        if (++level >= LEVEL_COUNT) st = WON;
        else { loadLevel(); st = PLAY; }
        full = true;
      }
    }
    int a = hx >> 4, b = hy >> 4;
    if (a != sx0 || b != sy0) mark(a < sx0 ? a : sx0, b < sy0 ? b : sy0, (a > sx0 ? a : sx0) + 16, (b > sy0 ? b : sy0) + 16);
    for (int i = 0; i < ne; i++) {
      int ex = en[i].x >> 4, ey = en[i].y >> 4;
      if (ex != oldE[i][0] || ey != oldE[i][1] || en[i].state || (fr & 7) == 0)
        mark(ex < oldE[i][0] ? ex : oldE[i][0], ey, (ex > oldE[i][0] ? ex : oldE[i][0]) + 16, ey + 16);
    }
    if ((fr & 3) == 0 && st == PLAY) mark(a, b, a + 16, b + 16);  // кадры бега
  }
  void play(mof::System& os) {
    // Управление: палец относительно героя
    int dirIn = 0;
    bool jumpIn = false;
    if (os.hal.millis() - touchAt < 120) {
      int cx = (hx >> 4) + 8, cy = (hy >> 4) + 8;
      if (tx > cx + 10) dirIn = 1;
      else if (tx < cx - 10) dirIn = -1;
      jumpIn = ty < (ground ? cy - 22 : jumpY - 10);  // в воздухе: палец выше точки отрыва
    }
    int tgt = dirIn * MAXRUN;
    if (hvx < tgt) { hvx += ACC; if (hvx > tgt) hvx = tgt; }
    else if (hvx > tgt) { hvx -= ACC; if (hvx < tgt) hvx = tgt; }
    if (dirIn) left = dirIn < 0;
    if (jumpIn && ground) { jumpY = (hy >> 4) + 8; hvy = -JUMP; ground = false; beep(os, 700, 12); }
    if (!jumpIn && hvy < -64) hvy = -64;

    // по X
    hx += hvx;
    int l = (hx >> 4) + 3, r = (hx >> 4) + 12, t = (hy >> 4) + 2, b = (hy >> 4) + 15;
    if (hvx > 0 && (solid(r >> 4, t >> 4) || solid(r >> 4, b >> 4))) { hx = ((r >> 4) * 16 - 13) << 4; hvx = 0; }
    else if (hvx < 0 && (solid(l >> 4, t >> 4) || solid(l >> 4, b >> 4))) { hx = (((l >> 4) + 1) * 16 - 3) << 4; hvx = 0; }

    // по Y
    hvy += GRAV;
    if (hvy > MAXFALL) hvy = MAXFALL;
    hy += hvy;
    ground = false;
    l = (hx >> 4) + 3; r = (hx >> 4) + 12; t = (hy >> 4) + 2; b = (hy >> 4) + 15;
    if (hvy > 0) {
      if (solid(l >> 4, b >> 4) || solid(r >> 4, b >> 4)) { hy = ((b >> 4) * 16 - 16) << 4; hvy = 0; ground = true; }
    } else if (hvy < 0 && (solid(l >> 4, t >> 4) || solid(r >> 4, t >> 4))) {
      int c = (l + r) >> 5;
      if (!solid(c, t >> 4)) c = solid(l >> 4, t >> 4) ? l >> 4 : r >> 4;
      int row = t >> 4;
      if (at(c, row) == '?') {
        map[row - 1][c] = 'U';
        coins++;
        hudDirty = true;
        mark(c * 16, row * 16, c * 16 + 16, row * 16 + 16);
        beep(os, 1700, 15);
      }
      hy = ((row + 1) * 16 - 2) << 4;
      hvy = 0;
    }
    if ((hy >> 4) > LH) { die(os); return; }

    // монеты и флаг
    l = (hx >> 4) + 3; r = (hx >> 4) + 12; t = (hy >> 4) + 2; b = (hy >> 4) + 15;
    for (int row = t >> 4; row <= b >> 4; row++)
      for (int c = l >> 4; c <= r >> 4; c++) {
        char k = at(c, row);
        if (k == 'o') {
          map[row - 1][c] = '.';
          coins++;
          hudDirty = true;
          mark(c * 16, row * 16, c * 16 + 16, row * 16 + 16);
          beep(os, 1900, 12);
        } else if (k == 'F' || k == 'p') {
          st = CLEAR;
          timer = 45;
          beep(os, 1200, 60);
          return;
        }
      }

    // враги
    for (int i = 0; i < ne; i++) {
      Enemy& e = en[i];
      if (e.state == 1) { if (--e.timer <= 0) e.state = 2; continue; }
      if (e.state) continue;
      e.x += e.dir * 8;
      int ex = e.x >> 4, ey = e.y >> 4;
      int front = e.dir > 0 ? ex + 15 : ex, row = ey >> 4;
      if (solid(front >> 4, row) || !solid(front >> 4, row + 1)) { e.dir = -e.dir; e.x += e.dir * 8; }
      ex = e.x >> 4;
      if (overlap(l, t, r + 1, b + 1, ex + 2, ey + 4, ex + 14, ey + 16)) {
        if (hvy > 0 && sy0 + 15 <= ey + 8) {  // раньше был выше врага: наступил
          e.state = 1;
          e.timer = 25;
          hvy = -80;
          ground = false;
          beep(os, 500, 20);
        } else {
          die(os, 1);
          return;
        }
      }
    }
  }
};

}  // namespace jump
