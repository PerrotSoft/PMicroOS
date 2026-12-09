// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
// Микшер звука. Общий для всех плат: платформа даёт только вывод (AudioOut) и запускает step() на втором ядре.
// Каналы 0..2 — музыка (MM, MIDI), 3 — короткие сигналы интерфейса, 4 — поток pcm (wav, mzf).
#pragma once
#include "api.h"

namespace mof {

struct AudioOut {
  virtual ~AudioOut() {}
  virtual void begin(int bits) = 0;  // включить выход (ШИМ или ЦАП)
  virtual void level(uint16_t v) = 0;  // 0 .. (1<<bits)-1
  virtual void end() = 0;              // выключить, уровень 0
  virtual uint32_t micros() = 0;
  virtual void pause(uint32_t us) = 0;  // уступить процессору (для ядра 0)
  virtual void barrier() {}             // барьер памяти между ядрами
};

struct Chan {
  Source* src = nullptr;
  volatile uint8_t st = 0;  // 0 свободен, 1 играет, 2 просьба остановить, 3 закончил (ядро 0 освободит)
  bool owned = true, loop = false, hp = false;
  int rate = 8000, gain = 100;
  int16_t buf[128];
  int n = 0, i = 0, cur = 0, last = 0, high = 0;
  uint32_t acc = 0;
  volatile uint32_t played = 0;
};

// Кольцо для pcm(): первое ядро кладёт отсчёты, второе забирает
struct Ring : Source {
  static const int CAP = 4096;
  int16_t d[CAP];
  volatile uint32_t head = 0, tail = 0;
  int hz = 8000;
  uint32_t idle = 0;
  void reset(int r) { head = tail = 0; hz = r; idle = 0; }
  int render(int16_t* out, int n) override {
    int got = 0;
    while (got < n && tail != head) { out[got++] = d[tail % CAP]; tail = tail + 1; }
    if (got) { idle = 0; return got; }
    idle += n;
    if (idle > uint32_t(hz / 4)) return 0;  // тишина дольше 250 мс: канал закрывается
    for (int i = 0; i < n; i++) out[i] = 0;
    return n;
  }
  bool seek(int) override { return false; }
  uint32_t length() const override { return 0; }
  int rate() const override { return hz; }
};

// Прямоугольная волна для звуков интерфейса
struct Beep : Source {
  int per, left, amp, t = 0;
  Beep(int hz, int ms, int vol) : per(16000 / (hz < 50 ? 50 : hz)), left(16 * ms), amp(vol * 160) {}
  int render(int16_t* out, int n) override {
    int i = 0;
    for (; i < n && left > 0; i++, left--) out[i] = (t++ % per) < per / 2 ? amp : -amp;
    return i;
  }
  bool seek(int) override { return false; }
  uint32_t length() const override { return 0; }
  int rate() const override { return 16000; }
};

class Mixer {
 public:
  static const int NCH = 5, MUSIC = 3;
  Chan ch[NCH];
  Ring ring;
  int bits = 9;

