// A downloaded skin becomes a character of its own: what skins/maak.py and skins/figuren.py do on a PC. The result is one
// file, a pack: everything the game is told at its start (workshop.c). No Wii U in here: tools/ws_test.c runs it on a PC.
#include <math.h>
#include <stdio.h>
#include "ws_unpack.h"
FILE *port_disc_open(const char *name);
void ws_say(const char *form, ...) __attribute__((format(printf, 1, 2)));
void ws_breathe(void); // now and then during long work
enum { FAM_RAYMAN, FAM_GLOBOX, FAM_TEENSY, FAMS };
static const char *const kFam[FAMS] = {"rayman", "globox", "teensy"};
static const int kOld[FAMS] = {3, 3, 8};                       // the character of worldmap_WII.ipk a new one is a copy of
static const int kLetters[FAMS] = {7, 9, 5};                   // its pictures: a, b, ...
static const int kLike[FAMS][8] = {{0, 0, 4, 5}, {1, 1, 6, 7}, {2, 2, 3, 8, 9, 10, 11, 12}}; // in kCharacters
#define WS_FIRST 30 // numbers from here on: free in the game and in skins/maak.py
#define WS_LAST 89
#define WS_KIND_SKIN 1
#define WS_KIND_BOARDS 2
typedef struct {
   char magic[4];
   uint32_t version, kind, key, fam, num, like, made, files, hds, record, recordSize, figure, figureSize, mod, download, fileTable, hdTable, size, inside; // key: the same on every console; inside: which of the download
   char name[64], maker[48], place[24];
   uint8_t rest[40];
} WsPack; // 256 bytes
typedef struct { uint32_t name, nameSize, like, likeSize, data, size; } WsEntry;
typedef struct { uint32_t hash[2]; uint16_t wiiW, wiiH, w, h, fmt, mips; uint32_t offset, size, own; } WsHd; // HdFile of gx_hd.h

// UbiArt's hash of names and paths
static uint32_t ws_hash(const char *s, uint32_t n)
{
   uint32_t a = 0x9E3779B9u, b = a, c = 0, i = 0;
   #define UP(j) (uint32_t)(uint8_t)(s[j] >= 'a' && s[j] <= 'z' ? s[j] - 32 : s[j])
   #define MIX a -= b; a -= c; a ^= c >> 13; b -= c; b -= a; b ^= a << 8; c -= a; c -= b; c ^= b >> 13; a -= b; a -= c; a ^= c >> 12; b -= c; b -= a; b ^= a << 16; \
               c -= a; c -= b; c ^= b >> 5; a -= b; a -= c; a ^= c >> 3; b -= c; b -= a; b ^= a << 10; c -= a; c -= b; c ^= b >> 15;
   for (; n - i >= 12; i += 12) {
      a += UP(i) | UP(i + 1) << 8 | UP(i + 2) << 16 | UP(i + 3) << 24;
      b += UP(i + 4) | UP(i + 5) << 8 | UP(i + 6) << 16 | UP(i + 7) << 24;
      c += UP(i + 8) | UP(i + 9) << 8 | UP(i + 10) << 16 | UP(i + 11) << 24;
      MIX
   }
   uint32_t r[3] = {0, 0, 0};
   for (uint32_t k = 0; i + k < n; k++) r[k / 4] |= UP(i + k) << (8 * (k % 4));
   a += r[0]; b += r[1]; c += n + (r[2] << 8);
   MIX
   return c;
}
static uint32_t ws_fnv(const uint8_t *p, uint32_t n) // of a picture's blocks; 0: all the same
{
   uint32_t h = 2166136261u, k = 8;
   while (k < n && !memcmp(p, p + k, 8)) k += 8;
   if (k >= n) return 0;
   for (uint32_t i = 0; i + 4 <= n; i += 4) h = (h ^ be32(p + i)) * 16777619u;
   return h ? h : 1;
}

// ---- the game's archives
typedef struct { FILE *f; uint8_t *index; uint32_t base, count; } WsIpk;
typedef struct { char name[160]; uint32_t at, size, packed; } WsFound;
static void ipk_close(WsIpk *k) { if (k->f) fclose(k->f); free(k->index); memset(k, 0, sizeof(*k)); }
static int ipk_open(WsIpk *k, const char *name)
{
   uint8_t h[0x30];
   memset(k, 0, sizeof(*k));
   if (!(k->f = port_disc_open(name))) return 0;
   if (fread(h, 1, 0x30, k->f) == 0x30 && be32(h) == 0x50EC12BA && (k->base = be32(h + 12)) < (8u << 20) && k->base > 0x30 && (k->index = malloc(k->base))) {
      k->count = be32(h + 0x2C);
      memcpy(k->index, h, 0x30);
      if (fread(k->index + 0x30, 1, k->base - 0x30, k->f) == k->base - 0x30) return 1;
   }
   ipk_close(k);
   return 0;
}
static uint32_t ipk_next(const WsIpk *k, uint32_t p, WsFound *o) // p: 0x30 first; returns the next one's place, 0 at the end
{
   if (p + 24 > k->base) return 0;
   const uint8_t *d = k->index + p;
   uint32_t c = be32(d);
   if (c > 64 || p + 24 + 8 * c > k->base) return 0;
   uint32_t l = be32(d + 20 + 8 * c), e = p + 24 + 8 * c;
   if (!c || l > 4096 || e + 2 * l > k->base) return 0;
   o->at = k->base + be32(d + 24);
   o->size = be32(d + 4);
   o->packed = be32(d + 8);
   uint32_t n = l < sizeof(o->name) - 1 ? l : (uint32_t)sizeof(o->name) - 1;
   for (uint32_t i = 0; i < n; i++) o->name[i] = (char)k->index[e + 2 * i + 1];
   o->name[n] = 0;
   return e + 2 * l;
}
static uint8_t *ipk_read(const WsIpk *k, const WsFound *o)
{
   if (o->size > (32u << 20) || o->packed > (32u << 20) || fseek(k->f, (long)o->at, SEEK_SET)) return NULL;
   uint32_t n = o->packed ? o->packed : o->size;
   uint8_t *d = malloc(n + 1), *r;
   if (!d || fread(d, 1, n, k->f) != n) { free(d); return NULL; }
   if (!o->packed) return d;
   r = malloc(o->size + 1);
   if (r && ws_inflate(d + 2, n - 2, r, o->size) != o->size) { free(r); r = NULL; }
   free(d);
   return r;
}
static int ipk_find(const WsIpk *k, const char *end, WsFound *o) // the first whose path ends in this
{
   uint32_t p = 0x30, n = (uint32_t)strlen(end);
   for (uint32_t i = 0; i < k->count && (p = ipk_next(k, p, o)); i++) { uint32_t l = (uint32_t)strlen(o->name); if (l >= n && !strcmp(o->name + l - n, end)) return 1; }
   return 0;
}

