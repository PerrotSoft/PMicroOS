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
