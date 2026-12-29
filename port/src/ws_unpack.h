// The workshop's own readers of what makers put on GameBanana: zip, 7z (LZMA, LZMA2) and PNG. What comes in was made by
// someone else: every length is checked. No Wii U in here: tools/ws_test.c runs it on a PC too. Included by workshop.c.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define WS_MOST (64u << 20) // unpacked, of one download
typedef struct { char name[64]; uint8_t *data; uint32_t size; int fam; } WsFile; // the name without its folders
typedef struct { int count, more; uint32_t bytes; WsFile file[128]; } WsFiles;
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be32(const uint8_t *p) { return p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24; }
static uint32_t le16(const uint8_t *p) { return (uint32_t)(p[0] | p[1] << 8); }
static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static uint32_t ws_crc32(const uint8_t *p, uint32_t n)
{
   static uint32_t t[256];
   if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; t[i] = c; }
   uint32_t c = ~0u;
   while (n--) c = c >> 8 ^ t[(c ^ *p++) & 255];
   return ~c;
}

// ---- deflate
typedef struct { const uint8_t *p, *end; uint32_t bits; int have, bad; } InBits;
static uint32_t in_bits(InBits *b, int n)
{
   while (b->have < n) { if (b->p >= b->end) { b->bad = 1; b->have += 8; continue; } b->bits |= (uint32_t)*b->p++ << b->have; b->have += 8; }
   uint32_t v = b->bits & ((1u << n) - 1);
   b->bits >>= n;
   b->have -= n;
   return v;
}
typedef struct { uint16_t count[16], symbol[288]; } Huff;
static int huff_make(Huff *h, const uint8_t *len, int n)
{
   uint16_t at[16];
   int left = 1;
   memset(h->count, 0, sizeof(h->count));
   for (int i = 0; i < n; i++) h->count[len[i]]++;
   for (int i = 1; i < 16; i++) { left = left * 2 - h->count[i]; if (left < 0) return 0; }
   at[1] = 0;
   for (int i = 1; i < 15; i++) at[i + 1] = (uint16_t)(at[i] + h->count[i]);
   for (int i = 0; i < n; i++) if (len[i]) h->symbol[at[len[i]]++] = (uint16_t)i;
   return 1;
}
static int huff_get(InBits *b, const Huff *h)
{
   int code = 0, first = 0, index = 0;
   for (int l = 1; l < 16; l++) {
      code |= (int)in_bits(b, 1);
      int c = h->count[l];
      if (code - c < first) return h->symbol[index + (code - first)];
      index += c; first = (first + c) * 2; code *= 2;
   }
   b->bad = 1;
   return -1;
}
// Returns how much came out; `size` is the room there is
static uint32_t ws_inflate(const uint8_t *in, uint32_t n, uint8_t *out, uint32_t size)
{
   static const uint16_t lb[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
   static const uint8_t le[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
   static const uint16_t db[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
   static const uint8_t de[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
   static const uint8_t order[] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
   InBits b = {in, in + n, 0, 0, 0};
   Huff *hl = malloc(2 * sizeof(Huff)), *hd = hl + 1;
   uint32_t o = 0;
   if (!hl) return 0;
   for (int last = 0; !last && !b.bad;) {
      last = (int)in_bits(&b, 1);
      int type = (int)in_bits(&b, 2);
      uint8_t len[320];
      if (type == 0) {
         b.bits = 0; b.have = 0;
         if (b.end - b.p < 4) { b.bad = 1; break; }
         uint32_t l = le16(b.p);
         b.p += 4;
         if ((uint32_t)(b.end - b.p) < l || size - o < l) { b.bad = 1; break; }
         memcpy(out + o, b.p, l);
         b.p += l; o += l;
         continue;
      }
      if (type == 1) {
         for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
         huff_make(hl, len, 288);
         memset(len, 5, 30);
         huff_make(hd, len, 30);
      } else if (type == 2) {
         int nl = (int)in_bits(&b, 5) + 257, nd = (int)in_bits(&b, 5) + 1, nc = (int)in_bits(&b, 4) + 4;
         memset(len, 0, sizeof(len));
         for (int i = 0; i < nc; i++) len[order[i]] = (uint8_t)in_bits(&b, 3);
         if (nl > 286 || nd > 30 || !huff_make(hl, len, 19)) { b.bad = 1; break; }
         memset(len, 0, sizeof(len));
         for (int i = 0; i < nl + nd && !b.bad;) {
            int s = huff_get(&b, hl), v = 0, r = 1;
            if (s < 0) break;
            if (s < 16) v = s;
            else if (s == 16) { if (!i) { b.bad = 1; break; } v = len[i - 1]; r = 3 + (int)in_bits(&b, 2); }
            else r = s == 17 ? 3 + (int)in_bits(&b, 3) : 11 + (int)in_bits(&b, 7);
            if (i + r > nl + nd) { b.bad = 1; break; }
            while (r--) len[i++] = (uint8_t)v;
         }
         uint8_t dl[30];
         memcpy(dl, len + nl, (size_t)nd);
         if (b.bad || !huff_make(hl, len, nl) || !huff_make(hd, dl, nd)) { b.bad = 1; break; }
      } else { b.bad = 1; break; }
      while (!b.bad) {
         int s = huff_get(&b, hl);
         if (s < 0 || s == 256) break;
         if (s < 256) { if (o >= size) { b.bad = 1; break; } out[o++] = (uint8_t)s; continue; }
         s -= 257;
         if (s > 28) { b.bad = 1; break; }
         uint32_t l = lb[s] + in_bits(&b, le[s]);
         int d = huff_get(&b, hd);
         if (d < 0 || d > 29) { b.bad = 1; break; }
         uint32_t back = db[d] + in_bits(&b, de[d]);
         if (back > o || size - o < l) { b.bad = 1; break; }
         for (; l; l--, o++) out[o] = out[o - back];
      }
   }
   free(hl);
   return b.bad ? 0 : o;
}

// ---- LZMA (the format of the LZMA specification), as one block or in the chunks of LZMA2
typedef struct {
   const uint8_t *p, *end;
   uint32_t range, code;
   uint8_t *out;
   uint32_t at, size, rep[4], state;
   int lc, lp, pb, bad;
   uint16_t match[12][16], isrep[12], g0[12], g1[12], g2[12], long0[12][16], slot[4][64], spec[128], align[16];
   uint16_t len[2][2 + 16 * 8 * 2 + 256]; // of a match, of a repeat: choice, choice 2, low, middle, high
   uint16_t lit[0x300 << 4];
} Lzma;
static void lz_reset(Lzma *z)
{
   for (uint16_t *q = &z->match[0][0]; (uint8_t *)q < (uint8_t *)z + sizeof(*z); q++) *q = 1024;
   z->state = 0;
   z->rep[0] = z->rep[1] = z->rep[2] = z->rep[3] = 0;
}
static void lz_start(Lzma *z)
{
   z->range = ~0u; z->code = 0;
   if (z->end - z->p < 5 || z->p[0]) { z->bad = 1; return; }
   z->code = be32(z->p + 1);
   z->p += 5;
}
static inline void lz_fill(Lzma *z) { if (z->range < 1u << 24) { z->range <<= 8; if (z->p < z->end) z->code = z->code << 8 | *z->p++; else { z->code <<= 8; z->bad++; } } }
static inline uint32_t lz_bit(Lzma *z, uint16_t *q)
{
   lz_fill(z);
   uint32_t v = *q, bound = (z->range >> 11) * v;
   if (z->code < bound) { *q = (uint16_t)(v + ((2048 - v) >> 5)); z->range = bound; return 0; }
   *q = (uint16_t)(v - (v >> 5));
   z->code -= bound; z->range -= bound;
   return 1;
}
static uint32_t lz_tree(Lzma *z, uint16_t *q, int bits) { uint32_t m = 1; for (int i = 0; i < bits; i++) m = m << 1 | lz_bit(z, q + m); return m - (1u << bits); }
static uint32_t lz_back(Lzma *z, uint16_t *q, int bits) { uint32_t m = 1, v = 0; for (int i = 0; i < bits; i++) { uint32_t b = lz_bit(z, q + m); m = m << 1 | b; v |= b << i; } return v; }
static uint32_t lz_length(Lzma *z, uint16_t *q, uint32_t ps)
{
   if (!lz_bit(z, q)) return lz_tree(z, q + 2 + ps * 8, 3);
   if (!lz_bit(z, q + 1)) return 8 + lz_tree(z, q + 2 + 128 + ps * 8, 3);
   return 16 + lz_tree(z, q + 2 + 256, 8);
}
static int lz_run(Lzma *z, uint32_t to) // until `to` bytes are out
{
   while (z->at < to && !z->bad) {
      uint32_t ps = z->at & ((1u << z->pb) - 1), len;
      if (!lz_bit(z, &z->match[z->state][ps])) {
         uint32_t before = z->at ? z->out[z->at - 1] : 0, m = 1;
         uint16_t *q = z->lit + 0x300 * (((z->at & ((1u << z->lp) - 1)) << z->lc) + (before >> (8 - z->lc)));
         if (z->state >= 7) {
            if (z->rep[0] >= z->at) return 0;
            uint32_t mb = z->out[z->at - z->rep[0] - 1];
            do { uint32_t b = mb >> 7 & 1, k; mb <<= 1; k = lz_bit(z, q + ((1 + b) << 8) + m); m = m << 1 | k; if (b != k) break; } while (m < 256);
         }
         while (m < 256) m = m << 1 | lz_bit(z, q + m);
         z->out[z->at++] = (uint8_t)m;
         z->state = z->state < 4 ? 0 : z->state < 10 ? z->state - 3 : z->state - 6;
         continue;
      }
      if (lz_bit(z, &z->isrep[z->state])) {
         if (!lz_bit(z, &z->g0[z->state])) {
            if (!lz_bit(z, &z->long0[z->state][ps])) {
               if (z->rep[0] >= z->at) return 0;
               z->state = z->state < 7 ? 9 : 11;
               z->out[z->at] = z->out[z->at - z->rep[0] - 1];
               z->at++;
               continue;
            }
         } else {
            uint32_t d;
            if (!lz_bit(z, &z->g1[z->state])) d = z->rep[1];
            else {
               if (!lz_bit(z, &z->g2[z->state])) d = z->rep[2];
               else { d = z->rep[3]; z->rep[3] = z->rep[2]; }
               z->rep[2] = z->rep[1];
            }
            z->rep[1] = z->rep[0];
            z->rep[0] = d;
         }
         len = lz_length(z, z->len[1], ps);
         z->state = z->state < 7 ? 8 : 11;
      } else {
         z->rep[3] = z->rep[2]; z->rep[2] = z->rep[1]; z->rep[1] = z->rep[0];
         len = lz_length(z, z->len[0], ps);
         z->state = z->state < 7 ? 7 : 10;
         uint32_t s = lz_tree(z, z->slot[len < 4 ? len : 3], 6), d = s;
         if (s >= 4) {
            int bits = (int)(s >> 1) - 1;
            d = (2 | (s & 1)) << bits;
            if (s < 14) d += lz_back(z, z->spec + d - s, bits);
            else {
               uint32_t v = 0;
               for (int i = 0; i < bits - 4; i++) { lz_fill(z); z->range >>= 1; uint32_t t = z->code >= z->range; if (t) z->code -= z->range; v = v << 1 | t; }
               d += v << 4;
               d += lz_back(z, z->align, 4);
            }
         }
         if (d == ~0u) return 0; // an end mark: not in these
         z->rep[0] = d;
      }
      len += 2;
      if (z->rep[0] >= z->at || len > to - z->at) return 0;
      for (uint32_t b = z->rep[0] + 1; len; len--, z->at++) z->out[z->at] = z->out[z->at - b];
   }
   return z->bad < 6; // it may ask for a few bytes past the end
}
static int lz_props(Lzma *z, int d) { if (d >= 225) return 0; z->lc = d % 9; z->lp = d / 9 % 5; z->pb = d / 45; return z->lc + z->lp <= 4; }
static int ws_lzma(int two, const uint8_t *props, uint32_t np, const uint8_t *in, uint32_t n, uint8_t *out, uint32_t size)
{
   Lzma *z = calloc(1, sizeof(Lzma));
   int ok = 0;
   if (!z) return 0;
   z->p = in; z->end = in + n; z->out = out; z->size = size;
   if (!two) {
      if (np == 5 && lz_props(z, props[0])) { lz_reset(z); lz_start(z); ok = !z->bad && lz_run(z, size); }
   } else {
      const uint8_t *p = in, *end = in + n;
      while (p < end) {
         int c = *p++;
         if (!c) { ok = z->at == size; break; }
         if (c < 3) {
            if (end - p < 2) break;
            uint32_t l = ((uint32_t)p[0] << 8 | p[1]) + 1;
            p += 2;
            if ((uint32_t)(end - p) < l || size - z->at < l) break;
            memcpy(out + z->at, p, l);
            p += l; z->at += l;
         } else if (c & 0x80) {
            if (end - p < 5) break;
            uint32_t l = ((uint32_t)(c & 31) << 16 | (uint32_t)p[0] << 8 | p[1]) + 1, k = ((uint32_t)p[2] << 8 | p[3]) + 1;
            p += 4;
            if (c >> 5 & 2 && !lz_props(z, *p++)) break;
            if (c >> 5 & 3) lz_reset(z);
            if ((uint32_t)(end - p) < k || size - z->at < l) break;
            z->p = p; z->end = p + k; z->bad = 0;
            lz_start(z);
            if (z->bad || !lz_run(z, z->at + l)) break;
            p += k;
         } else break;
      }
   }
   free(z);
   return ok;
}

// ---- the archives
static const char *ws_last(const char *s) { const char *o = s; for (; *s; s++) if (*s == '/' || *s == '\\') o = s + 1; return o; }
static int ws_want(const char *path) // the kinds of files a skin or a set of standees is made of
{
   static const char *const kind[] = {".ckd", ".png", ".pbk", ".tga", ".hd", ".dds"};
   size_t n = strlen(path);
   const char *l = ws_last(path);
   if (!*l || *l == '.' || strstr(path, "__MACOSX") || strlen(l) >= 64) return 0;
   for (unsigned i = 0; i < sizeof(kind) / sizeof(kind[0]); i++) {
      size_t k = strlen(kind[i]), j = 0;
      while (n > k && j < k && (path[n - k + j] | 32) == (kind[i][j] | 32)) j++;
      if (j == k) return 1;
   }
   return 0;
}
static uint8_t *ws_room(WsFiles *f, const char *path, uint32_t size) // room for a file, or NULL: not this one
{
   if (!ws_want(path) || !size || size > WS_MOST - f->bytes) return NULL;
   if (strstr(path, "/sound/") || strstr(path, "\\sound\\") || strstr(path, ".wav") || strstr(path, ".act.") || strstr(path, ".isc.") || strstr(path, ".isg.") || strstr(path, ".fcg.")) return NULL; // a big pack has many of them
   if (f->count == 128) { f->more = 1; return NULL; }
   uint8_t *p = malloc(size);
   if (!p) { f->more = 1; return NULL; }
   WsFile *w = &f->file[f->count++];
   static const char *const folder[3] = {"rayman", "globox", "teensy"};
   w->fam = -1;
   for (int i = 0; i < 3; i++) { char in[24]; snprintf(in, sizeof(in), "%s/animation/", folder[i]); if (strstr(path, in)) w->fam = i; } // whose picture it is, when its own name does not say so
   strcpy(w->name, ws_last(path));
   for (char *c = w->name; *c; c++) if (*c >= 'A' && *c <= 'Z') *c = (char)(*c + 32);
   char *copy = strstr(w->name, " ("), *dot = copy ? strchr(copy, '.') : NULL; // "teensy_a1 (1).png": saved twice by a browser
   if (dot && dot[-1] == ')') memmove(copy, dot, strlen(dot) + 1);
   w->data = p;
   w->size = size;
   f->bytes += size;
   return p;
}
static void ws_drop(WsFiles *f) { if (f->count) { f->count--; f->bytes -= f->file[f->count].size; free(f->file[f->count].data); } }
static void ws_free(WsFiles *f) { while (f->count) ws_drop(f); }
static int ws_zip(const uint8_t *a, uint32_t n, WsFiles *f)
{
   uint32_t e = n - 22;
   while (e && n - e < 65600 && le32(a + e) != 0x06054B50) e--;
   if (le32(a + e) != 0x06054B50) return 0;
   uint32_t many = le16(a + e + 10), p = le32(a + e + 16);
   for (uint32_t i = 0; i < many; i++) {
      if (p > n - 46 || le32(a + p) != 0x02014B50) return 0;
      uint32_t flags = le16(a + p + 8), how = le16(a + p + 10), crc = le32(a + p + 16), in = le32(a + p + 20), size = le32(a + p + 24), nl = le16(a + p + 28), at = le32(a + p + 42);
      if (nl > n - p - 46) return 0;
      char name[300];
      uint32_t k = nl < sizeof(name) - 1 ? nl : (uint32_t)sizeof(name) - 1;
      memcpy(name, a + p + 46 + nl - k, k); // the end of it counts
      name[k] = 0;
      p += 46 + nl + le16(a + p + 30) + le16(a + p + 32);
      if (flags & 1 || at > n - 30 || le32(a + at) != 0x04034B50) continue;
      uint64_t from = (uint64_t)at + 30 + le16(a + at + 26) + le16(a + at + 28);
      if (from + in > n) continue;
      uint8_t *o = ws_room(f, name, size);
      if (!o) continue;
      int ok = how == 0 ? in == size : how == 8 ? ws_inflate(a + from, in, o, size) == size : 0;
      if (ok && how == 0) memcpy(o, a + from, size);
      if (!ok || ws_crc32(o, size) != crc) ws_drop(f);
   }
   return 1;
}

typedef struct { const uint8_t *p, *end; int bad; } Z7;
static uint32_t z7_byte(Z7 *z) { if (z->p >= z->end) { z->bad = 1; return 0; } return *z->p++; }
static uint64_t z7_num(Z7 *z)
{
   uint32_t first = z7_byte(z), mask = 0x80;
   uint64_t v = 0;
   for (int i = 0; i < 8; i++, mask >>= 1) {
      if (!(first & mask)) return v + ((uint64_t)(first & (mask - 1)) << (8 * i));
      v |= (uint64_t)z7_byte(z) << (8 * i);
   }
   return v;
}
static uint32_t z7_small(Z7 *z, uint32_t most) { uint64_t v = z7_num(z); if (v > most) { z->bad = 1; return 0; } return (uint32_t)v; }
static void z7_skip(Z7 *z, uint64_t n) { if (n > (uint64_t)(z->end - z->p)) z->bad = 1; else z->p += n; }
static uint32_t z7_bits(Z7 *z, uint8_t *b, uint32_t n) // how many are set
{
   uint32_t v = 0, m = 0, k = 0;
   for (uint32_t i = 0; i < n; i++, m >>= 1) { if (!m) { v = z7_byte(z); m = 0x80; } b[i] = (v & m) != 0; k += b[i]; }
   return k;
}
#define Z7_FOLDERS 64
#define Z7_FILES 2048
typedef struct { uint32_t how, np; const uint8_t *props; uint32_t in, out, files, crc, has; } Z7Folder; // of one coder: what skins are packed with
typedef struct { uint32_t from, folders, streams; Z7Folder f[Z7_FOLDERS]; uint32_t size[Z7_FILES], crc[Z7_FILES]; uint8_t has[Z7_FILES]; } Z7Streams;
static void z7_digests(Z7 *z, uint8_t *has, uint32_t *crc, uint32_t n)
{
   if (z7_byte(z)) memset(has, 1, n);
   else z7_bits(z, has, n);
   for (uint32_t i = 0; i < n; i++) if (has[i]) { if (z->end - z->p < 4) { z->bad = 1; return; } crc[i] = le32(z->p); z->p += 4; }
}
static void z7_streams(Z7 *z, Z7Streams *s)
{
   uint32_t packs = 0, id;
   memset(s, 0, sizeof(*s));
   while ((id = z7_byte(z)) && !z->bad) {
      if (id == 6) {
         s->from = z7_small(z, ~0u);
         packs = z7_small(z, Z7_FOLDERS);
         while ((id = z7_byte(z)) && !z->bad) {
            if (id == 9) for (uint32_t i = 0; i < packs; i++) s->f[i].in = z7_small(z, ~0u);
            else if (id == 10) { uint8_t has[Z7_FOLDERS]; uint32_t crc[Z7_FOLDERS]; z7_digests(z, has, crc, packs); }
            else z->bad = 1;
         }
      } else if (id == 7) {
         if (z7_byte(z) != 11) { z->bad = 1; return; }
         s->folders = z7_small(z, Z7_FOLDERS);
         if (z7_byte(z) || s->folders != packs) { z->bad = 1; return; }
         for (uint32_t i = 0; i < s->folders && !z->bad; i++) {
            Z7Folder *f = &s->f[i];
            if (z7_num(z) != 1) { z->bad = 1; return; } // more than one step: not in use for skins
            uint32_t b = z7_byte(z), l = b & 15;
            if (b & 0xD0 || l > 3) { z->bad = 1; return; }
            f->how = 0;
            for (uint32_t k = 0; k < l; k++) f->how = f->how << 8 | z7_byte(z);
            if (b & 0x20) { f->np = z7_small(z, 16); f->props = z->p; z7_skip(z, f->np); }
            f->files = 1;
         }
         if (z7_byte(z) != 12) { z->bad = 1; return; }
         for (uint32_t i = 0; i < s->folders; i++) s->f[i].out = z7_small(z, WS_MOST);
         while ((id = z7_byte(z)) && !z->bad) {
            if (id != 10) { z->bad = 1; return; }
            uint8_t has[Z7_FOLDERS];
            uint32_t crc[Z7_FOLDERS];
            z7_digests(z, has, crc, s->folders);
            for (uint32_t i = 0; i < s->folders; i++) { s->f[i].has = has[i]; s->f[i].crc = crc[i]; }
         }
      } else if (id == 8) {
         uint32_t k = 0, open = 0;
         int sized = 0;
         id = z7_byte(z);
         if (id == 13) { for (uint32_t i = 0; i < s->folders; i++) s->f[i].files = z7_small(z, Z7_FILES); id = z7_byte(z); }
         for (; id && !z->bad; id = z7_byte(z)) {
            if (id == 9) {
               sized = 1;
               for (uint32_t i = 0; i < s->folders && !z->bad; i++) {
                  uint32_t left = s->f[i].out;
                  for (uint32_t j = 0; j < s->f[i].files; j++) {
                     uint32_t v = j + 1 < s->f[i].files ? z7_small(z, left) : left;
                     if (k >= Z7_FILES || z->bad) { z->bad = 1; return; }
                     s->size[k++] = v;
                     left -= v;
                  }
               }
               s->streams = k;
            } else if (id == 10) {
               if (!sized) { for (uint32_t i = 0; i < s->folders; i++) if (s->f[i].files == 1) s->size[k++] = s->f[i].out; else if (s->f[i].files) { z->bad = 1; return; } s->streams = k; sized = 1; }
               uint8_t has[Z7_FILES];
               static uint32_t crc[Z7_FILES];
               for (uint32_t i = 0; i < s->folders; i++) if (s->f[i].files != 1 || !s->f[i].has) open += s->f[i].files;
               if (open > Z7_FILES) { z->bad = 1; return; }
               z7_digests(z, has, crc, open);
               for (uint32_t i = 0, a = 0, o = 0; i < s->folders; i++) for (uint32_t j = 0; j < s->f[i].files; j++, a++) {
                  if (s->f[i].files == 1 && s->f[i].has) { s->has[a] = 1; s->crc[a] = s->f[i].crc; }
                  else { s->has[a] = has[o]; s->crc[a] = crc[o++]; }
               }
            } else z->bad = 1;
         }
         if (!sized) for (uint32_t i = 0; i < s->folders; i++) if (s->f[i].files == 1) { s->size[k++] = s->f[i].out; s->streams = k; }
      } else z->bad = 1;
   }
   if (!s->streams) for (uint32_t i = 0; i < s->folders; i++) { s->size[i] = s->f[i].out; s->has[i] = (uint8_t)s->f[i].has; s->crc[i] = s->f[i].crc; s->streams = i + 1; }
}
static uint8_t *z7_folder(const uint8_t *a, uint32_t n, const Z7Streams *s, uint32_t i)
{
   uint64_t from = 32 + (uint64_t)s->from;
   for (uint32_t k = 0; k < i; k++) from += s->f[k].in;
   const Z7Folder *f = &s->f[i];
   if (from + f->in > n || !f->out) return NULL;
   uint8_t *o = malloc(f->out);
   int ok = o != NULL;
   if (ok && f->how == 0) { ok = f->in == f->out; if (ok) memcpy(o, a + from, f->out); }
   else if (ok) ok = (f->how == 0x21 || f->how == 0x030101) && ws_lzma(f->how == 0x21, f->props, f->np, a + from, f->in, o, f->out);
   if (ok && f->has) ok = ws_crc32(o, f->out) == f->crc;
   if (!ok) { free(o); return NULL; }
   return o;
}
static int ws_7z(const uint8_t *a, uint32_t n, WsFiles *f)
{
   Z7Streams *s = malloc(sizeof(Z7Streams));
   uint8_t *head = NULL, *empty = calloc(1, Z7_FILES);
   uint64_t at = 32 + (uint64_t)le32(a + 12), size = le32(a + 20);
   int ok = 0;
   if (!s || !empty || le32(a + 16) || le32(a + 24) || at + size > n || !size) goto done;
   Z7 z = {a + at, a + at + size, 0};
   uint32_t id = z7_byte(&z);
   for (int i = 0; id == 23 && i < 4; i++) { // the list itself is packed
      z7_streams(&z, s);
      if (z.bad || s->folders != 1) goto done;
      uint8_t *h = z7_folder(a, n, s, 0);
      if (!h) goto done;
      free(head);
      head = h;
      z = (Z7){head, head + s->f[0].out, 0};
      id = z7_byte(&z);
   }
   if (id != 1) goto done;
   id = z7_byte(&z);
   if (id == 2) { // properties of the archive
      while ((id = z7_byte(&z)) && !z.bad) z7_skip(&z, z7_num(&z));
      id = z7_byte(&z);
   }
   if (id != 4) goto done;
   z7_streams(&z, s);
   if (z.bad || z7_byte(&z) != 5) goto done;
   uint32_t many = z7_small(&z, Z7_FILES);
   const uint8_t *names = NULL, *end = NULL;
   while (!z.bad && (id = z7_byte(&z))) {
      uint64_t l = z7_num(&z);
      const uint8_t *p = z.p;
      z7_skip(&z, l);
      if (z.bad) goto done;
      if (id == 14) { Z7 q = {p, p + l, 0}; z7_bits(&q, empty, many); }
      if (id == 17 && l && !*p) { names = p + 1; end = p + l; }
   }
   if (z.bad || !names) goto done;
   ok = 1;
   uint32_t folder = 0, in = 0, off = 0, k = 0;
   uint8_t *data = NULL;
   for (uint32_t i = 0; i < many; i++) {
      char name[300];
      uint32_t l = 0;
      for (; names + 1 < end && (names[0] || names[1]); names += 2) { if (l == sizeof(name) - 1) { memmove(name, name + 100, l - 100); l -= 100; } name[l++] = names[1] ? '_' : (char)names[0]; }
      name[l] = 0;
      names += 2;
      if (empty[i]) continue;
      while (folder < s->folders && in >= s->f[folder].files) { free(data); data = NULL; folder++; in = off = 0; }
      if (folder >= s->folders || k >= s->streams) break;
      if (!in) data = z7_folder(a, n, s, folder);
      uint32_t sz = s->size[k];
      uint8_t *o = data ? ws_room(f, name, sz) : NULL;
      if (o) { memcpy(o, data + off, sz); if (s->has[k] && ws_crc32(o, sz) != s->crc[k]) ws_drop(f); }
      off += sz;
      in++; k++;
   }
   free(data);
done:
   free(head);
   free(empty);
   free(s);
   return ok;
}
enum { WS_BAD, WS_OK, WS_RAR };
static int ws_unpack(const uint8_t *a, uint32_t n, WsFiles *f)
{
   memset(f, 0, sizeof(*f));
   if (n > 32 && !memcmp(a, "7z\xBC\xAF\x27\x1C", 6)) return ws_7z(a, n, f) ? WS_OK : WS_BAD;
   if (n > 7 && !memcmp(a, "Rar!", 4)) return WS_RAR;
   return n > 22 && ws_zip(a, n, f) ? WS_OK : WS_BAD;
}

// ---- PNG: 8 bits, not interlaced. RGBA, or NULL
static uint8_t *ws_png(const uint8_t *a, uint32_t n, uint32_t *w, uint32_t *h)
{
   static const uint8_t many[7] = {1, 0, 3, 1, 2, 0, 4};
   if (n < 45 || memcmp(a, "\x89PNG\r\n\x1A\n", 8)) return NULL;
   *w = be32(a + 16); *h = be32(a + 20);
   int type = a[25];
   if (!*w || !*h || *w > 4096 || *h > 4096 || a[24] != 8 || type > 6 || !many[type] || a[28]) return NULL;
   uint8_t pal[256][4], *z = malloc(n), *raw = NULL, *out = NULL;
   uint32_t zn = 0, bpp = many[type], line = *w * bpp;
   memset(pal, 255, sizeof(pal));
   if (!z) return NULL;
   for (uint32_t p = 8; p + 12 <= n;) {
      uint32_t l = be32(a + p);
      const uint8_t *d = a + p + 8;
      if (l > n - p - 12) break;
      if (!memcmp(a + p + 4, "IDAT", 4)) { memcpy(z + zn, d, l); zn += l; }
      if (!memcmp(a + p + 4, "PLTE", 4)) for (uint32_t i = 0; i < l / 3 && i < 256; i++) memcpy(pal[i], d + 3 * i, 3);
      if (!memcmp(a + p + 4, "tRNS", 4) && type == 3) for (uint32_t i = 0; i < l && i < 256; i++) pal[i][3] = d[i];
      p += l + 12;
   }
   raw = malloc((line + 1) * *h);
   if (raw && zn > 2 && ws_inflate(z + 2, zn - 2, raw, (line + 1) * *h) == (line + 1) * *h) out = malloc(4 * *w * *h);
   for (uint32_t y = 0; out && y < *h; y++) {
      uint8_t *s = raw + y * (line + 1), *u = s - line, how = *s++;
      for (uint32_t x = 0; x < line; x++) {
         int l = x >= bpp ? s[x - bpp] : 0, t = y ? u[x] : 0, c = y && x >= bpp ? u[x - bpp] : 0, v = 0;
         if (how == 1) v = l;
         else if (how == 2) v = t;
         else if (how == 3) v = (l + t) / 2;
         else if (how == 4) { int q = l + t - c, i = abs(q - l), j = abs(q - t), k = abs(q - c); v = i <= j && i <= k ? l : j <= k ? t : c; }
         s[x] = (uint8_t)(s[x] + v);
      }
      uint8_t *o = out + 4 * *w * y;
      for (uint32_t x = 0; x < *w; x++, o += 4) {
         const uint8_t *q = s + x * bpp;
         if (type == 3) memcpy(o, pal[*q], 4);
         else if (type < 3) { o[0] = q[0]; o[1] = q[type]; o[2] = q[type == 2 ? 2 : 0]; if (type == 2) o[1] = q[1]; o[3] = 255; }
         else if (type == 4) { o[0] = o[1] = o[2] = q[0]; o[3] = q[1]; }
         else memcpy(o, q, 4);
      }
   }
   free(z);
   free(raw);
   return out;
}
