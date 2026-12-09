// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "native.h"

namespace mof {

static uint32_t word(const std::string& s, size_t at) {
  uint32_t v = 0;
  for (int i = 3; i >= 0; i--) v = v << 8 | (unsigned char)s[at + i];
  return v;
}

// "MOFN", code, bss, entry, nrel, rel[nrel], code[code]
size_t nativeSize(const std::string& p) {
  if (p.size() < 20 || p.substr(0, 4) != "MOFN") return 0;
  uint32_t code = word(p, 4), bss = word(p, 8), entry = word(p, 12), n = word(p, 16);
  if (!code || code > 8192 || bss > 16384 || n > 2048 || entry >= code) return 0;
  if (p.size() != 20 + 4 * size_t(n) + code) return 0;
  for (uint32_t i = 0; i < n; i++) {
    uint32_t at = word(p, 20 + 4 * i);
    if (at % 4 || at + 4 > code) return 0;
  }
  return code + bss;
}

bool nativeLoad(const std::string& p, uint8_t* mem, uint32_t addr, uint32_t& entry) {
  size_t total = nativeSize(p);
  if (!total) return false;
  uint32_t code = word(p, 4), n = word(p, 16);
  size_t start = 20 + 4 * size_t(n);
  for (size_t i = 0; i < total; i++) mem[i] = i < code ? (uint8_t)p[start + i] : 0;
  for (uint32_t i = 0; i < n; i++) {
    uint32_t at = word(p, 20 + 4 * i), v = 0;
    for (int k = 3; k >= 0; k--) v = v << 8 | mem[at + k];
    v += addr;
    for (int k = 0; k < 4; k++) mem[at + k] = uint8_t(v >> (8 * k));
  }
  entry = word(p, 12);
  return true;
}

}  // namespace mof
