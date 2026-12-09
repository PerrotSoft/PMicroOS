// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Собственный драйвер экрана (ILI9341 / ST7735) и тача XPT2046 на общем SPI0.
// Никаких сторонних библиотек и User_Setup.h: все настройки в MicroOF.ino.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "font_aa.h"

// Запись готовых байт в SPI: платформа может заменить на более быструю (DMA, writeBytes)
#ifndef MOF_SPI_WRITE
#define MOF_SPI_WRITE(buf, n) SPI.transfer((buf), nullptr, (n))
#endif

class Display {
  int w = 0, h = 0;
  uint8_t line[2 * 480];
  void begin(int cs, uint32_t hz) {
    SPI.beginTransaction(SPISettings(hz, MSBFIRST, SPI_MODE0));
    digitalWrite(cs, LOW);
  }
  void end(int cs) {
    digitalWrite(cs, HIGH);
    SPI.endTransaction();
  }
  void cmd(uint8_t c) {
    digitalWrite(MOF_TFT_DC, LOW);
    SPI.transfer(c);
    digitalWrite(MOF_TFT_DC, HIGH);
  }
  void command(uint8_t c, int value = -1) {
    begin(MOF_TFT_CS, MOF_TFT_HZ);
    cmd(c);
    if (value >= 0) SPI.transfer((uint8_t)value);
    end(MOF_TFT_CS);
  }
  void window(int x, int y, int ww, int hh) {  // вызывать внутри транзакции
    int x1 = x + ww - 1, y1 = y + hh - 1;
    cmd(0x2A);
    SPI.transfer16(x); SPI.transfer16(x1);
    cmd(0x2B);
    SPI.transfer16(y); SPI.transfer16(y1);
    cmd(0x2C);
  }
  uint16_t raw(uint8_t c) {  // 12 бит от XPT2046
    SPI.transfer(c);
    return SPI.transfer16(0) >> 3;
  }

 public:
  int width() const { return w; }
  int height() const { return h; }

  void init() {
    const int pins[4] = {MOF_TFT_CS, MOF_TOUCH_CS, MOF_TFT_DC, MOF_TFT_RST};
    for (int p : pins) {
      pinMode(p, OUTPUT);
      digitalWrite(p, HIGH);
    }
    delay(10);
    digitalWrite(MOF_TFT_RST, LOW);
    delay(20);
    digitalWrite(MOF_TFT_RST, HIGH);
    delay(150);
    command(0x01);  // программный сброс
    delay(150);
    command(0x11);  // выход из сна
    delay(150);
    command(0x3A, MOF_ST7735 ? 0x05 : 0x55);  // 16 бит на пиксель
    command(0x29);  // экран включён
    delay(20);
    rotate(false);
  }

  void rotate(bool portrait) {
#if MOF_ST7735
    command(0x36, portrait ? 0xC0 : 0xA0);
    w = portrait ? 128 : 160;
    h = portrait ? 160 : 128;
#else
    command(0x36, portrait ? 0x48 : 0x28);
    w = portrait ? 240 : 320;
    h = portrait ? 320 : 240;
#endif
  }

  int cx0 = 0, cy0 = 0, cx1 = 9999, cy1 = 9999;  // область отсечения
  void clip(int x, int y, int ww, int hh) { cx0 = x; cy0 = y; cx1 = x + ww; cy1 = y + hh; }
  void rect(int x, int y, int ww, int hh, uint16_t color) {
    if (x < cx0) { ww -= cx0 - x; x = cx0; }
    if (y < cy0) { hh -= cy0 - y; y = cy0; }
    if (x + ww > cx1) ww = cx1 - x;
    if (y + hh > cy1) hh = cy1 - y;
    if (x < 0) { ww += x; x = 0; }
    if (y < 0) { hh += y; y = 0; }
    if (x + ww > w) ww = w - x;
    if (y + hh > h) hh = h - y;
    if (ww <= 0 || hh <= 0) return;
    for (int i = 0; i < ww; i++) {
      line[2 * i] = color >> 8;
      line[2 * i + 1] = color & 255;
    }
    begin(MOF_TFT_CS, MOF_TFT_HZ);
    window(x, y, ww, hh);
    for (int r = 0; r < hh; r++) MOF_SPI_WRITE(line, 2 * ww);
    end(MOF_TFT_CS);
  }

