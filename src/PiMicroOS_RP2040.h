// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Платформа Pico для MicroOF. Подключать только из одного файла: самого скетча.
#pragma once
#include <Arduino.h>
#include <FatFS.h>
#include <FatFSUSB.h>
#include <SPI.h>
#include <SD.h>
#include <SdFat.h>
#include <SoftwareSPI.h>
#include <hardware/pwm.h>
#include <hardware/clocks.h>
#include <hardware/sync.h>
#include <algorithm>
#include "apps.h"
#include "native.h"
#include "demo_mm.h"
#include "demo_mid.h"
#include "mixer.h"
#include <stdlib.h>
#include <string.h>
#include <pico/stdlib.h>
#if defined(ARDUINO_RASPBERRY_PI_PICO_W) || defined(ARDUINO_RASPBERRY_PI_PICO_2W)
#include <WiFi.h>
#define MOF_HAS_WIFI 1
#else
#define MOF_HAS_WIFI 0
#endif

// Настройки: чтобы изменить, объяви #define в скетче ДО #include <PiMicroOS_RP2040.h>
#ifndef MOF_ST7735
#define MOF_ST7735 0
#endif
#ifndef MOF_TFT_CS
#define MOF_TFT_CS 0
#endif
#ifndef MOF_TFT_RST
#define MOF_TFT_RST 1
#endif
#ifndef MOF_TFT_DC
#define MOF_TFT_DC 2
#endif
#ifndef MOF_TOUCH_CS
#define MOF_TOUCH_CS 8
#endif
#ifndef MOF_SPK_PIN
#define MOF_SPK_PIN 3
#endif
#ifndef MOF_BL_PIN
#define MOF_BL_PIN 10
#endif
#ifndef MOF_TFT_HZ
#define MOF_TFT_HZ 27000000
#endif
#ifndef MOF_TOUCH_PRESSURE
#define MOF_TOUCH_PRESSURE 150
#endif
#ifndef MOF_EDITION
#define MOF_EDITION 1
#endif
#ifndef MOF_INA219
#define MOF_INA219 0
#endif
#include "display.h"
#if MOF_INA219
#include <Wire.h>
#endif

// ---- Звук: микшер (mixer.h) работает на втором ядре, loop1() вызывает его цикл ----
#ifndef MOF_MIXER
#define MOF_MIXER 1  // 0: старый режим, звук выводит первое ядро и блокирует экран
#endif
struct PicoOut : mof::AudioOut {
  int pin = -1, other = -1, bits = 9;
  static void on(int p, int bits) {
    gpio_set_function(p, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(p);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_wrap(slice, (1 << bits) - 1);
    pwm_set_enabled(slice, true);
  }
  void begin(int b) override { bits = b; on(pin, bits); if (other >= 0) on(other, bits); }
  void level(uint16_t v) override {
    pwm_set_gpio_level(pin, v);
    if (other >= 0) pwm_set_gpio_level(other, ((1 << bits) - 1) - v);  // противофаза: двойной размах
  }
  void end() override { pwm_set_gpio_level(pin, 0); if (other >= 0) pwm_set_gpio_level(other, 0); }
  uint32_t micros() override { return ::micros(); }
  void pause(uint32_t us) override { delayMicroseconds(us); }
  void barrier() override { __dmb(); }
};
static PicoOut mofOut;
static mof::Mixer mofMix;

class PicoHal : public mof::Hal {
  Display tft;

  // Калибровка по трём точкам: левый верх, правый верх, левый низ
  struct Cal { int16_t swap, x0, x1, y0, y1; };
  Cal cal = {0, 0, 4095, 0, 4095};
  void waitPoint(int px, int py, int& rx, int& ry) {
    tft.rect(0, 0, tft.width(), tft.height(), 0);
    tft.text(20, tft.height() / 2, "Touch the cross", 0xFFFF);
    tft.rect(px - 7, py, 15, 1, 0xF81F);
    tft.rect(px, py - 7, 1, 15, 0xF81F);
    int x, y;
    while (tft.touchRaw(x, y)) delay(20);
    while (!tft.touchRaw(x, y)) delay(20);
    delay(80);
    if (!tft.touchRaw(rx, ry)) { rx = x; ry = y; }
    while (tft.touchRaw(x, y)) delay(20);
    delay(200);
  }
  void calibrate() {
    const int m = 12;
    int ax, ay, bx, by, cx, cy;
    for (;;) {
      waitPoint(m, m, ax, ay);
      waitPoint(tft.width() - 1 - m, m, bx, by);
      waitPoint(m, tft.height() - 1 - m, cx, cy);
      cal.swap = abs(by - ay) > abs(bx - ax);
      cal.x0 = cal.swap ? ay : ax;
      cal.x1 = cal.swap ? by : bx;
      cal.y0 = cal.swap ? ax : ay;
      cal.y1 = cal.swap ? cx : cy;
      if (abs(cal.x1 - cal.x0) > 500 && abs(cal.y1 - cal.y0) > 500) return;
    }
  }

