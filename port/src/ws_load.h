// What the packs add to the game at its start. Included by workshop.c.
#include <dirent.h>
typedef struct { WsPack p; int mine; uint32_t id; } Loaded; // id: how the game knows the character
static Loaded *sPack;          // those that are in use now
static int sPacks, sCharacters;
WsMine port_ws_mine[WS_PACKS];
volatile int port_ws_count;

static void ws_path(char *out, size_t n, const char *name) { snprintf(out, n, "%s/workshop%s%s", port_data_root(), name ? "/" : "", name ? name : ""); }
static int pack_head(FILE *f, WsPack *p) // the first 256 bytes; whether it is a whole pack
{
   if (fseek(f, 0, SEEK_SET) || fread(p, 1, 256, f) != 256 || memcmp(p->magic, "RWS1", 4) || p->version != 2) return 0;
   p->name[63] = p->maker[47] = p->place[23] = 0;
   fseek(f, 0, SEEK_END);
   return (uint32_t)ftell(f) == p->size && p->files <= 64 && p->hds <= 64 && p->fam < FAMS && p->like < 13 && p->figureSize < (4u << 20) && p->recordSize < 4096;
}
static void mine_from(WsMine *m, const WsPack *p, const char *file)
{
   memset(m, 0, sizeof(*m));
   snprintf(m->path, sizeof(m->path), "%s", file);
   m->kind = p->kind; m->key = p->key; m->fam = p->fam; m->num = p->num; m->like = p->like; m->mod = p->mod; m->download = p->download; m->inside = p->inside;
   memcpy(m->name, p->name, sizeof(m->name)); memcpy(m->maker, p->maker, sizeof(m->maker)); memcpy(m->place, p->place, sizeof(m->place));
}
static int by_name(const void *a, const void *b) { return strcmp(((const WsMine *)a)->path, ((const WsMine *)b)->path); }
static void players_file(int write);
void port_ws_start(void)
{
   static int done;
   if (done++) return;
   char path[200];
   ws_path(path, sizeof(path), NULL);
   DIR *d = port_cfg("geenworkshop") ? NULL : opendir(path);
   if (!d) return;
   static char gone[WS_PACKS][80];
   int n = 0, goes = 0;
   for (struct dirent *e; (e = readdir(d));) {
      size_t l = strlen(e->d_name);
      if (l < 6 || l > 70) continue;
      if (!strcmp(e->d_name + l - 4, ".off") && goes < WS_PACKS) { strcpy(gone[goes], e->d_name); gone[goes++][l - 4] = 0; }
      if (!strcmp(e->d_name + l - 4, ".tmp") && goes < WS_PACKS) strcpy(gone[goes++], e->d_name); // a download that was cut off
   }
   closedir(d);
   for (int i = 0; i < goes; i++) { // taken away while the game was using it
      char off[80];
      ws_path(path, sizeof(path), gone[i]);
      remove(path);
      snprintf(off, sizeof(off), "%.75s.off", gone[i]);
      ws_path(path, sizeof(path), off);
      remove(path);
   }
   ws_path(path, sizeof(path), NULL);
   if (!(d = opendir(path)) || !(sPack = calloc(WS_PACKS, sizeof(Loaded)))) { if (d) closedir(d); return; }
   for (struct dirent *e; n < WS_PACKS && (e = readdir(d));) {
      size_t l = strlen(e->d_name);
      if (l < 6 || l > 70 || strcmp(e->d_name + l - 5, ".skin")) continue;
      snprintf(port_ws_mine[n++].path, 80, "%s", e->d_name);
   }
   closedir(d);
   qsort(port_ws_mine, (size_t)n, sizeof(WsMine), by_name); // always the same order
   int k = 0;
   for (int i = 0; i < n; i++) {
      WsPack p;
      char name[80];
      strcpy(name, port_ws_mine[i].path);
      ws_path(path, sizeof(path), name);
      FILE *f = fopen(path, "rb");
      int ok = f && pack_head(f, &p);
      uint8_t id[4] = {0};
      if (ok && p.kind == WS_KIND_SKIN) ok = !fseek(f, (long)p.figure, SEEK_SET) && fread(id, 1, 4, f) == 4;
      if (f) fclose(f);
      if (!ok) { WHBLogPrintf("[workshop] %s: not a whole pack", name); continue; }
      int twice = 0;
      for (int j = 0; j < k; j++) if (p.kind == WS_KIND_SKIN && port_ws_mine[j].kind == WS_KIND_SKIN && port_ws_mine[j].fam == p.fam && port_ws_mine[j].num == p.num) twice = 1;
      if (twice || (p.kind == WS_KIND_SKIN && sCharacters == WS_CHARACTERS)) { WHBLogPrintf("[workshop] %s is left out", name); continue; }
      mine_from(&port_ws_mine[k], &p, name);
      sPack[sPacks].p = p;
      sPack[sPacks].id = be32(id);
      sPack[sPacks].mine = k++;
      sPacks++;
      if (p.kind == WS_KIND_SKIN) sCharacters++;
      WHBLogPrintf("[workshop] %s: %s, %u pictures", name, p.name, (unsigned)p.hds);
   }
   port_ws_count = k;
   players_file(0);
}
uint32_t port_ws_player[4];
static uint32_t sOut[WS_PACKS]; // the characters that are switched off
static void players_file(int write)
{
   char path[200];
   ws_path(path, sizeof(path), "players.bin");
   FILE *f = fopen(path, write ? "wb" : "rb");
   if (!f) return;
   if (write) { fwrite(port_ws_player, 4, 4, f); fwrite(sOut, 4, WS_PACKS, f); }
   else {
      if (fread(port_ws_player, 4, 4, f) != 4) memset(port_ws_player, 0, sizeof(port_ws_player));
      if (fread(sOut, 4, WS_PACKS, f) != WS_PACKS) memset(sOut, 0, sizeof(sOut));
   }
   fclose(f);
}
int port_ws_plays(uint32_t key) { for (int i = 0; i < 4; i++) if (key && port_ws_player[i] == key) return i; return -1; }
int port_ws_on(uint32_t key) { for (int i = 0; i < WS_PACKS; i++) if (key && sOut[i] == key) return 0; return 1; }
static void switched(uint32_t key, int on)
{
   int room = -1;
   for (int i = 0; i < WS_PACKS; i++) {
      if (sOut[i] == key) sOut[i] = 0;
      if (sOut[i] && port_ws_find(sOut[i]) < 0) { int there = 0; for (int k = 0; k < port_ws_count; k++) there |= port_ws_mine[k].key == sOut[i]; if (!there) sOut[i] = 0; } // taken away since
      if (!sOut[i]) room = i;
   }
   if (!on && room >= 0) sOut[room] = key;
}
void port_ws_wear(uint32_t key, int player) // one of the Snoring Tree
{
   int was = port_ws_plays(key);
   if (was >= 0) port_ws_player[was] = 0;
   port_ws_player[player] = key;
   players_file(1);
}
void port_ws_play(uint32_t key, int by) // off, on, player 1 to 4
{
   int was = port_ws_plays(key), at = !port_ws_on(key) ? 0 : was + 2, to = (at + by + 6) % 6;
   if (was >= 0) port_ws_player[was] = 0;
   switched(key, to > 0);
   if (to > 1) port_ws_player[to - 2] = key;
   players_file(1);
}
void port_ws_play_none(int i) { port_ws_player[i] = 0; players_file(1); }
static Loaded *nth(int i) { for (int j = 0; j < sPacks; j++) if (sPack[j].p.kind == WS_KIND_SKIN && !i--) return &sPack[j]; return NULL; }
int port_ws_characters(void) { return sCharacters; }
uint32_t port_ws_id(int i) { Loaded *l = nth(i); return l ? l->id : 0; }
uint32_t port_ws_key(int i) { Loaded *l = nth(i); return l ? l->p.key : 0; }
int port_ws_find(uint32_t key) { for (int i = 0; key && i < sCharacters; i++) if (nth(i)->p.key == key) return i; return -1; }
static FILE *pack_open(const Loaded *l) { char path[200]; ws_path(path, sizeof(path), port_ws_mine[l->mine].path); FILE *f = fopen(path, "rb"); if (f) setvbuf(f, NULL, _IONBF, 0); return f; }
static uint8_t *pack_part(FILE *f, uint32_t at, uint32_t n) { uint8_t *p = malloc(n + 1); if (p && (fseek(f, (long)at, SEEK_SET) || fread(p, 1, n, f) != n)) { free(p); p = NULL; } return p; }

