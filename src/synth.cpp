// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "synth.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

namespace mof {
namespace {

std::string low(const std::string& s) {
  std::string r = s;
  for (size_t i = 0; i < r.size(); i++)
    if (r[i] >= 'A' && r[i] <= 'Z') r[i] = char(r[i] + 32);
  return r;
}
bool endsWith(const std::string& s, const char* e) {
  size_t n = strlen(e);
  return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

// ---------- Таблица волн ----------
int16_t SINE[256];
bool sineReady = false;
void initSine() {
  if (sineReady) return;
  for (int i = 0; i < 256; i++) SINE[i] = int16_t(sinf(i * 6.2831853f / 256) * 32000);
  sineReady = true;
}
enum Wave { W_SINE, W_TRI, W_SAW, W_PULSE, W_SQUARE, W_NOISE, W_SOFT, W_ORGAN };

// phase: 32 бита на период. Результат -32000..32000
int wave(int kind, uint32_t ph, uint32_t& rng) {
  int s = SINE[ph >> 24];
  switch (kind) {
    case W_SINE: return s;
    case W_TRI: { int v = int(ph >> 16) - 32768; v = v < 0 ? -v : v; return (v - 16384) * 2; }
    case W_SAW: return int(ph >> 16) - 32768;
    case W_PULSE: return (ph >> 30) == 0 ? 26000 : -26000;
    case W_SQUARE: return ph & 0x80000000u ? -26000 : 26000;
    case W_NOISE:
      rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
      return int(rng >> 16) - 32768;
    case W_SOFT: return s * 3 / 4 + SINE[(ph >> 23) & 255] / 4;
    default: return s / 2 + SINE[(ph >> 23) & 255] / 3 + SINE[((ph >> 24) * 3) & 255] / 6;
  }
}
// General MIDI программа -> форма волны
int waveOf(int prog) {
  if (prog < 8) return W_SOFT;
  if (prog < 16) return W_SINE;
  if (prog < 24) return W_ORGAN;
  if (prog < 32) return W_SAW;
  if (prog < 40) return W_TRI;
  if (prog < 56) return W_SAW;
  if (prog < 72) return W_PULSE;
  if (prog < 80) return W_SINE;
  if (prog < 88) return W_SQUARE;
  if (prog < 104) return W_TRI;
  return prog >= 120 ? W_NOISE : W_SOFT;
}
// Быстро затухающие звуки (рояль, гитара, перкуссия): true
bool plucked(int prog) { return prog < 16 || (prog >= 24 && prog < 32) || (prog >= 104 && prog < 112); }

float hzOf(float note) { return 440.0f * powf(2.0f, (note - 69.0f) / 12.0f); }

// ---------- Формулы ----------
enum Op { O_NUM, O_T, O_G, O_ADD, O_SUB, O_MUL, O_DIV, O_MOD, O_POW, O_NEG, O_LT, O_GT, O_LE, O_GE, O_EQ,
          O_SIN, O_COS, O_ABS, O_FLOOR, O_CEIL, O_SQRT, O_EXP, O_LOG, O_MIN, O_MAX, O_IF, O_FMOD, O_FRAC, O_RND };
struct Ins { uint8_t op; float v; };

struct Expr {
  std::vector<Ins> code;
  // разбор; false + msg
  bool parse(const std::string& s, char* msg, int n) {
    src = s.c_str(); p = 0; err = nullptr; code.clear();
    expr(0);
    skip();
    if (!err && src[p]) err = "unexpected symbol";
    if (err) { snprintf(msg, n, "%s at '%.8s'", err, src + p); return false; }
    return true;
  }
  float eval(float t, float g, uint32_t& rng) const {
    float st[16];
    int sp = 0;
    for (size_t i = 0; i < code.size(); i++) {
      const Ins& c = code[i];
      switch (c.op) {
        case O_NUM: st[sp++] = c.v; break;
        case O_T: st[sp++] = t; break;
        case O_G: st[sp++] = g; break;
        case O_RND: rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; st[sp++] = (rng >> 8) / 16777216.0f; break;
        case O_NEG: st[sp - 1] = -st[sp - 1]; break;
        case O_SIN: st[sp - 1] = sinf(st[sp - 1]); break;
        case O_COS: st[sp - 1] = cosf(st[sp - 1]); break;
        case O_ABS: st[sp - 1] = fabsf(st[sp - 1]); break;
        case O_FLOOR: st[sp - 1] = floorf(st[sp - 1]); break;
        case O_CEIL: st[sp - 1] = ceilf(st[sp - 1]); break;
        case O_SQRT: st[sp - 1] = st[sp - 1] > 0 ? sqrtf(st[sp - 1]) : 0; break;
        case O_EXP: st[sp - 1] = expf(st[sp - 1]); break;
        case O_LOG: st[sp - 1] = st[sp - 1] > 0 ? logf(st[sp - 1]) : 0; break;
        case O_FRAC: st[sp - 1] -= floorf(st[sp - 1]); break;
        case O_IF: { float r = st[sp - 3] != 0 ? st[sp - 2] : st[sp - 1]; sp -= 2; st[sp - 1] = r; break; }
        default: {
          float b = st[--sp], a = st[sp - 1], r = 0;
          switch (c.op) {
            case O_ADD: r = a + b; break;
            case O_SUB: r = a - b; break;
            case O_MUL: r = a * b; break;
            case O_DIV: r = b != 0 ? a / b : 0; break;
            case O_MOD: case O_FMOD: r = b != 0 ? a - b * floorf(a / b) : 0; break;
            case O_POW: r = powf(a, b); break;
            case O_LT: r = a < b; break;
            case O_GT: r = a > b; break;
            case O_LE: r = a <= b; break;
            case O_GE: r = a >= b; break;
            case O_EQ: r = a == b; break;
            case O_MIN: r = a < b ? a : b; break;
            case O_MAX: r = a > b ? a : b; break;
          }
          st[sp - 1] = r;
        }
      }
    }
    return sp ? st[sp - 1] : 0;
  }

 private:
  const char* src = "";
  int p = 0;
  const char* err = nullptr;
  void skip() { while (src[p] == ' ' || src[p] == '\t') p++; }
  void emit(int op, float v = 0) {
    if (code.size() > 120) { err = "formula too long"; return; }
    Ins i; i.op = uint8_t(op); i.v = v; code.push_back(i);
  }
  // уровни: 0 сравнение, 1 + -, 2 * / %, 3 унарный минус, 4 степень
  void expr(int lv) {
    if (err) return;
    if (lv == 3) {
      skip();
      if (src[p] == '-') { p++; expr(3); emit(O_NEG); return; }
      if (src[p] == '+') { p++; expr(3); return; }
      expr(4);
      return;
    }
    if (lv == 4) {
      atom(); skip();
      if (src[p] == '^') { p++; expr(3); emit(O_POW); }
      return;
    }
    expr(lv + 1);
    for (;;) {
      skip();
      char c = src[p];
      int op = -1, len = 1;
      if (lv == 0) {
        if (c == '<' && src[p + 1] == '=') { op = O_LE; len = 2; }
        else if (c == '>' && src[p + 1] == '=') { op = O_GE; len = 2; }
        else if (c == '=' && src[p + 1] == '=') { op = O_EQ; len = 2; }
        else if (c == '<') op = O_LT;
        else if (c == '>') op = O_GT;
      } else if (lv == 1) {
        if (c == '+') op = O_ADD; else if (c == '-') op = O_SUB;
      } else if (lv == 2) {
        if (c == '*') op = O_MUL; else if (c == '/') op = O_DIV; else if (c == '%') op = O_MOD;
      }
      if (op < 0 || err) return;
      p += len;
      expr(lv + 1);
      emit(op);
    }
  }
  void atom() {
    skip();
    char c = src[p];
    if (c == '(') {
      p++; expr(0); skip();
      if (src[p] != ')') { err = "missing )"; return; }
      p++;
      return;
    }
    if ((c >= '0' && c <= '9') || c == '.') {
      char* e;
      float v = strtof(src + p, &e);
      p = int(e - src);
      emit(O_NUM, v);
      return;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
      char name[8];
      int n = 0;
      while (((src[p] >= 'a' && src[p] <= 'z') || (src[p] >= 'A' && src[p] <= 'Z') || (src[p] >= '0' && src[p] <= '9')) && n < 7) name[n++] = src[p++];
      name[n] = 0;
      std::string s = low(name);
      if (s == "t") { emit(O_T); return; }
      if (s == "g") { emit(O_G); return; }
      if (s == "pi") { emit(O_NUM, 3.14159265f); return; }
      if (s == "rnd") { emit(O_RND); return; }
      static const struct { const char* n; int op; int args; } F[] = {
        {"sin", O_SIN, 1}, {"cos", O_COS, 1}, {"abs", O_ABS, 1}, {"floor", O_FLOOR, 1}, {"ceil", O_CEIL, 1}, {"sqrt", O_SQRT, 1},
        {"exp", O_EXP, 1}, {"log", O_LOG, 1}, {"frac", O_FRAC, 1}, {"min", O_MIN, 2}, {"max", O_MAX, 2}, {"mod", O_FMOD, 2},
        {"pow", O_POW, 2}, {"if", O_IF, 3}};
      for (size_t i = 0; i < sizeof F / sizeof F[0]; i++) {
        if (s != F[i].n) continue;
        skip();
        if (src[p] != '(') { err = "need ("; return; }
        p++;
        for (int a = 0; a < F[i].args; a++) {
          expr(0); skip();
          if (a + 1 < F[i].args) {
            if (src[p] != ',') { err = "need ,"; return; }
            p++;
          }
        }
        if (src[p] != ')') { err = "missing )"; return; }
        p++;
        emit(F[i].op);
        return;
      }
      err = "unknown name";
      p -= n;
      return;
    }
    err = "bad formula";
  }
};

int programByName(const std::string& n) {
  static const struct { const char* n; int p; } T[] = {
    {"piano", 0}, {"bell", 9}, {"marimba", 12}, {"organ", 19}, {"guitar", 24}, {"bass", 33}, {"violin", 40}, {"strings", 48},
    {"choir", 52}, {"trumpet", 56}, {"brass", 61}, {"sax", 65}, {"oboe", 68}, {"flute", 73}, {"lead", 80}, {"saw", 81},
    {"pad", 88}, {"noise", 120}, {"drum", 121}, {"sine", 10}, {"tri", 38}, {"square", 80}, {"pulse", 60}};
  for (size_t i = 0; i < sizeof T / sizeof T[0]; i++)
    if (n == T[i].n) return T[i].p;
  if (!n.empty() && n[0] >= '0' && n[0] <= '9') return atoi(n.c_str()) & 127;
  return -1;
}

// ---------- MM ----------
struct Track {
  int prog = 0, kind = 0;
  float start = 0, end = 0;
  Expr note, vol;
  bool hasVol = false;
  uint32_t phase = 0, inc = 0, rng = 1;
  int amp = 0, ampGoal = 0;
  int pluck = 0;
};

struct MmSource : Source {
  std::vector<Track> tr;
  int hz = 8000, ctl = 80;  // ctl: отсчётов между пересчётами формул (точность)
  float precision = 0.01f;
  uint32_t total = 0, pos = 0, next = 0;
  float gain = 1.0f;
  int rate() const override { return hz; }
  uint32_t length() const override { return total; }
  bool seek(int pct) override {
    pos = uint32_t(uint64_t(total) * (pct < 0 ? 0 : pct > 99 ? 99 : pct) / 100);
    next = pos;
    for (size_t i = 0; i < tr.size(); i++) tr[i].amp = 0;
    return true;
  }
  int render(int16_t* out, int n) override {
    int done = 0;
    while (done < n && pos < total) {
      if (pos >= next) {
        float t = float(pos) / hz;
        for (size_t i = 0; i < tr.size(); i++) {
          Track& k = tr[i];
          if (t < k.start || t >= k.end) { k.ampGoal = 0; continue; }
          float lt = t - k.start;
          float nn = k.note.eval(lt, t, k.rng);
          float v = k.hasVol ? k.vol.eval(lt, t, k.rng) : 1.0f;
          if (nn <= 0 || v <= 0 || nn > 127) { k.ampGoal = 0; continue; }
          v = v > 1 ? 1 : v;
          k.inc = uint32_t(hzOf(nn) * 4294967296.0f / hz);
          k.ampGoal = int(v * 7000 * gain);
        }
        next = pos + ctl;
      }
      int acc = 0;
      for (size_t i = 0; i < tr.size(); i++) {
        Track& k = tr[i];
        if (k.amp == 0 && k.ampGoal == 0) continue;
        // плавное изменение громкости убирает щелчки
        if (k.amp < k.ampGoal) k.amp += 40 < k.ampGoal - k.amp ? 40 : k.ampGoal - k.amp;
        else if (k.amp > k.ampGoal) k.amp -= 40 < k.amp - k.ampGoal ? 40 : k.amp - k.ampGoal;
        k.phase += k.inc;
        acc += wave(k.kind, k.phase, k.rng) * k.amp / 32768;
      }
      out[done++] = int16_t(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
      pos++;
    }
    return done;
  }
};

MmSource* parseMm(const std::string& d, char* msg, int n, int maxRate) {
  initSine();
  MmSource* m = new MmSource();
  float endAll = 0;
  size_t i = 0;
  int line = 0;
  while (i < d.size()) {
    size_t e = d.find('\n', i);
    if (e == std::string::npos) e = d.size();
    std::string l = d.substr(i, e - i);
    i = e + 1;
    line++;
    size_t h = l.find('#');
    if (h != std::string::npos) l.resize(h);
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ' || l.back() == '\t')) l.pop_back();
    size_t b = 0;
    while (b < l.size() && (l[b] == ' ' || l[b] == '\t')) b++;
    l = l.substr(b);
    if (l.empty()) continue;
    std::string lw = low(l);
    if (lw == "mm1" || lw == "mm") continue;
    if (lw.compare(0, 5, "rate ") == 0) { m->hz = atoi(l.c_str() + 5); continue; }
    if (lw.compare(0, 10, "precision ") == 0) { m->precision = strtof(l.c_str() + 10, nullptr); continue; }
    if (lw.compare(0, 5, "gain ") == 0) { m->gain = strtof(l.c_str() + 5, nullptr); continue; }
    if (lw.compare(0, 6, "track ") == 0 || lw.compare(0, 5, "inst ") == 0) {
      // track <инструмент> <старт> <конец> : <нота> [| <громкость>]
      const char* q = l.c_str() + (lw[0] == 't' ? 6 : 5);
      char name[16], rest[160];
      float s0 = 0, e0 = 0;
      int used = 0;
      if (sscanf(q, "%15s %f %f %n", name, &s0, &e0, &used) < 3) { snprintf(msg, n, "line %d: track <instr> <start> <end> : formula", line); delete m; return nullptr; }
      const char* f = q + used;
      if (*f == ':') f++;
      snprintf(rest, sizeof rest, "%s", f);
      std::string fs = rest, vs;
      size_t bar = fs.find('|');
      if (bar != std::string::npos) { vs = fs.substr(bar + 1); fs.resize(bar); }
      int prog = programByName(low(name));
      if (prog < 0) { snprintf(msg, n, "line %d: unknown instrument %.10s", line, name); delete m; return nullptr; }
      Track t;
      t.prog = prog; t.kind = waveOf(prog); t.start = s0; t.end = e0; t.rng = 12345u + line * 77;
      char em[40];
      if (!t.note.parse(fs, em, sizeof em)) { snprintf(msg, n, "line %d: %s", line, em); delete m; return nullptr; }
      if (!vs.empty()) {
        if (!t.vol.parse(vs, em, sizeof em)) { snprintf(msg, n, "line %d volume: %s", line, em); delete m; return nullptr; }
        t.hasVol = true;
      }
      if (m->tr.size() >= 8) { snprintf(msg, n, "line %d: max 8 tracks", line); delete m; return nullptr; }
      if (e0 > endAll) endAll = e0;
      m->tr.push_back(t);
      continue;
    }
    snprintf(msg, n, "line %d: unknown command", line);
    delete m;
    return nullptr;
  }
  if (m->tr.empty()) { snprintf(msg, n, "no tracks"); delete m; return nullptr; }
  if (m->hz < 2000) m->hz = 2000;
  if (m->hz > maxRate) m->hz = maxRate;
  if (m->precision < 0.002f) m->precision = 0.002f;
  if (m->precision > 0.1f) m->precision = 0.1f;
  m->ctl = int(m->precision * m->hz);
  if (m->ctl < 1) m->ctl = 1;
  if (endAll > 3600) endAll = 3600;
  m->total = uint32_t(endAll * m->hz);
  return m;
}

// ---------- MIDI ----------
struct Ev { uint32_t at; uint8_t kind, ch, a, b; };  // kind: 1 on, 0 off, 2 программа, 3 темп-метка не хранится
struct Voice { bool on = false, held = false; uint8_t ch = 0, note = 0; int kind = 0, vel = 0, env = 0, pluck = 0, dec = 0; uint32_t phase = 0, inc = 0, rng = 1, age = 0; bool drum = false; int drumLeft = 0; };

struct MidiSource : Source {
  std::vector<Ev> ev;
  int hz = 8000;
  uint32_t total = 0, pos = 0;
  size_t idx = 0;
  uint8_t prog[16];
  Voice v[8];
  uint32_t clock = 0;
  int rate() const override { return hz; }
  uint32_t length() const override { return total; }
  void reset() {
    idx = 0; pos = 0;
    for (int i = 0; i < 16; i++) prog[i] = 0;
    for (int i = 0; i < 8; i++) v[i].on = false;
  }
  bool seek(int pct) override {
    uint32_t to = uint32_t(uint64_t(total) * (pct < 0 ? 0 : pct > 99 ? 99 : pct) / 100);
    reset();
    while (idx < ev.size() && ev[idx].at < to) {
      if (ev[idx].kind == 2) prog[ev[idx].ch] = ev[idx].a;
      idx++;
    }
    pos = to;
    return true;
  }
  void noteOn(const Ev& e) {
    int pick = 0;
    uint32_t oldest = 0;
    bool found = false;
    for (int i = 0; i < 8; i++) {
      if (!v[i].on) { pick = i; found = true; break; }
      if (v[i].age >= oldest) { oldest = v[i].age; pick = i; }
    }
    (void)found;
    Voice& x = v[pick];
    x = Voice();
    x.on = true; x.held = true; x.ch = e.ch; x.note = e.a; x.vel = e.b; x.rng = 777u + pos;
    if (e.ch == 9) {  // ударные: шум или падающий тон
      x.drum = true;
      x.drumLeft = hz / (e.a == 35 || e.a == 36 ? 6 : e.a >= 42 && e.a <= 46 ? 25 : 10);
      x.kind = (e.a == 35 || e.a == 36 || (e.a >= 41 && e.a <= 47 && !(e.a >= 42 && e.a <= 46))) ? W_SINE : W_NOISE;
      x.inc = uint32_t(hzOf(e.a == 35 || e.a == 36 ? 50 : 40 + (e.a & 15)) * 4294967296.0f / hz);
      x.env = e.b * 70;
      return;
    }
    x.kind = waveOf(prog[e.ch]);
    x.pluck = plucked(prog[e.ch]);
    x.inc = uint32_t(hzOf(e.a) * 4294967296.0f / hz);
    x.env = e.b * 55;
  }
  void noteOff(const Ev& e) {
    for (int i = 0; i < 8; i++)
      if (v[i].on && v[i].held && v[i].ch == e.ch && v[i].note == e.a && !v[i].drum) v[i].held = false;
  }
  int render(int16_t* out, int n) override {
    int done = 0;
    while (done < n && pos < total) {
      while (idx < ev.size() && ev[idx].at <= pos) {
        const Ev& e = ev[idx++];
        if (e.kind == 1) noteOn(e);
        else if (e.kind == 0) noteOff(e);
        else if (e.kind == 2) prog[e.ch] = e.a;
      }
      int acc = 0;
      for (int i = 0; i < 8; i++) {
        Voice& x = v[i];
        if (!x.on) continue;
        x.age++;
        if (x.drum) {
          if (--x.drumLeft <= 0) { x.on = false; continue; }
          if (x.kind == W_SINE) x.inc -= x.inc >> 12;
          acc += wave(x.kind, x.phase += x.inc, x.rng) * x.env / 32768 * x.drumLeft / (hz / 8);
          continue;
        }
        if (!x.held) { x.env -= x.env >> 8; x.env -= 8; if (x.env <= 0) { x.on = false; continue; } }
        else if (x.pluck && (x.age & 63) == 0) x.env -= x.env >> 9;
        acc += wave(x.kind, x.phase += x.inc, x.rng) * x.env / 32768;
      }
      out[done++] = int16_t(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
      pos++;
    }
    return done;
  }
};

struct Rd {
  const uint8_t* d; size_t n, p;
  int u8() { return p < n ? d[p++] : (p++, 0); }
  uint32_t be(int c) { uint32_t r = 0; while (c--) r = r << 8 | u8(); return r; }
  uint32_t var() { uint32_t r = 0; for (int i = 0; i < 4; i++) { int b = u8(); r = r << 7 | (b & 127); if (!(b & 128)) break; } return r; }
};
struct Raw { uint32_t tick; uint8_t kind, ch, a, b; uint32_t tempo; };

MidiSource* parseMidi(const std::string& d, char* msg, int n, int maxRate) {
  initSine();
  Rd r{(const uint8_t*)d.data(), d.size(), 0};
  if (d.size() < 14 || d.compare(0, 4, "MThd") != 0) { snprintf(msg, n, "not a MIDI file"); return nullptr; }
  r.p = 8;
  int fmt = r.be(2), tracks = r.be(2), div = r.be(2);
  (void)fmt;
  if (div & 0x8000 || div == 0) { snprintf(msg, n, "SMPTE time not supported"); return nullptr; }
  std::vector<Raw> all;
  const size_t CAP = 9000;
  bool cut = false;
  r.p = 14;
  for (int t = 0; t < tracks && r.p + 8 <= r.n; t++) {
    if (d.compare(r.p, 4, "MTrk") != 0) break;
    r.p += 4;
    uint32_t len = r.be(4);
    size_t end = r.p + len > r.n ? r.n : r.p + len;
    uint32_t tick = 0;
    int run = 0;
    while (r.p < end) {
      tick += r.var();
      int s = r.u8();
      if (s < 0x80) { r.p--; s = run; }
      if (s == 0xFF) {
        int type = r.u8();
        uint32_t l = r.var();
        if (type == 0x51 && l == 3) { Raw w{tick, 9, 0, 0, 0, r.be(3)}; all.push_back(w); }
        else r.p += l;
        if (type == 0x2F) break;
      } else if (s == 0xF0 || s == 0xF7) {
        r.p += r.var();
      } else {
        run = s;
        int ch = s & 15, hi = s >> 4;
        int a = r.u8(), b = (hi == 0xC || hi == 0xD) ? 0 : r.u8();
        if (all.size() >= CAP) { cut = true; continue; }
        if (hi == 0x9 && b > 0) { Raw w{tick, 1, uint8_t(ch), uint8_t(a & 127), uint8_t(b & 127), 0}; all.push_back(w); }
        else if (hi == 0x8 || hi == 0x9) { Raw w{tick, 0, uint8_t(ch), uint8_t(a & 127), 0, 0}; all.push_back(w); }
        else if (hi == 0xC) { Raw w{tick, 2, uint8_t(ch), uint8_t(a & 127), 0, 0}; all.push_back(w); }
      }
    }
    r.p = end;
  }
  if (all.empty()) { snprintf(msg, n, "empty MIDI"); return nullptr; }
  // сортировка по времени (устойчивая вставкой слиянием не нужна: треки уже по порядку тиков, сортируем shell-sort)
  for (size_t gap = all.size() / 2; gap > 0; gap /= 2)
    for (size_t i = gap; i < all.size(); i++) {
      Raw x = all[i];
      size_t j = i;
      while (j >= gap && all[j - gap].tick > x.tick) { all[j] = all[j - gap]; j -= gap; }
      all[j] = x;
    }
  // тики -> отсчёты с учётом смены темпа
  MidiSource* m = new MidiSource();
  m->hz = maxRate < 12000 ? maxRate : 12000;
  uint32_t tempo = 500000, lastTick = 0;
  double sample = 0;
  for (size_t i = 0; i < all.size(); i++) {
    sample += double(all[i].tick - lastTick) * tempo / div / 1000000.0 * m->hz;
    lastTick = all[i].tick;
    if (all[i].kind == 9) { if (all[i].tempo) tempo = all[i].tempo; continue; }
    Ev e{uint32_t(sample), all[i].kind, all[i].ch, all[i].a, all[i].b};
    m->ev.push_back(e);
  }
  m->total = m->ev.empty() ? 0 : m->ev.back().at + uint32_t(m->hz);  // хвост 1 с
  m->reset();
  if (cut) snprintf(msg, n, "cut");
  return m;
}

}  // namespace

bool isSynthFile(const std::string& name) {
  std::string l = low(name);
  return endsWith(l, ".mm") || endsWith(l, ".mid") || endsWith(l, ".midi");
}

Source* openSynth(Hal& h, const std::string& name, const char*& err, int maxRate) {
  static char msg[64];
  msg[0] = 0;
  err = nullptr;
  std::string d;
  if (!h.read(name, d)) { err = "Cannot read file"; return nullptr; }
  std::string l = low(name);
  Source* s = endsWith(l, ".mm") ? (Source*)parseMm(d, msg, sizeof msg, maxRate) : (Source*)parseMidi(d, msg, sizeof msg, maxRate);
  if (!s) err = msg[0] ? msg : "Bad file";
  return s;
}

}  // namespace mof
