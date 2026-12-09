// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "apps.h"
#include <stdlib.h>
#include <algorithm>
#include "media.h"
#include "synth.h"
#include "package.h"
#include "shell.h"

namespace mof {
namespace {

#define APP_INFO(ID, NAME, COLOR, ...)                                  \
  const char* id() const override { return ID; }                       \
  const char* name() const override { return NAME; }                   \
  uint16_t color() const override { return COLOR; }                    \
  const uint8_t* icon() const override { static const uint8_t i[8] = {__VA_ARGS__}; return i; }

static bool ends(const std::string& s, const char* e) {
  std::string x(e);
  return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}

static std::string lower(std::string s) {
  for (size_t i = 0; i < s.size(); i++)
    if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 32;
  return s;
}
static bool isSound(const std::string& f);
static size_t lastOf(const std::string& s, char c) {
  for (size_t i = s.size(); i > 0; i--)
    if (s[i - 1] == c) return i - 1;
  return std::string::npos;
}
static bool isImage(const std::string& f) {
  std::string l = lower(f);
  return ends(l, ".bmp") || ends(l, ".png") || ends(l, ".jpg") || ends(l, ".jpeg");
}

static bool isSound(const std::string& f) {
  std::string l = lower(f);
  return ends(l, ".wav") || ends(l, ".mzf") || ends(l, ".mm") || ends(l, ".mid") || ends(l, ".midi");
}

// ---------- Блокнот: выбор, правка, вставка и удаление строк ----------
static std::vector<std::string> split(const std::string& d) {
  std::vector<std::string> v;
  size_t p = 0;
  while (p < d.size()) {
    size_t q = d.find('\n', p);
    if (q == std::string::npos) q = d.size();
    v.push_back(d.substr(p, q - p));
    p = q + 1;
  }
  return v;
}
// Редактор как на телефоне: текст, курсор по касанию, клавиатура снизу, автосохранение
struct Notes : App {
  APP_INFO("notes", "Notepad", rgb(245, 158, 11), 0x7E, 0x42, 0x5A, 0x42, 0x5A, 0x42, 0x7E, 0)
  int ram() const override { return 24; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,2,10,12,3,0},{5,5,6,1,0,1},{5,8,6,1,0,1},{5,11,4,1,0,1}}; n = 4; return s; }
  std::string file = "note.txt", text;
  int cur = 0, top = 0;
  bool loaded = false, failed = false, finding = false;
  int step = 3;  // строк на экране
  bool fullscreen() const override { return true; }
  void load(System& os) {
    if (loaded) return;
    if (!os.hal.read(file, text)) text.clear();
    loaded = true;
    if (cur > (int)text.size()) cur = text.size();
  }
  void open(const std::string& f) { file = f; cur = top = 0; loaded = false; }
  void reset() override { text.clear(); loaded = false; }
  std::string saveState() override {
    char b[16];
    snprintf(b, sizeof b, "%d", cur);
    return std::string(b) + "\n" + file;
  }
  void loadState(System&, const std::string& d) override {
    size_t p = d.find('\n');
    if (p == std::string::npos) return;
    open(d.substr(p + 1));
    cur = atoi(d.substr(0, p).c_str());
    if (cur < 0) cur = 0;
  }
  // Начало каждой экранной строки (перенос по ширине)
  std::vector<int> starts(int cols) {
    std::vector<int> v(1, 0);
    int c = 0;
    for (int i = 0; i < (int)text.size(); i++) {
      if (text[i] == '\n') { v.push_back(i + 1); c = 0; }
      else if (++c == cols) { v.push_back(i + 1); c = 0; }
    }
    return v;
  }
  static int toolsWidth(System& os) { return os.compact() ? 90 : 150; }
  static Rect tools(System& os, Rect a) { return {a.x + a.w - toolsWidth(os), a.y, toolsWidth(os), os.rh()}; }
  // Сдвиг курсора на delta экранных строк
  void jump(System& os, Rect a, int delta) {
    std::vector<int> v = starts((a.w - 8) / 6);
    int line = 0;
    while (line + 1 < (int)v.size() && v[line + 1] <= cur) line++;
    line += delta;
    line = line < 0 ? 0 : line >= (int)v.size() ? (int)v.size() - 1 : line;
    cur = v[line];
    top = line;
    (void)os;
  }
  static Rect page(System& os, Rect a) { return {a.x, a.y + os.rh(), a.w, os.keyArea().y - a.y - os.rh()}; }
  void draw(System& os, Rect a) override {
    load(os);
    os.hal.fill({a.x, a.y, a.w, os.rh()}, os.theme.surface, 0);
    std::string head = (failed ? "!" : "") + file;
    os.hal.text(a.x + 3, a.y + (os.rh() - 8) / 2, head.substr(0, (a.w - toolsWidth(os) - 6) / 6).c_str(), failed ? ACCENT : os.theme.text);
    const char* t[5] = {"<", ">", "^", "v", "?"};
    for (int i = 0; i < 5; i++) os.button(System::cell(tools(os, a), 5, 1, i), t[i]);
    Rect p = page(os, a);
    os.hal.fill(p, os.theme.surface2, 0);
    int cols = (p.w - 8) / 6, n = p.h / 10;
    std::vector<int> v = starts(cols);
    int line = 0;
    while (line + 1 < (int)v.size() && v[line + 1] <= cur) line++;
    if (line < top) top = line;
    if (line >= top + n) top = line - n + 1;
    step = n > 1 ? n - 1 : 1;
    for (int i = 0; i < n && top + i < (int)v.size(); i++) {
      int from = v[top + i], to = top + i + 1 < (int)v.size() ? v[top + i + 1] : (int)text.size();
      if (to > from && text[to - 1] == '\n') to--;
      os.hal.text(p.x + 4, p.y + 2 + i * 10, text.substr(from, to - from).c_str(), os.theme.text);
    }
    os.hal.fill({p.x + 4 + (cur - v[line]) * 6, p.y + 1 + (line - top) * 10, 1, 10}, ACCENT, 0);
    os.drawKeyboard();
  }
  void tap(System& os, Rect a, int x, int y) override {
    load(os);
    Rect p = page(os, a);
    if (y < p.y) {
      int b = System::cellAt(tools(os, a), 5, 1, x, y);
      if (b == 0 && cur > 0) cur--;
      else if (b == 1 && cur < (int)text.size()) cur++;
      else if (b == 2) jump(os, a, -step);
      else if (b == 3) jump(os, a, step);
      else if (b == 4) { finding = true; os.ask(*this, "Find text", query); }
      else if (x < tools(os, a).x) { finding = false; os.ask(*this, "Open or new file", file); }
      return;
    }
    if (p.has(x, y)) {
      int cols = (p.w - 8) / 6;
      std::vector<int> v = starts(cols);
      int line = top + (y - p.y - 2) / 10;
      if (line >= (int)v.size()) { cur = text.size(); return; }
      int end = line + 1 < (int)v.size() ? v[line + 1] - 1 : (int)text.size();
      int c = v[line] + (x - p.x - 1) / 6;
      cur = c > end ? end : c < v[line] ? v[line] : c;
      return;
    }
    int k = os.keyAt(x, y);
    if (k == 8 && cur > 0) text.erase(--cur, 1);
    else if ((k >= 32 || k == 10) && text.size() < 4000) {
      text = text.substr(0, cur) + char(k) + text.substr(cur);
      cur++;
    } else return;
    failed = !os.hal.write(file, text);
  }
  std::string query;
  void input(System& os, const std::string& s) override {
    if (finding) {  // поиск от курсора по кругу
      load(os);
      query = s;
      if (s.empty()) return;
      size_t p = text.find(s, cur + 1);
      if (p == std::string::npos) p = text.find(s);
      if (p != std::string::npos) cur = p;
      return;
    }
    std::string d;
    if (!s.empty() && (os.hal.read(s, d) || os.hal.write(s, ""))) open(s);
  }
};

// ---------- Оболочка ----------
struct Shell : App {
  APP_INFO("shell", "Shell", rgb(51, 65, 85), 0, 0x40, 0x20, 0x10, 0x20, 0x40, 0x0E, 0)
  int ram() const override { return 24; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,4,2,2,1,0},{5,6,2,2,1,0},{3,8,2,2,1,0},{8,10,5,2,1,0}}; n = 4; return s; }
  bool safe() const override { return true; }
  bool fullscreen() const override { return true; }
  std::vector<std::string> log;
  std::string cmd;
  void reset() override { log.clear(); cmd.clear(); }
  std::string saveState() override {
    std::string d;
    for (size_t i = 0; i < log.size(); i++) d += log[i] + "\n";
    return d;
  }
  void loadState(System&, const std::string& d) override { log = split(d); }
  void draw(System& os, Rect a) override {
    int bottom = os.keyArea().y;
    os.hal.fill({a.x, a.y, a.w, bottom - a.y}, rgb(8, 10, 16), 0);
    int fit = (bottom - a.y - 13) / 10, from = std::max(0, (int)log.size() - fit), cols = (a.w - 8) / 6;
    for (int i = from; i < (int)log.size(); i++)
      os.hal.text(a.x + 4, a.y + 2 + (i - from) * 10, log[i].substr(0, cols).c_str(), rgb(134, 239, 172));
    std::string line = "$ " + cmd + "_";
    if ((int)line.size() > cols) line = line.substr(line.size() - cols);
    os.hal.text(a.x + 4, bottom - 10, line.c_str(), WHITE);
    os.drawKeyboard();
  }
  void tap(System& os, Rect, int x, int y) override {
    int k = os.keyAt(x, y);
    if (k >= 32) { if (cmd.size() < 200) cmd += char(k); }
    else if (k == 8) { if (!cmd.empty()) cmd.erase(cmd.size() - 1); }
    else if (k == 10 && !cmd.empty()) {
      std::string c = cmd;
      cmd.clear();
      log.push_back("$ " + c);
      shellExec(os, c, log);
    }
  }
};

// ---------- Запуск пакетов .mof ----------
struct Runner : App {
  Package p = Package();
  std::vector<std::string> log;
  std::string file;
  bool live = false;  // нативное окно запущено
  const char* id() const override { return "package"; }
  const char* name() const override { return p.name.empty() ? "Package" : p.name.c_str(); }
  uint16_t color() const override { return p.color; }
  const uint8_t* icon() const override { return p.icon; }
  bool hidden() const override { return true; }
  bool openFile(System& os, const std::string& f) override {
    std::string d;
    Package q;
    if (!os.hal.read(f, d) || !parsePackage(d, q)) return false;
    p = q;
    file = f;
    live = false;
    log.clear();
    return true;
  }
  void tick(System& os, Rect a) override {
    int r;
    if (live && os.runNative(p.code, a, MOF_TICK, 0, 0, r) && r) os.draw();
  }
  void draw(System& os, Rect a) override {
    int result;
    if (live) { os.runNative(p.code, a, MOF_DRAW, 0, 0, result); return; }
    os.icon({a.x + 4, a.y + 4, 24, 24}, *this);
    std::string v = ("v" + p.version).substr(0, (a.w - 38) / 6), r = (p.arch + " / " + p.type).substr(0, (a.w - 38) / 6);
    os.hal.text(a.x + 34, a.y + 6, v.c_str(), os.theme.text);
    os.hal.text(a.x + 34, a.y + 18, r.c_str(), os.theme.muted);
    int fit = (a.h - 34 - os.rh()) / 10, from = std::max(0, (int)log.size() - fit);
    for (int i = from; i < (int)log.size(); i++) {
      std::string s = log[i].substr(0, (a.w - 8) / 6);
      os.hal.text(a.x + 4, a.y + 32 + (i - from) * 10, s.c_str(), os.theme.text);
    }
    os.button({a.x + 3, a.y + a.h - os.rh(), a.w - 6, os.rh() - 2}, p.kind == "component" ? "Install" : "Run", true);
  }
  void tap(System& os, Rect a, int x, int y) override {
    int r;
    if (live) { os.runNative(p.code, a, MOF_TAP, x - a.x, y - a.y, r); return; }
    if (y < a.y + a.h - os.rh() - 2) return;
    if (!archMatches(p, os.hal.arch())) log.push_back("wrong arch: " + p.arch);
    else if (p.type == "sh") shellExec(os, p.code, log);
    else if (p.type != "native") log.push_back("type not supported: " + p.type);
    else if (p.kind == "component") {
      if (os.runNative(p.code, Rect{0, 0, 0, 0}, MOF_BOOT, 0, 0, r) && os.addComponent(file)) log.push_back("installed");
      else log.push_back("needs real rp2040");
    } else if (os.runNative(p.code, a, MOF_BOOT, 0, 0, r)) live = true;
    else log.push_back("needs real rp2040");
  }
};