// ---------------------------------------------------------------------------------------
// The archives: pieces from memory, from the disc's file and from the packs, one behind the other
// ---------------------------------------------------------------------------------------
typedef struct { uint32_t at, size; const uint8_t *mem; int pack; uint32_t from; } Piece; // pack: -1 the disc's own file
typedef struct { int32_t entry; int count; Piece *piece; uint32_t size; } Archive;
static Archive sArchive[3];
static int sArchives;
static int add_piece(Archive *a, uint32_t size, const uint8_t *mem, int pack, uint32_t from)
{
   Piece *p = realloc(a->piece, (size_t)(a->count + 1) * sizeof(Piece));
   if (!p) return 0;
   a->piece = p;
   p[a->count++] = (Piece){a->size, size, mem, pack, from};
   a->size += size;
   return 1;
}
static const uint8_t kNone[64];
static int add_pad(Archive *a, uint32_t from) { uint32_t n = (32 - ((a->size - from) & 31)) & 31; return !n || add_piece(a, n, kNone, -2, 0); }

static int worldmap(Archive *a, FILE *f, uint32_t size) // skins/maak.py: add
{
   uint8_t h[0x30];
   if (fseek(f, 0, SEEK_SET) || fread(h, 1, 0x30, f) != 0x30) return 0;
   uint32_t base = be32(h + 12), many = be32(h + 0x2C), room = sPacks * 64 * 360 + base, n = 0;
   if (base < 0x60 || base > (4u << 20) || base > size) return 0;
   uint8_t *d = malloc(room), stamp[8];
   if (!d || fseek(f, 0, SEEK_SET) || fread(d, 1, base, f) != base) { free(d); return 0; }
   uint32_t e = 0x30;
   for (uint32_t i = 0; i < many; i++) { // to the end of the list
      if (e + 24 > base) { free(d); return 0; }
      uint32_t c = be32(d + e), l = c <= 64 && e + 24 + 8 * c <= base ? be32(d + e + 20 + 8 * c) : ~0u;
      if (l > 4096 || e + 24 + 8 * c + 2 * l > base) { free(d); return 0; }
      e += 24 + 8 * c + 2 * l;
   }
   memcpy(stamp, d + 0x3C, 8);
   if (!add_piece(a, 0, d, -1, 0) || !add_piece(a, size - base, NULL, -1, base)) return 0;
   a->size = size - base; // counted from the start of the data, until the list is done
   for (int i = 0; i < sPacks; i++) {
      const WsPack *p = &sPack[i].p;
      if (p->kind != WS_KIND_SKIN) continue;
      FILE *in = pack_open(&sPack[i]);
      uint8_t *t = in ? pack_part(in, p->fileTable, 24 * p->files) : NULL;
      for (uint32_t k = 0; t && k < p->files; k++) {
         uint32_t name = be32(t + 24 * k), l = be32(t + 24 * k + 4), from = be32(t + 24 * k + 16), sz = be32(t + 24 * k + 20);
         uint8_t *s = l < 200 && from < p->size && sz <= p->size - from ? pack_part(in, name, l) : NULL;
         if (!s || e + 32 + 2 * l > room || !add_pad(a, 0)) { free(s); continue; }
         uint8_t *o = d + e;
         put32(o, 1); put32(o + 4, sz); put32(o + 8, 0); memcpy(o + 12, stamp, 8); put32(o + 20, 0); put32(o + 24, a->size); put32(o + 28, l);
         for (uint32_t c = 0; c < l; c++) { o[32 + 2 * c] = 0; o[33 + 2 * c] = s[c]; }
         e += 32 + 2 * l;
         s[l] = 0;
         int small_bell = strstr((char *)s, "/costume/teensycostume_a") != NULL;
         free(s);
         // The bubble of a teensy: smaller than the file says, as the level does with those of the game (BELL_SMALL). Its size is behind the first number
         static const uint8_t was[12] = {0, 0, 0, 0, 0x40, 0, 0, 0, 0x40, 0, 0, 0}, small[8] = {0x3F, 0xC0, 0, 0, 0x3F, 0xC0, 0, 0}; // 2.0 and 1.5
         uint8_t *b = p->fam == 2 && small_bell && sz > 64 ? pack_part(in, from, 12) : NULL;
         int less = b && !memcmp(b, was, 12);
         free(b);
         if (less ? add_piece(a, 4, NULL, i, from) && add_piece(a, 8, small, -1, 0) && add_piece(a, sz - 12, NULL, i, from + 12) : add_piece(a, sz, NULL, i, from)) n++;
      }
      free(t);
      if (in) fclose(in);
   }
   put32(d + 12, e); put32(d + 16, be32(d + 16) + n); put32(d + 0x2C, many + n);
   a->piece[0].size = e;
   for (int i = 1; i < a->count; i++) a->piece[i].at += e;
   a->piece[1].at = e;
   a->size += e;
   WHBLogPrintf("[workshop] %u files more in the archive", (unsigned)n);
   return n > 0;
}
static int bootsequence(Archive *a, FILE *f, uint32_t size) // gameconfig, with the new characters in it, behind the end
{
   WsIpk k;
   WsFound o;
   uint8_t *cfg = NULL, *now = NULL;
   uint32_t p = 0x30, at = 0, n = 0;
   if (fseek(f, 0, SEEK_SET)) return 0;
   memset(&k, 0, sizeof(k));
   uint8_t h[0x30];
   if (fread(h, 1, 0x30, f) != 0x30 || (k.base = be32(h + 12)) > (4u << 20) || k.base < 0x60 || !(k.index = malloc(k.base)) || fseek(f, 0, SEEK_SET) || fread(k.index, 1, k.base, f) != k.base) { free(k.index); return 0; }
   k.f = f;
   k.count = be32(h + 0x2C);
   for (uint32_t i = 0; i < k.count && !at; i++) { uint32_t q = p; if (!(p = ipk_next(&k, p, &o))) break; if (strstr(o.name, "/gameconfig.isg.ckd")) at = q; }
   if (at && !o.packed) cfg = ipk_read(&k, &o);
   uint32_t end = cfg ? ws_records_end(cfg, o.size) : 0, was = cfg && end ? be32(cfg + 0x306D) : 0;
   if (was >= 16 && was < 90 && (now = malloc(o.size + (uint32_t)sPacks * 4096))) {
      uint32_t w = end;
      memcpy(now, cfg, end);
      for (int i = 0; i < sPacks; i++) {
         const WsPack *q = &sPack[i].p;
         FILE *in = q->kind == WS_KIND_SKIN ? pack_open(&sPack[i]) : NULL;
         uint8_t *r = in ? pack_part(in, q->record, q->recordSize) : NULL;
         if (r) { memcpy(now + w, r, q->recordSize); w += q->recordSize; n++; }
         free(r);
         if (in) fclose(in);
      }
      put32(now + 0x306D, was + n);
      memcpy(now + w, cfg + end, o.size - end);
      w += o.size - end;
      uint32_t c = be32(k.index + at), to = (size + 31) & ~31u;
      uint8_t *head = k.index;
      put32(head + at + 4, w);
      for (uint32_t i = 0; i < c; i++) { put32(head + at + 20 + 8 * i, 0); put32(head + at + 24 + 8 * i, to - k.base); }
      if (!add_piece(a, k.base, head, -1, 0) || !add_piece(a, size - k.base, NULL, -1, k.base) || !add_pad(a, 0) || !add_piece(a, w, now, -1, 0) || !add_pad(a, 0)) n = 0;
      WHBLogPrintf("[workshop] %u characters more, of %u", (unsigned)n, (unsigned)was);
   } else WHBLogPrintf("[workshop] gameconfig is of another kind: no characters");
   free(cfg);
   return n > 0;
}
static int fat(Archive *a, FILE *f, uint32_t size) // secure_fat.gf: which archive a file is in (skins/fat.py)
{
   uint8_t *d = malloc(size + 1), *more = malloc((size_t)sPacks * 64 * 100);
   uint32_t files, p = 4, n = 0, w = 0;
   if (!d || !more || size < 16 || fseek(f, 0, SEEK_SET) || fread(d, 1, size, f) != size) { free(d); free(more); return 0; }
   files = be32(d);
   uint32_t *at = malloc((size_t)(files < 65536 ? files : 0) * 4 + 4);
   for (uint32_t i = 0; at && i < files && files < 65536; i++) {
      if (p + 10 > size) { files = 0; break; }
      at[i] = p;
      uint32_t l = be32(d + p + 2);
      if (l > 1000 || p + 10 + l > size) { files = 0; break; }
      uint32_t k = be32(d + p + 6 + l);
      if (k > 200 || p + 10 + l + k > size) { files = 0; break; }
      p += 10 + l + k;
   }
   uint32_t end = p, arcs = p + 4 <= size ? be32(d + p) : 0;
   p += 4;
   for (uint32_t i = 0; i < arcs && p + 5 <= size; i++) p += 5 + be32(d + p + 1);
   uint32_t dirs = p + 4 <= size ? be32(d + p) : 0, dirAt = p + 4;
   for (int i = 0; files && at && i < sPacks; i++) {
      const WsPack *q = &sPack[i].p;
      FILE *in = q->kind == WS_KIND_SKIN ? pack_open(&sPack[i]) : NULL;
      uint8_t *t = in ? pack_part(in, q->fileTable, 24 * q->files) : NULL;
      for (uint32_t k = 0; t && k < q->files; k++) {
         uint32_t nl = be32(t + 24 * k + 4), ll = be32(t + 24 * k + 12);
         char *name = nl < 200 ? (char *)pack_part(in, be32(t + 24 * k), nl) : NULL, *like = ll < 200 ? (char *)pack_part(in, be32(t + 24 * k + 8), ll) : NULL;
         if (name && like) {
            name[nl] = like[ll] = 0;
            const char *leaf = ws_last(like), *mine = ws_last(name);
            uint32_t cut = (uint32_t)(leaf - like), num = ~0u, z = dirAt, leafs = (uint32_t)strlen(leaf);
            for (uint32_t j = 0; j < dirs && z + 6 <= size; j++) { uint32_t l = be32(d + z); if (l > 1000 || z + 6 + l > size) break; if (l == cut && !memcmp(d + z + 4, like, cut)) num = (uint32_t)(d[z + 4 + l] << 8 | d[z + 5 + l]); z += 6 + l; }
            for (uint32_t j = 0; num != ~0u && j < files; j++) {
               const uint8_t *e = d + at[j];
               if ((uint32_t)(e[0] << 8 | e[1]) != num || be32(e + 2) != leafs || memcmp(e + 6, leaf, leafs)) continue;
               uint32_t s = be32(e + 6 + leafs), m = (uint32_t)strlen(mine);
               if (w + 10 + m + s > (uint32_t)sPacks * 64 * 100) break;
               uint8_t *o = more + w;
               o[0] = e[0]; o[1] = e[1]; put32(o + 2, m); memcpy(o + 6, mine, m); memcpy(o + 6 + m, e + 6 + leafs, 4 + s);
               w += 10 + m + s;
               n++;
               break;
            }
         }
         free(name);
         free(like);
      }
      free(t);
      if (in) fclose(in);
   }
   free(at);
   if (!n) { free(d); free(more); return 0; }
   put32(d, files + n);
   WHBLogPrintf("[workshop] %u files more in secure_fat", (unsigned)n);
   return add_piece(a, end, d, -1, 0) && add_piece(a, w, more, -1, 0) && add_piece(a, size - end, d + end, -1, 0);
}
uint32_t port_ws_archive(int32_t entry, const char *path, FILE *f, uint32_t size)
{
   if (!sCharacters || sArchives == 3) return size;
   while (*path == '/') path++;
   int (*make)(Archive *, FILE *, uint32_t) = !strcasecmp(path, "worldmap_WII.ipk") ? worldmap : !strcasecmp(path, "bootsequence_WII.ipk") ? bootsequence : !strcasecmp(path, "secure_fat.gf") ? fat : NULL;
   if (!make) return size;
   Archive *a = &sArchive[sArchives];
   memset(a, 0, sizeof(*a));
   a->entry = entry;
   if (!make(a, f, size)) { WHBLogPrintf("[workshop] %s stays as it is", path); return size; }
   __sync_synchronize();
   sArchives++;
   return a->size;
}
int port_ws_reads(int32_t entry) { for (int i = 0; i < sArchives; i++) if (sArchive[i].entry == entry) return 1; return 0; }
size_t port_ws_read(int32_t entry, FILE *f, uint8_t *to, uint32_t from, uint32_t len) // on the DVD's thread only
{
   static FILE *in;
   static int which = -1;
   const Archive *a = &sArchive[0];
   for (int i = 0; i < sArchives; i++) if (sArchive[i].entry == entry) a = &sArchive[i];
   size_t got = 0;
   int lo = 0, hi = a->count - 1;
   while (lo < hi) { int m = (lo + hi + 1) / 2; if (a->piece[m].at <= from) lo = m; else hi = m - 1; }
   for (int i = lo; i < a->count && len; i++) {
      const Piece *p = &a->piece[i];
      if (from < p->at || from >= p->at + p->size) continue;
      uint32_t off = from - p->at, n = p->size - off < len ? p->size - off : len;
      if (p->mem) memcpy(to, p->pack == -2 ? kNone : p->mem + off, n);
      else {
         FILE *s = f;
         if (p->pack >= 0) { if (which != p->pack) { if (in) fclose(in); in = pack_open(&sPack[p->pack]); which = in ? p->pack : -1; } s = in; }
         if (!s || fseek(s, (long)(p->from + off), SEEK_SET) || fread(to, 1, n, s) != n) return got;
      }
      to += n; from += n; len -= n; got += n;
   }
   return got;
}