  void reclaim() {
    for (int c = 0; c < NCH; c++) {
      Chan& k = ch[c];
      if (k.st == 3) {
        if (k.owned) delete k.src;
        k.src = nullptr;
        k.st = 0;
      }
    }
  }
  // Первое ядро: подкачать данные играющих источников (чтение файлов только здесь)
  void pump() {
    for (int c = 0; c < MUSIC; c++)
      if (ch[c].st == 1 && ch[c].src) ch[c].src->refill();
    reclaim();
  }
  bool active() const {
    for (int c = 0; c < NCH; c++)
      if (ch[c].st == 1) return true;
    return false;
  }
  // Музыка: s принадлежит микшеру. Возвращает номер 0..2 или -1
  int start(AudioOut& o, Source* s, int gain, bool loop, bool hp) {
    reclaim();
    for (int c = 0; c < MUSIC; c++) {
      Chan& k = ch[c];
      if (k.st) continue;
      arm(k, s, true, loop, hp, gain, s->rate());
      o.barrier();
      k.st = 1;
      return c;
    }
    delete s;
    return -1;
  }
  void stop(AudioOut& o, int slot) {
    for (int c = 0; c < MUSIC; c++)
      if ((slot < 0 || slot == c) && ch[c].st == 1) ch[c].st = 2;
    for (int i = 0; i < 300; i++) {
      bool wait = false;
      for (int c = 0; c < MUSIC; c++) wait = wait || ch[c].st == 2;
      if (!wait) break;
      o.pause(1000);
    }
    reclaim();
  }
  bool playing(int slot) const {
    for (int c = 0; c < MUSIC; c++)
      if ((slot < 0 || slot == c) && ch[c].st == 1) return true;
    return false;
  }
  // Короткий сигнал поверх всего остального. false = канал занят
  bool beep(AudioOut& o, int hz, int ms, int vol) {
    reclaim();
    Chan& k = ch[3];
    if (k.st) return false;
    arm(k, new Beep(hz, ms, vol), true, false, false, 100, 16000);
    o.barrier();
    k.st = 1;
    return true;
  }
  // Кусок звука (wav, mzf): копится в кольце, играет второе ядро. Возвращает после копирования
  bool pcm(AudioOut& o, const int16_t* d, int n, int rate) {
    Chan& k = ch[4];
    reclaim();
    if (k.st == 1 && ring.hz != rate) {  // другая частота: ждём, пока кольцо опустеет и закроется
      for (int i = 0; i < 2000 && k.st == 1; i++) o.pause(1000);
      reclaim();
      if (k.st == 1) return false;
    }
    if (k.st == 0) {
      ring.reset(rate);
      arm(k, &ring, false, false, false, 100, rate);
      o.barrier();
      k.st = 1;
    }
    for (int i = 0; i < n; i++) {
      uint32_t spins = 0;
      while (ring.head - ring.tail >= (uint32_t)Ring::CAP) {
        o.pause(300);
        if (k.st != 1 || ++spins > 20000) return false;
      }
      ring.d[ring.head % Ring::CAP] = d[i];
      ring.head = ring.head + 1;
    }
    ring.idle = 0;
    return true;
  }

  // Тело цикла второго ядра: вызывать из loop1() или задачи. Возвращается, когда играть нечего
  void step(AudioOut& o) {
    uint32_t outRate = 0;
    if (!scan(outRate)) return;
    o.begin(bits);
    uint32_t next = o.micros(), frac = 0;
    for (;;) {
      uint32_t rate = 0;
      if (!scan(rate)) break;
      if (rate != outRate) { outRate = rate; frac = 0; next = o.micros(); }
      for (int j = 0; j < 64; j++) {
        int sum = 0;
        for (int c = 0; c < NCH; c++) {
          Chan& k = ch[c];
          if (k.st != 1) continue;
          k.acc += k.rate;
          while (k.acc >= outRate && k.st == 1) {
            k.acc -= outRate;
            if (k.i >= k.n) {
              k.n = k.src->render(k.buf, 128);
              k.i = 0;
              if (k.n <= 0 && k.loop && k.src->seek(0)) k.n = k.src->render(k.buf, 128);
              if (k.n <= 0) { k.n = 0; k.cur = 0; k.st = 3; break; }
            }
            int v = k.buf[k.i++];
            if (k.hp) { k.high = (k.high + v - k.last) * 7 / 8; k.last = v; v = k.high * 2; }  // пищалка: убрать низы
            k.cur = v;
            k.played = k.played + 1;
          }
          if (k.st == 1) sum += k.cur * k.gain / 100;
        }
        sum = sum > 32767 ? 32767 : sum < -32768 ? -32768 : sum;
        uint16_t lv = uint16_t(sum + 32768) >> (16 - bits);
        frac += 1000000;
        next += frac / outRate;
        frac %= outRate;
        while (int32_t(o.micros() - next) < 0) {}
        o.level(lv);
      }
    }
    o.end();
  }

 private:
  void arm(Chan& k, Source* s, bool owned, bool loop, bool hp, int gain, int rate) {
    k.src = s; k.owned = owned; k.loop = loop; k.hp = hp; k.gain = gain; k.rate = rate;
    k.n = k.i = k.cur = k.last = k.high = 0;
    k.acc = 0;
    k.played = 0;
  }
  // Находит играющие каналы, снимает остановленные; false = никого нет
  bool scan(uint32_t& rate) {
    bool any = false;
    rate = 0;
    for (int c = 0; c < NCH; c++) {
      Chan& k = ch[c];
      if (k.st == 2) k.st = 3;
      if (k.st == 1) { any = true; if (uint32_t(k.rate) > rate) rate = k.rate; }
    }
    return any;
  }
};

}  // namespace mof