// ---------- Медиа: список, звук и картинки в одной программе ----------
struct Player : App {
  std::string file;
  Wav w = Wav();
  bool picture = false;
  const char* note = "";
  int page = 0;
  APP_INFO("player", "Media", rgb(244, 63, 94), 0x0C, 0x0E, 0x0B, 0x08, 0x38, 0x78, 0x30, 0)
  const Shape* shapes(int& n) const override { static const Shape s[] = {{6,3,2,9,0,0},{8,3,4,2,1,0},{3,9,5,4,4,0}}; n = 3; return s; }
  int ram() const override { return 20; }
  void reset() override { file.clear(); page = 0; picture = false; }
  static std::vector<std::string> media(System& os) {
    std::vector<std::string> all = os.hal.list(), v;
    for (size_t i = 0; i < all.size(); i++)
      if (all[i].find('~') == std::string::npos && (isImage(all[i]) || isSound(all[i]))) v.push_back(all[i]);
    return v;
  }
  bool openFile(System& os, const std::string& f) override {
    if (isImage(f)) {
      if (!probeImage(os.hal, f)) return false;
      picture = true;
    } else {
      Wav q;
      if (isSound(f) && isSynthFile(f)) {  // MM / MIDI: проверяем файл и узнаём длину
        const char* e = nullptr;
        Source* s = openSynth(os.hal, f, e);
        if (!s) { os.say(e ? e : "Bad file"); return false; }
        q = Wav();
        q.rate = s->rate();
        q.frames = s->length();
        q.bits = 200;
        delete s;
      } else if (!isSound(f) || !parseWav(os.hal, f, q)) return false;
      w = q;
      picture = false;
    }
    file = f;
    note = "";
    seek = 0;
    return true;
  }
  static std::string title(const std::string& f) {
    size_t p = lastOf(f, '>');
    return p == std::string::npos ? f : f.substr(p + 1);
  }
  static Rect controls(System& os, Rect a) { return {a.x, a.y + a.h - os.rh() - 2, a.w, os.rh() + 2}; }
  static Rect volume(System& os, Rect a) { return {a.x + 3, a.y + a.h - 2 * os.rh() - 3, a.w - 6, os.rh() - 2}; }
  static Rect seekBar(System& os, Rect a) { return {a.x + 3, a.y + a.h - 3 * os.rh() - 4, a.w - 6, os.rh() - 2}; }
  int seek = 0;  // с какого места начать, проценты
  int slot = -1;  // канал музыки MM/MIDI, который запустила эта программа
  void seekLabel(char* b, size_t n) const {
    int t = w.rate ? int(uint64_t(w.frames) * seek / 100 / w.rate) : 0;
    snprintf(b, n, "Start %d:%02d", t / 60, t % 60);
  }
  void draw(System& os, Rect a) override {
    if (file.empty()) {
      std::vector<std::string> v = media(os);
      int n = a.h / os.rh() - 1;
      if (page * n >= (int)v.size()) page = 0;
      if (v.empty()) { os.row(a, 0, "No music or pictures"); os.row(a, 1, "Copy: wav mzf mm mid png jpg bmp"); return; }
      for (int i = 0; i < n && page * n + i < (int)v.size(); i++) {
        const std::string& f = v[page * n + i];
        os.row(a, i, title(f).c_str(), isImage(f) ? "pic" : "play");
      }
      if ((int)v.size() > n) os.row(a, n, "Next page", ">");
      return;
    }
    Rect c = controls(os, a);
    const char* label[4] = {"<", picture ? "Wallpaper" : slot >= 0 && os.hal.streaming(slot) ? "Stop" : "Play", ">", "List"};
    if (picture) {
      Rect view = {a.x, a.y, a.w, a.h - c.h};
      os.hal.fill(view, 0, 0);
      const char* e = drawImage(os.hal, file, view);
      if (e) os.hal.text(a.x + 4, a.y + 4, e, WHITE);
    } else {
      int top = seekBar(os, a).y - a.y;
      int size = top - 40;
      if (size > 80) size = 80;
      if (size >= 20) os.icon({a.x + (a.w - size) / 2, a.y + 4, size, size}, *this);
      else size = 0;
      std::string t = textCut(title(file), a.w / 6);
      os.hal.text(a.x + (a.w - textLen(t) * 6) / 2, a.y + size + 9, t.c_str(), os.theme.text);
      char b[48];
      int sec = w.rate ? int((w.frames + w.rate - 1) / w.rate) : 0;
      if (w.bits == 200) snprintf(b, sizeof b, "%d:%02d  %d Hz  synth", sec / 60, sec % 60, w.rate);
      else snprintf(b, sizeof b, "%d:%02d  %d Hz  %s%d bit", sec / 60, sec % 60, w.rate, w.bits == 100 ? "MZF " : "", w.bits == 100 ? w.channels : w.bits);
      std::string d = textCut(note[0] ? note : b, a.w / 6);
      os.hal.text(a.x + (a.w - textLen(d) * 6) / 2, a.y + size + 22, d.c_str(), os.theme.muted);
      char sl[24];
      seekLabel(sl, sizeof sl);
      os.slider(seekBar(os, a), sl, seek);
      os.slider(volume(os, a), "Volume", os.speaker.volume);
    }
    for (int i = 0; i < 4; i++) os.button(System::cell(c, 4, 1, i), label[i], i == 1);
  }
  void step(System& os, int d) {
    std::vector<std::string> v = media(os);
    int n = v.size(), at = 0;
    for (int i = 0; i < n; i++)
      if (v[i] == file) at = i;
    for (int k = 1; k <= n; k++) {
      const std::string f = v[((at + d * k) % n + n) % n];
      if (isImage(f) == picture && openFile(os, f)) return;
    }
  }
  void tap(System& os, Rect a, int x, int y) override {
    if (file.empty()) {
      std::vector<std::string> v = media(os);
      int n = a.h / os.rh() - 1, r = os.rowAt(a, y);
      if (r == n && (int)v.size() > n) page++;
      else if (r >= 0 && r < n && page * n + r < (int)v.size()) openFile(os, v[page * n + r]);
      return;
    }
    if (!picture && volume(os, a).has(x, y)) {
      os.speaker.volume = System::sliderValue(volume(os, a), x);
      os.dirty = true;
      return;
    }
    if (!picture && seekBar(os, a).has(x, y)) {
      seek = System::sliderValue(seekBar(os, a), x);
      if (seek > 99) seek = 99;
      return;
    }
    int k = System::cellAt(controls(os, a), 4, 1, x, y);
    if (k == 0) step(os, -1);
    if (k == 2) step(os, 1);
    if (k == 3) file.clear();
    if (k == 1 && picture) { os.setWallpaper(file); os.say("Wallpaper set"); }
    else if (k == 1 && slot >= 0 && os.hal.streaming(slot)) { os.hal.streamStop(slot); note = "Stopped"; }
    else if (k == 1 && w.bits == 200) {
      const char* e = nullptr;
      if (!os.audio()) note = "Sound is off";
      else if (!os.speaker.enabled || !os.speaker.volume) note = "Speaker is muted";
      else if (Source* s = openSynth(os.hal, file, e)) {
        s->seek(seek);
        slot = os.hal.streamStart(s, os.speaker.kind, os.speaker.volume, os.speaker.boost, os.speaker.bits, os.speaker.loop);
        note = slot >= 0 ? "Playing in background" : "No free channel or cannot play";
      } else note = e ? e : "Bad file";
    }
    else if (k == 1) {
      if (!os.audio()) note = "Sound is off";
      else if (!os.speaker.enabled || !os.speaker.volume) note = "Speaker is muted";
      else if (os.hal.canStream()) {
        Source* s = openWavStream(os.hal, file, w, {os.speaker.kind, os.speaker.volume, os.speaker.bits, os.speaker.buffer, os.speaker.boost, os.speaker.loop, seek});
        slot = s ? os.hal.streamStart(s, os.speaker.kind, os.speaker.volume, os.speaker.boost, os.speaker.bits, false) : -1;
        note = slot >= 0 ? "Playing in background" : "No free channel or memory";
      }
      else note = playWav(os.hal, file, w, {os.speaker.kind, os.speaker.volume, os.speaker.bits, os.speaker.buffer, os.speaker.boost, os.speaker.loop, seek}) ? "Done. Hold screen to stop" : "Cannot play here";
    }
  }
  bool drag(System& os, Rect a, int x, int y) override {
    if (!file.empty() && !picture && seekBar(os, a).has(x, y)) {
      seek = System::sliderValue(seekBar(os, a), x);
      if (seek > 99) seek = 99;
      char sl[24];
      seekLabel(sl, sizeof sl);
      os.slider(seekBar(os, a), sl, seek);
      return false;
    }
    if (file.empty() || picture || !volume(os, a).has(x, y)) return false;
    os.speaker.volume = System::sliderValue(volume(os, a), x);
    os.dirty = true;
    os.slider(volume(os, a), "Volume", os.speaker.volume);
    return false;
  }
};

