// HD textures: the PC version's own, from sd:/rayman/mods/hd/textures.hd (made by hd/pack.py). A texture of
// the game is recognised by its pixels. The first time one is drawn its HD version is asked for; a thread
// reads it from the SD card, the renderer hands it to the GPU between two frames, and until then the Wii's is
// drawn. own.hd next to it (hd/own) has pictures of our own: the Wii U's buttons, and its Pro Controller
// instead of the Classic Controller. Those stay when HD is switched off. Included by gx_render.c. "nohd" in port.cfg turns them off, "hdnomips" leaves out the mipmaps.
#define HD_MAX 4096
#define HD_MIPS 8
#define HD_BUDGET (160u << 20)
#define HD_KEEP_FREE (96u << 20) // memory that stays free for everything else
#define HD_WAITING (12u << 20)   // read at most this far ahead of the renderer

typedef struct { // as in the file
   uint32_t hash[2]; // colour and alpha half, 0: not replaced
   uint16_t wiiW, wiiH, w, h;
   uint16_t fmt, mips; // 1-3: BC1-BC3, 4: R8G8B8A8; +8: one texture with its own alpha
   uint32_t offset, size, own; // own: 1 in own.hd, 2 in skins.hd, 3 in standees.hd, 4 in extra.hd (set here, 0 in the file)
} HdFile;
typedef struct {
   volatile int state; // 0 not loaded, 1 asked for, 2 being read, 3 read, 4 on the GPU, 5 failed
   volatile uint32_t wanted;
   uint32_t bytes;
   GX2Texture tex[2]; // colour, alpha: the same picture, other channels
   GX2Surface stage[HD_MIPS];
} HdTex;
static HdFile *sHdFile;
static HdTex *sHd;
static uint32_t sHdCount, sHdBudget, sHdBytes, sHdLoaded, sHdMs, sHdEvicted;
static volatile uint32_t sHdRead; // textures read so far: written by the loader
static uint32_t sHdTaken;          // and how many of them the renderer dealt with
static int sHdOn, sHdMips = 1;
static FILE *sHdIn, *sHdOwnIn, *sHdSkinIn, *sHdExtraIn; // extra.hd: what textures.hd left out (hd/extra.py); skins.hd: extra characters (skins/maak.py)
// The board at the end of a level, that the heroes put their heads through: standees.hd has another one for nearly every
// level (standees/maak.py). hash[0] is the level's tag; hd_find never finds these, their Wii size is 0.
#define BOARD_COLOUR 0x75A7F9C8u // checkpoint_a, the game's own
#define BOARD_CHECK 0x424F5244u
static FILE *sHdBoardIn;
static int sBoardOwn = -1; // the PC version's board, number in sHdFile
static uint32_t sBoardFrom, sBoardTo;
static OSSemaphore sHdSem;
static OSThread sHdThread;

static void hd_surface(GX2Surface *s, uint32_t w, uint32_t h, uint32_t fmt, uint32_t mips, GX2TileMode tile)
{
   static const GX2SurfaceFormat formats[8] = {0, GX2_SURFACE_FORMAT_UNORM_BC1, GX2_SURFACE_FORMAT_UNORM_BC2, GX2_SURFACE_FORMAT_UNORM_BC3, GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8};
   memset(s, 0, sizeof(*s));
   s->dim = GX2_SURFACE_DIM_TEXTURE_2D;
   s->width = w; s->height = h; s->depth = 1; s->mipLevels = mips;
   s->format = formats[fmt & 7];
   s->aa = GX2_AA_MODE1X;
   s->use = GX2_SURFACE_USE_TEXTURE;
   s->tileMode = tile;
   GX2CalcSurfaceSizeAndAlignment(s);
}

static void hd_free_stage(HdTex *t, int later)
{
   for (int i = 0; i < HD_MIPS; i++) {
      if (!t->stage[i].image) continue;
      if (later) gpu_free_later(t->stage[i].image);
      else MEMFreeToDefaultHeap(t->stage[i].image);
      t->stage[i].image = NULL;
   }
}

