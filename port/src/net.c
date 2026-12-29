// Online co-op: two to four consoles run the same level and send each other only the buttons of each frame. A frame runs
// when the buttons of all players for it are here, so the games stay the same (sync.c takes care of clocks and chance).
// The buttons count a few frames after they were pressed ("delay"), which gives them time to travel.
//
// sd:/rayman/online.txt is only needed for another server: server = play.example.org:4406 (or its number, or ws://..., or lan: one in
// your own network). Also delay = 4 and, for tests, room = ABCD
// or a web address (net_ws.h): server = ws://play.example.org
// Without a server there, it asks the whole network at home for one.
#include <arpa/inet.h>
#include <coreinit/cache.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <whb/log.h>
#include <stdlib.h>
#include <string.h>
#include "build_number.h" // made by build.py
#include "net.h"
#include "port.h"

int socket_lib_init(void);
int port_irq_enable_for_block(void); // the game reads the controllers with interrupts off: waiting like that stops the core
void port_irq_restore_after_block(int was);
void port_sync_different(uint32_t frame);
int port_sync_kept(uint32_t k, int part, uint32_t *value, uint32_t *kind);
void port_sync_theirs(int player, uint32_t k, int part, uint32_t value, uint32_t kind);

#define NET_VERSION 10
// One more for each release: the server only puts consoles with the same two numbers in one room, and says so to the others.
// What the game does has to be the same on every console, so another release is never let in.
#define NET_RELEASE 20 // v2.0
#define SERVER "origins.protarium.online" // unless online.txt names another
#define SERVER_PORT 4406
#define RING 256
#define MOST 48         // inputs in one packet, if they fit
#define PACKET 1200
#define BEAT_SIZE 10
#define HEAD 15
#define LOST_MS 20000
#define NONE 0xFFFFFFFFu

typedef struct { uint32_t frame; NetInput in; uint8_t beats; BeatOp beat[BEAT_OPS]; uint8_t keys; uint16_t key[READY_KEYS]; } Slot; // frame + 1, 0: empty

int port_net;                    // online play is on
volatile int port_net_me = -1;
volatile int port_net_players = 2;
volatile int port_net_state;     // NET_*
static struct sockaddr_in sServer;
static int sFind, sPort = 4406; // no server given: find one in the network
static char sHost[80];           // the server by name; the network thread looks up its address
static char sRoom[7] = "      ";
static int sDelay = 4;
static uint32_t sToken;
static NetWish sWish;
static volatile int sPlace = -1;             // my place in the room, as the server counts
static volatile int sStarted, sMask;         // the game has begun, with these players (a bit for each number)
static int8_t sNumber[PLAYERS];              // the player on each place
// Of each player; my own place in these is not used
static Slot sSlots[PLAYERS][RING];
static volatile uint32_t sEnd[PLAYERS];      // frames that are filled, without gaps: 0 .. sEnd - 1
static volatile uint32_t sAcked[PLAYERS];    // how many of mine they have
static volatile int sReady, sTheirReady[PLAYERS];
static volatile OSTime sHeard[PLAYERS];
static uint32_t sTheirClock[PLAYERS];
static volatile uint32_t sRtt[PLAYERS];
#define TRIPS 40 // of 8 ms
#define DELAY_MAX 12  // 0.2 s: only when the way itself is that long
#define DELAY_FEEL 9  // from here on a player feels it in the buttons: a hitch now and then is better than more
// How the buttons of the others come in here, told to them every 120 frames after the inputs (older versions skip it):
// 'L' 'T', number, of each player: frames that I waited for them, frames in reserve at the least; my own time for a frame.
#define TELL 12
static volatile uint8_t sTell[TELL];
static uint32_t sShowFrame, sShowNext; // the network thread's: see port_sync_theirs
static int sShowLeft, sShown;          // times the list still goes out; differences told in this level
static uint8_t sLate[PLAYERS], sSpare[PLAYERS];
static volatile uint8_t sToldNumber[PLAYERS], sToldLate[PLAYERS], sToldSpare[PLAYERS], sToldTime[PLAYERS];
static uint8_t sToldSeen[PLAYERS];
static volatile uint32_t sTrips[PLAYERS][TRIPS]; // how long there and back took, how often
static int sDelayMin = 4;
// Someone leaves: the others tell each other how far they have the buttons of that player, and give what another misses.
// The last frame that anyone has is the last one that player takes part in, on all of them.
static volatile int sGone, sDrop;            // a bit for each player; sDrop: asked for by the game's thread
static uint32_t sGoneEnd[PLAYERS][PLAYERS];  // [who left][who tells it], NONE: not told
static volatile uint32_t sCut[PLAYERS];      // the first frame without, NONE: not known
static volatile uint32_t sBad, sBadLast; // frames that were not the same
volatile uint32_t port_net_apart, port_net_apart_last;
static volatile uint32_t sApartFrom;
static uint32_t sApart[PLAYERS], sApartLast[PLAYERS]; // with each of the others
int port_net_mend;
void port_net_apart_from(uint32_t f) { sApartFrom = f; __sync_synchronize(); port_net_apart = 0; }
static uint32_t sHashes[RING], sHashFrame[RING];
static volatile uint32_t sHashLast;
static uint32_t sTheirHash[PLAYERS][RING], sTheirHashFrame[PLAYERS][RING], sCompared[PLAYERS]; // the network thread's
volatile uint32_t port_net_desync;    // first frame that differed + 1
static uint32_t sWaitSum; // ms, of all games
static uint32_t sWaitFor[PLAYERS];
static volatile uint32_t sChecked, sWaits, sWaitMs, sWorstMs;
static OSThread sThread __attribute__((aligned(16)));
static uint8_t sStack[0x8000] __attribute__((aligned(16)));

static uint16_t sKeys[READY_KEYS], sBothReady[READY_KEYS]; // port_net_ready
static int sKeyCount, sBothCount, sFreedCount;
static uint8_t sFreed[READY_KEYS];
static struct { uint32_t last; uint16_t both, one; } sStuck[256]; // free_stuck
static uint32_t sFrameDone; // port_net_frame

static NetLobby sLobby, sTheirLobby[PLAYERS];
static volatile OSTime sLobbyHeard[PLAYERS]; // 0: nobody
NetPerson port_me, port_net_person[PLAYERS];
int port_net_names = 1;
static volatile int sInRoom, sLeft = 1, sLooking, sLookNow; // this console wants to be in the room; and is out of it
volatile int port_net_reason, port_net_size = 2, port_net_kind, port_net_new;
static NetLook sLook[2];
static volatile int sLookAt;          // which of the two is whole
static volatile OSTime sLooked;
static volatile uint32_t sInvite;

static void put32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static int past(OSTime at, OSTime from, int ms) { return at - from > (OSTime)OSMillisecondsToTicks(ms); } // signed: from can be a little later than at, on another thread
static uint32_t now_ms(void) { return (uint32_t)OSTicksToMilliseconds(OSGetSystemTime()); }

#include "net_ws.h"

static void to_server(int sock, const uint8_t *p, int n)
{
   if (sWs) ws_frame(2, p, n);
   else sendto(sock, p, n, 0, (struct sockaddr *)&sServer, sizeof(sServer));
}

static int head(uint8_t *p, int kind)
{
   memcpy(p, "RYO1", 4);
   p[4] = (uint8_t)kind;
   memcpy(p + 5, sRoom, 6);
   put32(p + 11, sToken);
   return HEAD;
}