// ---------- Микробраузер: базовый HTML и немного CSS; файлы и, где есть Wi-Fi, http ----------
static bool isPage(const std::string& f) {
  std::string l = lower(f);
  return ends(l, ".htm") || ends(l, ".html");
}
struct Browser : App {
  APP_INFO("browser", "Browser", rgb(14, 165, 233), 0x3C, 0x5A, 0x99, 0xFF, 0x99, 0x5A, 0x3C, 0)
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,3,10,10,10,0},{4,7,8,2,0,1},{7,4,2,8,0,1}}; n = 3; return s; }
  int ram() const override { return 40; }
  static constexpr size_t LIMIT = 24 * 1024;
  struct Style { std::string sel; int color, bg, center, hidden; };
  struct Piece { std::string text; int color, bg, link, center, bold; };
  struct Line { std::vector<Piece> p; };
  std::string url, source, title;
  std::vector<std::string> links, back;
  std::vector<Line> lines;
  std::vector<Style> css;
  int top = 0, cols = 0, pageBg = -1;
  void reset() override { url.clear(); source.clear(); title.clear(); links.clear(); back.clear(); lines.clear(); css.clear(); top = cols = 0; pageBg = -1; }
  static const char* home() {
    return "<title>Home</title><style>h1{color:#7c3aed} .note{color:gray}</style>"
           "<h1>Pi microOS Web</h1><p>Open an <b>.html</b> file from Files, or type an address.</p>"
           "<ul><li><a href=\"about:help\">What works</a></li></ul><p class=\"note\">http needs a board with Wi-Fi.</p>";
  }
  static const char* help() {
    return "<title>Help</title><h2>What works</h2><ul><li>headings, p, br, hr, lists, pre, center</li>"
           "<li>links, alt text of images</li><li>CSS: color, background, text-align, display:none</li></ul>"
           "<p>JavaScript and https are not supported yet.</p><a href=\"about:home\">Home</a>";
  }
  static int colorOf(std::string v) {
    v = lower(v);
    if (v.empty()) return -1;
    if (v[0] == '#') {
      long n = 0;
      for (size_t i = 1; i < v.size(); i++) n = n * 16 + (v[i] >= 'a' ? (v[i] - 'a' + 10) & 15 : (v[i] - '0') & 15);
      if (v.size() == 4) return rgb(int(n >> 8 & 15) * 17, int(n >> 4 & 15) * 17, int(n & 15) * 17);
      return v.size() >= 7 ? rgb(int(n >> 16 & 255), int(n >> 8 & 255), int(n & 255)) : -1;
    }
    const char* name[9] = {"black", "white", "red", "green", "blue", "yellow", "gray", "orange", "purple"};
    const uint16_t val[9] = {rgb(0, 0, 0), rgb(255, 255, 255), rgb(220, 38, 38), rgb(22, 163, 74), rgb(37, 99, 235), rgb(234, 179, 8), rgb(107, 114, 128), rgb(234, 88, 12), rgb(124, 58, 237)};
    for (int i = 0; i < 9; i++)
      if (v == name[i]) return val[i];
    return -1;
  }
  static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
  }
  static Style rules(const std::string& sel, const std::string& body) {
    Style s = {sel, -1, -1, 0, 0};
    size_t p = 0;
    while (p < body.size()) {
      size_t e = body.find(';', p);
      if (e == std::string::npos) e = body.size();
      std::string one = body.substr(p, e - p);
      size_t c = one.find(':');
      if (c != std::string::npos) {
        std::string k = lower(trim(one.substr(0, c))), v = lower(trim(one.substr(c + 1)));
        if (k == "color") s.color = colorOf(v);
        if (k == "background" || k == "background-color") s.bg = colorOf(v);
        if (k == "text-align") s.center = v == "center";
        if (k == "display") s.hidden = v == "none";
      }
      p = e + 1;
    }
    return s;
  }
  void sheet(const std::string& s) {
    size_t p = 0;
    while (p < s.size() && css.size() < 40) {
      size_t o = s.find('{', p);
      if (o == std::string::npos) break;
      size_t c = s.find('}', o);
      if (c == std::string::npos) break;
      std::string names = s.substr(p, o - p) + ",";
      size_t a = 0, b;
      while ((b = names.find(',', a)) != std::string::npos) {
        std::string n = lower(trim(names.substr(a, b - a)));
        if (!n.empty()) css.push_back(rules(n, s.substr(o + 1, c - o - 1)));
        a = b + 1;
      }
      p = c + 1;
    }
  }
  static std::string attr(const std::string& tag, const char* name) {
    std::string l = lower(tag), key = std::string(name) + "=";
    size_t p = 0;
    while ((p = l.find(key, p)) != std::string::npos && p && l[p - 1] != ' ' && l[p - 1] != '\n') p++;
    if (p == std::string::npos) return "";
    p += key.size();
    if (p >= tag.size()) return "";
    char q = tag[p];
    if (q == '"' || q == '\'') {
      size_t e = tag.find(q, p + 1);
      return e == std::string::npos ? "" : tag.substr(p + 1, e - p - 1);
    }
    size_t e = tag.find_first_of(" \n", p);
    return tag.substr(p, e == std::string::npos ? std::string::npos : e - p);
  }

  struct Open { std::string name; Style s; int link, bold, pre; };
  void newline(bool blank = false) {
    if (lines.size() >= 600) return;
    if (!lines.empty() && !lines.back().p.empty()) lines.push_back(Line());
    if (blank && lines.size() > 1 && !lines[lines.size() - 2].p.empty()) lines.push_back(Line());
  }
  static int width(const Line& l) {
    int n = 0;
    for (size_t i = 0; i < l.p.size(); i++) n += textLen(l.p[i].text);
    return n;
  }
  void word(std::string w, bool space, const Open& o) {
    if (lines.empty()) lines.push_back(Line());
    if (lines.size() >= 600) return;
    while (!w.empty()) {
      int used = width(lines.back()), need = textLen(w) + (space && used ? 1 : 0);
      if (used && used + need > cols) { lines.push_back(Line()); continue; }
      std::string t = space && used ? " " + w : w;
      std::string fit = textCut(t, cols - used);
      Piece p = {fit, o.s.color, o.s.bg, o.link, o.s.center, o.bold};
      lines.back().p.push_back(p);
      w = t.substr(fit.size());
      space = false;
      if (!w.empty()) lines.push_back(Line());
    }
  }
  static std::string entity(const std::string& s) {
    if (s == "lt") return "<";
    if (s == "gt") return ">";
    if (s == "amp") return "&";
    if (s == "quot") return "\"";
    if (s == "nbsp") return " ";
    if (s == "copy") return "(c)";
    return "";
  }
  void layout(int columns) {
    cols = columns < 8 ? 8 : columns;
    lines.clear(); links.clear(); css.clear(); title.clear();
    pageBg = -1;
    std::vector<Open> stack;
    Open base = {"", {"", -1, -1, 0, 0}, -1, 0, 0};
    stack.push_back(base);
    std::string w;
    bool space = false;
    const std::string& s = source;
    auto flush = [&]() {
      if (!w.empty() && !stack.back().s.hidden) { word(w, space, stack.back()); space = false; }
      w.clear();
    };
    for (size_t i = 0; i < s.size();) {
      char c = s[i];
      if (c == '<') {
        flush();
        if (s.compare(i, 4, "<!--") == 0) {
          size_t e = s.find("-->", i + 4);
          i = e == std::string::npos ? s.size() : e + 3;
          continue;
        }
        size_t e = s.find('>', i);
        if (e == std::string::npos) break;
        std::string tag = s.substr(i + 1, e - i - 1);
        i = e + 1;
        bool end = !tag.empty() && tag[0] == '/';
        size_t n = end ? 1 : 0;
        std::string name;
        while (n < tag.size() && tag[n] != ' ' && tag[n] != '\n' && tag[n] != '/') name += tag[n++];
        name = lower(name);
        if (!end && (name == "style" || name == "script" || name == "title")) {
          std::string close = "</" + name;
          size_t q = i;
          while (q < s.size() && lower(s.substr(q, close.size())) != close) q++;
          std::string inner = s.substr(i, q - i);
          if (name == "style") sheet(inner);
          if (name == "title") title = trim(inner);
          size_t g = s.find('>', q);
          i = g == std::string::npos ? s.size() : g + 1;
          continue;
        }
        bool head = name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6';
        bool block = head || name == "p" || name == "div" || name == "ul" || name == "ol" || name == "table" || name == "pre" || name == "center";
        if (block || name == "tr" || name == "li") { newline(head || name == "p"); space = false; }
        if (name == "br") { if (lines.empty()) lines.push_back(Line()); lines.push_back(Line()); space = false; continue; }
        if (name == "hr") { newline(); word(std::string(cols, '-'), false, stack.back()); newline(); continue; }
        if (name == "img") { std::string alt = attr(tag, "alt"); word("[" + (alt.empty() ? std::string("img") : alt) + "]", true, stack.back()); continue; }
        if (name == "meta" || name == "link" || name == "input" || name[0] == '!') continue;
        if (end) {
          for (size_t k = stack.size(); k > 1; k--)
            if (stack[k - 1].name == name) { while (stack.size() >= k) stack.pop_back(); break; }
          continue;
        }
        Open o = stack.back();
        o.name = name;
        std::string cls = lower(attr(tag, "class")), id = lower(attr(tag, "id"));
        if (head) { o.bold = 1; }
        if (name == "b" || name == "strong") o.bold = 1;
        if (name == "center") o.s.center = 1;
        if (name == "pre") o.pre = 1;
        for (int pass = 0; pass < 4; pass++) {  // тег, .класс, #id, style=""
          Style own = {"", -1, -1, 0, 0};
          if (pass == 3) own = rules("", attr(tag, "style"));
          for (size_t k = 0; k <= css.size(); k++) {
            Style x = own;
            if (pass < 3) {
              if (k == css.size()) break;
              std::string want = pass == 0 ? name : pass == 1 ? "." + cls : "#" + id;
              if (css[k].sel != want) continue;
              x = css[k];
            }
            if (x.color >= 0) o.s.color = x.color;
            if (x.bg >= 0) { if (name == "body") pageBg = x.bg; else o.s.bg = x.bg; }
            o.s.center |= x.center;
            o.s.hidden |= x.hidden;
            if (pass == 3) break;
          }
        }
        if (name == "body") { int b = colorOf(attr(tag, "bgcolor")), t = colorOf(attr(tag, "text")); if (b >= 0) pageBg = b; if (t >= 0) o.s.color = t; }
        if (name == "a") {
          std::string href = attr(tag, "href");
          if (!href.empty() && links.size() < 100) { o.link = links.size(); links.push_back(href); }
        }
        if (stack.size() < 32) stack.push_back(o);
        if (name == "li") word("*", false, o), space = true;
        continue;
      }
      if (c == '&') {
        size_t e = s.find(';', i);
        if (e != std::string::npos && e - i < 8) {
          std::string r = entity(s.substr(i + 1, e - i - 1));
          if (!r.empty()) { w += r; i = e + 1; continue; }
        }
      }
      if (stack.back().pre && c == '\n') { flush(); if (lines.empty()) lines.push_back(Line()); lines.push_back(Line()); space = false; i++; continue; }
      if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
        flush();
        if (stack.back().pre) word(" ", false, stack.back());
        else space = true;
        i++;
        continue;
      }
      w += c;
      i++;
    }
    flush();
  }
  bool load(System& os, const std::string& to) {
    std::string d;
    if (to == "about:home") d = home();
    else if (to == "about:help") d = help();
    else if (to.compare(0, 7, "http://") == 0) {
      if (!os.hal.httpGet(to, d)) { os.say("Cannot load: check Wi-Fi"); return false; }
    } else if (to.find("://") != std::string::npos) { os.say("Only http is supported"); return false; }
    else if (!os.hal.read(to, d)) { os.say("Page not found"); return false; }
    if (d.size() > LIMIT) d.resize(LIMIT);
    url = to;
    source = d;
    top = cols = 0;
    return true;
  }
  void go(System& os, const std::string& to) {
    std::string was = url;
    if (load(os, to) && !was.empty() && back.size() < 16) back.push_back(was);
  }
  std::string resolve(const std::string& href) const {
    if (href.find(':') != std::string::npos && href.compare(0, 3, "sd:") != 0) return href;
    if (url.compare(0, 7, "http://") == 0) {
      size_t host = url.find('/', 7);
      if (href[0] == '/') return url.substr(0, host == std::string::npos ? url.size() : host) + href;
      return host == std::string::npos ? url + "/" + href : url.substr(0, lastOf(url, '/') + 1) + href;
    }
    size_t p = lastOf(url, '>');
    return p == std::string::npos ? href : url.substr(0, p + 1) + href;
  }
  bool openFile(System& os, const std::string& f) override {
    if (!isPage(f)) return false;
    back.clear();
    url.clear();
    return load(os, f);
  }
  static Rect controls(System& os, Rect a) { return {a.x, a.y + a.h - os.rh(), a.w, os.rh()}; }
  static int shownLines(System& os, Rect a) { return (a.h - os.rh() - 4) / 11; }
  void draw(System& os, Rect a) override {
    if (url.empty()) load(os, "about:home");
    if (cols != (a.w - 8) / 6) layout((a.w - 8) / 6);
    uint16_t bg = pageBg >= 0 ? uint16_t(pageBg) : WHITE;
    os.hal.fill(a, bg, 0);
    int fit = shownLines(os, a);
    for (int i = 0; i < fit && top + i < (int)lines.size(); i++) {
      const Line& l = lines[top + i];
      if (l.p.empty()) continue;
      int x = a.x + 4, y = a.y + 3 + i * 11;
      if (l.p[0].center) x = a.x + (a.w - width(l) * 6) / 2;
      for (size_t k = 0; k < l.p.size(); k++) {
        const Piece& p = l.p[k];
        int w = textLen(p.text) * 6;
        uint16_t fg = p.color >= 0 ? uint16_t(p.color) : p.link >= 0 ? rgb(37, 99, 235) : rgb(17, 24, 39);
        if (p.bg >= 0) os.hal.fill({x, y - 1, w, 11}, uint16_t(p.bg), 0);
        os.hal.text(x, y, p.text.c_str(), fg);
        if (p.bold) os.hal.text(x + 1, y, p.text.c_str(), fg);
        if (p.link >= 0) os.hal.fill({x, y + 9, w, 1}, fg, 0);
        x += w;
      }
    }
    const char* label[4] = {"Back", "Go", "Up", "Down"};
    for (int i = 0; i < 4; i++) os.button(System::cell(controls(os, a), 4, 1, i), label[i]);
  }
  void tap(System& os, Rect a, int x, int y) override {
    int k = System::cellAt(controls(os, a), 4, 1, x, y), fit = shownLines(os, a);
    if (k == 0 && !back.empty()) {
      std::string to = back.back();
      back.pop_back();
      load(os, to);
    }
    if (k == 1) os.ask(*this, "Address or file", url.compare(0, 6, "about:") ? url : "http://");
    if (k == 2) top = top > fit - 1 ? top - (fit - 1) : 0;
    if (k == 3 && top + fit < (int)lines.size()) top += fit - 1;
    if (k >= 0 || y < a.y + 3) return;
    int i = top + (y - a.y - 3) / 11;
    if (i >= (int)lines.size() || lines[i].p.empty()) return;
    int at = a.x + 4;
    if (lines[i].p[0].center) at = a.x + (a.w - width(lines[i]) * 6) / 2;
    for (size_t n = 0; n < lines[i].p.size(); n++) {
      int w = textLen(lines[i].p[n].text) * 6, link = lines[i].p[n].link;
      if (x >= at && x < at + w && link >= 0 && link < (int)links.size()) { go(os, resolve(links[link])); return; }
      at += w;
    }
  }
  void input(System& os, const std::string& s) override {
    if (!s.empty()) go(os, s);
  }
};

