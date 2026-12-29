// The beat of the music, online. Doors, platforms and bosses move to it (the game's MetronomeManager), and the music
// sets it from where the sound is by the real clock, which is never the same on two consoles. So what the music does
// to the beat on player 1's console is sent along with the buttons, and done on both in the same frame.
#include <string.h>
#include <whb/log.h>
#include "net.h"
#include "port.h"

enum { BEAT_START, BEAT_RESET, BEAT_PARAMS, BEAT_UPDATE };
#define METRONOMES 4
#define F(p, o) (*(float *)((uint8_t *)(p) + (o)))
#define W(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))

static BeatOp sQueue[BEAT_OPS];
static int sQueued;
static struct { BeatOp params, update; uint8_t on, hasParams, hasUpdate; } sLast[METRONOMES];

static void clear(uint8_t *m) // Metronome::reset
{
   memset(m + 4, 0, 0x34);
}

static void apply(uint8_t *manager, const BeatOp *o)
{
   uint8_t *m = manager + 0x50 * (o->type % METRONOMES);
   switch (o->op) {
   case BEAT_START: W(m, 0x30) = 1; break;
   case BEAT_RESET: clear(m); break;
   case BEAT_PARAMS:
      W(m, 0x18) = o->b;
      W(m, 0x14) = o->a;
      F(m, 0x34) = o->f / (float)o->a;
      break;
   case BEAT_UPDATE:
      if (!W(m, 0x30)) break;
      W(m, 0x0C) = o->a;
      W(m, 0x10) = o->b;
      F(m, 0x04) = o->f;
      break;
   }
}

static void beat(uint8_t *manager, int op, uint32_t type, uint32_t a, uint32_t b, float f)
{
   BeatOp o = {(uint8_t)op, (uint8_t)type, (uint16_t)a, (uint16_t)b, f};
   if (type >= METRONOMES) return;
   if (op == BEAT_START) sLast[type].on = 1;
   if (op == BEAT_RESET) memset(&sLast[type], 0, sizeof(sLast[type]));
   if (op == BEAT_PARAMS) { sLast[type].params = o; sLast[type].hasParams = 1; }
   if (op == BEAT_UPDATE) { sLast[type].update = o; sLast[type].hasUpdate = 1; }
   if (!port_net || port_net_state != NET_PLAYING) {
      apply(manager, &o);
      return;
   }
   if (op == BEAT_UPDATE && sQueued && sQueue[sQueued - 1].op == op && sQueue[sQueued - 1].type == type) sQueued--;
   if (sQueued < BEAT_OPS) sQueue[sQueued++] = o;
}

// In place of the calls in MusicInstance (tools/game_patch.py)
void port_beat_start(uint8_t *manager, uint32_t type) { beat(manager, BEAT_START, type, 0, 0, 0); }
void port_beat_reset(uint8_t *manager, uint32_t type) { beat(manager, BEAT_RESET, type, 0, 0, 0); }
void port_beat_params(uint8_t *manager, uint32_t a, uint32_t b, float f, uint32_t type) { beat(manager, BEAT_PARAMS, type, a, b, f); }
void port_beat_update(uint8_t *manager, uint32_t a, uint32_t b, float f, uint32_t type) { beat(manager, BEAT_UPDATE, type, a, b, f); }

int port_beat_take(BeatOp out[BEAT_OPS])
{
   int n = sQueued;
   memcpy(out, sQueue, sizeof(sQueue));
   sQueued = 0;
   return n;
}

void port_beat_apply(const BeatOp *o, int n)
{
   uint8_t *manager = port_singletons ? (uint8_t *)W(port_singletons, 0x98) : NULL;
   for (int i = 0; manager && i < n && i < BEAT_OPS; i++) apply(manager, &o[i]);
}

// Both consoles begin as after loading a level; returns where the music of this one is, for the first frame.
int port_beat_begin(BeatOp out[BEAT_OPS])
{
   uint8_t *m = port_singletons ? (uint8_t *)W(port_singletons, 0x98) : NULL;
   int n = 0;
   for (int i = 0; m && i < METRONOMES; i++) clear(m + 0x50 * i);
   if (m) { // setTimeSignature(120, 4, 4), start
      W(m, 0x20) = 120; W(m, 0x18) = 4; W(m, 0x1C) = 4; W(m, 0x14) = 4;
      F(m, 0x28) = 0.5f; F(m, 0x2C) = 1.0f; F(m, 0x34) = 2.0f;
      W(m, 0x30) = 1;
   }
   for (int i = 0; i < METRONOMES; i++) {
      if (sLast[i].on && n < BEAT_OPS) out[n++] = (BeatOp){BEAT_START, (uint8_t)i, 0, 0, 0};
      if (sLast[i].hasParams && n < BEAT_OPS) out[n++] = sLast[i].params;
      if (sLast[i].hasUpdate && n < BEAT_OPS) out[n++] = sLast[i].update;
   }
   sQueued = 0;
   WHBLogPrintf("[net] beat of the music: %d parts", n);
   return n;
}