// Names go as UTF-8
static int put_name(uint8_t *p, const uint16_t *t) // with the length in front
{
   int n = 1;
   for (int i = 0; i < NAME - 1 && t[i] && n < 38; i++) {
      uint32_t c = t[i];
      if (c >= 0xD800 && c < 0xE000) c = '?';
      if (c < 0x80) p[n++] = (uint8_t)c;
      else if (c < 0x800) { p[n++] = (uint8_t)(0xC0 | c >> 6); p[n++] = (uint8_t)(0x80 | (c & 63)); }
      else { p[n++] = (uint8_t)(0xE0 | c >> 12); p[n++] = (uint8_t)(0x80 | (c >> 6 & 63)); p[n++] = (uint8_t)(0x80 | (c & 63)); }
   }
   p[0] = (uint8_t)(n - 1);
   return n;
}
static int get_name(const uint8_t *p, const uint8_t *stop, uint16_t *t) // how long it is there, 0: broken
{
   memset(t, 0, 2 * NAME);
   if (p >= stop || p + 1 + p[0] > stop) return 0;
   int n = p[0], k = 0;
   for (int i = 1; i <= n && k < NAME - 1;) {
      uint32_t c = p[i++];
      int more = c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
      if (more) c &= more == 2 ? 15 : 31;
      while (more-- && i <= n) c = c << 6 | (p[i++] & 63);
      if (c >= 32) t[k++] = (uint16_t)c;
   }
   return n + 1;
}

static int put_slot(uint8_t *p, const Slot *s)
{
   int n = 0;
   p[n++] = s->in.hold >> 8; p[n++] = s->in.hold & 255; p[n++] = (uint8_t)s->in.x; p[n++] = (uint8_t)s->in.y;
   p[n++] = s->beats;
   for (int i = 0; i < s->beats; i++) {
      const BeatOp *b = &s->beat[i];
      uint32_t v;
      memcpy(&v, &b->f, 4);
      p[n++] = b->op; p[n++] = b->type; p[n++] = b->a >> 8; p[n++] = b->a & 255; p[n++] = b->b >> 8; p[n++] = b->b & 255;
      put32(p + n, v); n += 4;
   }
   p[n++] = s->keys;
   for (int i = 0; i < s->keys; i++) { p[n++] = s->key[i] >> 8; p[n++] = s->key[i] & 255; }
   return n;
}
#define SLOT_SIZE(s) (6 + BEAT_SIZE * (s)->beats + 2 * (s)->keys)
// Frames of player r from a packet, as far as they follow what is here
static const uint8_t *get_slots(int r, uint32_t first, int count, const uint8_t *s, const uint8_t *stop)
{
   for (int i = 0; i < count; i++) {
      if (stop - s < 6 || s[4] > BEAT_OPS || stop - s < 6 + BEAT_SIZE * s[4]) return NULL;
      const uint8_t *keys = s + 5 + BEAT_SIZE * s[4], *next = keys + 1 + 2 * keys[0];
      if (keys[0] > READY_KEYS || next > stop) return NULL;
      uint32_t f = first + (uint32_t)i;
      if (f != sEnd[r]) { s = next; continue; } // had it, or a gap: it comes again
      Slot *t = &sSlots[r][f % RING];
      t->beats = s[4];
      for (int j = 0; j < s[4]; j++) {
         const uint8_t *b = s + 5 + BEAT_SIZE * j;
         uint32_t v = get32(b + 6);
         t->beat[j] = (BeatOp){b[0], b[1], (uint16_t)(b[2] << 8 | b[3]), (uint16_t)(b[4] << 8 | b[5]), 0};
         memcpy(&t->beat[j].f, &v, 4);
      }
      t->keys = keys[0];
      for (int j = 0; j < keys[0]; j++) t->key[j] = (uint16_t)(keys[1 + 2 * j] << 8 | keys[2 + 2 * j]);
      t->in.hold = (uint16_t)(s[0] << 8 | s[1]); t->in.x = (int8_t)s[2]; t->in.y = (int8_t)s[3];
      t->frame = f + 1;
      __sync_synchronize();
      sEnd[r] = f + 1;
      s = next;
   }
   return s;
}

uint32_t port_build_number(void)
{
   static uint32_t n;
   if (!n) n = port_cfg("oudebuild") ? BUILD_NUMBER - 1 : BUILD_NUMBER; // "oudebuild": a test
   return n;
}

static int others(void) { return sMask & ~sGone & ~(1 << port_net_me); } // still in the game, without me

// Kinds of data, the first byte: 1 the buttons, 2 in the menu or loading, 3 it leaves, 4 someone has left. The second: who, by
// place for 2 and 3 and by number for 1 and 4.
// 1: my clock, of each player: their clock as last heard, how many inputs I have; my first frame, count, checked frame + 1,
//    its hash, inputs
static int data(uint8_t *p)
{
   int n = head(p, 3);
   if (!sReady) { // still in the menu, or loading
      const NetLobby *l = &sLobby;
      p[n++] = 2; p[n++] = (uint8_t)sPlace;
      p[n++] = l->level; p[n++] = l->who; p[n++] = l->ok; p[n++] = l->emote; p[n++] = l->start;
      for (int i = 0; i < PLAYERS; i++) p[n++] = l->chars[i];
      p[n++] = l->names;
      put32(p + n, port_me.id); n += 4;
      put32(p + n, now_ms()); n += 4;
      for (int i = 0; i < PLAYERS; i++, n += 4) put32(p + n, sTheirClock[i]);
      n += put_name(p + n, port_me.name);
      p[n++] = 'B'; put32(p + n, port_build_number()); // after the name: older versions do not look there
      n += 4;
      p[n++] = 'S'; put32(p + n, l->skin); // the character of the workshop, 0: none
      return n + 4;
   }
   int me = port_net_me, there = others();
   uint32_t end = sEnd[me], from = end, h = sHashLast;
   for (int i = 0; i < PLAYERS; i++) if (there >> i & 1 && sAcked[i] < from) from = sAcked[i];
   if (end - from > MOST) end = from + MOST;
   p[n++] = 1; p[n++] = (uint8_t)me;
   put32(p + n, now_ms()); n += 4;
   for (int i = 0; i < PLAYERS; i++, n += 4) put32(p + n, sTheirClock[i]);
   for (int i = 0; i < PLAYERS; i++, n += 4) put32(p + n, sEnd[i]);
   put32(p + n, from); n += 4;
   uint8_t *count = p + n++;
   put32(p + n, h); n += 4;
   put32(p + n, h ? sHashes[(h - 1) % RING] : 0); n += 4;
   for (uint32_t f = from; f < end; f++) {
      const Slot *s = &sSlots[me][f % RING];
      if (n + SLOT_SIZE(s) > PACKET) { end = f; break; }
      n += put_slot(p + n, s);
   }
   *count = (uint8_t)(end - from);
   uint32_t value, kind;
   static uint32_t turn;
   if (sShowLeft && turn++ & 1) { // in turn with the other: the objects of the frame that was not the same
      if (port_sync_kept(sShowNext >> 1, sShowNext & 1, &value, &kind)) {
         p[n++] = 'L'; p[n++] = 'D';
         p[n++] = (uint8_t)(sShowFrame >> 8); p[n++] = (uint8_t)sShowFrame;
         p[n++] = (uint8_t)(sShowNext >> 8); p[n++] = (uint8_t)sShowNext;
         put32(p + n, value); n += 4;
         p[n++] = (uint8_t)(kind >> 8); p[n++] = (uint8_t)kind;
         sShowNext++;
      } else { sShowNext = 0; sShowLeft--; }
   } else if (sTell[0]) for (int i = 0; i < TELL; i++) p[n++] = sTell[i];
   return n;
}

// 4: who have left, how far I had the buttons of each of them; then of one of them: number, first frame, count, inputs
static int gone_data(uint8_t *p)
{
   static int turn;
   int n = head(p, 3), me = port_net_me, there = others();
   p[n++] = 4; p[n++] = (uint8_t)me; p[n++] = (uint8_t)sGone;
   for (int i = 0; i < PLAYERS; i++, n += 4) put32(p + n, sGoneEnd[i][me]);
   for (int k = 0; k < PLAYERS; k++) {
      int r = (turn + k) % PLAYERS;
      if (!(sGone >> r & 1)) continue;
      uint32_t from = sEnd[r], end = sEnd[r];
      for (int i = 0; i < PLAYERS; i++) if (there >> i & 1 && sGoneEnd[r][i] < from) from = sGoneEnd[r][i];
      if (from == end) continue;
      if (end - from > MOST) end = from + MOST;
      turn = r + 1;
      p[n++] = (uint8_t)r;
      put32(p + n, from); n += 4;
      uint8_t *count = p + n++;
      uint32_t f = from;
      for (; f < end && n + SLOT_SIZE(&sSlots[r][f % RING]) <= PACKET; f++) n += put_slot(p + n, &sSlots[r][f % RING]);
      *count = (uint8_t)(f - from);
      break;
   }
   return n;
}

