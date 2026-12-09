// Copyright (c) 2026 порошок (microcom).
// Licensed under CC BY-NC-SA 4.0 + Zero-Monetization Clause (see LICENSE file).
// STRICTLY PROHIBITED: Any commercial use, ads, donations, or claiming authorship.
#include "media.h"

namespace mof {
namespace {

// Последовательное чтение файла с небольшим буфером
struct Stream {
  Hal& h;
  const std::string& f;
  uint8_t buf[512];
  uint32_t base = 0, pos = 0;
  int len = 0;
  bool bad = false;
  Stream(Hal& hal, const std::string& file) : h(hal), f(file) {}
  int byte() {
    if (pos < base || pos >= base + len) {
      base = pos;
      len = h.readAt(f, base, buf, sizeof buf);
      if (len <= 0) { len = 0; bad = true; return 0; }
    }
    return buf[pos++ - base];
  }
  uint32_t be(int n) { uint32_t v = 0; while (n--) v = v << 8 | byte(); return v; }
  uint32_t le(int n) { uint32_t v = 0; for (int i = 0; i < n; i++) v |= uint32_t(byte()) << (8 * i); return v; }
};

static bool coverMode = false;  // true: заполнить всю область, лишнее обрезается

// Вписывает картинку w x h в область (без увеличения) и выводит присланный кусок
struct Canvas {
  Hal& h;
  Rect a;
  int w, ht, dw, dh;
  int cx0, cy0, cx1, cy1;  // видимая часть в координатах результата
  Canvas(Hal& hal, Rect area, int iw, int ih) : h(hal), a(area), w(iw), ht(ih), dw(iw), dh(ih) {
    if (coverMode) {
      dw = a.w;
      dh = int(long(ht) * a.w / w);
      if (dh < a.h) { dh = a.h; dw = int(long(w) * a.h / ht); }
      if (dw > 4 * a.w) dw = 4 * a.w;
      if (dh > 4 * a.h) dh = 4 * a.h;
    } else {
      if (dw > a.w) { dh = int(long(dh) * a.w / dw); dw = a.w; }
      if (dh > a.h) { dw = int(long(dw) * a.h / dh); dh = a.h; }
    }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    int ox = (a.w - dw) / 2, oy = (a.h - dh) / 2;
    cx0 = ox < 0 ? -ox : 0;
    cy0 = oy < 0 ? -oy : 0;
    cx1 = ox < 0 ? cx0 + a.w : dw;
    cy1 = oy < 0 ? cy0 + a.h : dh;
    a.x += ox;
    a.y += oy;
  }
  static int first(int s, int size, int out) { return int((long(s) * out + size - 1) / size); }
  template <class F> void block(int sx, int sy, int bw, int bh, F color) {
    int x0 = first(sx, w, dw), x1 = first(sx + bw, w, dw), y1 = first(sy + bh, ht, dh);
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    if (x0 < cx0) x0 = cx0;
    int y0 = first(sy, ht, dh);
    if (y0 < cy0) y0 = cy0;
    for (int y = y0; y < y1; y++) {
      int py = int(long(y) * ht / dh) - sy, start = x0;
      uint16_t run = 0;
      for (int x = x0; x < x1; x++) {
        uint16_t c = color(int(long(x) * w / dw) - sx, py);
        if (x > start && c != run) { h.fill({a.x + start, a.y + y, x - start, 1}, run, 0); start = x; }
        run = c;
      }
      if (x1 > start) h.fill({a.x + start, a.y + y, x1 - start, 1}, run, 0);
    }
  }
};

// ---------- BMP ----------
const char* bmp(Stream& s, Rect area, bool draw) {
  s.pos = 10;
  uint32_t data = s.le(4), head = s.le(4);
  int w = int(s.le(4)), h = int(s.le(4));
  s.pos = 28;
  int bpp = int(s.le(2));
  uint32_t packed = s.le(4);
  bool up = h > 0;
  if (h < 0) h = -h;
  if (s.bad || packed || w < 1 || h < 1 || w > 4096 || h > 4096 || (bpp != 8 && bpp != 24 && bpp != 32)) return "Unsupported BMP";
  if (!draw) return nullptr;
  uint16_t* pal = new uint16_t[256];
  s.pos = 14 + head;
  for (int i = 0; i < 256 && bpp == 8; i++) {
    int b = s.byte(), g = s.byte(), r = s.byte();
    s.byte();
    pal[i] = rgb(r, g, b);
  }
  s.bad = false;
  uint32_t stride = (uint32_t(w) * bpp + 31) / 32 * 4;
  Canvas c(s.h, area, w, h);
  for (int y = 0; y < c.dh && !s.bad; y++) {
    int sy = int(long(y) * h / c.dh);
    uint32_t row = data + stride * uint32_t(up ? h - 1 - sy : sy);
    c.block(0, sy, w, 1, [&](int x, int) -> uint16_t {
      s.pos = row + x * (bpp / 8);
      if (bpp == 8) return pal[s.byte()];
      int b = s.byte(), g = s.byte(), r = s.byte();
      return rgb(r, g, b);
    });
  }
  delete[] pal;
  return s.bad ? "File is cut" : nullptr;
}

// ---------- PNG: свой распаковщик deflate, окно 32 КБ и две строки ----------
struct Huff { uint16_t count[16], symbol[288]; };
void build(Huff& h, const uint8_t* length, int n) {
  uint16_t offset[16];
  for (int i = 0; i < 16; i++) h.count[i] = 0;
  for (int i = 0; i < n; i++) h.count[length[i]]++;
  h.count[0] = 0;
  offset[1] = 0;
  for (int i = 1; i < 15; i++) offset[i + 1] = offset[i] + h.count[i];
  for (int i = 0; i < n; i++)
    if (length[i]) h.symbol[offset[length[i]]++] = i;
}

struct Png {
  Stream s;
  Rect area;
  int w = 0, h = 0, depth = 0, type = 0, channels = 1;
  uint16_t pal[256];
  uint8_t alpha[256];
  uint32_t left = 0;  // байт в текущем IDAT
  uint32_t bits = 0;
  int nbits = 0;
  bool fail = false;
  uint8_t *window = nullptr, *row = nullptr, *prev = nullptr;
  uint32_t out = 0;
  int rowBytes = 0, at = -1, y = 0, filter = 0, bpp = 1;
  Canvas* canvas = nullptr;
  Huff lit, dist;
  Png(Hal& hal, const std::string& f, Rect a) : s(hal, f), area(a) {}
  ~Png() { delete[] window; delete[] row; delete[] prev; delete canvas; }

