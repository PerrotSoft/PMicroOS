// MicroOF: операционная система для Raspberry Pi Pico с экраном ILI9341 / ST7735.
// Плата: Raspberry Pi Pico (Earle Philhower), Flash Size: Sketch 1MB, FS 1MB, USB Stack: Pico SDK.
//
// Настройки пинов и набора программ: #define ДО подключения платформы, например
//   #define MOF_TFT_CS 17
//   #define MOF_ST7735 1        // экран 160x128
//   #define MOF_EDITION 0       // минимальный набор программ
//   #define MOF_INA219 1        // датчик тока INA219 (GP20 SDA, GP21 SCL)
#define MOF_JUMP 1              // 1 = встроенная игра Jump

#include "src/MicroOF_Pico.h"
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