// ---------- Файлы ----------
struct Files : App {
  APP_INFO("files", "Files", rgb(59, 130, 246), 0, 0x70, 0x7E, 0x42, 0x42, 0x42, 0x7E, 0)
  int ram() const override { return 20; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{2,4,6,3,2,0},{2,5,12,8,2,0},{3,8,10,1,0,1}}; n = 3; return s; }
  bool safe() const override { return true; }
  Notes& notes;
  Shell& shell;
  // Папки: префикс имени "папка>", пустая папка хранится как файл "папка>"
  enum View { LIST, PLUS, CONTEXT, WITH };
  View view = LIST;
  std::string dir, sel, info;
  std::vector<std::string> marked;
  bool selecting = false;
  int page = 0, mode = 0;  // mode: 0 файл, 1 скрипт, 2 имя, 3 папка
  Files(Notes& n, Shell& s) : notes(n), shell(s) {}
  void reset() override { view = LIST; dir.clear(); filter.clear(); sel.clear(); marked.clear(); selecting = false; page = 0; }
  static bool isDir(const std::string& n) { return !n.empty() && n[n.size() - 1] == '>'; }
  // Диски: корень флеш-памяти "" и корень карты "sd:"
  bool onCard() const { return dir.substr(0, 3) == "sd:"; }
  bool atRoot() const { return dir.empty() || dir == "sd:"; }
  void switchDisk(System& os) {
    if (!onCard() && !os.sd) { note = true; return; }
    dir = onCard() ? "" : "sd:";
    filter.clear();
    page = 0;
    marked.clear();
    selecting = false;
  }
  bool note = false;
  std::string filter;  // поиск в текущей папке
  std::vector<std::string> entries(System& os) {
    std::vector<std::string> all = os.hal.list(), v;
    for (size_t i = 0; i < all.size(); i++) {
      const std::string& f = all[i];
      if (f.find('~') != std::string::npos || f.size() <= dir.size() || f.substr(0, dir.size()) != dir) continue;
      if (dir.empty() && f.substr(0, 3) == "sd:") continue;  // карта показывается отдельным диском
      size_t p = f.find('>', dir.size());
      std::string e = p == std::string::npos ? f.substr(dir.size()) : f.substr(dir.size(), p - dir.size() + 1);
      bool known = false;
      for (size_t k = 0; k < v.size(); k++) known = known || v[k] == e;
      if (!filter.empty() && e.find(filter) == std::string::npos) continue;
      if (!known) v.push_back(e);
    }
    return v;
  }
  int markIndex(const std::string& f) {
    for (size_t i = 0; i < marked.size(); i++)
      if (marked[i] == f) return i;
    return -1;
  }
  // Удаляет файл или папку со всем содержимым
  static void erase(System& os, const std::string& f) {
    if (!isDir(f)) { os.hal.remove(f); return; }
    std::vector<std::string> all = os.hal.list();
    for (size_t i = all.size(); i > 0; i--)
      if (all[i - 1].substr(0, f.size()) == f) os.hal.remove(all[i - 1]);
    os.hal.remove(f);
  }
  static int perPage(System& os, Rect a) { return a.h / os.rh() - 2; }
  static Rect grid(System& os, Rect a) { return {a.x, a.y + os.rh(), a.w, a.h - os.rh()}; }
  // Программы для "Открыть как": первые suggested() подходят по типу
  static int apps(const std::string& f, const char** id) {
    int n = 0, good = 1;
    if (isImage(f)) { id[n++] = "player"; }
    else if (isSound(f)) { id[n++] = "player"; }
    else if (isPage(f)) { id[n++] = "browser"; id[n++] = "notes"; good = 2; }
    else if (ends(f, ".sh")) { id[n++] = "shell"; id[n++] = "notes"; good = 2; }
    else if (ends(f, ".mof")) { id[n++] = "package"; id[n++] = "notes"; good = 2; }
    else if (ends(f, ".pic")) { id[n++] = "paint"; id[n++] = "notes"; }
    else id[n++] = "notes";
    const char* rest[3] = {"shell", "paint", "package"};
    for (int i = 0; i < 3; i++) {
      bool used = false;
      for (int k = 0; k < n; k++) used = used || std::string(id[k]) == rest[i];
      if (!used) id[n++] = rest[i];
    }
    return good;
  }
  void openWith(System& os, const std::string& f, const std::string& app) {
    std::string d;
    view = LIST;
    if (app == "package") { if (!os.openPackage(f)) info = "not a package"; }
    else if (app == "shell") {
      os.run(app);
      shellExec(os, "sh " + f, shell.log);
    } else if (app == "player" || app == "browser") {
      if (!os.openPackage(f)) info = "unsupported file";
    } else if (app == "paint") {
      if (!os.openPicture(f)) info = "not a picture";
    } else if (os.hal.read(f, d)) {
      notes.open(f);
      os.run(app);
    }
  }
  void draw(System& os, Rect a) override {
    if (view == PLUS) {
      const char* t[4] = {"New text file", "New script .sh", "New folder", "< Back"};
      for (int i = 0; i < 4; i++) os.row(a, i, t[i]);
    } else if (view == CONTEXT) {
      os.row(a, 0, sel.c_str(), info.c_str());
      const char* t[8] = {"Open", "Open with", "Rename", "Copy", "Delete", "Info", os.sd ? "SD/Flash" : "-", "< Back"};
      for (int i = 0; i < 8; i++) os.button(System::cell(grid(os, a), 2, 4, i), t[i], i == 0);
    } else if (view == WITH) {
      const char* id[8];
      int good = apps(sel, id);
      os.row(a, 0, "Open with:", "<");
      for (int i = 0; i < 4; i++) os.row(a, i + 1, id[i], i < good ? "best" : "other", i < good);
    } else {
      if (onCard() && !os.sd) { dir.clear(); page = 0; }  // карту извлекли
      std::string head = onCard() ? "SD:/" + dir.substr(3) : "FL:/" + dir;
      os.row(a, 0, note ? "No SD" : head.c_str());
      Rect top{a.x + a.w - 84, a.y + 2, 82, os.rh() - 4};
      os.button(System::cell(top, 2, 1, 0), selecting ? "Done" : "Mark", selecting);
      os.button(System::cell(top, 2, 1, 1), selecting ? "Del" : "+", true);
      std::vector<std::string> f = entries(os);
      int n = perPage(os, a);
      if (page * n >= (int)f.size()) page = 0;
      for (int i = 0; i < n && page * n + i < (int)f.size(); i++) {
        const std::string& e = f[page * n + i];
        bool m = markIndex(dir + e) >= 0;
        os.row(a, i + 1, e.c_str(), selecting ? (m ? "x" : " ") : isDir(e) ? "dir" : "", m);
      }
      Rect low{a.x, a.y + (n + 1) * os.rh(), a.w, os.rh()};
      os.button(System::cell(low, 4, 1, 0), !atRoot() ? "Up" : onCard() ? "SD" : "Flash", atRoot());
      os.button(System::cell(low, 4, 1, 1), "^");
      os.button(System::cell(low, 4, 1, 2), "v");
      os.button(System::cell(low, 4, 1, 3), filter.empty() ? "Find" : "Clear", !filter.empty());
    }
  }
  void tap(System& os, Rect a, int x, int y) override {
    int r = os.rowAt(a, y);
    if (view == PLUS) {
      if (r >= 0 && r < 3) {
        mode = r == 2 ? 3 : r;
        os.ask(*this, r == 2 ? "Folder name" : "File name", r == 0 ? "file.txt" : r == 1 ? "script.sh" : "folder");
      }
      view = LIST;
    } else if (view == CONTEXT) {
      int i = System::cellAt(grid(os, a), 2, 4, x, y);
      if (i < 0) return;
      info.clear();
      std::string d, tmp;
      if (i == 0) {
        const char* id[8];
        apps(sel, id);
        openWith(os, sel, id[0]);
      } else if (i == 1) view = WITH;
      else if (i == 2) { mode = 2; os.ask(*this, "Rename to", sel.substr(dir.size())); }
      else if (i == 3 && os.hal.read(sel, d)) {
        std::string to = dir + "copy_" + sel.substr(dir.size());
        if (!os.hal.read(to, tmp) && os.hal.write(to, d)) view = LIST;
        else info = "failed";
      } else if (i == 4) { erase(os, sel); view = LIST; }
      else if (i == 5 && os.hal.read(sel, d)) {
        char b[16];
        snprintf(b, sizeof b, "%dB", int(d.size()));
        info = b;
      } else if (i == 6 && os.sd) {
        std::string to = sel.substr(0, 3) == "sd:" ? sel.substr(3) : "sd:" + sel;
        if (!os.hal.read(to, tmp) && os.hal.read(sel, d) && os.hal.write(to, d)) { os.hal.remove(sel); view = LIST; }
        else info = "failed";
      } else if (i == 7) view = LIST;
    } else if (view == WITH) {
      const char* id[8];
      apps(sel, id);
      if (r == 0) view = CONTEXT;
      else if (r >= 1 && r <= 4) openWith(os, sel, id[r - 1]);
    } else {
      int n = perPage(os, a);
      note = false;
      if (r == 0) {
        Rect top{a.x + a.w - 84, a.y + 2, 82, os.rh() - 4};
        if (x >= top.x + 41) {
          if (!selecting) view = PLUS;
          else {
            for (size_t i = 0; i < marked.size(); i++) erase(os, marked[i]);
            marked.clear();
            selecting = false;
          }
        } else if (x >= top.x) { selecting = !selecting; marked.clear(); }
      } else if (r == n + 1) {
        int b = System::cellAt({a.x, a.y + (n + 1) * os.rh(), a.w, os.rh()}, 4, 1, x, y);
        if (b < 0) b = x < a.x + a.w / 4 ? 0 : -1;
        int total = entries(os).size(), pages = total ? (total + n - 1) / n : 1;
        if (b == 1) page = (page + pages - 1) % pages;
        if (b == 2) page = (page + 1) % pages;
        if (b == 3) {
          if (filter.empty()) { mode = 4; os.ask(*this, "Search", ""); }
          else { filter.clear(); page = 0; }
        }
        if (b == 0 && atRoot()) switchDisk(os);
        else if (b == 0) {
          size_t p = dir.rfind('>');
          std::string cut = dir.substr(0, p);
          size_t q = cut.rfind('>');
          dir = q != std::string::npos ? cut.substr(0, q + 1) : onCard() ? std::string("sd:") : std::string();
          page = 0;
          filter.clear();
          marked.clear();
        }
      } else if (r >= 1) {
        std::vector<std::string> f = entries(os);
        int i = page * n + r - 1;
        if (i >= (int)f.size()) return;
        std::string full = dir + f[i];
        if (selecting) {
          int m = markIndex(full);
          if (m < 0) marked.push_back(full);
          else marked.erase(marked.begin() + m);
        } else if (isDir(full)) { dir = full; page = 0; filter.clear(); }
        else { sel = full; info.clear(); view = CONTEXT; }
      }
    }
  }
  void input(System& os, const std::string& s) override {
    if (mode == 4) { filter = s; page = 0; return; }
    std::string d, tmp, to = dir + s;
    if (s.empty() || s.find('>') != std::string::npos || s.find('~') != std::string::npos || s.find(':') != std::string::npos) return;
    if (mode == 3) { os.hal.write(to + ">", ""); return; }
    if (os.hal.read(to, tmp)) return;  // не перезаписываем
    if (mode == 2) {
      if (os.hal.read(sel, d) && os.hal.write(to, d)) { os.hal.remove(sel); sel = to; }
    } else {
      os.hal.write(to, mode == 1 ? "echo hello\nls\n" : "");
    }
  }
};