static int hd_read(const HdFile *f, HdTex *t) // loader thread
{
   uint32_t plain = (f->fmt & 7) == 4, bs = plain ? 4 : (f->fmt & 7) == 1 ? 8 : 16, side = plain ? 1 : 4, mips = sHdMips ? f->mips : 1;
   if (mips > HD_MIPS) mips = HD_MIPS;
   FILE *in = f->own >= WS_OWN ? port_ws_file(f->own) : f->own == 4 ? sHdExtraIn : f->own == 3 ? sHdBoardIn : f->own == 2 ? sHdSkinIn : f->own ? sHdOwnIn : sHdIn;
   memset(t->stage, 0, sizeof(t->stage));
   if (!in || fseek(in, (long)f->offset, SEEK_SET)) return 0;
   for (uint32_t l = 0; l < mips; l++) {
      GX2Surface *s = &t->stage[l];
      hd_surface(s, f->w >> l, f->h >> l, f->fmt, 1, GX2_TILE_MODE_LINEAR_ALIGNED);
      s->image = MEMAllocFromDefaultHeapEx(s->imageSize, s->alignment);
      if (!s->image) return 0;
      uint32_t row = (uint32_t)(f->w >> l) / side * bs, rows = (uint32_t)(f->h >> l) / side, pitch = s->pitch * bs; // pitch: in blocks
      if (row > pitch || pitch * rows > s->imageSize) return 0;
      uint8_t *p = s->image;
      if (row == pitch) {
         for (uint32_t left = row * rows; left;) {
            uint32_t n = left > 131072 ? 131072 : left; // in parts, so that the game's own reading gets its turn
            if (fread(p, 1, n, in) != n) return 0;
            p += n; left -= n;
         }
      } else {
         uint32_t size = row * rows;
         if (fread(p, 1, size, in) != size) return 0;
         for (uint32_t y = rows; y-- > 0;) memmove(p + y * pitch, p + y * row, row); // spread out, from the last row
      }
      DCFlushRange(s->image, s->imageSize);
   }
   return 1;
}

static int hd_main(int argc, const char **argv)
{
   for (;;) {
      OSWaitSemaphore(&sHdSem);
      int best = -1;
      for (uint32_t i = 0; i < sHdCount; i++)
         if (sHd[i].state == 1 && (best < 0 || sHd[i].wanted > sHd[best].wanted)) best = (int)i;
      if (best < 0) continue;
      HdTex *t = &sHd[best];
      const HdFile *f = &sHdFile[best];
      for (int tries = 0; tries < 200; tries++) {
         uint32_t waiting = 0;
         for (uint32_t i = 0; i < sHdCount; i++) if (sHd[i].state == 3) waiting += sHdFile[i].size;
         if (waiting + f->size <= HD_WAITING) break;
         OSSleepTicks(OSMillisecondsToTicks(5));
      }
      t->state = 2;
      OSTime t0 = OSGetSystemTime();
      int ok = hd_read(f, t);
      sHdMs += (uint32_t)OSTicksToMilliseconds(OSGetSystemTime() - t0);
      if (!ok) {
         hd_free_stage(t, 0);
         WHBLogPrintf("[hd] reading texture %d (%ux%u) failed", best, f->w, f->h);
      }
      __asm__ volatile("sync" ::: "memory");
      t->state = ok ? 3 : 5;
      if (ok) { __asm__ volatile("sync" ::: "memory"); sHdRead++; }
   }
   return 0;
}

