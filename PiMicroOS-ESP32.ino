// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Pi microOS ESP32.
// Плата: ESP32 Dev Module (Arduino-ESP32 2.x или 3.x), схема разделов с LittleFS (Default 4MB with spiffs).
//
// Настройки пинов и набора программ: #define ДО подключения платформы, например
//   #define MOF_TFT_CS 5
//   #define MOF_SCK 18          // SPI: SCK, MISO, MOSI
//   #define MOF_SPK_PIN 25      // GPIO25/26 = ЦАП (лучший звук)
//   #define MOF_ST7735 1        // экран 160x128
//   #define MOF_BAT_PIN 35      // измерение батареи через делитель 1:2

#define MOF_JUMP 1              // 1 = встроенная игра Jump

#include "src/PiMicroOS_ESP32.h"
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
