// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#pragma once
#include <stdio.h>
#include "api.h"

namespace mof {

// Компонент (драйвер): однопиновый динамик, предоставляет AudioService
struct SpeakerComponent : AudioService {
  Hal& hal;
  int pin, volume = 60, kind = 1;  // 0 пищалка, 1 микродинамик, 2 динамик
  int bits = 0, buffer = 16, boost = 100;  // bits 0 = по типу; buffer в КБ; boost в процентах
  bool loop = false;
  int pin2 = -1;  // мостовое подключение: громче без деталей
  bool enabled = true;
  SpeakerComponent(Hal& h, int p) : hal(h), pin(p) {}
  void beep(int hz, int ms) override {
    if (enabled && volume > 0) hal.tone(pin, hz, ms, volume);
  }
};

class System {
 public:
  static constexpr int MAX_APPS = 14;
  static constexpr int RAM_KB = 160;  // память, отведённая программам
  bool sd = false, led = false, ledOn = false, sound = true;
  int sdPin = 5, ledPin = 22;
  bool sdAdded = false, sdAuto = false;
  int sdPort = 0, sdSck = 10, sdMosi = 11, sdMiso = 12, click = 2;  // click: 0 нет, 1 короткий, 2 средний, 3 длинный
  std::string sdStatus = "Not connected";
  void connectSd();
  enum Menu { CLOSED, MAIN, POWER, QUICK, RUN };
  // Экстренный режим: выбор загрузки и текстовая консоль
  enum Screen { DESKTOP, RECOVERY, CONSOLE };
  Screen screen = DESKTOP;
  Hal& hal;
  SpeakerComponent speaker;
  int brightness = 100, blPin = -1;  // -1 = пин из настроек прошивки
  int sleepSec = 0, tapHz = 1200;
  bool gradient = false;
  // Длинные страницы (App::scrollable): 1 = стрелки и полоса сбоку, 0 = кнопки Up/Down внизу
  int scrollMode = 1;
  int scrollY = 0, contentH = 0, extent = 0, scrollOwner = -1, scrollKey = -1;
  bool scrolling = false;
  void touchExtent(int bottom) { if (scrolling && bottom > extent) extent = bottom; }
  std::string wall;  // картинка обоев, "" = нет
  void setWallpaper(const std::string& file);
  int mhz = 0;  // 0 = штатная частота
  int mvMin = -1, mvMax = -1, maMax = -1;
  // Статистика питания: график за последние 48 секунд, расход с запуска, лимит тока
  static const int HIST = 48;
  int hist[HIST] = {};   // мА (или мВ, если тока нет)
  int histN = 0, mwMax = 0, limitMa = 0;  // limitMa 0 = выключен
  long uAs = 0;          // мА*с; /3600 = мАч
  bool overLimit = false;
  uint32_t upSec = 0;
  void setClock(int mhz);
  bool dirty = false;               // сохранить после отпускания ползунка
  bool safeMode = false, light = false, portrait = false;
  Theme theme;

  System(Hal& h, int speakerPin);
  // Метрики: на маленьких экранах (160x128) всё компактнее
  int uiScale = 1;  // 0 мелкий (больше на экране), 1 обычный, 2 крупный
  bool smallScreen() { return (hal.width() < hal.height() ? hal.width() : hal.height()) < 200; }
  bool compact() { return smallScreen() || uiScale == 0; }
  bool large() { return !smallScreen() && uiScale == 2; }
  int rh() { return compact() ? 18 : large() ? 30 : 24; }
  int barSize() { return compact() ? 22 : large() ? 42 : 34; }
  // Джойстик и матричная клавиатура
  bool joy = false, joyFlipX = false, joyFlipY = false;
  int joyX = 26, joyY = 27, joyKey = 22, joySpeed = 1;
  int pad = 0;  // 0 нет, 3 = 4x3, 4 = 4x4
  int padRow[4] = {12, 13, 14, 15}, padCol[4] = {16, 17, 18, 19};
  int curX = -1, curY = -1;  // курсор; -1 = скрыт
  void moveCursor(int dx, int dy);
  void press();
  void padKey(char c);
  bool install(App& a);
  void begin();
  void poll();
  void tap(int x, int y);
  void draw();