static void gone(int r, const char *why)
{
   if (!(sMask >> r & 1) || sGone >> r & 1 || r == port_net_me) return;
   sGoneEnd[r][port_net_me] = sEnd[r];
   __sync_synchronize();
   sGone |= 1 << r;
   WHBLogPrintf("[net] player %d has left (%s), buttons up to %u", r + 1, why, (unsigned)sEnd[r]);
}
static void settle(void) // which frame is the first without them
{
   for (int r = 0; r < PLAYERS; r++) {
      if (!(sGone >> r & 1) || sCut[r] != NONE) continue;
      uint32_t most = sGoneEnd[r][port_net_me];
      int all = others(), told = 1;
      for (int i = 0; i < PLAYERS; i++) if (all >> i & 1) { if (sGoneEnd[r][i] == NONE) told = 0; else if (sGoneEnd[r][i] > most) most = sGoneEnd[r][i]; }
      if (!told) continue;
      sCut[r] = most;
      WHBLogPrintf("[net] player %d is out from frame %u on", r + 1, (unsigned)most);
   }
}

static void trip(int i, uint32_t echo)
{
   if (!echo) return;
   uint32_t r = now_ms() - echo;
   if (r >= 5000) return;
   sRtt[i] = sRtt[i] ? (sRtt[i] * 7 + r) / 8 : r + !r;
   sTrips[i][r / 8 < TRIPS ? r / 8 : TRIPS - 1]++;
}

static void heard(const uint8_t *p, int n)
{
   const uint8_t *q = p + HEAD, *stop = p + n;
   if (n < HEAD + 2 || q[1] >= PLAYERS) return;
   int who = q[1];
   if (q[0] == 3 || q[0] == 2) {
      if (who == sPlace) return;
      if (q[0] == 3) { // it leaves
         if (sLobbyHeard[who] && !sStarted) WHBLogPrintf("[net] place %d is free again", who + 1);
         sLobbyHeard[who] = 0;
         if (sStarted && sNumber[who] >= 0) gone(sNumber[who], "goodbye");
         return;
      }
      if (sStarted || n < HEAD + 41) { if (sStarted && sNumber[who] >= 0) sHeard[sNumber[who]] = OSGetSystemTime(); return; }
      NetLobby *l = &sTheirLobby[who];
      l->level = q[2]; l->who = q[3]; l->ok = q[4]; l->emote = q[5];
      memcpy(l->chars, q + 7, PLAYERS);
      l->names = q[11];
      l->is.id = get32(q + 12);
      sTheirClock[who] = get32(q + 16);
      if (sPlace >= 0) trip(who, get32(q + 20 + 4 * sPlace));
      get_name(q + 36, stop, l->is.name);
      const uint8_t *b = q + 37 + q[36];
      l->build = stop - b >= 5 && b[0] == 'B' ? get32(b + 1) : 0;
      l->skin = stop - b >= 10 && b[5] == 'S' ? get32(b + 6) : 0;
      __sync_synchronize();
      l->start = q[6];
      sLobbyHeard[who] = OSGetSystemTime();
      return;
   }
   int me = port_net_me;
   if (!sStarted || who == me || !(sMask >> who & 1)) return;
   if (q[0] == 4 && n >= HEAD + 19) {
      int left = q[2];
      if (left >> me & 1) { for (int i = 0; i < PLAYERS; i++) if (i != me && !(left >> i & 1)) gone(i, "went on without me"); return; }
      if (sGone >> who & 1) return;
      for (int i = 0; i < PLAYERS; i++) if (left >> i & 1 && i != who) { gone(i, "the others say so"); sGoneEnd[i][who] = get32(q + 3 + 4 * i); }
      if (n > HEAD + 24 && q[19] < PLAYERS && sGone >> q[19] & 1) get_slots(q[19], get32(q + 20), q[24], q + 25, stop);
      return;
   }
   if (q[0] != 1 || n < HEAD + 51 || sGone >> who & 1) return;
   int count = q[42];
   if (count > MOST) return;
   sHeard[who] = OSGetSystemTime();
   sTheirReady[who] = 1;
   sTheirClock[who] = get32(q + 2);
   trip(who, get32(q + 6 + 4 * me));
   uint32_t ack = get32(q + 22 + 4 * me), hf = get32(q + 43), hash = get32(q + 47);
   if (ack > sAcked[who] && ack <= sEnd[me]) sAcked[who] = ack;
   const uint8_t *more = get_slots(who, get32(q + 38), count, q + 51, stop);
   if (!more) return;
   if (stop - more == TELL && more[0] == 'L' && more[1] == 'T' && more[2] != sToldNumber[who]) {
      sToldLate[who] = more[3 + me]; sToldSpare[who] = more[7 + me];
      sToldTime[who] = more[11];
      __sync_synchronize();
      sToldNumber[who] = more[2];
   }
   if (stop - more == TELL && more[0] == 'L' && more[1] == 'D' && sShown && (uint32_t)(more[2] << 8 | more[3]) == (sShowFrame & 0xFFFF))
      port_sync_theirs(who + 1, (uint32_t)(more[4] << 8 | more[5]) >> 1, more[5] & 1, get32(more + 6), (uint32_t)(more[10] << 8 | more[11]));
   uint32_t *hashes = sTheirHash[who], *frames = sTheirHashFrame[who], *done = &sCompared[who];
   if (hf) { hashes[(hf - 1) % RING] = hash; frames[(hf - 1) % RING] = hf; }
   for (uint32_t last = sHashLast; *done < last; (*done)++) {
      uint32_t i = *done % RING;
      if (frames[i] < *done + 1) { if (hf > *done + 1) continue; break; } // not told, or not yet
      if (frames[i] != *done + 1 || sHashFrame[i] != *done + 1) continue;
      sChecked = *done + 1;
      if (*done < sApartFrom) sApart[who] = 0;
      else if (sHashes[i] != hashes[i]) {
         sApart[who]++;
         sApartLast[who] = *done;
         if (sApart[who] >= port_net_apart) { port_net_apart_last = *done; port_net_apart = sApart[who]; }
      } else if (sApart[who] && *done - sApartLast[who] > 90) {
         if (sApart[who] >= port_net_apart) port_net_apart = 0;
         sApart[who] = 0;
      }
      if (sHashes[i] == hashes[i]) continue;
      uint32_t since = *done - sBadLast;
      sBad++;
      sBadLast = *done;
      if (port_net_desync && (since < 120 || sShowLeft || sShown >= 8)) continue; // the same one still, or enough of them
      port_net_desync = *done + 1;
      sShown++;
      sShowFrame = *done; sShowNext = 0; sShowLeft = 3;
      WHBLogPrintf("[net] NOT THE SAME any more at frame %u: %08x here, %08x at player %d", (unsigned)*done, (unsigned)sHashes[i], (unsigned)hashes[i], who + 1);
      port_sync_different(*done);
   }
}

static void bye(int sock, uint8_t *out) // to the others, and to the server
{
   for (int i = 0; i < 3 && sPlace >= 0; i++) {
      int n = head(out, 3);
      out[n++] = 3;
      out[n++] = (uint8_t)sPlace;
      to_server(sock, out, n);
      if (i < 2) OSSleepTicks(OSMillisecondsToTicks(15));
   }
   for (int i = 0; i < 2; i++) to_server(sock, out, head(out, 5));
   if (sWs) { OSSleepTicks(OSMillisecondsToTicks(30)); ws_flush(); ws_close("left"); }
}