// ---- names: <family>_<letter><number> becomes that of the new character
static int ws_digits(const char *s, const char *end, int *n) { int k = 0; *n = 0; while (s + k < end && k < 3 && s[k] >= '0' && s[k] <= '9') { *n = *n * 10 + s[k] - '0'; k++; } return k; }
static int ws_name(const char *s, const char *end, const char *fam, int *letter, int *num) // length, 0: it is something else
{
   size_t l = strlen(fam);
   if (end - s < (int)l + 3 || memcmp(s, fam, l) || s[l] != '_' || s[l + 1] < 'a' || s[l + 1] > 'z') return 0;
   int k = ws_digits(s + l + 2, end, num);
   *letter = s[l + 1] - 'a';
   return k ? (int)l + 2 + k : 0;
}
static uint32_t ws_me(const char *s, uint32_t n, const char *fam, int old, int num, char *out, uint32_t room) // the new name; its length
{
   uint32_t o = 0;
   int fx = 0;
   for (uint32_t i = 0; i + 8 <= n; i++) if (!memcmp(s + i, "death_fx", 8)) fx = 1;
   for (uint32_t i = 0; i < n && o + 4 < room;) {
      int a, k, l = fx ? 0 : ws_name(s + i, s + n, fam, &a, &k);
      if (l && k == old) { memcpy(out + o, s + i, strlen(fam) + 2); o += (uint32_t)strlen(fam) + 2; o += (uint32_t)sprintf(out + o, "%d", num); i += (uint32_t)l; }
      else out[o++] = s[i++];
   }
   return o;
}
static uint8_t *ws_rename(const uint8_t *d, uint32_t n, const char *fam, int old, int num, uint32_t *size, int *many) // every path in d, with its hash
{
   uint8_t *o = malloc(n + n / 8 + 4096);
   uint32_t w = 0, i = 0;
   *many = 0;
   if (!o) return NULL;
   while (i < n) {
      if (i + 12 < n) {
         uint32_t l = be32(d + i);
         if (l > 4 && l < 90 && i + 8 + l < n && d[i + 3 + l] == '/') {
            uint32_t m = be32(d + i + 4 + l), e = i + 12 + l + m;
            if (m < 60 && e <= n) {
               char p[160], q[200];
               memcpy(p, d + i + 4, l);
               memcpy(p + l, d + i + 8 + l, m);
               if (be32(d + e - 4) == ws_hash(p, l + m)) {
                  uint32_t k = ws_me(p, l + m, fam, old, num, q, sizeof(q)), cut = k;
                  while (cut && q[cut - 1] != '/') cut--;
                  if (w + k + 12 > n + n / 8 + 4096) { free(o); return NULL; }
                  put32(o + w, cut); memcpy(o + w + 4, q, cut);
                  put32(o + w + 4 + cut, k - cut); memcpy(o + w + 8 + cut, q + cut, k - cut);
                  put32(o + w + 8 + k, ws_hash(q, k));
                  w += 12 + k;
                  i = e;
                  if (k != l + m || memcmp(p, q, k)) ++*many;
                  continue;
               }
            }
         }
      }
      if (w >= n + n / 8 + 4096) { free(o); return NULL; }
      o[w++] = d[i++];
   }
   *size = w;
   return o;
}

