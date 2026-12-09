// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Пример программы: счётчик нажатий. Скопируйте в папку скетча MicroOF и подключите в MyApps.h
#pragma once
#if __has_include(<PiMicroOS.h>)
#include <PiMicroOS.h>
#elif __has_include(<MicroOF.h>)
#include <MicroOF.h>
#endif

struct Counter : mof::App {
  int count = 0;
  const char* id() const override { return "counter"; }
  const char* name() const override { return "Counter"; }
  uint16_t color() const override { return mof::rgb(34, 197, 94); }
  const uint8_t* icon() const override {
    static const uint8_t i[8] = {0x18, 0x18, 0x18, 0xFF, 0xFF, 0x18, 0x18, 0x18};
    return i;
  }
  void draw(mof::System& os, mof::Rect area) override {
    char text[24];
    snprintf(text, sizeof text, "Taps: %d", count);
    os.row(area, 0, text);
  }
  void tap(mof::System& os, mof::Rect, int, int) override {
    count++;
    if (os.audio()) os.audio()->beep(880, 60);
  }
};
inline Counter counter;
