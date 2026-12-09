// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Формат приложений MicroOF (.mof): заголовок "ключ=значение", строка "---", код
#pragma once
#include <string>

namespace mof {
struct Package {
  std::string id, name, version, arch, type, kind, code;
  unsigned char icon[8];
  unsigned short color;
};
bool parsePackage(const std::string& data, Package& out);
bool archMatches(const Package& p, const char* device);
}
