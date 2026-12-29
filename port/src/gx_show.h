// The moving pictures of the levels in the online menu: H.264 at 60 a second, from sd:/rayman/mods/hd/previews.mv (made by
// recordings of the levels), decoded by the console's own decoder. A thread decodes a few pictures ahead into a ring; the
// renderer shows the one whose time it is. It holds its memory only while the level screen is there. "noshow" in port.cfg
// turns it off. Included by gx_render.c.
#include <h264/decode.h>

#define SHOW_W 640
#define SHOW_H 368
#define SHOW_PITCH 768 // the decoder's lines are a multiple of 256 long
#define SHOW_RING 6
#define SHOW_AHEAD 3   // decoded further than what is shown: the others may still be with the GPU
#define SHOW_LEVELS 128
#define SHOW_UNIT (256u << 10)
#define SHOW_PLANE (SHOW_PITCH * SHOW_H)

static const char kShowPS[] =
   "#version 420 core\n"
   "layout(location = 0) in vec2 vUV;\n"
   "layout(location = 1) in vec4 vCol;\n"
   "layout(location = 0) out vec4 fragColor;\n"
   "layout(binding = 0) uniform sampler2D uLuma;\n"
   "layout(binding = 1) uniform sampler2D uChroma;\n"
   "void main() {\n"
   "   float y = (texture(uLuma, vUV).r - 0.0627451) * 1.1643836;\n"
   "   vec2 c = texture(uChroma, vUV).rg - vec2(0.5019608);\n"
   "   fragColor = vec4(y + 1.7927411 * c.y, y - 0.2132486 * c.x - 0.5329093 * c.y, y + 2.1124018 * c.x, 1.0) * vCol;\n"
   "}\n";
static WHBGfxShaderGroup sShow;
static int sHaveShow;
static int show_compile(void) { return compile(&sShow, kPadVS, kShowPS, "video"); }

typedef struct { uint32_t tag, offset, size, frames; } ShowFile; // at offset: the size of each picture, then the pictures
static ShowFile sShowFile[SHOW_LEVELS];
static uint32_t sShowCount;
static FILE *sShowIn;
static OSThread sShowThread;
static GX2Texture sShowTex[2]; // luma, chroma; the first also stands for the video in a batch (pad_submit)

// By the renderer: which one, a number for each time it asked for another, when it last did, and the picture it shows.
static volatile int sShowWant = -1;
static volatile uint32_t sShowTurn, sShowAt;
static volatile OSTime sShowAsked;
// By the thread: the turn that can be shown, its first picture, how many are decoded, where each is.
static volatile uint32_t sShowReady, sShowFirst, sShowDone;
static uint8_t *volatile sShowPicture[SHOW_RING];
static volatile int sShowFailed;

static void show_output(H264DecodeOutput *out)
{
   for (int i = 0; i < out->frameCount; i++) {
      H264DecodeResult *r = out->decodeResults[i];
      static int told;
      if (!told++) WHBLogPrintf("[show] the decoder gives %dx%d, lines of %d", (int)r->width, (int)r->height, (int)r->nextLine);
      if (r->nextLine != SHOW_PITCH || !r->framebuffer) { sShowFailed = 1; return; }
      sShowPicture[sShowDone % SHOW_RING] = r->framebuffer;
      __asm__ volatile("sync" ::: "memory");
      sShowDone++;
   }
}