// ---- pictures
typedef struct { uint32_t w, h, mips, fmt; const uint8_t *data; uint32_t size; uint8_t *own; } WsPic; // fmt 1..3 as DXT, 4: RGBA in own
static int pic_open(WsPic *p, const uint8_t *d, uint32_t n)
{
   memset(p, 0, sizeof(*p));
   if (n > 128 && !memcmp(d, "DDS ", 4)) {
      p->h = le32(d + 12); p->w = le32(d + 16); p->mips = le32(d + 28);
      p->fmt = !memcmp(d + 84, "DXT1", 4) ? 1 : !memcmp(d + 84, "DXT3", 4) ? 2 : !memcmp(d + 84, "DXT5", 4) ? 3 : 0;
      p->data = d + 128; p->size = n - 128;
      if (!p->mips) p->mips = 1;
      uint32_t need = p->w <= 4096 && p->h <= 4096 ? (p->w + 3) / 4 * ((p->h + 3) / 4) * (p->fmt == 1 ? 8 : 16) : ~0u;
      return p->fmt && p->w >= 4 && p->h >= 4 && !(p->w & 3) && !(p->h & 3) && p->size >= need;
   }
   uint32_t w, h;
   uint8_t *x = ws_png(d, n, &w, &h);
   if (!x) return 0;
   uint32_t W = 4, H = 4; // both a power of two, at most 1024
   while (W < w && W < 1024) W *= 2;
   while (H < h && H < 1024) H *= 2;
   if (W != w || H != h) {
      uint8_t *y = malloc(4 * W * H);
      for (uint32_t j = 0; y && j < H; j++) for (uint32_t i = 0; i < W; i++) { // the average of what lies under it, at least in between
         float sx = (float)w / (float)W, sy = (float)h / (float)H, cx = ((float)i + 0.5f) * sx, cy = ((float)j + 0.5f) * sy, rx = sx > 1 ? sx : 1, ry = sy > 1 ? sy : 1, s[4] = {0, 0, 0, 0}, t = 0;
         for (int v = (int)floorf(cy - ry); v <= (int)(cy + ry); v++) for (int u = (int)floorf(cx - rx); u <= (int)(cx + rx); u++) {
            float a = 1 - fabsf((float)u + 0.5f - cx) / rx, b = 1 - fabsf((float)v + 0.5f - cy) / ry;
            if (a <= 0 || b <= 0) continue;
            const uint8_t *q = x + 4 * ((uint32_t)(v < 0 ? 0 : v >= (int)h ? (int)h - 1 : v) * w + (uint32_t)(u < 0 ? 0 : u >= (int)w ? (int)w - 1 : u));
            float k = a * b, l = k * q[3];
            s[0] += l * q[0]; s[1] += l * q[1]; s[2] += l * q[2]; s[3] += l; t += k;
         }
         uint8_t *o = y + 4 * (j * W + i);
         for (int c = 0; c < 3; c++) o[c] = s[3] > 0 ? (uint8_t)(s[c] / s[3] + 0.5f) : 0;
         o[3] = (uint8_t)(s[3] / t + 0.5f);
      }
      free(x);
      x = y;
      if (!x) return 0;
   }
   p->w = W; p->h = H; p->mips = 1; p->fmt = 4; p->own = x; p->data = x; p->size = 4 * W * H;
   return 1;
}
static uint32_t pic_level(const WsPic *p, uint32_t l) { uint32_t w = p->w >> l, h = p->h >> l; return p->fmt == 4 ? 4 * w * h : (w + 3) / 4 * ((h + 3) / 4) * (p->fmt == 1 ? 8 : 16); }
static void block_rgba(const uint8_t *b, uint32_t fmt, uint8_t o[64])
{
   const uint8_t *c = fmt == 1 ? b : b + 8;
   uint32_t c0 = le16(c), c1 = le16(c + 2), ix = le32(c + 4), pal[4][4], three = fmt == 1 && c0 <= c1;
   for (int i = 0; i < 2; i++) { uint32_t v = i ? c1 : c0; pal[i][0] = (v >> 11) * 255 / 31; pal[i][1] = (v >> 5 & 63) * 255 / 63; pal[i][2] = (v & 31) * 255 / 31; pal[i][3] = 255; }
   for (int k = 0; k < 3; k++) { pal[2][k] = three ? (pal[0][k] + pal[1][k]) / 2 : (2 * pal[0][k] + pal[1][k]) / 3; pal[3][k] = three ? 0 : (pal[0][k] + 2 * pal[1][k]) / 3; }
   pal[2][3] = 255; pal[3][3] = three ? 0 : 255;
   for (int i = 0; i < 16; i++) for (int k = 0; k < 4; k++) o[4 * i + k] = (uint8_t)pal[ix >> 2 * i & 3][k];
   if (fmt == 2) for (int i = 0; i < 16; i++) o[4 * i + 3] = (uint8_t)((b[i / 2] >> 4 * (i & 1) & 15) * 17);
   if (fmt == 3) {
      uint64_t bits = 0;
      uint32_t a0 = b[0], a1 = b[1];
      for (int i = 5; i >= 0; i--) bits = bits << 8 | b[2 + i];
      for (int i = 0; i < 16; i++, bits >>= 3) {
         uint32_t s = (uint32_t)(bits & 7);
         o[4 * i + 3] = (uint8_t)(!s ? a0 : s == 1 ? a1 : a0 > a1 ? ((8 - s) * a0 + (s - 1) * a1) / 7 : s == 6 ? 0 : s == 7 ? 255 : ((6 - s) * a0 + (s - 1) * a1) / 5);
      }
   }
}
static uint8_t *pic_rgba(const WsPic *p) // the largest size
{
   uint8_t *o = malloc(4 * p->w * p->h), t[64];
   if (!o) return NULL;
   if (p->fmt == 4) { memcpy(o, p->data, 4 * p->w * p->h); return o; }
   const uint8_t *b = p->data;
   for (uint32_t y = 0; y < p->h; y += 4) for (uint32_t x = 0; x < p->w; x += 4, b += p->fmt == 1 ? 8 : 16) { block_rgba(b, p->fmt, t); for (int j = 0; j < 4; j++) memcpy(o + 4 * ((y + (uint32_t)j) * p->w + x), t + 16 * j, 16); }
   return o;
}
static uint8_t *rgba_to(const uint8_t *s, uint32_t w, uint32_t h, uint32_t W, uint32_t H) // smaller, by averages; colours weigh as much as they show
{
   uint8_t *o = malloc(4 * W * H);
   for (uint32_t y = 0; o && y < H; y++) for (uint32_t x = 0; x < W; x++) {
      uint32_t x0 = x * w / W, x1 = (x + 1) * w / W, y0 = y * h / H, y1 = (y + 1) * h / H, c[3] = {0, 0, 0}, d[3] = {0, 0, 0}, a = 0, n = 0;
      if (x1 <= x0) x1 = x0 + 1;
      if (y1 <= y0) y1 = y0 + 1;
      for (uint32_t v = y0; v < y1; v++) for (uint32_t u = x0; u < x1; u++) { const uint8_t *q = s + 4 * (v * w + u); for (int k = 0; k < 3; k++) { c[k] += (uint32_t)q[k] * q[3]; d[k] += q[k]; } a += q[3]; n++; }
      uint8_t *q = o + 4 * (y * W + x);
      for (int k = 0; k < 3; k++) q[k] = (uint8_t)(a ? c[k] / a : d[k] / n);
      q[3] = (uint8_t)(a / n);
   }
   return o;
}
// One block of 4 x 4 as the Wii has it. holes: see-through where alpha is under a half
static void block_make(const uint8_t p[16][3], uint32_t clear, uint8_t *o)
{
   int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, any = 0;
   for (int i = 0; i < 16; i++) if (!(clear >> i & 1)) { any = 1; for (int k = 0; k < 3; k++) { if (p[i][k] < lo[k]) lo[k] = p[i][k]; if (p[i][k] > hi[k]) hi[k] = p[i][k]; } }
   if (!any) { memset(o, 0, 4); memset(o + 4, 255, 4); return; }
   int big = 0, mid[3];
   for (int k = 1; k < 3; k++) if (hi[k] - lo[k] > hi[big] - lo[big]) big = k;
   for (int k = 0; k < 3; k++) mid[k] = (lo[k] + hi[k]) / 2;
   for (int k = 0; k < 3; k++) { // which way each colour goes along with the one that changes most
      int s = 0;
      for (int i = 0; i < 16; i++) if (!(clear >> i & 1)) s += (p[i][k] - mid[k]) * (p[i][big] - mid[big]);
      if (s < 0) { int t = lo[k]; lo[k] = hi[k]; hi[k] = t; }
   }
   #define Q565(c) (uint32_t)((c[0] * 31 + 127) / 255 << 11 | (c[1] * 63 + 127) / 255 << 5 | (c[2] * 31 + 127) / 255)
   uint32_t a = Q565(hi), b = Q565(lo), bits = 0;
   if (a < b ? !clear : clear != 0) { uint32_t t = a; a = b; b = t; } // four colours: the first is the larger; with holes: the other way
   int pal[4][3];
   for (int i = 0; i < 2; i++) { uint32_t v = i ? b : a; pal[i][0] = (int)(v >> 11) * 255 / 31; pal[i][1] = (int)(v >> 5 & 63) * 255 / 63; pal[i][2] = (int)(v & 31) * 255 / 31; }
   for (int k = 0; k < 3; k++) { pal[2][k] = clear ? (pal[0][k] + pal[1][k]) / 2 : (2 * pal[0][k] + pal[1][k]) / 3; pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3; }
   for (int i = 0; i < 16; i++) {
      int best = 0, d = 1 << 30;
      if (clear >> i & 1) best = 3;
      else for (int j = 0; j < (clear ? 3 : a == b ? 1 : 4); j++) { int e = 0; for (int k = 0; k < 3; k++) e += (p[i][k] - pal[j][k]) * (p[i][k] - pal[j][k]); if (e < d) { d = e; best = j; } }
      bits = bits << 2 | (uint32_t)best;
   }
   o[0] = (uint8_t)(a >> 8); o[1] = (uint8_t)a; o[2] = (uint8_t)(b >> 8); o[3] = (uint8_t)b;
   put32(o + 4, bits);
}
// what: 0 the colours, 1 alpha as grey, 2 colours with holes. All its smaller sizes too, to 8 x 8. Returns the bytes.
static uint32_t cmpr(const uint8_t *px, uint32_t w, uint32_t h, int what, uint8_t *o, uint32_t room)
{
   uint32_t n = 0;
   uint8_t *own = NULL;
   while (w >= 8 && h >= 8) {
      if (n + w * h / 2 > room) { free(own); return 0; }
      for (uint32_t ty = 0; ty < h; ty += 8) for (uint32_t tx = 0; tx < w; tx += 8) for (int s = 0; s < 4; s++, n += 8) {
         uint8_t p[16][3];
         uint32_t clear = 0;
         for (uint32_t i = 0; i < 16; i++) {
            const uint8_t *q = px + 4 * ((ty + (s & 2 ? 4 : 0) + i / 4) * w + tx + (s & 1 ? 4 : 0) + i % 4);
            if (what == 1) p[i][0] = p[i][1] = p[i][2] = q[3];
            else memcpy(p[i], q, 3);
            if (what == 2 && q[3] < 128) clear |= 1u << i;
         }
         block_make((const uint8_t (*)[3])p, clear, o + n);
      }
      uint8_t *half = w >= 16 && h >= 16 ? rgba_to(px, w, h, w / 2, h / 2) : NULL;
      free(own);
      own = half;
      px = half;
      w /= 2; h /= 2;
      if (!half) break;
   }
   free(own);
   return n;
}
// The Wii picture in the place of old, out of the skin's; hd: its HD version, if it gets one (hash[0] or [1] set)
static uint8_t *ws_texture(const uint8_t *old, uint32_t oldSize, const WsPic *p, uint32_t *size, WsHd *hd)
{
   uint32_t h = be32(old + 12), w = be32(old + 16), line = be32(old + 20), mips = be32(old + 28), whole = 0;
   memset(hd, 0, sizeof(*hd));
   if (oldSize < 160 || w < 8 || h < 8 || w > 1024 || h > 1024) return NULL;
   int same = p->w * h == p->h * w;
   uint32_t W = w, H = h;
   if (!same) {
      if (p->w * h > p->h * w) W = h * p->w / p->h;
      else H = w * p->h / p->w;
      if (W < 8 || H < 8 || W > 1024 || H > 1024 || W & 7 || H & 7) return NULL;
   }
   for (uint32_t a = W, b = H; a >= 8 && b >= 8; a /= 2, b /= 2) whole += a * b / 2;
   int one = same && oldSize - 128 == whole;
   if (same && !one && oldSize - 128 != 2 * whole) return NULL;
   uint8_t *o = malloc(128 + 2 * whole), *px = pic_rgba(p), *fit = px ? rgba_to(px, p->w, p->h, W, H) : NULL;
   uint32_t n = 0;
   free(px);
   if (o && fit) {
      memcpy(o, old, 128);
      if (one) n = cmpr(fit, W, H, 2, o + 128, whole);
      else {
         n = cmpr(fit, W, H, 0, o + 128, whole);
         if (n) n += cmpr(fit, W, H, 1, o + 128 + n, whole);
         if (!same) {
            int less = 0;
            for (uint32_t a = w < h ? w : h, b = W < H ? W : H; a != b; less += a < b ? 1 : -1) { if (a < b) a *= 2; else b *= 2; }
            put32(o + 12, H); put32(o + 16, W); put32(o + 20, (uint32_t)((uint64_t)W * H * line / (h * w))); put32(o + 28, mips + (uint32_t)less);
         }
      }
      if (n != (one ? whole : 2 * whole)) n = 0;
   }
   free(fit);
   if (!n) { free(o); return NULL; }
   *size = 128 + n;
   if (one) return o;
   hd->hash[0] = ws_fnv(o + 128, W * H / 2);
   hd->hash[1] = ws_fnv(o + 128 + whole, W * H / 2);
   hd->wiiW = (uint16_t)W; hd->wiiH = (uint16_t)H; hd->w = (uint16_t)p->w; hd->h = (uint16_t)p->h; hd->fmt = (uint16_t)p->fmt;
   if (p->w & (p->w - 1) || p->h & (p->h - 1)) hd->hash[0] = hd->hash[1] = 0;
   return o;
}