  // Настройки и калибровка тача: маленькие файлы в /cfg (в list() не попадают)
  static String cfgPath(const char* key) { return String("/cfg/") + key; }
  bool cfgRead(const char* key, void* buf, size_t n) {
    File f = FatFS.open(cfgPath(key), "r");
    if (!f || f.size() != n) return false;
    return f.read((uint8_t*)buf, n) == n;
  }
  void cfgWrite(const char* key, const void* buf, size_t n) {
    File f = FatFS.open(cfgPath(key), "w");
    if (f) f.write((const uint8_t*)buf, n);
  }

 public:
  // Ход загрузки прямо на экране: если запуск остановится, видно на каком шаге
  void mark(int line, const char* msg) {
    tft.rect(0, line * 10, tft.width(), 10, 0);
    tft.text(2, line * 10 + 1, msg, 0xFFFF);
  }
  void init() {
    SPI.setRX(4);
    SPI.setSCK(6);
    SPI.setTX(7);
    SPI.begin();
    pinMode(MOF_BL_PIN, OUTPUT);
    digitalWrite(MOF_BL_PIN, HIGH);
    Serial.println("boot: screen");
    tft.init();  // экран первым: если дальше что-то зависнет, он хотя бы будет настроен
    tft.rect(0, 0, tft.width(), tft.height(), 0);
    mark(0, "Pi microOS: screen ok");
    Serial.println("boot: files");
    if (!FatFS.begin()) {
      mark(1, "Formatting files, wait 1 min...");  // первый запуск на чистой флеш-памяти
      FatFS.format();
      if (!FatFS.begin()) { Serial.println("FatFS error"); mark(1, "FatFS error"); }
    }
    FatFS.mkdir("/cfg");
    mark(1, "files ok");
    Serial.println("boot: files ok");
  }
  void setPortrait(bool portrait) override {
    tft.rotate(portrait);
    const char* key = portrait ? "calP" : "calL";
    if (!cfgRead(key, &cal, sizeof cal)) {
      calibrate();
      cfgWrite(key, &cal, sizeof cal);
    }
    tft.rect(0, 0, tft.width(), tft.height(), 0);
  }
  int width() override { return tft.width(); }
  int height() override { return tft.height(); }
  void fill(mof::Rect r, uint16_t c, int rad) override { tft.roundRect(r.x, r.y, r.w, r.h, rad, c); }
  void text(int x, int y, const char* s, uint16_t c) override { tft.text(x, y, s, c); }
  void blit(int x, int y, int w, int h, const uint16_t* px) override { tft.blit(x, y, w, h, px); }
  bool touch(int& x, int& y) override {
    int rx, ry;
    if (!tft.touchRaw(rx, ry)) return false;
    if (cal.swap) { int t = rx; rx = ry; ry = t; }
    const int m = 12;
    x = m + long(rx - cal.x0) * (tft.width() - 1 - 2 * m) / (cal.x1 - cal.x0);
    y = m + long(ry - cal.y0) * (tft.height() - 1 - 2 * m) / (cal.y1 - cal.y0);
    x = constrain(x, 0, tft.width() - 1);
    y = constrain(y, 0, tft.height() - 1);
    return true;
  }
  int bl = MOF_BL_PIN, level = 100;
  // Яркость: ШИМ 0..3,3 В; квадратичная кривая, чтобы низ шкалы был почти тёмным
  void backlight(int p) override {
    level = p;
    int duty = p * p * 255 / 10000;
    analogWrite(bl, p > 0 && duty < 1 ? 1 : duty);
  }
  bool backlightPin(int p) override {
    if (p != MOF_BL_PIN && (pinProblem(p) || p == 4 || p == 6 || p == 7 || (speakerPin && p == *speakerPin))) return false;
    if (p != bl) { pinMode(bl, INPUT); bl = p; backlight(level); }
    return true;
  }
  void tone(int pin, int hz, int ms, int vol) override {
#if MOF_MIXER
    // играет музыка или поток: сигнал подмешивается вторым ядром, не блокируя программу
    if (mofMix.active()) { mofMix.beep(mofOut, hz, ms, vol); return; }
#endif
    // громкость задаётся скважностью; вызов короткий и блокирующий
    int period = 1000000 / hz, high = period * vol / 200;
    pinMode(pin, OUTPUT);
    int other = second != pin ? second : -1;
    if (other >= 0) pinMode(other, OUTPUT);
    for (long i = 0; i < (long)ms * 1000 / period; i++) {
      digitalWrite(pin, HIGH);
      if (other >= 0) digitalWrite(other, LOW);
      delayMicroseconds(high);
      digitalWrite(pin, LOW);
      if (other >= 0) digitalWrite(other, HIGH);
      delayMicroseconds(period - high);
    }
    if (other >= 0) digitalWrite(other, LOW);
  }
  uint32_t millis() override { return ::millis(); }
  const char* arch() override { return "rp2040"; }
  // microSD на том же SPI0; имена "sd:x" лежат на карте
  bool card = false;
  SoftwareSPI* soft = nullptr;
  bool sdMount(bool on, int cs) override {
    if (on) return !sdConnect(0, 0, 0, 0, cs);
    closeRead();
    if (card) sdfs.end();
    card = false;
    return false;
  }
  static bool in(int pin, std::initializer_list<int> set) {
    for (int p : set)
      if (p == pin) return true;
    return false;
  }
  static const char* pinProblem(int p) {
    if (p < 0 || p > 28 || (p > 22 && p < 26)) return "Pico has no such pin";
    if (p == MOF_TFT_CS || p == MOF_TFT_RST || p == MOF_TFT_DC || p == MOF_TOUCH_CS || p == MOF_BL_PIN) return "Pin is used by screen";
    return nullptr;
  }
  // Проверка карты без библиотеки: ручной SPI на ~100 кГц. nullptr = карта отвечает и инициализируется
  char sdMsg[96];
  static uint8_t sdByte(int sck, int mosi, int miso, uint8_t v) {
    uint8_t r = 0;
    for (int i = 0; i < 8; i++) {
      digitalWrite(mosi, v & 0x80 ? HIGH : LOW);
      v <<= 1;
      delayMicroseconds(5);
      digitalWrite(sck, HIGH);
      delayMicroseconds(5);
      r = r << 1 | (digitalRead(miso) ? 1 : 0);
      digitalWrite(sck, LOW);
    }
    return r;
  }
  static uint8_t sdCmd(int cs, int sck, int mosi, int miso, uint8_t cmd, uint32_t arg, uint8_t crc, uint8_t* tail = nullptr) {
    sdByte(sck, mosi, miso, 0xFF);
    digitalWrite(cs, LOW);
    sdByte(sck, mosi, miso, 0xFF);
    sdByte(sck, mosi, miso, 0x40 | cmd);
    for (int s = 24; s >= 0; s -= 8) sdByte(sck, mosi, miso, arg >> s);
    sdByte(sck, mosi, miso, crc);
    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && r == 0xFF; i++) r = sdByte(sck, mosi, miso, 0xFF);
    if (tail && r <= 1)
      for (int i = 0; i < 4; i++) tail[i] = sdByte(sck, mosi, miso, 0xFF);
    digitalWrite(cs, HIGH);
    sdByte(sck, mosi, miso, 0xFF);
    return r;
  }
  const char* sdProbe(int cs, int sck, int mosi, int miso) {
    pinMode(cs, OUTPUT);
    digitalWrite(cs, HIGH);
    pinMode(sck, OUTPUT);
    digitalWrite(sck, LOW);
    pinMode(mosi, OUTPUT);
    digitalWrite(mosi, HIGH);
    // Шаг 1: проводка. CS вверху -> карта не должна держать MISO, он следует за подтяжкой
    pinMode(miso, INPUT_PULLUP);
    delay(2);
    bool up = digitalRead(miso);
    digitalWrite(mosi, LOW);
    delay(1);
    bool upMosiLow = digitalRead(miso);
    digitalWrite(mosi, HIGH);
    pinMode(miso, INPUT_PULLDOWN);
    delay(2);
    bool down = digitalRead(miso);
    pinMode(miso, INPUT_PULLUP);
    delay(2);
    if (!up && !down) return "1: MISO stuck LOW (GND short/5V power?)";
    if (up && down) return "1: MISO stuck HIGH (short to 3V3)";
    if (up && !upMosiLow) return "1: MISO wired to MOSI (swapped?)";
    // Шаг 2: модуль на связи, зовём карту
    for (int i = 0; i < 10; i++) sdByte(sck, mosi, miso, 0xFF);  // 80 тактов с CS вверху
    uint8_t r = 0xFF;
    for (int t = 0; t < 5 && r != 1; t++) r = sdCmd(cs, sck, mosi, miso, 0, 0, 0x95);
    if (r != 1) {
      if (r == 0xFF) snprintf(sdMsg, sizeof sdMsg, "2: wires ok, card silent: no card/CS/dirt");
      else snprintf(sdMsg, sizeof sdMsg, "2: bad reply %02X (want 01): noise/power", r);
      return sdMsg;
    }
    uint8_t e[4] = {0, 0, 0, 0};
    r = sdCmd(cs, sck, mosi, miso, 8, 0x1AA, 0x87, e);
    bool v2 = r == 1;
    if (v2 && (e[2] != 1 || e[3] != 0xAA)) return "3: card answers, CMD8 echo bad: noise";
    uint8_t r55 = 0xFF, r8 = v2 ? 1 : r;
    for (int i = 0; i < 300; i++) {
      r55 = sdCmd(cs, sck, mosi, miso, 55, 0, 0x65);
      r = sdCmd(cs, sck, mosi, miso, 41, v2 ? 0x40000000 : 0, 0x77);
      if (r == 0) break;
      delay(10);
    }
    if (r != 0) {
      snprintf(sdMsg, sizeof sdMsg, "4: init fail 3s: CMD8=%02X CMD55=%02X ACMD41=%02X", r8, r55, r);
      return sdMsg;
    }
    return nullptr;
  }
  // ---- microSD напрямую через SdFat: FAT16/FAT32/exFAT, карты без таблицы разделов, коды ошибок ----
  SdFs sdfs;
  FsFile rdc;
  static bool isCard(const std::string& n) { return n.compare(0, 3, "sd:") == 0; }
  bool sdOpen(int cs, HardwareSPI* spi) {
    static const uint32_t hz[3] = {4000000UL, 1000000UL, 300000UL};  // от быстрой к медленной
    uint8_t code = 0;
    uint32_t data = 0;
    sdMsg[0] = 0;
    digitalWrite(MOF_TFT_CS, HIGH);
    digitalWrite(MOF_TOUCH_CS, HIGH);
    for (int i = 0; i < 3; i++) {
      sdfs.end();
      if (sdfs.cardBegin(SdSpiConfig(cs, SHARED_SPI, hz[i], spi))) {
        static const uint8_t parts[5] = {1, 0, 2, 3, 4};  // 0 = карта без таблицы разделов
        for (uint8_t p : parts)
          if (sdfs.FsVolume::begin(sdfs.card(), true, p)) return true;
        snprintf(sdMsg, sizeof sdMsg, "Card OK, but not FAT/exFAT: format it");
        sdfs.end();
        return false;
      }
      if (sdfs.card()) { code = sdfs.card()->errorCode(); data = sdfs.card()->errorData(); }
    }
    sdfs.end();
    switch (code) {
      case SD_CARD_ERROR_CMD0: snprintf(sdMsg, sizeof sdMsg, "No reply: CS, MISO, power or pins"); break;
      case SD_CARD_ERROR_CMD8: snprintf(sdMsg, sizeof sdMsg, "CMD8 failed: noise or bad card"); break;
      case SD_CARD_ERROR_ACMD41: snprintf(sdMsg, sizeof sdMsg, "Init timeout (ACMD41): power?"); break;
      case SD_CARD_ERROR_CMD58: snprintf(sdMsg, sizeof sdMsg, "OCR read failed (CMD58)"); break;
      default: snprintf(sdMsg, sizeof sdMsg, "SD error %02X/%02X", code, (unsigned)(data & 255)); break;
    }
    return false;
  }
  bool cardPath(const std::string& n, String& p) {
    std::string bare = n.substr(3);
    if (!card || bare.empty() || bare.size() > 96 || bare.find('/') != std::string::npos || bare.find("..") != std::string::npos) return false;
    p = "/";
    for (char c : bare) p += c == '>' ? '/' : c;
    if (p.endsWith("/")) p.remove(p.length() - 1);
    return true;
  }
  bool sdRead(const std::string& n, std::string& d) {
    String p;
    if (!cardPath(n, p) || n.back() == '>') return false;
    FsFile f = sdfs.open(p.c_str(), O_RDONLY);
    if (!f || f.isDir() || f.fileSize() > MAX_FILE) return false;
    d.resize(f.fileSize());
    bool ok = d.empty() || f.read(&d[0], d.size()) == (int)d.size();
    f.close();
    return ok;
  }
  int sdReadAt(const std::string& n, uint32_t at, uint8_t* buf, int len) {
    String p;
    if (!cardPath(n, p)) return -1;
    if (!rdc || openName != n) {
      closeRead();
      rdc = sdfs.open(p.c_str(), O_RDONLY);
      openName = n;
    }
    if (!rdc || !rdc.seekSet(at)) return -1;
    return rdc.read(buf, len);
  }
  bool sdWrite(const std::string& n, const std::string& d) {
    String p;
    if (!cardPath(n, p) || d.size() > MAX_FILE) return false;
    closeRead();
    if (n.back() == '>') return sdfs.exists(p.c_str()) || sdfs.mkdir(p.c_str(), true);
    int s = p.lastIndexOf('/');
    if (s > 0) sdfs.mkdir(p.substring(0, s).c_str(), true);
    FsFile f = sdfs.open(p.c_str(), O_WRONLY | O_CREAT | O_TRUNC);
    if (!f) return false;
    size_t w = d.empty() ? 0 : f.write(d.data(), d.size());
    f.close();
    return w == d.size();
  }
  bool sdRemove(const std::string& n) {
    String p;
    if (!cardPath(n, p)) return false;
    closeRead();
    return n.back() == '>' ? sdfs.rmdir(p.c_str()) : sdfs.remove(p.c_str());
  }
  void sdScan(const String& path, const std::string& prefix, std::vector<std::string>& out, int depth) {
    FsFile dir = sdfs.open(path.c_str(), O_RDONLY);
    if (!dir || !dir.isDir()) return;
    FsFile e;
    while (out.size() < 200 && e.openNext(&dir, O_RDONLY)) {
      char nm[64];
      e.getName(nm, sizeof nm);
      bool isDirectory = e.isDir();
      e.close();
      String f = nm;
      if (f.startsWith(".") || f == "System Volume Information") continue;
      std::string n = prefix + nm;
      if (isDirectory) {
        out.push_back(n + ">");
        if (depth < 4) sdScan((depth ? path + "/" : path) + f, n + ">", out, depth + 1);
      } else out.push_back(n);
    }
  }
  const char* sdConnect(int port, int sck, int mosi, int miso, int cs) override {
    sdMount(false, cs);
    if (const char* e = pinProblem(cs)) return e;
    if (port != 0) {
      if (const char* e = pinProblem(sck)) return e;
      if (const char* e = pinProblem(mosi)) return e;
      if (const char* e = pinProblem(miso)) return e;
      if (sck == mosi || sck == miso || mosi == miso || cs == sck || cs == mosi || cs == miso) return "Pins must differ";
      if (in(sck, {4, 6, 7}) || in(mosi, {4, 6, 7}) || in(miso, {4, 6, 7})) return "Pins 4,6,7 are screen SPI";
    } else if (in(cs, {4, 6, 7})) return "CS is on screen SPI";
    if (port == 0) card = sdOpen(cs, &SPI);
    else if (port == 1) {
      if (!in(miso, {8, 12, 24, 28})) return "SPI1 MISO: 12 or 28";
      if (!in(sck, {10, 14, 26})) return "SPI1 SCK: 10, 14, 26";
      if (!in(mosi, {11, 15, 27})) return "SPI1 MOSI: 11, 15, 27";
      SPI1.end();
      SPI1.setRX(miso);
      SPI1.setSCK(sck);
      SPI1.setTX(mosi);
      card = sdOpen(cs, &SPI1);
    } else {
      // Шаги 1 и 2 (проводка, ответ карты) критичны. Сбой инициализации в ручной проверке не останавливает:
      // SdFat делает её по-своему и часто справляется там, где ручная не прошла
      char note[64] = "";
      if (const char* e = sdProbe(cs, sck, mosi, miso)) {
        if (e[0] == '1' || e[0] == '2') return e;
        snprintf(note, sizeof note, "%s", e);
      }
      delete soft;
      soft = new SoftwareSPI(sck, miso, mosi);
      card = sdOpen(cs, soft);
      if (!card && note[0]) {
        static char both[160];
        snprintf(both, sizeof both, "SdFat: %s | %s", sdMsg, note);
        return both;
      }
    }
    return card ? nullptr : sdMsg;
  }
  // Звук: ШИМ на пине динамика, отсчёты выдаются по таймеру micros()
  bool pcm(const int16_t* d, int n, int rate, int bits) override {
    int pin = speakerPin ? *speakerPin : MOF_SPK_PIN;
    if (pinProblem(pin) || rate <= 0 || bits < 4 || bits > 12) return false;
#if MOF_MIXER
    mixPins(bits, 1);
    mofMix.bits = bits;
    return mofMix.pcm(mofOut, d, n, rate);
#else
    gpio_set_function(pin, GPIO_FUNC_PWM);
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_set_clkdiv(slice, 1.0f);
    pwm_set_wrap(slice, (1 << bits) - 1);
    pwm_set_enabled(slice, true);
    int other = second != pin ? second : -1;
    if (other >= 0) {
      gpio_set_function(other, GPIO_FUNC_PWM);
      uint s2 = pwm_gpio_to_slice_num(other);
      pwm_set_clkdiv(s2, 1.0f);
      pwm_set_wrap(s2, (1 << bits) - 1);
      pwm_set_enabled(s2, true);
    }
    uint32_t start = micros();
    for (int i = 0; i < n; i++) {
      while (micros() - start < uint64_t(i) * 1000000 / rate) {}
      uint16_t v = uint16_t(int(d[i]) + 32768) >> (16 - bits);
      pwm_set_gpio_level(pin, v);
      if (other >= 0) pwm_set_gpio_level(other, ((1 << bits) - 1) - v);  // противофаза: двойной размах
    }
    if (other >= 0) pwm_set_gpio_level(other, 0);
    pwm_set_gpio_level(pin, 0);
    return true;
#endif
  }
  // ---- музыка MM/MIDI играет на втором ядре, программы продолжают работать ----
  void mixPins(int bits, int kind) {
    int pin = speakerPin ? *speakerPin : MOF_SPK_PIN;
    mofOut.pin = pin;
    mofOut.other = second != pin ? second : -1;
    mofMix.bits = bits >= 4 && bits <= 12 ? bits : kind == 0 ? 8 : kind == 1 ? 9 : 10;
  }
  int streamStart(mof::Source* s, int kind, int volume, int boost, int bits, bool loop) override {
    if (!s) return -1;
#if !MOF_MIXER
    delete s;
    return -1;  // без микшера музыка MM/MIDI недоступна
#endif
    if (pinProblem(speakerPin ? *speakerPin : MOF_SPK_PIN)) { delete s; return -1; }
    mixPins(bits, kind);
    return mofMix.start(mofOut, s, volume * boost / 100, loop, kind == 0);
  }
  void streamStop(int slot = -1) override { mofMix.stop(mofOut, slot); }
  bool streaming(int slot = -1) override { return mofMix.playing(slot); }
  void streamPump() override { mofMix.pump(); }
  bool canStream() override { return MOF_MIXER; }
  uint32_t streamPos(int slot = 0) override { return mofMix.ch[slot < 0 || slot > 2 ? 0 : slot].played; }
  const int* speakerPin = nullptr;
  int second = -1;
  bool bridge(int p) override {
    if (p >= 0 && (pinProblem(p) || p == 4 || p == 6 || p == 7 || p == bl || (speakerPin && p == *speakerPin))) return false;
    if (second >= 0 && second != p) pinMode(second, INPUT);
    second = p;
    return true;
  }
  void pin(int n, bool high) override {
    if (pinProblem(n) || n == 4 || n == 6 || n == 7) return;  // пины экрана не трогаем
    pinMode(n, OUTPUT);
    digitalWrite(n, high);
  }
  // Папки MicroOF ("папка>файл") лежат на диске как настоящие папки, их видно с компьютера
  static const size_t MAX_FILE = 65536;
  FS* where(const std::string& n, String& path) {
    bool onCard = n.compare(0, 3, "sd:") == 0;
    std::string bare = onCard ? n.substr(3) : n;
    if (bare.empty() || bare.size() > 96 || bare.find('/') != std::string::npos || bare.find("..") != std::string::npos || (onCard && !card)) return nullptr;
    path = "/";
    for (char c : bare) path += c == '>' ? '/' : c;
    if (path.endsWith("/")) path.remove(path.length() - 1);
    if (onCard) return &SDFS;
    return &FatFS;
  }
  static void scan(FS& fs, const String& path, const std::string& prefix, std::vector<std::string>& out, int depth) {
    Dir d = fs.openDir(path);
    while (d.next() && out.size() < 200) {
      String f = d.fileName();
      if (f.startsWith(".") || f == "System Volume Information" || (depth == 0 && f == "cfg")) continue;
      std::string n = prefix + f.c_str();
      if (d.isDirectory()) {
        out.push_back(n + ">");
        if (depth < 4) scan(fs, (depth ? path + "/" : path) + f, n + ">", out, depth + 1);
      } else out.push_back(n);
    }
  }
  std::vector<std::string> list() override {
    std::vector<std::string> out;
    scan(FatFS, "/", "", out, 0);
    if (card) sdScan("/", "sd:", out, 0);
    std::sort(out.begin(), out.end());
    return out;
  }
  bool read(const std::string& n, std::string& d) override {
    d.clear();
    if (isCard(n)) return sdRead(n, d);
    String p;
    FS* fs = where(n, p);
    if (!fs || n.back() == '>' || !fs->exists(p)) return false;
    File f = fs->open(p, "r");
    if (!f || f.size() > MAX_FILE) return false;
    d.resize(f.size());
    return d.empty() || f.read((uint8_t*)&d[0], d.size()) == (int)d.size();
  }
  int readAt(const std::string& n, uint32_t at, uint8_t* buf, int len) override {
    if (isCard(n)) return sdReadAt(n, at, buf, len);
    String p;
    FS* fs = where(n, p);
    if (!fs) return -1;
    if (!rd || openName != n) {
      rd = fs->open(p, "r");
      openName = n;
    }
    if (!rd || !rd.seek(at)) return -1;
    return rd.read(buf, len);
  }
  void closeRead() override {
    if (rd) rd.close();
    if (rdc) rdc.close();
    openName.clear();
  }
  File rd;
  std::string openName;
  bool write(const std::string& n, const std::string& d) override {
    if (isCard(n)) return sdWrite(n, d);
    String p;
    FS* fs = where(n, p);
    if (!fs || d.size() > MAX_FILE) return false;
    closeRead();
    for (int i = p.indexOf('/', 1); i > 0; i = p.indexOf('/', i + 1)) fs->mkdir(p.substring(0, i));
    if (n.back() == '>') return fs->exists(p) || fs->mkdir(p);
    File f = fs->open(p, "w");
    return f && f.write((const uint8_t*)d.data(), d.size()) == d.size();
  }
  bool remove(const std::string& n) override {
    if (isCard(n)) return sdRemove(n);
    String p;
    FS* fs = where(n, p);
    if (!fs) return false;
    closeRead();
    return n.back() == '>' ? fs->rmdir(p) : fs->remove(p);
  }
  // USB-диск: пока флеш отдана компьютеру, прошивка к ней не прикасается
  static volatile bool pcHolds;
  static void usbPlug(uint32_t) { pcHolds = true; FatFS.end(); }
  static void usbUnplug(uint32_t) { FatFS.begin(); pcHolds = false; }
  static bool usbReady(uint32_t) { return true; }
  void screen(const char* a, const char* b, const char* button) {
    tft.roundRect(0, 0, tft.width(), tft.height(), 0, 0);
    tft.text(6, 10, "USB disk", 0xFFFF);
    tft.text(6, 30, a, 0xFFFF);
    tft.text(6, 44, b, 0x9CF3);
    if (button) {
      tft.roundRect(6, tft.height() - 34, tft.width() - 12, 28, 8, 0x8AFE);
      tft.text(tft.width() / 2 - 3 * (int)strlen(button), tft.height() - 24, button, 0xFFFF);
    }
  }
  bool usbDisk() override {
    closeRead();
    int x, y;
    while (touch(x, y)) delay(20);
    pcHolds = false;
    FatFS.end();
    FatFSUSB.onPlug(usbPlug);
    FatFSUSB.onUnplug(usbUnplug);
    FatFSUSB.driveReady(usbReady);
    FatFSUSB.begin();
    int shown = -1;
    for (;;) {
      int state = pcHolds;
      if (state != shown) {
        shown = state;
        if (state) screen("PC is using the disk", "Eject it on the PC", nullptr);
        else screen("Open the new drive on PC", "Copy files, then eject", "Done");
      }
      if (!pcHolds && touch(x, y) && y > tft.height() - 40) break;
      delay(30);
    }
    FatFSUSB.end();
    FatFS.end();
    FatFS.begin();
    while (touch(x, y)) delay(20);
    return true;
  }
  bool bootloader() override {
    screen("Boot mode", "Copy new .uf2 to RPI-RP2", nullptr);
    delay(800);
    FatFS.end();
    rp2040.rebootToBootloader();
    return true;
  }
  int freeRam() override { return rp2040.getFreeHeap() / 1024; }
  int edition() override { return MOF_EDITION; }
  // Питание. VSYS измеряется только на обычной Pico: на Pico W вывод GP29 занят радиомодулем
  int supplyMv() override {
#if MOF_HAS_WIFI
    return -1;
#else
    analogReadResolution(12);
    return int(analogRead(29) * 9900L / 4095);
#endif
  }
  int currentMa() override {
#if MOF_INA219
    static bool started = false;
    if (!started) { Wire.setSDA(20); Wire.setSCL(21); Wire.begin(); started = true; }
    Wire.beginTransmission(0x40);
    Wire.write(0x01);  // напряжение на шунте, шаг 10 мкВ
    if (Wire.endTransmission() != 0 || Wire.requestFrom(0x40, 2) != 2) return -1;
    int raw = Wire.read() << 8;
    raw |= Wire.read();
    int ma = int16_t(raw) / 10;
    return ma < 0 ? -ma : ma;
#else
    return -1;
#endif
  }
  int chipTemp() override { return int(analogReadTemp() * 10); }
  int cpuMHz() override { return rp2040.f_cpu() / 1000000; }
  bool setCpuMHz(int m) override { return m >= 48 && m <= 200 && set_sys_clock_khz(m * 1000, false); }
#if MOF_HAS_WIFI
  bool hasWifi() override { return true; }
  bool hasBluetooth() override { return true; }
  const char* wifiConnect(const std::string& name, const std::string& pass) override {
    if (name.empty()) return "Enter network name";
    WiFi.mode(WIFI_STA);
    WiFi.begin(name.c_str(), pass.empty() ? nullptr : pass.c_str());
    for (int i = 0; i < 100 && WiFi.status() != WL_CONNECTED; i++) delay(100);
    return WiFi.status() == WL_CONNECTED ? nullptr : "Connection failed";
  }
  std::string wifiInfo() override {
    if (WiFi.status() != WL_CONNECTED) return "off";
    return std::string(WiFi.localIP().toString().c_str());
  }
  // Простой HTTP/1.0 GET без шифрования, не больше 24 КБ
  bool httpGet(const std::string& url, std::string& out) override {
    if (WiFi.status() != WL_CONNECTED || url.compare(0, 7, "http://")) return false;
    size_t slash = url.find('/', 7);
    std::string host = url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
    std::string path = slash == std::string::npos ? "/" : url.substr(slash);
    int port = 80;
    size_t colon = host.find(':');
    if (colon != std::string::npos) { port = atoi(host.c_str() + colon + 1); host.erase(colon); }
    WiFiClient c;
    if (!c.connect(host.c_str(), port)) return false;
    std::string ask = "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nConnection: close\r\n\r\n";
    c.write((const uint8_t*)ask.data(), ask.size());
    std::string all;
    uint32_t last = millis();
    while ((c.connected() || c.available()) && millis() - last < 5000 && all.size() < 26 * 1024) {
      uint8_t buf[256];
      int n = c.read(buf, sizeof buf);
      if (n > 0) { all.append((const char*)buf, n); last = millis(); }
      else delay(5);
    }
    c.stop();
    size_t body = all.find("\r\n\r\n");
    if (body == std::string::npos) return false;
    out = all.substr(body + 4);
    return true;
  }
#endif
  // Нативные пакеты: образ загружается в RAM один раз и остаётся там
  struct Image { std::string payload; uint8_t* mem; uint32_t entry; };
  std::vector<Image> images;
  bool native(const std::string& payload, const MofApi& api, int ev, int x, int y, int& result) override {
    Image* im = nullptr;
    for (auto& i : images)
      if (i.payload == payload) im = &i;
    if (!im) {
      size_t n = mof::nativeSize(payload);
      if (!n || images.size() >= 4) return false;
      uint8_t* mem = (uint8_t*)malloc(n);
      uint32_t entry = 0;
      if (!mem || !mof::nativeLoad(payload, mem, (uint32_t)mem, entry)) { free(mem); return false; }
      __asm volatile("dsb\n isb");
      images.push_back({payload, mem, entry});
      im = &images.back();
    }
    MofEntry run = (MofEntry)((uint32_t)(im->mem + im->entry) | 1);  // бит Thumb
    result = run(&api, ev, x, y);
    return true;
  }
  void clip(const mof::Rect* r) override {
    if (r) tft.clip(r->x, r->y, r->w, r->h);
    else tft.clip(0, 0, 9999, 9999);
  }
  // Аналоговые входы Pico: только GP26, GP27, GP28
  int analog(int p) override {
    if (p < 26 || p > 28) return -1;
    analogReadResolution(12);
    return analogRead(p);
  }
  int readPin(int p) override {
    if (pinProblem(p) || p == 4 || p == 6 || p == 7) return -1;
    pinMode(p, INPUT_PULLUP);
    delayMicroseconds(5);
    return digitalRead(p);
  }
  void restart() override { rp2040.restart(); }
  void powerOff() override {
    tft.rect(0, 0, tft.width(), tft.height(), 0);
    analogWrite(bl, 0);
    tft.sleep();
    int x, y;
    while (tft.touchRaw(x, y)) delay(20);
    delay(300);
    while (!tft.touchRaw(x, y)) delay(50);  // касание включает снова
    rp2040.restart();
  }
  void save(const char* k, int v) override {
    int cur;
    if (cfgRead(k, &cur, sizeof cur) && cur == v) return;
    cfgWrite(k, &v, sizeof v);
  }
  int load(const char* k, int d) override {
    int v;
    return cfgRead(k, &v, sizeof v) ? v : d;
  }
};