// The menu asks the server what there is: public rooms, where friends are, an invitation
static uint32_t sLookToken;
static void look_ask(int sock)
{
   static uint8_t out[PACKET];
   int n = HEAD, count = 0;
   memset(out, 0, sizeof(out));
   memcpy(out, "RYO1\6LOOK  ", 11);
   if (!sLookToken) sLookToken = (uint32_t)OSGetTime() * 2654435761u | 1;
   put32(out + 11, sLookToken);
   out[n++] = NET_RELEASE; out[n++] = NET_VERSION;
   put32(out + n, port_me.id); n += 4;
   n += put_name(out + n, port_me.name);
   uint8_t *many = out + n++;
   for (int i = 0; i < port_friend_count && i < FRIENDS; i++, count++, n += 4) put32(out + n, port_friends[i].id);
   *many = (uint8_t)count;
   sendto(sock, out, n < 1000 ? 1000 : n, 0, (struct sockaddr *)&sServer, sizeof(sServer)); // the answer is not longer than this
}

// The leaderboard
static struct { volatile int on, kind; volatile uint32_t tag, since, asked; } sBoard;
static NetBoard sBoards[2];
static volatile int sBoardAt, sBoardHeard;
static uint8_t sScore[12 + 8 * PLAYERS];
static volatile int sScoreSize, sScoreTries;
static void board_ask(int sock)
{
   static uint8_t out[700];
   int n = HEAD;
   memset(out, 0, sizeof(out));
   memcpy(out, "RYO1\13SCORES", 11);
   if (!sLookToken) sLookToken = (uint32_t)OSGetTime() * 2654435761u | 1;
   put32(out + 11, sLookToken);
   out[n++] = NET_RELEASE; out[n++] = NET_VERSION;
   put32(out + n, port_me.id);
   put32(out + n + 4, sBoard.tag);
   out[n + 8] = (uint8_t)sBoard.kind;
   sBoard.asked = now_ms();
   sendto(sock, out, sizeof(out), 0, (struct sockaddr *)&sServer, sizeof(sServer)); // the answer is not longer than this
}
static void board_heard(const uint8_t *p, int n)
{
   const uint8_t *q = p + HEAD, *stop = p + n;
   if (stop - q < 14 || get32(q) != sBoard.tag || q[4] != sBoard.kind) return;
   NetBoard *b = &sBoards[!sBoardAt];
   memset(b, 0, sizeof(*b));
   b->tag = get32(q); b->kind = q[4];
   b->total = q[5] << 8 | q[6]; b->mine = q[7] << 8 | q[8]; b->myValue = get32(q + 9);
   int rows = q[13];
   q += 14;
   for (int i = 0; i < rows && i < RANKS; i++) {
      NetRank *k = &b->row[i];
      if (stop - q < 7 || q[6] > PLAYERS) break;
      k->rank = q[0] << 8 | q[1]; k->value = get32(q + 2); k->names = q[6];
      q += 7;
      int j = 0;
      for (int len; j < k->names && (len = get_name(q, stop, k->name[j])); j++) q += len;
      if (j < k->names) break;
      b->rows++;
   }
   __sync_synchronize();
   sBoardAt = !sBoardAt;
   sBoardHeard = 1;
}
void port_net_board(int on, uint32_t tag, int kind)
{
   if (on == sBoard.on && tag == sBoard.tag && kind == sBoard.kind) return;
   sBoard.on = 0;
   __sync_synchronize();
   sBoard.tag = tag; sBoard.kind = kind; sBoard.asked = 0; sBoard.since = now_ms();
   sBoardHeard = 0;
   __sync_synchronize();
   sBoard.on = on;
}
const NetBoard *port_net_boarded(void)
{
   const NetBoard *b = &sBoards[sBoardAt];
   return sBoardHeard && b->tag == sBoard.tag && b->kind == sBoard.kind ? b : NULL;
}
int port_net_board_silent(void) { return sBoard.on && !sBoardHeard && now_ms() - sBoard.since > 6000; }
void port_net_score(uint32_t tag, uint32_t frames, int share, const int lums[PLAYERS], const int hits[PLAYERS])
{
   uint8_t *q = sScore;
   sScoreSize = 0;
   __sync_synchronize();
   *q++ = NET_RELEASE; *q++ = NET_VERSION; *q++ = (uint8_t)share;
   put32(q, tag); put32(q + 4, frames); q[8] = (uint8_t)port_net_players; q += 9;
   for (int i = 0; i < port_net_players; i++, q += 8) {
      put32(q, port_net_person[i].id);
      q[4] = (uint8_t)(lums[i] >> 8); q[5] = (uint8_t)lums[i]; q[6] = (uint8_t)(hits[i] >> 8); q[7] = (uint8_t)hits[i];
   }
   sScoreTries = 25;
   __sync_synchronize();
   sScoreSize = (int)(q - sScore);
}

static void look_heard(const uint8_t *p, int n)
{
   const uint8_t *q = p + HEAD, *stop = p + n;
   NetLook *l = &sLook[!sLookAt];
   memset(l, 0, sizeof(*l));
   if (stop - q < 4) return;
   l->total = q[0];
   int rooms = q[1];
   q += 2;
   for (int i = 0; i < rooms; i++) {
      NetRoom r = {{0}, 0, 0, 0, {0}};
      if (stop - q < 10) return;
      memcpy(r.code, q, 6);
      r.players = q[6]; r.size = q[7]; r.level = q[8];
      int k = get_name(q + 9, stop, r.name);
      if (!k) return;
      q += 9 + k;
      if (l->rooms < ROOMS) l->room[l->rooms++] = r;
   }
   if (q >= stop) return;
   int friends = *q++;
   for (int i = 0; i < friends; i++, q += 13) {
      if (stop - q < 13) return;
      if (l->friends == FRIENDS) continue;
      NetSeen *s = &l->seen[l->friends++];
      s->id = get32(q); s->state = q[4]; s->players = q[11]; s->size = q[12];
      if (q[5] != ' ') memcpy(s->code, q + 5, 6);
   }
   if (stop - q > 12 && q[0] == 1 && get_name(q + 11, stop, l->from.name)) { l->from.id = get32(q + 1); memcpy(l->code, q + 5, 6); }
   for (int i = 5; i >= 0; i--) if (l->code[i] == ' ') l->code[i] = 0;
   __sync_synchronize();
   sLookAt = !sLookAt;
   sLooked = OSGetSystemTime();
}
void port_net_look_now(void) { sLookNow = 1; }
const NetLook *port_net_looked(void) { return sLooked && !past(OSGetSystemTime(), sLooked, 9000) ? &sLook[sLookAt] : NULL; }
void port_net_invite(uint32_t id) { sInvite = id; }

static void find_host(void)
{
   struct addrinfo want = {0}, *r = NULL;
   want.ai_family = AF_INET;
   want.ai_socktype = SOCK_DGRAM;
   int e = getaddrinfo(sHost, NULL, &want, &r);
   if (!e && r) sServer.sin_addr = ((struct sockaddr_in *)r->ai_addr)->sin_addr;
   WHBLogPrintf("[net] looking up %s: %s", sHost, !e && r ? inet_ntoa(sServer.sin_addr) : "not found");
   if (r) freeaddrinfo(r);
}

