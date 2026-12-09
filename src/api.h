// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// MicroOF API: всё, что видят приложения. Железо скрыто за Hal.
#pragma once
#define MOF_NAME "Pi microOS"
#define MOF_VERSION "0.9.2"
#include <stdint.h>
#include <string>
#include <vector>
#include "mof_native.h"

namespace mof {

struct Rect {
  int x, y, w, h;
  bool has(int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
};

constexpr uint16_t rgb(int r, int g, int b) {
  return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
// Число символов в строке UTF-8 и обрезка по символам
inline int textLen(const std::string& s) {
  int n = 0;
  for (size_t i = 0; i < s.size(); i++) n += (s[i] & 0xC0) != 0x80;
  return n;
}
inline std::string textCut(const std::string& s, int max) {
  size_t i = 0;
  for (int n = 0; i < s.size(); i++)
    if ((s[i] & 0xC0) != 0x80 && n++ >= max) break;
  return s.substr(0, i);
}

struct Theme { uint16_t surface, surface2, text, muted; };
constexpr uint16_t ACCENT = rgb(139, 92, 246), WHITE = rgb(255, 255, 255);

// Реализуется отдельно для каждой платформы
// Фигура значка на сетке 16x16: прямоугольник со скруглением; ink 0 = белый, 1 = цвет значка
struct Shape { uint8_t x, y, w, h, r, ink; };

// Источник звука: платформа забирает отсчёты блоками (на Pico это делает второе ядро)
struct Source {
  virtual ~Source() {}
  virtual int render(int16_t* out, int n) = 0;  // 0 = конец
  virtual bool seek(int percent) = 0;           // 0..99
  virtual uint32_t length() const = 0;          // отсчётов
  virtual int rate() const = 0;
  virtual void refill() {}  // зовёт первое ядро из poll(): подготовить данные (чтение файла). render() вызывается на втором ядре и файлы не трогает
};

struct Hal {
  virtual int width() = 0;
  virtual int height() = 0;
  virtual void setPortrait(bool portrait) = 0;
  virtual void fill(Rect r, uint16_t color, int radius) = 0;
  virtual void text(int x, int y, const char* s, uint16_t color) = 0;  // шрифт 6x8, ASCII
  // Блок пикселей RGB565, строки подряд без пропусков. Если платформа не умеет быстро, рисуем полосками
  virtual void blit(int x, int y, int w, int h, const uint16_t* px) {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w;) {
        int k = i;
        while (k < w && px[j * w + k] == px[j * w + i]) k++;
        fill({x + i, y + j, k - i, 1}, px[j * w + i], 0);
        i = k;
      }
  }
  virtual bool touch(int& x, int& y) = 0;
  virtual void backlight(int percent) = 0;
  virtual void tone(int pin, int hz, int ms, int volume) = 0;
  virtual uint32_t millis() = 0;
  virtual const char* arch() = 0;
  // Компоненты: microSD (файлы с префиксом "sd:") и цифровой выход
  virtual bool sdMount(bool on, int csPin) = 0;
  virtual void pin(int number, bool high) = 0;
  // port: 0, 1 или 2 (любые пины). Возвращает nullptr или текст причины отказа
  virtual const char* sdConnect(int port, int sck, int mosi, int miso, int cs) {
    (void)port; (void)sck; (void)mosi; (void)miso;
    return sdMount(true, cs) ? nullptr : "No card found";
  }
  // Кусок звука: 8 бит, моно. Платформа ставит его в очередь или играет сразу
  // bits: разрядность выхода, зависит от типа динамика (8..10)
  virtual bool pcm(const int16_t*, int, int, int) { return false; }
  virtual bool bridge(int) { return true; }  // второй пин динамика в противофазе, -1 = нет
  // Музыка из синтезатора (MM, MIDI): играет в фоне, пока работают программы. s принадлежит платформе
  // slot >= 0 — номер музыки (до трёх одновременно), -1 — нет места или ошибка
  virtual int streamStart(Source* s, int kind, int volume, int boost, int bits, bool loop) { (void)kind; (void)volume; (void)boost; (void)bits; (void)loop; delete s; return -1; }
  virtual void streamStop(int slot = -1) { (void)slot; }  // -1 = вся музыка
  virtual bool streaming(int slot = -1) { (void)slot; return false; }
  virtual void streamPump() {}  // раз за цикл poll(): подкачать данные играющей музыки
  virtual bool canStream() { return false; }  // true: музыка играет в фоне (wav тоже)
  virtual uint32_t streamPos(int slot = 0) { (void)slot; return 0; }  // сыграно отсчётов
  virtual bool pcmBlocks() { return true; }  // false: pcm() только ставит звук в очередь
  virtual bool backlightPin(int) { return false; }  // false = пин не годится
  // Выполнить нативный код; false = эта платформа не умеет
  virtual bool native(const std::string&, const MofApi&, int, int, int, int&) { return false; }  // для пакетов .mof
  // Чтение куска файла (для картинок без загрузки в память целиком)
  virtual int readAt(const std::string& name, uint32_t at, uint8_t* buf, int len) {
    std::string d;
    if (!read(name, d) || at > d.size()) return -1;
    int n = 0;
    while (n < len && at + n < d.size()) { buf[n] = uint8_t(d[at + n]); n++; }
    return n;
  }
  virtual void closeRead() {}
  virtual bool usbDisk() { return false; }     // отдать флеш компьютеру, вернуться после отключения
  virtual bool bootloader() { return false; }  // перезагрузка в режим прошивки
  virtual int freeRam() { return -1; }         // КБ свободной кучи
  virtual int analog(int) { return -1; }   // 0..4095, -1 = нет такого входа
  virtual int readPin(int) { return -1; }  // вход с подтяжкой: 0 = замкнут на землю
  virtual void clip(const Rect*) {}
  // Набор программ прошивки: 0 минимальный, 1 средний
  virtual int edition() { return 1; }
  // Питание: -1 = платформа не умеет измерять
  virtual int supplyMv() { return -1; }
  virtual int currentMa() { return -1; }
  virtual int chipTemp() { return -1000; }  // десятые доли градуса
  virtual int cpuMHz() { return -1; }
  virtual bool setCpuMHz(int) { return false; }
  // Сеть. На платах без радио остаются эти заглушки
  virtual bool hasWifi() { return false; }
  virtual bool hasBluetooth() { return false; }
  virtual const char* wifiConnect(const std::string&, const std::string&) { return "No Wi-Fi here"; }
  virtual std::string wifiInfo() { return "off"; }
  virtual bool httpGet(const std::string&, std::string&) { return false; }        // ограничить рисование (nullptr = весь экран)
  virtual void restart() = 0;
  virtual void powerOff() = 0;
  virtual void save(const char* key, int value) = 0;
  virtual int load(const char* key, int fallback) = 0;
  // Плоская файловая система
  virtual std::vector<std::string> list() = 0;
  virtual bool read(const std::string& name, std::string& data) = 0;
  virtual bool write(const std::string& name, const std::string& data) = 0;
  virtual bool remove(const std::string& name) = 0;
};

struct AudioService {
  virtual void beep(int hz, int ms) = 0;
};

class System;

struct App {
  virtual ~App() {}
  virtual const char* id() const = 0;    // имя для shell: run <id>
  virtual const char* name() const = 0;
  virtual const uint8_t* icon() const = 0;  // 8x8, 1 бит на пиксель
  virtual uint16_t color() const = 0;
  virtual const Shape* shapes(int& n) const { n = 0; return nullptr; }
  virtual int ram() const { return 12; }          // КБ, занимаемые запущенной программой
  virtual bool scrollable() const { return false; }  // страница может быть выше экрана: система добавит прокрутку
  virtual int scrollKey() const { return 0; }          // при смене значения прокрутка возвращается наверх
  virtual bool fullscreen() const { return false; }  // без тачбара, как на телефоне
  virtual std::string saveState() { return ""; }   // сохраняется при выгрузке из памяти
  virtual void loadState(System&, const std::string&) {}
  virtual void reset() {}                          // освободить память
  virtual bool hidden() const { return false; }  // не показывать на столе и в Run
  virtual bool openFile(System&, const std::string&) { return false; }
  virtual bool safe() const { return false; }  // доступно в аварийном режиме
  virtual void draw(System& os, Rect area) = 0;
  virtual void tap(System&, Rect, int, int) {}
  virtual bool drag(System&, Rect, int, int) { return false; }
  virtual void tick(System&, Rect) {}  // раз в секунду, пока программа на экране
  virtual void input(System&, const std::string&) {}  // ответ экранной клавиатуры
};

}  // namespace mof