volatile bool PicoHal::pcHolds = false;
static PicoHal hal;
static mof::System os(hal, MOF_SPK_PIN);

#if MOF_MIXER
void setup1() {}
volatile bool mofBootDone = false;  // второе ядро ждёт конца загрузки: файловая система и экран заняты только первым
void loop1() {
  if (!mofBootDone) { delay(5); return; }
  if (mofMix.active()) mofMix.step(mofOut);
  else delay(2);
}
#endif

inline void microofBegin() {
  Serial.begin(115200);
  Serial.println("Pi microOS 0.9.2");
  hal.init();
  hal.speakerPin = &os.speaker.pin;
  hal.mark(2, "apps...");
  mof::installDefaultApps(os);
  hal.mark(2, "apps ok");
  if (!hal.load("demo1", 0)) {  // один раз: положить пример музыки, чтобы Media было что играть
    hal.write("demo.mm", MOF_DEMO_MM);
    hal.save("demo1", 1);
  }
  if (!hal.load("demo2", 0)) {  // тестовый MIDI
    hal.write("demo.mid", std::string((const char*)MOF_DEMO_MID, sizeof MOF_DEMO_MID));
    hal.save("demo2", 1);
  }
  hal.mark(3, "start");
#if MOF_MIXER
  mofBootDone = true;
#endif
}
