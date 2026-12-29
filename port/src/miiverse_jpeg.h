// A small JPEG writer, and a reader for the ordinary kind (baseline). Included by miiverse.c.
#include <math.h>
static const uint8_t kZig[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
                                 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static float sCos[8][8]; // [position][frequency], with its weight
static void jpeg_init(void)
{
   if (sCos[0][0] != 0) return;
   for (int x = 0; x < 8; x++) for (int u = 0; u < 8; u++) sCos[x][u] = 0.5f * (u ? 1 : 0.70710678f) * cosf((float)(2 * x + 1) * (float)u * 3.14159265f / 16);
}

// ---- writing: 4:4:4, the tables of the standard
static const uint8_t kQuant[2][64] = {
   {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99},
   {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99}};
static const uint8_t kDcBits[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1}, kDcVals[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
static const uint8_t kAcBits[16] = {0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7D};
static const uint8_t kAcVals[162] = {
   0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xA1, 0x08, 0x23, 0x42, 0xB1,
   0xC1, 0x15, 0x52, 0xD1, 0xF0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0A, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x34, 0x35, 0x36, 0x37,
   0x38, 0x39, 0x3A, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4A, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5A, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A,
   0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8A, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9A, 0xA2, 0xA3,
   0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB2, 0xB3, 0xB4, 0xB5, 0xB6, 0xB7, 0xB8, 0xB9, 0xBA, 0xC2, 0xC3, 0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xCA, 0xD2, 0xD3,
   0xD4, 0xD5, 0xD6, 0xD7, 0xD8, 0xD9, 0xDA, 0xE1, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xEA, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8, 0xF9, 0xFA};
typedef struct { uint8_t *out; int n, max; uint32_t bits; int have; } JpegOut;
static void jo_byte(JpegOut *o, int b) { if (o->n < o->max) o->out[o->n] = (uint8_t)b; o->n++; }
static void jo_bits(JpegOut *o, uint32_t v, int n)
{
   o->bits = o->bits << n | (v & ((1u << n) - 1));
   for (o->have += n; o->have >= 8; o->have -= 8) { int b = o->bits >> (o->have - 8) & 255; jo_byte(o, b); if (b == 255) jo_byte(o, 0); }
}
static void jo_codes(const uint8_t bits[16], const uint8_t *vals, uint16_t code[256], uint8_t len[256])
{
   uint32_t c = 0;
   for (int l = 0, k = 0; l < 16; l++, c <<= 1) for (int i = 0; i < bits[l]; i++, k++) { code[vals[k]] = (uint16_t)c++; len[vals[k]] = (uint8_t)(l + 1); }
}
static int jo_size(int v) { int n = 0; for (v = abs(v); v; v >>= 1) n++; return n; }

// Returns the number of bytes, 0: it does not fit
static int jpeg_write(const uint8_t *rgba, int w, int h, int pitch, int quality, uint8_t *out, int max)
{
   jpeg_init();
   JpegOut o = {out, 0, max, 0, 0};
   uint8_t q[2][64];
   int scale = quality < 50 ? 5000 / quality : 200 - quality * 2;
   for (int t = 0; t < 2; t++) for (int i = 0; i < 64; i++) { int v = (kQuant[t][i] * scale + 50) / 100; q[t][i] = (uint8_t)(v < 1 ? 1 : v > 255 ? 255 : v); }
   static const uint8_t head[] = {0xFF, 0xD8, 0xFF, 0xE0, 0, 16, 'J', 'F', 'I', 'F', 0, 1, 1, 0, 0, 1, 0, 1, 0, 0};
   for (unsigned i = 0; i < sizeof(head); i++) jo_byte(&o, head[i]);
   for (int t = 0; t < 2; t++) { jo_byte(&o, 0xFF); jo_byte(&o, 0xDB); jo_byte(&o, 0); jo_byte(&o, 67); jo_byte(&o, t); for (int i = 0; i < 64; i++) jo_byte(&o, q[t][kZig[i]]); }
   const uint8_t size[] = {0xFF, 0xC0, 0, 17, 8, (uint8_t)(h >> 8), (uint8_t)h, (uint8_t)(w >> 8), (uint8_t)w, 3, 1, 0x11, 0, 2, 0x11, 1, 3, 0x11, 1};
   for (unsigned i = 0; i < sizeof(size); i++) jo_byte(&o, size[i]);
   for (int ac = 0; ac < 2; ac++) {
      int n = ac ? 162 : 12;
      jo_byte(&o, 0xFF); jo_byte(&o, 0xC4); jo_byte(&o, 0); jo_byte(&o, 19 + n); jo_byte(&o, ac << 4);
      for (int i = 0; i < 16; i++) jo_byte(&o, ac ? kAcBits[i] : kDcBits[i]);
      for (int i = 0; i < n; i++) jo_byte(&o, ac ? kAcVals[i] : kDcVals[i]);
   }
   static const uint8_t scan[] = {0xFF, 0xDA, 0, 12, 3, 1, 0, 2, 0, 3, 0, 0, 63, 0};
   for (unsigned i = 0; i < sizeof(scan); i++) jo_byte(&o, scan[i]);
   static uint16_t dc[256], ac[256];
   static uint8_t dcn[256], acn[256];
   jo_codes(kDcBits, kDcVals, dc, dcn);
   jo_codes(kAcBits, kAcVals, ac, acn);
   int last[3] = {0};
   for (int y = 0; y < h; y += 8) for (int x = 0; x < w; x += 8) {
      float in[3][64];
      for (int j = 0; j < 8; j++) for (int i = 0; i < 8; i++) {
         const uint8_t *p = rgba + (y + j < h ? y + j : h - 1) * pitch + 4 * (x + i < w ? x + i : w - 1);
         float r = p[0], g = p[1], b = p[2];
         in[0][8 * j + i] = 0.299f * r + 0.587f * g + 0.114f * b - 128;
         in[1][8 * j + i] = -0.168736f * r - 0.331264f * g + 0.5f * b;
         in[2][8 * j + i] = 0.5f * r - 0.418688f * g - 0.081312f * b;
      }
      for (int c = 0; c < 3; c++) {
         float row[64];
         int v[64];
         for (int j = 0; j < 8; j++) for (int u = 0; u < 8; u++) { float s = 0; for (int i = 0; i < 8; i++) s += in[c][8 * j + i] * sCos[i][u]; row[8 * j + u] = s; }
         for (int u = 0; u < 8; u++) for (int k = 0; k < 8; k++) { float s = 0; for (int j = 0; j < 8; j++) s += row[8 * j + u] * sCos[j][k]; s /= q[c > 0][8 * k + u]; v[8 * k + u] = (int)(s < 0 ? s - 0.5f : s + 0.5f); }
         int d = v[0] - last[c], n = jo_size(d), run = 0;
         last[c] = v[0];
         jo_bits(&o, dc[n], dcn[n]);
         if (n) jo_bits(&o, (uint32_t)(d < 0 ? d - 1 : d), n);
         for (int i = 1; i < 64; i++) {
            int a = v[kZig[i]];
            if (!a) { run++; continue; }
            for (; run > 15; run -= 16) jo_bits(&o, ac[0xF0], acn[0xF0]);
            n = jo_size(a);
            jo_bits(&o, ac[run << 4 | n], acn[run << 4 | n]);
            jo_bits(&o, (uint32_t)(a < 0 ? a - 1 : a), n);
            run = 0;
         }
         if (run) jo_bits(&o, ac[0], acn[0]);
      }
   }
   jo_bits(&o, 0x7F, 7);
   jo_byte(&o, 0xFF);
   jo_byte(&o, 0xD9);
   return o.n <= max ? o.n : 0;
}

// ---- reading
typedef struct { uint8_t bits[17]; uint8_t vals[256]; int from[17], first[18]; int there; } JpegCodes;
typedef struct { const uint8_t *p, *end; uint32_t bits; int have, bad; } JpegIn;
static int ji_bit(JpegIn *s)
{
   if (!s->have) {
      if (s->p >= s->end) { s->bad++; return 0; }
      int b = *s->p;
      if (b == 0xFF) { if (s->p + 1 < s->end && s->p[1] == 0) s->p += 2; else { s->bad++; return 0; } } // a marker: no more here
      else s->p++;
      s->bits = (uint32_t)b;
      s->have = 8;
   }
   return s->bits >> --s->have & 1;
}
static int ji_code(JpegIn *s, const JpegCodes *c)
{
   int v = 0;
   for (int l = 1; l <= 16; l++) { v = v << 1 | ji_bit(s); int i = v - c->first[l]; if (i >= 0 && i < c->bits[l]) return c->vals[(c->from[l] + i) & 255]; }
   s->bad += 1000;
   return 0;
}
static int ji_value(JpegIn *s, int n)
{
   int v = 0;
   for (int i = 0; i < n; i++) v = v << 1 | ji_bit(s);
   return n && v < 1 << (n - 1) ? v - (1 << n) + 1 : v;
}

// To RGBA, smaller by a whole number so that it is no wider than `most`. NULL: not this kind, or broken. To free().
static uint8_t *jpeg_read(const uint8_t *d, int n, int most, int *ow, int *oh)
{
   jpeg_init();
   static JpegCodes codes[2][4];
   static uint16_t quant[4][64];
   struct { int id, h, v, q, dc, ac, last; uint8_t *px; int w; } c[3] = {{0}};
   int w = 0, h = 0, parts = 0, every = 0, at = 2, hm = 1, vm = 1;
   memset(codes, 0, sizeof(codes));
   memset(quant, 0, sizeof(quant));
   if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return NULL;
   for (;;) {
      if (at + 4 > n || d[at] != 0xFF) return NULL;
      int m = d[at + 1], len = d[at + 2] << 8 | d[at + 3];
      if (m == 0xFF) { at++; continue; }
      const uint8_t *p = d + at + 4, *e = d + at + 2 + len;
      if (len < 2 || at + 2 + len > n) return NULL;
      at += 2 + len;
      if (m == 0xDB) while (p < e) {
         int t = *p & 3, wide = *p >> 4;
         p++;
         if (p + (wide ? 128 : 64) > e) return NULL;
         for (int i = 0; i < 64; i++) { quant[t][kZig[i]] = wide ? (uint16_t)(p[0] << 8 | p[1]) : p[0]; p += wide ? 2 : 1; }
      } else if (m == 0xC4) while (p + 17 <= e) {
         JpegCodes *k = &codes[*p >> 4 & 1][*p & 3];
         int all = 0, v = 0;
         for (int l = 1; l <= 16; l++) { k->bits[l] = p[l]; k->from[l] = all; k->first[l] = v; all += p[l]; v = (v + p[l]) << 1; }
         p += 17;
         if (all > 256 || p + all > e) return NULL;
         memcpy(k->vals, p, (size_t)all);
         k->there = 1;
         p += all;
      } else if (m == 0xDD && len >= 4) every = p[0] << 8 | p[1];
      else if (m == 0xC0 || m == 0xC1) {
         if (len < 8 || p[0] != 8 || parts) return NULL;
         h = p[1] << 8 | p[2]; w = p[3] << 8 | p[4]; parts = p[5];
         if ((parts != 1 && parts != 3) || len < 8 + 3 * parts || w < 1 || h < 1 || w > 2048 || h > 2048) return NULL;
         for (int i = 0; i < parts; i++) {
            c[i].id = p[6 + 3 * i]; c[i].h = p[7 + 3 * i] >> 4; c[i].v = p[7 + 3 * i] & 15; c[i].q = p[8 + 3 * i] & 3;
            if (c[i].h < 1 || c[i].h > 2 || c[i].v < 1 || c[i].v > 2) return NULL;
            if (c[i].h > hm) hm = c[i].h;
            if (c[i].v > vm) vm = c[i].v;
         }
         if (parts == 1) hm = vm = c[0].h = c[0].v = 1;
      } else if (m >= 0xC2 && m <= 0xCF && m != 0xC8 && m != 0xCC) return NULL;
      else if (m == 0xDA) {
         if (!parts || p[0] != parts || len < 6 + 2 * parts) return NULL;
         for (int i = 0; i < parts; i++) { c[i].dc = p[2 + 2 * i] >> 4 & 3; c[i].ac = p[2 + 2 * i] & 3; if (!codes[0][c[i].dc].there || !codes[1][c[i].ac].there) return NULL; }
         break;
      } else if (m == 0xD9) return NULL;
   }
   int mw = (w + 8 * hm - 1) / (8 * hm), mh = (h + 8 * vm - 1) / (8 * vm), ok = 1, by = 1;
   for (int i = 0; i < parts; i++) { c[i].w = mw * 8 * c[i].h; c[i].px = malloc((size_t)(c[i].w * mh * 8 * c[i].v)); ok &= c[i].px != NULL; }
   JpegIn s = {d + at, d + n, 0, 0, 0};
   for (int m = 0; ok && m < mw * mh && s.bad < 64; m++) {
      if (every && m && m % every == 0) {
         s.have = 0;
         while (s.p + 1 < s.end && !(s.p[0] == 0xFF && s.p[1] >= 0xD0 && s.p[1] <= 0xD7)) s.p++;
         s.p += 2;
         for (int i = 0; i < 3; i++) c[i].last = 0;
      }
      for (int i = 0; i < parts; i++) for (int bv = 0; bv < c[i].v; bv++) for (int bh = 0; bh < c[i].h; bh++) {
         float v[64] = {0}, half[64];
         c[i].last += ji_value(&s, ji_code(&s, &codes[0][c[i].dc]) & 15);
         v[0] = (float)(c[i].last * quant[c[i].q][0]);
         for (int k = 1; k < 64; k++) {
            int a = ji_code(&s, &codes[1][c[i].ac]);
            if (!(a & 15)) { if (a != 0xF0) break; k += 15; continue; }
            k += a >> 4;
            int x = ji_value(&s, a & 15);
            if (k > 63) { s.bad += 1000; break; }
            v[kZig[k]] = (float)(x * quant[c[i].q][kZig[k]]);
         }
         for (int j = 0; j < 8; j++) for (int x = 0; x < 8; x++) { float t = 0; for (int u = 0; u < 8; u++) t += v[8 * j + u] * sCos[x][u]; half[8 * j + x] = t; }
         uint8_t *to = c[i].px + ((m / mw) * c[i].v + bv) * 8 * c[i].w + ((m % mw) * c[i].h + bh) * 8;
         for (int x = 0; x < 8; x++) for (int y = 0; y < 8; y++) { float t = 128.5f; for (int u = 0; u < 8; u++) t += half[8 * u + x] * sCos[y][u]; to[y * c[i].w + x] = (uint8_t)(t < 0 ? 0 : t > 255 ? 255 : t); }
      }
   }
   while (w / by > most) by++;
   int tw = w / by, th = h / by;
   uint8_t *out = ok && s.bad < 64 && th ? malloc((size_t)(4 * tw * th)) : NULL;
   for (int y = 0; out && y < th; y++) for (int x = 0; x < tw; x++) {
      int sum[3] = {0};
      for (int j = 0; j < by; j++) for (int k = 0; k < by; k++) for (int i = 0; i < parts; i++) sum[i] += c[i].px[(y * by + j) * c[i].v / vm * c[i].w + (x * by + k) * c[i].h / hm];
      float q = 1.0f / (float)(by * by), Y = (float)sum[0] * q, B = parts > 1 ? (float)sum[1] * q - 128 : 0, R = parts > 1 ? (float)sum[2] * q - 128 : 0;
      float rgb[3] = {Y + 1.402f * R, Y - 0.344136f * B - 0.714136f * R, Y + 1.772f * B};
      uint8_t *t = out + 4 * (y * tw + x);
      for (int i = 0; i < 3; i++) t[i] = (uint8_t)(rgb[i] < 0 ? 0 : rgb[i] > 255 ? 255 : rgb[i]);
      t[3] = 255;
   }
   for (int i = 0; i < parts; i++) free(c[i].px);
   *ow = tw; *oh = th;
   return out;
}