static int sFound;
static uint32_t sAnswered, sAnything; // when the server last said something: in the room, or at all
static void receive(int sock, uint8_t *in, int size)
{
   for (;;) {
      struct sockaddr_in from = sServer;
      socklen_t len = sizeof(from);
      int n = sWs ? ws_get(in, size) : recvfrom(sock, in, (size_t)size, MSG_DONTWAIT, (struct sockaddr *)&from, &len);
      if (n < HEAD) { if (sWs && n) continue; break; }
      if (memcmp(in, "RYO1", 4)) continue;
      uint32_t token = get32(in + 11);
      if (sFind && !sFound && (((in[4] == 2 || in[4] == 4) && token == sToken) || ((in[4] == 7 || in[4] == 12) && token == sLookToken))) {
         sFound = 1;
         sServer.sin_addr = from.sin_addr;
         WHBLogPrintf("[net] found a server: %s", inet_ntoa(from.sin_addr));
      }
      if (from.sin_addr.s_addr != sServer.sin_addr.s_addr) continue;
      sAnything = now_ms();
      if (in[4] == 7) { if (token == sLookToken) look_heard(in, n); continue; }
      if (in[4] == 12) { if (token == sLookToken) board_heard(in, n); continue; }
      if (!sInRoom || memcmp(in + 5, sRoom, 6)) continue;
      sAnswered = now_ms();
      if (in[4] != 3 && token != sToken) continue; // for the room before
      if (in[4] == 10 && n >= HEAD + 5 && sScoreSize && !memcmp(in + HEAD, sScore + 3, 4)) {
         if (in[HEAD + 4] != 2) { WHBLogPrintf("[net] the score %s", in[HEAD + 4] ? "is on the leaderboard" : "does not count"); sScoreSize = 0; }
         continue;
      }
      if (in[4] == 2 && n >= HEAD + 2 && in[HEAD] < PLAYERS) {
         port_net_new = n >= HEAD + 5; // an older server has rooms for two, without a list
         port_net_size = port_net_new ? in[HEAD + 2] : 2;
         port_net_kind = port_net_new ? in[HEAD + 4] : ROOM_CODE;
         if (sPlace < 0) { // who you are stays, also if the server restarts during the game and counts again
            WHBLogPrintf("[net] in room %s as player %d, %d places", sRoom, in[HEAD] + 1, port_net_size);
            sPlace = in[HEAD];
            if (!sStarted) port_net_me = sPlace;
         }
         if (port_net_state < NET_ROOM) port_net_state = NET_ROOM;
      } else if (in[4] == 4 && port_net_state < NET_PLAYING && sPlace < 0) {
         port_net_reason = n > HEAD ? in[HEAD] : 0;
         if (port_net_state != NET_REFUSED) WHBLogPrintf("[net] refused, reason %d", port_net_reason);
         port_net_state = NET_REFUSED;
      } else if (in[4] == 3) {
         heard(in, n);
      }
   }
}

// Nothing comes in any more while the server is there: the way back through the router can be gone, or the socket stuck.
// A new socket gets a new way back; the server knows this console by its number, also in the middle of a level.
static int new_socket(int sock)
{
   int s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
   WHBLogPrintf("[net] nothing from the server for %u ms: a new connection%s", (unsigned)(now_ms() - sAnything), s < 0 ? " can't be made" : "");
   sAnything = now_ms();
   if (s < 0) return sock;
   close(sock);
   if (sHost[0]) find_host(); // it can have another address now
   sAnything = now_ms();
   return s;
}

static int net_main(int argc, const char **argv)
{
   socket_lib_init();
   int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
   static uint8_t out[PACKET + 64], in[PACKET + 164];
   uint32_t scored = 0, sent = 0, joined = 0, sentEnd = 0, asked = 0, goneSent = 0;
   if (sock < 0) { WHBLogPrintf("[net] no socket"); return 0; }
   sAnything = now_ms();
   int yes = 1;
   if (sFind && setsockopt(sock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes)) < 0) WHBLogPrintf("[net] can't ask the whole network");
   while (!port_closing) {
      if (!sInRoom) {
         if (!sLeft) {
            bye(sock, out);
            port_net_me = sPlace = -1;
            sLeft = 1;
         }
         joined = 0;
         sAnswered = now_ms();
      }
      if (!sInRoom && (!sLooking || sWs)) { sAnything = now_ms(); OSSleepTicks(OSMillisecondsToTicks(10)); continue; }
      if (sHost[0] && !sServer.sin_addr.s_addr) {
         find_host();
         if (!sServer.sin_addr.s_addr) { OSSleepTicks(OSMillisecondsToTicks(1000)); continue; }
      }
      if (sLooking && !sWs && !sStarted && (sLookNow || now_ms() - asked > 2000)) {
         sLookNow = 0;
         asked = now_ms();
         look_ask(sock);
      }
      if (sLooking && !sWs && !sStarted && sBoard.on && now_ms() - sBoard.since > 200 && (!sBoard.asked || now_ms() - sBoard.asked > (sBoardHeard ? 15000u : 1500u))) board_ask(sock);
      if (!sWs && !sFind && sServer.sin_addr.s_addr) {
         receive(sock, in, sizeof(in));
         if (now_ms() - sAnything > (sInRoom ? 3000u : 7000u)) { sock = new_socket(sock); joined = 0; } // the menu asks only once in 2 seconds
      }
      if (!sInRoom) { receive(sock, in, sizeof(in)); OSSleepTicks(OSMillisecondsToTicks(10)); continue; }
      if (sWs && sWsSock >= 0 && now_ms() - sAnswered > 8000) ws_close("silent"); // the server answers each join
      if (sWs && sWsSock < 0) {
         if (!ws_open()) { OSSleepTicks(OSMillisecondsToTicks(1000)); continue; }
         joined = 0;
         sAnswered = now_ms();
      }
      receive(sock, in, sizeof(in));
      uint32_t t = now_ms();
      if (!joined || t - joined > (sWs ? 3000 : 1000)) { // also keeps the way back through the router open
         joined = t;
         if (sFound && port_net_state < NET_ROOM && t - sAnswered > 3000) { // it is gone, or has another address now
            sFound = 0;
            sServer.sin_addr.s_addr = INADDR_BROADCAST;
         }
         int n = head(out, 1);
         out[n++] = NET_RELEASE; out[n++] = NET_VERSION;
         out[n++] = sWish.size; out[n++] = sWish.kind;
         out[n++] = (uint8_t)(sWish.make | (sStarted ? 2 : 0) | (sWish.again ? 4 : 0));
         out[n++] = sPlace >= 0 ? (uint8_t)sPlace : sWish.want;
         out[n++] = sWish.level;
         put32(out + n, port_me.id); n += 4;
         n += put_name(out + n, port_me.name);
         to_server(sock, out, n);
      }
      if (sScoreSize && sPlace >= 0 && t - scored > 800) {
         int n = head(out, 9), size = sScoreSize;
         scored = t;
         memcpy(out + n, sScore, (size_t)size);
         to_server(sock, out, n + size);
         if (--sScoreTries <= 0) { WHBLogPrintf("[net] the score was not taken"); sScoreSize = 0; }
      }
      if (sInvite && sPlace >= 0) {
         int n = head(out, 8);
         put32(out + n, sInvite);
         sInvite = 0;
         to_server(sock, out, n + 4);
      }
      if (sStarted) {
         int drop = sDrop;
         sDrop &= ~drop;
         for (int i = 0; i < PLAYERS; i++) if (drop >> i & 1) gone(i, "not heard any more");
         settle();
         if (sGone && others() && t - goneSent >= 20) { goneSent = t; to_server(sock, out, gone_data(out)); }
      }
      uint32_t end = sStarted ? sEnd[port_net_me] : 0;
      if (sPlace >= 0 && (end != sentEnd || t - sent >= (sWs ? sReady ? 100 : 250 : sReady ? 10 : 50))) { // nothing gets lost in a WebSocket: no need to repeat
         sentEnd = end;
         sent = t;
         to_server(sock, out, data(out));
      }
      OSSleepTicks(OSMillisecondsToTicks(2));
   }
   bye(sock, out);
   close(sock);
   return 0;
}

static void thread_start(void)
{
   static int started;
   if (started++) return;
   OSCreateThread(&sThread, (OSThreadEntryPointFn)net_main, 0, NULL, sStack + sizeof(sStack), sizeof(sStack), 10, OS_THREAD_ATTRIB_AFFINITY_CPU0);
   OSSetThreadName(&sThread, "Rayman online");
   OSResumeThread(&sThread);
}
void port_net_look(int on)
{
   if (on && !sLooking) sLookNow = 1;
   sLooking = on;
   if (on && port_net_server()) thread_start();
}

int port_net_server(void) { return sFind || sHost[0] || (sServer.sin_addr.s_addr && sServer.sin_addr.s_addr != INADDR_NONE); }