// ---- the pack being written
typedef struct { FILE *f; WsPack p; WsEntry e[64]; WsHd hd[64]; char names[64 * 260]; uint32_t used, at; int bad; } WsOut;
static uint32_t out_put(WsOut *o, const void *d, uint32_t n)
{
   static const uint8_t none[64];
   uint32_t pad = (64 - (o->at & 63)) & 63;
   if (pad && fwrite(none, 1, pad, o->f) != pad) o->bad = 1;
   o->at += pad;
   uint32_t at = o->at;
   for (uint32_t i = 0; i < n && !o->bad; i += 65536) { uint32_t k = n - i < 65536 ? n - i : 65536; if (fwrite((const uint8_t *)d + i, 1, k, o->f) != k) o->bad = 1; ws_breathe(); }
   o->at += n;
   return at;
}
static uint32_t out_name(WsOut *o, const char *s, uint32_t n) { if (o->used + n > sizeof(o->names)) { o->bad = 1; return 0; } memcpy(o->names + o->used, s, n); o->used += n; return o->used - n; }
static void out_hd(WsOut *o, WsHd *hd, const WsPic *p)
{
   if (o->p.hds == 64) return;
   uint32_t n = 0, k = 0, least = p->w < p->h ? p->w : p->h;
   if (p->fmt == 4) { // all sizes, made here
      uint8_t *a = NULL;
      const uint8_t *px = p->data;
      for (uint32_t w = p->w, h = p->h; px; w /= 2, h /= 2) {
         uint32_t at = out_put(o, px, 4 * w * h);
         if (!k) hd->offset = at;
         k++; n += 4 * w * h;
         uint8_t *b = w >= 64 && h >= 64 ? rgba_to(px, w, h, w / 2, h / 2) : NULL;
         free(a);
         px = a = b;
      }
      free(a);
   } else {
      while (k < p->mips && (!k || least >> k >= 32) && n + pic_level(p, k) <= p->size) n += pic_level(p, k++);
      hd->offset = out_put(o, p->data, n);
   }
   hd->mips = (uint16_t)k;
   hd->size = n;
   o->hd[o->p.hds++] = *hd;
}
static int out_end(WsOut *o) // the tables, and only then the start: a pack that was cut off is not one
{
   uint8_t b[64 * 32], h[256];
   for (uint32_t i = 0; i < o->p.files; i++) for (int k = 0; k < 6; k++) put32(b + 24 * i + 4 * k, ((const uint32_t *)&o->e[i])[k]);
   uint32_t names = out_put(o, o->names, o->used);
   for (uint32_t i = 0; i < o->p.files; i++) { put32(b + 24 * i, o->e[i].name + names); put32(b + 24 * i + 8, o->e[i].like + names); }
   o->p.fileTable = out_put(o, b, 24 * o->p.files);
   for (uint32_t i = 0; i < o->p.hds; i++) {
      const WsHd *d = &o->hd[i];
      const uint16_t s[6] = {d->wiiW, d->wiiH, d->w, d->h, d->fmt, d->mips};
      uint8_t *q = b + 32 * i;
      put32(q, d->hash[0]); put32(q + 4, d->hash[1]);
      for (int k = 0; k < 6; k++) { q[8 + 2 * k] = (uint8_t)(s[k] >> 8); q[9 + 2 * k] = (uint8_t)s[k]; }
      put32(q + 20, d->offset); put32(q + 24, d->size); put32(q + 28, 0);
   }
   o->p.hdTable = out_put(o, b, 32 * o->p.hds);
   o->p.size = o->at;
   memcpy(o->p.magic, "RWS1", 4);
   o->p.version = 2; // 2: with a bubble
   memcpy(h, &o->p, 256);
   for (int k = 1; k < 20; k++) put32(h + 4 * k, ((const uint32_t *)&o->p)[k]);
   if (fflush(o->f) || fseek(o->f, 0, SEEK_SET) || fwrite(h, 1, 256, o->f) != 256) o->bad = 1;
   if (fclose(o->f)) o->bad = 1;
   return !o->bad;
}
static int out_begin(WsOut *o, const char *path)
{
   uint8_t none[256];
   memset(o, 0, sizeof(*o));
   memset(none, 0, sizeof(none));
   if (!(o->f = fopen(path, "wb"))) return 0;
   if (fwrite(none, 1, 256, o->f) != 256) o->bad = 1;
   o->at = 256;
   return 1;
}