// ---------- Настройки ----------
struct Settings : App {
  APP_INFO("settings", "Settings", rgb(100, 116, 139), 0x18, 0x5A, 0x3C, 0xE7, 0xE7, 0x3C, 0x5A, 0x18)
  int ram() const override { return 8; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,4,10,1,2,0},{3,8,10,1,2,0},{3,12,10,1,2,0},{9,3,3,3,3,0},{4,7,3,3,3,0},{8,11,3,3,3,0}}; n = 6; return s; }
  bool safe() const override { return true; }
  // 0 корень, 1 экран, 2 звук, 3 программы, 4 об устройстве
  int sec = 0, page = 0;
  void reset() override { sec = page = 0; }
  bool scrollable() const override { return sec >= 4; }  // About, Computer, Power, Network
  int scrollKey() const override { return sec; }
  static int perPage(System& os, Rect a) { return a.h / os.rh() - 2; }
  static std::vector<std::string> packagesOf(System& os) {
    std::vector<std::string> all = os.hal.list(), v;
    for (size_t i = 0; i < all.size(); i++)
      if (ends(all[i], ".mof")) v.push_back(all[i]);
    return v;
  }
  void draw(System& os, Rect a) override {
    char b[24];
    if (sec == 0) {
      const char* t[8] = {"Display", "Sound", "Apps", "Components", "Power", "About", "Computer", "Network"};
      for (int i = 0; i < 8; i++) os.button(System::cell(a, 2, 4, i), t[i]);
      return;
    }
    const char* head[8] = {"", "Display", "Sound", "Apps", "About", "Computer", "Power", "Network"};
    os.row(a, 0, head[sec], "< Back");
    if (sec == 1 || sec == 2) {
      int total = sec == 1 ? 9 : 8, n = pageSize(os, a, total);
      if (page * n >= total) page = 0;
      for (int r = 1, id = page * n; r <= n && id < total; r++, id++) item(os, a, r, id);
      if (total > n) {
        snprintf(b, sizeof b, "%d/%d >", page + 1, (total + n - 1) / n);
        os.row(a, n + 1, "More", b);
      }
    } else if (sec == 3) {
      std::vector<std::string> pk = packagesOf(os);
      int total = os.count() + pk.size(), n = perPage(os, a), r = 1;
      if (page * n >= total) page = 0;
      for (int i = page * n; i < total && r <= n; i++, r++) {
        if (i >= os.count()) os.row(a, r, pk[i - os.count()].c_str(), "delete");
        else if (os.app(i).hidden()) os.row(a, r, std::string(os.app(i).id()) == "package" ? "Package runner" : os.app(i).name(), "system");
        else os.row(a, r, os.app(i).name(), &os.app(i) == this ? "system" : os.hiddenMask >> i & 1 ? "hidden" : "shown");
      }
      os.row(a, n + 1, "Next page", ">");
    } else if (sec == 6) {
      drawPower(os, a);
    } else if (sec == 7) {
      os.row(a, 1, "Wi-Fi", os.hal.hasWifi() ? "yes" : "no radio");
      os.row(a, 2, "Bluetooth", os.hal.hasBluetooth() ? "not yet" : "no radio");
      os.field(os.line(a, 3), "Network", ssid.c_str());
      os.field(os.line(a, 4), "Password", pass.empty() ? "" : "****");
      os.row(a, 5, os.hal.wifiInfo().c_str(), "connect");
    } else if (sec == 5) {
      os.row(a, 1, "USB disk", "connect");
      os.row(a, 2, "Update (BOOTSEL)", "start");
      os.row(a, 3, "Clean temp files", "clean");
    } else {
      os.row(a, 1, MOF_NAME, "v" MOF_VERSION);
      os.row(a, 2, "Arch", os.hal.arch());
      snprintf(b, sizeof b, "%dx%d", os.hal.width(), os.hal.height());
      os.row(a, 3, "Screen", b);
      snprintf(b, sizeof b, "%d/%d KB", os.ramUsed(), System::RAM_KB);
      os.row(a, 4, "App RAM", b);
      if (os.hal.freeRam() >= 0) {
        snprintf(b, sizeof b, "%d KB", os.hal.freeRam());
        os.row(a, 5, "Free RAM", b);
      }
    }
  }
  int powerPage = 0, asking = 0;
  std::string ssid, pass;
  // Li-ion: 3.0 В = 0 %, 4.2 В = 100 %
  static int percent(int mv) { int p = (mv - 3000) * 100 / 1200; return p < 0 ? 0 : p > 100 ? 100 : p; }
  bool open[3] = {false, false, false};  // раскрытые блоки: Peaks, Clock, Limit
  Rect block(System& os, Rect a, int i, int rows) {  // i-й блок снизу вверх от строки y
    return {a.x, a.y + (1 + i) * os.rh(), a.w, rows * os.rh()};
  }
  void drawPower(System& os, Rect a) {
    int v = os.hal.supplyMv(), c = os.hal.currentMa(), t = os.hal.chipTemp(), m = os.hal.cpuMHz();
    char b[40];
    // 1. Заряд
    Rect top = os.line(a, 1);
    if (v < 0) { os.row(a, 1, "Battery", "no sensor"); }
    else {
      snprintf(b, sizeof b, "%d%%  %d.%02d V", percent(v), v / 1000, v % 1000 / 10);
      os.progress(top, percent(v));
      os.hal.text(top.x + 6, top.y + (top.h - 8) / 2, b, os.theme.text);
    }
    // 2. График: столбики, самый высокий = пик за окно
    int gh = os.compact() ? 28 : 46;
    Rect g = {a.x + 3, a.y + 2 * os.rh() + 2, a.w - 6, gh};
    os.hal.fill(g, os.theme.surface2, 5);
    int peak = 1;
    for (int i = 0; i < System::HIST; i++) if (os.hist[i] > peak) peak = os.hist[i];
    if (os.limitMa > 0 && c >= 0 && os.limitMa > peak) peak = os.limitMa;
    int bw = (g.w - 8) / System::HIST;
    if (bw < 1) bw = 1;
    for (int i = System::HIST - os.histN; i < System::HIST; i++) {
      int hh = int(long(os.hist[i]) * (gh - 6) / peak);
      if (hh < 1 && os.hist[i] > 0) hh = 1;
      os.hal.fill({g.x + 4 + i * bw, g.y + gh - 3 - hh, bw > 1 ? bw - 1 : 1, hh}, os.overLimit && i == System::HIST - 1 ? ACCENT : rgb(34, 197, 94), 0);
    }
    if (os.limitMa > 0 && c >= 0) os.hal.fill({g.x + 2, g.y + gh - 3 - int(long(os.limitMa) * (gh - 6) / peak), g.w - 4, 1}, rgb(239, 68, 68), 0);
    snprintf(b, sizeof b, c >= 0 ? "%d mA" : v >= 0 ? "%d mV" : "no data", c >= 0 ? peak : peak);
    os.hal.text(g.x + 6, g.y + 3, b, os.theme.muted);
    // 3. Строки статистики; нажатие раскрывает подробности
    int r = 2 + (gh + 3 + os.rh() - 1) / os.rh();
    if (c < 0) snprintf(b, sizeof b, "need INA219");
    else snprintf(b, sizeof b, "%d mA  %d mW", c, v >= 0 ? v * c / 1000 : 0);
    os.row(a, r++, "Now", b);
    os.row(a, r++, open[0] ? "Peaks  (tap to hide)" : "Peaks", open[0] ? "-" : ">");
    if (open[0]) {
      if (os.maMax < 0) snprintf(b, sizeof b, "-"); else snprintf(b, sizeof b, "%d mA", os.maMax);
      os.row(a, r++, " max current", b);
      snprintf(b, sizeof b, "%d mW", os.mwMax);
      os.row(a, r++, " max power", b);
      if (os.mvMin < 0) snprintf(b, sizeof b, "-"); else snprintf(b, sizeof b, "%d.%02d..%d.%02d V", os.mvMin / 1000, os.mvMin % 1000 / 10, os.mvMax / 1000, os.mvMax % 1000 / 10);
      os.row(a, r++, " voltage", b);
      snprintf(b, sizeof b, "%d.%d mAh", int(os.uAs / 3600), int(os.uAs * 10 / 3600 % 10));
      os.row(a, r++, " used since boot", b);
      os.row(a, r++, " reset peaks", "reset");
    }
    if (os.limitMa) snprintf(b, sizeof b, "%d mA", os.limitMa); else snprintf(b, sizeof b, "off");
    os.row(a, r++, "Current limit", b);
    if (t <= -1000) snprintf(b, sizeof b, "%s", m < 0 ? "fixed" : "");
    else snprintf(b, sizeof b, "%d C", t / 10);
    os.row(a, r++, "Chip temp", b);
    if (m < 0) snprintf(b, sizeof b, "fixed"); else snprintf(b, sizeof b, "%d MHz%s", m, os.mhz > 133 ? " OC" : "");
    os.row(a, r++, "CPU clock", b);
    rowsShown = r;
  }
  int rowsShown = 0;
  // Какая строка статистики под пальцем
  int powerRowAt(System& os, Rect a, int y) {
    int gh = os.compact() ? 28 : 46, r = os.rowAt(a, y), first = 2 + (gh + 3 + os.rh() - 1) / os.rh();
    int k = r - first;  // 0 Now, 1 Peaks, дальше подробности (4 строки + reset)
    if (k < 1) return -1;
    if (k == 1) return 1;
    if (open[0]) {
      if (k >= 2 && k <= 5) return -1;
      if (k == 6) return 2;
      k -= 5;
    }
    return k == 2 ? 3 : k == 4 ? 4 : -1;  // 3 лимит, 4 частота
  }
  static int powerFit(System& os, Rect a) {
    int fit = a.h / os.rh() - 1;
    return fit >= 6 ? 6 : fit > 2 ? fit - 1 : 1;
  }
  void powerRow(System& os, Rect a, int r, int id) {
    char b[32];
    int v = os.hal.supplyMv(), c = os.hal.currentMa(), t = os.hal.chipTemp(), m = os.hal.cpuMHz();
    if (id == 0) {
      if (v < 0) snprintf(b, sizeof b, "no data");
      else snprintf(b, sizeof b, "%d.%02d V", v / 1000, v % 1000 / 10);
      os.row(a, r, "Supply", b);
    }
    if (id == 1) {
      if (v < 0) snprintf(b, sizeof b, "-");
      else snprintf(b, sizeof b, "%d.%02d/%d.%02d", os.mvMin / 1000, os.mvMin % 1000 / 10, os.mvMax / 1000, os.mvMax % 1000 / 10);
      os.row(a, r, "Min/max V", b);
    }
    if (id == 2) {
      if (c < 0 || v < 0) snprintf(b, sizeof b, "need INA219");
      else snprintf(b, sizeof b, "%d mA %d mW", c, v * c / 1000);
      os.row(a, r, "Current", b);
    }
    if (id == 3) {
      if (os.maMax < 0) snprintf(b, sizeof b, "-");
      else snprintf(b, sizeof b, "%d mA", os.maMax);
      os.row(a, r, "Peak current", b);
    }
    if (id == 4) {
      if (t <= -1000) snprintf(b, sizeof b, "no data");
      else snprintf(b, sizeof b, "%d C", t / 10);
      os.row(a, r, "Chip temp", b);
    }
    if (id == 5) {
      if (m < 0) snprintf(b, sizeof b, "fixed");
      else snprintf(b, sizeof b, "%d MHz%s", m, os.mhz > 133 ? " OC" : "");
      os.row(a, r, "CPU clock", b);
    }
  }
  void tick(System& os, Rect a) override {
    if (sec == 6) draw(os, a);
  }
  void input(System& os, const std::string& s) override {
    if (asking) {
      (asking == 1 ? ssid : pass) = s;
      asking = 0;
      os.hal.write("~wifi", ssid + "\n" + pass);
      return;
    }
    int p = !s.empty() && s.size() < 3 && s.find_first_not_of("0123456789") == std::string::npos ? atoi(s.c_str()) : -1;
    if (p >= 0 && os.hal.backlightPin(p)) {
      os.blPin = p;
      os.hal.backlight(os.brightness);
      os.persist();
    } else os.say("This pin cannot be used");
  }
  static int pageSize(System& os, Rect a, int total) {
    int fit = a.h / os.rh() - 1;
    if (total <= fit) return total;
    return fit > 2 ? fit - 1 : 1;
  }
  // id: на экране 0 яркость..5 сон; в звуке 0 громкость..7 тон нажатия
  void item(System& os, Rect a, int r, int id) {
    char b[16];
    if (sec == 1) {
      if (id == 0) os.slider(os.line(a, r), "Light", os.brightness);
      if (id == 1) os.check(os.line(a, r), "Dark theme", !os.light);
      if (id == 2) os.check(os.line(a, r), "Portrait", os.portrait);
      const char* sc[3] = {"small", "normal", "large"};
      if (id == 3) os.row(a, r, "Scale", os.smallScreen() ? "fixed" : sc[os.uiScale % 3]);
      if (os.blPin < 0) snprintf(b, sizeof b, "auto");
      else snprintf(b, sizeof b, "%d", os.blPin);
      if (id == 4) os.field(os.line(a, r), "Light GPIO", b);
      if (os.sleepSec) snprintf(b, sizeof b, "%d s", os.sleepSec);
      else snprintf(b, sizeof b, "never");
      if (id == 5) os.row(a, r, "Sleep after", b);
      if (id == 6) os.check(os.line(a, r), "Gradient wall", os.gradient);
      if (id == 7) os.row(a, r, "Picture wall", os.wall.empty() ? "none" : Player::title(os.wall).c_str());
      if (id == 8) os.row(a, r, "Long pages", os.scrollMode ? "scroll" : "buttons");
    } else {
      if (id == 0) os.slider(os.line(a, r), "Volume", os.speaker.volume);
      if (id == 1) os.check(os.line(a, r), "Speaker on", os.speaker.enabled);
      if (os.speaker.bits) snprintf(b, sizeof b, "%d bit", os.speaker.bits);
      else snprintf(b, sizeof b, "auto");
      if (id == 2) os.row(a, r, "Output bits", b);
      snprintf(b, sizeof b, "%d KB", os.speaker.buffer);
      if (id == 3) os.row(a, r, "Buffer", b);
      snprintf(b, sizeof b, "%d%%", os.speaker.boost);
      if (id == 4) os.row(a, r, "Boost", b);
      if (id == 5) os.check(os.line(a, r), "Repeat song", os.speaker.loop);
      const char* len[4] = {"off", "short", "medium", "long"};
      if (id == 6) os.row(a, r, "Tap sound", len[os.click & 3]);
      snprintf(b, sizeof b, "%d Hz", os.tapHz);
      if (id == 7) os.row(a, r, "Tap tone", b);
    }
  }
  void change(System& os, Rect a, int r, int id, int x) {
    SpeakerComponent& s = os.speaker;
    if (sec == 1) {
      if (id == 0) os.setBrightness(System::sliderValue(os.line(a, r), x));
      if (id == 1) os.setLight(!os.light);
      if (id == 2) os.setRotation(!os.portrait);
      if (id == 3 && !os.smallScreen()) os.uiScale = (os.uiScale + 1) % 3;
      if (id == 4) os.ask(*this, "Backlight GPIO, then enter", "", true);
      if (id == 5) os.sleepSec = os.sleepSec == 0 ? 30 : os.sleepSec == 30 ? 60 : os.sleepSec == 60 ? 300 : 0;
      if (id == 6) os.gradient = !os.gradient;
      if (id == 8) os.scrollMode = !os.scrollMode;
      if (id == 7) {  // по кругу: нет, затем все картинки
        std::vector<std::string> v = Player::media(os), p;
        for (size_t i = 0; i < v.size(); i++)
          if (isImage(v[i])) p.push_back(v[i]);
        size_t next = 0;
        for (size_t i = 0; i < p.size(); i++)
          if (p[i] == os.wall) next = i + 1;
        if (p.empty()) os.say("Copy a picture first");
        os.setWallpaper(next < p.size() ? p[next] : "");
      }
    } else {
      if (id == 0) s.volume = System::sliderValue(os.line(a, r), x);
      if (id == 1) s.enabled = !s.enabled;
      if (id == 2) s.bits = s.bits == 0 ? 4 : s.bits >= 12 ? 0 : s.bits + 1;
      if (id == 3) s.buffer = s.buffer < 4 ? 4 : s.buffer < 16 ? 16 : s.buffer < 32 ? 32 : s.buffer < 50 ? 50 : 4;
      if (id == 4) s.boost = s.boost >= 300 ? 100 : s.boost + 50;
      if (id == 5) s.loop = !s.loop;
      if (id == 6) os.click = (os.click + 1) % 4;
      if (id == 7) os.tapHz = os.tapHz >= 2400 ? 600 : os.tapHz + 600;
    }
  }
  bool drag(System& os, Rect a, int x, int y) override {
    if ((sec != 1 && sec != 2) || page != 0 || !os.line(a, 1).has(x, y)) return false;
    int v = System::sliderValue(os.line(a, 1), x);
    if (sec == 1) os.setBrightness(v);
    else os.speaker.volume = v;
    os.dirty = true;
    os.slider(os.line(a, 1), sec == 1 ? "Light" : "Volume", sec == 1 ? os.brightness : os.speaker.volume);
    return false;
  }
  void tap(System& os, Rect a, int x, int y) override {
    int r = os.rowAt(a, y);
    if (sec == 0) {
      page = powerPage = 0;
      std::string d;
      if (os.hal.read("~wifi", d)) {
        std::vector<std::string> v = split(d);
        if (v.size() > 0) ssid = v[0];
        if (v.size() > 1) pass = v[1];
      }
      r = System::cellAt(a, 2, 4, x, y);
      if (r == 6) sec = 5;
      if (r == 0) sec = 1;
      if (r == 1) sec = 2;
      if (r == 2) { sec = 3; page = 0; }
      if (r == 3) os.run(std::string("comp"));
      if (r == 4) sec = 6;
      if (r == 7) sec = 7;
      if (r == 5) sec = 4;
      return;
    }
    if (r == 0) { sec = 0; return; }
    bool value = x >= a.x + a.w - 62;
    if (sec == 1 || sec == 2) {
      int total = sec == 1 ? 9 : 8, n = pageSize(os, a, total), id = page * n + r - 1;
      if (total > n && r == n + 1) page = (page + 1) * n >= total ? 0 : page + 1;
      else if (r >= 1 && r <= n && id < total) change(os, a, r, id, x);
    } else if (sec == 6) {
      int k = powerRowAt(os, a, y);
      if (k == 1) open[0] = !open[0];
      else if (k == 2) os.mvMin = os.mvMax = os.maMax = -1, os.mwMax = 0, os.uAs = 0;
      else if (k == 3) {
        const int step[5] = {0, 100, 200, 300, 500};
        int n = 0;
        for (int q = 0; q < 5; q++) if (step[q] == os.limitMa) n = q;
        os.limitMa = step[(n + 1) % 5];
        os.hal.save("limitMa", os.limitMa);
        if (os.limitMa && os.hal.currentMa() < 0) os.say("Limit works with INA219 only");
      } else if (k == 4) {
        const int step[5] = {0, 50, 133, 150, 200};
        int n = 0;
        for (int q = 0; q < 5; q++) if (step[q] == os.mhz) n = q;
        os.setClock(step[(n + 1) % 5]);
      }
    } else if (sec == 7) {
      if (r == 3) { asking = 1; os.ask(*this, "Wi-Fi name", ssid); }
      if (r == 4) { asking = 2; os.ask(*this, "Wi-Fi password", pass); }
      if (r == 5) {
        const char* e = os.hal.wifiConnect(ssid, pass);
        os.say(e ? e : "Connected");
      }
    } else if (sec == 5) {
      if (r == 1 && !os.hal.usbDisk()) os.say("Only on a real Pico");
      if (r == 2) { os.persist(); if (!os.hal.bootloader()) os.say("Only on a real Pico"); }
      if (r == 3) {  // сохранённые состояния выгруженных программ (~имя.sav), во флеше и на карте
        char m[28];
        int n = 0;
        std::vector<std::string> all = os.hal.list();
        for (size_t i = 0; i < all.size(); i++)
          if (ends(all[i], ".sav") && (all[i][0] == '~' || all[i].compare(0, 4, "sd:~") == 0) && os.hal.remove(all[i])) n++;
        if (n) snprintf(m, sizeof m, "Cleaned %d files", n);
        else snprintf(m, sizeof m, "Nothing to clean");
        os.say(m);
      }
    } else if (sec == 3) {
      std::vector<std::string> pk = packagesOf(os);
      int n = perPage(os, a), i = page * n + r - 1;
      if (r == n + 1) page++;
      else if (r >= 1 && r <= n && i < os.count()) {
        if (!os.app(i).hidden() && &os.app(i) != this) os.hiddenMask ^= 1u << i;  // системные только скрываются
      } else if (r >= 1 && r <= n && i - os.count() < (int)pk.size() && value) {
        os.hal.remove(pk[i - os.count()]);
      }
    }
    os.persist();
  }
};