// No memory: the textures give some back, more each time. Returns 0 when there is no more to get.
#define SHOW_LEND_MOST (112u << 20)
static uint32_t show_largest(void) // up to 48 MB; by trying, the heap does not say
{
   for (uint32_t mb = 48; mb; mb--) {
      void *p = MEMAllocFromDefaultHeapEx(mb << 20, 256);
      if (p) { MEMFreeToDefaultHeap(p); return mb << 20; }
   }
   return 0;
}
static int show_borrow(void)
{
   static int more;
   if (!sHdLend) more = 0;
   if (sHdLend >= SHOW_LEND_MOST && ++more > 10) return 0;
   if (sHdLend < SHOW_LEND_MOST) sHdLend += 16u << 20;
   WHBLogPrintf("[show] largest free piece %u KB: the textures give %u MB", (unsigned)(show_largest() >> 10), (unsigned)(sHdLend >> 20));
   OSSleepTicks(OSMillisecondsToTicks(200)); // it is free a few frames later
   return 1;
}
static void show_free(void *p) { if (p) MEMFreeToDefaultHeap(p); }
static uint8_t *show_read(const ShowFile *f, uint32_t turn) // NULL: another one was asked for, or it cannot be read
{
   uint8_t *p = MEMAllocFromDefaultHeapEx(f->size, 64);
   if (!p || fseek(sShowIn, (long)f->offset, SEEK_SET)) { show_free(p); return NULL; }
   for (uint32_t at = 0; at < f->size;) {
      uint32_t n = f->size - at > 131072 ? 131072 : f->size - at;
      if (sShowTurn != turn || fread(p + at, 1, n, sShowIn) != n) { show_free(p); return NULL; }
      at += n;
   }
   return p;
}

static void show_hog(void) // "volpool", a test: only small pieces are free
{
   uint32_t n = 0;
   while (show_largest() > (18u << 20) && MEMAllocFromDefaultHeapEx(4u << 20, 64)) n++;
   WHBLogPrintf("[show] test: took %u MB, largest free piece %u KB", (unsigned)n * 4, (unsigned)(show_largest() >> 10));
}

// Memory for the decoder. The console refuses some places in memory (1060000 when it opens; it did so on 2026-12-27 after 12 times
// that went well), so a few are tried: from the bottom of the heap and from its top, holding on to what is no good meanwhile
static void *show_memory(uint32_t size, int turn)
{
   void *bad[6], *p = NULL;
   int n = 0;
   static int tested;
   for (int i = 0; i < 6 && !p; i++) {
      if (!(p = MEMAllocFromDefaultHeapEx(size, (i + turn) & 1 ? -256 : 256))) continue;
      int r = (int)H264DECCheckMemSegmentation(p, size);
      if (!r && port_cfg("slechtstuk") && tested < 3) { tested++; r = 1; } // a test
      if (!r) break;
      WHBLogPrintf("[show] the decoder cannot use %08X: %X", (unsigned)p, r);
      bad[n++] = p;
      p = NULL;
   }
   while (n) MEMFreeToDefaultHeap(bad[--n]);
   return p;
}