void port_net_room_level(int level) { sWish.level = (uint8_t)level; }
void port_net_join(const char *room, NetWish w)
{
   while (!sLeft && !port_closing) OSSleepTicks(OSMillisecondsToTicks(5)); // the network thread is done with the room before
   memset(sRoom, ' ', 6);
   memcpy(sRoom, room, strlen(room) < 6 ? strlen(room) : 6);
   sToken = (uint32_t)OSGetTime() * 2654435761u ^ (uint32_t)(OSGetTime() >> 20);
   sWish = w;
   memset(&sLobby, 0, sizeof(sLobby));
   memset(sTheirLobby, 0, sizeof(sTheirLobby));
   sLobby.level = sLobby.who = 0xFF;
   sStarted = sMask = sGone = sDrop = sReady = 0; // nothing of the game before
   for (int i = 0; i < PLAYERS; i++) {
      sLobbyHeard[i] = sHeard[i] = 0;
      sTheirReady[i] = 0;
      sEnd[i] = sAcked[i] = sCompared[i] = sTheirClock[i] = sRtt[i] = 0;
      sCut[i] = NONE;
      for (int j = 0; j < PLAYERS; j++) sGoneEnd[i][j] = NONE;
      for (int j = 0; j < TRIPS; j++) sTrips[i][j] = 0;
   }
   sHashLast = port_net_desync = 0;
   sShowLeft = sShown = 0;
   sBad = sChecked = 0;
   port_net_apart = port_net_apart_last = sApartFrom = 0;
   for (int i = 0; i < PLAYERS; i++) sApart[i] = sApartLast[i] = 0;
   for (int i = 0; i < PLAYERS; i++) sToldNumber[i] = sToldSeen[i] = sToldTime[i] = sLate[i] = 0, sSpare[i] = 255;
   for (int i = 0; i < TELL; i++) sTell[i] = 0;
   memset(sSlots, 0, sizeof(sSlots));
   memset(sHashFrame, 0, sizeof(sHashFrame));
   memset(sTheirHashFrame, 0, sizeof(sTheirHashFrame));
   sFrameDone = 0;
   sKeyCount = sBothCount = sFreedCount = 0;
   memset(sStuck, 0, sizeof(sStuck));
   sInvite = 0;
   port_net_me = sPlace = -1;
   port_net = 1;
   port_net_state = NET_SEARCHING;
   __sync_synchronize();
   sLeft = 0;
   sInRoom = 1;
   thread_start();
}

void port_net_leave(void)
{
   if (!sInRoom) return;
   sInRoom = 0; // the network thread says goodbye
   port_net = 0;
   port_net_state = NET_OFF;
}

void port_net_lobby_mine(const NetLobby *m) { uint8_t start = m->start; NetLobby l = *m; l.start = 0; if (!start) { sLobby = l; return; } sLobby = l; __sync_synchronize(); sLobby.start = start; }
int port_net_lobby_theirs(int place, NetLobby *t)
{
   if (place < 0 || place >= PLAYERS || !sLobbyHeard[place] || past(OSGetSystemTime(), sLobbyHeard[place], 6000)) return 0;
   *t = sTheirLobby[place];
   return 1;
}
int port_net_trip(int place) { return place >= 0 && place < PLAYERS && sRtt[place] ? (int)sRtt[place] : -1; }
int port_net_bars(int player)
{
   if (player == port_net_me) return 3;
   int t = port_net_trip(player);
   if (sStarted && (sGone >> player & 1 || (sHeard[player] && past(OSGetSystemTime(), sHeard[player], 1000)))) return 0;
   return t < 0 ? 2 : t < 90 ? 3 : t < 170 ? 2 : 1;
}

// All places of the room that take part are numbered from 0 on, in the same way on each console
void port_net_start(int mask)
{
   static NetPerson who[PLAYERS];
   int n = 0, me = 0;
   sScoreSize = 0;
   uint32_t far = 0;
   memset(who, 0, sizeof(who));
   for (int i = 0; i < PLAYERS; i++) {
      sNumber[i] = -1;
      if (mask >> i & 1 && i != sPlace && sRtt[i] > far) far = sRtt[i];
      sRtt[i] = 0;
      sTheirClock[i] = 0;
      if (!(mask >> i & 1)) continue;
      if (i == sPlace) me = n;
      who[n] = i == sPlace ? port_me : sTheirLobby[i].is;
      sHeard[n] = OSGetSystemTime();
      sNumber[i] = (int8_t)n++;
   }
   memcpy(port_net_person, who, sizeof(who));
   port_net_players = n;
   port_net_me = me;
   sMask = (1 << n) - 1;
   int ahead = (int)(far / 2 + 12 + 16) / 17 + 1; // as choose_delay
   if (ahead > DELAY_MAX) ahead = DELAY_MAX;
   sDelay = ahead > sDelayMin ? ahead : sDelayMin; // not what the level before ended with, with others perhaps
   __sync_synchronize();
   sStarted = 1;
   WHBLogPrintf("[net] in the room %u ms there and back: buttons go %d frames ahead", (unsigned)far, sDelay);
   WHBLogPrintf("[net] the game begins with %d players, this is player %d", n, me + 1);
   for (int i = 0; i < n; i++) {
      char name[NAME];
      int k = 0;
      for (; k < NAME - 1 && who[i].name[k]; k++) name[k] = who[i].name[k] < 32 || who[i].name[k] > 126 ? '?' : (char)who[i].name[k];
      name[k] = 0;
      WHBLogPrintf("[net] player %d is called %s", i + 1, name);
   }
}
int port_net_there(int player, uint32_t f) { return sMask >> player & 1 && !(sCut[player] != NONE && f >= sCut[player]); }
int port_net_lead(uint32_t f)
{
   for (int i = 0; i < PLAYERS; i++) if (port_net_there(i, f)) return i;
   return 0;
}
void port_net_drop(int mask) { sDrop |= mask & ~(1 << port_net_me); }

// Reads the settings. Returns whether they name a room, so that the menu is not needed (tests).
int port_net_init(int join)
{
   FILE *f = fopen("fs:/vol/external01/rayman/online.txt", "r");
   char line[120], v[80], room[7] = "";
   int d;
   while (f && fgets(line, sizeof(line), f)) {
      if (sscanf(line, " server = ws://%79[0-9A-Za-z.-]", v) == 1) {
         const char *p = strstr(line, "://") + 3 + strlen(v);
         sWs = 1;
         sPort = *p == ':' ? atoi(p + 1) : 80;
         strcpy(sHost, v);
         if ((p = strchr(p, '/'))) sscanf(p, "%39[0-9A-Za-z/._-]", sWsPath);
         int k = (int)strlen(sWsPath);
         if (k && sWsPath[k - 1] == '/') sWsPath[k - 1] = 0;
      }
      else if (strstr(line, "wss://")) WHBLogPrintf("[net] wss:// is not possible on the console, use ws://");
      else if (sscanf(line, " server = %79[0-9A-Za-z.-]:%d", v, &sPort) >= 1) {
         if (!strcasecmp(v, "lan")) sFind = 1; // a server of your own, in the same network
         else if (v[strspn(v, "0123456789.")]) strcpy(sHost, v); // a name
         else sServer.sin_addr.s_addr = inet_addr(v);
      }
      else if (sscanf(line, " room = %6[A-Z0-9]", v) == 1) strcpy(room, v);
      else if (sscanf(line, " delay = %d", &d) == 1 && d >= 1 && d <= 15) sDelay = sDelayMin = d;
   }
   if (f) fclose(f);
   if (!port_net_server()) { strcpy(sHost, SERVER); sPort = SERVER_PORT; }
   if (sFind) { sServer.sin_addr.s_addr = port_cfg("findlocal") ? inet_addr("127.0.0.1") : INADDR_BROADCAST; } // Cemu can't send to all
   sServer.sin_family = AF_INET;
   sServer.sin_port = htons((uint16_t)sPort);
   WHBLogPrintf("[net] server %s:%d, room %s, delay %d", sFind ? "in the network" : sHost[0] ? sHost : inet_ntoa(sServer.sin_addr), sPort, room, sDelay);
   if (!join || !port_net_server() || strlen(room) < 4) return 0;
   port_net_join(room, (NetWish){2, ROOM_CODE, 0, 1, 0xFF, 0}); // whoever is first makes it
   return 1;
}