// ---------- Калькулятор ----------
struct Calc : App {
  APP_INFO("calc", "Calculator", rgb(16, 185, 129), 0x20, 0x70, 0x20, 0, 0x0E, 0, 0x0E, 0)
  int ram() const override { return 12; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,2,10,12,3,0},{5,4,6,2,0,1},{5,8,2,2,1,1},{9,8,2,2,1,1},{5,11,2,2,1,1},{9,11,2,2,1,1}}; n = 6; return s; }
  std::string e;
  void reset() override { e.clear(); }
  std::string saveState() override { return e; }
  void loadState(System&, const std::string& d) override { e = d; }
  static double num(const char*& p) {
    if (*p == '-') { p++; return -num(p); }
    char* end;
    double v = strtod(p, &end);
    p = end;
    return v;
  }
  static double term(const char*& p) {
    double v = num(p);
    while (*p == '*' || *p == '/') {
      char o = *p++;
      double n = num(p);
      v = o == '*' ? v * n : v / n;
    }
    return v;
  }
  static std::string eval(const std::string& s) {
    const char* p = s.c_str();
    double v = term(p);
    while (*p == '+' || *p == '-') {
      char o = *p++;
      double n = term(p);
      v = o == '+' ? v + n : v - n;
    }
    if (*p || v - v != 0) return "Error";
    char b[32];
    snprintf(b, sizeof b, "%.10g", v);
    return b;
  }
  static const char* keys() { return "789/456*123-C0.+<="; }
  void draw(System& os, Rect a) override {
    os.row(a, 0, e.empty() ? "0" : e.c_str());
    Rect g{a.x, a.y + os.rh(), a.w, a.h - os.rh()};
    for (int i = 0; i < 18; i++) {
      char s[2] = {keys()[i], 0};
      os.button(System::cell(g, 4, 5, i), s, s[0] == '=');
    }
  }
  void tap(System& os, Rect a, int x, int y) override {
    int i = System::cellAt({a.x, a.y + os.rh(), a.w, a.h - os.rh()}, 4, 5, x, y);
    if (i < 0 || i >= 18) return;
    char k = keys()[i];
    if (e == "Error") e.clear();
    if (k == 'C') e.clear();
    else if (k == '<') { if (!e.empty()) e.erase(e.size() - 1); }
    else if (k == '=') { if (!e.empty()) e = eval(e); }
    else if (e.size() < 30) e += k;
  }
};

