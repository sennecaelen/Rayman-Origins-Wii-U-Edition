// Rayman Origins Wii U port - GX front end (runs on the game's core).
//
// The game's FIFO stores are redirected into a byte stream (tools/wgp_patch.py), and GXBegin
// writes real GX primitive headers into it, so the stream - and every display list the game
// records - has the Wii's own command format. Before any GX state changes, the pending stream
// is parsed with the state that was current when it was written: each primitive is decoded
// (vertex formats, indexed arrays, position/texture matrices, colour channels) into
// float vertices in a frame packet, with a snapshot of the TEV/blend/texture state.
// GXCopyDisp hands the packet to the GX2 back end (gx_render.c).
#include <coreinit/alarm.h>
#include <coreinit/core.h>
#include <coreinit/cache.h>
#include <coreinit/debug.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/spinlock.h>
#include <coreinit/interrupts.h>
#include <coreinit/thread.h>
#include <whb/log.h>

#include <math.h>
#include <stdarg.h>
#include <coreinit/time.h>
#include <stdio.h>
#include <string.h>

#include "gx.h"
#include "port.h"

// ---------------------------------------------------------------------------------------
// Enumerations (Wii SDK values = hardware values)
// ---------------------------------------------------------------------------------------
enum { VA_PNMTXIDX = 0, VA_TEX0MTXIDX = 1, VA_POS = 9, VA_NRM = 10, VA_CLR0 = 11, VA_CLR1 = 12, VA_TEX0 = 13,
       VA_NBT = 25, VA_MAX = 26, VA_NULL = 0xFF };
enum { AT_NONE, AT_DIRECT, AT_INDEX8, AT_INDEX16 };
enum { CT_U8, CT_S8, CT_U16, CT_S16, CT_F32 };
enum { CLR_RGB565, CLR_RGB8, CLR_RGBX8, CLR_RGBA4, CLR_RGBA6, CLR_RGBA8 };
enum { CC_CPREV, CC_APREV, CC_C0, CC_A0, CC_C1, CC_A1, CC_C2, CC_A2, CC_TEXC, CC_TEXA, CC_RASC, CC_RASA, CC_ONE,
       CC_HALF, CC_KONST, CC_ZERO };
enum { CA_APREV, CA_A0, CA_A1, CA_A2, CA_TEXA, CA_RASA, CA_KONST, CA_ZERO };

extern uint8_t *volatile port_wgp_ptr; // wgp.S, advanced by the FIFO trampolines
extern char wii_gx_wgp_window[];
extern char port_wgp_tramp[];

// ---------------------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------------------
typedef struct { uint8_t cnt, type, frac; } Vat;
typedef struct { uint8_t enable, ambSrc, matSrc; } ChanCtrl;
typedef struct { uint8_t func, src, mtx, post, normalize; } TexGen;

static struct {
   uint8_t vcd[VA_MAX];
   uint8_t nbt;
   Vat vat[8][VA_MAX];
   const uint8_t *array[VA_MAX];
   uint8_t stride[VA_MAX];
   float posMtx[10][12];
   float texMtx[10][12];
   float postMtx[20][12];  // dual-transform (post) matrices GX_PTTEXMTX0..19 (ids 64..121)
   uint8_t texMtxType[10];
   uint32_t curPosMtx;
   TexGen texGen[8];
   uint32_t numTexGens, numChans;
   ChanCtrl chan[4];        // COLOR0, ALPHA0, COLOR1, ALPHA1
   float mat[2][4], amb[2][4];
   uint8_t tevOrderMap[GX_MAX_STAGES];
   float projv[7];
   uint16_t dispSrc[4], texSrc[4], texDst[2];
   uint8_t texDstFmt;
   uint32_t copyClear, copyClearZ;
} G;

static struct { uint8_t on; uint16_t ss, ts; } sManual[8]; // GXSetTexCoordScaleManually
static GxState sCur;       // back end state being built
static int sDirty = 1;

enum { MODE_FIFO, MODE_DL, MODE_REDIRECT };
static int sMode;
static uint8_t *sFifo, *sSaved, *sDlStart;
#define FIFO_SIZE (8u << 20)

// packets
#define NPACKETS 4 // filling, ready, and two with the render thread (one still on the GPU)
enum { PK_FREE, PK_FILLING, PK_READY, PK_RENDERING };
static GxPacket sPk[NPACKETS];
static int sPkState[NPACKETS];
static GxPacket *sFill;
static OSSpinLock sPkLock;

static uint32_t sStats[8]; // prims, verts, dropped, unknown ops, packets, packets dropped, DL calls, copies
#define RT_SLOTS 4096
static uint32_t sRenderTex[RT_SLOTS]; // GXCopyTex destinations (open-addressing set; never decoded)
static uint32_t sNumRenderTex;

uint32_t gx_stat(int i) { return (i >= 0 && i < 8) ? sStats[i] : 0; }


static void q_raw(void);
static void gx_sync(void);
static void q_init(void);
// Breadcrumbs for the watchdog: last GX entry point, call count, parser activity.
volatile const char *gx_last_api = "-";
volatile uint32_t gx_api_calls, gx_in_flush, gx_flushes;
// Start-up tracing: logged, then a 30 ms busy wait so the line reaches the PC before a hang.
static void gx_trace(const char *fmt, ...)
{
   char b[200];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(b, sizeof(b), fmt, ap);
   va_end(ap);
   WHBLogPrintf("%s", b);
}
#define TRACE_N(n, ...) do { static int _c; if (_c < (n)) { _c++; gx_trace(__VA_ARGS__); } } while (0)
// Game side: hand the stream written so far to the GX worker (before any call that is queued).
#define FLUSH() do { gx_api_calls++; if (sMode == MODE_FIFO && port_wgp_ptr != sFifo) q_raw(); } while (0)
// Worker side: breadcrumb for the watchdog.
#define WK() (gx_last_api = __func__)
#define DIRTY() (sDirty = 1)

// GX data is big-endian like the CPU: plain (possibly unaligned) integer loads.
static inline uint16_t be16(const uint8_t *p) { uint16_t v; __builtin_memcpy(&v, p, 2); return v; }
static inline uint32_t be32(const uint8_t *p) { uint32_t v; __builtin_memcpy(&v, p, 4); return v; }
// Byte -> float tables (int-to-float conversion is slow on this CPU)
static float kU8[256], kS8[256], kN255[256];
static void tables_init(void)
{
   for (int i = 0; i < 256; i++) { kU8[i] = (float)i; kS8[i] = (float)(int8_t)i; kN255[i] = i / 255.0f; }
}
static inline float bef(const uint8_t *p)
{
   uint32_t u = be32(p);
   float f;
   memcpy(&f, &u, 4);
   return f;
}
static void color_from(float out[4], const uint8_t *rgba)
{
   for (int i = 0; i < 4; i++) out[i] = rgba[i] / 255.0f;
}

// ---------------------------------------------------------------------------------------
// Packets
// ---------------------------------------------------------------------------------------
static void packet_alloc(GxPacket *p)
{
   p->maxVerts = 96 * 1024;
   p->maxStates = 4096;
   p->maxCmds = 16384;
   p->verts = MEMAllocFromDefaultHeapEx(p->maxVerts * sizeof(GxVertex), 256);
   p->states = MEMAllocFromDefaultHeapEx(p->maxStates * sizeof(GxState), 64);
   p->cmds = MEMAllocFromDefaultHeapEx(p->maxCmds * sizeof(GxCmd), 64);
   if (!p->verts || !p->states || !p->cmds) OSFatal("Rayman port: out of memory for GX packets");
}

static void packet_begin(GxPacket *p)
{
   p->numVerts = p->numStates = p->numCmds = 0;
   p->dropped = 0;
   p->clearAfter = 0;
   sDirty = 1;
}

static void submit_packet(void)
{
   OSUninterruptibleSpinLock_Acquire(&sPkLock);
   int cur = (int)(sFill - sPk), next = -1;
   for (int i = 0; i < NPACKETS; i++) {
      if (sPkState[i] == PK_READY) { sPkState[i] = PK_FREE; sStats[5]++; } // render thread fell behind
   }
   sPkState[cur] = PK_READY;
   for (int i = 0; i < NPACKETS; i++) if (sPkState[i] == PK_FREE) { next = i; break; }
   if (next < 0) { next = cur; sStats[5]++; } // nothing free: drop this frame, refill the same packet
   sPkState[next] = PK_FILLING;
   OSUninterruptibleSpinLock_Release(&sPkLock);
   sStats[4]++;
   sFill = &sPk[next];
   packet_begin(sFill);
}

GxPacket *gx_acquire_packet(void)
{
   GxPacket *r = NULL;
   OSUninterruptibleSpinLock_Acquire(&sPkLock);
   for (int i = 0; i < NPACKETS; i++) {
      if (sPkState[i] == PK_READY) { sPkState[i] = PK_RENDERING; r = &sPk[i]; break; }
   }
   OSUninterruptibleSpinLock_Release(&sPkLock);
   return r;
}

void gx_release_packet(GxPacket *p)
{
   OSUninterruptibleSpinLock_Acquire(&sPkLock);
   sPkState[p - sPk] = PK_FREE;
   OSUninterruptibleSpinLock_Release(&sPkLock);
}

static GxCmd *new_cmd(uint32_t type)
{
   GxPacket *p = sFill;
   if (p->numCmds >= p->maxCmds) return NULL;
   GxCmd *c = &p->cmds[p->numCmds++];
   memset(c, 0, sizeof(*c));
   c->type = type;
   return c;
}

// ---------------------------------------------------------------------------------------
// Defaults (what GXInit sets up)
// ---------------------------------------------------------------------------------------
static void stage_inputs(int s, int a, int b, int c, int d, int aa, int ab, int ac, int ad)
{
   float *ci = sCur.stage[s * 7 + 0], *ai = sCur.stage[s * 7 + 1];
   ci[0] = a; ci[1] = b; ci[2] = c; ci[3] = d;
   ai[0] = aa; ai[1] = ab; ai[2] = ac; ai[3] = ad;
}

static void stage_ops_default(int s)
{
   float *co = sCur.stage[s * 7 + 2], *ao = sCur.stage[s * 7 + 3], *o = sCur.stage[s * 7 + 4];
   co[0] = ao[0] = 0; co[1] = ao[1] = 0; co[2] = ao[2] = 0; co[3] = ao[3] = 1;
   o[0] = o[1] = 0;
}

static void tev_op(int s, int mode)
{
   switch (mode) {
   case 0: stage_inputs(s, CC_ZERO, CC_TEXC, CC_RASC, CC_ZERO, CA_ZERO, CA_TEXA, CA_RASA, CA_ZERO); break; // MODULATE
   case 1: stage_inputs(s, CC_RASC, CC_TEXC, CC_TEXA, CC_ZERO, CA_ZERO, CA_ZERO, CA_ZERO, CA_RASA); break; // DECAL
   case 2: stage_inputs(s, CC_RASC, CC_ONE, CC_TEXC, CC_ZERO, CA_ZERO, CA_TEXA, CA_RASA, CA_ZERO); break;  // BLEND
   case 3: stage_inputs(s, CC_ZERO, CC_ZERO, CC_ZERO, CC_TEXC, CA_ZERO, CA_ZERO, CA_ZERO, CA_TEXA); break; // REPLACE
   default: // PASSCLR
      stage_inputs(s, CC_ZERO, CC_ZERO, CC_ZERO, s ? CC_CPREV : CC_RASC, CA_ZERO, CA_ZERO, CA_ZERO, s ? CA_APREV : CA_RASA);
      break;
   }
   stage_ops_default(s);
}

static void defaults(void)
{
   tables_init();
   memset(&G, 0, sizeof(G));
   memset(&sCur, 0, sizeof(sCur));
   for (int i = 0; i < 10; i++) {
      G.posMtx[i][0] = G.posMtx[i][5] = G.posMtx[i][10] = 1;
      G.texMtx[i][0] = G.texMtx[i][5] = G.texMtx[i][10] = 1;
   }
   for (int i = 0; i < 8; i++) G.texGen[i] = (TexGen){1, 4 + i, 60, 125, 0};
   for (int i = 0; i < 20; i++) G.postMtx[i][0] = G.postMtx[i][5] = G.postMtx[i][10] = 1;
   G.numChans = 1;
   G.numTexGens = 1;
   for (int i = 0; i < 2; i++)
      for (int k = 0; k < 4; k++) G.mat[i][k] = G.amb[i][k] = 1.0f;
   G.chan[0].matSrc = G.chan[1].matSrc = 1; // vertex colour
   for (int s = 0; s < GX_MAX_STAGES; s++) {
      tev_op(s, s ? 4 : 0);
      float *o = sCur.stage[s * 7 + 4], *t = sCur.stage[s * 7 + 5], *w = sCur.stage[s * 7 + 6];
      o[2] = 0x0C; o[3] = 0x1C;                                  // KCSEL_K0 / KASEL_K0_A
      t[0] = s == 0 ? 0 : -1; t[1] = s == 0 ? 0 : -1; t[2] = 0; t[3] = 0;
      w[0] = 0;
   }
   static const float swap[4][4] = {{0, 1, 2, 3}, {0, 0, 0, 3}, {1, 1, 1, 3}, {2, 2, 2, 3}};
   memcpy(sCur.swap, swap, sizeof(swap));
   sCur.misc[0][0] = 1;                           // one stage
   sCur.misc[0][1] = 7; sCur.misc[0][3] = 0;      // ALWAYS, AND, ALWAYS
   sCur.misc[1][0] = 7;
   for (int i = 0; i < 4; i++) sCur.konst[i][3] = 1.0f;
   sCur.colorUpdate = sCur.alphaUpdate = 1;
   sCur.zEnable = 1; sCur.zFunc = 3; sCur.zUpdate = 1;
   sCur.viewport[2] = 640; sCur.viewport[3] = 456; sCur.viewport[5] = 1;
   sCur.scissor[2] = 640; sCur.scissor[3] = 456;
   for (int i = 0; i < 4; i++) sCur.proj[i * 5] = 1;
   G.dispSrc[2] = 640; G.dispSrc[3] = 456;
   G.copyClear = 0x000000FF;
   G.copyClearZ = 0xFFFFFF;
}

void gx_core_init(void)
{
   OSInitSpinLock(&sPkLock);
   defaults();
   sFifo = MEMAllocFromDefaultHeapEx(FIFO_SIZE + 0x10000, 64);
   if (!sFifo) OSFatal("Rayman port: out of memory for the GX FIFO");
   for (int i = 0; i < NPACKETS; i++) packet_alloc(&sPk[i]);
   sFill = &sPk[0];
   sPkState[0] = PK_FILLING;
   packet_begin(sFill);
   port_wgp_ptr = sFifo;
   q_init();
   sMode = MODE_FIFO;
   WHBLogPrintf("[gx] FIFO capture at %p (trampolines %p), packets %u KiB each", sFifo, port_wgp_tramp,
                (unsigned)((sPk[0].maxVerts * sizeof(GxVertex)) >> 10));
}

// ---------------------------------------------------------------------------------------
// Vertex decoding
// ---------------------------------------------------------------------------------------
static const uint8_t kCompSize[5] = {1, 1, 2, 2, 4};
static const uint8_t kClrSize[6] = {2, 3, 4, 2, 3, 4};

static uint32_t attr_direct_size(int fmt, int a)
{
   const Vat *v = &G.vat[fmt][a];
   if (a == VA_POS) return (v->cnt ? 3 : 2) * kCompSize[v->type > 4 ? 4 : v->type];
   if (a == VA_NRM) return (G.nbt || v->cnt) ? 9 * kCompSize[v->type > 4 ? 4 : v->type] : 3 * kCompSize[v->type > 4 ? 4 : v->type];
   if (a == VA_CLR0 || a == VA_CLR1) return kClrSize[v->type > 5 ? 5 : v->type];
   return (v->cnt ? 2 : 1) * kCompSize[v->type > 4 ? 4 : v->type]; // texcoords
}

static uint32_t vertex_size(int fmt)
{
   uint32_t n = 0;
   for (int a = 0; a <= 20; a++) {
      uint8_t t = G.vcd[a];
      if (t == AT_NONE) continue;
      if (a < VA_POS) { n += 1; continue; } // matrix indices are always direct u8
      if (t == AT_INDEX8) n += 1;
      else if (t == AT_INDEX16) n += 2;
      else n += attr_direct_size(fmt, a);
   }
   return n;
}

static float comp(const uint8_t *p, int type, float scale)
{
   switch (type) {
   case CT_U8: return kU8[p[0]] * scale;
   case CT_S8: return kS8[p[0]] * scale;
   case CT_U16: return be16(p) * scale;
   case CT_S16: return (int16_t)be16(p) * scale;
   default: return bef(p);
   }
}

// Reads attribute `a` (direct or via its array) and returns a pointer to its components.
static __attribute__((unused)) const uint8_t *attr_src(int a, const uint8_t **pp)
{
   const uint8_t *p = *pp;
   switch (G.vcd[a]) {
   case AT_DIRECT: return p; // caller advances
   case AT_INDEX8: *pp = p + 1; return G.array[a] ? G.array[a] + (uint32_t)p[0] * G.stride[a] : NULL;
   case AT_INDEX16: *pp = p + 2; return G.array[a] ? G.array[a] + (uint32_t)be16(p) * G.stride[a] : NULL;
   }
   return NULL;
}