  // Для сглаживания нужен цвет под фигурой: помним последние заливки вместо буфера кадра (150 КБ)
  struct Area { int16_t x, y, w, h; uint16_t c; };
  static const int HISTORY = 160;
  Area seen[HISTORY] = {};
  int next = 0;
  uint16_t under(int x, int y) const {
    for (int i = 1; i <= HISTORY; i++) {
      const Area& a = seen[(next - i + HISTORY) % HISTORY];
      if (x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h) return a.c;
    }
    return 0;
  }
  void remember(int x, int y, int ww, int hh, uint16_t c) {
    if (ww < 4 || hh < 4) return;
    seen[next] = {(int16_t)x, (int16_t)y, (int16_t)ww, (int16_t)hh, c};
    next = (next + 1) % HISTORY;
  }
  static uint16_t mix(uint16_t top, uint16_t bottom, int a) {  // a: 0..16
    int r = ((top >> 11) * a + (bottom >> 11) * (16 - a)) / 16;
    int g = (((top >> 5) & 63) * a + ((bottom >> 5) & 63) * (16 - a)) / 16;
    int b = ((top & 31) * a + (bottom & 31) * (16 - a)) / 16;
    return uint16_t(r << 11 | g << 5 | b);
  }
  void dot(int x, int y, uint16_t c) { rect(x, y, 1, 1, c); }

  void roundRect(int x, int y, int ww, int hh, int r, uint16_t color) {
    if (r > ww / 2) r = ww / 2;
    if (r > hh / 2) r = hh / 2;
    if (r <= 0) { rect(x, y, ww, hh, color); remember(x, y, ww, hh, color); return; }
    rect(x, y + r, ww, hh - 2 * r, color);
    for (int i = 0; i < r; i++) {
      rect(x + r, y + i, ww - 2 * r, 1, color);
      rect(x + r, y + hh - 1 - i, ww - 2 * r, 1, color);
      for (int k = 0; k < r; k++) {
        int cover = 0;  // 16 проб внутри точки; координаты в 1/8 пикселя
        for (int sy = 1; sy < 8; sy += 2)
          for (int sx = 1; sx < 8; sx += 2) {
            int dx = 8 * r - (8 * k + sx), dy = 8 * r - (8 * i + sy);
            cover += dx * dx + dy * dy <= 64 * r * r;
          }
        if (!cover) continue;
        const int px[2] = {x + k, x + ww - 1 - k}, py[2] = {y + i, y + hh - 1 - i};
        for (int a = 0; a < 2; a++)
          for (int b = 0; b < 2; b++)
            dot(px[a], py[b], cover == 16 ? color : mix(color, under(px[a], py[b]), cover));
      }
    }
    remember(x, y, ww, hh, color);
  }

  // Готовые пиксели одним куском (спрайты, плитки). Отсечение то же, что у rect
  void blit(int x, int y, int ww, int hh, const uint16_t* px) {
    int sx = 0, sy = 0, stride = ww;
    if (x < cx0) { sx = cx0 - x; x = cx0; }
    if (y < cy0) { sy = cy0 - y; y = cy0; }
    if (x < 0) { sx -= x; x = 0; }
    if (y < 0) { sy -= y; y = 0; }
    ww -= sx; hh -= sy;
    if (x + ww > cx1) ww = cx1 - x;
    if (y + hh > cy1) hh = cy1 - y;
    if (x + ww > w) ww = w - x;
    if (y + hh > h) hh = h - y;
    if (ww <= 0 || hh <= 0 || ww > 480) return;
    begin(MOF_TFT_CS, MOF_TFT_HZ);
    window(x, y, ww, hh);
    for (int r = 0; r < hh; r++) {
      const uint16_t* p = px + (sy + r) * stride + sx;
      for (int i = 0; i < ww; i++) {
        line[2 * i] = p[i] >> 8;
        line[2 * i + 1] = p[i] & 255;
      }
      MOF_SPI_WRITE(line, 2 * ww);
    }
    end(MOF_TFT_CS);
  }

  // Сглаженный текст на прозрачном фоне; ячейка 6x11, строка начинается на точку выше y
  void text(int x, int y, const char* s, uint16_t color) {
    for (; *s; x += 6) {
      int n = fontNext(s);
      if (n < 0) continue;
      for (int row = 0; row < 11; row++)
        for (int col = 0; col < 6; col++) {
          if (!(FONT_ROWS[n][row] >> col & 1)) continue;
          int from = col;
          while (col < 6 && (FONT_ROWS[n][row] >> col & 1)) col++;
          rect(x + from, y - 1 + row, col - from, 1, color);
        }
    }
  }

  void sleep() { command(0x10); }

  // Сырые координаты касания (среднее по 5 замерам)
  bool touchRaw(int& x, int& y) {
    begin(MOF_TOUCH_CS, 2000000);
    int z = raw(0xB0);
    long sx = 0, sy = 0;
    if (z > MOF_TOUCH_PRESSURE && z < 4090) {
      raw(0xD0);  // первый замер отбрасывается
      for (int i = 0; i < 5; i++) {
        sx += raw(0xD0);
        sy += raw(0x90);
      }
    }
    end(MOF_TOUCH_CS);
    x = sx / 5;
    y = sy / 5;
    return sx > 0 && sy > 0;
  }
};