static int show_main(int argc, const char **argv)
{
   uint8_t *memory = NULL, *ring = NULL, *unit = NULL, *data = NULL;
   uint32_t turn = 0, frame = 0, pos = 0, given = 0;
   const ShowFile *f = NULL;
   for (;;) {
      int wanted = sShowWant >= 0 && !sShowFailed && OSGetSystemTime() - sShowAsked < (OSTime)OSSecondsToTicks(2);
      if (!wanted) {
         if (memory) { // the menu is gone for a while: nothing is with the GPU any more
            sShowReady = 0;
            H264DECFlush(memory); H264DECEnd(memory); H264DECClose(memory);
            show_free(memory); show_free(ring); show_free(unit);
            show_free(data);
            memory = ring = unit = data = NULL;
            turn = 0;
            WHBLogPrintf("[show] closed");
         }
         if (OSGetSystemTime() - sShowAsked >= (OSTime)OSSecondsToTicks(2)) { // left the screen
            sHdLend = 0;
            if (sShowFailed == 2) sShowFailed = 0; // there was no memory: next time perhaps there is
         }
         OSSleepTicks(OSMillisecondsToTicks(30));
         continue;
      }
      if (!memory) {
         uint32_t size = 0;
         static int hog, refused;
         if (!hog++ && port_cfg("volpool")) show_hog();
         int r = (int)H264DECMemoryRequirement(77, 31, SHOW_W, SHOW_H, &size);
         if (!r) memory = show_memory(size, refused);
         ring = MEMAllocFromDefaultHeapEx(SHOW_RING * SHOW_PLANE * 3 / 2, 1024);
         unit = MEMAllocFromDefaultHeapEx(SHOW_UNIT, 256);
         if (memory && ring && unit) {
            DCFlushRange(ring, SHOW_RING * SHOW_PLANE * 3 / 2); // from here on only the decoder writes there
            if (!(r = (int)H264DECInitParam((int32_t)size, memory)) && !(r = (int)H264DECSetParam_FPTR_OUTPUT(memory, show_output)) &&
                !(r = (int)H264DECSetParam_OUTPUT_PER_FRAME(memory, 1)) && !(r = (int)H264DECOpen(memory))) r = (int)H264DECBegin(memory);
         } else if (!r) {
            show_free(memory); show_free(ring); show_free(unit);
            memory = ring = unit = NULL;
            if (!show_borrow()) { WHBLogPrintf("[show] no memory for the decoder (%u KB)", (unsigned)(size >> 10)); sShowFailed = 2; }
            continue;
         }
         if (!r && port_cfg("slechtstuk") && refused < 2) { H264DECEnd(memory); H264DECClose(memory); r = 0x1060000; } // a test
         WHBLogPrintf("[show] decoder opened: %X, %u KB at %08X", r, (unsigned)(size >> 10), (unsigned)memory);
         refused = r ? refused + 1 : 0;
         if (r) { // the next time in another place; after a few times the menu goes on without, until the screen is opened again
            if (refused >= 8) { sShowFailed = 2; refused = 0; } else { sHdLend = sHdLend < SHOW_LEND_MOST ? sHdLend + (16u << 20) : sHdLend; OSSleepTicks(OSMillisecondsToTicks(200)); }
            show_free(memory); show_free(ring); show_free(unit);
            memory = ring = unit = NULL;
            continue;
         }
      }
      if (turn != sShowTurn) {
         show_free(data);
         data = NULL;
         turn = sShowTurn;
         __asm__ volatile("sync" ::: "memory");
         f = &sShowFile[sShowWant];
         OSTime t0 = OSGetSystemTime();
         data = show_read(f, turn);
         if (!data && turn == sShowTurn) { // could not be read
            static uint32_t which, tries;
            if (which != turn) { which = turn; tries = 0; }
            if (++tries < 12) {
               if (show_largest() < f->size) show_borrow(); else { WHBLogPrintf("[show] reading again"); OSSleepTicks(OSMillisecondsToTicks(100)); }
               turn--;
               continue;
            }
         }
         if (data) WHBLogPrintf("[show] %u KB in %u ms", (unsigned)(f->size >> 10), (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - t0));
         frame = 0;
         given = sShowDone = sShowAt + 1; // the renderer stays where it is until this one is ready
         sShowFirst = given;
      }
      if (!data || given > sShowAt + SHOW_AHEAD) { OSSleepTicks(OSMillisecondsToTicks(2)); continue; }
      if (!frame) pos = f->frames * 4;
      uint32_t size = ((const uint32_t *)data)[frame];
      if (size > SHOW_UNIT || pos + size > f->size) { WHBLogPrintf("[show] bad file"); sShowFailed = 1; continue; }
      memcpy(unit, data + pos, size);
      DCFlushRange(unit, size);
      OSTime t0 = OSGetSystemTime();
      int r = (int)H264DECSetBitstream(memory, unit, size, given / 60.0);
      if (!r) r = (int)H264DECExecute(memory, ring + given % SHOW_RING * (SHOW_PLANE * 3 / 2)) & ~0xFF; // the console says 0xE4 when all is well
      static uint32_t count, ms;
      ms += (uint32_t)OSTicksToMicroseconds(OSGetSystemTime() - t0);
      if (++count == 300) { WHBLogPrintf("[show] %u us for a picture", (unsigned)(ms / count)); count = ms = 0; }
      if (r) { WHBLogPrintf("[show] picture %u: error %X", (unsigned)frame, r); sShowFailed = 1; continue; }
      pos += size;
      given++;
      frame = (frame + 1) % f->frames; // the first is one that needs no other
      if (sShowDone > sShowFirst && sShowReady != turn) { __asm__ volatile("sync" ::: "memory"); sShowReady = turn; }
   }
   return 0;
}

