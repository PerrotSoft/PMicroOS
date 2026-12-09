// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Pi microOS Multi (RP2040 и ESP32 в одном скетче).
// Платформа выбирается по выбранной плате: Raspberry Pi Pico или ESP32. Один и тот же скетч для обеих.
//
// Настройки пинов и набора программ: #define ДО подключения платформы, например
//   Общие настройки: #define MOF_TFT_CS ..., MOF_ST7735, MOF_EDITION.
//   Пины и параметры у плат разные: см. PiMicroOS-RP2040 и PiMicroOS-ESP32.

#define MOF_JUMP 1              // 1 = встроенная игра Jump

#if defined(ARDUINO_ARCH_ESP32)
#include "src/PiMicroOS_ESP32.h"
#elif defined(ARDUINO_ARCH_RP2040)
#include "src/PiMicroOS_RP2040.h"
#else
#error "Pi microOS Multi: выберите плату ESP32 или Raspberry Pi Pico (RP2040). Для других плат: platforms/generic"
#endif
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