// ---- its clips for the online menu, when its pieces are its own (hd/anim.py: pose)
typedef struct { uint32_t at; /* its u in the file */ float u, v, du, dv, l[4]; int bone; } BPoint;
typedef struct { float ratio; int bones, points, patches; uint32_t *id; float *len; BPoint *point; uint16_t (*patch)[4]; } BPiece;
typedef struct { float shape; int count, pieces; uint32_t *key, *which; BPiece *piece; } Bank;
typedef struct { const uint8_t *p, *end; int bad; } Rd;
static uint32_t rd32(Rd *r) { if (r->end - r->p < 4) { r->bad = 1; r->p = r->end; return 0; } r->p += 4; return be32(r->p - 4); }
// A real Wii U stops when a float is read from a place that is not a multiple of 4 (Cemu does not), and the files of a skin have them anywhere. The
// compiler makes such a read of this by itself, so it has to go by way of a whole number; build.py also gives this file -mstrict-align
static float as_float(uint32_t i) { union { uint32_t i; float f; } u; __asm__ volatile("" : "+r"(i)); u.i = i; return u.f; }
static float rdf(Rd *r) { return as_float(rd32(r)); }
static uint32_t rd8(Rd *r) { if (r->p >= r->end) { r->bad = 1; return 0; } return *r->p++; }
static uint32_t rdn(Rd *r, uint32_t each) { uint32_t n = rd32(r); if ((uint64_t)n * each > (uint64_t)(r->end - r->p)) { r->bad = 1; return 0; } return n; }
static void bank_free(Bank *b)
{
   for (int i = 0; i < b->pieces; i++) { free(b->piece[i].id); free(b->piece[i].len); free(b->piece[i].point); free(b->piece[i].patch); }
   free(b->piece); free(b->key); free(b->which);
   memset(b, 0, sizeof(*b));
}
static int bank_read(Bank *b, const uint8_t *d, uint32_t n)
{
   Rd r = {d, d + n, 0};
   memset(b, 0, sizeof(*b));
   if (rd32(&r) != 13) return 0;
   rd32(&r);
   b->shape = rdf(&r);
   uint32_t k = rdn(&r, 4);
   b->key = calloc(k + 1, 4);
   if (!b->key) return 0;
   for (uint32_t i = 0; i < k; i++) b->key[i] = rd32(&r);
   uint32_t m = rdn(&r, 4);
   b->which = calloc(m + k + 1, 4);
   if (!b->which) return 0;
   for (uint32_t i = 0; i < m; i++) b->which[i] = rd32(&r);
   b->count = (int)(k < m ? k : m);
   uint32_t t = rdn(&r, 16);
   b->piece = calloc(t + 1, sizeof(BPiece));
   if (!b->piece) return 0;
   for (uint32_t i = 0; i < t && !r.bad; i++) {
      BPiece *q = &b->piece[i];
      b->pieces = (int)i + 1;
      for (uint32_t z = rdn(&r, 4); z; z--) rd32(&r);
      for (uint32_t z = rdn(&r, 4); z; z--) rd32(&r);
      q->ratio = rdf(&r);
      uint32_t nb = rdn(&r, 17), *ptr = calloc(nb + 1, 4);
      q->id = calloc(nb + 1, 4); q->len = calloc(nb + 1, 4);
      if (!ptr || !q->id || !q->len) { free(ptr); return 0; }
      for (uint32_t z = 0; z < nb; z++) { ptr[z] = rd32(&r); q->id[z] = rd32(&r); rd8(&r); for (uint32_t y = rdn(&r, 4); y; y--) rd32(&r); rd32(&r); }
      if (rd32(&r) != nb) r.bad = 1;
      for (uint32_t z = 0; z < nb && !r.bad; z++) for (int y = 0; y < 11; y++) { float f = rdf(&r); if (y == 3) q->len[z] = f; }
      q->bones = (int)nb;
      uint32_t np = rdn(&r, 44), *pp = calloc(np + 1, 4);
      q->point = calloc(np + 1, sizeof(BPoint));
      if (!pp || !q->point) { free(ptr); free(pp); return 0; }
      for (uint32_t z = 0; z < np; z++) {
         BPoint *o = &q->point[z];
         pp[z] = rd32(&r); rd32(&r);
         o->at = (uint32_t)(r.p - d);
         o->u = rdf(&r); o->v = rdf(&r); o->du = rdf(&r); o->dv = rdf(&r);
         uint32_t w = rd32(&r);
         o->bone = -1;
         for (uint32_t y = 0; y < nb; y++) if (ptr[y] == w) o->bone = (int)y;
         for (int y = 0; y < 4; y++) o->l[y] = rdf(&r);
      }
      q->points = (int)np;
      uint32_t nq = rdn(&r, 9);
      q->patch = calloc(nq + 1, sizeof(*q->patch));
      if (!q->patch) { free(ptr); free(pp); return 0; }
      for (uint32_t z = 0; z < nq && !r.bad; z++) {
         rd32(&r); rd32(&r);
         uint32_t c = rd8(&r), ok = c == 4;
         uint16_t v[4] = {0, 0, 0, 0};
         for (uint32_t y = 0; y < c; y++) { uint32_t w = rd32(&r), at = 0; while (at < np && pp[at] != w) at++; if (at == np) ok = 0; else if (y < 4) { v[y] = (uint16_t)at; if (q->point[at].bone < 0) ok = 0; } }
         if (ok) memcpy(q->patch[q->patches++], v, 8);
      }
      free(ptr);
      free(pp);
   }
   for (int i = 0; i < b->count; i++) if (b->which[i] >= (uint32_t)b->pieces) b->which[i] = 0;
   return !r.bad && b->pieces > 0;
}
#include "ws_fit.h"
static int ws_fit(uint8_t *d, uint32_t size, const uint8_t *pic, uint32_t picSize) // d: the pieces that go with this picture; returns how many points were put right
{
   uint32_t k = 0, h = 2166136261u, n = sizeof(kFitPics) / sizeof(kFitPics[0]);
   while (k < n && kFitPics[k].size != picSize) k++;
   if (k == n) return 0;
   for (uint32_t i = 0; i + 4 <= picSize; i += 4) h = (h ^ be32(pic + i)) * 16777619u;
   Bank b;
   int done = 0;
   if (h == kFitPics[k].hash && bank_read(&b, d, size)) {
      for (int i = 0; i < kFitPics[k].count; i++) {
         const WsFit *f = &kFits[kFitPics[k].from + i];
         for (int j = 0; j < b.count; j++) if (b.key[j] == f->piece) {
            const BPiece *q = &b.piece[b.which[j]];
            if (f->point >= q->points) break;
            for (int v = 0; v < 8; v++) { union { float f; uint32_t i; } u; u.f = f->v[v]; put32(d + q->point[f->point].at + 4 * (uint32_t)v + (v > 3 ? 4 : 0), u.i); } // between them: which bone
            done++;
            break;
         }
      }
   }
   if (h == kFitPics[k].hash) bank_free(&b);
   return done;
}
typedef struct { uint8_t *p; uint32_t n, max; } Buf;
static uint8_t *buf_more(Buf *b, uint32_t n)
{
   if (b->n + n > b->max) { uint32_t m = b->max ? b->max * 2 : 1u << 20; while (m < b->n + n) m *= 2; uint8_t *p = realloc(b->p, m); if (!p) return NULL; b->p = p; b->max = m; }
   b->n += n;
   return b->p + b->n - n;
}
typedef struct { float z; int n, tex, alpha; float v[5][8]; } Strip;
typedef struct { float x, y, vx, vy, z, alpha; const BPoint *uv; int flip; } Put;
static void curve(const Put *p, const Put *q, float way, float shape, float v[5][8], int at)
{
   float d = hypotf(q->x - p->x, q->y - p->y) / 2 * way * (p->flip ? -1.0f : 1.0f), e = hypotf(q->uv->u - p->uv->u, q->uv->v - p->uv->v) / 2 * way;
   float c[4][4] = {{p->x, p->y, p->uv->u, p->uv->v}, {p->x - p->vy * d, p->y + p->vx * d, p->uv->u + p->uv->dv * e, p->uv->v - p->uv->du * e},
                    {q->x + q->vy * d, q->y - q->vx * d, q->uv->u - q->uv->dv * e, q->uv->v + q->uv->du * e}, {q->x, q->y, q->uv->u, q->uv->v}};
   for (int i = 0; i < 5; i++) {
      float u = (float)i / 4, k[4] = {(1 - u) * (1 - u) * (1 - u), 3 * u * (1 - u) * (1 - u), 3 * u * u * (1 - u), u * u * u};
      for (int a = 0; a < 4; a++) v[i][at + a] = (k[0] * c[0][a] + k[1] * c[1][a] + k[2] * c[2][a] + k[3] * c[3][a]) * (a == 3 ? shape : 1);
   }
}
static int strip_order(const void *a, const void *b) { const Strip *p = a, *q = b; return p->z < q->z ? -1 : p->z > q->z ? 1 : p->n - q->n; }
// Adds the clips to b; tex: the letters of the pictures they use, in their order. Returns how many clips, 0: it failed
static int ws_clips(const uint8_t *bones, uint32_t size, int fam, const Bank *bank, Buf *b, int tex[8], int *texs)
{
   enum { MOST = 200 };
   if (size < 16 || memcmp(bones, "RBN1", 4) || be32(bones + 4 + 4 * fam) > size) return 0;
   Rd r = {bones + be32(bones + 4 + 4 * fam), bones + size, 0};
   uint32_t nb = rd32(&r), clips = rd32(&r), id[128], made = 0;
   int up[128];
   float len[128];
   if (nb > 128 || clips > 16) return 0;
   for (uint32_t i = 0; i < nb; i++) { id[i] = rd32(&r); up[i] = (int)rd32(&r); len[i] = rdf(&r); if (up[i] >= (int)i) return 0; }
   Strip *s = malloc(MOST * sizeof(Strip));
   Put *put = malloc(1024 * sizeof(Put));
   for (uint32_t c = 0; s && put && c < clips && !r.bad; c++) {
      uint32_t h0 = rd32(&r), h1 = rd32(&r), frames = h0 >> 16, head = b->n;
      if (frames > 400 || !buf_more(b, 12 + 4 * frames)) goto bad;
      put32(b->p + head, h0); put32(b->p + head + 4, h1);
      uint32_t from = b->n;
      for (uint32_t f = 0; f < frames; f++) {
         uint32_t uses = rd32(&r), let[32], tid[32];
         float w[128][8], g[128][3];
         int n = 0;
         ws_breathe();
         put32(b->p + head + 8 + 4 * f, b->n - from);
         if (uses > 32) goto bad;
         for (uint32_t i = 0; i < uses; i++) { let[i] = rd32(&r); tid[i] = rd32(&r); }
         for (uint32_t i = 0; i < nb; i++) { for (int k = 0; k < 7; k++) w[i][k] = rdf(&r); w[i][7] = len[i]; }
         const BPiece *use[32];
         for (uint32_t i = 0; i < uses; i++) {
            use[i] = NULL;
            if (let[i] > 25 || !bank[let[i]].count) continue;
            const Bank *k = &bank[let[i]];
            for (int j = 0; j < k->count; j++) if (k->key[j] == tid[i]) use[i] = &k->piece[k->which[j]];
            for (int j = 0; use[i] && j < use[i]->bones; j++) for (uint32_t o = 0; o < nb; o++) if (id[o] == use[i]->id[j]) w[o][7] = use[i]->ratio * use[i]->len[j];
         }
         for (uint32_t i = 0; i < nb; i++) {
            g[i][0] = g[i][1] = 0; g[i][2] = w[i][2];
            if (up[i] < 0) continue;
            const float *q = w[up[i]], *G = g[up[i]];
            float lx = (w[i][0] + q[7]) * q[4], ly = w[i][1] * q[5], co = cosf(G[2]), si = sinf(G[2]);
            g[i][0] = G[0] + lx * co + ly * si; g[i][1] = G[1] + ly * co - lx * si; g[i][2] = G[2] + w[i][2];
         }
         for (uint32_t i = 0; i < uses; i++) {
            const BPiece *q = use[i];
            if (!q || q->points > 1024) continue;
            for (int j = 0; j < q->points; j++) {
               const BPoint *o = &q->point[j];
               int bo = -1;
               put[j].uv = NULL;
               for (uint32_t k = 0; o->bone >= 0 && k < nb; k++) if (id[k] == q->id[o->bone]) bo = (int)k;
               if (bo < 0) continue;
               const float *v = w[bo];
               float L = v[7], ax = cosf(g[bo][2]) * L * v[4], ay = sinf(g[bo][2]) * L * v[4], m = v[4] * v[5] >= 0 ? 1.0f : -1.0f, nx = -ay * m, ny = ax * m;
               // y is up here: the angle turns the other way than in the skeleton
               float k2 = L * v[4] != 0 ? fabsf(q->ratio * v[5] / (L * v[4])) : 0, vx = ax * o->l[2] + nx * o->l[3], vy = ay * o->l[2] + ny * o->l[3], hy = hypotf(vx, vy);
               if (hy == 0) hy = 1;
               put[j] = (Put){g[bo][0] + ax * o->l[0] + nx * o->l[1] * k2, -g[bo][1] + ay * o->l[0] + ny * o->l[1] * k2, vx / hy, vy / hy, v[3], v[6], o, m < 0};
            }
            for (int j = 0; j < q->patches && n < MOST; j++) {
               const Put *a = &put[q->patch[j][0]], *d = &put[q->patch[j][1]], *e = &put[q->patch[j][2]], *t = &put[q->patch[j][3]];
               if (!a->uv || !d->uv || !e->uv || !t->uv) continue;
               Strip *o = &s[n];
               float al = (a->alpha + d->alpha + e->alpha + t->alpha) / 4;
               o->alpha = al <= 0 ? 0 : al >= 1 ? 255 : (int)(al * 255 + 0.5f);
               if (o->alpha < 4) continue;
               o->z = a->z + d->z + e->z + t->z;
               o->n = n++;
               o->tex = (int)let[i];
               curve(a, e, -1, bank[let[i]].shape, o->v, 0);
               Put d2 = *d; d2.flip = a->flip;
               curve(&d2, t, 1, bank[let[i]].shape, o->v, 4);
            }
         }
         qsort(s, (size_t)n, sizeof(Strip), strip_order);
         uint8_t *o = buf_more(b, 4 + 82u * (uint32_t)n + (uint32_t)(-(82 * n) & 3));
         if (!o) goto bad;
         put32(o, (uint32_t)n << 16);
         o += 4;
         for (int i = 0; i < n; i++) {
            int t = 0;
            while (t < *texs && tex[t] != s[i].tex) t++;
            if (t == *texs) { if (t == 8) goto bad; tex[(*texs)++] = s[i].tex; }
            *o++ = (uint8_t)t; *o++ = (uint8_t)s[i].alpha;
            for (int k = 0; k < 40; k++) {
               float v = s[i].v[k / 8][k % 8] * (k % 4 < 2 ? 8192.0f : 65535.0f);
               int q = !(v > -32768.0f) ? -32768 : v > 65535.0f ? 65535 : (int)lrintf(v);
               if (k % 4 < 2) { if (q > 32767) q = 32767; } else if (q < 0) q = 0;
               *o++ = (uint8_t)(q >> 8); *o++ = (uint8_t)q;
            }
         }
         for (int i = 0; i < (-(82 * n) & 3); i++) *o++ = 0;
      }
      put32(b->p + head + 8 + 4 * frames, b->n - from);
      made++;
   }
   free(s);
   free(put);
   return r.bad ? 0 : (int)made;
bad:
   free(s);
   free(put);
   return 0;
}