// ---------- Фоторедактор mini: холст 28x16 ----------
struct Paint : App {
  APP_INFO("paint", "Photo", rgb(236, 72, 153), 0x03, 0x07, 0x0E, 0x1C, 0x38, 0x70, 0xE0, 0xC0)
  int ram() const override { return 40; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{2,3,12,10,3,0},{4,5,3,3,3,1},{5,10,7,2,1,1},{8,8,3,2,1,1}}; n = 4; return s; }
  static constexpr int W = 28, H = 16;
  std::string px = std::string(W * H, '0');
  int ink = 1, tool = 0;  // 0 кисть, 1 ластик, 2 заливка
  std::vector<std::string> history;
  bool openFile(System& os, const std::string& f) override {
    std::string d;
    if (!ends(f, ".pic")) return false;
    if (!os.hal.read(f, d) || d.size() != size_t(W * H) || d.find_first_not_of("01234567") != std::string::npos) return false;
    px = d;
    return true;
  }
  void reset() override { px.assign(W * H, '0'); history.clear(); }
  std::string saveState() override { return px; }
  void loadState(System&, const std::string& d) override {
    if (d.size() == px.size() && d.find_first_not_of("01234567") == std::string::npos) px = d;
  }
  static uint16_t pal(int i) {
    static const uint16_t p[8] = {WHITE, rgb(0, 0, 0), ACCENT, rgb(59, 130, 246), rgb(16, 185, 129),
                                  rgb(245, 158, 11), rgb(244, 63, 94), rgb(100, 116, 139)};
    return p[i & 7];
  }
  static int size(System& os, Rect a) { return std::min(a.w / W, (a.h - 2 * os.rh() - 2) / H); }
  static Rect canvas(System& os, Rect a) { int s = size(os, a); return {a.x + (a.w - s * W) / 2, a.y + 1, s * W, s * H}; }
  void dot(System& os, Rect a, int i) {
    Rect c = canvas(os, a);
    int s = size(os, a);
    os.hal.fill({c.x + i % W * s, c.y + i / W * s, s, s}, pal(px[i] - '0'), 0);
  }
  char brush() const { return char('0' + (tool == 1 ? 0 : ink)); }
  void snapshot() {
    history.push_back(px);
    if (history.size() > 6) history.erase(history.begin());
  }
  void draw(System& os, Rect a) override {
    for (int i = 0; i < W * H; i++) dot(os, a, i);
    Rect colors{a.x, a.y + a.h - 2 * os.rh(), a.w, os.rh()};
    for (int i = 0; i < 8; i++) {
      Rect c = System::cell(colors, 8, 1, i);
      os.hal.fill(c, i == ink ? ACCENT : os.theme.surface2, 3);
      os.hal.fill({c.x + 3, c.y + 3, c.w - 6, c.h - 6}, pal(i), 1);
    }
    const char* t[6] = {tool == 0 ? "Pen" : tool == 1 ? "Era" : "Fil", "Und", "Inv", "Clr", "Sav", "Lod"};
    for (int i = 0; i < 6; i++) os.button(System::cell({a.x, a.y + a.h - os.rh(), a.w, os.rh()}, 6, 1, i), t[i]);
  }
  void flood(int i, char from, char to) {
    if (from == to || px[i] != from) return;
    std::vector<int> st(1, i);
    px[i] = to;
    while (!st.empty()) {
      int p = st.back();
      st.pop_back();
      int n[4] = {p % W ? p - 1 : -1, p % W < W - 1 ? p + 1 : -1, p - W, p + W < W * H ? p + W : -1};
      for (int k = 0; k < 4; k++)
        if (n[k] >= 0 && px[n[k]] == from) { px[n[k]] = to; st.push_back(n[k]); }
    }
  }
  bool drag(System& os, Rect a, int x, int y) override {
    Rect c = canvas(os, a);
    if (tool == 2 || !c.has(x, y)) return false;
    int s = size(os, a), i = (y - c.y) / s * W + (x - c.x) / s;
    px[i] = brush();
    dot(os, a, i);  // без полной перерисовки, чтобы не мигало
    return true;
  }
  void tap(System& os, Rect a, int x, int y) override {
    Rect c = canvas(os, a);
    if (c.has(x, y)) {
      int s = size(os, a), i = (y - c.y) / s * W + (x - c.x) / s;
      snapshot();
      if (tool == 2) flood(i, px[i], brush());
      else px[i] = brush();
      return;
    }
    int k = System::cellAt({a.x, a.y + a.h - 2 * os.rh(), a.w, os.rh()}, 8, 1, x, y);
    if (k >= 0) ink = k;
    switch (System::cellAt({a.x, a.y + a.h - os.rh(), a.w, os.rh()}, 6, 1, x, y)) {
      case 0: tool = (tool + 1) % 3; break;
      case 1: if (!history.empty()) { px = history[history.size() - 1]; history.pop_back(); } break;
      case 2: snapshot(); for (int i = 0; i < W * H; i++) px[i] = px[i] == '0' ? '1' : px[i] == '1' ? '0' : px[i]; break;
      case 3: snapshot(); px.assign(W * H, '0'); break;
      case 4: os.hal.write("image.pic", px); break;
      case 5: {
        std::string d;
        if (os.hal.read("image.pic", d) && d.size() == px.size() && d.find_first_not_of("01234567") == std::string::npos) { snapshot(); px = d; }
        break;
      }
    }
  }
};

