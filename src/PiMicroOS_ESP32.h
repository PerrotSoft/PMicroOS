// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Платформа ESP32 для MicroOF (ESP32, S2, S3, C3; ядро Arduino-ESP32 2.x и 3.x). Подключать только из одного файла: самого скетча.
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <algorithm>
#include <stdlib.h>
#include <string.h>

// Настройки: чтобы изменить, объяви #define в скетче ДО #include "src/PiMicroOS_ESP32.h"
// Экран и тач на общей шине SPI (VSPI): SCK 18, MISO 19, MOSI 23
#ifndef MOF_SCK
#define MOF_SCK 18
#endif
#ifndef MOF_MISO
#define MOF_MISO 19
#endif
#ifndef MOF_MOSI
#define MOF_MOSI 23
#endif
#ifndef MOF_ST7735
#define MOF_ST7735 0
#endif
#ifndef MOF_TFT_CS
#define MOF_TFT_CS 5
#endif
#ifndef MOF_TFT_RST
#define MOF_TFT_RST 4
#endif
#ifndef MOF_TFT_DC
#define MOF_TFT_DC 2
#endif
#ifndef MOF_TOUCH_CS
#define MOF_TOUCH_CS 15
#endif
#ifndef MOF_BL_PIN
#define MOF_BL_PIN 22
#endif
#ifndef MOF_SPK_PIN
#define MOF_SPK_PIN 25  // GPIO25 и 26 у классического ESP32 — настоящий ЦАП
#endif
#ifndef MOF_TFT_HZ
#define MOF_TFT_HZ 40000000  // ESP32 справляется с 40 МГц, у Pico 27
#endif
#ifndef MOF_TOUCH_PRESSURE
#define MOF_TOUCH_PRESSURE 150
#endif
#ifndef MOF_EDITION
#define MOF_EDITION 2  // у ESP32 хватает памяти на среднюю редакцию
#endif
#ifndef MOF_BAT_PIN
#define MOF_BAT_PIN -1  // вход АЦП через делитель 1:2 для измерения батареи, -1 = нет
#endif
#ifndef MOF_INA219
#define MOF_INA219 0
#endif
#ifndef MOF_I2C_SDA
#define MOF_I2C_SDA 21
#endif
#ifndef MOF_I2C_SCL
#define MOF_I2C_SCL 22
#endif
#ifndef MOF_MIXER
#define MOF_MIXER 1
#endif
#if MOF_INA219
#include <Wire.h>
#endif
#define MOF_HAS_WIFI 1
#define MOF_SPI_WRITE(buf, n) SPI.writeBytes((const uint8_t*)(buf), (n))  // быстрее общего transfer
#include "apps.h"
#include "native.h"
#include "demo_mm.h"
#include "demo_mid.h"
#include "mixer.h"
#include "display.h"
#include <HTTPClient.h>