// ---------------------------------------------------------------------------------------
// Their figures in the online menu, and their pictures
// ---------------------------------------------------------------------------------------
uint8_t *port_ws_figures(const uint8_t *base, uint32_t size) // 'RSK1', number, {id, like, at, size} for each, the figures
{
   uint32_t had = base ? be32(base + 4) : 0, more = 16 * (uint32_t)sCharacters, all = (base ? size : 8) + more;
   for (int i = 0; i < sCharacters; i++) all += (nth(i)->p.figureSize + 3) & ~3u;
   uint8_t *o = MEMAllocFromDefaultHeapEx((all + 63) & ~63u, 64);
   if (!o) return NULL;
   uint32_t head = 8 + 16 * had, w = (base ? size : 8) + more;
   if (base) { memcpy(o, base, head); memcpy(o + head + more, base + head, size - head); }
   else memcpy(o, "RSK1", 4);
   for (uint32_t i = 0; i < had; i++) put32(o + 16 + 16 * i, be32(o + 16 + 16 * i) + more);
   uint32_t n = had;
   for (int i = 0; i < sCharacters; i++) {
      Loaded *l = nth(i);
      FILE *f = pack_open(l);
      int ok = f && l->p.figureSize >= 8 && !fseek(f, (long)l->p.figure, SEEK_SET) && fread(o + w, 1, l->p.figureSize, f) == l->p.figureSize;
      if (f) fclose(f);
      if (!ok) { MEMFreeToDefaultHeap(o); return NULL; }
      uint8_t *e = o + 8 + 16 * n++;
      put32(e, be32(o + w)); put32(e + 4, l->p.like); put32(e + 8, w); put32(e + 12, l->p.figureSize);
      w += (l->p.figureSize + 3) & ~3u;
   }
   put32(o + 4, n);
   return o;
}
uint32_t port_ws_pictures(int boards, void *out, uint32_t room)
{
   uint32_t n = 0;
   WsHd *h = out;
   for (int i = 0; i < sPacks; i++) {
      const WsPack *p = &sPack[i].p;
      if ((p->kind == WS_KIND_BOARDS) != boards || !p->hds) continue;
      if (!h) { n += p->hds; continue; }
      FILE *f = pack_open(&sPack[i]);
      if (f && n + p->hds <= room && !fseek(f, (long)p->hdTable, SEEK_SET) && fread(h + n, 32, p->hds, f) == p->hds) {
         for (uint32_t k = 0; k < p->hds; k++) {
            WsHd *q = &h[n];
            uint32_t bs = (q->fmt & 7) == 4 ? 64 : (q->fmt & 7) == 1 ? 8 : 16;
            if (!q->fmt || (q->fmt & 7) > 4 || q->w > 4096 || q->h > 4096 || !q->w || !q->h || q->mips > 13 || !q->mips || (uint32_t)(q->w / 4) * (q->h / 4) * bs > q->size || q->offset > p->size || q->size > p->size - q->offset) { memmove(q, q + 1, 32 * (p->hds - k - 1)); continue; }
            q->own = WS_OWN + (uint32_t)i;
            n++;
         }
      }
      if (f) fclose(f);
   }
   return n;
}
FILE *port_ws_file(uint32_t own) // on the thread that reads the HD textures only
{
   static FILE *in;
   static uint32_t which;
   if (which == own && in) return in;
   if (in) fclose(in);
   in = own - WS_OWN < (uint32_t)sPacks ? pack_open(&sPack[own - WS_OWN]) : NULL;
   which = own;
   return in;
}
