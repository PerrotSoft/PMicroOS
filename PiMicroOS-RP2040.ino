// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Pi microOS RP2040.
// Плата: Raspberry Pi Pico (Earle Philhower), Flash Size: Sketch 1MB, FS 1MB, USB Stack: Pico SDK.
//
// Настройки пинов и набора программ: #define ДО подключения платформы, например
//   #define MOF_TFT_CS 17
//   #define MOF_ST7735 1        // экран 160x128
//   #define MOF_EDITION 0       // минимальный набор программ
//   #define MOF_INA219 1        // датчик тока INA219 (GP20 SDA, GP21 SCL)

#define MOF_JUMP 1              // 1 = встроенная игра Jump

#include "src/PiMicroOS_RP2040.h"
#if MOF_JUMP
#include "src/MicroJump.h"
jump::Game game;
#endif
#include "MyApps.h"             // свои программы: см. файл MyApps.h

void setup() {
  microofBegin();
#if MOF_JUMP
  os.install(game);
#endif
  installMyApps();
  os.begin();
}

void loop() {
  os.poll();
#if MOF_JUMP
  game.frame(os);
  if (!game.playing(os)) delay(15);
#else
  delay(15);
#endif
}