// ---- a skin
static int ws_small(int fam, int made);
typedef struct { int fam, made, pics; } WsGroup; // the character it was made for, and of how many pictures it has another one
static uint32_t ws_stem(const char *n) { uint32_t l = 0; while (n[l] && n[l] != '.') l++; return l; }
static int ws_is_pic(const WsFile *f) { return f->size > 128 && (!memcmp(f->data, "DDS ", 4) || !memcmp(f->data, "\x89PNG", 4)); }
static int ws_is_cut(const WsFile *f) { return f->size > 32 && be32(f->data) == 13; }
static const WsFile *ws_get(const WsFiles *f, const char *stem, int cut)
{
   uint32_t l = (uint32_t)strlen(stem);
   for (int i = 0; i < f->count; i++) if (ws_stem(f->file[i].name) == l && !memcmp(f->file[i].name, stem, l) && (cut ? ws_is_cut(&f->file[i]) : ws_is_pic(&f->file[i]))) return &f->file[i];
   return NULL;
}
static int ws_groups(const WsFiles *f, WsGroup g[8])
{
   int n = 0;
   for (int i = 0; i < f->count; i++) for (int k = 0; k < FAMS; k++) {
      int let, num, l = ws_name(f->file[i].name, f->file[i].name + ws_stem(f->file[i].name), kFam[k], &let, &num), at = 0;
      if (!l || l != (int)ws_stem(f->file[i].name) || !ws_is_pic(&f->file[i]) || num < 1 || num > 20) continue;
      while (at < n && (g[at].fam != k || g[at].made != num)) at++;
      if (at == n) { if (n == 8) continue; g[n++] = (WsGroup){k, num, 0}; }
      g[at].pics |= 1 << let;
   }
   int m = 0;
   for (int i = 0; i < n; i++) if (g[i].pics & 1) g[m++] = g[i]; // without its body it is no character
   return m;
}
// Characters with names of their own ("uglette_a", "ales_e", "orange_a7"), as in a pack that adds them to the PC game: they are read as
// if they were made for the first one of their kind. nth: which one. Returns 0: there are no more. out only points to the files of in
static int ws_named(const WsFiles *in, int nth, WsFiles *out, char *who, uint32_t room)
{
   int seen = 0;
   for (int i = 0; i < in->count; i++) {
      const WsFile *f = &in->file[i];
      uint32_t l = ws_stem(f->name), d = l;
      int x, y;
      if (f->fam < 0 || !ws_is_pic(f)) continue;
      while (d && f->name[d - 1] >= '0' && f->name[d - 1] <= '9') d--;
      if (d < 3 || l - d > 2 || f->name[d - 1] != 'a' || f->name[d - 2] != '_' || ws_name(f->name, f->name + l, kFam[f->fam], &x, &y) || seen++ != nth) continue;
      uint32_t n = d - 2; // of its name
      int made = l > d ? atoi(f->name + d) : 1;
      if (made < 1 || made > 20) made = 1;
      memset(out, 0, sizeof(*out));
      for (int k = 0; k < in->count; k++) {
         const WsFile *g = &in->file[k];
         uint32_t m = ws_stem(g->name);
         WsFile *o = &out->file[out->count];
         *o = *g;
         if (g->fam == f->fam && m == l && !memcmp(g->name, f->name, n + 1) && !memcmp(g->name + d, f->name + d, l - d) && g->name[n + 1] >= 'a' && g->name[n + 1] <= 'z')
            snprintf(o->name, sizeof(o->name), "%s_%c%d.x", kFam[f->fam], g->name[n + 1], made);
         else if (!strncmp(g->name, "ui_bar_", 7) && m >= n + 7 && !memcmp(g->name + m - n, f->name, n) && (g->name[m - n - 1] == '_'))
            snprintf(o->name, sizeof(o->name), "ui_bar_%s_a%d.x", kFam[f->fam], ws_small(f->fam, made));
         else continue;
         out->count++;
      }
      snprintf(who, room, "%.*s", (int)n, f->name);
      if (who[0] >= 'a' && who[0] <= 'z') who[0] = (char)(who[0] - 32);
      return 1;
   }
   return 0;
}
static int ws_small(int fam, int made) { return fam != FAM_TEENSY ? made : made == 1 ? 3 : made == 11 ? 1 : made; } // the number of its picture beside the Lums
static uint8_t *ws_original(WsIpk *wm, WsIpk *bs, const char *stem, const char *ext, uint32_t *size)
{
   char end[48];
   WsFound o;
   snprintf(end, sizeof(end), "/%s.%s.ckd", stem, ext);
   for (int i = 0; i < 2; i++) { WsIpk *k = i ? bs : wm; if (ipk_find(k, end, &o)) { *size = o.size; return ipk_read(k, &o); } }
   return NULL;
}
static uint8_t *ws_whole(FILE *f, uint32_t *size)
{
   uint8_t *p = NULL;
   if (!f) return NULL;
   fseek(f, 0, SEEK_END);
   *size = (uint32_t)ftell(f);
   rewind(f);
   if (*size < (32u << 20) && (p = malloc(*size + 1)) && fread(p, 1, *size, f) != *size) { free(p); p = NULL; }
   fclose(f);
   return p;
}
static int ws_record_at(const uint8_t *d, uint32_t n, uint32_t at, char *name, uint32_t room) // a character of gameconfig begins here
{
   uint32_t l = at + 4 < n ? be32(d + at) : 0;
   int a, k;
   if (l < 9 || l > 14 || at + 8 + l > n || l >= room) return 0;
   for (int i = 0; i < FAMS; i++) if (ws_name((const char *)d + at + 4, (const char *)d + at + 4 + l, kFam[i], &a, &k) == (int)l && !a) { memcpy(name, d + at + 4, l); name[l] = 0; return 1; }
   return 0;
}
static uint32_t ws_records_end(const uint8_t *d, uint32_t n) // behind the last character
{
   static const char mark[] = "\0\0\0\x03\0\0\0\x06Rayman\0\0\0\x06Globox";
   for (uint32_t i = 0; i + 24 <= n; i++) if (d[i + 3] == 3 && !memcmp(d + i, mark, 24)) return i;
   return 0;
}