static void hd_init(void)
{
   if (port_cfg("nohd")) return;
   sHdMips = !port_cfg("hdnomips");
   char path[128];
   snprintf(path, sizeof(path), "%s/mods/hd/textures.hd", port_data_root());
   sHdIn = fopen(path, "rb");
   uint32_t head[2] = {0, 0};
   if (!sHdIn || fread(head, 4, 2, sHdIn) != 2 || head[0] != 0x52484431 || head[1] > HD_MAX) {
      WHBLogPrintf("[hd] no HD textures (%s)", path);
      if (sHdIn) fclose(sHdIn);
      return;
   }
   for (uint32_t mb = (HD_BUDGET + HD_KEEP_FREE) >> 20; mb > HD_KEEP_FREE >> 20; mb -= 16) { // how much is there?
      void *p = MEMAllocFromDefaultHeapEx(mb << 20, 64);
      if (!p) continue;
      MEMFreeToDefaultHeap(p);
      sHdBudget = (mb << 20) - HD_KEEP_FREE;
      break;
   }
   if (!sHdBudget) { WHBLogPrintf("[hd] not enough memory"); fclose(sHdIn); return; }
   uint32_t own[2] = {0, 0};
   snprintf(path, sizeof(path), "%s/mods/hd/own.hd", port_data_root());
   sHdOwnIn = fopen(path, "rb");
   if (!sHdOwnIn || fread(own, 4, 2, sHdOwnIn) != 2 || own[0] != 0x52484431 || own[1] > 64) own[1] = 0;
   uint32_t skins[2] = {0, 0};
   snprintf(path, sizeof(path), "%s/skins/skins.hd", port_data_root());
   sHdSkinIn = port_skins() ? fopen(path, "rb") : NULL;
   if (!sHdSkinIn || fread(skins, 4, 2, sHdSkinIn) != 2 || skins[0] != 0x52484431 || skins[1] > 512) skins[1] = 0;
   uint32_t boards[2] = {0, 0};
   snprintf(path, sizeof(path), "%s/mods/hd/standees.hd", port_data_root());
   sHdBoardIn = port_cfg("oudestandees") ? fopen(path, "rb") : NULL; // they come from the Workshop now
   if (!sHdBoardIn || fread(boards, 4, 2, sHdBoardIn) != 2 || boards[0] != 0x52484431 || boards[1] > 64) boards[1] = 0;
   uint32_t extra[2] = {0, 0};
   snprintf(path, sizeof(path), "%s/mods/hd/extra.hd", port_data_root());
   sHdExtraIn = fopen(path, "rb");
   if (!sHdExtraIn || fread(extra, 4, 2, sHdExtraIn) != 2 || extra[0] != 0x52484431 || extra[1] > 256) extra[1] = 0;
   uint32_t shop = port_ws_pictures(0, NULL, 0), shopBoards = port_ws_pictures(1, NULL, 0);
   uint32_t most = head[1] + own[1] + skins[1] + extra[1] + boards[1] + shop + shopBoards, all = head[1] + own[1];
   sHdFile = MEMAllocFromDefaultHeapEx(most * sizeof(HdFile), 64);
   sHd = MEMAllocFromDefaultHeapEx(most * sizeof(HdTex), 64);
   uint8_t *stack = MEMAllocFromDefaultHeapEx(65536, 16);
   if (!sHdFile || !sHd || !stack || fread(sHdFile, sizeof(HdFile), head[1], sHdIn) != head[1]) return;
   setvbuf(sHdIn, NULL, _IONBF, 0); // large reads, straight into place
   if (own[1] && fread(sHdFile + head[1], sizeof(HdFile), own[1], sHdOwnIn) != own[1]) { all = head[1]; own[1] = 0; }
   if (own[1]) setvbuf(sHdOwnIn, NULL, _IONBF, 0);
   for (uint32_t i = 0; i < all; i++) sHdFile[i].own = i >= head[1];
   if (skins[1] && fread(sHdFile + all, sizeof(HdFile), skins[1], sHdSkinIn) == skins[1]) {
      setvbuf(sHdSkinIn, NULL, _IONBF, 0);
      for (uint32_t i = 0; i < skins[1]; i++) sHdFile[all++].own = 2;
   }
   if (extra[1] && fread(sHdFile + all, sizeof(HdFile), extra[1], sHdExtraIn) == extra[1]) {
      setvbuf(sHdExtraIn, NULL, _IONBF, 0);
      for (uint32_t i = 0; i < extra[1]; i++) sHdFile[all++].own = 4;
      WHBLogPrintf("[hd] %u more in extra.hd", (unsigned)extra[1]);
   }
   if (shop) all += port_ws_pictures(0, sHdFile + all, shop);
   sBoardFrom = all;
   if (shopBoards) all += port_ws_pictures(1, sHdFile + all, shopBoards); // before the others: these are what the player chose
   if (boards[1] && fread(sHdFile + all, sizeof(HdFile), boards[1], sHdBoardIn) == boards[1]) {
      setvbuf(sHdBoardIn, NULL, _IONBF, 0);
      for (uint32_t i = 0; i < boards[1]; i++) sHdFile[all++].own = 3;
   }
   sBoardTo = all;
   for (uint32_t i = 0; i < head[1]; i++) if (sHdFile[i].hash[0] == BOARD_COLOUR) sBoardOwn = (int)i;
   WHBLogPrintf("[board] %u boards, the game's own is %d", (unsigned)(sBoardTo - sBoardFrom), sBoardOwn);
   memset(sHd, 0, all * sizeof(HdTex));
   OSInitSemaphore(&sHdSem, 0);
   if (!OSCreateThread(&sHdThread, (OSThreadEntryPointFn)hd_main, 0, NULL, stack + 65536, 65536, 22, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&sHdThread, "Rayman HD textures");
   OSResumeThread(&sHdThread);
   sHdCount = all;
   sHdOn = 1;
   if (port_cfg("volpool")) for (uint32_t i = 0; i < 220 && i < head[1]; i++) { sHd[i].state = 1; OSSignalSemaphore(&sHdSem); } // a test: full, as after an hour of playing
   WHBLogPrintf("[hd] %u HD textures (%u our own), %u MB for them", (unsigned)sHdCount, (unsigned)own[1], (unsigned)(sHdBudget >> 20));
}

// Which HD texture a CMPR texture of the game has: its number * 2 + half (0 colour, 1 alpha) + 1, or 0.
static uint32_t hd_find(const GxTexKey *k)
{
   if (!sHdCount || k->fmt != 14) return 0;
   uint32_t h = 2166136261u, n = (uint32_t)k->width * k->height / 8, i;
   for (i = 0; i < sHdCount; i++) if (sHdFile[i].wiiW == k->width && sHdFile[i].wiiH == k->height) break;
   if (i == sHdCount) return 0;
   const uint32_t *p = (const uint32_t *)k->image;
   for (i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
   if (!h) h = 1;
   for (i = 0; i < sHdCount; i++) {
      const HdFile *f = &sHdFile[i];
      if (f->wiiW != k->width || f->wiiH != k->height) continue;
      if (f->hash[0] == h) return i * 2 + 1;
      if (f->hash[1] == h) return i * 2 + 2;
   }
   return 0;
}

// The HD texture to draw with, or NULL while there is none.
static GX2Texture *hd_use(uint32_t id, uint32_t frame)
{
   HdTex *t = &sHd[(id - 1) / 2];
   t->wanted = frame;
   if (t->state == 4) return &t->tex[(id - 1) & 1];
   if (!t->state) {
      t->state = 1;
      OSSignalSemaphore(&sHdSem);
   }
   return NULL;
}

// The board of this level, or -1. Kept on the GPU all level long, so that it is there when the end comes into view.
static int board_now(void)
{
   uint32_t tag = port_board_tag;
   for (uint32_t i = sBoardFrom; i < sBoardTo; i++) if (sHdFile[i].hash[0] == tag && sHdFile[i].hash[1] == BOARD_CHECK) return (int)i;
   for (uint32_t i = sBoardFrom; i < sBoardTo; i++) if (!sHdFile[i].hash[0] && sHdFile[i].hash[1] == BOARD_CHECK) return (int)i; // one for every level
   return -1;
}

// What the film player borrows of the memory of the textures, as long as the level screen is there (gx_show.h)
static volatile uint32_t sHdLend;
static uint32_t hd_room(void) { uint32_t l = sHdLend; return l < sHdBudget ? sHdBudget - l : 0; }
static int hd_evict(uint32_t frame)
{
   int old = -1;
   for (uint32_t i = 0; i < sHdCount; i++)
      if (sHd[i].state == 4 && sHd[i].wanted + 120 < frame && (old < 0 || sHd[i].wanted < sHd[old].wanted)) old = (int)i;
   if (old < 0) return 0;
   HdTex *t = &sHd[old];
   gpu_free_later(t->tex[0].surface.image);
   gpu_free_later(t->tex[0].surface.mipmaps);
   sHdBytes -= t->bytes;
   t->state = 0;
   sHdEvicted++;
   return 1;
}

// Between two frames: at most 4 MB of what was read goes to the GPU, tiled. Returns whether it drew.
static int hd_frame(uint32_t frame)
{
   uint32_t done = 0;
   int board = board_now();
   if (board >= 0) hd_use((uint32_t)board * 2 + 1, frame);
   if (sHdLend) for (int i = 0; i < 8 && sHdBytes > hd_room() && hd_evict(frame); i++) {}
   if (sHdRead == sHdTaken) return 0; // the usual case: no need to look through all of them
   for (uint32_t i = 0; i < sHdCount && done < (4u << 20); i++) {
      HdTex *t = &sHd[i];
      if (t->state != 3) continue;
      sHdTaken++;
      const HdFile *f = &sHdFile[i];
      uint32_t mips = 0;
      while (mips < HD_MIPS && t->stage[mips].image) mips++;
      GX2Texture *x = &t->tex[0];
      memset(t->tex, 0, sizeof(t->tex));
      hd_surface(&x->surface, f->w, f->h, f->fmt, mips, GX2_TILE_MODE_DEFAULT);
      GX2Surface *s = &x->surface;
      t->bytes = s->imageSize + s->mipmapSize;
      while (sHdBytes + t->bytes > hd_room() && hd_evict(frame)) {}
      int ok = sHdBytes + t->bytes <= hd_room() && s->tileMode != GX2_TILE_MODE_LINEAR_ALIGNED; // never linear, see sBc1
      if (ok) {
         s->image = MEMAllocFromDefaultHeapEx(s->imageSize, s->alignment);
         if (mips > 1) s->mipmaps = MEMAllocFromDefaultHeapEx(s->mipmapSize, s->alignment);
         ok = s->image && (mips == 1 || s->mipmaps);
      }
      if (!ok) {
         if (s->image) MEMFreeToDefaultHeap(s->image);
         if (s->mipmaps) MEMFreeToDefaultHeap(s->mipmaps);
         hd_free_stage(t, 0);
         t->state = s->tileMode == GX2_TILE_MODE_LINEAR_ALIGNED ? 5 : 0; // full: asked for again when it is drawn
         static int full;
         if (full++ < 10) WHBLogPrintf("[hd] texture %u (%ux%u) does not fit (%u MB in use)", (unsigned)i, f->w, f->h, (unsigned)(sHdBytes >> 20));
         continue;
      }
      x->viewNumMips = mips;
      x->viewNumSlices = 1;
      t->tex[1] = *x;
      x->compMap = f->fmt & 8 ? 0x00010203 : 0x00010205; // red, green, blue, and opaque: alpha is a texture of its own
      t->tex[1].compMap = 0x03030303;
      GX2InitTextureRegs(&t->tex[0]);
      GX2InitTextureRegs(&t->tex[1]);
      // What the CPU still has in its cache of this memory's earlier use would be written over the picture later on
      DCFlushRange(s->image, s->imageSize);
      if (s->mipmaps) DCFlushRange(s->mipmaps, s->mipmapSize);
      for (uint32_t l = 0; l < mips; l++) {
         GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t->stage[l].image, t->stage[l].imageSize);
         GX2CopySurface(&t->stage[l], 0, 0, s, l, 0);
      }
      GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER | GX2_INVALIDATE_MODE_TEXTURE, s->image, s->imageSize);
      if (s->mipmaps) GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER | GX2_INVALIDATE_MODE_TEXTURE, s->mipmaps, s->mipmapSize);
      hd_free_stage(t, 1);
      static int logged;
      if (logged++ < 3) WHBLogPrintf("[hd] %ux%u format %u: tile mode %d, %u levels, %u KB", f->w, f->h, f->fmt & 7, (int)s->tileMode, (unsigned)mips, (unsigned)(t->bytes >> 10));
      sHdBytes += t->bytes;
      sHdLoaded++;
      done += t->bytes;
      t->state = 4;
   }
   return done != 0;
}

static void hd_report(void)
{
   if (!sHdCount) return;
   uint32_t c[6] = {0};
   for (uint32_t i = 0; i < sHdCount; i++) c[sHd[i].state]++;
   WHBLogPrintf("[hd] %s | on the GPU %u (%u MB), asked for %u, failed %u | read %u in %u ms, dropped %u", sHdOn ? "ON" : "OFF",
                (unsigned)c[4], (unsigned)(sHdBytes >> 20), (unsigned)(c[1] + c[2] + c[3]), (unsigned)c[5], (unsigned)sHdLoaded, (unsigned)sHdMs,
                (unsigned)sHdEvicted);
}