struct Components : App {
  APP_INFO("comp", "Components", rgb(20, 184, 166), 0x18, 0x18, 0x7E, 0x7F, 0x7F, 0x7E, 0x7E, 0)
  bool hidden() const override { return true; }  // часть настроек
  int ram() const override { return 8; }
  const Shape* shapes(int& n) const override { static const Shape s[] = {{3,5,10,9,3,0},{6,2,4,5,4,0},{11,7,4,4,4,0}}; n = 3; return s; }
  bool safe() const override { return true; }
  bool adding = false;
  int sel = -1;  // 0 аудио, 1 microSD, 2 LED, 3 джойстик, 4 клавиатура
  int line = -1;  // набираемый ряд пинов клавиатуры: 0 строки, 1 столбцы
  int* editing = nullptr;  // пин, который набирают на клавиатуре
  static const char* title(int i) { static const char* t[5] = {"Audio", "microSD", "LED", "Joystick", "Keypad"}; return t[i]; }
  static bool has(System& os, int i) { return i == 0 ? os.sound : i == 1 ? os.sdAdded : i == 2 ? os.led : i == 3 ? os.joy : os.pad != 0; }
  void reset() override { adding = false; sel = -1; line = -1; editing = nullptr; }
  void askPin(System& os, int& pin) {
    editing = &pin;
    line = -1;
    os.ask(*this, "GPIO number, then enter", "", true);
  }
  void askLine(System& os, int which) {
    line = which;
    os.ask(*this, which ? "Column GPIOs: 16,17,18,19" : "Row GPIOs: 12,13,14,15", "", true);
  }
  void input(System& os, const std::string& s) override {
    if (line >= 0) {
      int v[4] = {0, 0, 0, 0}, n = 0, need = line ? os.pad : 4;
      bool digit = false, ok = true;
      for (size_t i = 0; i <= s.size(); i++) {
        char c = i < s.size() ? s[i] : ',';
        if (c >= '0' && c <= '9') {
          if (n < 4) v[n] = v[n] * 10 + c - '0';
          ok = ok && n < 4 && v[n] <= 48;
          digit = true;
        } else if (digit) { n++; digit = false; }
      }
      if (!ok || n != need) os.say("Wrong pin list");
      else
        for (int i = 0; i < n; i++) (line ? os.padCol : os.padRow)[i] = v[i];
      line = -1;
      os.persist();
      return;
    }
    if (!editing || s.empty() || s.size() > 2 || s.find_first_not_of("0123456789") != std::string::npos || atoi(s.c_str()) > 48) {
      os.say("Pin must be 0-48");
      return;
    }
    if (editing == &os.ledPin) os.setLed(false);
    int value = atoi(s.c_str());
    if (editing == &os.speaker.pin2 && (value == os.speaker.pin || !os.hal.bridge(value))) {
      os.hal.bridge(os.speaker.pin2);
      os.say("This pin cannot be used");
      return;
    }
    *editing = value;
    if (sel == 1) {  // новые пины действуют после Connect
      os.hal.sdMount(false, os.sdPin);
      os.sd = false;
      os.sdStatus = "Press Connect";
    }
    os.persist();
  }
  static Rect sdGrid(Rect a) { return a; }
  void drawSd(System& os, Rect a) {
    char b[5][16];
    snprintf(b[0], 16, "Port: %s", os.sdPort == 0 ? "SPI0" : os.sdPort == 1 ? "SPI1" : "own");
    snprintf(b[1], 16, "CS: %d", os.sdPin);
    if (os.sdPort == 0) {
      snprintf(b[2], 16, "SCK: screen");
      snprintf(b[3], 16, "MOSI: screen");
      snprintf(b[4], 16, "MISO: screen");
    } else {
      snprintf(b[2], 16, "SCK: %d", os.sdSck);
      snprintf(b[3], 16, "MOSI: %d", os.sdMosi);
      snprintf(b[4], 16, "MISO: %d", os.sdMiso);
    }
    size_t per = (a.w - 8) / 6;
    std::string st = os.sdStatus.substr(0, per), st2 = os.sdStatus.size() > per ? os.sdStatus.substr(per, per) : "";
    Rect top = System::cell(a, 1, 5, 0);
    os.hal.fill(top, os.sd ? ACCENT : os.theme.surface, 5);
    int ty = st2.empty() ? top.y + (top.h - 8) / 2 : top.y + (top.h - 22) / 2;
    os.hal.text(top.x + 4, ty, st.c_str(), os.sd ? WHITE : os.theme.text);
    if (!st2.empty()) os.hal.text(top.x + 4, ty + 12, st2.c_str(), os.sd ? WHITE : os.theme.text);
    for (int i = 0; i < 5; i++) os.button(System::cell(a, 2, 5, i + 2), b[i]);
    os.button(System::cell(a, 2, 5, 7), "Connect", true);
    os.button(System::cell(a, 2, 5, 8), "< Back");
    os.button(System::cell(a, 2, 5, 9), "Remove");
  }
  void tapSd(System& os, Rect a, int x, int y) {
    int i = System::cellAt(a, 2, 5, x, y);
    bool changed = false;
    if (i == 2) {
      os.sdPort = (os.sdPort + 1) % 3;
      changed = true;
    }
    if (i == 3) askPin(os, os.sdPin);
    if (os.sdPort && i == 4) askPin(os, os.sdSck);
    if (os.sdPort && i == 5) askPin(os, os.sdMosi);
    if (os.sdPort && i == 6) askPin(os, os.sdMiso);
    if (changed) {
      os.hal.sdMount(false, os.sdPin);
      os.sd = false;
      os.sdStatus = "Press Connect";
    }
    if (i == 7) {
      os.sdAuto = true;
      os.connectSd();
    }
    if (i == 8) sel = -1;
    if (i == 9) {
      os.setSd(false);
      sel = -1;
    }
    os.persist();
  }
  std::vector<std::string> lines(System& os) {
    std::vector<std::string> t(1, adding ? "< Back" : "+ Add component");
    for (int i = 0; i < 5; i++)
      if (has(os, i) != adding) t.push_back(title(i));
    if (!adding) {
      std::vector<std::string> c = os.components();
      for (size_t i = 0; i < c.size(); i++) t.push_back("remove " + c[i]);
    }
    return t;
  }
  void draw(System& os, Rect a) override {
    if (sel == 1) { drawSd(os, a); return; }
    if (sel == 3) {
      char b[4][16];
      snprintf(b[0], 16, "X: %d", os.joyX);
      snprintf(b[1], 16, "Y: %d", os.joyY);
      snprintf(b[2], 16, "Button: %d", os.joyKey);
      snprintf(b[3], 16, "Speed: %d", os.joySpeed + 1);
      for (int i = 0; i < 4; i++) os.button(System::cell(a, 2, 4, i), b[i]);
      os.button(System::cell(a, 2, 4, 4), "Flip X", os.joyFlipX);
      os.button(System::cell(a, 2, 4, 5), "Flip Y", os.joyFlipY);
      os.button(System::cell(a, 2, 4, 6), "< Back");
      os.button(System::cell(a, 2, 4, 7), "Remove");
      return;
    }
    if (sel == 4) {
      char r[32], k[32];
      snprintf(r, 32, "R %d,%d,%d,%d", os.padRow[0], os.padRow[1], os.padRow[2], os.padRow[3]);
      if (os.pad == 4) snprintf(k, 32, "C %d,%d,%d,%d", os.padCol[0], os.padCol[1], os.padCol[2], os.padCol[3]);
      else snprintf(k, 32, "C %d,%d,%d", os.padCol[0], os.padCol[1], os.padCol[2]);
      os.button(System::cell(a, 1, 5, 0), os.pad == 4 ? "Type: 4x4" : "Type: 4x3");
      os.button(System::cell(a, 1, 5, 1), r);
      os.button(System::cell(a, 1, 5, 2), k);
      os.button(System::cell(a, 1, 5, 3), "Remove");
      os.button(System::cell(a, 1, 5, 4), "< Back", true);
      return;
    }
    if (sel >= 0) {
      char p[12];
      snprintf(p, sizeof p, "GPIO %d", sel == 0 ? os.speaker.pin : os.ledPin);
      os.row(a, 0, title(sel), "< Back");
      os.row(a, 1, "Pin (tap to type)", p);
      if (sel == 0) {
        const char* kind[3] = {"buzzer", "micro", "speaker"};
        os.row(a, 2, "Test", "beep");
        os.row(a, 4, "Type", kind[os.speaker.kind % 3]);
        char two[8];
        if (os.speaker.pin2 < 0) snprintf(two, sizeof two, "off");
        else snprintf(two, sizeof two, "%d", os.speaker.pin2);
        os.row(a, 5, "Loud: 2nd pin", two);
      }
      if (sel == 2) os.row(a, 2, "Output", os.ledOn ? "ON" : "OFF", os.ledOn);
      os.row(a, 3, "Remove", "x");
      return;
    }
    std::vector<std::string> t = lines(os);
    int n = t.size() > 6 ? t.size() : 6;
    for (size_t i = 0; i < t.size(); i++) os.button(System::cell(a, 1, n, i), t[i].c_str(), i == 0);
  }
  void tap(System& os, Rect a, int x, int y) override {
    if (sel == 1) { tapSd(os, a, x, y); return; }
    if (sel == 3) {
      int i = System::cellAt(a, 2, 4, x, y);
      if (i == 0) askPin(os, os.joyX);
      if (i == 1) askPin(os, os.joyY);
      if (i == 2) askPin(os, os.joyKey);
      if (i == 3) os.joySpeed = (os.joySpeed + 1) % 3;
      if (i == 4) os.joyFlipX = !os.joyFlipX;
      if (i == 5) os.joyFlipY = !os.joyFlipY;
      if (i == 6) sel = -1;
      if (i == 7) { os.joy = false; os.curX = -1; sel = -1; }
      os.persist();
      return;
    }
    if (sel == 4) {
      int i = System::cellAt(a, 1, 5, x, y);
      if (i == 0) os.pad = os.pad == 4 ? 3 : 4;
      if (i == 1) askLine(os, 0);
      if (i == 2) askLine(os, 1);
      if (i == 3) { os.pad = 0; os.curX = -1; sel = -1; }
      if (i == 4) sel = -1;
      os.persist();
      return;
    }
    int r = os.rowAt(a, y);
    if (sel >= 0) {
      if (r == 0) sel = -1;
      if (r == 1) askPin(os, sel == 0 ? os.speaker.pin : os.ledPin);
      if (r == 2 && sel == 0 && os.audio()) os.audio()->beep(880, 300);
      if (r == 4 && sel == 0) os.speaker.kind = (os.speaker.kind + 1) % 3;
      if (r == 5 && sel == 0) {
        if (os.speaker.pin2 >= 0) {
          os.speaker.pin2 = -1;
          os.hal.bridge(-1);
        } else askPin(os, os.speaker.pin2);
      }
      if (r == 2 && sel == 2) os.setLed(!os.ledOn);
      if (r == 3) {
        if (sel == 0) os.sound = false;
        if (sel == 2) { os.setLed(false); os.led = false; }
        sel = -1;
      }
    } else {
      std::vector<std::string> t = lines(os);
      int n = t.size() > 6 ? t.size() : 6, row = System::cellAt(a, 1, n, x, y);
      if (row == 0) adding = !adding;
      int at = 1;
      for (int i = 0; i < 5 && row > 0; i++)
        if (has(os, i) != adding && at++ == row) {
          if (!adding) sel = i;
          else {
            if (i == 0) os.sound = true;
            if (i == 1) { os.sdAdded = true; sel = 1; }  // сначала настройка, потом Connect
            if (i == 2) os.led = true;
            if (i == 3) { os.joy = true; sel = 3; }
            if (i == 4) { os.pad = 4; sel = 4; }
            adding = false;
          }
          row = 0;
        }
      std::vector<std::string> c = os.components();
      if (!adding && row >= at && row - at < (int)c.size()) os.removeComponent(c[row - at]);
    }
    os.persist();
  }
};

}  // namespace

void installDefaultApps(System& os) {
  static Settings settings;
  static Calc calc;
  static Notes notes;
  static Shell shell;
  static Files files(notes, shell);
  static Paint paint;
  static Components comp;
  static Runner runner;
  static Player player;
  static Browser browser;
  const bool more = os.hal.edition() > 0;
  App* all[] = {&settings, &calc, &notes, &files, &player, more ? &paint : nullptr, more ? &browser : nullptr, &shell, &comp, &runner};
  for (App* a : all)
    if (a) os.install(*a);
  std::string d;
  if (!os.hal.load("demo", 0) && !os.hal.read("hello.mof", d)) {  // пример пакета, один раз
    os.hal.write("hello.mof", "MOF1\nid=hello\nname=Hello\nversion=1.0\narch=any\ntype=sh\n"
                              "icon=3C42A581A599423C\ncolor=#22c55e\n---\necho Hello from .mof\nbeep 880 100\n");
    os.hal.save("demo", 1);
  }
}

}  // namespace mof