  int compressed() {
    while (!left) {  // следующий IDAT
      s.pos += 4;    // CRC
      uint32_t n = s.be(4), tag = s.be(4);
      if (s.bad || tag != 0x49444154) { fail = true; return 0; }
      left = n;
    }
    left--;
    return s.byte();
  }
  uint32_t take(int n) {
    while (nbits < n) {
      bits |= uint32_t(compressed()) << nbits;
      nbits += 8;
      if (fail || s.bad) { fail = true; return 0; }
    }
    uint32_t v = bits & ((1u << n) - 1);
    bits >>= n;
    nbits -= n;
    return v;
  }
  int decode(const Huff& h) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16 && !fail; len++) {
      code |= take(1);
      int count = h.count[len];
      if (code - first < count) return h.symbol[index + code - first];
      index += count;
      first = (first + count) << 1;
      code <<= 1;
    }
    fail = true;
    return 256;
  }
  uint16_t pixel(int x) const {
    int r, g, b, a = 255;
    if (depth < 8) {
      int v = (row[x * depth / 8] >> (8 - depth - x * depth % 8)) & ((1 << depth) - 1);
      if (type == 3) { if (alpha[v] < 128) return 0; return pal[v]; }
      r = g = b = v * 255 / ((1 << depth) - 1);
    } else {
      int step = depth / 8;
      const uint8_t* p = row + x * channels * step;
      if (type == 3) { if (alpha[p[0]] < 128) return 0; return pal[p[0]]; }
      if (type == 2 || type == 6) { r = p[0]; g = p[step]; b = p[2 * step]; }
      else r = g = b = p[0];
      if (type == 4 || type == 6) a = p[(channels - 1) * step];
    }
    return rgb(r * a / 255, g * a / 255, b * a / 255);  // прозрачность на чёрном
  }
  void emit(uint8_t v) {
    window[out++ & 32767] = v;
    if (y >= h) return;
    if (at < 0) { filter = v; at = 0; return; }
    int a = at >= bpp ? row[at - bpp] : 0, b = prev[at], c = at >= bpp ? prev[at - bpp] : 0;
    int p = 0;
    if (filter == 1) p = a;
    else if (filter == 2) p = b;
    else if (filter == 3) p = (a + b) / 2;
    else if (filter == 4) {
      int e = a + b - c, pa = e > a ? e - a : a - e, pb = e > b ? e - b : b - e, pc = e > c ? e - c : c - e;
      p = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
    } else if (filter > 4) fail = true;
    row[at++] = uint8_t(v + p);
    if (at == rowBytes) {
      canvas->block(0, y, w, 1, [this](int x, int) { return pixel(x); });
      uint8_t* t = prev; prev = row; row = t;  // pixel() читает row до обмена
      y++;
      at = -1;
    }
  }
  void codes() {
    static const uint16_t lbase[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t lext[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t dbase[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t dext[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    while (!fail && y < h) {
      int v = decode(lit);
      if (v < 256) { emit(v); continue; }
      if (v == 256) return;
      v -= 257;
      if (v >= 29) { fail = true; return; }
      int n = lbase[v] + take(lext[v]);
      int d = decode(dist);
      if (d >= 30) { fail = true; return; }
      uint32_t back = dbase[d] + take(dext[d]);
      if (back > out) { fail = true; return; }
      while (n-- && !fail) emit(window[(out - back) & 32767]);
    }
  }
  void inflate() {
    take(16);  // заголовок zlib
    bool last = false;
    while (!last && !fail && y < h) {
      last = take(1);
      int kind = take(2);
      if (kind == 0) {
        take(nbits & 7);
        int n = take(16);
        take(16);
        while (n-- && !fail) emit(take(8));
        continue;
      }
      uint8_t length[320];
      if (kind == 1) {
        for (int i = 0; i < 288; i++) length[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        build(lit, length, 288);
        for (int i = 0; i < 30; i++) length[i] = 5;
        build(dist, length, 30);
      } else if (kind == 2) {
        static const uint8_t order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
        int nl = take(5) + 257, nd = take(5) + 1, nc = take(4) + 4;
        if (nl > 286 || nd > 30) { fail = true; return; }
        for (int i = 0; i < 19; i++) length[i] = 0;
        for (int i = 0; i < nc; i++) length[order[i]] = take(3);
        build(lit, length, 19);
        for (int i = 0; i < nl + nd && !fail;) {
          int v = decode(lit);
          if (v < 16) { length[i++] = v; continue; }
          int value = 0, n;
          if (v == 16) { if (!i) { fail = true; return; } value = length[i - 1]; n = 3 + take(2); }
          else if (v == 17) n = 3 + take(3);
          else n = 11 + take(7);
          if (i + n > nl + nd) { fail = true; return; }
          while (n--) length[i++] = value;
        }
        build(dist, length + nl, nd);
        build(lit, length, nl);
      } else { fail = true; return; }
      codes();
    }
  }
  const char* run(bool draw) {
    s.pos = 8;
    uint32_t n = s.be(4), tag = s.be(4);
    if (n != 13 || tag != 0x49484452) return "Bad PNG";
    w = int(s.be(4));
    h = int(s.be(4));
    depth = s.byte();
    type = s.byte();
    s.byte(); s.byte();
    int interlace = s.byte();
    channels = type == 2 ? 3 : type == 4 ? 2 : type == 6 ? 4 : 1;
    bool okDepth = depth == 8 || (depth == 16 && type != 3) || ((depth == 1 || depth == 2 || depth == 4) && (type == 0 || type == 3));
    if (s.bad || w < 1 || h < 1 || w > 2048 || h > 4096 || !okDepth || (type != 0 && type != 2 && type != 3 && type != 4 && type != 6)) return "Unsupported PNG";
    if (interlace) return "Interlaced PNG unsupported";
    if (!draw) return nullptr;
    for (int i = 0; i < 256; i++) { pal[i] = 0; alpha[i] = 255; }
    s.pos += 4;
    for (;;) {
      n = s.be(4);
      tag = s.be(4);
      if (s.bad || tag == 0x49454E44) return "Bad PNG";
      if (tag == 0x49444154) break;
      uint32_t next = s.pos + n + 4;
      if (tag == 0x504C5445)
        for (uint32_t i = 0; i < n / 3 && i < 256; i++) { int r = s.byte(), g = s.byte(), b = s.byte(); pal[i] = rgb(r, g, b); }
      if (tag == 0x74524E53 && type == 3)
        for (uint32_t i = 0; i < n && i < 256; i++) alpha[i] = s.byte();
      s.pos = next;
    }
    left = n;
    rowBytes = (w * channels * depth + 7) / 8;
    bpp = (channels * depth + 7) / 8;
    window = new uint8_t[32768];
    row = new uint8_t[rowBytes];
    prev = new uint8_t[rowBytes];
    for (int i = 0; i < rowBytes; i++) row[i] = prev[i] = 0;
    canvas = new Canvas(s.h, area, w, h);
    inflate();
    return y == h ? nullptr : "Damaged PNG";
  }
};

// ---------- JPEG (baseline) ----------
static const int16_t COS[64] = {1448, 2009, 1892, 1703, 1448, 1138, 784, 400, 1448, 1703, 784, -400, -1448, -2009, -1892, -1138, 1448, 1138, -784, -2009, -1448, 400, 1892, 1703, 1448, 400, -1892, -1138, 1448, 1703, -784, -2009, 1448, -400, -1892, 1138, 1448, -1703, -784, 2009, 1448, -1138, -784, 2009, -1448, -400, 1892, -1703, 1448, -1703, 784, 400, -1448, 2009, -1892, 1138, 1448, -2009, 1892, -1703, 1448, -1138, 784, -400};
const uint8_t ZIGZAG[64] = {0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
                            35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63};
struct Table { uint8_t count[17], symbol[256]; };
struct Part { int id, h, v, q, dc, ac, last; uint8_t pix[256]; };

struct Jpeg {
  Stream s;
  Rect area;
  uint16_t quant[4][64];
  Table huff[2][4];
  Part part[3];
  int w = 0, h = 0, n = 0, restart = 0;
  int bits = 0, nbits = 0;
  bool fail = false;
  Jpeg(Hal& hal, const std::string& f, Rect a) : s(hal, f), area(a) {}
  int bit() {
    if (!nbits) {
      int b = s.byte();
      if (b == 0xFF) {
        int m = s.byte();
        if (m != 0) { s.pos -= 2; b = 0; }  // маркер: дальше идут нули
      }
      bits = b;
      nbits = 8;
      if (s.bad) fail = true;
    }
    return (bits >> --nbits) & 1;
  }
  int decode(const Table& t) {
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 16; len++) {
      code |= bit();
      int c = t.count[len];
      if (code - first < c) return t.symbol[index + code - first];
      index += c;
      first = (first + c) << 1;
      code <<= 1;
    }
    fail = true;
    return 0;
  }
  int receive(int k) {  // k бит со знаком по правилам JPEG
    if (!k) return 0;
    int v = 0;
    for (int i = 0; i < k; i++) v = v << 1 | bit();
    return v < (1 << (k - 1)) ? v - (1 << k) + 1 : v;
  }
  void block(Part& p, uint8_t* out, int stride) {
    int co[64];
    for (int i = 0; i < 64; i++) co[i] = 0;
    int t = decode(huff[0][p.dc]);
    p.last += receive(t > 15 ? 0 : t);
    co[0] = p.last * quant[p.q][0];
    for (int k = 1; k < 64 && !fail; k++) {
      int rs = decode(huff[1][p.ac]), size = rs & 15;
      if (!size) {
        if (rs != 0xF0) break;
        k += 15;
        continue;
      }
      k += rs >> 4;
      if (k > 63) { fail = true; break; }
      co[ZIGZAG[k]] = receive(size) * quant[p.q][k];
    }
    for (int i = 0; i < 64; i++) co[i] = co[i] > 2047 ? 2047 : co[i] < -2048 ? -2048 : co[i];
    int tmp[64];
    for (int v = 0; v < 8; v++)
      for (int x = 0; x < 8; x++) {
        int sum = 0;
        for (int u = 0; u < 8; u++) sum += co[v * 8 + u] * COS[x * 8 + u];
        tmp[v * 8 + x] = (sum + 512) >> 10;
      }
    for (int x = 0; x < 8; x++)
      for (int y = 0; y < 8; y++) {
        int sum = 0;
        for (int v = 0; v < 8; v++) sum += tmp[v * 8 + x] * COS[y * 8 + v];
        int val = ((sum + (1 << 13)) >> 14) + 128;
        out[y * stride + x] = val < 0 ? 0 : val > 255 ? 255 : val;
      }
  }
  static int clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
  const char* scan() {
    int hm = 1, vm = 1;
    for (int i = 0; i < n; i++) {
      if (n == 1) part[i].h = part[i].v = 1;
      if (part[i].h > hm) hm = part[i].h;
      if (part[i].v > vm) vm = part[i].v;
      part[i].last = 0;
    }
    int mw = 8 * hm, mh = 8 * vm, count = 0;
    Canvas c(s.h, area, w, h);
    for (int my = 0; my < h && !fail; my += mh)
      for (int mx = 0; mx < w && !fail; mx += mw) {
        if (restart && count == restart) {
          nbits = 0;
          int a = s.byte(), b = s.byte();
          if (a != 0xFF || (b & 0xF8) != 0xD0) return "Damaged JPEG";
          for (int i = 0; i < n; i++) part[i].last = 0;
          count = 0;
        }
        count++;
        for (int i = 0; i < n; i++)
          for (int v = 0; v < part[i].v; v++)
            for (int u = 0; u < part[i].h; u++) block(part[i], part[i].pix + v * 8 * 16 + u * 8, 16);
        c.block(mx, my, mw, mh, [&](int x, int y) -> uint16_t {
          int val[3] = {0, 128, 128};
          for (int i = 0; i < n; i++) val[i] = part[i].pix[y * part[i].v / vm * 16 + x * part[i].h / hm];
          int Y = val[0], cb = val[1] - 128, cr = val[2] - 128;
          return rgb(clip(Y + ((359 * cr) >> 8)), clip(Y - ((88 * cb + 183 * cr) >> 8)), clip(Y + ((454 * cb) >> 8)));
        });
      }
    return fail ? "Damaged JPEG" : nullptr;
  }
  const char* run(bool draw) {
    for (int c = 0; c < 2; c++)
      for (int i = 0; i < 4; i++)
        for (int k = 0; k <= 16; k++) huff[c][i].count[k] = 0;
    s.pos = 2;
    for (;;) {
      int m = s.byte();
      if (s.bad || m != 0xFF) return "Bad JPEG";
      while (m == 0xFF && !s.bad) m = s.byte();
      int len = int(s.be(2));
      uint32_t next = s.pos + len - 2;
      if (s.bad || len < 2) return "Bad JPEG";
      if (m == 0xDB) {
        while (s.pos < next && !s.bad) {
          int t = s.byte();
          for (int i = 0; i < 64; i++) quant[t & 3][i] = (t >> 4) ? s.be(2) : s.byte();
        }
      } else if (m == 0xC4) {
        while (s.pos < next && !s.bad) {
          int t = s.byte();
          Table& h_ = huff[(t >> 4) & 1][t & 3];
          int total = 0;
          for (int i = 1; i <= 16; i++) total += h_.count[i] = s.byte();
          if (total > 256) return "Bad JPEG";
          for (int i = 0; i < total; i++) h_.symbol[i] = s.byte();
        }
      } else if (m == 0xC0 || m == 0xC1) {
        if (s.byte() != 8) return "Unsupported JPEG";
        h = int(s.be(2));
        w = int(s.be(2));
        n = s.byte();
        if ((n != 1 && n != 3) || w < 1 || h < 1 || w > 4096 || h > 4096) return "Unsupported JPEG";
        for (int i = 0; i < n; i++) {
          part[i].id = s.byte();
          int f = s.byte();
          part[i].h = f >> 4;
          part[i].v = f & 15;
          part[i].q = s.byte() & 3;
          if (part[i].h < 1 || part[i].h > 2 || part[i].v < 1 || part[i].v > 2) return "Unsupported JPEG";
        }
        if (!draw) return nullptr;
      } else if (m == 0xC2) {
        return "Progressive JPEG unsupported";
      } else if (m == 0xDD) {
        restart = int(s.be(2));
      } else if (m == 0xDA) {
        if (!n || s.byte() != n) return "Unsupported JPEG";
        for (int i = 0; i < n; i++) {
          int id = s.byte(), t = s.byte();
          if (id != part[i].id) return "Unsupported JPEG";
          part[i].dc = (t >> 4) & 3;
          part[i].ac = t & 3;
        }
        s.pos = next;
        return scan();
      }
      s.pos = next;
    }
  }
};

const char* decodeImage(Hal& h, const std::string& file, Rect area, bool draw) {
  Stream s(h, file);
  int a = s.byte(), b = s.byte();
  const char* r = "Unknown format";
  if (a == 'B' && b == 'M') r = bmp(s, area, draw);
  else if (a == 0x89 && b == 'P') {
    Png* p = new Png(h, file, area);
    r = p->run(draw);
    delete p;
  } else if (a == 0xFF && b == 0xD8) {
    Jpeg* j = new Jpeg(h, file, area);
    r = j->run(draw);
    delete j;
  }
  h.closeRead();
  return r;
}

}  // namespace

bool probeImage(Hal& h, const std::string& file) { return !decodeImage(h, file, Rect{0, 0, 1, 1}, false); }
const char* drawImage(Hal& h, const std::string& file, Rect area, bool cover) {
  coverMode = cover;
  const char* r = decodeImage(h, file, area, true);
  coverMode = false;
  return r;
}

// ---------- WAV: PCM 8/16 бит (моно, стерео) или IMA ADPCM моно (в 4 раза меньше 16-битного) ----------
bool parseWav(Hal& h, const std::string& file, Wav& w) {
  Stream s(h, file);
  uint32_t magic = s.be(4);
  if (magic == 0x4D5A4631) {  // "MZF1"
    w = Wav();
    w.rate = int(s.le(4));
    w.frames = s.le(4);
    w.channels = s.byte();
    s.byte();
    w.block = int(s.le(2));
    w.bits = 100;
    w.data = 16;
    bool good = !s.bad && w.rate >= 500 && w.rate <= 48000 && w.channels >= 4 && w.channels <= 12 && w.block >= 1;
    w.bytes = 0x7FFFFFFF;
    h.closeRead();
    return good;
  }
  bool ok = magic == 0x52494646;
  s.le(4);
  ok = ok && s.be(4) == 0x57415645;
  w = Wav();
  int format = 0;
  for (int i = 0; ok && i < 16 && !s.bad; i++) {
    uint32_t tag = s.be(4), n = s.le(4), next = s.pos + n + (n & 1);
    if (tag == 0x666D7420) {
      format = s.le(2);
      w.channels = s.le(2);
      w.rate = s.le(4);
      s.le(4);
      w.block = s.le(2);
      w.bits = s.le(2);
    } else if (tag == 0x64617461) {
      bool plain = format == 1 && (w.channels == 1 || w.channels == 2) && (w.bits == 8 || w.bits == 16);
      bool packed = format == 17 && w.channels == 1 && w.bits == 4 && w.block > 4 && w.block <= 2048;
      // свои коды: 0x4D02 = 2 бита на отсчёт (блоками), 0x4D01 = 1 бит на отсчёт
      bool two = format == 0x4D02 && w.channels == 1 && w.bits == 2 && w.block > 4 && w.block <= 2048;
      bool one = format == 0x4D01 && w.channels == 1 && w.bits == 1;
      if (one) w.block = 1;
      ok = ok && (plain || packed || two || one) && w.rate >= 500 && w.rate <= 48000;
      if (ok) {
        w.data = s.pos;
        w.bytes = n;
        if (plain) w.frames = n / (w.channels * w.bits / 8);
        else if (one) w.frames = n * 8;
        else {
          int per = 8 / w.bits;
          w.frames = n / w.block * ((w.block - 4) * per + 1) + (n % w.block > 4 ? (n % w.block - 4) * per + 1 : 0);
        }
      }
      ok = ok && !s.bad;
      h.closeRead();
      return ok;
    }
    s.pos = next;
  }
  h.closeRead();
  return false;
}

namespace {
const int16_t STEP[89] = {7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
const int8_t TURN[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

// Копит отсчёты, подстраивает под динамик и отдаёт платформе порциями
struct Sink {  // куда складывать готовые отсчёты вместо Hal::pcm (фоновое воспроизведение)
  virtual void push(const int16_t* b, int n) = 0;
};
struct Output {
  static const int N = 1024;
  Sink* sink = nullptr;
  Hal& h;
  int rate, kind, volume, n = 0;
  int bits = 0, boost = 100;
  int last = 0, high = 0;
  uint32_t sent = 0;
  bool ok = true, stop = false;
  int16_t buf[N];
  Output(Hal& hal, int r, int k, int v) : h(hal), rate(r), kind(k), volume(v) {}
  void put(int v) {
    if (kind == 0) {  // пищалка не передаёт низы: убрать их и усилить остальное
      high = (high + v - last) * 7 / 8;
      last = v;
      v = high * 2;
    }
    v = v * volume / 100 * boost / 100;
    buf[n++] = int16_t(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    if (n == N) flush();
  }
  void flush() {
    if (!n || !ok || stop) { n = 0; return; }
    if (sink) { sink->push(buf, n); sent += n; n = 0; return; }
    ok = h.pcm(buf, n, rate, bits ? bits : kind == 0 ? 8 : kind == 1 ? 9 : 10);
    sent += n;
    n = 0;
    int x, y;
    if (sent > uint32_t(rate / 2) && h.touch(x, y)) stop = true;
  }
};
}  // namespace

namespace {
struct Decoder {
  int value = 0, index = 0, step = 20, history = 0;  // history: последние биты 1-битного потока
  static int clamp(int v) { return v > 32767 ? 32767 : v < -32768 ? -32768 : v; }
  void block(Output& o, const uint8_t* raw, int got, int bits, uint32_t& left) {
    value = int16_t(raw[0] | raw[1] << 8);
    index = raw[2] > 88 ? 88 : raw[2];
    o.put(value);
    left--;
    int per = 8 / bits;
    for (int i = 0; i < (got - 4) * per && left; i++, left--) {
      int code = (raw[4 + i / per] >> (i % per * bits)) & ((1 << bits) - 1), s = STEP[index];
      if (bits == 4) {
        int diff = s >> 3;
        if (code & 4) diff += s;
        if (code & 2) diff += s >> 1;
        if (code & 1) diff += s >> 2;
        value = clamp(value + (code & 8 ? -diff : diff));
        index += TURN[code & 7];
      } else {
        int diff = (s >> 1) + (code & 1 ? s : 0);
        value = clamp(value + (code & 2 ? -diff : diff));
        index += code & 1 ? 2 : -1;
      }
      index = index < 0 ? 0 : index > 88 ? 88 : index;
      o.put(value);
    }
  }
  // 1 бит: дельта-модуляция с переменным шагом; три одинаковых бита подряд увеличивают шаг
  void bit(Output& o, int b) {
    history = ((history << 1) | b) & 7;
    if (history == 0 || history == 7) step += step / 4 + 40;
    else step -= step / 12;
    step = step < 20 ? 20 : step > 6000 ? 6000 : step;
    value = clamp(value - value / 64 + (b ? step : -step));
    o.put(value);
  }
};

// Свой кодек MZF: предсказание по двум прошлым отсчётам + коды Райса. Распаковка только на целых числах.
struct Feed {  // последовательное чтение крупными кусками в заранее выделенную память
  Hal& h;
  const std::string& f;
  uint8_t* buf;
  int size, len, pos;
  uint32_t next;
  bool end;
  Feed(Hal& h_, const std::string& f_, uint8_t* b_, int s_, uint32_t at)
      : h(h_), f(f_), buf(b_), size(s_), len(0), pos(0), next(at), end(false) {}
  int byte() {
    if (pos >= len) {
      len = end ? 0 : h.readAt(f, next, buf, size);
      pos = 0;
      if (len <= 0) { len = 0; end = true; return 0; }
      next += len;
    }
    return buf[pos++];
  }
};
// Перемотка: пропускает целые блоки по 1024 отсчёта, возвращает сколько отсчётов осталось
uint32_t mzfSeek(Feed& in, const Wav& w, uint32_t skip) {
  uint32_t left = w.frames;
  while (skip >= 1024 && left > 1024 && !in.end) {
    int bytes = in.byte();
    bytes |= in.byte() << 8;
    for (int i = 0; i < 6; i++) in.byte();
    for (int i = 0; i < bytes && !in.end; i++) in.byte();
    skip -= 1024;
    left -= 1024;
  }
  return left;
}
// Один блок MZF (до 1024 отсчётов) в приёмник. false = данные кончились или повреждены
bool mzfBlock(Output& o, Feed& in, const Wav& w, uint32_t& left) {
  int shift = 16 - w.channels, top = (1 << (w.channels - 1)) - 1;
  if (!left || in.end || !o.ok || o.stop) return false;
    int bytes = in.byte();
    bytes |= in.byte() << 8;
    int k = in.byte(), order = in.byte();
    int a = in.byte(); a |= in.byte() << 8;
    int b = in.byte(); b |= in.byte() << 8;
    if (in.end || k > 15 || order > 2) return false;
    int p1 = int16_t(a), p2 = int16_t(b), acc = 0, n = 0, used = 0;
    auto bit = [&]() {
      if (!n) {
        if (used >= bytes) return 0;
        acc = in.byte();
        used++;
        n = 8;
      }
      int v = acc & 1;
      acc >>= 1;
      n--;
      return v;
    };
    for (int i = 0; i < 1024 && left && !o.stop; i++, left--) {
      int q = 0;
      while (q < 24 && bit()) q++;
      uint32_t u = 0;
      if (q == 24) for (int j = 0; j < 16; j++) u |= uint32_t(bit()) << j;
      else {
        for (int j = 0; j < k; j++) u |= uint32_t(bit()) << j;
        u |= uint32_t(q) << k;
      }
      int c = u & 1 ? -int((u + 1) >> 1) : int(u >> 1);
      int pred = order == 0 ? 0 : order == 1 ? p1 : 2 * p1 - p2;
      pred = pred > top ? top : pred < -top - 1 ? -top - 1 : pred;
      long v = long(pred) + long(c) * w.block;
      int s = v > top ? top : v < -top - 1 ? -top - 1 : int(v);
      p2 = p1;
      p1 = s;
      o.put(s * (1 << shift));
    }
    while (used < bytes && !in.end) { in.byte(); used++; }
  return true;
}
void playMzf(Output& o, Feed& in, const Wav& w, uint32_t skip) {
  uint32_t left = mzfSeek(in, w, skip);
  while (mzfBlock(o, in, w, left)) {}
}
}  // namespace

bool playWav(Hal& h, const std::string& file, const Wav& w, const Play& p) {
  Output* o = new Output(h, w.rate, p.kind, p.volume);
  o->bits = p.bits;
  o->boost = p.boost;
  int unit = w.bits <= 4 ? w.block : w.bits == 100 ? 1 : w.channels * w.bits / 8;
  // Сжатые данные читаются в память крупными кусками (до 50 КБ), если памяти хватает
  int want = p.buffer * 1024, free = h.freeRam();
  if (free >= 0 && want > (free - 48) * 1024) want = 4096;
  if (want < unit) want = unit;
  want = want / unit * unit;
  uint8_t* raw = new uint8_t[want];
  uint32_t skipFrames = uint32_t(uint64_t(w.frames) * (p.start > 0 ? p.start : 0) / 100);
  uint32_t at0 = uint32_t(uint64_t(w.bytes) * (p.start > 0 ? p.start : 0) / 100) / unit * unit;
  do {
    if (w.bits == 100) {
      Feed in(h, file, raw, want, w.data);
      playMzf(*o, in, w, skipFrames);
      o->flush();
      continue;
    }
    Decoder d;
    uint32_t at = at0, left = w.frames - skipFrames;
    while (left && at < w.bytes && o->ok && !o->stop) {
      int ask = uint32_t(want) > w.bytes - at ? int(w.bytes - at) : want;
      int got = h.readAt(file, w.data + at, raw, ask);
      if (got <= 0) break;
      at += got;
      if (w.bits == 1) {
        for (int i = 0; i < got * 8 && left && !o->stop; i++, left--) d.bit(*o, (raw[i / 8] >> (i & 7)) & 1);
      } else if (w.bits <= 4) {
        for (int i = 0; i + 4 < got && left && !o->stop; i += unit) d.block(*o, raw + i, got - i < unit ? got - i : unit, w.bits, left);
      } else {
        for (int i = 0; i + unit <= got && left && !o->stop; i += unit, left--) {
          const uint8_t* q = raw + i;
          int v = w.bits == 8 ? (q[0] - 128) * 256 : int16_t(q[0] | q[1] << 8);
          if (w.channels == 2) v = (v + (w.bits == 8 ? (q[1] - 128) * 256 : int16_t(q[2] | q[3] << 8))) / 2;
          o->put(v);
        }
      }
      if (got < ask) break;
    }
    o->flush();
  } while (p.loop && h.pcmBlocks() && o->ok && !o->stop && o->sent > 0);
  bool ok = o->ok;
  h.closeRead();
  delete[] raw;
  delete o;
  return ok;
}

// ---------- Фоновое воспроизведение ----------
namespace {
struct WavStream : Source, Sink {
  static const int CAP = 8192;
  Hal& h;
  std::string file;
  Wav w;
  Play p;
  Output out;
  int16_t* ring;
  volatile uint32_t head = 0, tail = 0;
  uint8_t* raw;
  int want, unit;
  bool done = false;
  uint32_t at = 0, left = 0, mzfLeft = 0, startAt = 0, startSkip = 0;
  Decoder d;
  Feed* feed = nullptr;
  uint32_t produced = 0;

  static int unitOf(const Wav& w) { return w.bits <= 4 ? w.block : w.bits == 100 ? 1 : w.channels * w.bits / 8; }
  WavStream(Hal& hh, const std::string& f, const Wav& ww, const Play& pp)
      : h(hh), file(f), w(ww), p(pp), out(hh, ww.rate, pp.kind, pp.volume) {
    out.bits = pp.bits;
    out.boost = pp.boost;
    out.sink = this;
    unit = unitOf(w);
    if (unit < 1) unit = 1;
    int perUnit = w.bits == 1 ? 8 : w.bits <= 4 ? (unit - 4) * (8 / w.bits) + 1 : 1;  // отсчётов в одной единице
    if (perUnit < 1) perUnit = 1;
    int units = 2048 / perUnit;
    want = (units < 1 ? 1 : units) * unit;
    if (want > 8192) want = unit;
    if (w.bits == 100) want = 1024;  // MZF: чтение кусками, блоки разбирает Feed
    ring = new int16_t[CAP];
    raw = new uint8_t[want];
    rewind(p.start);
  }
  ~WavStream() override {
    delete feed;
    delete[] raw;
    delete[] ring;
    h.closeRead();
  }
  void rewind(int percent) {
    percent = percent < 0 ? 0 : percent > 99 ? 99 : percent;
    startSkip = uint32_t(uint64_t(w.frames) * percent / 100);
    startAt = uint32_t(uint64_t(w.bytes) * percent / 100) / unit * unit;
    restart(startAt, startSkip);
  }
  void restart(uint32_t byteAt, uint32_t skipFrames) {
    delete feed;
    feed = nullptr;
    d = Decoder();
    done = false;
    produced = 0;
    if (w.bits == 100) {
      feed = new Feed(h, file, raw, want, w.data);
      mzfLeft = mzfSeek(*feed, w, skipFrames);
    } else {
      at = byteAt;
      left = w.frames - skipFrames;
    }
  }
  void push(const int16_t* b, int n) override {
    for (int i = 0; i < n; i++) {
      ring[head % CAP] = b[i];
      head = head + 1;
    }
  }
  int render(int16_t* o, int n) override {  // второе ядро: только кольцо
    int got = 0;
    while (got < n && tail != head) {
      o[got++] = ring[tail % CAP];
      tail = tail + 1;
    }
    if (got) return got;
    if (done) return 0;
    for (int i = 0; i < n; i++) o[i] = 0;  // данные не успели: тишина, пока не подкачаем
    return n;
  }
  bool seek(int percent) override {  // только до запуска (из первого ядра)
    head = tail = 0;
    out.n = 0;
    rewind(percent);
    return true;
  }
  uint32_t length() const override { return w.frames; }
  int rate() const override { return w.rate; }
  void finish() {
    out.flush();
    if (p.loop && produced > 0) restart(startAt, startSkip);
    else done = true;
  }
  void refill() override {
    for (int i = 0; i < 2 && !done && CAP - int(head - tail) >= 3072; i++) step();
  }
  void step() {
    if (w.bits == 100) {
      uint32_t before = out.sent;
      bool ok = mzfBlock(out, *feed, w, mzfLeft);
      out.flush();
      produced += out.sent - before;
      if (!ok) finish();
      return;
    }
    if (!left || at >= w.bytes) return finish();
    int ask = uint32_t(want) > w.bytes - at ? int(w.bytes - at) : want;
    int got = h.readAt(file, w.data + at, raw, ask);
    if (got <= 0) return finish();
    at += got;
    uint32_t before = out.sent + out.n;
    if (w.bits == 1) {
      for (int i = 0; i < got * 8 && left; i++, left--) d.bit(out, (raw[i / 8] >> (i & 7)) & 1);
    } else if (w.bits <= 4) {
      for (int i = 0; i + 4 < got && left; i += unit) d.block(out, raw + i, got - i < unit ? got - i : unit, w.bits, left);
    } else {
      for (int i = 0; i + unit <= got && left; i += unit, left--) {
        const uint8_t* q = raw + i;
        int v = w.bits == 8 ? (q[0] - 128) * 256 : int16_t(q[0] | q[1] << 8);
        if (w.channels == 2) v = (v + (w.bits == 8 ? (q[1] - 128) * 256 : int16_t(q[2] | q[3] << 8))) / 2;
        out.put(v);
      }
    }
    out.flush();
    produced += out.sent + out.n - before;
    if (got < ask) finish();
  }
};
}  // namespace

Source* openWavStream(Hal& h, const std::string& file, const Wav& w, const Play& p) {
  int free = h.freeRam();
  if (free >= 0 && free < 48) return nullptr;  // кольцо 16 КБ + буферы
  return new WavStream(h, file, w, p);
}

}  // namespace mof