// ---- ШИМ: у ядра 3.x и 2.x разные вызовы ----
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
static void mofPwmAttach(int pin, int ch, int hz, int bits) { (void)ch; ledcAttach(pin, hz, bits); }
static void mofPwmWrite(int pin, int ch, int duty) { (void)ch; ledcWrite(pin, duty); }
static void mofPwmDetach(int pin) { ledcDetach(pin); pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
#else
static void mofPwmAttach(int pin, int ch, int hz, int bits) { ledcSetup(ch, hz, bits); ledcAttachPin(pin, ch); }
static void mofPwmWrite(int pin, int ch, int duty) { (void)pin; ledcWrite(ch, duty); }
static void mofPwmDetach(int pin) { ledcDetachPin(pin); pinMode(pin, OUTPUT); digitalWrite(pin, LOW); }
#endif

// ---- Звук: микшер (mixer.h) в отдельной задаче на ядре 0; Arduino loop() работает на ядре 1 ----
struct EspOut : mof::AudioOut {
  int pin = -1, other = -1, bits = 9;
  bool dac = false;
  static bool hasDac(int p) {
#if CONFIG_IDF_TARGET_ESP32
    return p == 25 || p == 26;
#else
    (void)p;
    return false;
#endif
  }
  void begin(int b) override {
    dac = hasDac(pin);
    bits = dac ? 8 : (b > 10 ? 10 : b);  // ЦАП 8 бит; ШИМ до 10 бит при частоте 78 кГц
    if (!dac) {
      mofPwmAttach(pin, 2, 78000, bits);
      if (other >= 0) mofPwmAttach(other, 3, 78000, bits);
    }
  }
  void level(uint16_t v) override {
    int top = (1 << bits) - 1;
    if (dac) {
      dacWrite(pin, v);
      if (other >= 0 && hasDac(other)) dacWrite(other, top - v);
    } else {
      mofPwmWrite(pin, 2, v);
      if (other >= 0) mofPwmWrite(other, 3, top - v);
    }
  }
  void end() override {
    if (dac) { dacWrite(pin, 128); if (other >= 0 && hasDac(other)) dacWrite(other, 128); }
    else { mofPwmDetach(pin); if (other >= 0) mofPwmDetach(other); }
  }
  uint32_t micros() override { return ::micros(); }
  void pause(uint32_t us) override { if (us >= 1000) delay(us / 1000); else delayMicroseconds(us); }
  void barrier() override { __sync_synchronize(); }
};
static EspOut mofOut;
static mof::Mixer mofMix;
static void mofAudioTask(void*) {
  for (;;) {
    if (mofMix.active()) mofMix.step(mofOut);
    else vTaskDelay(2);
  }
}

class EspHal : public mof::Hal {
  Display tft;
  Preferences prefs;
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
  // Настройки и калибровка: NVS (раздел Preferences), в list() не попадают
  bool cfgRead(const char* key, void* buf, size_t n) {
    return prefs.getBytesLength(key) == n && prefs.getBytes(key, buf, n) == n;
  }
  void cfgWrite(const char* key, const void* buf, size_t n) { prefs.putBytes(key, buf, n); }

 public:
  void init() {
    SPI.begin(MOF_SCK, MOF_MISO, MOF_MOSI);
    pinMode(MOF_BL_PIN, OUTPUT);
    digitalWrite(MOF_BL_PIN, HIGH);
    prefs.begin("microof", false);
    if (!LittleFS.begin(true)) Serial.println("LittleFS error");  // true: отформатировать при первом запуске
    tft.init();
    if (MOF_BL_PIN >= 0) mofPwmAttach(bl, 0, 5000, 8);
#if MOF_MIXER
    xTaskCreatePinnedToCore(mofAudioTask, "mofAudio", 4096, nullptr, 2, nullptr, 0);
#endif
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
  void backlight(int p) override {
    level = p;
    int duty = p * p * 255 / 10000;
    mofPwmWrite(bl, 0, p > 0 && duty < 1 ? 1 : duty);
  }
  // Свободные выводы ESP32: не флеш (6-11), не экран, не только-вход для вывода
  const char* pinProblem(int p, bool output = true) {
    if (p < 0 || p > 48 || (p >= 6 && p <= 11)) return "No such pin or flash pin";
    if (output && p >= 34 && p <= 39) return "Input-only pin";
    if (p == MOF_TFT_CS || p == MOF_TFT_RST || p == MOF_TFT_DC || p == MOF_TOUCH_CS || p == bl) return "Pin is used by screen";
    if (p == MOF_SCK || p == MOF_MISO || p == MOF_MOSI) return "Pin is screen SPI";
    return nullptr;
  }
  bool backlightPin(int p) override {
    if (p != MOF_BL_PIN && (pinProblem(p) || (speakerPin && p == *speakerPin))) return false;
    if (p != bl) { mofPwmDetach(bl); bl = p; mofPwmAttach(bl, 0, 5000, 8); backlight(level); }
    return true;
  }
  void tone(int pin, int hz, int ms, int vol) override {
#if MOF_MIXER
    if (mofMix.active()) { mofMix.beep(mofOut, hz, ms, vol); return; }  // подмешать, не блокируя
#endif
    mixPins(0, 1);
    if (mofMix.beep(mofOut, hz, ms, vol)) { delay(ms); return; }
    (void)pin;
  }
  uint32_t millis() override { return ::millis(); }
  const char* arch() override { return "esp32"; }

  // ---- microSD: свои пины на отдельной шине HSPI, либо общая шина экрана (порт 0) ----
  bool card = false;
  SPIClass* sdSpi = nullptr;
  char sdMsg[96];
  bool sdMount(bool on, int cs) override {
    if (on) return !sdConnect(0, 0, 0, 0, cs);
    closeRead();
    if (card) SD.end();
    card = false;
    return false;
  }
  const char* sdConnect(int port, int sck, int mosi, int miso, int cs) override {
    sdMount(false, cs);
    if (const char* e = pinProblem(cs)) return e;
    SPIClass* bus = &SPI;
    if (port != 0) {
      if (const char* e = pinProblem(sck)) return e;
      if (const char* e = pinProblem(mosi)) return e;
      if (const char* e = pinProblem(miso, false)) return e;
      if (sck == mosi || sck == miso || mosi == miso || cs == sck || cs == mosi || cs == miso) return "Pins must differ";
      if (!sdSpi) sdSpi = new SPIClass(HSPI);
      sdSpi->end();
      sdSpi->begin(sck, miso, mosi, cs);
      bus = sdSpi;
    }
    digitalWrite(MOF_TFT_CS, HIGH);
    digitalWrite(MOF_TOUCH_CS, HIGH);
    static const uint32_t hz[3] = {20000000UL, 4000000UL, 400000UL};  // от быстрой к медленной
    for (int i = 0; i < 3 && !card; i++) {
      SD.end();
      card = SD.begin(cs, *bus, hz[i]) && SD.cardType() != CARD_NONE;
    }
    if (card) return nullptr;
    SD.end();
    snprintf(sdMsg, sizeof sdMsg, "No card: CS, MISO, power? (card needs 3.3V, FAT32)");
    return sdMsg;
  }

  // ---- звук ----
  const int* speakerPin = nullptr;
  int second = -1;
  void mixPins(int bits, int kind) {
    int pin = speakerPin ? *speakerPin : MOF_SPK_PIN;
    mofOut.pin = pin;
    mofOut.other = second != pin ? second : -1;
    mofMix.bits = bits >= 4 && bits <= 12 ? bits : kind == 0 ? 8 : kind == 1 ? 9 : 10;
  }
  bool pcm(const int16_t* d, int n, int rate, int bits) override {
    if (pinProblem(speakerPin ? *speakerPin : MOF_SPK_PIN) || rate <= 0 || bits < 4 || bits > 12) return false;
    mixPins(bits, 1);
    mofMix.bits = bits;
    return mofMix.pcm(mofOut, d, n, rate);
  }
  int streamStart(mof::Source* s, int kind, int volume, int boost, int bits, bool loop) override {
    if (!s) return -1;
    if (pinProblem(speakerPin ? *speakerPin : MOF_SPK_PIN)) { delete s; return -1; }
    mixPins(bits, kind);
    return mofMix.start(mofOut, s, volume * boost / 100, loop, kind == 0);
  }
  void streamStop(int slot = -1) override { mofMix.stop(mofOut, slot); }
  bool streaming(int slot = -1) override { return mofMix.playing(slot); }
  void streamPump() override { mofMix.pump(); }
  bool canStream() override { return MOF_MIXER; }
  uint32_t streamPos(int slot = 0) override { return mofMix.ch[slot < 0 || slot > 2 ? 0 : slot].played; }
  bool bridge(int p) override {
    if (p >= 0 && (pinProblem(p) || p == bl || (speakerPin && p == *speakerPin))) return false;
    second = p;
    return true;
  }
  void pin(int n, bool high) override {
    if (pinProblem(n)) return;
    pinMode(n, OUTPUT);
    digitalWrite(n, high);
  }

  // ---- файлы: LittleFS во флеше, карта с префиксом "sd:" ----
  static const size_t MAX_FILE = 65536;
  static bool isCard(const std::string& n) { return n.compare(0, 3, "sd:") == 0; }
  fs::FS* where(const std::string& n, String& path) {
    bool onCard = isCard(n);
    std::string bare = onCard ? n.substr(3) : n;
    if (bare.empty() || bare.size() > 96 || bare.find('/') != std::string::npos || bare.find("..") != std::string::npos || (onCard && !card)) return nullptr;
    path = "/";
    for (char c : bare) path += c == '>' ? '/' : c;
    if (path.endsWith("/") && path.length() > 1) path.remove(path.length() - 1);
    if (onCard) return &SD;
    return &LittleFS;
  }
  static void scan(fs::FS& fs, const String& path, const std::string& prefix, std::vector<std::string>& out, int depth) {
    File d = fs.open(path);
    if (!d || !d.isDirectory()) return;
    for (File f = d.openNextFile(); f && out.size() < 200; f = d.openNextFile()) {
      String nm = f.name();
      int sl = nm.lastIndexOf('/');
      if (sl >= 0) nm = nm.substring(sl + 1);
      if (nm.startsWith(".") || nm == "System Volume Information") continue;
      std::string n = prefix + nm.c_str();
      if (f.isDirectory()) {
        out.push_back(n + ">");
        if (depth < 4) scan(fs, (path == "/" ? path : path + "/") + nm, n + ">", out, depth + 1);
      } else out.push_back(n);
    }
  }
  std::vector<std::string> list() override {
    std::vector<std::string> out;
    scan(LittleFS, "/", "", out, 0);
    if (card) scan(SD, "/", "sd:", out, 0);
    std::sort(out.begin(), out.end());
    return out;
  }
  bool read(const std::string& n, std::string& d) override {
    d.clear();
    String p;
    fs::FS* fs = where(n, p);
    if (!fs || n.back() == '>' || !fs->exists(p)) return false;
    File f = fs->open(p, "r");
    if (!f || f.isDirectory() || f.size() > MAX_FILE) return false;
    d.resize(f.size());
    return d.empty() || f.read((uint8_t*)&d[0], d.size()) == d.size();
  }
  File rd;
  std::string openName;
  int readAt(const std::string& n, uint32_t at, uint8_t* buf, int len) override {
    String p;
    fs::FS* fs = where(n, p);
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
    openName.clear();
  }
  bool write(const std::string& n, const std::string& d) override {
    String p;
    fs::FS* fs = where(n, p);
    if (!fs || d.size() > MAX_FILE) return false;
    closeRead();
    for (int i = p.indexOf('/', 1); i > 0; i = p.indexOf('/', i + 1)) fs->mkdir(p.substring(0, i));
    if (n.back() == '>') return fs->exists(p) || fs->mkdir(p);
    File f = fs->open(p, "w");
    return f && f.write((const uint8_t*)d.data(), d.size()) == d.size();
  }
  bool remove(const std::string& n) override {
    String p;
    fs::FS* fs = where(n, p);
    if (!fs) return false;
    closeRead();
    return n.back() == '>' ? fs->rmdir(p) : fs->remove(p);
  }

  // ---- система ----
  int edition() override { return MOF_EDITION; }
  int freeRam() override { return ESP.getFreeHeap() / 1024; }
  int supplyMv() override {
#if MOF_BAT_PIN >= 0
    return int(analogReadMilliVolts(MOF_BAT_PIN) * 2);
#else
    return -1;
#endif
  }
  int currentMa() override {
#if MOF_INA219
    static bool started = false;
    if (!started) { Wire.begin(MOF_I2C_SDA, MOF_I2C_SCL); started = true; }
    Wire.beginTransmission(0x40);
    Wire.write(0x01);
    if (Wire.endTransmission() != 0 || Wire.requestFrom(0x40, 2) != 2) return -1;
    int raw = Wire.read() << 8;
    raw |= Wire.read();
    int ma = int16_t(raw) / 10;
    return ma < 0 ? -ma : ma;
#else
    return -1;
#endif
  }
  int chipTemp() override { return int(temperatureRead() * 10); }
  int cpuMHz() override { return getCpuFrequencyMhz(); }
  bool setCpuMHz(int m) override { return (m == 80 || m == 160 || m == 240) && setCpuFrequencyMhz(m); }
  int analog(int p) override {
    if (pinProblem(p, false)) return -1;
    analogReadResolution(12);
    return analogRead(p);
  }
  int readPin(int p) override {
    if (pinProblem(p, false)) return -1;
    pinMode(p, INPUT_PULLUP);
    delayMicroseconds(5);
    return digitalRead(p);
  }
  void clip(const mof::Rect* r) override {
    if (r) tft.clip(r->x, r->y, r->w, r->h);
    else tft.clip(0, 0, 9999, 9999);
  }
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
  // HTTP GET (https без проверки сертификата), ответ не больше 24 КБ
  bool httpGet(const std::string& url, std::string& out) override {
    if (WiFi.status() != WL_CONNECTED) return false;
    HTTPClient http;
    if (!http.begin(url.c_str())) return false;
    http.setTimeout(5000);
    int code = http.GET();
    bool ok = code == 200;
    if (ok) {
      String body = http.getString();
      out.assign(body.c_str(), body.length() > 24 * 1024 ? 24 * 1024 : body.length());
    }
    http.end();
    return ok;
  }
  void restart() override { ESP.restart(); }
  void powerOff() override {
    tft.rect(0, 0, tft.width(), tft.height(), 0);
    mofPwmWrite(bl, 0, 0);
    tft.sleep();
    esp_deep_sleep_start();  // выход — кнопкой RST/EN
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

static EspHal hal;
static mof::System os(hal, MOF_SPK_PIN);

inline void microofBegin() {
  Serial.begin(115200);
  hal.init();
  hal.speakerPin = &os.speaker.pin;
  mof::installDefaultApps(os);
  if (!hal.load("demo1", 0)) {  // один раз: положить пример музыки
    hal.write("demo.mm", MOF_DEMO_MM);
    hal.save("demo1", 1);
  }
  if (!hal.load("demo2", 0)) {  // тестовый MIDI
    hal.write("demo.mid", std::string((const char*)MOF_DEMO_MID, sizeof MOF_DEMO_MID));
    hal.save("demo2", 1);
  }
}