// The game's thread, before the first frame: until the other consoles are there too
void port_net_begin(void)
{
   int irq = port_irq_enable_for_block();
   while (sPlace < 0 && !port_closing && port_net_state != NET_REFUSED) OSSleepTicks(OSMillisecondsToTicks(2));
   if (!sStarted) { // a test, without the menu
      NetLobby t;
      while (!port_net_lobby_theirs(!sPlace, &t) && !port_closing) OSSleepTicks(OSMillisecondsToTicks(2));
      port_net_start(3);
   }
   int me = port_net_me;
   for (int i = 0; i < sDelay; i++) { sSlots[me][i].in = (NetInput){0, 0, 0}; sSlots[me][i].frame = (uint32_t)i + 1; }
   BeatOp beats[BEAT_OPS];
   int n = port_beat_begin(beats);
   if (n && me == 0) { memcpy(sSlots[me][0].beat, beats, sizeof(beats)); sSlots[me][0].beats = (uint8_t)n; }
   __sync_synchronize();
   sEnd[me] = (uint32_t)sDelay;
   sReady = 1;
   WHBLogPrintf("[net] level loaded, waiting for the other players");
   for (int told = 0; !port_closing && port_net_state != NET_REFUSED;) {
      int wait = 0, there = others();
      for (int i = 0; i < PLAYERS; i++) {
         if (!(there >> i & 1) || sTheirReady[i]) continue;
         wait = 1;
         if (past(OSGetSystemTime(), sHeard[i], LOST_MS)) port_net_drop(1 << i);
      }
      if (!wait) break;
      if (++told % 5000 == 0) WHBLogPrintf("[net] still waiting, there: %x", there);
      OSSleepTicks(OSMillisecondsToTicks(2));
   }
   port_net_state = port_net_state == NET_REFUSED ? NET_REFUSED : NET_PLAYING;
   for (int i = 0; i < PLAYERS; i++) if (others() >> i & 1) WHBLogPrintf("[net] player %d is ready, %u ms there and back", i + 1, (unsigned)sRtt[i]);
   port_irq_restore_after_block(irq);
}

// "Is it loaded?" gives another answer on each console, so the game gets the answer all have: what is ready here goes
// along with the buttons, and counts from the frame in which all have said so. key: which question it is.
int port_net_ready(uint16_t key, int here)
{
   if (!port_net || port_net_state != NET_PLAYING) return here;
   int i = 0;
   while (i < sKeyCount && sKeys[i] != key) i++;
   if (here && i == sKeyCount && i < READY_KEYS) sKeys[sKeyCount++] = key;
   for (i = 0; i < sBothCount; i++) if (sBothReady[i] == key) return 1;
   for (i = 0; i < sFreedCount; i++) if (sFreed[i] == key >> 8) return 1;
   return 0;
}

// The consoles are not quite the same any more, and then ask it for a place that is not quite the same: none gets its
// answer, and all would stay on the black screen of a door for good. The high byte of a key is where it is asked,
// without the place: that counts after half a second, and after 15 seconds what not all consoles ask. All see the same
// questions in the same frame, so all go on in the same frame.
static void free_stuck(uint32_t f, const Slot *const *a, int n) // of each player who is there
{
   sFreedCount = 0;
   uint8_t seen[PLAYERS * READY_KEYS];
   int kinds = 0;
   for (int p = 0; p < n; p++) for (int i = 0; i < a[p]->keys; i++) {
      uint8_t kind = (uint8_t)(a[p]->key[i] >> 8);
      if (memchr(seen, kind, (size_t)kinds)) continue;
      seen[kinds++] = kind;
      int ask = 0, same = 0;
      for (int q = 0; q < n; q++) for (int k = 0; k < a[q]->keys; k++) if (a[q]->key[k] >> 8 == kind) { ask++; break; }
      for (int k = 0; k < sBothCount; k++) if (sBothReady[k] >> 8 == kind) same = 1;
      if (sStuck[kind].last + 30 < f) sStuck[kind].both = sStuck[kind].one = 0; // another time
      sStuck[kind].last = f;
      if (same) { sStuck[kind].both = sStuck[kind].one = 0; continue; }
      if (ask == n) sStuck[kind].both++;
      sStuck[kind].one++;
      if (sStuck[kind].both < 30 && sStuck[kind].one < 900) continue;
      if (sFreedCount < READY_KEYS) sFreed[sFreedCount++] = kind;
      WHBLogPrintf("[net] frame %u: not asked for the same place, on with it (%02x, %u and %u frames)", (unsigned)f, kind, (unsigned)sStuck[kind].both, (unsigned)sStuck[kind].one);
      sStuck[kind].both = sStuck[kind].one = 0;
   }
}

// How many frames ahead my buttons go. The others tell whether these come in time; that also counts how far the consoles are
// apart, which the time there and back does not show. One that says nothing (an older version) goes by that time.
static void choose_delay(uint32_t f)
{
   static uint32_t begin, waited, good, down;
   static OSTime since;
   OSTime now = OSGetSystemTime();
   // my own time for a frame, without the waiting: when this console is the slow one, a longer way does not help
   uint32_t took = (uint32_t)OSTicksToMicroseconds(now - since), idle = sWaitSum - waited, mine = 0;
   if (f == begin + 120 && took / 1000 > idle) mine = (took - idle * 1000) / 12000; // 0.1 ms
   if (f != begin + 120) good = down = 0;
   begin = f; since = now; waited = sWaitSum;
   for (int i = 0; i < PLAYERS; i++) { sTell[3 + i] = sLate[i]; sTell[7 + i] = sSpare[i]; sLate[i] = 0; sSpare[i] = 255; }
   sTell[11] = (uint8_t)(mine > 255 ? 255 : mine);
   sTell[0] = 'L'; sTell[1] = 'T';
   __sync_synchronize();
   sTell[2]++;

   uint32_t most = 0, late = 0, spare = 255;
   int there = others(), told = 0, silent = 0;
   for (int p = 0; p < PLAYERS; p++) {
      if (!(there >> p & 1)) continue;
      if (sToldNumber[p] != sToldSeen[p]) {
         sToldSeen[p] = sToldNumber[p];
         told++;
         if (sToldLate[p] > late) late = sToldLate[p];
         if (sToldSpare[p] < spare) spare = sToldSpare[p];
      } else if (!sToldSeen[p]) silent = 1;
      uint32_t n = 0, k = 0, sum = 0;
      for (int i = 0; i < TRIPS; i++) n += sTrips[p][i];
      if (n < 30) continue;
      while (k < TRIPS - 1 && (sum += sTrips[p][k]) * 10 < n * 9) k++; // out of ten trips the slowest does not count
      if (k > most) most = k;
      for (int i = 0; i < TRIPS; i++) sTrips[p][i] = 0;
   }
   if (!there || !most) return;
   int trip = (int)((most * 8 + 8) / 2 + 12 + 16) / 17 + 1, want = sDelay, was = sDelay; // half of there and back, and a little
   if (silent || f < 120) { // nothing told yet
      if (trip > sDelay) want = trip;
      else if (trip < sDelay && ++down >= 5) { want = sDelay - 1; down = 0; }
      else if (trip >= sDelay) down = 0;
   } else if (told) {
      if (late >= 3) {
         good = 0;
         if (mine < 180 || port_cfg("cemutest")) want += late >= 12 ? 2 : 1; // 18 ms; Cemu is slower
      } else if (!late && spare >= 2) {
         if (++good >= 2) { want -= spare >= 5 ? 2 : 1; good = 0; } // 4 seconds
      } else good = 0;
      // one more than the way there takes, and no further for the odd late one
      int top = trip >= DELAY_FEEL ? trip : trip + 1;
      if (want > top) { // back down only with room to spare: else the next bad moment is felt at once
         if (want > sDelay) want = sDelay > top ? sDelay : top;
         if (sDelay > top && (sDelay > DELAY_FEEL || (!late && spare >= 1))) want = sDelay - 1;
      }
   }
   if (want < sDelayMin) want = sDelayMin;
   if (want > DELAY_MAX && want > sDelayMin) want = DELAY_MAX;
   sDelay = want;
   if (sDelay != was) WHBLogPrintf("[net] buttons go %d frames ahead, %u ms there and back, late %u, spare %u", sDelay, (unsigned)(most * 8 + 8), (unsigned)late, (unsigned)spare);
}

