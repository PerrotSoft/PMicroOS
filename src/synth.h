// Синтезатор: MM (математическая музыка) и MIDI. Звук считается по требованию, файл читается один раз.
#pragma once
#include "api.h"

namespace mof {

// Формат по расширению: .mm и .mid/.midi. nullptr + err = ошибка (err — текст для экрана)
bool isSynthFile(const std::string& name);
Source* openSynth(Hal& h, const std::string& name, const char*& err, int maxRate = 16000);

}  // namespace mof