static void read_color(const uint8_t *s, int type, float out[4])
{
   uint32_t v;
   switch (type) {
   case CLR_RGB565: v = be16(s); out[0] = ((v >> 11) & 31) / 31.0f; out[1] = ((v >> 5) & 63) / 63.0f; out[2] = (v & 31) / 31.0f; out[3] = 1; break;
   case CLR_RGB8: case CLR_RGBX8: out[0] = kN255[s[0]]; out[1] = kN255[s[1]]; out[2] = kN255[s[2]]; out[3] = 1; break;
   case CLR_RGBA4: v = be16(s); out[0] = (v >> 12) / 15.0f; out[1] = ((v >> 8) & 15) / 15.0f; out[2] = ((v >> 4) & 15) / 15.0f; out[3] = (v & 15) / 15.0f; break;
   case CLR_RGBA6: v = (uint32_t)s[0] << 16 | s[1] << 8 | s[2];
      out[0] = (v >> 18) / 63.0f; out[1] = ((v >> 12) & 63) / 63.0f; out[2] = ((v >> 6) & 63) / 63.0f; out[3] = (v & 63) / 63.0f; break;
   default: out[0] = kN255[s[0]]; out[1] = kN255[s[1]]; out[2] = kN255[s[2]]; out[3] = kN255[s[3]]; break;
   }
}

static void mtx_apply(const float *m, const float v[4], float out[3], int rows)
{
   for (int r = 0; r < rows; r++) out[r] = m[r * 4] * v[0] + m[r * 4 + 1] * v[1] + m[r * 4 + 2] * v[2] + m[r * 4 + 3] * v[3];
}

static void texgen_general(GxVertex *o, const float pos[4], float tex[8][2], const int tmIdx[8])
{
   // texture coordinate generation
   for (uint32_t i = 0; i < GX_MAX_COORDS; i++) {
      float *tc = o->tc[i];
      tc[0] = tc[1] = 0; tc[2] = 1;
      if (i >= G.numTexGens) continue;
      const TexGen *tg = &G.texGen[i];
      float in[4] = {0, 0, 1, 1};
      if (tg->src >= 4 && tg->src <= 11) { in[0] = tex[tg->src - 4][0]; in[1] = tex[tg->src - 4][1]; }
      else if (tg->src == 0) { in[0] = pos[0]; in[1] = pos[1]; in[2] = pos[2]; }
      else if (tg->src == 19 || tg->src == 20) { in[0] = kN255[o->c0[0]]; in[1] = kN255[o->c0[1]]; }
      else continue;
      int mtx = tmIdx[i] >= 0 ? tmIdx[i] : tg->mtx;
      float r[3] = {in[0], in[1], 1.0f};
      if (tg->func <= 1 && mtx >= 30 && mtx < 60) {
         mtx_apply(G.texMtx[(mtx - 30) / 3], in, r, tg->func == 0 ? 3 : 2);
         if (tg->func == 1) r[2] = 1.0f;
      }
      // Revolution GX always applies the dual (post) transform: optional normalisation, then
      // a 3x4 post matrix (Bink scales its texel-space coordinates this way).
      if (tg->post != 125 && tg->post >= 64 && tg->post < 124) {
         if (tg->normalize) {
            float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
            if (l > 0) { r[0] /= l; r[1] /= l; r[2] /= l; }
         }
         float v[4] = {r[0], r[1], r[2], 1.0f};
         mtx_apply(G.postMtx[(tg->post - 64) / 3], v, r, 3);
      }
      tc[0] = r[0]; tc[1] = r[1]; tc[2] = r[2];
   }
}

// ---------------------------------------------------------------------------------------
// Fast vertex decoding: the vertex format is turned into a short plan once per primitive,
// so each vertex only walks the attributes that are present.
// ---------------------------------------------------------------------------------------
typedef struct {
   uint8_t attr, mode, type, cnt, csize;
   uint16_t dsize, off;      // off: where it is in the vertex (plan_fast)
   float scale;
   const uint8_t *array;
   uint32_t stride;
} Step;

typedef struct {
   int pnmtx;                // PNMTXIDX present
   int ntm, tm[8];           // texture-matrix index attributes present (texgen slots)
   int nsteps;
   Step st[12];
   int general;              // texgen needs the full path
   int ncoords;              // texgens to produce (<= GX_MAX_COORDS)
   int copySrc[GX_MAX_COORDS]; // fast path: texcoord = TEXn (n) or -1 = zero
   int chans;
   int cmode[2];             // 0 zero, 1 raw vertex RGBA8, 2 constant, 3 general (bytes)
   uint8_t cconst[2][4];
   // general: out = mat * (enable ? amb : 1), each from the vertex colour or a register
   uint8_t mVtx[2][4], mReg[2][4], en[2][4], aVtx[2][4], aReg[2][4];
   int rgba8[2];             // vertex colour attribute is RGBA8 (raw bytes)
   // gx_vertex_fast.h: steps of the colours and of each coordinate's source (-1: none), its matrix and rows
   int clr[2], tsrc[GX_MAX_COORDS], trows[GX_MAX_COORDS];
   const float *tmtx[GX_MAX_COORDS];
} Plan;

static inline uint8_t f2u8(float v)
{
   if (!(v > 0.0f)) return 0;
   if (v >= 1.0f) return 255;
   return (uint8_t)(int)(v * 255.0f + 0.5f);
}

// 112-byte vertex copy with 8-byte moves (lfd/stfd copy bits unchanged); the library
// memcpy is far slower and was most of the game core's time in busy scenes.
static inline void vcopy(GxVertex *restrict d, const GxVertex *restrict s)
{
   const double *a = (const double *)s;
   double *b = (double *)d;
   double t0 = a[0], t1 = a[1], t2 = a[2], t3 = a[3], t4 = a[4], t5 = a[5], t6 = a[6], t7 = a[7], t8 = a[8];
   __asm__ volatile("" ::: "memory");
   b[0] = t0; b[1] = t1; b[2] = t2; b[3] = t3; b[4] = t4; b[5] = t5; b[6] = t6; b[7] = t7; b[8] = t8;
}

static void plan_build(int fmt, Plan *pl)
{
   memset(pl, 0, sizeof(*pl));
   pl->pnmtx = G.vcd[VA_PNMTXIDX] != AT_NONE;
   for (int i = 0; i < 8; i++)
      if (G.vcd[VA_TEX0MTXIDX + i]) pl->tm[pl->ntm++] = i;
   for (int a = VA_POS; a <= 20; a++) {
      if (G.vcd[a] == AT_NONE) continue;
      Step *s = &pl->st[pl->nsteps++];
      const Vat *v = &G.vat[fmt][a];
      s->attr = (uint8_t)a;
      s->mode = G.vcd[a];
      s->type = v->type;
      s->cnt = v->cnt;
      s->csize = kCompSize[v->type > 4 ? 4 : v->type];
      s->dsize = (uint16_t)attr_direct_size(fmt, a);
      s->scale = 1.0f / (float)(1u << v->frac);
      s->array = G.array[a];
      s->stride = G.stride[a];
   }
   pl->ncoords = G.numTexGens < GX_MAX_COORDS ? (int)G.numTexGens : GX_MAX_COORDS;
   pl->chans = (int)G.numChans;
   for (int c = 0; c < 2; c++) {
      const ChanCtrl *cc = &G.chan[c * 2], *ac = &G.chan[c * 2 + 1];
      int attr = VA_CLR0 + c;
      int rgba8 = G.vcd[attr] != AT_NONE && G.vat[fmt][attr].type >= 5;
      if (c >= pl->chans) pl->cmode[c] = 0;
      else if (cc->matSrc && ac->matSrc && !cc->enable && !ac->enable && rgba8) pl->cmode[c] = 1;
      else if (!cc->matSrc && !ac->matSrc && !cc->enable && !ac->enable) {
         pl->cmode[c] = 2;
         for (int k = 0; k < 4; k++) pl->cconst[c][k] = f2u8(G.mat[c][k]);
      } else pl->cmode[c] = 3;
      pl->rgba8[c] = rgba8;
      for (int k = 0; k < 4; k++) {
         const ChanCtrl *ctl = k < 3 ? cc : ac;
         pl->mVtx[c][k] = ctl->matSrc; pl->mReg[c][k] = f2u8(G.mat[c][k]);
         pl->en[c][k] = ctl->enable;
         pl->aVtx[c][k] = ctl->ambSrc; pl->aReg[c][k] = f2u8(G.amb[c][k]);
      }
   }
   for (int i = 0; i < pl->ncoords; i++) {
      const TexGen *tg = &G.texGen[i];
      int idMtx = tg->mtx == 60 && (tg->post == 125 || tg->post < 64);
      int hasTmAttr = G.vcd[VA_TEX0MTXIDX + i] != AT_NONE;
      if (tg->func == 1 && tg->src >= 4 && tg->src <= 11 && idMtx && !hasTmAttr) pl->copySrc[i] = tg->src - 4;
      else pl->general = 1;
   }
}

volatile uint32_t gx_nan_verts;
#include "gx_vertex_fast.h"

