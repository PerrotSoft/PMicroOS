// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "system.h"
#include "media.h"
#include "package.h"
#include "shell.h"

namespace mof {

// Раскладка как на телефоне: abc, ABC, цифры, символы
static const char* const KEYS[4][3] = {
    {"qwertyuiop", "asdfghjkl", "zxcvbnm"},
    {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
    {"1234567890", "@#$_&-+()", "*\"':;!?"},
    {"~`|^={}[]\\", "<>%/*-+=_", "#$&@;:?"}};

System::System(Hal& h, int pin) : hal(h), speaker(h, pin) { applyTheme(); }

void System::applyTheme() {
  // контрастные цвета: на дешёвых панелях близкие тёмные тона сливаются
  theme = light ? Theme{rgb(255, 255, 255), rgb(200, 208, 228), rgb(0, 0, 0), rgb(70, 78, 96)}
                : Theme{rgb(48, 56, 80), rgb(80, 92, 128), rgb(255, 255, 255), rgb(205, 212, 228)};
}

void System::setLight(bool on) {
  light = on;
  applyTheme();
}
void System::setRotation(bool p) {
  portrait = p;
  hal.setPortrait(p);
}

bool System::install(App& a) {
  if (n_ >= MAX_APPS) return false;
  apps_[n_++] = &a;
  return true;
}

void System::loadSettings() {
  brightness = safeMode ? 100 : hal.load("bright", 100);
  speaker.volume = hal.load("vol", 60);
  speaker.pin = hal.load("pin", speaker.pin);
  speaker.enabled = hal.load("audio", 1);
  sound = hal.load("hasAudio", 1);
  hiddenMask = hal.load("hide", 0);
  sdPin = hal.load("sdPin", 5);
  kbSize = hal.load("kbSize", 1);
  if (kbSize < 0 || kbSize > 2) kbSize = 1;
  kbHideKey = hal.load("kbHide", 0);
  ledPin = hal.load("ledPin", 22);
  led = !safeMode && hal.load("led", 0);
  sdPort = hal.load("sdPort", 0);
  sdSck = hal.load("sdSck", 10);
  sdMosi = hal.load("sdMosi", 11);
  sdMiso = hal.load("sdMiso", 12);
  click = hal.load("click", 2);
  uiScale = safeMode ? 1 : hal.load("scale", 1);
  if (uiScale < 0 || uiScale > 2) uiScale = 1;
  joy = !safeMode && hal.load("joy", 0);
  joyX = hal.load("joyX", 26);
  joyY = hal.load("joyY", 27);
  joyKey = hal.load("joyKey", 22);
  joySpeed = hal.load("joySpd", 1);
  joyFlipX = hal.load("joyFx", 0);
  joyFlipY = hal.load("joyFy", 0);
  pad = safeMode ? 0 : hal.load("pad", 0);
  for (int i = 0; i < 4; i++) {
    char k[8];
    snprintf(k, sizeof k, "pr%d", i);
    padRow[i] = hal.load(k, 12 + i);
    snprintf(k, sizeof k, "pc%d", i);
    padCol[i] = hal.load(k, 16 + i);
  }
  sdAuto = hal.load("sd", 0);
  sdAdded = hal.load("sdAdd", sdAuto);
  sd = false;
  sdStatus = "Not connected";
  if (!safeMode && sdAdded && sdAuto) connectSd();
  light = safeMode ? false : hal.load("light2", 1);
  gradient = hal.load("grad", 0);
  scrollMode = hal.load("scrollMode", 1);
  if (!hal.read("~wall", wall)) wall.clear();
  // Разгон применяется с защитой: если плата зависла в первые 10 секунд, частота сбрасывается
  limitMa = hal.load("limitMa", 0);
  mhz = hal.load("mhz", 0);
  if (hal.load("mhzTry", 0)) { mhz = 0; hal.save("mhz", 0); hal.save("mhzTry", 0); }
  if (mhz && !safeMode) { hal.save("mhzTry", 1); ocFrom_ = hal.millis(); if (!hal.setCpuMHz(mhz)) mhz = 0; }
  blPin = hal.load("blPin", -1);
  if (blPin >= 0 && !hal.backlightPin(blPin)) blPin = -1;
  if (brightness < 2 || brightness > 100) brightness = 100;
  speaker.kind = hal.load("spkKind", 1);
  speaker.bits = hal.load("spkBits", 0);
  if (speaker.bits < 4 || speaker.bits > 12) speaker.bits = 0;
  speaker.buffer = hal.load("spkBuf", 16);
  if (speaker.buffer < 2 || speaker.buffer > 50) speaker.buffer = 16;
  speaker.boost = hal.load("spkBoost", 100);
  if (speaker.boost < 100 || speaker.boost > 300) speaker.boost = 100;
  speaker.loop = hal.load("spkLoop", 0);
  speaker.pin2 = hal.load("spkPin2", -1);
  if (!hal.bridge(speaker.pin2)) { speaker.pin2 = -1; hal.bridge(-1); }
  sleepSec = safeMode ? 0 : hal.load("sleep", 0);
  tapHz = hal.load("tapHz", 1200);
  if (tapHz < 300 || tapHz > 4000) tapHz = 1200;
  hal.backlight(brightness);
  applyTheme();
}

void System::begin() {
  safeMode = hal.load("safe", 0);
  hal.save("safe", 0);  // экстренный режим действует на один запуск
  screen = safeMode ? RECOVERY : DESKTOP;
  portrait = hal.load("portrait", 0);
  hal.setPortrait(portrait);
  loadSettings();
  startComponents();
  draw();
}

void System::persist() {
  hal.save("bright", brightness);
  hal.save("vol", speaker.volume);
  hal.save("pin", speaker.pin);
  hal.save("audio", speaker.enabled);
  hal.save("hasAudio", sound);
  hal.save("sdPin", sdPin);
  hal.save("kbSize", kbSize);
  hal.save("kbHide", kbHideKey);
  hal.save("hide", int(hiddenMask));
  hal.save("ledPin", ledPin);
  hal.save("led", led);
  hal.save("sd", sdAuto);
  hal.save("sdAdd", sdAdded);
  hal.save("sdPort", sdPort);
  hal.save("sdSck", sdSck);
  hal.save("sdMosi", sdMosi);
  hal.save("sdMiso", sdMiso);
  hal.save("click", click);
  hal.save("blPin", blPin);
  hal.save("spkKind", speaker.kind);
  hal.save("spkBits", speaker.bits);
  hal.save("spkBuf", speaker.buffer);
  hal.save("spkBoost", speaker.boost);
  hal.save("spkLoop", speaker.loop);
  hal.save("spkPin2", speaker.pin2);
  hal.save("sleep", sleepSec);
  hal.save("tapHz", tapHz);
  hal.save("scale", uiScale);
  hal.save("joy", joy);
  hal.save("joyX", joyX);
  hal.save("joyY", joyY);
  hal.save("joyKey", joyKey);
  hal.save("joySpd", joySpeed);
  hal.save("joyFx", joyFlipX);
  hal.save("joyFy", joyFlipY);
  hal.save("pad", pad);
  for (int i = 0; i < 4; i++) {
    char k[8];
    snprintf(k, sizeof k, "pr%d", i);
    hal.save(k, padRow[i]);
    snprintf(k, sizeof k, "pc%d", i);
    hal.save(k, padCol[i]);
  }
  hal.save("light2", light);
  hal.save("grad", gradient);
  hal.save("scrollMode", scrollMode);
  hal.save("portrait", portrait);
}

void System::reboot(bool safe) {
  if (guarded_) hal.save("guard", 0);
  hal.save("safe", safe);
  hal.restart();
}

void System::poll() {
  hal.streamPump();
  int x = 0, y = 0;
  bool t = hal.touch(x, y);
  // Сон подсветки: первое касание только будит
  if (t) idleFrom_ = hal.millis();
  if (asleep_) {
    if (t) { asleep_ = false; hal.backlight(brightness); down_ = true; }
    return;
  }
  if (sleepSec > 0 && hal.millis() - idleFrom_ >= uint32_t(sleepSec) * 1000) {
    asleep_ = true;
    hal.backlight(0);
    return;
  }
  bool onDesk = screen == DESKTOP && active_ < 0 && menu_ == CLOSED && !asker_ && deskPages() > 1;
  if (t && !down_ && onDesk && desk().has(x, y)) { swipe_ = true; sx_ = lx_ = x; sy_ = ly_ = y; }
  else if (t && !down_) tap(x, y);
  else if (t && swipe_) { lx_ = x; ly_ = y; }
  else if (t && screen == DESKTOP && menu_ == QUICK && !asker_) quickSlide(x, y);
  else if (t && screen == DESKTOP && active_ >= 0 && menu_ == CLOSED && !asker_ && appArea().has(x, y))
    apps_[active_]->drag(*this, appArea(), x, y);
  if (!t && swipe_) {  // отпустили: длинный сдвиг листает, короткий был тапом
    swipe_ = false;
    int dx = lx_ - sx_, dy = ly_ - sy_, pages = deskPages();
    if (dx * dx > 900 && dx * dx > dy * dy) {
      deskPage_ = (deskPage_ + (dx < 0 ? 1 : pages - 1)) % pages;
      draw();
    } else {
      tap(sx_, sy_);
    }
  }
  down_ = t;
  if (!t && dirty) { dirty = false; persist(); }
  pollInputs();
  uint32_t now = hal.millis() / 1000;
  if (now != second_) {
    second_ = now;
    samplePower();
    if (ocFrom_ && hal.millis() - ocFrom_ >= 10000) { ocFrom_ = 0; hal.save("mhzTry", 0); }
    if (guarded_ && hal.millis() - guardFrom_ >= 10000) { guarded_ = false; hal.save("guard", 0); }
    if (componentsOn_ && screen == DESKTOP && !safeMode) signalComponents(MOF_TICK);
    if (screen == DESKTOP && active_ >= 0 && menu_ == CLOSED && !asker_) drawApp(true);
  }
}

void System::samplePower() {
  int v = hal.supplyMv(), a = hal.currentMa();
  if (v >= 0) {
    if (mvMin < 0 || v < mvMin) mvMin = v;
    if (v > mvMax) mvMax = v;
  }
  if (a > maMax) maMax = a;
  int mark = a >= 0 ? a : v >= 0 ? v : 0;
  for (int i = 0; i + 1 < HIST; i++) hist[i] = hist[i + 1];
  hist[HIST - 1] = mark;
  if (histN < HIST) histN++;
  upSec++;
  if (a >= 0) {
    uAs += a;
    if (v >= 0 && v * a / 1000 > mwMax) mwMax = v * a / 1000;
  }
  bool over = limitMa > 0 && a > limitMa;
  if (over && !overLimit) { overLimit = true; setBrightness(brightness > 30 ? 30 : brightness); say("Current limit hit"); }
  if (!over) overLimit = false;
}

void System::setClock(int m) {
  if (m && !hal.setCpuMHz(m)) { say("Not supported here"); return; }
  mhz = m;
  hal.save("mhz", m);
  if (m) { hal.save("mhzTry", 1); ocFrom_ = hal.millis(); }
  else say("Restart to restore clock");
}

static std::string swapName(System& os, const App& a, bool sd) {
  (void)os;
  return std::string(sd ? "sd:~" : "~") + a.id() + ".sav";
}

void System::run(int i) {
  if (i < 0 || i >= n_ || !allowed(i)) return;
  if (!open_[i]) {  // восстановить выгруженное состояние
    std::string d, f = swapName(*this, *apps_[i], sd);
    bool found = hal.read(f, d);
    if (!found && sd) { f = swapName(*this, *apps_[i], false); found = hal.read(f, d); }
    if (found) { apps_[i]->loadState(*this, d); hal.remove(f); }
  }
  open_[i] = true;
  active_ = i;
  used_[i] = ++clock_;
  reclaim();
}

int System::ramUsed() const {
  int kb = 0;
  for (int i = 0; i < n_; i++)
    if (open_[i]) kb += apps_[i]->ram();
  return kb;
}

// Сохраняет состояние (на microSD, если она есть) и освобождает память
void System::unload(int i) {
  std::string d = apps_[i]->saveState();
  bool kept = d.empty() || (sd && hal.write(swapName(*this, *apps_[i], true), d)) ||
              hal.write(swapName(*this, *apps_[i], false), d);
  toast_ = std::string(kept ? "Low RAM, saved: " : "Low RAM, LOST: ") + apps_[i]->name();
  apps_[i]->reset();
  open_[i] = false;
}

void System::reclaim() {
  while (ramUsed() > RAM_KB) {
    int old = -1;
    for (int i = 0; i < n_; i++)
      if (open_[i] && i != active_ && (old < 0 || used_[i] < used_[old])) old = i;
    if (old < 0) return;
    unload(old);
  }
}

void System::setSd(bool on) {
  sdAdded = sdAuto = on;
  if (on) connectSd();
  else {
    hal.sdMount(false, sdPin);
    sd = false;
    sdStatus = "Not connected";
  }
}
void System::connectSd() {
  hal.sdMount(false, sdPin);
  const char* why = hal.sdConnect(sdPort, sdSck, sdMosi, sdMiso, sdPin);
  sd = !why;
  sdStatus = why ? why : "Connected";
}
void System::setLed(bool on) {
  ledOn = led && on;
  hal.pin(ledPin, ledOn);
}

bool System::run(const std::string& id) {
  for (int i = 0; i < n_; i++)
    if (id == apps_[i]->id() && allowed(i)) { run(i); return true; }
  return false;
}

// Закрытие пользователем: программа начинается заново
void System::close(int i) {
  if (i < 0 || i >= n_) return;
  apps_[i]->reset();
  open_[i] = false;
  if (active_ == i) active_ = -1;
}

void System::ask(App& who, const char* title, const std::string& initial, bool numbers) {
  asker_ = &who;
  title_ = title;
  buf_ = initial;
  page_ = numbers ? 2 : 0;
  kbMenu_ = kbMin_ = false;
}

Rect System::bar() {
  int b = barSize();
  return side() ? Rect{0, 0, b, hal.height()} : Rect{0, hal.height() - b, hal.width(), b};
}
Rect System::desk() {
  int b = barSize();
  return side() ? Rect{b, 0, hal.width() - b, hal.height()} : Rect{0, 0, hal.width(), hal.height() - b};
}
int System::deskPages() {
  int builtin = 0;
  for (int i = 0; i < n_; i++) builtin += shown(i);
  int total = builtin + (int)packages().size(), per = perPage();
  return per > 0 ? (total + per - 1) / per : 1;
}
bool System::full() { return active_ >= 0 && apps_[active_]->fullscreen(); }
Rect System::appArea() {
  if (full()) return {0, rh(), hal.width(), hal.height() - rh()};
  Rect d = desk();
  return {d.x, d.y + rh(), d.w, d.h - rh()};
}
Rect System::slot(int k) {
  int used = 1;
  for (int i = 0; i < n_; i++) used += open_[i];
  int len = side() ? hal.height() : hal.width();
  int step = (len - 6) / used, most = barSize() - 3;
  if (step > most) step = most;
  int size = barSize() - 6;
  Rect b = bar();
  return side() ? Rect{3, 3 + k * step, size, step - 2} : Rect{3 + k * step, b.y + 3, step - 2, size};
}

Rect System::cell(Rect a, int cols, int rows, int i) {
  int w = a.w / cols, h = a.h / rows, p = w < 32 || h < 24 ? 1 : 2;
  return {a.x + (i % cols) * w + p, a.y + (i / cols) * h + p, w - 2 * p, h - 2 * p};
}
int System::cellAt(Rect a, int cols, int rows, int x, int y) {
  if (!a.has(x, y)) return -1;
  int c = (x - a.x) / (a.w / cols), r = (y - a.y) / (a.h / rows);
  return c < cols && r < rows ? r * cols + c : -1;
}

void System::button(Rect r, const char* label, bool on) {
  touchExtent(r.y + r.h);
  hal.fill(r, on ? ACCENT : theme.surface2, 6);
  std::string s = textCut(label, r.w > 0 ? r.w / 6 : 0);
  hal.text(r.x + (r.w - textLen(s) * 6) / 2, r.y + (r.h - 8) / 2, s.c_str(), on ? WHITE : theme.text);
}

void System::row(Rect a, int i, const char* label, const char* value, bool on) {
  int pad = compact() ? 1 : 3;
  Rect r{a.x + pad + 1, a.y + pad + i * rh(), a.w - 2 * pad - 2, rh() - pad - 1};
  touchExtent(r.y + r.h);
  if (!scrolling && r.y + r.h > a.y + a.h) return;
  hal.fill(r, theme.surface, 5);
  std::string v(value), s(label);
  int len = textLen(v);
  int fit = (r.w - 10 - (len ? len * 6 + 12 : 0)) / 6;
  s = textCut(s, fit < 0 ? 0 : fit);
  hal.text(r.x + 5, r.y + (r.h - 8) / 2, s.c_str(), theme.text);
  if (len) button({r.x + r.w - len * 6 - 10, r.y + 1, len * 6 + 8, r.h - 2}, value, on);
}

void System::icon(Rect r, const App& a) {
  int n = 0;
  const Shape* s = a.shapes(n);
  int side_ = r.w < r.h ? r.w : r.h;
  if (!s || side_ < 14) { glyph(r, a.icon(), a.color()); return; }
  hal.fill({r.x, r.y, side_, side_}, a.color(), side_ * 5 / 16);
  for (int i = 0; i < n; i++) {
    int x = s[i].x * side_ / 16, y = s[i].y * side_ / 16;
    int w = (s[i].x + s[i].w) * side_ / 16 - x, h = (s[i].y + s[i].h) * side_ / 16 - y;
    hal.fill({r.x + x, r.y + y, w > 0 ? w : 1, h > 0 ? h : 1}, s[i].ink ? a.color() : WHITE, s[i].r * side_ / 32);
  }
}

void System::glyph(Rect r, const unsigned char* bits, uint16_t color) {
  int side_ = r.w < r.h ? r.w : r.h;
  int px = side_ / 10 > 0 ? side_ / 10 : 1;
  hal.fill({r.x, r.y, side_, side_}, color, side_ / 4);
  int off = (side_ - 8 * px) / 2;
  if (off < 0) return;
  for (int y = 0; y < 8; y++)
    for (int x = 0; x < 8; x++)
      if (bits[y] & (0x80 >> x)) hal.fill({r.x + off + x * px, r.y + off + y * px, px, px}, WHITE, 0);
}

// Aurora без размытия: вертикальный градиент от акцента к фону
void System::setWallpaper(const std::string& file) {
  wall = file;
  if (file.empty()) hal.remove("~wall");
  else hal.write("~wall", file);
}

void System::wallpaper(Rect r) {
  if (!wall.empty() && !safeMode) {
    hal.fill(r, rgb(0, 0, 0), 0);
    if (!drawImage(hal, wall, r, true)) return;
    wall.clear();  // файл пропал или не читается
  }
  if (!gradient) {  // ровный фон: без полос, которые даёт градиент в 16-битном цвете
    hal.fill(r, light ? rgb(232, 238, 250) : rgb(36, 40, 72), 0);
    return;
  }
  const int N = 48;
  for (int i = 0; i < N; i++) {
    int k = N - 1 - i;
    uint16_t c = light ? rgb(244 - k, 245 - k * 2, 252) : rgb(28 + k, 32 + k / 3, 56 + k * 2);
    int y = r.y + r.h * i / N;
    hal.fill({r.x, y, r.w, r.y + r.h * (i + 1) / N - y}, c, 0);
  }
}

Rect System::iconCell(int k) {
  Rect d = desk();
  int cw = smallScreen() ? 42 : compact() ? 56 : large() ? 92 : 70, ch = compact() ? 40 : large() ? 74 : 58;
  int cols = (d.w - 2) / cw;
  return {d.x + 1 + (k % cols) * cw, d.y + 2 + (k / cols) * ch, cw - 1, ch - 1};
}

int System::perPage() {
  Rect d = desk();
  int cw = smallScreen() ? 42 : compact() ? 56 : large() ? 92 : 70, ch = compact() ? 40 : large() ? 74 : 58;
  return ((d.w - 2) / cw) * ((d.h - 2) / ch);
}
Rect System::moreButton() {
  Rect d = desk();
  return {d.x + d.w - 20, d.y + d.h - 13, 19, 12};
}
void System::deskIcon(int pos, const unsigned char* bits, uint16_t color, const char* label) {
  Rect c = iconCell(pos);
  int size = compact() ? 24 : large() ? 48 : 34;
  glyph({c.x + (c.w - size) / 2, c.y + 1, size, size}, bits, color);
  std::string s = textCut(label, c.w / 6);
  int w = textLen(s) * 6;
  if (!wall.empty()) hal.fill({c.x + (c.w - w) / 2 - 2, c.y + size + 2, w + 4, 12}, theme.surface, 3);
  hal.text(c.x + (c.w - w) / 2, c.y + size + 4, s.c_str(), theme.text);
}
bool System::deskTap(int x, int y) {
  std::vector<std::string> pk = packages();
  int per = perPage(), k = 0, builtin = 0;
  for (int i = 0; i < n_; i++) builtin += shown(i);
  if (builtin + (int)pk.size() > per && moreButton().has(x, y)) { deskPage_++; return true; }
  for (int i = 0; i < n_; i++) {
    if (!shown(i)) continue;
    int pos = k++ - deskPage_ * per;
    if (pos >= 0 && pos < per && iconCell(pos).has(x, y)) { run(i); return true; }
  }
  for (size_t i = 0; i < pk.size(); i++) {
    int pos = k++ - deskPage_ * per;
    if (pos >= 0 && pos < per && iconCell(pos).has(x, y)) return openPackage(pk[i]);
  }
  return false;
}

void System::drawBar() {
  hal.fill(bar(), theme.surface, 0);
  Rect s = slot(0);
  hal.fill(s, ACCENT, 6);
  for (int i = 0; i < 4; i++) hal.fill({s.x + s.w / 2 - 7 + (i % 2) * 8, s.y + s.h / 2 - 7 + (i / 2) * 8, 6, 6}, WHITE, 1);
  int k = 1;
  for (int i = 0; i < n_; i++) {
    if (!open_[i]) continue;
    Rect r = slot(k++);
    hal.fill(r, i == active_ ? ACCENT : theme.surface2, 6);
    int m = (r.w < r.h ? r.w : r.h) - 2;
    icon({r.x + (r.w - m) / 2, r.y + (r.h - m) / 2, m, m}, *apps_[i]);
  }
}

void System::drawDesk() {
  Rect d = full() ? Rect{0, 0, hal.width(), hal.height()} : desk();
  wallpaper(d);
  if (active_ < 0) {
    std::vector<std::string> pk = packages();
    int builtin = 0;
    for (int i = 0; i < n_; i++) builtin += shown(i);
    int total = builtin + pk.size(), per = perPage();
    if (deskPage_ * per >= total) deskPage_ = 0;
    int k = 0;
    for (int i = 0; i < n_; i++) {
      if (!shown(i)) continue;
      int pos = k++ - deskPage_ * per;
      if (pos >= 0 && pos < per) {
        deskIcon(pos, apps_[i]->icon(), apps_[i]->color(), apps_[i]->name());
        Rect c = iconCell(pos);
        int size = compact() ? 24 : large() ? 48 : 34;
        icon({c.x + (c.w - size) / 2, c.y + 1, size, size}, *apps_[i]);
      }
    }
    for (size_t i = 0; i < pk.size(); i++) {
      int pos = k++ - deskPage_ * per;
      if (pos < 0 || pos >= per) continue;
      std::string data;
      Package p;
      hal.read(pk[i], data);
      if (parsePackage(data, p)) deskIcon(pos, p.icon, p.color, p.name.c_str());
      else deskIcon(pos, apps_[0]->icon(), theme.muted, "bad");
    }
    if (total > per) button(moreButton(), ">", true);
    if (safeMode) hal.text(d.x + 8, d.y + d.h - 12, "SAFE MODE", ACCENT);
    return;
  }
  int h = rh();
  hal.fill({d.x, d.y, d.w, h}, theme.surface, 0);
  hal.fill({d.x, d.y + h - 1, d.w, 1}, ACCENT, 0);
  std::string title = apps_[active_]->name();
  size_t fit = (d.w - 2 * h - 8) / 6;
  if (title.size() > fit) title.resize(fit);
  hal.text(d.x + 5, d.y + (h - 8) / 2, title.c_str(), theme.text);
  button({d.x + d.w - 2 * h - 2, d.y + 1, h - 1, h - 3}, "_");
  button({d.x + d.w - h, d.y + 1, h - 1, h - 3}, "x");
  drawApp(false);
}

int System::listed() const {
  int n = 0;
  for (int i = 0; i < n_; i++) n += shown(i);
  return n ? n : 1;
}

Rect System::menuRect() {
  Rect d = desk();
  int w = compact() ? 112 : 150, h = 4 * rh() + 6;
  int wide = d.w - 4 < 204 ? d.w - 4 : 204;
  if (menu_ == QUICK) { w = wide; h = 5 * rh() + 8; }
  if (menu_ == RUN) { w = wide; h = rh() + ((listed() + 1) / 2) * rh() + 6; }
  return {d.x + 2, side() ? d.y + 2 : d.y + d.h - h - 2, w, h};
}
Rect System::quickArea() {
  Rect m = menuRect();
  return {m.x + 2, m.y + rh() + 3, m.w - 4, m.h - rh() - 6};
}

void System::drawMenu() {
  Rect m = menuRect();
  hal.fill(m, theme.surface, 8);
  if (menu_ == MAIN) {
    row(m, 0, "Power", ">");
    row(m, 1, "Settings");
    row(m, 2, "Quick settings", ">");
    row(m, 3, "Run", ">");
    return;
  }
  row(m, 0, "< Back");
  if (menu_ == POWER) {
    row(m, 1, "Shutdown");
    row(m, 2, "Reboot");
    row(m, 3, "Recovery");
    return;
  }
  Rect g = quickArea();
  if (menu_ == QUICK) {
    slider(line(m, 1), "Light", brightness);
    slider(line(m, 2), "Volume", speaker.volume);
    const char* t[4] = {"Sound", "Dark", "Tall", "Safe"};
    const bool on[4] = {speaker.enabled, !light, portrait, safeMode};
    Rect low = {m.x + 3, line(m, 3).y, m.w - 6, 2 * rh()};
    for (int i = 0; i < 4; i++) check(cell(low, 2, 2, i), t[i], on[i]);
  } else {
    int rows = (listed() + 1) / 2, k = 0;
    for (int i = 0; i < n_; i++)
      if (shown(i)) {
        Rect c = cell(g, 2, rows, k++);
        hal.fill(c, theme.surface2, 4);
        icon({c.x + 1, c.y + 1, c.h - 2, c.h - 2}, *apps_[i]);
        std::string s = apps_[i]->name();
        int fit = (c.w - c.h - 2) / 6;
        if (fit < 0) fit = 0;
        if ((int)s.size() > fit) s.resize(fit);
        hal.text(c.x + c.h + 1, c.y + (c.h - 8) / 2, s.c_str(), theme.text);
      }
  }
}

static const int ROWS = 4;
Rect System::keyArea() {
  static const int small[3] = {12, 15, 18}, big[3] = {24, 32, 38};
  int row = smallScreen() ? small[kbSize] : big[kbSize];
  int h = kbMin_ && !kbMenu_ ? row : ROWS * row;
  return {0, hal.height() - h, hal.width(), h};
}

// Ряды: 10 букв, 9 букв, Shift+7+Стереть, 123 , пробел . Ввод (в десятых долях ширины x2)
static int keyRect(Rect a, int row, int i, Rect& r) {
  static const int low[5] = {4, 2, 8, 2, 4};
  int x = 0, w = 2, n = 10;
  if (row == 0) x = i * 2;
  if (row == 1) { n = 9; x = 1 + i * 2; }
  if (row == 2) { n = 9; w = i == 0 || i == 8 ? 3 : 2; x = i == 0 ? 0 : 3 + (i - 1) * 2; }
  if (row == 3) { n = 5; for (int k = 0; k < i && k < 5; k++) x += low[k]; w = i < 5 ? low[i] : 0; }
  int h = a.h / ROWS;
  r = {a.x + a.w * x / 20 + 1, a.y + row * h + 1, a.w * (x + w) / 20 - a.w * x / 20 - 2, h - 2};
  return n;
}

void System::drawKeyboard(bool textOnly) {
  Rect a = keyArea();
  hal.fill(a, textOnly ? 0 : theme.surface, 0);
  if (kbMenu_ || kbMin_) {
    const char* size[3] = {"Height: low", "Height: medium", "Height: high"};
    const char* t[4] = {"Keyboard settings", size[kbSize], kbHideKey ? "Hide key: ON" : "Hide key: OFF", "Done"};
    int n = kbMenu_ ? ROWS : 1;
    for (int i = 0; i < n; i++) {
      Rect r = cell(a, 1, n, i);
      const char* label = kbMenu_ ? t[i] : "^ keyboard";
      if (textOnly || (kbMenu_ && i == 0)) hal.text(r.x + 4, r.y + (r.h - 8) / 2, label, textOnly ? WHITE : theme.muted);
      else button(r, label, !kbMenu_ || i == 3);
    }
    return;
  }
  for (int row = 0; row < ROWS; row++) {
    Rect r;
    int n = keyRect(a, row, 0, r);
    for (int i = 0; i < n; i++) {
      keyRect(a, row, i, r);
      char one[2] = {0, 0};
      const char* label = one;
      if (row < 2) one[0] = KEYS[page_][row][i];
      else if (row == 2) {
        if (i == 0) label = page_ < 2 ? (page_ ? "ABC" : "abc") : page_ == 2 ? "=<" : "12";
        else if (i == 8) label = "<-";
        else one[0] = KEYS[page_][2][i - 1];
      } else {
        const char* t[5] = {page_ < 2 ? "123" : "abc", page_ == 3 ? "set" : ",", "space", kbHideKey ? "v" : ".", "enter"};
        label = t[i];
      }
      if (textOnly) hal.text(r.x + (r.w - (int)std::string(label).size() * 6) / 2, r.y + (r.h - 8) / 2, label, WHITE);
      else if (row == 3 && i == 1 && page_ == 3) {  // значок настроек клавиатуры
        button(r, "", false);
        for (int k = 0; k < 3; k++) {
          int y0 = r.y + r.h / 2 - 4 + k * 4;
          hal.fill({r.x + 3, y0, r.w - 6, 1}, theme.text, 0);
          hal.fill({r.x + 4 + (k == 1 ? r.w - 11 : 1), y0 - 1, 3, 3}, theme.text, 0);
        }
      } else button(r, label, row == 3 && i == 4);
    }
  }
}

int System::keyAt(int x, int y) {
  Rect a = keyArea();
  if (!a.has(x, y)) return 0;
  if (kbMin_ && !kbMenu_) { kbMin_ = false; return 1; }
  if (kbMenu_) {
    int i = (y - a.y) / (a.h / ROWS);
    if (i == 1) kbSize = (kbSize + 1) % 3;
    if (i == 2) kbHideKey = !kbHideKey;
    if (i >= 3) kbMenu_ = false;
    persist();
    return 1;
  }
  int row = (y - a.y) / (a.h / ROWS);
  if (row >= ROWS) row = ROWS - 1;
  Rect r;
  int n = keyRect(a, row, 0, r);
  for (int i = 0; i < n; i++) {
    keyRect(a, row, i, r);
    if (x < r.x - 1 || x > r.x + r.w) continue;
    if (row < 2) return KEYS[page_][row][i];
    if (row == 2) {
      if (i == 0) { page_ ^= 1; return 1; }
      return i == 8 ? 8 : KEYS[page_][2][i - 1];
    }
    if (i == 0) { page_ = page_ < 2 ? 2 : 0; return 1; }
    if (i == 1 && page_ == 3) { kbMenu_ = true; return 1; }
    if (i == 3 && kbHideKey) { kbMin_ = true; return 1; }
    const int t[5] = {1, ',', ' ', '.', 10};
    return t[i];
  }
  return 0;
}

void System::drawKeys() {
  int w = hal.width();
  Rect a = keyArea();
  hal.fill({0, 0, w, a.y}, theme.surface, 0);
  hal.text(4, 6, title_.c_str(), theme.muted);
  button({w - 34, 2, 32, 16}, "esc");
  Rect field{3, 22, w - 6, a.y - 25};
  hal.fill(field, theme.surface2, 4);
  size_t fit = (field.w - 8) / 6;
  std::string tail = buf_.size() >= fit ? buf_.substr(buf_.size() - fit + 1) : buf_;
  hal.text(field.x + 4, field.y + (field.h - 8) / 2, (tail + "_").c_str(), theme.text);
  drawKeyboard();
}

void System::keysTap(int x, int y) {
  if (y < 20 && x >= hal.width() - 36) { asker_ = nullptr; return; }
  int k = keyAt(x, y);
  if (k >= 32) { if (buf_.size() < 200) buf_ += char(k); }
  else if (k == 8) { if (!buf_.empty()) buf_.erase(buf_.size() - 1); }
  else if (k == 10) {
    App* a = asker_;
    std::string s = buf_;
    asker_ = nullptr;  // до input(): приложение может открыть клавиатуру снова
    a->input(*this, s);
  }
}

// ---------- Экстренный режим: только текст ----------
static const uint16_t BLACK = 0, GREEN = rgb(134, 239, 172), GREY = rgb(150, 150, 150);

void System::drawRecovery() {
  hal.fill({0, 0, hal.width(), hal.height()}, BLACK, 0);
  hal.text(4, 6, "Pi microOS RECOVERY", WHITE);
  const char* t[5] = {"1. Boot system", "2. Safe mode", "3. Console", "4. Reboot", "5. Shutdown"};
  for (int i = 0; i < 5; i++) hal.text(8, 28 + i * 18, t[i], GREEN);
  hal.text(4, hal.height() - 12, "tap a line", GREY);
}

void System::recoveryTap(int, int y) {
  if (y < 23) return;
  switch ((y - 23) / 18) {
    case 0: safeMode = false; screen = DESKTOP; loadSettings(); break;
    case 1: screen = DESKTOP; break;
    case 2:
      screen = CONSOLE;
      console_.clear();
      console_.push_back("Pi microOS console");
      console_.push_back("help, boot, reboot");
      cmd_.clear();
      page_ = 0;
      break;
    case 3: reboot(false); break;
    case 4: hal.powerOff(); break;
  }
}

// Клавиатура консоли тоже текстовая: без кнопок и рамок
void System::drawConsole() {
  int w = hal.width(), h = hal.height();
  hal.fill({0, 0, w, h}, BLACK, 0);
  int fit = (keyArea().y - 16) / 10, cols = (w - 4) / 6;
  int from = (int)console_.size() > fit ? (int)console_.size() - fit : 0;
  for (int i = from; i < (int)console_.size(); i++) {
    std::string s = console_[i].substr(0, cols);
    hal.text(2, 2 + (i - from) * 10, s.c_str(), GREEN);
  }
  std::string line = "> " + cmd_ + "_";
  if ((int)line.size() > cols) line = line.substr(line.size() - cols);
  hal.text(2, keyArea().y - 11, line.c_str(), WHITE);
  drawKeyboard(true);
}

void System::consoleRun() {
  std::string c = cmd_;
  cmd_.clear();
  console_.push_back("> " + c);
  if (c == "boot") { safeMode = false; screen = DESKTOP; loadSettings(); }
  else if (c == "help") {
    console_.push_back("ls cat echo touch rm cp mv");
    console_.push_back("sh beep clear boot reboot");
  } else if (c.substr(0, 4) == "run ") console_.push_back("no apps in console");
  else shellExec(*this, c, console_);
}

void System::consoleTap(int x, int y) {
  int k = keyAt(x, y);
  if (k >= 32) { if (cmd_.size() < 200) cmd_ += char(k); }
  else if (k == 8) { if (!cmd_.empty()) cmd_.erase(cmd_.size() - 1); }
  else if (k == 10) consoleRun();
}

// ---------- Нативный код ----------
namespace {
struct Window { System* os; Rect a; };
void nFill(void* c, int x, int y, int w, int h, int color, int radius) {
  Window* n = (Window*)c;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (w > n->a.w - x) w = n->a.w - x;
  if (h > n->a.h - y) h = n->a.h - y;
  if (w > 0 && h > 0) n->os->hal.fill({n->a.x + x, n->a.y + y, w, h}, uint16_t(color), radius);
}
void nText(void* c, int x, int y, const char* s, int color) {
  Window* n = (Window*)c;
  if (x < 0 || y < 0 || x >= n->a.w || y > n->a.h - 8) return;
  std::string t = std::string(s).substr(0, (n->a.w - x) / 6);
  n->os->hal.text(n->a.x + x, n->a.y + y, t.c_str(), uint16_t(color));
}
int nWidth(void* c) { return ((Window*)c)->a.w; }
int nHeight(void* c) { return ((Window*)c)->a.h; }
void nBeep(void* c, int hz, int ms) {
  AudioService* a = ((Window*)c)->os->audio();
  if (a && hz >= 50 && hz <= 10000 && ms > 0 && ms <= 2000) a->beep(hz, ms);
}
void nPin(void* c, int n, int high) { ((Window*)c)->os->hal.pin(n, high != 0); }
uint32_t nMillis(void* c) { return ((Window*)c)->os->hal.millis(); }
}  // namespace

bool System::runNative(const std::string& payload, Rect area, int event, int x, int y, int& result) {
  Window w = {this, area};
  MofApi api = {1, &w, nFill, nText, nWidth, nHeight, nBeep, nPin, nMillis};
  result = 0;
  return hal.native(payload, api, event, x, y, result);
}

static const char* const LIST_FILE = "~components";

std::vector<std::string> System::components() {
  std::vector<std::string> v;
  std::string d;
  hal.read(LIST_FILE, d);
  size_t a = 0;
  while (a < d.size()) {
    size_t b = d.find('\n', a);
    if (b == std::string::npos) b = d.size();
    if (b > a) v.push_back(d.substr(a, b - a));
    a = b + 1;
  }
  return v;
}

bool System::addComponent(const std::string& file) {
  std::vector<std::string> v = components();
  std::string d;
  for (size_t i = 0; i < v.size(); i++) {
    if (v[i] == file) return true;
    d += v[i] + "\n";
  }
  if (!hal.write(LIST_FILE, d + file + "\n")) return false;
  componentsOn_ = true;
  return true;
}

void System::removeComponent(const std::string& file) {
  std::vector<std::string> v = components();
  std::string d;
  for (size_t i = 0; i < v.size(); i++)
    if (v[i] != file) d += v[i] + "\n";
  hal.write(LIST_FILE, d);
}

void System::signalComponents(int event) {
  std::vector<std::string> v = components();
  for (size_t i = 0; i < v.size(); i++) {
    std::string d;
    Package p;
    int r;
    if (hal.read(v[i], d) && parsePackage(d, p) && p.type == "native" && p.kind == "component" && archMatches(p, hal.arch()))
      runNative(p.code, Rect{0, 0, 0, 0}, event, 0, 0, r);
  }
}

// Если прошлый запуск завис раньше чем через 10 с, компоненты в этот раз не стартуют
void System::startComponents() {
  componentsOn_ = guarded_ = false;
  if (safeMode || components().empty()) return;
  if (hal.load("guard", 0)) {
    hal.save("guard", 0);
    toast_ = "Components skipped once";
    return;
  }
  hal.save("guard", 1);
  guarded_ = componentsOn_ = true;
  guardFrom_ = hal.millis();
  signalComponents(MOF_BOOT);
}

// ---------- Установленные пакеты ----------
std::vector<std::string> System::packages() {
  std::vector<std::string> out, all = hal.list();
  for (size_t i = 0; i < all.size(); i++) {
    const std::string& n = all[i];
    if (n.size() > 4 && n.substr(n.size() - 4) == ".mof") out.push_back(n);
  }
  return out;
}

bool System::openPicture(const std::string& file) {
  for (int i = 0; i < n_; i++)
    if (std::string(apps_[i]->id()) == "paint" && allowed(i)) {
      run(i);
      return apps_[i]->openFile(*this, file);
    }
  return false;
}

bool System::openPackage(const std::string& file) {
  for (int i = 0; i < n_; i++)
    if (allowed(i) && (apps_[i]->hidden() || std::string(apps_[i]->id()) == "player" || std::string(apps_[i]->id()) == "browser") && apps_[i]->openFile(*this, file)) { run(i); return true; }
  return false;
}

// ---------- Джойстик и матричная клавиатура ----------
void System::drawCursor() {
  if (curX < 0) return;
  if (curX > hal.width() - 1) curX = hal.width() - 1;
  if (curY > hal.height() - 1) curY = hal.height() - 1;
  static const int8_t len[9] = {1, 2, 3, 4, 5, 6, 7, 4, 2};
  for (int i = 0; i < 9; i++) {
    int y = curY + i;
    if (y >= hal.height()) break;
    int w = len[i] + 1;
    if (curX + w > hal.width()) w = hal.width() - curX;
    hal.fill({curX, y, w, 1}, 0, 0);
    if (i > 0 && i < 7 && w > 2) hal.fill({curX + 1, y, w - 2, 1}, WHITE, 0);
  }
}

void System::moveCursor(int dx, int dy) {
  Rect old{curX, curY, 9, 10};
  bool had = curX >= 0;
  if (!had) { curX = hal.width() / 2; curY = hal.height() / 2; }
  curX += dx;
  curY += dy;
  if (curX < 0) curX = 0;
  if (curY < 0) curY = 0;
  if (curX > hal.width() - 1) curX = hal.width() - 1;
  if (curY > hal.height() - 1) curY = hal.height() - 1;
  if (had) {  // перерисовать только то, что было под курсором
    if (old.x + old.w > hal.width()) old.w = hal.width() - old.x;
    if (old.y + old.h > hal.height()) old.h = hal.height() - old.y;
    if (old.w > 0 && old.h > 0) {
      hal.clip(&old);
      draw();
      hal.clip(nullptr);
    }
  }
  drawCursor();
}

void System::press() {
  if (curX < 0) moveCursor(0, 0);
  else tap(curX, curY);
}

void System::padKey(char c) {
  bool keys = asker_ || screen == CONSOLE;
  if (keys && c != 'A' && c != 'B' && c != 'C' && c != 'D') {
    std::string& to = asker_ ? buf_ : cmd_;
    if (c == '*') { if (!to.empty()) to.erase(to.size() - 1); }
    else if (c == '#') {
      if (asker_) {
        App* a = asker_;
        std::string s = buf_;
        asker_ = nullptr;
        a->input(*this, s);
      } else consoleRun();
    } else if (to.size() < 200) to += c;
    draw();
    return;
  }
  int step = 12;
  if (c == '2') moveCursor(0, -step);
  else if (c == '8') moveCursor(0, step);
  else if (c == '4') moveCursor(-step, 0);
  else if (c == '6') moveCursor(step, 0);
  else if (c == '5') press();
  else if (c == '#') { if (screen == DESKTOP && !asker_) { menu_ = menu_ == CLOSED ? MAIN : CLOSED; draw(); } }
  else if (c == '*') {
    if (asker_) asker_ = nullptr;
    else if (menu_ != CLOSED) menu_ = CLOSED;
    else active_ = -1;
    draw();
  }
}

void System::pollInputs() {
  if (joy && hal.millis() - joyAt_ >= 40) {
    joyAt_ = hal.millis();
    int x = hal.analog(joyX), y = hal.analog(joyY);
    if (x >= 0 && y >= 0) {
      const int dead = 400, speed[3] = {4, 8, 14};
      int dx = x - 2048, dy = y - 2048;
      dx = dx > dead || dx < -dead ? dx * speed[joySpeed % 3] / 2048 : 0;
      dy = dy > dead || dy < -dead ? dy * speed[joySpeed % 3] / 2048 : 0;
      if (joyFlipX) dx = -dx;
      if (joyFlipY) dy = -dy;
      if (dx || dy) moveCursor(dx, dy);
    }
    bool pressed = hal.readPin(joyKey) == 0;
    if (pressed && !joyDown_) press();
    joyDown_ = pressed;
  }
  if (pad) {
    static const char* const MAP4[4] = {"123A", "456B", "789C", "*0#D"};
    char now = 0;
    for (int r = 0; r < 4 && !now; r++) {
      hal.pin(padRow[r], false);
      for (int k = 0; k < pad && !now; k++)
        if (hal.readPin(padCol[k]) == 0) now = MAP4[r][k];
      hal.readPin(padRow[r]);  // строка снова вход
    }
    if (now && now != padDown_) padKey(now);
    padDown_ = now;
  }
}

void System::draw() {
  if (screen == RECOVERY) { drawRecovery(); drawCursor(); return; }
  if (screen == CONSOLE) { drawConsole(); drawCursor(); return; }
  if (asker_) { drawKeys(); drawCursor(); return; }
  drawDesk();
  if (!full()) drawBar();
  if (menu_ != CLOSED) drawMenu();
  if (!toast_.empty()) {
    std::string t = toast_.substr(0, (hal.width() - 12) / 6);
    int y = full() ? rh() + 1 : 2;
    hal.fill({2, y, hal.width() - 4, 16}, ACCENT, 5);
    hal.text(6, y + 4, t.c_str(), WHITE);
  }
  drawCursor();
}

void System::setBrightness(int p) {
  brightness = p < 2 ? 2 : p > 100 ? 100 : p;
  hal.backlight(brightness);
}

void System::progress(Rect r, int p) {
  touchExtent(r.y + r.h);
  p = p < 0 ? 0 : p > 100 ? 100 : p;
  hal.fill(r, theme.surface, r.h / 2);
  if (r.w * p / 100 > 0) hal.fill({r.x, r.y, r.w * p / 100, r.h}, ACCENT, r.h / 2);
}

// Ползунок: подпись слева, полоса с ручкой, число справа
static Rect track(Rect r) { return {r.x + 44, r.y + r.h / 2 - 3, r.w - 76 > 8 ? r.w - 76 : 8, 6}; }
void System::slider(Rect r, const char* label, int p) {
  touchExtent(r.y + r.h);
  hal.fill(r, theme.surface2, 5);
  hal.text(r.x + 4, r.y + (r.h - 8) / 2, std::string(label).substr(0, 6).c_str(), theme.text);
  Rect t = track(r);
  progress(t, p);
  int knob = t.x + (t.w - 8) * (p < 0 ? 0 : p > 100 ? 100 : p) / 100;
  hal.fill({knob, r.y + r.h / 2 - 6, 8, 12}, theme.text, 4);
  char b[8];
  snprintf(b, sizeof b, "%d", p);
  hal.text(r.x + r.w - 24, r.y + (r.h - 8) / 2, b, theme.text);
}
int System::sliderValue(Rect r, int x) {
  Rect t = track(r);
  int v = (x - t.x) * 100 / t.w;
  return v < 0 ? 0 : v > 100 ? 100 : v;
}

void System::check(Rect r, const char* label, bool on) {
  touchExtent(r.y + r.h);
  hal.fill(r, theme.surface2, 5);
  Rect box = {r.x + 4, r.y + r.h / 2 - 6, 12, 12};
  hal.fill(box, on ? ACCENT : theme.muted, 3);
  if (!on) hal.fill({box.x + 2, box.y + 2, 8, 8}, theme.surface, 2);
  else {  // галочка
    for (int i = 0; i < 3; i++) hal.fill({box.x + 2 + i, box.y + 5 + i, 2, 2}, WHITE, 0);
    for (int i = 0; i < 4; i++) hal.fill({box.x + 5 + i, box.y + 6 - i, 2, 2}, WHITE, 0);
  }
  int fit = (r.w - 22) / 6;
  if (fit > 0) hal.text(r.x + 20, r.y + (r.h - 8) / 2, std::string(label).substr(0, fit).c_str(), theme.text);
}

void System::field(Rect r, const char* label, const char* value) {
  touchExtent(r.y + r.h);
  hal.fill(r, theme.surface2, 5);
  hal.text(r.x + 4, r.y + (r.h - 8) / 2, label, theme.text);
  int w = r.w / 3;
  Rect box = {r.x + r.w - w - 3, r.y + 2, w, r.h - 4};
  hal.fill(box, ACCENT, 4);
  hal.fill({box.x + 1, box.y + 1, box.w - 2, box.h - 2}, theme.surface, 3);
  int fit = (box.w - 8) / 6;
  if (fit > 0) hal.text(box.x + 4, r.y + (r.h - 8) / 2, std::string(value).substr(0, fit).c_str(), theme.text);
}

void System::quickSlide(int x, int y) {
  Rect m = menuRect();
  for (int i = 1; i <= 2; i++) {
    Rect r = line(m, i);
    if (!r.has(x, y)) continue;
    int v = sliderValue(r, x), before = i == 1 ? brightness : speaker.volume;
    if (i == 1) setBrightness(v);
    else speaker.volume = v;
    if (before != (i == 1 ? brightness : speaker.volume)) {
      dirty = true;
      slider(r, i == 1 ? "Light" : "Volume", i == 1 ? brightness : speaker.volume);
      drawCursor();
    }
  }
}

void System::quickTap(int x, int y) {
  Rect m = menuRect();
  quickSlide(x, y);
  Rect low = {m.x + 3, line(m, 3).y, m.w - 6, 2 * rh()};
  int i = cellAt(low, 2, 2, x, y);
  if (i < 0) return;
  if (i == 0) speaker.enabled = !speaker.enabled;
  if (i == 1) setLight(!light);
  if (i == 2) setRotation(!portrait);
  persist();
  if (i == 3) reboot(!safeMode);
}

void System::menuTap(int x, int y) {
  Rect m = menuRect();
  int r = rowAt(m, y);
  Rect g = quickArea();
  if (menu_ == MAIN) {
    if (r == 0) menu_ = POWER;
    else if (r == 1) { menu_ = CLOSED; run(std::string("settings")); }
    else if (r == 2) menu_ = QUICK;
    else menu_ = RUN;
    return;
  }
  if (r == 0) { menu_ = MAIN; return; }
  if (menu_ == POWER) {
    menu_ = CLOSED;
    if (r == 1) hal.powerOff();
    if (r == 2) reboot(false);
    if (r == 3) reboot(true);
  } else if (menu_ == QUICK) {
    quickTap(x, y);
  } else {
    int want = cellAt(g, 2, (listed() + 1) / 2, x, y), k = 0;
    for (int i = 0; i < n_ && want >= 0; i++)
      if (shown(i) && k++ == want) { menu_ = CLOSED; run(i); break; }
  }
}

void System::tap(int x, int y) {
  toast_.clear();
  static const int LEN[4] = {0, 15, 45, 90};
  if (sound && audio() && click > 0 && click < 4) audio()->beep(tapHz, LEN[click]);
  if (screen == RECOVERY) {
    recoveryTap(x, y);
  } else if (screen == CONSOLE) {
    consoleTap(x, y);
  } else if (asker_) {
    keysTap(x, y);
  } else if (full() && menu_ == CLOSED) {
    if (y >= rh()) tapApp(x, y);
    else if (x >= hal.width() - rh()) close(active_);
    else if (x >= hal.width() - 2 * rh() - 2) active_ = -1;
  } else if (slot(0).has(x, y)) {
    menu_ = menu_ == CLOSED ? MAIN : CLOSED;
  } else if (menu_ != CLOSED) {
    if (menuRect().has(x, y)) menuTap(x, y);
    else menu_ = CLOSED;
  } else if (bar().has(x, y)) {
    int k = 1;
    for (int i = 0; i < n_; i++)
      if (open_[i] && slot(k++).has(x, y)) {
        if (active_ == i) active_ = -1;
        else run(i);
        break;
      }
  } else if (active_ >= 0) {
    Rect d = desk();
    if (y < d.y + rh()) {
      if (x >= d.x + d.w - rh()) close(active_);
      else if (x >= d.x + d.w - 2 * rh() - 2) active_ = -1;
    } else {
      tapApp(x, y);
    }
  } else {
    deskTap(x, y);
  }
  draw();
}

// ---------- Прокрутка длинных страниц ----------
Rect System::scrollArrow(Rect view, bool down) {
  int s = compact() ? 14 : 18;
  return {view.x + view.w - s - 2, down ? view.y + view.h - s - 2 : view.y + 2, s, s};
}

void System::drawApp(bool tick) {
  App& ap = *apps_[active_];
  Rect area = appArea();
  if (!ap.scrollable()) {
    scrollOwner = -1;
    if (tick) ap.tick(*this, area); else ap.draw(*this, area);
    return;
  }
  if (scrollOwner != active_ || scrollKey != ap.scrollKey()) {  // другая программа или страница: наверх
    scrollOwner = active_;
    scrollKey = ap.scrollKey();
    scrollY = contentH = 0;
  }
  Rect view = area;
  if (scrollMode == 0) view.h -= rh();  // внизу место под кнопки
  for (int pass = 0; pass < 2; pass++) {
    int before = scrollY;
    int maxS = contentH > view.h ? contentH - view.h : 0;
    if (scrollY > maxS) scrollY = maxS;
    if (scrollY < 0) scrollY = 0;
    Rect virt{view.x, view.y - scrollY, view.w, view.h};
    extent = 0;
    scrolling = true;
    hal.clip(&view);
    if (tick) ap.tick(*this, virt); else ap.draw(*this, virt);
    scrolling = false;
    hal.clip(nullptr);
    if (tick && extent <= virt.y) return;  // обновление ничего не нарисовало: границы и кнопки остаются прежними
    contentH = extent > virt.y ? extent - virt.y + 2 : 0;
    maxS = contentH > view.h ? contentH - view.h : 0;
    if (scrollY > maxS) scrollY = maxS;
    if (scrollY == before) break;  // страница стала короче: перерисовать со сдвигом
  }
  int maxS = contentH > view.h ? contentH - view.h : 0;
  if (!maxS) return;
  if (scrollMode == 0) {
    Rect bar{area.x, area.y + area.h - rh(), area.w, rh()};
    hal.fill(bar, theme.surface, 0);
    int w = bar.w / 2;
    button({bar.x + 3, bar.y + 1, w - 4, bar.h - 2}, scrollY > 0 ? "^ Up" : "- Up", scrollY > 0);
    button({bar.x + w + 1, bar.y + 1, w - 4, bar.h - 2}, scrollY < maxS ? "v Down" : "- Down", scrollY < maxS);
    return;
  }
  Rect up = scrollArrow(view, false), dn = scrollArrow(view, true);
  hal.fill(up, theme.surface2, 4);
  hal.fill(dn, theme.surface2, 4);
  for (int i = 0; i < 4; i++) {  // треугольники
    hal.fill({up.x + up.w / 2 - i, up.y + up.h / 2 - 3 + i, 2 * i + 1, 1}, scrollY > 0 ? ACCENT : theme.muted, 0);
    hal.fill({dn.x + dn.w / 2 - i, dn.y + dn.h / 2 + 3 - i, 2 * i + 1, 1}, scrollY < maxS ? ACCENT : theme.muted, 0);
  }
  int ty = up.y + up.h + 2, th = dn.y - 2 - ty;
  if (th > 6) {
    int thumb = th * view.h / contentH;
    if (thumb < 6) thumb = 6;
    hal.fill({up.x + up.w / 2 - 1, ty, 3, th}, theme.surface, 1);
    hal.fill({up.x + up.w / 2 - 1, ty + (th - thumb) * scrollY / maxS, 3, thumb}, ACCENT, 1);
  }
}

void System::tapApp(int x, int y) {
  App& ap = *apps_[active_];
  Rect area = appArea();
  if (!ap.scrollable() || scrollOwner != active_) {
    ap.tap(*this, area, x, y);
    return;
  }
  Rect view = area;
  if (scrollMode == 0) view.h -= rh();
  int maxS = contentH > view.h ? contentH - view.h : 0, step = rh() * 2;
  auto move = [&](int d) { scrollY += d; if (scrollY < 0) scrollY = 0; if (scrollY > maxS) scrollY = maxS; };
  if (scrollMode == 0) {
    if (y >= view.y + view.h) {  // ряд кнопок Up / Down
      if (maxS) move(x < area.x + area.w / 2 ? -step : step);
      return;
    }
  } else if (maxS) {
    if (scrollArrow(view, false).has(x, y)) { move(-step); return; }
    if (scrollArrow(view, true).has(x, y)) { move(step); return; }
  }
  if (!view.has(x, y)) return;
  ap.tap(*this, Rect{view.x, view.y - scrollY, view.w, view.h}, x, y);
}

}  // namespace mof
