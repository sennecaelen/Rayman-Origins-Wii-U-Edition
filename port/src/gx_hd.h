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
   uint16_t fmt, mips; // 1-3: BC1-BC3; +8: one texture with its own alpha
   uint32_t offset, size, own; // own: in own.hd (set here, 0 in the file)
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
static FILE *sHdIn, *sHdOwnIn;
static OSSemaphore sHdSem;
static OSThread sHdThread;

static void hd_surface(GX2Surface *s, uint32_t w, uint32_t h, uint32_t fmt, uint32_t mips, GX2TileMode tile)
{
   static const GX2SurfaceFormat formats[4] = {0, GX2_SURFACE_FORMAT_UNORM_BC1, GX2_SURFACE_FORMAT_UNORM_BC2, GX2_SURFACE_FORMAT_UNORM_BC3};
   memset(s, 0, sizeof(*s));
   s->dim = GX2_SURFACE_DIM_TEXTURE_2D;
   s->width = w; s->height = h; s->depth = 1; s->mipLevels = mips;
   s->format = formats[fmt & 3];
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
   uint32_t bs = (f->fmt & 3) == 1 ? 8 : 16, mips = sHdMips ? f->mips : 1;
   if (mips > HD_MIPS) mips = HD_MIPS;
   FILE *in = f->own ? sHdOwnIn : sHdIn;
   memset(t->stage, 0, sizeof(t->stage));
   if (fseek(in, (long)f->offset, SEEK_SET)) return 0;
   for (uint32_t l = 0; l < mips; l++) {
      GX2Surface *s = &t->stage[l];
      hd_surface(s, f->w >> l, f->h >> l, f->fmt, 1, GX2_TILE_MODE_LINEAR_ALIGNED);
      s->image = MEMAllocFromDefaultHeapEx(s->imageSize, s->alignment);
      if (!s->image) return 0;
      uint32_t row = (uint32_t)(f->w >> l) / 4 * bs, rows = (uint32_t)(f->h >> l) / 4, pitch = s->pitch * bs; // pitch: in blocks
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
   uint32_t all = head[1] + own[1];
   sHdFile = MEMAllocFromDefaultHeapEx(all * sizeof(HdFile), 64);
   sHd = MEMAllocFromDefaultHeapEx(all * sizeof(HdTex), 64);
   uint8_t *stack = MEMAllocFromDefaultHeapEx(65536, 16);
   if (!sHdFile || !sHd || !stack || fread(sHdFile, sizeof(HdFile), head[1], sHdIn) != head[1]) return;
   setvbuf(sHdIn, NULL, _IONBF, 0); // large reads, straight into place
   if (own[1] && fread(sHdFile + head[1], sizeof(HdFile), own[1], sHdOwnIn) != own[1]) { all = head[1]; own[1] = 0; }
   if (own[1]) setvbuf(sHdOwnIn, NULL, _IONBF, 0);
   for (uint32_t i = 0; i < all; i++) sHdFile[i].own = i >= head[1];
   memset(sHd, 0, all * sizeof(HdTex));
   OSInitSemaphore(&sHdSem, 0);
   if (!OSCreateThread(&sHdThread, (OSThreadEntryPointFn)hd_main, 0, NULL, stack + 65536, 65536, 22, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&sHdThread, "Rayman HD textures");
   OSResumeThread(&sHdThread);
   sHdCount = all;
   sHdOn = 1;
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
      while (sHdBytes + t->bytes > sHdBudget && hd_evict(frame)) {}
      int ok = sHdBytes + t->bytes <= sHdBudget && s->tileMode != GX2_TILE_MODE_LINEAR_ALIGNED; // never linear, see sBc1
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
      for (uint32_t l = 0; l < mips; l++) {
         GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, t->stage[l].image, t->stage[l].imageSize);
         GX2CopySurface(&t->stage[l], 0, 0, s, l, 0);
      }
      GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, s->image, s->imageSize);
      if (s->mipmaps) GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, s->mipmaps, s->mipmapSize);
      hd_free_stage(t, 1);
      static int logged;
      if (logged++ < 3) WHBLogPrintf("[hd] %ux%u BC%u: tile mode %d, %u levels, %u KB", f->w, f->h, f->fmt & 3, (int)s->tileMode, (unsigned)mips, (unsigned)(t->bytes >> 10));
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