static int missing(uint32_t f) // whose buttons for this frame are still to come
{
   int m = 0;
   for (int i = 0; i < PLAYERS; i++) if (i != port_net_me && port_net_there(i, f) && sEnd[i] <= f) m |= 1 << i;
   return m;
}

// My buttons as they are now, when frame f begins; then those of all players for frame f.
volatile int port_net_waiting;
volatile uint32_t port_net_waited;
volatile uint32_t port_net_holding; // ms that the button to go on without them, or to stop, is held down
#define HOLD_MS 900                 // someone who was jumping must not send a friend away by it
uint32_t port_pads_look(void); // wii_kpad.c: MM_* held, while the game stands still
int port_net_stop;             // this player has had enough of waiting
void port_net_frame(uint32_t f, NetInput now, NetInput all[PLAYERS])
{
   static uint32_t sCalm;
   if (sCalm > f + 40) sCalm = 0; // another level
   static NetInput last[PLAYERS];
   if (sFrameDone == f + 1) { memcpy(all, last, sizeof(last)); return; } // asked again in the same frame
   int me = port_net_me;
   if (f % 120 == 60) choose_delay(f);
   while (sEnd[me] <= f + (uint32_t)sDelay) {
      Slot *s = &sSlots[me][sEnd[me] % RING];
      s->in = now;
      BeatOp beats[BEAT_OPS];
      int n = port_beat_take(beats);
      memcpy(s->beat, beats, sizeof(beats));
      s->beats = port_net_lead(f) == me ? (uint8_t)n : 0; // the music of player 1 counts
      memcpy(s->key, sKeys, sizeof(sKeys));
      s->keys = (uint8_t)sKeyCount;
      sKeyCount = 0;
      s->frame = sEnd[me] + 1;
      __sync_synchronize();
      sEnd[me] = sEnd[me] + 1;
   }
   for (int i = 0; i < PLAYERS; i++) {
      if (i == me || !port_net_there(i, f)) continue;
      uint32_t spare = sEnd[i] > f ? sEnd[i] - f - 1 : 0;
      if (f < sCalm) continue; // just after the line was gone for a moment: more delay does not help against that
      if (sEnd[i] <= f && sLate[i] < 255) sLate[i]++;
      if (spare < sSpare[i]) sSpare[i] = (uint8_t)spare;
   }
   if (port_net_state == NET_PLAYING && missing(f)) {
      OSTime t0 = OSGetSystemTime(), told = t0;
      int irq = port_irq_enable_for_block(), m, whose = 0;
      uint32_t silent = 0; // how long nothing at all came from them
      uint32_t held = NONE; // what is held already does not count
      OSTime from = t0;
      while ((m = missing(f)) && !port_closing) {
         OSTime at = OSGetSystemTime();
         whose = m; // the last one that came
         for (int i = 0; i < PLAYERS; i++) if (m >> i & 1 && at > sHeard[i]) { uint32_t t = (uint32_t)OSTicksToMilliseconds(at - sHeard[i]); if (t > silent) silent = t; }
         if (past(at, told, 3000)) {
            told = at;
            WHBLogPrintf("[net] waiting for frame %u of players %x: mine up to %u, theirs up to %u %u %u %u", (unsigned)f, m, (unsigned)sEnd[me], (unsigned)sEnd[0], (unsigned)sEnd[1], (unsigned)sEnd[2], (unsigned)sEnd[3]);
         }
         OSSleepTicks(OSMicrosecondsToTicks(300));
         port_net_waited = (uint32_t)OSTicksToMilliseconds(at - t0);
         if (port_net_waited > 700) port_net_waiting = m & ~sGone;
         if (port_net_waited > 3000) { // on without them, or stop
            uint32_t h = port_pads_look() & 3;
            if (held == NONE) held = h ? NONE : 0;
            else if (h != held) { held = h; from = at; }
            port_net_holding = held == NONE || !held ? 0 : (uint32_t)OSTicksToMilliseconds(at - from);
            if (port_net_holding >= HOLD_MS && held == 1) port_net_drop(m);
            if (port_net_holding >= HOLD_MS && held == 2) { port_net_stop = 1; port_net_drop(sMask); }
         }
         for (int i = 0; i < PLAYERS; i++) if (m >> i & 1 && !(sGone >> i & 1) && past(at, sHeard[i], LOST_MS)) port_net_drop(1 << i);
      }
      uint32_t ms = (uint32_t)OSTicksToMilliseconds(OSGetSystemTime() - t0);
      port_net_waiting = 0;
      port_net_holding = 0;
      port_irq_restore_after_block(irq);
      if (silent >= 200) {
         sCalm = f + 40;
         for (int i = 0; i < PLAYERS; i++) if (whose >> i & 1 && sLate[i]) sLate[i]--; // this frame
      }
      sWaits++;
      sWaitMs += ms;
      sWaitSum += ms;
      if (ms > sWorstMs) sWorstMs = ms;
      for (int i = 0; i < PLAYERS; i++) if (whose >> i & 1) sWaitFor[i] += ms;
      if (ms > 250) WHBLogPrintf("[net] frame %u: stood still for %u ms, waiting for player%s%s%s%s; nothing came from there for %u ms", (unsigned)f, (unsigned)ms, whose & 1 ? " 1" : "", whose & 2 ? " 2" : "",
                                 whose & 4 ? " 3" : "", whose & 8 ? " 4" : "", (unsigned)silent);
   }
   const Slot *there[PLAYERS];
   int n = 0;
   for (int i = 0; i < PLAYERS; i++) {
      const Slot *s = &sSlots[i][f % RING];
      int is = port_net_there(i, f) && s->frame == f + 1;
      last[i] = is ? s->in : (NetInput){0, 0, 0};
      if (is) there[n++] = s;
   }
   if (n == 1 && port_net_state == NET_PLAYING) { port_net_state = NET_LOST; WHBLogPrintf("[net] nobody else is there any more at frame %u", (unsigned)f); }
   const Slot *first = &sSlots[port_net_lead(f)][f % RING];
   if (first->frame == f + 1) port_beat_apply(first->beat, first->beats);
   sBothCount = 0;
   for (int i = 0; n && i < there[0]->keys; i++) {
      int have = 1;
      for (int p = 1; p < n; p++) for (int j = 0; j < there[p]->keys; j++) if (there[p]->key[j] == there[0]->key[i]) { have++; break; }
      if (have == n) sBothReady[sBothCount++] = there[0]->key[i];
   }
   free_stuck(f, there, n);
   sFrameDone = f + 1;
   memcpy(all, last, sizeof(last));
   if (f % 300 == 299) {
      uint32_t far = 0;
      for (int i = 0; i < PLAYERS; i++) if (others() >> i & 1 && sRtt[i] > far) far = sRtt[i];
      WHBLogPrintf("[net] frame %u: waited %u times, %u ms, at most %u; there and back %u ms; the same up to frame %u, %u different (last %u)", (unsigned)f, (unsigned)sWaits, (unsigned)sWaitMs,
                   (unsigned)sWorstMs, (unsigned)far, (unsigned)sChecked, (unsigned)sBad, (unsigned)sBadLast);
      sWaits = sWaitMs = sWorstMs = 0;
      for (int i = 0; i < PLAYERS; i++) if (others() >> i & 1)
         WHBLogPrintf("[net] player %d: waited %u ms for, %u ms there and back, a frame takes %u.%u ms there", i + 1, (unsigned)sWaitFor[i], (unsigned)sRtt[i], sToldTime[i] / 10, sToldTime[i] % 10);
      memset(sWaitFor, 0, sizeof(sWaitFor));
      WHBLogPrintf("[net] delay %d; a frame takes %u.%u ms here", sDelay, sTell[11] / 10, sTell[11] % 10);
   }
}

// What the world looked like after frame f, to notice when the two are no longer the same
void port_net_hash(uint32_t f, uint32_t hash)
{
   sHashes[f % RING] = hash;
   sHashFrame[f % RING] = f + 1;
   __sync_synchronize();
   sHashLast = f + 1;
}