  void run(int i);
  bool run(const std::string& id);
  bool openPackage(const std::string& file);
  bool openPicture(const std::string& file);
  void say(const char* text) { toast_ = text; }
  // Нативный код и фоновые компоненты (.mof, kind=component)
  bool runNative(const std::string& payload, Rect area, int event, int x, int y, int& result);
  std::vector<std::string> components();
  bool addComponent(const std::string& file);
  void removeComponent(const std::string& file);
  void close(int i);
  int count() const { return n_; }
  App& app(int i) { return *apps_[i]; }
  bool running(int i) const { return open_[i]; }
  bool allowed(int i) const { return !safeMode || apps_[i]->safe(); }
  AudioService* audio() { return safeMode || !sound ? nullptr : &speaker; }
  void persist();
  uint32_t hiddenMask = 0;  // скрытые пользователем программы
  bool shown(int i) const { return allowed(i) && !apps_[i]->hidden() && !(hiddenMask >> i & 1); }
  int ramUsed() const;
  void setSd(bool on);
  void setLed(bool on);
  void drawKeyboard(bool textOnly = false);
  int keyAt(int x, int y);  // символ, 8 = стереть, 10 = ввод, 1 = обработано, 0 = мимо
  Rect keyArea();
  int kbSize = 1;          // высота клавиатуры: 0 низкая, 1 средняя, 2 высокая
  bool kbHideKey = false;  // кнопка быстрого сворачивания вместо точки
  void setLight(bool on);
  void setRotation(bool toPortrait);
  void reboot(bool safe);
  void ask(App& who, const char* title, const std::string& initial, bool numbers = false);  // клавиатура

  // Интерфейс для приложений
  void row(Rect area, int i, const char* label, const char* value = "", bool on = false);
  int rowAt(Rect area, int y) { return (y - area.y - (compact() ? 1 : 3)) / rh(); }
  void button(Rect r, const char* label, bool on = false);
  // Элементы интерфейса
  void progress(Rect r, int percent);
  void slider(Rect r, const char* label, int percent);
  static int sliderValue(Rect r, int x);
  void check(Rect r, const char* label, bool on);
  void field(Rect r, const char* label, const char* value);
  Rect line(Rect area, int i) {
    Rect r{area.x + 3, area.y + (compact() ? 1 : 3) + i * rh(), area.w - 6, rh() - 2};
    touchExtent(r.y + r.h);
    return r;
  }
  void setBrightness(int percent);
  static Rect cell(Rect area, int cols, int rows, int i);
  static int cellAt(Rect area, int cols, int rows, int x, int y);
  void icon(Rect r, const App& a);
  void glyph(Rect r, const unsigned char* bits, uint16_t color);
  Rect appArea();
  // Прокрутка: страница рисуется в «виртуальном» прямоугольнике, сдвинутом на scrollY, с обрезкой по видимой части
  void drawApp(bool tick);
  void tapApp(int x, int y);
  Rect scrollArrow(Rect view, bool down);

  Rect menuRect();
  Rect slot(int k);  // кнопка тачбара, 0 = Пуск
  int active() const { return active_; }
  bool typing() const { return asker_ != nullptr; }

 private:
  App* apps_[MAX_APPS] = {};
  bool open_[MAX_APPS] = {};
  int n_ = 0, active_ = -1;
  Menu menu_ = CLOSED;
  bool down_ = false;
  bool swipe_ = false;  // касание на рабочем столе: тап решается при отпускании
  int sx_ = 0, sy_ = 0, lx_ = 0, ly_ = 0;
  int deskPages();
  bool kbMenu_ = false, kbMin_ = false;
  int page_ = 0;  // страница клавиатуры: abc, ABC, символы
  uint32_t second_ = 0;
  App* asker_ = nullptr;
  std::string title_, buf_;

  int listed() const;
  void pollInputs();
  void drawCursor();
  uint32_t ocFrom_ = 0;
  void samplePower();
  uint32_t joyAt_ = 0, idleFrom_ = 0;
  bool asleep_ = false;
  bool joyDown_ = false;
  char padDown_ = 0;
  bool side() { return hal.width() > hal.height(); }
  Rect bar();
  Rect desk();
  Rect iconCell(int k);
  Rect quickArea();
  std::vector<std::string> console_;
  void startComponents();
  void signalComponents(int event);
  uint32_t guardFrom_ = 0;
  bool guarded_ = false, componentsOn_ = false;
  std::string cmd_;
  std::vector<std::string> packages();
  int perPage();
  Rect moreButton();
  void deskIcon(int pos, const unsigned char* bits, uint16_t color, const char* label);
  bool deskTap(int x, int y);
  int deskPage_ = 0;
  void loadSettings();
  void drawRecovery();
  void drawConsole();
  void recoveryTap(int x, int y);
  void consoleTap(int x, int y);
  void consoleRun();
  void applyTheme();
  void wallpaper(Rect r);
  void drawBar();
  void drawDesk();
  void drawMenu();
  void drawKeys();
  void menuTap(int x, int y);
  void keysTap(int x, int y);
  bool full();
  void reclaim();
  void unload(int i);
  uint32_t used_[MAX_APPS] = {}, clock_ = 0;
  std::string toast_;
  void quickTap(int x, int y);
  void quickSlide(int x, int y);
};

}  // namespace mof
