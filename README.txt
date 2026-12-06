MicroOF: скетч с операционной системой (Raspberry Pi Pico)

Установка
1. Arduino IDE, пакет плат Raspberry Pi Pico/RP2040 (Earle F. Philhower).
2. Плата Raspberry Pi Pico, Flash Size: Sketch 1MB / FS 1MB, USB Stack: Pico SDK.
3. Откройте MicroOF.ino и загрузите. Отдельная библиотека для этого НЕ нужна.

Пины по умолчанию
Экран и тач на SPI0: MISO GP4, SCK GP6, MOSI GP7; экран CS GP0, RES GP1, DC GP2; тач CS GP8;
подсветка GP10; динамик GP3. Другие значения: #define в начале MicroOF.ino.

microSD
Settings > Components > + > microSD. Port: SPI0 (общий с экраном), SPI1 или own (любые пины).
Нажмите Connect: сверху будет причина, если не вышло.

Файлы
Картинки BMP/PNG/JPEG, звук WAV и свой MZF, страницы .htm в Browser.
Свои программы: файл MyApps.h и библиотека MicroOF (папка extras).

Версия 0.8.3: страница Power: заряд, график тока, пики, лимит. Ток и мощность: датчик INA219.

Музыка MM и MIDI
  Файлы .mm и .mid открываются в Media. Описание формата: MM-format.txt, примеры: examples/.
  Звук играет на втором ядре (core 1): другие программы работают, пока играет музыка.
  Форматы wav и mzf пока играют в старом режиме: пока идёт звук, экран ждёт.