// Its bubble in the Snoring Tree: that of the costume it was made for, with its own pictures. The table in it (number, then for each
// picture -1, the first costume's name, a path, its hash, -1) says which pictures take the place of those of the first costume.
#define WS_BELLS "world/0_introduction/playablecharacters/costume/"
static uint32_t bell_table(const uint8_t *d, uint32_t n, uint32_t *end) // where its number is; 0: not understood
{
   static const char last[] = "costum_bubble_step4.anm";
   for (uint32_t i = 0; i + 0x100 < n; i++) {
      if (memcmp(d + i, last, sizeof(last) - 1)) continue;
      uint32_t at = i + 0x53, e = at + 4, many = be32(d + at);
      if (many > 26) return 0;
      for (uint32_t k = 0; k < many; k++) {
         uint32_t l = e + 12 < n ? be32(d + e + 8) : ~0u, m = l < 200 && e + 16 + l < n ? be32(d + e + 12 + l) : ~0u;
         if (m > 200 || (e += 24 + l + m) > n) return 0;
      }
      *end = e;
      return e + 8 <= n && be32(d + e) <= many ? at : 0; // then a list of names, with the teensies
   }
   return 0;
}
static int bell_uses(const uint8_t *d, uint32_t from, uint32_t end, const char *fam, int made) // the pictures of that character
{
   for (uint32_t i = from; i < end; i++) { int a, k; int l = ws_name((const char *)d + i, (const char *)d + end, fam, &a, &k); if (l && k == made && i + l + 4 < end && !memcmp(d + i + l, ".tga", 4)) return 1; } // the ninja has others
   return 0;
}
static uint8_t *ws_bell(WsIpk *wm, const char *fam, int made, int old, int num, uint32_t *size, WsFound *like)
{
   static const char icon[] = "new_feature3d.act";
   uint8_t *first = NULL, *with = NULL, *spare = NULL, *o = NULL;
   uint32_t fn = 0, wn = 0, sn = 0, p = 0x30, e1, e2;
   char plain[40];
   WsFound at, lf, ls;
   memset(&lf, 0, sizeof(lf)); memset(&ls, 0, sizeof(ls));
   snprintf(plain, sizeof(plain), "/%scostume.act.ckd", fam);
   for (uint32_t i = 0; i < wm->count && (p = ipk_next(wm, p, &at)); i++) {
      const char *l = ws_last(at.name);
      if (!strstr(at.name, WS_BELLS) || strncmp(l, fam, strlen(fam))) continue;
      uint8_t *d = ipk_read(wm, &at);
      uint32_t t = d ? bell_table(d, at.size, &e1) : 0;
      if (!t) { free(d); continue; }
      if (!with && bell_uses(d, t, e1, fam, made)) { with = d; wn = at.size; *like = at; }
      else if (!spare && bell_uses(d, t, e1, fam, old)) { spare = d; sn = at.size; ls = at; }
      else if (!first && !be32(d + t) && strlen(at.name) > strlen(plain) && !strcmp(at.name + strlen(at.name) - strlen(plain), plain)) { first = d; fn = at.size; lf = at; }
      else free(d);
   }
   const uint8_t *body = with ? with : first ? first : spare, *from = with ? with : spare; // its table; the first costume has none
   uint32_t bn = with ? wn : first ? fn : sn, tn = with ? wn : sn;
   if (!with) *like = first ? lf : ls;
   if (body && from) {
      uint32_t a = bell_table(body, bn, &e1), b = bell_table(from, tn, &e2), n = 0;
      int many = 0;
      uint8_t *t = ws_rename(from + b, e2 - b, fam, with ? made : old, num, &n, &many);
      if (t && many && (o = malloc(a + n + bn - e1))) {
         memcpy(o, body, a); memcpy(o + a, t, n); memcpy(o + a + n, body + e1, bn - e1);
         *size = a + n + bn - e1;
         uint32_t i = 0;
         while (i + 64 < *size && memcmp(o + i, icon, sizeof(icon) - 1)) i++;
         char me[20];
         snprintf(me, sizeof(me), "%s_a%d", fam, num);
         if (i + 64 < *size) put32(o + i + sizeof(icon) - 1 + 16, ws_hash(me, (uint32_t)strlen(me))); // whom it gives
         else { free(o); o = NULL; }
      }
      free(t);
   }
   free(first); free(with); free(spare);
   return o;
}