static void decode_fast(const Plan *pl, const uint8_t **pp, GxVertex *o)
{
   const uint8_t *p = *pp;
   uint32_t pm = G.curPosMtx;
   int tmIdx[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
   if (pl->pnmtx) pm = *p++ / 3;
   for (int i = 0; i < pl->ntm; i++) tmIdx[pl->tm[i]] = *p++;
   float pos[4] = {0, 0, 0, 1}, clr[2][4] = {{1, 1, 1, 1}, {1, 1, 1, 1}}, tex[8][2] = {{0}};
   const uint8_t *raw[2] = {NULL, NULL};
   for (int k = 0; k < pl->nsteps; k++) {
      const Step *s = &pl->st[k];
      const uint8_t *src;
      if (s->mode == AT_DIRECT) { src = p; p += s->dsize; }
      else if (s->mode == AT_INDEX8) { src = s->array ? s->array + (uint32_t)p[0] * s->stride : NULL; p += 1; }
      else { src = s->array ? s->array + (uint32_t)be16(p) * s->stride : NULL; p += 2; }
      if (!src) continue;
      switch (s->attr) {
      case VA_POS:
         if (s->type == CT_F32) {
            pos[0] = bef(src); pos[1] = bef(src + 4);
            if (s->cnt) pos[2] = bef(src + 8);
         } else {
            pos[0] = comp(src, s->type, s->scale); pos[1] = comp(src + s->csize, s->type, s->scale);
            if (s->cnt) pos[2] = comp(src + 2 * s->csize, s->type, s->scale);
         }
         break;
      case VA_CLR0: case VA_CLR1:
         if (pl->rgba8[s->attr - VA_CLR0]) raw[s->attr - VA_CLR0] = src;
         else read_color(src, s->type, clr[s->attr - VA_CLR0]);
         break;
      case VA_NRM:
         break;
      default: {
         int t = s->attr - VA_TEX0;
         if (s->type == CT_F32) { tex[t][0] = bef(src); if (s->cnt) tex[t][1] = bef(src + 4); }
         else { tex[t][0] = comp(src, s->type, s->scale); if (s->cnt) tex[t][1] = comp(src + s->csize, s->type, s->scale); }
         break;
      }
      }
   }
   *pp = p;
   if (pm > 9) pm = 0;
   const float *m = G.posMtx[pm];
   o->pos[0] = m[0] * pos[0] + m[1] * pos[1] + m[2] * pos[2] + m[3];
   o->pos[1] = m[4] * pos[0] + m[5] * pos[1] + m[6] * pos[2] + m[7];
   o->pos[2] = m[8] * pos[0] + m[9] * pos[1] + m[10] * pos[2] + m[11];
   for (int c = 0; c < 2; c++) {
      uint8_t *out = c ? o->c1 : o->c0;
      switch (pl->cmode[c]) {
      case 0: out[0] = out[1] = out[2] = out[3] = 0; break;
      case 1:
         if (raw[c]) { out[0] = raw[c][0]; out[1] = raw[c][1]; out[2] = raw[c][2]; out[3] = raw[c][3]; }
         else out[0] = out[1] = out[2] = out[3] = 255;
         break;
      case 2: out[0] = pl->cconst[c][0]; out[1] = pl->cconst[c][1]; out[2] = pl->cconst[c][2]; out[3] = pl->cconst[c][3]; break;
      default: {
         uint8_t vb[4];
         if (raw[c]) { vb[0] = raw[c][0]; vb[1] = raw[c][1]; vb[2] = raw[c][2]; vb[3] = raw[c][3]; }
         else for (int k = 0; k < 4; k++) vb[k] = f2u8(clr[c][k]); // other formats (rare) or absent (white)
         for (int k = 0; k < 4; k++) {
            uint32_t m = pl->mVtx[c][k] ? vb[k] : pl->mReg[c][k];
            if (pl->en[c][k]) m = (m * (pl->aVtx[c][k] ? vb[k] : pl->aReg[c][k]) * 257u + 32768u) >> 16;
            out[k] = (uint8_t)m;
         }
      }
      }
   }
   if (!pl->general) {
      for (int i = 0; i < GX_MAX_COORDS; i++) {
         float *tc = o->tc[i];
         if (i < pl->ncoords) { tc[0] = tex[pl->copySrc[i]][0]; tc[1] = tex[pl->copySrc[i]][1]; }
         else { tc[0] = tc[1] = 0; }
         tc[2] = 1;
      }
      return;
   }
   texgen_general(o, pos, tex, tmIdx);
}


// ---------------------------------------------------------------------------------------
// Primitives -> triangle lists in the packet
// ---------------------------------------------------------------------------------------
// Copy of `size` bytes (multiple of 8, both 8-aligned) without the slow library memcpy.
static void copy8(void *restrict dst, const void *restrict src, uint32_t size)
{
   const double *a = (const double *)src;
   double *b = (double *)dst;
   uint32_t n = size / 8, i = 0;
   if (!((uintptr_t)dst & 31))
      for (uint32_t z = 0; z + 32 <= size; z += 32) __asm__ volatile("dcbz %0,%1" ::"b"(dst), "r"(z) : "memory");
   for (; i + 4 <= n; i += 4) {
      double t0 = a[i], t1 = a[i + 1], t2 = a[i + 2], t3 = a[i + 3];
      __asm__ volatile("" ::: "memory");
      b[i] = t0; b[i + 1] = t1; b[i + 2] = t2; b[i + 3] = t3;
   }
   for (; i < n; i++) { double t = a[i]; __asm__ volatile("" ::: "memory"); b[i] = t; }
}

static void push_state(void)
{
   GxPacket *pk = sFill;
   if (!sDirty && pk->numStates) return;
   // per-stage texture coordinate scale (manual scaling), applied in the shader
   for (int st = 0; st < GX_MAX_STAGES; st++) {
      float *t = sCur.stage[st * 7 + 5], *w = sCur.stage[st * 7 + 6];
      int slot = (int)(t[0] + (t[0] < 0 ? -0.5f : 0.5f)), tc = (int)(t[1] + (t[1] < 0 ? -0.5f : 0.5f));
      w[1] = w[2] = 1.0f;
      if (slot >= 0 && slot < GX_MAX_SLOTS && tc >= 0 && tc < 8 && sManual[tc].on && sCur.tex[slot].width && sCur.tex[slot].height) {
         w[1] = (float)sManual[tc].ss / sCur.tex[slot].width;
         w[2] = (float)sManual[tc].ts / sCur.tex[slot].height;
      }
   }
   if (pk->numStates >= pk->maxStates) return;
   copy8(&pk->states[pk->numStates++], &sCur, sizeof(sCur));
   sDirty = 0;
}

// ---------------------------------------------------------------------------------------
// Draw census: the first draw of every distinct state configuration is logged once, with
// its first decoded vertex, so invisible objects can be traced to their state.
// ---------------------------------------------------------------------------------------
static int sParseFromDL;
static int sCensus = -1;

static uint32_t fnv(uint32_t h, const void *p, uint32_t n)
{
   const uint8_t *b = p;
   for (uint32_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
   return h;
}

static void census(int fmt, const GxVertex *v)
{
   if (sCensus < 0) sCensus = port_cfg("census");
   if (!sCensus) return;
   static uint32_t seen[96];
   static int nseen;
   if (nseen >= 96) return;
   int ns = (int)sCur.misc[0][0];
   if (ns > GX_MAX_STAGES) ns = GX_MAX_STAGES;
   uint32_t h = 2166136261u;
   h = fnv(h, sCur.stage, (uint32_t)ns * 7 * 16);
   h = fnv(h, sCur.misc, sizeof(sCur.misc));
   h = fnv(h, &sCur.blendType, 10);
   h = fnv(h, G.chan, sizeof(G.chan));
   h = fnv(h, &G.numChans, 4);
   h = fnv(h, &G.numTexGens, 4);
   h = fnv(h, G.vcd, 21);
   h = fnv(h, &fmt, 4);
   h = fnv(h, &sParseFromDL, 4);
   for (int i = 0; i < nseen; i++) if (seen[i] == h) return;
   seen[nseen++] = h;
   const float *m = sCur.proj;
   float cx = m[0] * v->pos[0] + m[1] * v->pos[1] + m[2] * v->pos[2] + m[3];
   float cy = m[4] * v->pos[0] + m[5] * v->pos[1] + m[6] * v->pos[2] + m[7];
   float cz = m[8] * v->pos[0] + m[9] * v->pos[1] + m[10] * v->pos[2] + m[11];
   float cw = m[12] * v->pos[0] + m[13] * v->pos[1] + m[14] * v->pos[2] + m[15];
   char vcd[32];
   for (int a = 0; a < 21; a++) vcd[a] = (char)('0' + G.vcd[a]);
   vcd[21] = 0;
   WHBLogPrintf("[census] #%d %s fmt %d vcd %s | stages %d blend %u/%u/%u z %u/%u/%u upd %u/%u | acmp %.0f %.2f %.0f %.0f %.2f",
                nseen, sParseFromDL ? "DL" : "fifo", fmt, vcd, ns, sCur.blendType, sCur.blendSrc, sCur.blendDst, sCur.zEnable,
                sCur.zFunc, sCur.zUpdate, sCur.colorUpdate, sCur.alphaUpdate, sCur.misc[0][1], sCur.misc[0][2], sCur.misc[0][3],
                sCur.misc[1][0], sCur.misc[1][1]);
   WHBLogPrintf("[census]   chans %u c0 %u/%u/%u a0 %u/%u/%u mat0 %.2f %.2f %.2f %.2f amb0 %.2f %.2f %.2f %.2f | texgens %u tg0 %u/%u/%u tg1 %u/%u/%u",
                (unsigned)G.numChans, G.chan[0].enable, G.chan[0].ambSrc, G.chan[0].matSrc, G.chan[1].enable, G.chan[1].ambSrc,
                G.chan[1].matSrc, G.mat[0][0], G.mat[0][1], G.mat[0][2], G.mat[0][3], G.amb[0][0], G.amb[0][1], G.amb[0][2],
                G.amb[0][3], (unsigned)G.numTexGens, G.texGen[0].func, G.texGen[0].src, G.texGen[0].mtx, G.texGen[1].func,
                G.texGen[1].src, G.texGen[1].mtx);
   for (int s = 0; s < ns && s < 3; s++) {
      const float (*q)[4] = &sCur.stage[s * 7];
      WHBLogPrintf("[census]   st%d c %.0f %.0f %.0f %.0f op %.0f/%.0f/%.0f/%.0f a %.0f %.0f %.0f %.0f op %.0f/%.0f/%.0f/%.0f out %.0f/%.0f k %.0f/%.0f tex %.0f coord %.0f chan %.0f swap %.0f/%.0f",
                   s, q[0][0], q[0][1], q[0][2], q[0][3], q[2][0], q[2][1], q[2][2], q[2][3], q[1][0], q[1][1], q[1][2], q[1][3],
                   q[3][0], q[3][1], q[3][2], q[3][3], q[4][0], q[4][1], q[4][2], q[4][3], q[5][0], q[5][1], q[5][2], q[5][3],
                   q[6][0]);
   }
   const GxTexKey *t = &sCur.tex[0];
   WHBLogPrintf("[census]   v0 clip %.2f %.2f %.2f w %.2f | c0 %u %u %u %u c1 %u %u %u %u | tc0 %.2f %.2f %.2f | tex0 %08X %ux%u f%u | regs0 %.2f %.2f %.2f %.2f",
                cx, cy, cz, cw, v->c0[0], v->c0[1], v->c0[2], v->c0[3], v->c1[0], v->c1[1], v->c1[2], v->c1[3], v->tc[0][0],
                v->tc[0][1], v->tc[0][2], (unsigned)t->image, t->width, t->height, t->fmt, sCur.regs[0][0], sCur.regs[0][1],
                sCur.regs[0][2], sCur.regs[0][3]);
}

// Vertices and time by path (0 block by block, 1 one by one), for the profiler's report.
volatile uint32_t gx_path_verts[2], gx_path_prims[2];
volatile uint64_t gx_path_ticks[2];

static void draw_prim(int prim, int fmt, const uint8_t *data, uint32_t n)
{
   static Plan plan;
   OSTime t0 = OSGetSystemTime();
   plan_build(fmt, &plan);
   static int slowVerts = -1;
   if (slowVerts < 0) slowVerts = port_cfg("slowverts"); // as before 720p test 6
   const char *why = slowVerts ? "slowverts" : plan_fast(fmt, &plan);
   static int sTgLog;
   if (G.numTexGens >= 4 && sTgLog < 4) {
      sTgLog++;
      WHBLogPrintf("[texgen] %u gens, fmt %d, vcd tex %u %u %u %u mtxidx %u %u %u %u", (unsigned)G.numTexGens, fmt, G.vcd[VA_TEX0],
                   G.vcd[VA_TEX0 + 1], G.vcd[VA_TEX0 + 2], G.vcd[VA_TEX0 + 3], G.vcd[VA_TEX0MTXIDX], G.vcd[VA_TEX0MTXIDX + 1],
                   G.vcd[VA_TEX0MTXIDX + 2], G.vcd[VA_TEX0MTXIDX + 3]);
      for (int i = 0; i < 4; i++) {
         const TexGen *tg = &G.texGen[i];
         const float *m = tg->mtx >= 30 && tg->mtx < 60 ? G.texMtx[(tg->mtx - 30) / 3] : NULL;
         const float *q = tg->post >= 64 && tg->post < 124 ? G.postMtx[(tg->post - 64) / 3] : NULL;
         WHBLogPrintf("[texgen]  %d: func %u src %u mtx %u post %u norm %u | m %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f | p %.3f %.3f %.3f %.3f / %.3f %.3f %.3f %.3f",
                      i, tg->func, tg->src, tg->mtx, tg->post, tg->normalize, m ? m[0] : 0, m ? m[1] : 0, m ? m[2] : 0, m ? m[3] : 0,
                      m ? m[4] : 0, m ? m[5] : 0, m ? m[6] : 0, m ? m[7] : 0, q ? q[0] : 0, q ? q[1] : 0, q ? q[2] : 0, q ? q[3] : 0,
                      q ? q[4] : 0, q ? q[5] : 0, q ? q[6] : 0, q ? q[7] : 0);
      }
      for (int a = VA_TEX0; a < VA_TEX0 + 4; a++) {
         const Vat *v = &G.vat[fmt][a];
         if (G.vcd[a]) WHBLogPrintf("[texgen]  attr tex%d: type %u cnt %u frac %u", a - VA_TEX0, v->type, v->cnt, v->frac);
      }
   }
   TRACE_N(8, "[gx] prim %02X fmt %d n %u vsize %u data %p", prim, fmt, (unsigned)n, (unsigned)vertex_size(fmt), data);
   GxPacket *pk = sFill;
   uint32_t need;
   // Longer strips and fans go to the GPU as they are, a third of the vertices of a triangle list; short ones
   // stay lists, which join with their neighbours into one draw.
   int native = !slowVerts && n >= 12 && (prim == 0x98 || prim == 0xA0);
   switch (prim) {
   case 0x80: case 0x88: need = n / 4 * 4; break; // drawn as GX2 quads
   case 0x90: need = n / 3 * 3; break;
   case 0x98: case 0xA0: need = native ? n : n >= 3 ? (n - 2) * 3 : 0; break;
   default: return; // lines and points: not drawn yet
   }
   sStats[0]++;
   if (!need) return;
   uint8_t coordQ = 0; // the pixel shader divides only by these
   for (int i = 0; i < plan.ncoords; i++) {
      const TexGen *tg = &G.texGen[i];
      int own = G.vcd[VA_TEX0MTXIDX + i] != AT_NONE, post = tg->post != 125 && tg->post >= 64 && tg->post < 124;
      if (post || (tg->func == 0 && own)) coordQ |= (uint8_t)(1u << i);
      else if (tg->func == 0 && tg->mtx >= 30 && tg->mtx < 60) {
         const float *m = G.texMtx[(tg->mtx - 30) / 3];
         if (m[8] != 0 || m[9] != 0 || m[10] + m[11] != 1.0f || tg->src < 4 || tg->src > 11) coordQ |= (uint8_t)(1u << i);
      }
   }
   if (coordQ != sCur.coordQ) { sCur.coordQ = coordQ; DIRTY(); }
   push_state();
   if (pk->numVerts + need + 8 > pk->maxVerts || pk->numStates == 0) { pk->dropped++; sStats[2]++; return; }

   GxCmd *last = pk->numCmds ? &pk->cmds[pk->numCmds - 1] : NULL;
   uint32_t st = pk->numStates - 1;
   uint32_t mode = (prim == 0x80 || prim == 0x88) ? 19 /* GX2_PRIMITIVE_MODE_QUADS */ : 4 /* TRIANGLES */;
   if (native) mode = prim == 0x98 ? 6 /* TRIANGLE_STRIP */ : 5 /* TRIANGLE_FAN */;
   if (native || !last || last->type != GXCMD_DRAW || last->state != st || last->first + last->count != pk->numVerts || last->a[0] != mode) {
      last = new_cmd(GXCMD_DRAW);
      if (!last) { pk->dropped++; sStats[2]++; return; }
      last->state = st;
      last->first = pk->numVerts;
      last->a[0] = mode;
   }

   // Vertices are decoded straight into the packet; only shared corners are copied.
   GxVertex *out = pk->verts + pk->numVerts;
   GxVertex tmp[2];
   const GxVertex *p0 = NULL, *p1 = NULL; // previous corners (strip) / centre and last (fan)
   const uint8_t *p = data;
   uint32_t emitted = 0;
   // Output cache lines are claimed with dcbz just ahead of the writes, so stores into the
   // packet do not first read each line from memory. Only lines at or after the lowest
   // address still to be written are zeroed (earlier lines hold finished vertices).
   uint8_t *zEnd = (uint8_t *)(out + need), *z = (uint8_t *)(((uintptr_t)out + 31) & ~(uintptr_t)31);
   int blocks = !why && (native || (prim != 0x98 && prim != 0xA0));
   if (blocks) {
      uint32_t vs = vertex_size(fmt);
      for (uint32_t i = 0; i < need; i += FAST_BLOCK) {
         uint32_t k = need - i < FAST_BLOCK ? need - i : FAST_BLOCK;
         uint8_t *hi = (uint8_t *)(out + i + k);
         for (; z < hi && z + 32 <= zEnd; z += 32) __asm__ volatile("dcbz 0,%0" ::"r"(z) : "memory");
         fast_block(&plan, data + i * vs, vs, out + i, k);
      }
      if (sCensus) census(fmt, out);
      emitted = need;
   }
   for (uint32_t i = 0; i < n && !blocks; i++) {
      {
         uint8_t *lo = (uint8_t *)out, *hi = (uint8_t *)(out + 6);
         if (hi > zEnd) hi = zEnd;
         if (z < lo) z = (uint8_t *)(((uintptr_t)lo + 31) & ~(uintptr_t)31);
         for (; z + 32 <= hi; z += 32) __asm__ volatile("dcbz 0,%0" ::"r"(z) : "memory");
      }
      GxVertex *d;
      switch (prim) {
      case 0x80: case 0x88: d = out + (i & 3); break;
      case 0x90: d = out; break;
      default: d = native ? out : i < 2 ? &tmp[i] : out + 2; break;
      }
      decode_fast(&plan, &p, d);
      if (d->pos[0] != d->pos[0] || d->pos[1] != d->pos[1] || d->pos[2] != d->pos[2]) { // NaN: collapse (invisible)
         d->pos[0] = d->pos[1] = d->pos[2] = 0;
         gx_nan_verts++;
      }
      if (i == 0 && sCensus) census(fmt, d);
      if (native) { out++; emitted++; continue; }
      switch (prim) {
      case 0x80: case 0x88: // quads, as they are
         if ((i & 3) == 3) { out += 4; emitted += 4; }
         break;
      case 0x90:
         out++; emitted++;
         break;
      case 0x98: // strip
         if (i >= 2) {
            if (i & 1) { vcopy(out, p1); vcopy(out + 1, p0); } else { vcopy(out, p0); vcopy(out + 1, p1); }
            p0 = p1; p1 = out + 2; out += 3; emitted += 3;
         } else if (i == 0) p0 = d; else p1 = d;
         break;
      case 0xA0: // fan
         if (i >= 2) { vcopy(out, p0); vcopy(out + 1, p1); p1 = out + 2; out += 3; emitted += 3; }
         else if (i == 0) p0 = d; else p1 = d;
         break;
      }
   }
   if (prim == 0x80 || prim == 0x88) { /* an incomplete last quad leaves nothing behind */ }
   if (prim == 0x90) emitted -= emitted % 3;
   pk->numVerts += emitted;
   last->count += emitted;
   sStats[1] += n;
   gx_path_prims[!blocks]++;
   gx_path_verts[!blocks] += n;
   gx_path_ticks[!blocks] += (uint64_t)(OSGetSystemTime() - t0);
   // Each way of storing vertices once, so the log says what the game uses.
   static uint32_t seen[24];
   static int nseen;
   if (nseen < 24 && n >= 12) {
      uint32_t h = fnv(fnv(2166136261u, G.vcd, 21), &prim, 4) ^ (uint32_t)(uintptr_t)why;
      for (int k = 0; k < plan.nsteps; k++) h = (h ^ plan.st[k].type) * 16777619u;
      int k = 0;
      while (k < nseen && seen[k] != h) k++;
      if (k == nseen) {
         seen[nseen++] = h;
         char f[96];
         int c = 0;
         for (int j = 0; j < plan.nsteps && c < 80; j++)
            c += snprintf(f + c, sizeof(f) - (size_t)c, " %u:%u/%u", plan.st[j].attr, plan.st[j].mode, plan.st[j].type);
         WHBLogPrintf("[verts] prim %02X, %u vertices, attr:mode/type%s, pnmtx %d, %d coordinates, colours %d %d: %s", prim, (unsigned)n, f, plan.pnmtx,
                      plan.ncoords, plan.cmode[0], plan.cmode[1], why ? why : blocks ? "in blocks" : "short strip");
      }
   }
}

// Parses GX commands in [p, end). Returns where it stopped (an incomplete primitive).
static const uint8_t *parse(const uint8_t *p, const uint8_t *end)
{
   while (p < end) {
      uint8_t op = *p;
      if (op & 0x80) {
         if (end - p < 3) return p;
         uint32_t n = be16(p + 1), vs = vertex_size(op & 7);
         if ((uint32_t)(end - p - 3) < n * vs) return p;
         draw_prim(op & 0xF8, op & 7, p + 3, n);
         p += 3 + n * vs;
         continue;
      }
      switch (op) {
      case 0x00: case 0x48: p += 1; break;          // NOP, invalidate vertex cache
      case 0x08: p += 6; break;                     // CP register
      case 0x10: if (end - p < 5) return p; p += 5 + 4 * ((be32(p + 1) >> 16) + 1); break; // XF registers
      case 0x20: case 0x28: case 0x30: case 0x38: p += 5; break; // indexed XF loads
      case 0x40: p += 9; break;                     // call display list (game uses GXCallDisplayList)
      case 0x61: p += 5; break;                     // BP register
      default:
         if (!sStats[3]++) WHBLogPrintf("[gx] unknown FIFO command %02X - rest of the batch skipped", op);
         return end;
      }
   }
   return end;
}

// ---------------------------------------------------------------------------------------
// GX worker: the game thread only records. The stream it writes and every GX call that
// changes state are put, in order, into a ring; a worker thread on CPU0 replays them
// (decodes primitives, builds packets), like the Wii's GPU consuming its FIFO in parallel.
// Completion signals (draw sync tokens, breakpoints) are queued too, so the game sees a
// frame as done only once the worker has decoded it. "gxinline" in port.cfg replays on
// the game thread instead (the old behaviour).
// ---------------------------------------------------------------------------------------
#define QSIZE (16u << 20)
enum { QR_RAW = 1, QR_CALL = 2, QR_WRAP = 3 };
typedef struct { uint32_t type, size, len; void (*fn)(const void *); } QRec; // 16 bytes, then payload
static uint8_t *sQ;
static volatile uint32_t sQHead, sQTail; // byte offsets: producer, consumer
static int sInline;
static uint8_t *sWFifo;                 // worker: stream bytes not decoded yet (a split primitive)
static uint32_t sWLen;
static OSThread sWorker __attribute__((aligned(16)));
static uint32_t sQWaits;

static inline void q_barrier(void) { __asm__ volatile("sync" ::: "memory"); }

static void q_process(void);

// Producers: the game's threads, all on CPU1, and the game's breakpoint callback, which runs
// from an alarm (interrupt context on the same core) and queues GXEnableBreakPt. One entry is
// written from q_reserve to q_commit with interrupts off, which on one core is all it takes: two
// entries never share the same place in the ring. Cemu runs alarm callbacks in a thread of its own on
// any core: q_init tests for that, and then a lock between the cores is taken as well (sQCross).
//
// A frame has some 13,000 GX calls, nearly all of them small state. sQNew is where the producer
// is; the worker only sees sQHead. State waits for the next q_publish, which costs a sync: when a
// primitive, a copy, a signal or a sync follows, or after QBATCH bytes. Everything the game can
// wait for publishes at once, so nobody waits for an entry the worker cannot see.
#define QBATCH 4096
static uint32_t sQNew;
static int sQDepth, sQIrq, sQCross = 1;
static OSThread *volatile sQOwner; // only with sQCross
static uint32_t sQfCheck = 256; // every so many of the calls left out are checked, 0: leave nothing out
volatile uint32_t gx_q_records, gx_q_publishes, gx_q_offcore;
static void q_offcore(void)
{
   uint32_t *sp = __builtin_frame_address(0), ra[6] = {0};
   for (int i = 0; i < 6 && sp && sp[0]; i++) { sp = (uint32_t *)sp[0]; ra[i] = sp[1]; }
   const char *n = OSGetThreadName(OSGetCurrentThread());
   WHBLogPrintf("[gx] ALERT: GX called on CPU%u by %s: %08X %08X %08X %08X %08X %08X", (unsigned)OSGetCoreId(), n ? n : "(no name)", ra[0], ra[1], ra[2],
                ra[3], ra[4], ra[5]);
}
static inline void q_lock(void)
{
   int was = OSDisableInterrupts();
   if (sQCross) {
      OSThread *me = OSGetCurrentThread();
      if (sQOwner == me) { sQDepth++; return; }
      while (!__sync_bool_compare_and_swap(&sQOwner, NULL, me)) {}
      sQDepth = 1;
      sQIrq = was;
      return;
   }
   if (sQDepth++) return;
   sQIrq = was;
   if (OSGetCoreId() != 1 && gx_q_offcore++ < 4) q_offcore();
}
static inline void q_unlock(void)
{
   if (--sQDepth) return;
   int was = sQIrq;
   if (sQCross) { q_barrier(); sQOwner = NULL; q_barrier(); }
   OSRestoreInterrupts(was);
}
// With the queue locked.
static inline void q_publish(void)
{
   if (sQHead == sQNew) return;
   q_barrier();
   sQHead = sQNew;
   gx_q_publishes++;
}

// Producer: room for `need` bytes (header included, multiple of 16) at the head.
// Returns with the queue locked; q_commit unlocks.
static uint8_t *q_reserve(uint32_t need)
{
   q_lock();
   for (;;) {
      uint32_t h = sQNew, t = sQTail;
      if (h >= t ? QSIZE - h >= need + sizeof(QRec) : t - h > need) {
         // whole new cache lines: no need to read them from memory first. The 16 bytes past the
         // entry that the last line can hold are free as well (both tests leave room for them).
         for (uint32_t a = (h + 31) & ~31u; a < h + need; a += 32) __asm__ volatile("dcbz 0,%0" :: "r"(sQ + a) : "memory");
         return sQ + h;
      }
      if (h >= t && t > need) { // wrap to the start
         QRec *w = (QRec *)(sQ + h);
         w->type = QR_WRAP; w->size = 0;
         sQNew = 0;
         q_publish();
         continue;
      }
      q_publish();
      if (sInline) { q_process(); continue; }
      sQWaits++;
      // full: wait for the worker with the lock released (nothing written yet)
      int depth = sQDepth;
      sQDepth = 1;
      q_unlock();
      OSSleepTicks(OSMicrosecondsToTicks(50));
      q_lock();
      sQDepth = depth;
   }
}

static inline void q_commit(uint32_t need, int now)
{
   sQNew += need;
   gx_q_records++;
   if (now || sInline || sQNew - sQHead >= QBATCH) q_publish();
   q_unlock();
   if (sInline) q_process();
}

static void q_flush(void) { q_lock(); q_publish(); q_unlock(); }

static uint8_t sShVcd[VA_MAX]; // the vertex description as the game set it
static int sShNbt;
static struct { uint8_t vcd[VA_MAX]; uint8_t nbt; } sSentVcd; // as the worker has it
static void R_Vcd(const void *p)
{
   const __typeof__(sSentVcd) *v = p;
   memcpy(G.vcd, v->vcd, sizeof(G.vcd));
   G.nbt = v->nbt;
}
static void *q_call(void (*fn)(const void *), uint32_t argSize);
// Before anything with vertices in it, with the queue locked.
static void vcd_send(void)
{
   if (sSentVcd.nbt == (sShNbt != 0) && !memcmp(sSentVcd.vcd, sShVcd, sizeof(sShVcd))) return;
   memcpy(sSentVcd.vcd, sShVcd, sizeof(sShVcd));
   sSentVcd.nbt = sShNbt != 0;
   void *q = q_call(R_Vcd, sizeof(sSentVcd));
   memcpy(q, &sSentVcd, sizeof(sSentVcd));
   q_commit((sizeof(QRec) + sizeof(sSentVcd) + 15) & ~15u, 0);
}

static void q_raw(void)
{
   q_lock(); // the stream length must not change under us (an interrupt may flush too)
   uint32_t len = (uint32_t)(port_wgp_ptr - sFifo);
   if (!len) { q_unlock(); return; }
   vcd_send();
   uint32_t need = (sizeof(QRec) + len + 15) & ~15u;
   QRec *r = (QRec *)q_reserve(need);
   r->type = QR_RAW; r->size = need; r->len = len; r->fn = NULL;
   memcpy(r + 1, sFifo, len);
   port_wgp_ptr = sFifo;
   q_commit(need, 1);
   q_unlock();
}

static uint32_t sCallNeed;
static void *q_call(void (*fn)(const void *), uint32_t argSize)
{
   uint32_t need = (sizeof(QRec) + argSize + 15) & ~15u;
   QRec *r = (QRec *)q_reserve(need);
   r->type = QR_CALL; r->size = need; r->len = argSize; r->fn = fn;
   sCallNeed = need;
   return r + 1;
}
#define Q_DONE() q_commit(sCallNeed, 0)     // state: seen with what follows
#define Q_DONE_NOW() q_commit(sCallNeed, 1) // the worker sees it (and all before it) at once

// Waits until the worker has replayed everything queued so far.
static void gx_sync(void)
{
   FLUSH();
   q_flush();
   while (sQTail != sQHead) {
      if (sInline) q_process();
      else OSSleepTicks(OSMicrosecondsToTicks(50));
   }
}

// Worker: decodes queued stream bytes (a primitive split across two chunks waits for the rest).
static void w_raw(const uint8_t *data, uint32_t len)
{
   static int noDecode = -1;
   if (noDecode < 0) noDecode = port_cfg("nodecode");
   gx_in_flush = 1;
   gx_flushes++;
   if (noDecode) { gx_in_flush = 0; return; }
   const uint8_t *buf = data, *end = data + len;
   if (sWLen) { // continue a split primitive
      if (sWLen + len > FIFO_SIZE) sWLen = 0; // should not happen: resynchronise
      memcpy(sWFifo + sWLen, data, len);
      sWLen += len;
      buf = sWFifo; end = sWFifo + sWLen;
   }
   const uint8_t *stop = parse(buf, end);
   uint32_t rest = (uint32_t)(end - stop);
   if (rest && rest <= FIFO_SIZE) memmove(sWFifo, stop, rest);
   sWLen = rest <= FIFO_SIZE ? rest : 0;
   gx_in_flush = 0;
}

static void q_process(void)
{
   while (sQTail != sQHead) {
      q_barrier();
      QRec *r = (QRec *)(sQ + sQTail);
      if (r->type == QR_WRAP) { q_barrier(); sQTail = 0; continue; }
      if (r->type == QR_RAW) w_raw((const uint8_t *)(r + 1), r->len);
      else if (r->type == QR_CALL) r->fn(r + 1);
      uint32_t next = sQTail + r->size;
      q_barrier();
      sQTail = next;
   }
}

extern volatile uint64_t gx_worker_ticks;
static int worker_main(int argc, const char **argv)
{
   for (;;) {
      if (sQTail == sQHead) { OSSleepTicks(OSMicrosecondsToTicks(50)); continue; }
      OSTime t0 = OSGetSystemTime();
      q_process();
      gx_worker_ticks += (uint64_t)(OSGetSystemTime() - t0);
   }
   return 0;
}

uint32_t gx_queue_waits(void) { return sQWaits; }
volatile uint64_t gx_worker_ticks;

// What the pieces of the queue cost on this console (a millisecond or two at start-up).
static void q_bench(void)
{
   enum { N = 2000 };
   static uint8_t area[N * 32] __attribute__((aligned(64)));
   static volatile uint32_t word;
   OSTime t[6];
   t[0] = OSGetSystemTime();
   for (int i = 0; i < N; i++) { int e = OSDisableInterrupts(); OSRestoreInterrupts(e); }
   t[1] = OSGetSystemTime();
   for (int i = 0; i < N; i++) { word = i; q_barrier(); }
   t[2] = OSGetSystemTime();
   DCFlushRange(area, sizeof(area));
   t[3] = OSGetSystemTime();
   for (int i = 0; i < N; i++) { *(volatile uint32_t *)(area + i * 32) = i; q_barrier(); }
   t[4] = OSGetSystemTime();
   for (int i = 0; i < N; i++) { __asm__ volatile("dcbz 0,%0" :: "r"(area + i * 32) : "memory"); *(volatile uint32_t *)(area + i * 32) = i; }
   t[5] = OSGetSystemTime();
   #define NS(a, b) (unsigned)(OSTicksToMicroseconds(t[b] - t[a]) * 1000 / N)
   WHBLogPrintf("[gx] cost in ns: interrupts off and on %u, sync %u, new line and sync %u, new line without reading it %u", NS(0, 1), NS(1, 2),
                NS(3, 4), NS(4, 5));
   #undef NS
   WHBLogPrintf("[gx] OSRestoreInterrupts %p, OSDisableInterrupts %p, OSSleepTicks %p", OSRestoreInterrupts, OSDisableInterrupts, OSSleepTicks);
}

// Does an alarm's callback run on the core that set it (the console: in a system thread of that
// core, which cannot come in between while interrupts are off), or on any (Cemu)?
static volatile uint32_t sTestCore, sTestCount;
static void test_alarm(OSAlarm *alarm, OSContext *ctx)
{
   sTestCore = OSGetCoreId();
   q_barrier();
   sTestCount++;
}
static void q_test_alarms(void)
{
   static OSAlarm alarm;
   int same = 0, runs = 0;
   OSCreateAlarm(&alarm);
   for (; runs < 12; runs++) {
      uint32_t count = sTestCount;
      OSTime t0 = OSGetSystemTime();
      OSSetAlarm(&alarm, OSMicrosecondsToTicks(300), test_alarm);
      while (sTestCount == count && OSGetSystemTime() - t0 < OSMillisecondsToTicks(20)) {}
      if (sTestCount != count && sTestCore == OSGetCoreId()) same++;
   }
   OSCancelAlarm(&alarm);
   sQCross = !(same == runs && OSGetCoreId() == 1);
   WHBLogPrintf("[gx] alarms run on this core (CPU%u) %d of %d times: %s", (unsigned)OSGetCoreId(), same, runs,
                sQCross ? "queue with a lock between cores" : "queue without a lock");
}

static void q_init(void)
{
   q_bench();
   q_test_alarms();
   sQfCheck = port_cfg("gxall") ? 0 : port_cfg("gxcheck") ? 1 : 256;
   sQ = MEMAllocFromDefaultHeapEx(QSIZE, 64);
   sWFifo = MEMAllocFromDefaultHeapEx(FIFO_SIZE + 0x10000, 64);
   if (!sQ || !sWFifo) OSFatal("Rayman port: out of memory for the GX queue");
   sInline = port_cfg("gxinline");
   if (sInline) { WHBLogPrintf("[gx] replaying GX on the game thread (gxinline)"); return; }
   static uint8_t stack[0x20000] __attribute__((aligned(16)));
   OSCreateThread(&sWorker, (OSThreadEntryPointFn)worker_main, 0, NULL, stack + sizeof(stack), sizeof(stack), 10,
                  OS_THREAD_ATTRIB_AFFINITY_CPU0);
   OSSetThreadName(&sWorker, "Rayman GX worker");
   OSResumeThread(&sWorker);
   WHBLogPrintf("[gx] GX worker started on CPU0");
}

// ---------------------------------------------------------------------------------------
// Game-side shadows for the getters (answered without waiting for the worker)
// ---------------------------------------------------------------------------------------
static float sShProjv[7], sShVp[6];
static uint32_t sShCull;
static void sh_vcd(uint32_t attr, uint32_t type)
{
   if (attr == VA_NBT) { sShVcd[VA_NRM] = (uint8_t)type; sShNbt = type != AT_NONE; }
   else if (attr < VA_MAX) { sShVcd[attr] = (uint8_t)type; if (attr == VA_NRM) sShNbt = 0; }
}
static void sh_proj(const float *mtx, uint32_t type)
{
   float *v = sShProjv;
   v[0] = (float)type;
   v[1] = mtx[0]; v[3] = mtx[5]; v[5] = mtx[10]; v[6] = mtx[11];
   if (type == 0) { v[2] = mtx[2]; v[4] = mtx[6]; } else { v[2] = mtx[3]; v[4] = mtx[7]; }
}
static void sh_vp(float l, float t, float w, float h, float n, float f)
{
   sShVp[0] = l; sShVp[1] = t; sShVp[2] = w; sShVp[3] = h; sShVp[4] = n; sShVp[5] = f;
}

// ---------------------------------------------------------------------------------------
// GX API - FIFO, display lists, synchronisation
// ---------------------------------------------------------------------------------------
void wii_GXBegin(uint32_t prim, uint32_t fmt, uint16_t n)
{
   FLUSH();
   TRACE_N(8, "[gx] GXBegin %02X fmt %u n %u at %p (mode %d)", (unsigned)prim, (unsigned)fmt, (unsigned)n, port_wgp_ptr, sMode);
   uint8_t *p = port_wgp_ptr;
   while (((uint32_t)p + 3) & 3) *p++ = 0; // GX NOPs so the vertex data starts word-aligned
   p[0] = (uint8_t)(prim | (fmt & 7));
   p[1] = (uint8_t)(n >> 8);
   p[2] = (uint8_t)n;
   port_wgp_ptr = p + 3;
}

void wii_GXBeginDisplayList(void *list, uint32_t size)
{
   FLUSH();
   TRACE_N(8, "[gx] GXBeginDisplayList %p size %u", list, (unsigned)size);
   sSaved = port_wgp_ptr;
   sDlStart = list;
   port_wgp_ptr = list;
   sMode = MODE_DL;
}

uint32_t wii_GXEndDisplayList(void)
{
   TRACE_N(8, "[gx] GXEndDisplayList at %p (start %p)", port_wgp_ptr, sDlStart);
   uint8_t *p = port_wgp_ptr;
   while ((uint32_t)(p - sDlStart) & 31) *p++ = 0;
   uint32_t n = (uint32_t)(p - sDlStart);
   port_wgp_ptr = sSaved;
   sMode = MODE_FIFO;
   return n;
}

static void w_GXCallDisplayList(const void *list, uint32_t nbytes)
{
   WK();
   TRACE_N(8, "[gx] GXCallDisplayList %p %u bytes", list, (unsigned)nbytes);
   sStats[6]++;
   sParseFromDL = 1;
   parse(list, (const uint8_t *)list + nbytes);
   sParseFromDL = 0;
}

void *wii_GXRedirectWriteGatherPipe(void *ptr)
{
   FLUSH();
   TRACE_N(8, "[gx] GXRedirectWriteGatherPipe %p (stream was %p)", ptr, port_wgp_ptr);
   sSaved = port_wgp_ptr;
   port_wgp_ptr = ptr;
   sMode = MODE_REDIRECT;
   return wii_gx_wgp_window;
}

void wii_GXRestoreWriteGatherPipe(void)
{
   TRACE_N(8, "[gx] GXRestoreWriteGatherPipe: wrote %p, back to %p", port_wgp_ptr, sSaved);
   port_wgp_ptr = sSaved;
   sMode = MODE_FIFO;
}

void wii_GXFlush(void) { FLUSH(); q_flush(); }
void wii_GXDrawDone(void) { FLUSH(); gx_sync(); }
void wii_GXSetDrawDone(void) { FLUSH(); q_flush(); }
void wii_GXPixModeSync(void) { FLUSH(); }
void wii_GXInvalidateVtxCache(void) {}
void wii_GXInvalidateTexAll(void) {}

// ---------------------------------------------------------------------------------------
// Vertex formats and arrays
// ---------------------------------------------------------------------------------------

typedef struct { uint32_t attr, type; } VtxDesc;


static void w_GXSetVtxAttrFmt(uint32_t fmt, uint32_t attr, uint32_t cnt, uint32_t type, uint8_t frac)
{
   WK();
   if (fmt > 7) return;
   if (attr == VA_NBT) { attr = VA_NRM; cnt = 1; }
   if (attr >= VA_MAX) return;
   G.vat[fmt][attr] = (Vat){(uint8_t)cnt, (uint8_t)type, frac};
}

static void w_GXSetArray(uint32_t attr, const void *base, uint8_t stride)
{
   WK();
   if (attr == VA_NBT) attr = VA_NRM;
   if (attr < VA_MAX) { G.array[attr] = base; G.stride[attr] = stride; }
}

// ---------------------------------------------------------------------------------------
// Transforms
// ---------------------------------------------------------------------------------------
static void w_GXLoadPosMtxImm(const float *m, uint32_t id)
{
   WK();
   if (id / 3 < 10) memcpy(G.posMtx[id / 3], m, 12 * sizeof(float));
}

static void w_GXSetCurrentMtx(uint32_t id) { WK(); G.curPosMtx = id / 3; }

static void w_GXLoadTexMtxImm(const float *m, uint32_t id, uint32_t type)
{
   WK();
   if (id >= 64 && id < 124) { // post-transform matrix (always 3x4)
      memcpy(G.postMtx[(id - 64) / 3], m, 12 * sizeof(float));
      return;
   }
   if (id < 30 || id >= 60) return;
   int i = (id - 30) / 3;
   memset(G.texMtx[i], 0, sizeof(G.texMtx[i]));
   memcpy(G.texMtx[i], m, (type == 1 ? 8 : 12) * sizeof(float));
   if (type == 1) G.texMtx[i][10] = 1;
   G.texMtxType[i] = (uint8_t)type;
}

static void w_GXSetTexCoordGen2(uint32_t dst, uint32_t func, uint32_t src, uint32_t mtx, int normalize, uint32_t post)
{
   WK();
   if (dst < 8) G.texGen[dst] = (TexGen){(uint8_t)func, (uint8_t)src, (uint8_t)mtx, (uint8_t)post, (uint8_t)(normalize != 0)};
}

static void w_GXSetNumTexGens(uint8_t n) { WK(); G.numTexGens = n; }
// Manual scaling: the hardware uses s * ss texels instead of normalising by the texture size
// (Bink's YUV planes share coordinates across differently sized textures).
static void w_GXSetTexCoordScaleManually(uint32_t coord, int enable, uint16_t ss, uint16_t ts)
{
   WK();
   if (coord < 8) { sManual[coord].on = enable != 0; sManual[coord].ss = ss; sManual[coord].ts = ts; DIRTY(); }
}
void wii_GXSetTexCoordCylWrap(uint32_t coord, int s, int t) { FLUSH(); }

static void proj_from_params(void)
{
   float *m = sCur.proj, *v = G.projv;
   memset(m, 0, 16 * sizeof(float));
   m[0] = v[1]; m[5] = v[3]; m[10] = v[5]; m[11] = v[6];
   if (v[0] == 0) { m[2] = v[2]; m[6] = v[4]; m[14] = -1; } // perspective
   else { m[3] = v[2]; m[7] = v[4]; m[15] = 1; }             // orthographic
}

static void w_GXSetProjection(const float *mtx, uint32_t type)
{
   WK();
   float *v = G.projv;
   v[0] = (float)type;
   v[1] = mtx[0]; v[3] = mtx[5]; v[5] = mtx[10]; v[6] = mtx[11];
   if (type == 0) { v[2] = mtx[2]; v[4] = mtx[6]; } else { v[2] = mtx[3]; v[4] = mtx[7]; }
   proj_from_params();
   DIRTY();
}

static void w_GXSetProjectionv(const float *p) { WK(); memcpy(G.projv, p, 7 * sizeof(float)); proj_from_params(); DIRTY(); }

static void w_GXSetViewport(float l, float t, float w, float h, float n, float f)
{
   WK();
   float *v = sCur.viewport;
   v[0] = l; v[1] = t; v[2] = w; v[3] = h; v[4] = n; v[5] = f;
   DIRTY();
}

static void w_GXSetScissor(uint32_t l, uint32_t t, uint32_t w, uint32_t h)
{
   WK();
   sCur.scissor[0] = (int32_t)l; sCur.scissor[1] = (int32_t)t; sCur.scissor[2] = (int32_t)w; sCur.scissor[3] = (int32_t)h;
   DIRTY();
}

// ---------------------------------------------------------------------------------------
// Colour channels
// ---------------------------------------------------------------------------------------
static void w_GXSetNumChans(uint8_t n) { WK(); G.numChans = n; }

static void w_GXSetChanCtrl(uint32_t chan, int enable, uint32_t ambSrc, uint32_t matSrc, uint32_t lights, uint32_t diff, uint32_t attn)
{
   WK();
   ChanCtrl c = {(uint8_t)(enable != 0), (uint8_t)ambSrc, (uint8_t)matSrc};
   if (chan < 4) G.chan[chan] = c;
   else if (chan == 4 || chan == 5) G.chan[(chan - 4) * 2] = G.chan[(chan - 4) * 2 + 1] = c;
}

static void chan_color(float dst[2][4], uint32_t chan, const uint8_t *c)
{
   float f[4];
   color_from(f, c);
   switch (chan) {
   case 0: memcpy(dst[0], f, 12); break;
   case 1: dst[0][3] = f[3]; break;
   case 2: memcpy(dst[1], f, 12); break;
   case 3: dst[1][3] = f[3]; break;
   case 4: memcpy(dst[0], f, 16); break;
   case 5: memcpy(dst[1], f, 16); break;
   }
}

static void w_GXSetChanMatColor(uint32_t chan, const uint8_t *c) { WK(); chan_color(G.mat, chan, c); }
static void w_GXSetChanAmbColor(uint32_t chan, const uint8_t *c) { WK(); chan_color(G.amb, chan, c); }

// ---------------------------------------------------------------------------------------
// TEV
// ---------------------------------------------------------------------------------------
#define STAGE_OK(s) ((s) < GX_MAX_STAGES)
static void w_GXSetNumTevStages(uint8_t n) { WK(); sCur.misc[0][0] = n; DIRTY(); }
static void w_GXSetTevOp(uint32_t s, uint32_t mode) { WK(); if (STAGE_OK(s)) { tev_op(s, mode); DIRTY(); } }

static void w_GXSetTevColorIn(uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
   WK();
   if (!STAGE_OK(s)) return;
   float *ci = sCur.stage[s * 7 + 0];
   ci[0] = a; ci[1] = b; ci[2] = c; ci[3] = d;
   DIRTY();
}

static void w_GXSetTevAlphaIn(uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
   WK();
   if (!STAGE_OK(s)) return;
   float *ai = sCur.stage[s * 7 + 1];
   ai[0] = a; ai[1] = b; ai[2] = c; ai[3] = d;
   DIRTY();
}

static void w_GXSetTevColorOp(uint32_t s, uint32_t op, uint32_t bias, uint32_t scale, int clamp, uint32_t out)
{
   WK();
   if (!STAGE_OK(s)) return;
   float *o = sCur.stage[s * 7 + 2];
   o[0] = op; o[1] = bias; o[2] = scale; o[3] = clamp ? 1 : 0;
   sCur.stage[s * 7 + 4][0] = out;
   DIRTY();
}

static void w_GXSetTevAlphaOp(uint32_t s, uint32_t op, uint32_t bias, uint32_t scale, int clamp, uint32_t out)
{
   WK();
   if (!STAGE_OK(s)) return;
   float *o = sCur.stage[s * 7 + 3];
   o[0] = op; o[1] = bias; o[2] = scale; o[3] = clamp ? 1 : 0;
   sCur.stage[s * 7 + 4][1] = out;
   DIRTY();
}

static void w_GXSetTevColor(uint32_t id, const uint8_t *c) { WK(); if (id < 4) { color_from(sCur.regs[id], c); DIRTY(); } }
static void w_GXSetTevColorS10(uint32_t id, const int16_t *c)
{
   WK();
   if (id >= 4) return;
   for (int i = 0; i < 4; i++) sCur.regs[id][i] = c[i] / 255.0f;
   DIRTY();
}
static void w_GXSetTevKColor(uint32_t id, const uint8_t *c) { WK(); if (id < 4) { color_from(sCur.konst[id], c); DIRTY(); } }
static void w_GXSetTevKColorSel(uint32_t s, uint32_t sel) { WK(); if (STAGE_OK(s)) { sCur.stage[s * 7 + 4][2] = sel; DIRTY(); } }
static void w_GXSetTevKAlphaSel(uint32_t s, uint32_t sel) { WK(); if (STAGE_OK(s)) { sCur.stage[s * 7 + 4][3] = sel; DIRTY(); } }

static void w_GXSetTevOrder(uint32_t s, uint32_t coord, uint32_t map, uint32_t chan)
{
   WK();
   if (!STAGE_OK(s)) return;
   float *t = sCur.stage[s * 7 + 5];
   int slot = (map == 0xFF || (map & 0x100)) ? -1 : (int)(map & 7);
   int tc = coord == 0xFF ? -1 : (int)coord;
   if (tc >= GX_MAX_COORDS) tc = 0;
   t[0] = (float)slot;
   t[1] = (float)tc;
   t[2] = chan == 4 ? 0 : chan == 5 ? 1 : 2; // COLOR0A0, COLOR1A1, otherwise zero
   DIRTY();
}

static void w_GXSetTevSwapMode(uint32_t s, uint32_t ras, uint32_t tex)
{
   WK();
   if (!STAGE_OK(s)) return;
   sCur.stage[s * 7 + 5][3] = ras & 3;
   sCur.stage[s * 7 + 6][0] = tex & 3;
   DIRTY();
}

static void w_GXSetTevSwapModeTable(uint32_t table, uint32_t r, uint32_t g, uint32_t b, uint32_t a)
{
   WK();
   if (table >= 4) return;
   float *t = sCur.swap[table];
   t[0] = r; t[1] = g; t[2] = b; t[3] = a;
   DIRTY();
}

static void w_GXSetTevIndirect(uint32_t s, uint32_t ind, uint32_t fmt, uint32_t bias, uint32_t mtx, uint32_t ws, uint32_t wt,
                          int addPrev, int utcLod, uint32_t alphaSel)
{
   WK();
   if (s >= GX_MAX_STAGES) return;
   sCur.indStage[s] = (uint8_t)(ind & 3); sCur.indFmt[s] = (uint8_t)(fmt & 3); sCur.indBias[s] = (uint8_t)(bias & 7);
   sCur.indMtx[s] = (uint8_t)(mtx & 15); sCur.indWrapS[s] = (uint8_t)(ws & 7); sCur.indWrapT[s] = (uint8_t)(wt & 7);
   sCur.indAddPrev[s] = addPrev != 0;
   static int n;
   if (n++ < 8) WHBLogPrintf("[ind] tev %u: ind %u fmt %u bias %u mtx %u wrap %u/%u add %d", (unsigned)s, (unsigned)ind, (unsigned)fmt,
                             (unsigned)bias, (unsigned)mtx, (unsigned)ws, (unsigned)wt, addPrev);
   DIRTY();
}
static void w_GXSetTevDirect(uint32_t s) { w_GXSetTevIndirect(s, 0, 0, 0, 0, 0, 0, 0, 0, 0); }
static void w_GXSetNumIndStages(uint8_t n) { WK(); sCur.numInd = n & 7; DIRTY(); }
static void w_GXSetIndTexOrder(uint32_t s, uint32_t coord, uint32_t map)
{
   WK();
   if (s >= 4) return;
   sCur.indCoord[s] = (uint8_t)(coord & 7); sCur.indMap[s] = (uint8_t)(map & 7);
   DIRTY();
}
static void w_GXSetIndTexMtx(uint32_t id, const float *m, int8_t scale)
{
   WK();
   uint32_t i = id >= 1 && id <= 3 ? id - 1 : 9; // only the static matrices
   if (i < 3) {
      for (int k = 0; k < 6; k++) sCur.indM[i][k] = m[k];
      sCur.indScale[i] = scale;
      static int n;
      if (n++ < 4) WHBLogPrintf("[ind] mtx %u: %.4f %.4f %.4f / %.4f %.4f %.4f scale %d", (unsigned)id, m[0], m[1], m[2], m[3], m[4], m[5], scale);
   }
   DIRTY();
}

static void w_GXSetAlphaCompare(uint32_t c0, uint8_t r0, uint32_t op, uint32_t c1, uint8_t r1)
{
   WK();
   sCur.misc[0][1] = c0; sCur.misc[0][2] = r0 / 255.0f; sCur.misc[0][3] = op;
   sCur.misc[1][0] = c1; sCur.misc[1][1] = r1 / 255.0f;
   DIRTY();
}

// ---------------------------------------------------------------------------------------
// Pixel engine
// ---------------------------------------------------------------------------------------
static void w_GXSetBlendMode(uint32_t type, uint32_t src, uint32_t dst, uint32_t op)
{
   WK();
   sCur.blendType = (uint8_t)type; sCur.blendSrc = (uint8_t)src; sCur.blendDst = (uint8_t)dst; sCur.logicOp = (uint8_t)op;
   DIRTY();
}
static void w_GXSetColorUpdate(int on) { WK(); sCur.colorUpdate = on != 0; DIRTY(); }
static void w_GXSetAlphaUpdate(int on) { WK(); sCur.alphaUpdate = on != 0; DIRTY(); }
static void w_GXSetZMode(int enable, uint32_t func, int update)
{
   WK();
   sCur.zEnable = enable != 0; sCur.zFunc = (uint8_t)func; sCur.zUpdate = update != 0;
   DIRTY();
}
static void w_GXSetCullMode(uint32_t mode) { WK(); sCur.cull = (uint8_t)mode; DIRTY(); }
void wii_GXSetZCompLoc(int before) { FLUSH(); }
void wii_GXSetZTexture(uint32_t op, uint32_t fmt, uint32_t bias) { FLUSH(); }
void wii_GXSetFog(uint32_t type, float a, float b, float n, float f, const uint8_t *color) { FLUSH(); }
void wii_GXPokeBlendMode(uint32_t type, uint32_t src, uint32_t dst, uint32_t op) {}

// ---------------------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------------------
// GXTexObj (0x20 bytes, opaque to the game): GxTexKey + user data.
typedef struct {
   GxTexKey key;
   void *userData;
   uint32_t fmt;             // 0x14, see wii_GXGetTexObjFmt
   uint32_t pad[2];
} TexObj;

void wii_GXInitTexObj(TexObj *o, void *image, uint16_t w, uint16_t h, uint32_t fmt, uint32_t ws, uint32_t wt, int mip)
{
   memset(o, 0, sizeof(*o));
   o->key.image = (uint32_t)image;
   o->key.width = w;
   o->key.height = h;
   o->key.fmt = (uint8_t)fmt;
   o->fmt = fmt;
   o->key.wrapS = (uint8_t)ws;
   o->key.wrapT = (uint8_t)wt;
   o->key.mipmap = mip != 0;
   o->key.minFilt = o->key.magFilt = 1; // linear
}

void wii_GXInitTexObjLOD(TexObj *o, uint32_t minF, uint32_t magF, float minLod, float maxLod, float bias, int biasClamp,
                         int edgeLod, uint32_t aniso)
{
   o->key.minFilt = (uint8_t)minF;
   o->key.magFilt = (uint8_t)magF;
}

void wii_GXInitTexObjWrapMode(TexObj *o, uint32_t s, uint32_t t) { o->key.wrapS = (uint8_t)s; o->key.wrapT = (uint8_t)t; }
void wii_GXInitTexObjUserData(TexObj *o, void *ud) { o->userData = ud; }
void *wii_GXGetTexObjData(const TexObj *o) { return (void *)o->key.image; }
// The Wii's linker merged identical functions: "return the word at 0x14" is also how the game reads its own
// "resume" request (GameManager::updatePauseMode) and a sound chunk's type. So the word has to be there.
_Static_assert(__builtin_offsetof(TexObj, userData) == 0x10 && __builtin_offsetof(TexObj, fmt) == 0x14, "TexObj layout");
uint32_t wii_GXGetTexObjFmt(const TexObj *o) { return o->fmt; }

static void w_GXLoadTexObj(const TexObj *o, uint32_t map)
{
   WK();
   if (map < GX_MAX_SLOTS) { sCur.tex[map] = o->key; DIRTY(); }
}

uint32_t wii_GXGetTexBufferSize(uint16_t w, uint16_t h, uint32_t fmt, int mip, uint8_t maxLod)
{
   if (!mip) return gx_tex_buffer_size(w, h, fmt);
   uint32_t n = 0;
   for (uint32_t l = 0; l < maxLod && (w || h); l++) {
      n += gx_tex_buffer_size(w ? w : 1, h ? h : 1, fmt);
      w >>= 1; h >>= 1;
   }
   return n;
}

int gx_is_render_texture(uint32_t addr)
{
   if (!addr) return 0;
   for (uint32_t i = (addr >> 5) & (RT_SLOTS - 1), n = 0; n < RT_SLOTS; i = (i + 1) & (RT_SLOTS - 1), n++) {
      if (sRenderTex[i] == addr) return 1;
      if (!sRenderTex[i]) return 0;
   }
   return 0;
}

// ---------------------------------------------------------------------------------------
// EFB copies
// ---------------------------------------------------------------------------------------
static void w_GXSetCopyClear(const uint8_t *rgba, uint32_t z)
{
   G.copyClear = (uint32_t)rgba[0] << 24 | rgba[1] << 16 | rgba[2] << 8 | rgba[3];
   G.copyClearZ = z;
}

static void w_GXSetDispCopySrc(uint16_t l, uint16_t t, uint16_t w, uint16_t h)
{
   G.dispSrc[0] = l; G.dispSrc[1] = t; G.dispSrc[2] = w; G.dispSrc[3] = h;
}

static void w_GXSetTexCopySrc(uint16_t l, uint16_t t, uint16_t w, uint16_t h)
{
   G.texSrc[0] = l; G.texSrc[1] = t; G.texSrc[2] = w; G.texSrc[3] = h;
}

static void w_GXSetTexCopyDst(uint16_t w, uint16_t h, uint32_t fmt, int mip)
{
   G.texDst[0] = w; G.texDst[1] = h; G.texDstFmt = (uint8_t)fmt;
}

static void w_GXCopyTex(void *dest, int clear)
{
   WK();
   sStats[7]++;
   if (dest && !gx_is_render_texture((uint32_t)dest) && sNumRenderTex < RT_SLOTS / 2) {
      uint32_t i = ((uint32_t)dest >> 5) & (RT_SLOTS - 1);
      while (sRenderTex[i]) i = (i + 1) & (RT_SLOTS - 1);
      sRenderTex[i] = (uint32_t)dest;
      sNumRenderTex++;
   }
   GxCmd *c = new_cmd(GXCMD_COPYTEX);
   if (!c) return;
   c->a[0] = (uint32_t)G.texSrc[0] << 16 | G.texSrc[1];
   c->a[1] = (uint32_t)G.texSrc[2] << 16 | G.texSrc[3];
   c->a[2] = (uint32_t)dest;
   c->a[3] = (uint32_t)G.texDst[0] << 16 | G.texDst[1];
   c->a[4] = clear != 0;
   c->a[5] = G.copyClear;
   c->a[6] = G.copyClearZ;
   c->a[7] = G.texDstFmt;
}

static volatile uint32_t sCopyDisp;
uint32_t port_gx_copy_disp(void) { return sCopyDisp; }
uint32_t port_gx_copy_clear(void) { return G.copyClear; }

static void w_GXCopyDisp(void *dest, int clear)
{
   WK();
   sCopyDisp++;
   GxPacket *p = sFill;
   memcpy(p->dispSrc, G.dispSrc, sizeof(p->dispSrc));
   p->black = port_vi_black();
   p->frame = sCopyDisp;
   p->clearAfter = clear != 0;
   p->clearColor = G.copyClear;
   p->clearZ = G.copyClearZ;
   submit_packet();
}

// One-line GX status for the watchdog.
int gx_describe(char *buf, int size)
{
   extern uint8_t *volatile port_wgp_ptr;
   static const char *modes[3] = {"fifo", "dl", "redirect"};
   extern volatile const char *gx_render_step;
   extern volatile uint32_t gx_nan_verts;
   return snprintf(buf, size, "gx: nan verts %u, render %s, last %s, %u calls, %u flushes%s, mode %s, stream %d bytes, prims %u, pkts %u",
                   (unsigned)gx_nan_verts, (const char *)gx_render_step, (const char *)gx_last_api, (unsigned)gx_api_calls, (unsigned)gx_flushes, gx_in_flush ? " (IN FLUSH)" : "",
                   modes[sMode < 3 ? sMode : 0], sMode == MODE_FIFO ? (int)(port_wgp_ptr - sFifo) : -1,
                   (unsigned)sStats[0], (unsigned)sStats[4]);
}

// ---------------------------------------------------------------------------------------
// Game-side GX entry points: queue the call for the worker (generated, see the commit)
// ---------------------------------------------------------------------------------------
// State the worker already has is not sent again: the game sets everything anew for every drawing.
// Each call keeps the arguments it sent last, per stage, slot or matrix (sF_...); equal ones end
// there. A call that changes the same state as another one makes that one forget (QF_FORGET).
// The worker's state changes through these calls only, so what was sent last is what it has. One
// in 256 of the calls left out is sent all the same, to be checked: it must change nothing. If it
// does, that is reported and nothing is left out any more. "gxall" in port.cfg: never leave out;
// "gxcheck": check every one.
#define QF_NONE 0xffffffffu
typedef struct { uint32_t fmt; uint32_t attr; uint32_t cnt; uint32_t type; uint8_t frac; } A_GXSetVtxAttrFmt;
typedef struct { uint32_t attr; const void * base; uint8_t stride; } A_GXSetArray;
typedef struct { float m[12]; uint32_t id; } A_GXLoadPosMtxImm;
typedef struct { uint32_t id; } A_GXSetCurrentMtx;
typedef struct { float m[12]; uint32_t id; uint32_t type; } A_GXLoadTexMtxImm;
typedef struct { uint32_t dst; uint32_t func; uint32_t src; uint32_t mtx; int normalize; uint32_t post; } A_GXSetTexCoordGen2;
typedef struct { uint8_t n; } A_GXSetNumTexGens;
typedef struct { uint32_t coord; int enable; uint16_t ss; uint16_t ts; } A_GXSetTexCoordScaleManually;
typedef struct { float mtx[16]; uint32_t type; } A_GXSetProjection;
typedef struct { float p[7]; } A_GXSetProjectionv;
typedef struct { float l; float t; float w; float h; float n; float f; } A_GXSetViewport;
typedef struct { uint32_t l; uint32_t t; uint32_t w; uint32_t h; } A_GXSetScissor;
typedef struct { uint8_t n; } A_GXSetNumChans;
typedef struct { uint32_t chan; int enable; uint32_t ambSrc; uint32_t matSrc; uint32_t lights; uint32_t diff; uint32_t attn; } A_GXSetChanCtrl;
typedef struct { uint32_t chan; uint8_t c[4]; } A_GXSetChanMatColor;
typedef struct { uint32_t chan; uint8_t c[4]; } A_GXSetChanAmbColor;
typedef struct { uint8_t n; } A_GXSetNumTevStages;
typedef struct { uint32_t s; uint32_t mode; } A_GXSetTevOp;
typedef struct { uint32_t s; uint32_t a; uint32_t b; uint32_t c; uint32_t d; } A_GXSetTevColorIn;
typedef struct { uint32_t s; uint32_t a; uint32_t b; uint32_t c; uint32_t d; } A_GXSetTevAlphaIn;
typedef struct { uint32_t s; uint32_t op; uint32_t bias; uint32_t scale; int clamp; uint32_t out; } A_GXSetTevColorOp;
typedef struct { uint32_t s; uint32_t op; uint32_t bias; uint32_t scale; int clamp; uint32_t out; } A_GXSetTevAlphaOp;
typedef struct { uint32_t id; uint8_t c[4]; } A_GXSetTevColor;
typedef struct { uint32_t id; int16_t c[4]; } A_GXSetTevColorS10;
typedef struct { uint32_t id; uint8_t c[4]; } A_GXSetTevKColor;
typedef struct { uint32_t s; uint32_t sel; } A_GXSetTevKColorSel;
typedef struct { uint32_t s; uint32_t sel; } A_GXSetTevKAlphaSel;
typedef struct { uint32_t s; uint32_t coord; uint32_t map; uint32_t chan; } A_GXSetTevOrder;
typedef struct { uint32_t s; uint32_t ras; uint32_t tex; } A_GXSetTevSwapMode;
typedef struct { uint32_t table; uint32_t r; uint32_t g; uint32_t b; uint32_t a; } A_GXSetTevSwapModeTable;
typedef struct { uint32_t s; uint32_t ind; uint32_t fmt; uint32_t bias; uint32_t mtx; uint32_t ws; uint32_t wt; int addPrev; int utcLod; uint32_t alphaSel; } A_GXSetTevIndirect;
typedef struct { uint32_t s; } A_GXSetTevDirect;
typedef struct { uint8_t n; } A_GXSetNumIndStages;
typedef struct { uint32_t s; uint32_t coord; uint32_t map; } A_GXSetIndTexOrder;
typedef struct { uint32_t id; float m[6]; int8_t scale; } A_GXSetIndTexMtx;
typedef struct { uint32_t c0; uint8_t r0; uint32_t op; uint32_t c1; uint8_t r1; } A_GXSetAlphaCompare;
typedef struct { uint32_t type; uint32_t src; uint32_t dst; uint32_t op; } A_GXSetBlendMode;
typedef struct { int on; } A_GXSetColorUpdate;
typedef struct { int on; } A_GXSetAlphaUpdate;
typedef struct { int enable; uint32_t func; int update; } A_GXSetZMode;
typedef struct { uint32_t mode; } A_GXSetCullMode;
static struct { uint32_t valid; A_GXSetVtxAttrFmt a; } sF_GXSetVtxAttrFmt[8 * VA_MAX];
static struct { uint32_t valid; A_GXSetArray a; } sF_GXSetArray[VA_MAX];
static struct { uint32_t valid; A_GXLoadPosMtxImm a; } sF_GXLoadPosMtxImm[10];
static struct { uint32_t valid; A_GXSetCurrentMtx a; } sF_GXSetCurrentMtx[1];
static struct { uint32_t valid; A_GXLoadTexMtxImm a; } sF_GXLoadTexMtxImm[42];
static struct { uint32_t valid; A_GXSetTexCoordGen2 a; } sF_GXSetTexCoordGen2[8];
static struct { uint32_t valid; A_GXSetNumTexGens a; } sF_GXSetNumTexGens[1];
static struct { uint32_t valid; A_GXSetTexCoordScaleManually a; } sF_GXSetTexCoordScaleManually[8];
static struct { uint32_t valid; A_GXSetProjection a; } sF_GXSetProjection[1];
static struct { uint32_t valid; A_GXSetProjectionv a; } sF_GXSetProjectionv[1];
static struct { uint32_t valid; A_GXSetViewport a; } sF_GXSetViewport[1];
static struct { uint32_t valid; A_GXSetScissor a; } sF_GXSetScissor[1];
static struct { uint32_t valid; A_GXSetNumChans a; } sF_GXSetNumChans[1];
static struct { uint32_t valid; A_GXSetChanCtrl a; } sF_GXSetChanCtrl[6];
static struct { uint32_t valid; A_GXSetChanMatColor a; } sF_GXSetChanMatColor[6];
static struct { uint32_t valid; A_GXSetChanAmbColor a; } sF_GXSetChanAmbColor[6];
static struct { uint32_t valid; A_GXSetNumTevStages a; } sF_GXSetNumTevStages[1];
static struct { uint32_t valid; A_GXSetTevOp a; } sF_GXSetTevOp[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevColorIn a; } sF_GXSetTevColorIn[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevAlphaIn a; } sF_GXSetTevAlphaIn[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevColorOp a; } sF_GXSetTevColorOp[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevAlphaOp a; } sF_GXSetTevAlphaOp[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevColor a; } sF_GXSetTevColor[4];
static struct { uint32_t valid; A_GXSetTevColorS10 a; } sF_GXSetTevColorS10[4];
static struct { uint32_t valid; A_GXSetTevKColor a; } sF_GXSetTevKColor[4];
static struct { uint32_t valid; A_GXSetTevKColorSel a; } sF_GXSetTevKColorSel[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevKAlphaSel a; } sF_GXSetTevKAlphaSel[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevOrder a; } sF_GXSetTevOrder[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevSwapMode a; } sF_GXSetTevSwapMode[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevSwapModeTable a; } sF_GXSetTevSwapModeTable[4];
static struct { uint32_t valid; A_GXSetTevIndirect a; } sF_GXSetTevIndirect[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetTevDirect a; } sF_GXSetTevDirect[GX_MAX_STAGES];
static struct { uint32_t valid; A_GXSetNumIndStages a; } sF_GXSetNumIndStages[1];
static struct { uint32_t valid; A_GXSetIndTexOrder a; } sF_GXSetIndTexOrder[4];
static struct { uint32_t valid; A_GXSetIndTexMtx a; } sF_GXSetIndTexMtx[4];
static struct { uint32_t valid; A_GXSetAlphaCompare a; } sF_GXSetAlphaCompare[1];
static struct { uint32_t valid; A_GXSetBlendMode a; } sF_GXSetBlendMode[1];
static struct { uint32_t valid; A_GXSetColorUpdate a; } sF_GXSetColorUpdate[1];
static struct { uint32_t valid; A_GXSetAlphaUpdate a; } sF_GXSetAlphaUpdate[1];
static struct { uint32_t valid; A_GXSetZMode a; } sF_GXSetZMode[1];
static struct { uint32_t valid; A_GXSetCullMode a; } sF_GXSetCullMode[1];
volatile uint32_t gx_q_skipped, gx_q_checked, gx_q_wrong;
static inline int qf_same(const void *a, const void *b, uint32_t size)
{
   if (size & 3) return !memcmp(a, b, size);
   const uint32_t *x = a, *y = b;
   for (uint32_t i = 0; i < size / 4; i++) if (x[i] != y[i]) return 0;
   return 1;
}
static void q_put(void (*fn)(const void *), const void *args, uint32_t size)
{
   FLUSH();
   void *q = q_call(fn, size);
   memcpy(q, args, size);
   Q_DONE();
}
typedef struct { void (*fn)(const void *); uint32_t args[20]; } A_Check;
static void R_Check(const void *p)
{
   const A_Check *c = p;
   static __typeof__(G) g;
   static GxState cur;
   static uint8_t manual[sizeof(sManual)];
   int dirty = sDirty;
   memcpy(&g, &G, sizeof(g)); memcpy(&cur, &sCur, sizeof(cur)); memcpy(manual, sManual, sizeof(manual));
   c->fn(c->args);
   gx_q_checked++;
   if (!memcmp(&g, &G, sizeof(g)) && !memcmp(&cur, &sCur, sizeof(cur)) && !memcmp(manual, sManual, sizeof(manual))) { sDirty = dirty; return; }
   sQfCheck = 0;
   if (gx_q_wrong++ < 8) WHBLogPrintf("[gx] ALERT: a call left out was needed (%s) - sending everything from now on", (const char *)gx_last_api);
}
static void __attribute__((noinline)) qf_check(void (*fn)(const void *), const void *args, uint32_t size)
{
   A_Check c;
   if (!sQfCheck || size > sizeof(c.args)) return;
   memset(&c, 0, sizeof(c));
   c.fn = fn;
   memcpy(c.args, args, size);
   q_put(R_Check, &c, sizeof(c));
}
#define QF_ARGS(name) A_##name a_, *q_ = &a_; memset(&a_, 0, sizeof(a_))
#define QF_SAME(name, slot, slots) \
   uint32_t i_ = (slot); \
   if (i_ < (slots)) { \
      if (sF_##name[i_].valid && sQfCheck && qf_same(&sF_##name[i_].a, &a_, sizeof(a_))) { \
         if (++gx_q_skipped % sQfCheck == 0) qf_check(R_##name, &a_, sizeof(a_)); \
         return; \
      } \
      sF_##name[i_].a = a_; sF_##name[i_].valid = 1; \
   }
#define QF_FORGET(name, slot) (sF_##name[slot].valid = 0)
// channel 4 is 0 and 1 together, 5 is 2 and 3
#define QF_CHANNELS(name, chan) do { \
      if ((chan) < 4) QF_FORGET(name, 4 + (chan) / 2); \
      else if ((chan) < 6) { QF_FORGET(name, ((chan) - 4) * 2); QF_FORGET(name, ((chan) - 4) * 2 + 1); } } while (0)
#define QF_QUEUE(name) q_put(R_##name, &a_, sizeof(a_))

// The vertex description goes along with the drawing that uses it (vcd_send), if it changed: the
// game clears it and sets it again, to the same, before every one.
void wii_GXSetVtxDesc(uint32_t attr, uint32_t type) { FLUSH(); sh_vcd(attr, type); }
void wii_GXClearVtxDesc(void) { FLUSH(); memset(sShVcd, 0, sizeof(sShVcd)); sShNbt = 0; }
void wii_GXSetVtxDescv(const VtxDesc *l) { FLUSH(); for (; l->attr != VA_NULL; l++) sh_vcd(l->attr, l->type); }
static void R_GXSetVtxAttrFmt(const void *p) { const A_GXSetVtxAttrFmt *q_ = p; (void)q_; w_GXSetVtxAttrFmt(q_->fmt, q_->attr, q_->cnt, q_->type, q_->frac); }
void wii_GXSetVtxAttrFmt(uint32_t fmt, uint32_t attr, uint32_t cnt, uint32_t type, uint8_t frac)
{
   QF_ARGS(GXSetVtxAttrFmt);
   q_->fmt = fmt; q_->attr = attr; q_->cnt = cnt; q_->type = type; q_->frac = frac;
   QF_SAME(GXSetVtxAttrFmt, attr < VA_MAX && attr != VA_NBT && fmt < 8 ? fmt * VA_MAX + attr : QF_NONE, 8 * VA_MAX);
   if (attr == VA_NBT && fmt < 8) QF_FORGET(GXSetVtxAttrFmt, fmt * VA_MAX + VA_NRM);
   QF_QUEUE(GXSetVtxAttrFmt);
}
static void R_GXSetArray(const void *p) { const A_GXSetArray *q_ = p; (void)q_; w_GXSetArray(q_->attr, q_->base, q_->stride); }
void wii_GXSetArray(uint32_t attr, const void * base, uint8_t stride)
{
   QF_ARGS(GXSetArray);
   q_->attr = attr; q_->base = base; q_->stride = stride;
   QF_SAME(GXSetArray, attr == VA_NBT ? QF_NONE : attr, VA_MAX);
   if (attr == VA_NBT) QF_FORGET(GXSetArray, VA_NRM);
   QF_QUEUE(GXSetArray);
}
static void R_GXLoadPosMtxImm(const void *p) { const A_GXLoadPosMtxImm *q_ = p; (void)q_; w_GXLoadPosMtxImm(q_->m, q_->id); }
void wii_GXLoadPosMtxImm(const float *m, uint32_t id)
{
   QF_ARGS(GXLoadPosMtxImm);
   memcpy(q_->m, m, sizeof(q_->m)); q_->id = id;
   QF_SAME(GXLoadPosMtxImm, id / 3, 10);
   QF_QUEUE(GXLoadPosMtxImm);
}
static void R_GXSetCurrentMtx(const void *p) { const A_GXSetCurrentMtx *q_ = p; (void)q_; w_GXSetCurrentMtx(q_->id); }
void wii_GXSetCurrentMtx(uint32_t id)
{
   QF_ARGS(GXSetCurrentMtx);
   q_->id = id;
   QF_SAME(GXSetCurrentMtx, 0, 1);
   QF_QUEUE(GXSetCurrentMtx);
}
static void R_GXLoadTexMtxImm(const void *p) { const A_GXLoadTexMtxImm *q_ = p; (void)q_; w_GXLoadTexMtxImm(q_->m, q_->id, q_->type); }
void wii_GXLoadTexMtxImm(const float *m, uint32_t id, uint32_t type)
{
   QF_ARGS(GXLoadTexMtxImm);
   memcpy(q_->m, m, (type == 1 ? 8 : 12) * sizeof(float)); q_->id = id; q_->type = type;
   QF_SAME(GXLoadTexMtxImm, id >= 64 && id < 124 ? (id - 64) / 3 + 10 : id >= 30 && id < 60 ? (id - 30) / 3 : QF_NONE, 42);
   QF_QUEUE(GXLoadTexMtxImm);
}
static void R_GXSetTexCoordGen2(const void *p) { const A_GXSetTexCoordGen2 *q_ = p; (void)q_; w_GXSetTexCoordGen2(q_->dst, q_->func, q_->src, q_->mtx, q_->normalize, q_->post); }
void wii_GXSetTexCoordGen2(uint32_t dst, uint32_t func, uint32_t src, uint32_t mtx, int normalize, uint32_t post)
{
   QF_ARGS(GXSetTexCoordGen2);
   q_->dst = dst; q_->func = func; q_->src = src; q_->mtx = mtx; q_->normalize = normalize; q_->post = post;
   QF_SAME(GXSetTexCoordGen2, dst, 8);
   QF_QUEUE(GXSetTexCoordGen2);
}
static void R_GXSetNumTexGens(const void *p) { const A_GXSetNumTexGens *q_ = p; (void)q_; w_GXSetNumTexGens(q_->n); }
void wii_GXSetNumTexGens(uint8_t n)
{
   QF_ARGS(GXSetNumTexGens);
   q_->n = n;
   QF_SAME(GXSetNumTexGens, 0, 1);
   QF_QUEUE(GXSetNumTexGens);
}
static void R_GXSetTexCoordScaleManually(const void *p) { const A_GXSetTexCoordScaleManually *q_ = p; (void)q_; w_GXSetTexCoordScaleManually(q_->coord, q_->enable, q_->ss, q_->ts); }
void wii_GXSetTexCoordScaleManually(uint32_t coord, int enable, uint16_t ss, uint16_t ts)
{
   QF_ARGS(GXSetTexCoordScaleManually);
   q_->coord = coord; q_->enable = enable; q_->ss = ss; q_->ts = ts;
   QF_SAME(GXSetTexCoordScaleManually, coord, 8);
   QF_QUEUE(GXSetTexCoordScaleManually);
}
static void R_GXSetProjection(const void *p) { const A_GXSetProjection *q_ = p; (void)q_; w_GXSetProjection(q_->mtx, q_->type); }
void wii_GXSetProjection(const float *mtx, uint32_t type)
{
   QF_ARGS(GXSetProjection);
   memcpy(q_->mtx, mtx, sizeof(q_->mtx)); q_->type = type;
   sh_proj(mtx, type);
   QF_SAME(GXSetProjection, 0, 1);
   QF_FORGET(GXSetProjectionv, 0);
   QF_QUEUE(GXSetProjection);
}
static void R_GXSetProjectionv(const void *p) { const A_GXSetProjectionv *q_ = p; (void)q_; w_GXSetProjectionv(q_->p); }
void wii_GXSetProjectionv(const float *p)
{
   QF_ARGS(GXSetProjectionv);
   memcpy(q_->p, p, sizeof(q_->p));
   memcpy(sShProjv, p, sizeof(sShProjv));
   QF_SAME(GXSetProjectionv, 0, 1);
   QF_FORGET(GXSetProjection, 0);
   QF_QUEUE(GXSetProjectionv);
}
static void R_GXSetViewport(const void *p) { const A_GXSetViewport *q_ = p; (void)q_; w_GXSetViewport(q_->l, q_->t, q_->w, q_->h, q_->n, q_->f); }
void wii_GXSetViewport(float l, float t, float w, float h, float n, float f)
{
   QF_ARGS(GXSetViewport);
   q_->l = l; q_->t = t; q_->w = w; q_->h = h; q_->n = n; q_->f = f;
   sh_vp(l, t, w, h, n, f);
   QF_SAME(GXSetViewport, 0, 1);
   QF_QUEUE(GXSetViewport);
}
static void R_GXSetScissor(const void *p) { const A_GXSetScissor *q_ = p; (void)q_; w_GXSetScissor(q_->l, q_->t, q_->w, q_->h); }
void wii_GXSetScissor(uint32_t l, uint32_t t, uint32_t w, uint32_t h)
{
   QF_ARGS(GXSetScissor);
   q_->l = l; q_->t = t; q_->w = w; q_->h = h;
   QF_SAME(GXSetScissor, 0, 1);
   QF_QUEUE(GXSetScissor);
}
static void R_GXSetNumChans(const void *p) { const A_GXSetNumChans *q_ = p; (void)q_; w_GXSetNumChans(q_->n); }
void wii_GXSetNumChans(uint8_t n)
{
   QF_ARGS(GXSetNumChans);
   q_->n = n;
   QF_SAME(GXSetNumChans, 0, 1);
   QF_QUEUE(GXSetNumChans);
}
static void R_GXSetChanCtrl(const void *p) { const A_GXSetChanCtrl *q_ = p; (void)q_; w_GXSetChanCtrl(q_->chan, q_->enable, q_->ambSrc, q_->matSrc, q_->lights, q_->diff, q_->attn); }
void wii_GXSetChanCtrl(uint32_t chan, int enable, uint32_t ambSrc, uint32_t matSrc, uint32_t lights, uint32_t diff, uint32_t attn)
{
   QF_ARGS(GXSetChanCtrl);
   q_->chan = chan; q_->enable = enable; q_->ambSrc = ambSrc; q_->matSrc = matSrc; q_->lights = lights; q_->diff = diff; q_->attn = attn;
   QF_SAME(GXSetChanCtrl, chan, 6);
   QF_CHANNELS(GXSetChanCtrl, chan);
   QF_QUEUE(GXSetChanCtrl);
}
static void R_GXSetChanMatColor(const void *p) { const A_GXSetChanMatColor *q_ = p; (void)q_; w_GXSetChanMatColor(q_->chan, q_->c); }
void wii_GXSetChanMatColor(uint32_t chan, const uint8_t *c)
{
   QF_ARGS(GXSetChanMatColor);
   q_->chan = chan; memcpy(q_->c, c, sizeof(q_->c));
   QF_SAME(GXSetChanMatColor, chan, 6);
   QF_CHANNELS(GXSetChanMatColor, chan);
   QF_QUEUE(GXSetChanMatColor);
}
static void R_GXSetChanAmbColor(const void *p) { const A_GXSetChanAmbColor *q_ = p; (void)q_; w_GXSetChanAmbColor(q_->chan, q_->c); }
void wii_GXSetChanAmbColor(uint32_t chan, const uint8_t *c)
{
   QF_ARGS(GXSetChanAmbColor);
   q_->chan = chan; memcpy(q_->c, c, sizeof(q_->c));
   QF_SAME(GXSetChanAmbColor, chan, 6);
   QF_CHANNELS(GXSetChanAmbColor, chan);
   QF_QUEUE(GXSetChanAmbColor);
}
static void R_GXSetNumTevStages(const void *p) { const A_GXSetNumTevStages *q_ = p; (void)q_; w_GXSetNumTevStages(q_->n); }
void wii_GXSetNumTevStages(uint8_t n)
{
   QF_ARGS(GXSetNumTevStages);
   q_->n = n;
   QF_SAME(GXSetNumTevStages, 0, 1);
   QF_QUEUE(GXSetNumTevStages);
}
static void R_GXSetTevOp(const void *p) { const A_GXSetTevOp *q_ = p; (void)q_; w_GXSetTevOp(q_->s, q_->mode); }
void wii_GXSetTevOp(uint32_t s, uint32_t mode)
{
   QF_ARGS(GXSetTevOp);
   q_->s = s; q_->mode = mode;
   QF_SAME(GXSetTevOp, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) { QF_FORGET(GXSetTevColorIn, s); QF_FORGET(GXSetTevAlphaIn, s); QF_FORGET(GXSetTevColorOp, s); QF_FORGET(GXSetTevAlphaOp, s); }
   QF_QUEUE(GXSetTevOp);
}
static void R_GXSetTevColorIn(const void *p) { const A_GXSetTevColorIn *q_ = p; (void)q_; w_GXSetTevColorIn(q_->s, q_->a, q_->b, q_->c, q_->d); }
void wii_GXSetTevColorIn(uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
   QF_ARGS(GXSetTevColorIn);
   q_->s = s; q_->a = a; q_->b = b; q_->c = c; q_->d = d;
   QF_SAME(GXSetTevColorIn, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevOp, s);
   QF_QUEUE(GXSetTevColorIn);
}
static void R_GXSetTevAlphaIn(const void *p) { const A_GXSetTevAlphaIn *q_ = p; (void)q_; w_GXSetTevAlphaIn(q_->s, q_->a, q_->b, q_->c, q_->d); }
void wii_GXSetTevAlphaIn(uint32_t s, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
   QF_ARGS(GXSetTevAlphaIn);
   q_->s = s; q_->a = a; q_->b = b; q_->c = c; q_->d = d;
   QF_SAME(GXSetTevAlphaIn, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevOp, s);
   QF_QUEUE(GXSetTevAlphaIn);
}
static void R_GXSetTevColorOp(const void *p) { const A_GXSetTevColorOp *q_ = p; (void)q_; w_GXSetTevColorOp(q_->s, q_->op, q_->bias, q_->scale, q_->clamp, q_->out); }
void wii_GXSetTevColorOp(uint32_t s, uint32_t op, uint32_t bias, uint32_t scale, int clamp, uint32_t out)
{
   QF_ARGS(GXSetTevColorOp);
   q_->s = s; q_->op = op; q_->bias = bias; q_->scale = scale; q_->clamp = clamp; q_->out = out;
   QF_SAME(GXSetTevColorOp, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevOp, s);
   QF_QUEUE(GXSetTevColorOp);
}
static void R_GXSetTevAlphaOp(const void *p) { const A_GXSetTevAlphaOp *q_ = p; (void)q_; w_GXSetTevAlphaOp(q_->s, q_->op, q_->bias, q_->scale, q_->clamp, q_->out); }
void wii_GXSetTevAlphaOp(uint32_t s, uint32_t op, uint32_t bias, uint32_t scale, int clamp, uint32_t out)
{
   QF_ARGS(GXSetTevAlphaOp);
   q_->s = s; q_->op = op; q_->bias = bias; q_->scale = scale; q_->clamp = clamp; q_->out = out;
   QF_SAME(GXSetTevAlphaOp, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevOp, s);
   QF_QUEUE(GXSetTevAlphaOp);
}
static void R_GXSetTevColor(const void *p) { const A_GXSetTevColor *q_ = p; (void)q_; w_GXSetTevColor(q_->id, q_->c); }
void wii_GXSetTevColor(uint32_t id, const uint8_t *c)
{
   QF_ARGS(GXSetTevColor);
   q_->id = id; memcpy(q_->c, c, sizeof(q_->c));
   QF_SAME(GXSetTevColor, id, 4);
   if (id < 4) QF_FORGET(GXSetTevColorS10, id);
   QF_QUEUE(GXSetTevColor);
}
static void R_GXSetTevColorS10(const void *p) { const A_GXSetTevColorS10 *q_ = p; (void)q_; w_GXSetTevColorS10(q_->id, q_->c); }
void wii_GXSetTevColorS10(uint32_t id, const int16_t *c)
{
   QF_ARGS(GXSetTevColorS10);
   q_->id = id; memcpy(q_->c, c, sizeof(q_->c));
   QF_SAME(GXSetTevColorS10, id, 4);
   if (id < 4) QF_FORGET(GXSetTevColor, id);
   QF_QUEUE(GXSetTevColorS10);
}
static void R_GXSetTevKColor(const void *p) { const A_GXSetTevKColor *q_ = p; (void)q_; w_GXSetTevKColor(q_->id, q_->c); }
void wii_GXSetTevKColor(uint32_t id, const uint8_t *c)
{
   QF_ARGS(GXSetTevKColor);
   q_->id = id; memcpy(q_->c, c, sizeof(q_->c));
   QF_SAME(GXSetTevKColor, id, 4);
   QF_QUEUE(GXSetTevKColor);
}
static void R_GXSetTevKColorSel(const void *p) { const A_GXSetTevKColorSel *q_ = p; (void)q_; w_GXSetTevKColorSel(q_->s, q_->sel); }
void wii_GXSetTevKColorSel(uint32_t s, uint32_t sel)
{
   QF_ARGS(GXSetTevKColorSel);
   q_->s = s; q_->sel = sel;
   QF_SAME(GXSetTevKColorSel, s, GX_MAX_STAGES);
   QF_QUEUE(GXSetTevKColorSel);
}
static void R_GXSetTevKAlphaSel(const void *p) { const A_GXSetTevKAlphaSel *q_ = p; (void)q_; w_GXSetTevKAlphaSel(q_->s, q_->sel); }
void wii_GXSetTevKAlphaSel(uint32_t s, uint32_t sel)
{
   QF_ARGS(GXSetTevKAlphaSel);
   q_->s = s; q_->sel = sel;
   QF_SAME(GXSetTevKAlphaSel, s, GX_MAX_STAGES);
   QF_QUEUE(GXSetTevKAlphaSel);
}
static void R_GXSetTevOrder(const void *p) { const A_GXSetTevOrder *q_ = p; (void)q_; w_GXSetTevOrder(q_->s, q_->coord, q_->map, q_->chan); }
void wii_GXSetTevOrder(uint32_t s, uint32_t coord, uint32_t map, uint32_t chan)
{
   QF_ARGS(GXSetTevOrder);
   q_->s = s; q_->coord = coord; q_->map = map; q_->chan = chan;
   QF_SAME(GXSetTevOrder, s, GX_MAX_STAGES);
   QF_QUEUE(GXSetTevOrder);
}
static void R_GXSetTevSwapMode(const void *p) { const A_GXSetTevSwapMode *q_ = p; (void)q_; w_GXSetTevSwapMode(q_->s, q_->ras, q_->tex); }
void wii_GXSetTevSwapMode(uint32_t s, uint32_t ras, uint32_t tex)
{
   QF_ARGS(GXSetTevSwapMode);
   q_->s = s; q_->ras = ras; q_->tex = tex;
   QF_SAME(GXSetTevSwapMode, s, GX_MAX_STAGES);
   QF_QUEUE(GXSetTevSwapMode);
}
static void R_GXSetTevSwapModeTable(const void *p) { const A_GXSetTevSwapModeTable *q_ = p; (void)q_; w_GXSetTevSwapModeTable(q_->table, q_->r, q_->g, q_->b, q_->a); }
void wii_GXSetTevSwapModeTable(uint32_t table, uint32_t r, uint32_t g, uint32_t b, uint32_t a)
{
   QF_ARGS(GXSetTevSwapModeTable);
   q_->table = table; q_->r = r; q_->g = g; q_->b = b; q_->a = a;
   QF_SAME(GXSetTevSwapModeTable, table, 4);
   QF_QUEUE(GXSetTevSwapModeTable);
}
static void R_GXSetTevIndirect(const void *p) { const A_GXSetTevIndirect *q_ = p; (void)q_; w_GXSetTevIndirect(q_->s, q_->ind, q_->fmt, q_->bias, q_->mtx, q_->ws, q_->wt, q_->addPrev, q_->utcLod, q_->alphaSel); }
void wii_GXSetTevIndirect(uint32_t s, uint32_t ind, uint32_t fmt, uint32_t bias, uint32_t mtx, uint32_t ws, uint32_t wt, int addPrev, int utcLod, uint32_t alphaSel)
{
   QF_ARGS(GXSetTevIndirect);
   q_->s = s; q_->ind = ind; q_->fmt = fmt; q_->bias = bias; q_->mtx = mtx; q_->ws = ws; q_->wt = wt; q_->addPrev = addPrev; q_->utcLod = utcLod; q_->alphaSel = alphaSel;
   QF_SAME(GXSetTevIndirect, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevDirect, s);
   QF_QUEUE(GXSetTevIndirect);
}
static void R_GXSetTevDirect(const void *p) { const A_GXSetTevDirect *q_ = p; (void)q_; w_GXSetTevDirect(q_->s); }
void wii_GXSetTevDirect(uint32_t s)
{
   QF_ARGS(GXSetTevDirect);
   q_->s = s;
   QF_SAME(GXSetTevDirect, s, GX_MAX_STAGES);
   if (s < GX_MAX_STAGES) QF_FORGET(GXSetTevIndirect, s);
   QF_QUEUE(GXSetTevDirect);
}
static void R_GXSetNumIndStages(const void *p) { const A_GXSetNumIndStages *q_ = p; (void)q_; w_GXSetNumIndStages(q_->n); }
void wii_GXSetNumIndStages(uint8_t n)
{
   QF_ARGS(GXSetNumIndStages);
   q_->n = n;
   QF_SAME(GXSetNumIndStages, 0, 1);
   QF_QUEUE(GXSetNumIndStages);
}
static void R_GXSetIndTexOrder(const void *p) { const A_GXSetIndTexOrder *q_ = p; (void)q_; w_GXSetIndTexOrder(q_->s, q_->coord, q_->map); }
void wii_GXSetIndTexOrder(uint32_t s, uint32_t coord, uint32_t map)
{
   QF_ARGS(GXSetIndTexOrder);
   q_->s = s; q_->coord = coord; q_->map = map;
   QF_SAME(GXSetIndTexOrder, s, 4);
   QF_QUEUE(GXSetIndTexOrder);
}
static void R_GXSetIndTexMtx(const void *p) { const A_GXSetIndTexMtx *q_ = p; (void)q_; w_GXSetIndTexMtx(q_->id, q_->m, q_->scale); }
void wii_GXSetIndTexMtx(uint32_t id, const float *m, int8_t scale)
{
   QF_ARGS(GXSetIndTexMtx);
   q_->id = id; memcpy(q_->m, m, sizeof(q_->m)); q_->scale = scale;
   QF_SAME(GXSetIndTexMtx, id, 4);
   QF_QUEUE(GXSetIndTexMtx);
}
static void R_GXSetAlphaCompare(const void *p) { const A_GXSetAlphaCompare *q_ = p; (void)q_; w_GXSetAlphaCompare(q_->c0, q_->r0, q_->op, q_->c1, q_->r1); }
void wii_GXSetAlphaCompare(uint32_t c0, uint8_t r0, uint32_t op, uint32_t c1, uint8_t r1)
{
   QF_ARGS(GXSetAlphaCompare);
   q_->c0 = c0; q_->r0 = r0; q_->op = op; q_->c1 = c1; q_->r1 = r1;
   QF_SAME(GXSetAlphaCompare, 0, 1);
   QF_QUEUE(GXSetAlphaCompare);
}
static void R_GXSetBlendMode(const void *p) { const A_GXSetBlendMode *q_ = p; (void)q_; w_GXSetBlendMode(q_->type, q_->src, q_->dst, q_->op); }
void wii_GXSetBlendMode(uint32_t type, uint32_t src, uint32_t dst, uint32_t op)
{
   QF_ARGS(GXSetBlendMode);
   q_->type = type; q_->src = src; q_->dst = dst; q_->op = op;
   QF_SAME(GXSetBlendMode, 0, 1);
   QF_QUEUE(GXSetBlendMode);
}
static void R_GXSetColorUpdate(const void *p) { const A_GXSetColorUpdate *q_ = p; (void)q_; w_GXSetColorUpdate(q_->on); }
void wii_GXSetColorUpdate(int on)
{
   QF_ARGS(GXSetColorUpdate);
   q_->on = on;
   QF_SAME(GXSetColorUpdate, 0, 1);
   QF_QUEUE(GXSetColorUpdate);
}
static void R_GXSetAlphaUpdate(const void *p) { const A_GXSetAlphaUpdate *q_ = p; (void)q_; w_GXSetAlphaUpdate(q_->on); }
void wii_GXSetAlphaUpdate(int on)
{
   QF_ARGS(GXSetAlphaUpdate);
   q_->on = on;
   QF_SAME(GXSetAlphaUpdate, 0, 1);
   QF_QUEUE(GXSetAlphaUpdate);
}
static void R_GXSetZMode(const void *p) { const A_GXSetZMode *q_ = p; (void)q_; w_GXSetZMode(q_->enable, q_->func, q_->update); }
void wii_GXSetZMode(int enable, uint32_t func, int update)
{
   QF_ARGS(GXSetZMode);
   q_->enable = enable; q_->func = func; q_->update = update;
   QF_SAME(GXSetZMode, 0, 1);
   QF_QUEUE(GXSetZMode);
}
static void R_GXSetCullMode(const void *p) { const A_GXSetCullMode *q_ = p; (void)q_; w_GXSetCullMode(q_->mode); }
void wii_GXSetCullMode(uint32_t mode)
{
   QF_ARGS(GXSetCullMode);
   q_->mode = mode;
   sShCull = mode;
   QF_SAME(GXSetCullMode, 0, 1);
   QF_QUEUE(GXSetCullMode);
}
// A movie's planes: copied by the GX worker, which has nothing else to do then, while the game goes on. The
// game waits for the copies before it decodes the next frame (port_bink_do_frame, wii_rad.c).
volatile int gx_movie_open;
static volatile int32_t sMovieAsked; // written by the game
static volatile int32_t sMovieDone;  // written by the worker
static void movie_copy(uint8_t *d, const uint8_t *s, uint32_t size) // both on 32 bytes
{
   for (; size >= 32; size -= 32, d += 32, s += 32) {
      __asm__ volatile("dcbt 0,%0" : : "r"(s + 192));
      __asm__ volatile("dcbz 0,%0" : : "r"(d) : "memory"); // no need to read what is overwritten
      double *o = (double *)d;
      const double *i = (const double *)s;
      double a = i[0], b = i[1], c = i[2], e = i[3];
      o[0] = a; o[1] = b; o[2] = c; o[3] = e;
   }
   if (size) memcpy(d, s, size);
}
// next: only before decoding. A movie has two frames in memory and the decoder writes the one that is not on
// screen, so the copies of the one that is (asked for since the last decoding) may go on meanwhile. Nothing
// drawn in between (a frame was skipped): that no longer holds, wait for all.
void gx_movie_wait(int next)
{
   static int32_t last;
   int32_t asked = sMovieAsked, until = next && asked != last ? last : asked;
   last = asked;
   OSTime t = OSGetSystemTime();
   while (sMovieDone - until < 0) {
      if (OSGetSystemTime() - t > OSMillisecondsToTicks(100)) { WHBLogPrintf("[movie] a copy took over 100 ms"); break; }
      if (OSGetSystemTime() - t > OSMillisecondsToTicks(10)) OSSleepTicks(OSMillisecondsToTicks(1)); // normally about 1 ms in all
   }
}
typedef struct { TexObj o[1]; uint32_t map; uint32_t from, size; } A_GXLoadTexObj;
static void R_GXLoadTexObj(const void *p)
{
   const A_GXLoadTexObj *q_ = p;
   if (q_->size) {
      movie_copy((uint8_t *)q_->o[0].key.image, (const uint8_t *)q_->from, q_->size);
      OSMemoryBarrier();
      sMovieDone++;
   }
   w_GXLoadTexObj(q_->o, q_->map);
}
// Animated textures (video frames, the menu background) are copied when the game hands them
// to GX: the port reports "GPU done" long before the renderer reads them, so the game was
// already writing the next frame into the same memory (frames mixed in bands). The copy lives
// in a 16 MB ring, used for one frame only (gx_render.c, gx_snapshot_ring).
#define SNAP_SIZE (16u << 20)
static uint8_t *sSnap;
static uint32_t sGameFrame; // frames the game finished (GXCopyDisp)
static uint32_t sSnapPos;
void gx_snapshot_ring(uint32_t *lo, uint32_t *hi)
{
   *lo = (uint32_t)sSnap;
   *hi = (uint32_t)sSnap + (sSnap ? SNAP_SIZE : 0);
}
static uint32_t snapshot(const GxTexKey *k, uint32_t *later) // *later: bytes the worker still has to copy
{
   static int off = -1;
   if (off < 0) off = port_cfg("nosnapshot");
   static int own = -1; // "nomoviecopy" in port.cfg: the game copies a movie's planes itself, as before 720p test 11
   if (own < 0) own = port_cfg("nomoviecopy");
   int movie = !own && gx_movie_open && k->fmt == 1 && !(k->image & 31); // always, also a plane that stood still
   if (off || !k->image || gx_is_render_key(k) || (!movie && !gx_tex_is_dynamic(k->image))) return 0;
   uint32_t size = gx_tex_buffer_size(k->width, k->height, k->fmt);
   if (!size || size > SNAP_SIZE / 8) return 0;
   // One copy per texture and frame, however often the game selects it; and none for a texture that
   // stopped changing: a level's textures come to lie where others were, and each was then copied and
   // decoded again in every frame (15-20 ms of CPU time in Geyser Blast).
   static struct { uint32_t image, dims, frame, snap, hash, same; } seen[64];
   static uint32_t next;
   uint32_t dims = (uint32_t)k->width << 16 ^ (uint32_t)k->height ^ (uint32_t)k->fmt << 12;
   int n = -1;
   for (int i = 0; i < 64; i++) if (seen[i].image == k->image) { n = i; break; }
   if (n < 0) { n = (int)(next++ % 64); memset(&seen[n], 0, sizeof(seen[n])); seen[n].image = k->image; }
   if (seen[n].snap && seen[n].frame == sGameFrame && seen[n].dims == dims) return seen[n].snap;
   const uint32_t *w = (const uint32_t *)k->image;
   uint32_t a = 2166136261u, b = 0x9E3779B9u;
   if (!movie) for (uint32_t i = 0; i + 4 <= size / 4; i += 4) {
      a = (a ^ w[i]) * 16777619u ^ w[i + 1];
      b = (b ^ w[i + 2]) * 2246822519u ^ w[i + 3];
   }
   a ^= b * 3266489917u;
   seen[n].same = !movie && seen[n].snap && seen[n].hash == a && seen[n].dims == dims ? seen[n].same + 1 : 0;
   seen[n].hash = a; seen[n].dims = dims; seen[n].frame = sGameFrame;
   if (seen[n].same >= 30) { seen[n].image = 0; gx_tex_not_dynamic(k->image); return 0; }
   if (!sSnap) sSnap = MEMAllocFromDefaultHeapEx(SNAP_SIZE, 64);
   if (!sSnap) return 0;
   if (sSnapPos + size > SNAP_SIZE) sSnapPos = 0;
   uint8_t *dst = sSnap + sSnapPos;
   if (movie) { *later = size; sMovieAsked++; }
   else memcpy(dst, (const void *)k->image, size);
   sSnapPos = (sSnapPos + size + 63) & ~63u;
   seen[n].snap = (uint32_t)dst;
   return (uint32_t)dst;
}

void wii_GXLoadTexObj(const TexObj *o, uint32_t map)
{
   FLUSH();
   uint32_t later = 0, snap = snapshot(&o->key, &later);
   A_GXLoadTexObj *q_ = q_call(R_GXLoadTexObj, sizeof(A_GXLoadTexObj));
   (void)q_; memcpy(q_->o, o, sizeof(q_->o)); q_->map = map;
   q_->from = o->key.image; q_->size = later;
   if (snap) q_->o[0].key.image = snap;
   Q_DONE_NOW();
}
typedef struct { uint8_t rgba[4]; uint32_t z; } A_GXSetCopyClear;
static void R_GXSetCopyClear(const void *p) { const A_GXSetCopyClear *q_ = p; (void)q_; w_GXSetCopyClear(q_->rgba, q_->z); }
void wii_GXSetCopyClear(const uint8_t *rgba, uint32_t z)
{
   FLUSH();
   A_GXSetCopyClear *q_ = q_call(R_GXSetCopyClear, sizeof(A_GXSetCopyClear));
   (void)q_; memcpy(q_->rgba, rgba, sizeof(q_->rgba)); q_->z = z;
   Q_DONE();
}
typedef struct { uint16_t l; uint16_t t; uint16_t w; uint16_t h; } A_GXSetDispCopySrc;
static void R_GXSetDispCopySrc(const void *p) { const A_GXSetDispCopySrc *q_ = p; (void)q_; w_GXSetDispCopySrc(q_->l, q_->t, q_->w, q_->h); }
void wii_GXSetDispCopySrc(uint16_t l, uint16_t t, uint16_t w, uint16_t h)
{
   FLUSH();
   A_GXSetDispCopySrc *q_ = q_call(R_GXSetDispCopySrc, sizeof(A_GXSetDispCopySrc));
   (void)q_; q_->l = l; q_->t = t; q_->w = w; q_->h = h;
   Q_DONE();
}
typedef struct { uint16_t l; uint16_t t; uint16_t w; uint16_t h; } A_GXSetTexCopySrc;
static void R_GXSetTexCopySrc(const void *p) { const A_GXSetTexCopySrc *q_ = p; (void)q_; w_GXSetTexCopySrc(q_->l, q_->t, q_->w, q_->h); }
void wii_GXSetTexCopySrc(uint16_t l, uint16_t t, uint16_t w, uint16_t h)
{
   FLUSH();
   A_GXSetTexCopySrc *q_ = q_call(R_GXSetTexCopySrc, sizeof(A_GXSetTexCopySrc));
   (void)q_; q_->l = l; q_->t = t; q_->w = w; q_->h = h;
   Q_DONE();
}
typedef struct { uint16_t w; uint16_t h; uint32_t fmt; int mip; } A_GXSetTexCopyDst;
static void R_GXSetTexCopyDst(const void *p) { const A_GXSetTexCopyDst *q_ = p; (void)q_; w_GXSetTexCopyDst(q_->w, q_->h, q_->fmt, q_->mip); }
void wii_GXSetTexCopyDst(uint16_t w, uint16_t h, uint32_t fmt, int mip)
{
   FLUSH();
   A_GXSetTexCopyDst *q_ = q_call(R_GXSetTexCopyDst, sizeof(A_GXSetTexCopyDst));
   (void)q_; q_->w = w; q_->h = h; q_->fmt = fmt; q_->mip = mip;
   Q_DONE();
}
typedef struct { void * dest; int clear; } A_GXCopyTex;
static void R_GXCopyTex(const void *p) { const A_GXCopyTex *q_ = p; (void)q_; w_GXCopyTex(q_->dest, q_->clear); }
void wii_GXCopyTex(void * dest, int clear)
{
   FLUSH();
   A_GXCopyTex *q_ = q_call(R_GXCopyTex, sizeof(A_GXCopyTex));
   (void)q_; q_->dest = dest; q_->clear = clear;
   Q_DONE_NOW();
}
typedef struct { void * dest; int clear; } A_GXCopyDisp;
static void R_GXCopyDisp(const void *p) { const A_GXCopyDisp *q_ = p; (void)q_; w_GXCopyDisp(q_->dest, q_->clear); }
void wii_GXCopyDisp(void * dest, int clear)
{
   FLUSH();
   sGameFrame++;
   A_GXCopyDisp *q_ = q_call(R_GXCopyDisp, sizeof(A_GXCopyDisp));
   (void)q_; q_->dest = dest; q_->clear = clear;
   Q_DONE_NOW();
}
typedef struct { const void * list; uint32_t nbytes; } A_GXCallDisplayList;
static void R_GXCallDisplayList(const void *p) { const A_GXCallDisplayList *q_ = p; (void)q_; w_GXCallDisplayList(q_->list, q_->nbytes); }
void wii_GXCallDisplayList(const void * list, uint32_t nbytes)
{
   FLUSH();
   q_lock(); vcd_send(); q_unlock();
   A_GXCallDisplayList *q_ = q_call(R_GXCallDisplayList, sizeof(A_GXCallDisplayList));
   (void)q_; q_->list = list; q_->nbytes = nbytes;
   Q_DONE_NOW();
}

void wii_GXSetViewportJitter(float l, float t, float w, float h, float n, float f, uint32_t field) { wii_GXSetViewport(l, t, w, h, n, f); }
void wii_GXGetViewportv(float *v) { memcpy(v, sShVp, sizeof(sShVp)); }
void wii_GXGetCullMode(uint32_t *mode) { *mode = sShCull; }
void wii_GXGetProjectionv(float *p) { memcpy(p, sShProjv, sizeof(sShProjv)); }
void wii_GXGetVtxDescv(VtxDesc *l)
{
   for (uint32_t a = 0; a < VA_MAX; a++) {
      l[a].attr = a;
      l[a].type = a == VA_NBT ? (sShNbt ? sShVcd[VA_NRM] : 0) : (a == VA_NRM && sShNbt) ? 0 : sShVcd[a];
   }
   l[VA_MAX].attr = VA_NULL;
   l[VA_MAX].type = 0;
}

// Completion signals: take effect when the worker reaches them (wii_gx.c).
void port_gx_bp_enable(void);
void port_gx_bp_disable(void);
void port_gx_set_drawsync(uint16_t token);
typedef struct { uint32_t v; } A_Sig;
static void R_BpEnable(const void *p) { port_gx_bp_enable(); }
static void R_BpDisable(const void *p) { port_gx_bp_disable(); }
static void R_DrawSync(const void *p) { port_gx_set_drawsync((uint16_t)((const A_Sig *)p)->v); }
void wii_GXEnableBreakPt(void *fifoAddr) { FLUSH(); q_call(R_BpEnable, sizeof(A_Sig)); Q_DONE_NOW(); }
void wii_GXDisableBreakPt(void) { FLUSH(); q_call(R_BpDisable, sizeof(A_Sig)); Q_DONE_NOW(); }
void wii_GXSetDrawSync(uint16_t token) { FLUSH(); A_Sig *a = q_call(R_DrawSync, sizeof(A_Sig)); a->v = token; Q_DONE_NOW(); }
