// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// API нативных приложений и компонентов MicroOF (версия 1)
#pragma once
#include <stdint.h>

enum { MOF_DRAW = 0, MOF_TAP = 1, MOF_TICK = 2, MOF_BOOT = 3 };

struct MofApi {
  uint32_t version;
  void* ctx;  // передаётся первым аргументом во все функции
  // Координаты относительно окна программы; у фонового компонента окна нет
  void (*fill)(void* ctx, int x, int y, int w, int h, int color, int radius);
  void (*text)(void* ctx, int x, int y, const char* s, int color);
  int (*width)(void* ctx);
  int (*height)(void* ctx);
  void (*beep)(void* ctx, int hz, int ms);
  void (*pin)(void* ctx, int number, int high);
  uint32_t (*millis)(void* ctx);
};
// Возврат 1 = перерисовать окно
typedef int (*MofEntry)(const MofApi* api, int event, int x, int y);
