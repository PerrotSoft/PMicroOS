// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Картинки (BMP, PNG, JPEG) и звук (WAV). Файлы читаются кусками, целиком в память не грузятся.
#pragma once
#include "api.h"

namespace mof {

bool probeImage(Hal& h, const std::string& file);
// nullptr = нарисовано, иначе причина
const char* drawImage(Hal& h, const std::string& file, Rect area, bool cover = false);

struct Wav { int rate, channels, bits, block; uint32_t data, frames, bytes; };  // bits 4 = IMA ADPCM, 2 и 1 = сжатие MicroOF
bool parseWav(Hal& h, const std::string& file, Wav& w);
// bits 100 = кодек MicroOF .mzf (свой), channels = разрядность 4..12, block = шаг квантования
struct Play {
  int kind, volume, bits, buffer, boost;  // bits 0 = по типу динамика, buffer в КБ
  bool loop;
  int start = 0;  // с какого места играть, проценты 0..99
};
bool playWav(Hal& h, const std::string& file, const Wav& w, const Play& p);
// Фоновое воспроизведение: источник для Hal::streamStart. Файл читает первое ядро (refill), второе только забирает отсчёты.
// loop внутри Play обрабатывается самим источником; nullptr, если не хватает памяти
Source* openWavStream(Hal& h, const std::string& file, const Wav& w, const Play& p);

}  // namespace mof