static void show_init(void) // render thread, after hd_init
{
   char path[128];
   uint32_t head[2] = {0, 0};
   snprintf(path, sizeof(path), "%s/mods/hd/previews.mv", port_data_root());
   if (!sHaveShow || port_cfg("noshow") || port_cfg("nolobby") || !(sShowIn = fopen(path, "rb"))) { WHBLogPrintf("[show] none"); return; }
   if (fread(head, 4, 2, sShowIn) != 2 || head[0] != 0x524D5631 || head[1] > SHOW_LEVELS || fread(sShowFile, sizeof(ShowFile), head[1], sShowIn) != head[1]) {
      WHBLogPrintf("[show] %s cannot be used", path);
      fclose(sShowIn);
      return;
   }
   setvbuf(sShowIn, NULL, _IONBF, 0);
   WHBGfxInitShaderAttribute(&sShow, "aPos", 0, 0, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   WHBGfxInitShaderAttribute(&sShow, "aCol", 0, 16, GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   WHBGfxInitFetchShader(&sShow);
   for (int i = 0; i < 2; i++) {
      GX2Texture *t = &sShowTex[i];
      memset(t, 0, sizeof(*t));
      t->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
      t->surface.width = SHOW_W >> i; t->surface.height = SHOW_H >> i; t->surface.depth = 1; t->surface.mipLevels = 1;
      t->surface.format = i ? GX2_SURFACE_FORMAT_UNORM_R8_G8 : GX2_SURFACE_FORMAT_UNORM_R8;
      t->surface.use = GX2_SURFACE_USE_TEXTURE;
      t->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
      GX2CalcSurfaceSizeAndAlignment(&t->surface);
      if (t->surface.pitch != (uint32_t)SHOW_PITCH >> i) { WHBLogPrintf("[show] lines of %u", (unsigned)t->surface.pitch); return; }
      t->viewNumMips = 1; t->viewNumSlices = 1;
      t->compMap = i ? 0x00010405 : 0x00040405; // red (and green), 0, 1
   }
   static uint8_t stack[32768] __attribute__((aligned(32)));
   if (!OSCreateThread(&sShowThread, (OSThreadEntryPointFn)show_main, 0, NULL, stack + sizeof(stack), sizeof(stack), 21, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&sShowThread, "Rayman previews");
   OSResumeThread(&sShowThread);
   sShowCount = head[1];
   WHBLogPrintf("[show] moving pictures of %u levels", (unsigned)sShowCount);
}

static int show_of(uint32_t tag)
{
   for (uint32_t i = 0; i < sShowCount; i++) if (sShowFile[i].tag == tag) return (int)i;
   return -1;
}

// Once a frame, on the level screen: asks for one, and returns the picture to draw (for pad_submit), or NULL while there is none
static GX2Texture *show_use(int which, double now)
{
   static double began;
   static uint32_t shown;
   if (which < 0 || sShowFailed) return NULL;
   OSTime t = OSGetSystemTime();
   if (which != sShowWant || t - sShowAsked > (OSTime)OSSecondsToTicks(1)) {
      sShowWant = which;
      __asm__ volatile("sync" ::: "memory");
      sShowTurn++;
   }
   sShowAsked = t;
   if (sShowReady != sShowTurn) return NULL;
   __asm__ volatile("sync" ::: "memory");
   if (shown != sShowTurn) { shown = sShowTurn; sShowAt = sShowFirst; began = now; }
   uint32_t want = (uint32_t)((now - began) * 59.94 + 0.5) + sShowFirst;
   while (sShowAt < want && sShowAt + 1 < sShowDone) sShowAt++;
   if (sShowAt + 1 < want) began = now - (sShowAt - sShowFirst) / 59.94; // late: on from here, not faster to catch up
   uint8_t *p = sShowPicture[sShowAt % SHOW_RING];
   sShowTex[0].surface.image = p;
   sShowTex[1].surface.image = p + SHOW_PLANE;
   GX2InitTextureRegs(&sShowTex[0]);
   GX2InitTextureRegs(&sShowTex[1]);
   GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, p, SHOW_PLANE * 3 / 2);
   return &sShowTex[0];
}
