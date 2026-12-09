// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Загрузчик двоичной части .mof (type=native): проверка и релокация
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>

namespace mof {
// Сколько памяти нужно образу; 0 = образ повреждён
size_t nativeSize(const std::string& payload);
// Копирует код в mem, обнуляет bss и сдвигает адреса на addr; entry = смещение mof_main
bool nativeLoad(const std::string& payload, uint8_t* mem, uint32_t addr, uint32_t& entry);
}
