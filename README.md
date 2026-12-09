<!--
Copyright (c) 2026 порошок (microcom).
Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
-->
# Pi microOS Lib

Библиотека Arduino **только для написания программ** под Pi microOS. Система в неё не входит и не нужна:
она лежит в скетчах `PiMicroOS-RP2040`, `PiMicroOS-ESP32` и `PiMicroOS-Multi`. Сама по себе библиотека не скетч и ничего не прошивает.

## Что внутри
- `src/PiMicroOS.h` — подключайте в программе: `#include <PiMicroOS.h>`.
- `src/api.h` — `mof::Hal`, `mof::App`, `mof::Source`, фигуры, прямоугольники.
- `src/system.h` — `mof::System`: кнопки, слайдеры, строки, тосты, настройки.
- `src/media.h`, `src/synth.h`, `src/mixer.h` — звук, картинки, MM и MIDI.
- `extras/apps/` — готовые программы (`Counter.h`, `MicroJump.h`); `extras/music/` — примеры MM.

## Написать и встроить программу
1. Класс наследует `mof::App` (смотрите `extras/apps/Counter.h`: имя, иконка, `draw()`, `tap()`).
2. Скопируйте файл в папку скетча рядом с `MyApps.h`, добавьте `#include "Counter.h"` и в `installMyApps()` вызовите `os.install(counter);`.
3. Загрузите скетч на плату.

## Проверить программу без платы
В репозитории есть `tools/test_app.sh`: он собирает программу вместе с ядром на компьютере, рисует её на экранах
160×128, 320×240 и 480×320 и нажимает по всей сетке (с проверкой выхода за границы и утечек памяти):

    sh tools/test_app.sh путь/к/Counter.h counter

Ядро для этого берётся из репозитория (`core/`), в библиотеку оно не входит.

Установка: Скетч → Подключить библиотеку → Добавить .ZIP (папка `PiMicroOS`, заархивированная).
