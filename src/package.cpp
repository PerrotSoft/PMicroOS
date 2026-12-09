// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "package.h"
#include "api.h"

namespace mof {

static int hex(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

bool parsePackage(const std::string& d, Package& p) {
  p = Package();
  p.arch = "any";
  p.type = "sh";
  p.kind = "app";
  p.version = "1.0";
  p.color = ACCENT;
  const unsigned char def[8] = {0x7E, 0x81, 0xA5, 0x81, 0xBD, 0x81, 0x7E, 0};
  for (int i = 0; i < 8; i++) p.icon[i] = def[i];
  size_t a = 0;
  bool first = true;
  while (a < d.size()) {
    size_t b = d.find('\n', a);
    if (b == std::string::npos) b = d.size();
    std::string line = d.substr(a, b - a);
    if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
    a = b + 1;
    if (first) {
      if (line != "MOF1") return false;
      first = false;
      continue;
    }
    if (line == "---") {
      p.code = d.substr(a);
      return !p.id.empty() && !p.name.empty();
    }
    size_t e = line.find('=');
    if (e == std::string::npos) continue;
    std::string k = line.substr(0, e), v = line.substr(e + 1);
    if (k == "id") p.id = v;
    else if (k == "name") p.name = v;
    else if (k == "version") p.version = v;
    else if (k == "arch") p.arch = v;
    else if (k == "type") p.type = v;
    else if (k == "kind") p.kind = v;
    else if (k == "icon" && v.size() == 16) {  // 8 строк по 8 пикселей в hex
      unsigned char rows[8];
      bool ok = true;
      for (int i = 0; i < 8; i++) {
        int h = hex(v[2 * i]), l = hex(v[2 * i + 1]);
        ok = ok && h >= 0 && l >= 0;
        rows[i] = (unsigned char)(h * 16 + l);
      }
      if (ok)
        for (int i = 0; i < 8; i++) p.icon[i] = rows[i];
    } else if (k == "color" && v.size() == 7 && v[0] == '#') {
      int c[6];
      bool ok = true;
      for (int i = 0; i < 6; i++) ok = ok && (c[i] = hex(v[i + 1])) >= 0;
      if (ok) p.color = rgb(c[0] * 16 + c[1], c[2] * 16 + c[3], c[4] * 16 + c[5]);
    }
  }
  return false;
}

bool archMatches(const Package& p, const char* device) { return p.arch == "any" || p.arch == device; }

}  // namespace mof