// Writes the pack. lobby: lobby.bin, for the pictures of the character it is like. Returns 1, or 0: it cannot be made
static int ws_skin(const WsFiles *in, const WsGroup *g, int num, uint32_t key, const char *path, const uint8_t *bones, uint32_t bonesSize, const uint8_t *lobby, uint32_t lobbySize, WsPack *about)
{
   static WsOut o; // one at a time
   const char *fam = kFam[g->fam];
   int old = kOld[g->fam], like = g->made < 8 ? kLike[g->fam][g->made] : kLike[g->fam][0], ok = 0, own = 0;
   uint32_t colour[26], was[26];
   Bank bank[26];
   WsIpk wm, bs;
   memset(colour, 0, sizeof(colour));
   memset(was, 0, sizeof(was));
   memset(bank, 0, sizeof(bank));
   memset(&bs, 0, sizeof(bs));
   if (!out_begin(&o, path)) return 0;
   o.p.kind = WS_KIND_SKIN; o.p.key = key; o.p.fam = (uint32_t)g->fam; o.p.num = (uint32_t)num; o.p.like = (uint32_t)like; o.p.made = (uint32_t)g->made;
   o.p.mod = about->mod; o.p.download = about->download; o.p.inside = about->inside;
   memcpy(o.p.name, about->name, sizeof(o.p.name)); memcpy(o.p.maker, about->maker, sizeof(o.p.maker)); memcpy(o.p.place, about->place, sizeof(o.p.place));
   if (!ipk_open(&wm, "worldmap_WII.ipk") || !ipk_open(&bs, "bootsequence_WII.ipk")) { ws_say("no worldmap or bootsequence"); goto done; }
   WsFound at;
   uint32_t p = 0x30;
   for (uint32_t i = 0; i < wm.count && (p = ipk_next(&wm, p, &at)); i++) {
      const char *l = ws_last(at.name), *q = l;
      int let = -1, k = 0, small = !strncmp(l, "ui_bar_", 7);
      if (strstr(l, "death_fx") || strstr(l, "costume")) continue;
      if (small) q += 7;
      if (!ws_name(q, l + strlen(l), fam, &let, &k) || k != old) continue;
      const char *ext = strstr(l, ".act.ckd") ? "act" : strstr(l, ".pbk.ckd") ? "pbk" : strstr(l, ".tga.ckd") ? "tga" : strstr(l, ".png.ckd") ? "png" : NULL;
      if (!ext || o.p.files == 64) continue;
      ws_breathe();
      uint32_t size = at.size;
      uint8_t *d = ipk_read(&wm, &at), *n = NULL;
      if (!d) { ws_say("%s cannot be read", l); goto done; }
      char stem[40];
      snprintf(stem, sizeof(stem), "%s%s_%c%d", small ? "ui_bar_" : "", fam, 'a' + let, small ? ws_small(g->fam, g->made) : g->made);
      const WsFile *pic = ws_get(in, stem, 0), *cut = ws_get(in, stem, 1);
      if (small && !pic) { // the only one there is belongs to it
         const WsFile *one = NULL;
         int many = 0;
         for (int j = 0; j < in->count; j++) if (!strncmp(in->file[j].name, "ui_bar_", 7) && !strncmp(in->file[j].name + 7, fam, strlen(fam)) && ws_is_pic(&in->file[j])) { one = &in->file[j]; many++; }
         if (many == 1) pic = one;
      }
      WsHd hd = {{0, 0}, 0, 0, 0, 0, 0, 0, 0, 0, 0};
      WsPic px;
      if (!strcmp(ext, "act")) {
         int many;
         n = ws_rename(d, size, fam, old, num, &size, &many);
         if (!n || !many) { free(d); free(n); ws_say("%s: no names in it", l); goto done; }
      } else if (!strcmp(ext, "pbk")) {
         uint32_t s2 = size;
         uint8_t *base = g->made == old ? NULL : ws_original(&wm, &bs, stem, "pbk", &s2);
         if (base) { free(d); d = base; size = s2; } // what the skin leaves alone is that of the character it was made for
         if (cut && let < 26) {
            Bank test;
            if (bank_read(&test, cut->data, cut->size)) {
               n = malloc(cut->size);
               if (n) { memcpy(n, cut->data, cut->size); if (cut->size != size || memcmp(n + 12, d + 12, size - 12)) own = 1; size = cut->size; }
            } else ws_say("%s.pbk of the skin is not used", stem);
            bank_free(&test);
         }
         if (pic && pic_open(&px, pic->data, pic->size)) { // width / height is that of the picture: not all skins have it right
            uint8_t *t = n ? n : d;
            union { uint32_t i; float f; } u; u.f = as_float(be32(t + 8));
            float is = (float)px.w / (float)px.h;
            if (fabsf(u.f - is) > 0.01f) { u.f = is; put32(t + 8, u.i); own = 1; }
            free(px.own);
         }
         if (pic && !cut) { int many = ws_fit(n ? n : d, size, pic->data, pic->size); if (many) { own = 1; ws_say("%s: %d points put where the picture has them", stem, many); } }
         if (!bank_read(&bank[let], n ? n : d, size)) { bank_free(&bank[let]); ws_say("%s: pieces not understood", stem); }
      } else {
         uint32_t s2 = size;
         uint8_t *base = small ? ws_original(&wm, &bs, stem, "png", &s2) : g->made == old ? NULL : ws_original(&wm, &bs, stem, "tga", &s2);
         if (base) { free(d); d = base; size = s2; }
         if (size > 160 && !small) was[let] = ws_fnv(d + 128, be32(d + 12) * be32(d + 16) / 2 <= size - 128 ? be32(d + 12) * be32(d + 16) / 2 : 0);
         if (pic && pic_open(&px, pic->data, pic->size)) {
            n = ws_texture(d, size, &px, &size, &hd);
            if (!n) ws_say("%s: %u x %u does not fit", stem, (unsigned)px.w, (unsigned)px.h);
            else if (hd.hash[0] | hd.hash[1]) out_hd(&o, &hd, &px);
            free(px.own);
         } else if (pic) ws_say("%s: picture not understood", stem);
         if (!small) colour[let] = n ? hd.hash[0] : was[let];
      }
      char q2[200];
      uint32_t ql = ws_me(at.name, (uint32_t)strlen(at.name), fam, old, num, q2, sizeof(q2));
      WsEntry *e = &o.e[o.p.files++];
      e->name = out_name(&o, q2, ql); e->nameSize = ql;
      e->like = out_name(&o, at.name, (uint32_t)strlen(at.name)); e->likeSize = (uint32_t)strlen(at.name);
      e->data = out_put(&o, n ? n : d, size); e->size = size;
      free(d);
      free(n);
      if (o.bad) { ws_say("the pack cannot be written"); goto done; }
   }
   if (o.p.files < 64) {
      uint32_t size = 0;
      uint8_t *d = ws_bell(&wm, fam, g->made, old, num, &size, &at);
      if (d) {
         char q[200];
         uint32_t cut = (uint32_t)(ws_last(at.name) - at.name);
         snprintf(q, sizeof(q), "%.*s%scostume_a%d.act.ckd", (int)cut, at.name, fam, num);
         WsEntry *e = &o.e[o.p.files++];
         e->name = out_name(&o, q, e->nameSize = (uint32_t)strlen(q));
         e->like = out_name(&o, at.name, e->likeSize = (uint32_t)strlen(at.name));
         e->data = out_put(&o, d, e->size = size);
         free(d);
      } else ws_say("no bubble for the Snoring Tree");
   }
   // what gameconfig says of the character
   if (o.p.files < 6 || !ipk_find(&bs, "/gameconfig.isg.ckd", &at)) { ws_say("%u files, no gameconfig", (unsigned)o.p.files); goto done; }
   uint8_t *cfg = ipk_read(&bs, &at);
   uint32_t end = cfg ? ws_records_end(cfg, at.size) : 0, a = 0;
   char who[20], me[20];
   snprintf(me, sizeof(me), "%s_a%d", fam, old);
   for (uint32_t i = 0; i < end && !a; i++) if (ws_record_at(cfg, end, i, who, sizeof(who)) && !strcmp(who, me)) a = i;
   if (a) {
      uint32_t b = a + 20, size;
      int many;
      while (b < end && !ws_record_at(cfg, end, b, who, sizeof(who))) b++;
      uint32_t skip = 4 + (uint32_t)strlen(me);
      uint8_t *r = ws_rename(cfg + a + skip, b - a - skip, fam, old, num, &size, &many), *t = r ? malloc(size + 20) : NULL;
      if (t && many) {
         snprintf(me, sizeof(me), "%s_a%d", fam, num);
         uint32_t l = (uint32_t)strlen(me);
         put32(t, l); memcpy(t + 4, me, l); memcpy(t + 4 + l, r, size);
         o.p.record = out_put(&o, t, o.p.recordSize = 4 + l + size);
         ok = 1;
      }
      free(r);
      free(t);
   }
   free(cfg);
   if (!ok) { ws_say("no record of the character"); goto done; }
   // its figure in the online menu
   {
      Buf b = {0};
      int tex[8], texs = 0;
      uint8_t *h = buf_more(&b, 40); // the number, how many pictures and clips, room for 8 hashes
      if (h && (own && bones)) { int c = ws_clips(bones, bonesSize, g->fam, bank, &b, tex, &texs); if (!c) { own = 0; ws_say("no clips of its own"); } else put32(b.p + 4, (uint32_t)texs << 16 | (uint32_t)c); }
      else own = 0;
      if (h && !own) { // the pieces of the one it is like: the same pictures in the same order
         b.n = 40; texs = 0;
         uint32_t q = 8;
         for (int i = 0; lobby && lobbySize > 16 && i <= like && q + 8 < lobbySize; i++) {
            uint32_t n = (uint32_t)(lobby[q + 4] << 8 | lobby[q + 5]), c = (uint32_t)(lobby[q + 6] << 8 | lobby[q + 7]);
            if (n > 8) break;
            if (i == like) for (uint32_t k = 0; k < n; k++) { int l = 0; while (l < 26 && (!was[l] || was[l] != be32(lobby + q + 8 + 4 * k))) l++; tex[texs++] = l; }
            q += 8 + 4 * n;
            for (uint32_t k = 0; k < c && q + 12 < lobbySize; k++) { uint32_t f = (uint32_t)(lobby[q] << 8 | lobby[q + 1]); if (q + 12 + 4 * f > lobbySize) { q = lobbySize; break; } q += 12 + 4 * f + be32(lobby + q + 8 + 4 * f); }
         }
         put32(b.p + 4, (uint32_t)texs << 16);
      }
      if (h) {
         snprintf(me, sizeof(me), "%s_a%d", fam, num);
         put32(b.p, ws_hash(me, (uint32_t)strlen(me)));
         for (int i = 0; i < texs; i++) put32(b.p + 8 + 4 * i, tex[i] < 26 ? colour[tex[i]] : 0);
         if (b.n > 40) memmove(b.p + 8 + 4 * texs, b.p + 40, b.n - 40);
         o.p.figure = out_put(&o, b.p, o.p.figureSize = b.n - 40 + 8 + 4 * (uint32_t)texs);
      }
      free(b.p);
   }
   ws_say("%s from %s_a%d: %u files, %u HD, figure %u bytes", me, fam, g->made, (unsigned)o.p.files, (unsigned)o.p.hds, (unsigned)o.p.figureSize);
done:
   for (int i = 0; i < 26; i++) bank_free(&bank[i]);
   ipk_close(&wm);
   ipk_close(&bs);
   *about = o.p;
   if (!out_end(&o)) ok = 0;
   if (!ok) remove(path);
   return ok;
}
