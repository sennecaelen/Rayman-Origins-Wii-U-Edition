// Test for online co-op: do two runs with the same buttons give the same game? "synctest" in port.cfg starts a level
// directly, feeds two players buttons that depend only on the frame number, and records every object of every frame.
#include <coreinit/debug.h>
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <coreinit/memdefaultheap.h>
#include <whb/log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lobby.h"
#include "mainmenu.h"
#include "net.h"
#include "workshop.h"
#include "port.h"

#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")

static uint32_t sPart, sPartMost; // what the places in the picture hold, in this frame: a handful means an empty level
int port_string_empty_game(void *string);
STUB(port_string_empty_game, "0xDEAD0016");
void *port_string_set_game(void *string, const char *text);
STUB(port_string_set_game, "0xDEAD0017");
void port_frame_game(void *worlds);
STUB(port_frame_game, "0xDEAD0018");
void port_actor_game(void *actor);
STUB(port_actor_game, "0xDEAD0019");

void port_main_player_game(void *gm, uint32_t player);
STUB(port_main_player_game, "0xDEAD001A");

void port_play_mode_game(void *gm, int on);
STUB(port_play_mode_game, "0xDEAD001B");

#define FRAMES 6000
#define F(p, o) (*(float *)((uint8_t *)(p) + (o)))
#define W(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))

static int sMenu; // the test goes through the menu
static int sMaps; // levels begun
static int sMendStep, sInLevel; // see mend
static struct { uint32_t tag, at; } sTourList[12]; // "rondreis", online: level after level, each after so many frames (sd:/rayman/online_next.txt)
static int sTourNow;
static uint32_t sNext, sNextAt = 600; // test: this level after so many frames
static int sInputFrame = -2; // the frame that has its inputs
void port_sync_inputs(uint16_t hold, float x, float y, NetInput all[PLAYERS]);
static int sAuto; // "autoplay": all as when it is really played, but with the test's buttons
void port_pads_online(void); // wii_kpad.c
void port_pads_local(void);
static int sPlay; // "syncplay": real controllers instead of the test's buttons
static int sStall, sShift, sSkip; // "syncstall": hiccups at random; "syncshift": player 1 presses one thing a frame later
int port_sync;            // the test is on
static int sFrame = -1;   // since the level began, -1 before
static int sTotal;        // since the start of the program
static uint32_t sRand = 1;
static uint32_t sRandCalls;
static uint32_t sActors, sHash;
static int sDumpFrom, sDumpTo, sDumpStep = 1;
static uint8_t *sController[PLAYERS];
static int sPlayers = 2; // in this game, as it began
static int sOff;         // who has left it, a bit for each
static FILE *sOut;
static int sRecord, sRecorded; // "syncrecord": a picture of every frame for the menu's previews (record.ps1); begins at this frame

// Cemu keeps the next picture that is shown after its key, so the game asks, goes on for a frame or two, and then waits.
static int recorded(void)
{
   int n = 0;
   FILE *f = fopen("fs:/vol/external01/rayman/rec_done.txt", "r");
   if (f) { if (fscanf(f, "%d", &n) != 1) n = 0; fclose(f); }
   return n;
}
#define RECORD 270
volatile int port_recording; // gx_render.c shows the last picture again and again meanwhile, and counts
static void record(void)
{
   if (!sRecord || sFrame < sRecord || sRecorded >= RECORD) return;
   port_recording = 1;
   for (int i = 0; i < 1000 && port_recording < 4; i++) OSSleepTicks(OSMillisecondsToTicks(1));
   FILE *f = fopen("fs:/vol/external01/rayman/rec_ask.txt", "w");
   if (f) { fprintf(f, "%d\n", ++sRecorded); fclose(f); }
   for (int i = 0; i < 1500 && recorded() < sRecorded; i++) OSSleepTicks(OSMillisecondsToTicks(2));
   if (recorded() < sRecorded) WHBLogPrintf("[record] no picture %d", sRecorded);
   port_recording = 0;
}

struct rec { uint32_t actor, vt; float x, y, z, angle; };

void port_sync_init(void)
{
   port_sync = port_cfg("synctest");
   if (port_cfg("dumptest")) sDumpTo = 2; // online: the first objects as the level begins, with what they point to
   if (!port_sync) { port_net_init(0); return; }
   sStall = port_cfg("syncstall");
   sShift = port_cfg("syncshift");
   sSkip = port_cfg("syncskip");
   sPlay = port_cfg("syncplay");
   if (port_cfg("syncrecord")) sRecord = 90;
   FILE *nf = fopen("fs:/vol/external01/rayman/sync_next.txt", "r");
   if (nf) { unsigned a[6] = {0, 0, 0, 600, 0, 0}; if (fscanf(nf, "%x %x %x %u %x %x", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) < 1) a[0] = 0; if (a[5]) sPlayers = 4; port_characters[2] = a[4]; port_characters[3] = a[5]; sNextAt = a[3]; sNext = a[0]; port_characters[0] = a[1]; port_characters[1] = a[2]; fclose(nf); }
   FILE *df = fopen("fs:/vol/external01/rayman/sync_dump.txt", "r");
   if (df) { if (fscanf(df, "%d %d %d", &sDumpFrom, &sDumpTo, &sDumpStep) != 3) sDumpTo = 0; fclose(df); }
   sMenu = !port_net_init(1) && port_cfg("lobbytest");
   if (!port_cfg("syncnofile")) sOut = fopen("fs:/vol/external01/rayman/sync.bin", "wb");
   if (sOut) setvbuf(sOut, NULL, _IOFBF, 1 << 16);
   WHBLogPrintf("[sync] on, output %s", sOut ? "open" : "FAILED");
}

// The objects of the last frames, for when the two consoles are not the same: both then write that frame to
// sd:/rayman/verschil.txt, which shows what differs.
#define SEEN_FRAMES 32
#define SEEN 600
typedef struct { uint32_t parts, first, second; float x, y, z; uint32_t box[4], flags, on, more[6]; } Seen; // box: Pickable's, in the world; it is left alone when that is out of the picture
static Seen *sSeen;
static uint16_t sSeenCount[SEEN_FRAMES];
static uint32_t sSeenRand[SEEN_FRAMES];
// The same list goes to the other consoles, so the log of one says which object it was: per object where it is (part 0
// and 1: x, y) and what (a hash of its kind). All of this is the network thread's.
static const Seen *sKept;
static uint32_t sKeptCount, sKeptLines;
static uint8_t sKeptTold[SEEN];
int port_sync_kept(uint32_t k, int part, uint32_t *value, uint32_t *kind) // 0: no more of them
{
   if (k >= sKeptCount) return 0;
   const Seen *o = &sKept[k];
   uint32_t h = ((o->parts * 16777619u) ^ o->first) * 16777619u ^ o->second;
   memcpy(value, part ? &o->y : &o->x, 4);
   *kind = (h ^ h >> 16) & 0xFFFF;
   return 1;
}
void port_sync_theirs(int player, uint32_t k, int part, uint32_t value, uint32_t kind)
{
   uint32_t mine, is;
   if (!sKeptCount || k >= SEEN || sKeptTold[k] >> part & 1) return;
   int have = port_sync_kept(k, part, &mine, &is);
   if (have && mine == value && is == kind) return;
   sKeptTold[k] |= (uint8_t)(1 << part);
   if (sKeptLines++ >= 24) return;
   float theirs;
   memcpy(&theirs, &value, 4);
   if (!have) { WHBLogPrintf("[net] object %u of %u: only player %d has it, %c %.4f", (unsigned)k, (unsigned)sKeptCount, player, "xy"[part], theirs); return; }
   const Seen *o = &sKept[k];
   WHBLogPrintf("[net] object %u of %u (%u parts %08x %08x %08x %08x, flags %08x %u): %c %.4f here, %.4f at player %d%s", (unsigned)k, (unsigned)sKeptCount, (unsigned)o->parts, (unsigned)o->first,
                (unsigned)o->second, (unsigned)o->more[0], (unsigned)o->more[1], (unsigned)o->flags, (unsigned)o->on, "xy"[part], part ? o->y : o->x, theirs, player, is == kind ? "" : ", of another kind");
}

void port_sync_different(uint32_t frame) // from the network thread
{
   static Seen copy[2][SEEN];
   uint32_t count[2], calls[2];
   sKeptCount = 0;
   if (!sSeen || sFrame - (int)frame >= SEEN_FRAMES - 2) return;
   for (int j = 0; j < 2; j++) { // the frame before as well
      uint32_t i = (frame - j) % SEEN_FRAMES;
      count[j] = frame < (uint32_t)j ? 0 : sSeenCount[i] > SEEN ? SEEN : sSeenCount[i];
      calls[j] = sSeenRand[i];
      memcpy(copy[j], sSeen + i * SEEN, count[j] * sizeof(Seen));
   }
   sKept = copy[0];
   sKeptCount = count[0];
   memset(sKeptTold, 0, sizeof(sKeptTold));
   sKeptLines = 0;
   static int files; // the last eight times
   char path[64];
   snprintf(path, sizeof(path), files % 8 ? "fs:/vol/external01/rayman/verschil%d.txt" : "fs:/vol/external01/rayman/verschil.txt", files % 8 + 1);
   files++;
   FILE *f = fopen(path, "w");
   if (!f) return;
   for (int j = 0; j < 2; j++) {
      fprintf(f, "frame %d, %u objects, rand %u, player %d\n", (int)frame - j, (unsigned)count[j], (unsigned)calls[j], port_net_me + 1);
      for (uint32_t k = 0; k < count[j]; k++) {
         Seen *o = &copy[j][k];
         fprintf(f, "%u: %u parts %08x %08x at %.4f %.4f %.4f box", (unsigned)k, (unsigned)o->parts, (unsigned)o->first, (unsigned)o->second, o->x, o->y, o->z);
         for (int n = 0; n < 4; n++) fprintf(f, " %.4f", F(&o->box[n], 0));
         fprintf(f, " flags %08x %u more", (unsigned)o->flags, (unsigned)o->on);
         for (int n = 0; n < 6 && o->more[n]; n++) fprintf(f, " %08x", (unsigned)o->more[n]);
         fprintf(f, "\n");
      }
   }
   fclose(f);
}

// ApplicationFramework::init asks whether a level was given on the command line
int port_boot_map(void *string)
{
   char path[200] = "";
   if (!port_sync || sMenu) { port_sync = 0; return port_string_empty_game(string); } // the title screen
   FILE *f = fopen("fs:/vol/external01/rayman/sync_map.txt", "r");
   if (f) { if (!fgets(path, sizeof(path), f)) path[0] = 0; fclose(f); }
   path[strcspn(path, "\r\n")] = 0;
   if (!path[0]) return port_string_empty_game(string);
   port_string_set_game(string, path);
   WHBLogPrintf("[sync] level %s", path);
   return 0;
}

// SystemAdapter::getTime, seconds since the start: sprinting, double taps and the state machines use it. In a level
// that runs together it follows the frames instead of the clock.
static uint32_t sClock; // frames since the clocks were set equal, 0 before
extern uint32_t wii_OSBusClock;
int64_t wii_OSGetTime(void);
double port_game_time(uint8_t *system)
{
   if (sClock) return 1000.0 + sClock / 60.0;
   int64_t now = *(int64_t *)(system + 0x38);
   if (!now) now = wii_OSGetTime();
   return (double)(now - *(int64_t *)(system + 0x48)) / (double)(wii_OSBusClock >> 2);
}

int port_rand_sound(void)
{
   static uint32_t seed = 1;
   seed = seed * 0x41C64E6Du + 0x3039u;
   return (int)((seed >> 16) & 0x7FFF);
}

int port_rand(void) // in place of the game's rand(), the same numbers
{
   sRandCalls++;
   sRand = sRand * 0x41C64E6Du + 0x3039u;
   return (int)((sRand >> 16) & 0x7FFF);
}

// Seeder::getSharedSeeder: a second generator, built into the code of some hundred functions (how an enemy walks, waits
// and flies off, rewards, bosses). It runs on from the title screen, so it is another one on each console. Online it
// follows the frame, an object that is loaded gets numbers of its own by its place, and sounds do not take part.
void port_seed_code_game(void); // AIComponent::computeRandomAnimNumber, not called: a branch to where its code is
STUB(port_seed_code_game, "0xDEAD0050");
static uint32_t *shared_seed(void) // [0]: a word that is not used, [1]: the seed, then a byte: it has been set up
{
   // Where it is: from the game's own "addi r4, r13, seeder", as the linker puts it in another place than the Wii's
   extern char _SDA_BASE_[];
   uint32_t at = (uint32_t)port_seed_code_game;
   const uint32_t *code = (const uint32_t *)(at + ((int32_t)((*(volatile uint32_t *)at & 0x03FFFFFC) << 6) >> 6));
   if (code[5] >> 16 != 0x388D) OSFatal("shared seed");
   return (uint32_t *)(_SDA_BASE_ + (int16_t)code[5]);
}
static void seed_set(uint32_t v)
{
   uint32_t *s = shared_seed();
   if (!*(uint8_t *)(s + 2)) { s[0] = 0; *(uint8_t *)(s + 2) = 1; }
   v = (v ^ v >> 15) * 0x2C1B3C6Du;
   s[1] = v ^ v >> 13;
}
#define KEEP_SEED(name, stub, frame) \
   int name##_more(void *a, void *b, void *c, void *d); \
   STUB(name##_more, stub); \
   int name##_game(void *a, void *b, void *c, void *d); \
   __asm__(".section .text." #name "_game,\"ax\",@progbits\n.global " #name "_game\n.type " #name "_game,@function\n" \
           #name "_game: stwu 1,-" frame "(1)\nb " #name "_more\n.previous\n");
KEEP_SEED(port_seed_sound, "0xDEAD004E", "0x30")
KEEP_SEED(port_seed_actor, "0xDEAD004F", "0x60")
int port_seed_sound(void *a, void *b, void *c, void *d) // SoundInstance::setParams
{
   uint32_t *s = shared_seed(), was = s[1];
   int r = port_seed_sound_game(a, b, c, d);
   if (port_sync) s[1] = was;
   return r;
}
static int *cloudy(void *actor, int add);
int port_seed_actor(void *actor, void *b, void *c, void *d) // Actor::onLoaded
{
   if (!port_sync) return port_seed_actor_game(actor, b, c, d);
   int *was_here = cloudy(actor, 0); // another object, in the same memory
   if (was_here) *was_here = 0;
   uint32_t *s = shared_seed(), was = s[1];
   seed_set(((W(actor, 0xA4) * 16777619u) ^ W(actor, 0xA8)) * 2654435761u + 77);
   int r = port_seed_actor_game(actor, b, c, d);
   s[1] = was;
   return r;
}

static void *player_actor(int i)
{
   extern uint8_t *game_manager; // wii_kpad.c
   uint8_t *gm = game_manager;
   if (!gm) return NULL;
   uint8_t **players = *(uint8_t ***)(gm + 0xBC);
   return players && (uint32_t)players > 0x10000000u ? players[i] : NULL;
}

// "syncdump": the whole of the player's controller and body around the frames in sync_dump.txt (first last)
#define DUMP_PART 0x400
static FILE *sDump;
static void dump(void *actor)
{
   if (!sDumpTo || sFrame < sDumpFrom || sFrame > sDumpTo) return;
   if (sFrame % sDumpStep) return;
   if (!sDump) sDump = fopen("fs:/vol/external01/rayman/sync_dump.bin", "wb");
   if (!sDump) return;
   uint32_t list = W(actor, 0x110), n = W(actor, 0x114);
   for (uint32_t c = 0; c < n && c < 40; c++) {
      uint32_t comp = W(list, 4 * c);
      uint32_t head[8] = {0xD00DD00Du, (uint32_t)sFrame, sActors, c, comp, W(comp, 0), W(actor, 0xA4), W(actor, 0xA8)};
      fwrite(head, 1, sizeof(head), sDump);
      fwrite((void *)comp, 1, DUMP_PART, sDump);
      if (sDumpTo != 2 || sActors > 24) continue;
      for (uint32_t o = 4; o < 0x400; o += 4) { // the behaviours of an enemy
         uint32_t in = W(comp, o);
         if (in < 0x10500000u || in >= 0x16000000u || in & 3 || in == comp || in == (uint32_t)actor) continue;
         uint32_t vt = W(in, 0);
         if (vt < 0x10000000u || vt >= 0x10500000u) continue;
         uint32_t part[8] = {0xD00DD00Du, (uint32_t)sFrame, sActors, 0x100 + c * 0x1000 + (o >> 2), in, vt, W(actor, 0xA4), W(actor, 0xA8)};
         fwrite(part, 1, sizeof(part), sDump);
         fwrite((void *)in, 1, DUMP_PART, sDump);
      }
   }
   if (sFrame == sDumpTo) fflush(sDump);
}

// The sound of the menus (UIMenuSoundComponent) is an object too. It does nothing in the game, but its turn comes before the
// level's objects on a console that has been back at the title screen, and after them on one that has not
static int menu_sound(void *actor)
{
   uint32_t parts = W(actor, 0x114), list = W(actor, 0x110);
   if (!list) return 0;
   if (parts == 1) { // nothing but a sound: it comes and goes by the real clock
      uint32_t c = W(list, 0);
      return c && ((int (*)(uint32_t, uint32_t))W(W(c, 0), 0xC))(c, 0x7DD8643Cu);
   }
   if (parts != 2) return 0;
   uint32_t c = W(list, 4);
   return c && ((int (*)(uint32_t, uint32_t))W(W(c, 0), 0xC))(c, 0xE1D4C177u);
}

// A text balloon is as wide as its text, so in another language it stands a little elsewhere, and so do the pictures in the
// text: objects that are nothing but a picture. Nothing in the level looks at those.
static int text_box(void *actor)
{
   uint32_t parts = W(actor, 0x114), list = W(actor, 0x110);
   if (parts == 1 && list && W(list, 0) && ((int (*)(uint32_t, uint32_t))W(W(W(list, 0), 0), 0xC))(W(list, 0), 0xA6E4EFBAu)) return 1;
   for (uint32_t i = 0; list && i < parts && i < 8; i++) { uint32_t c = W(list, i * 4); if (c && (((int (*)(uint32_t, uint32_t))W(W(c, 0), 0xC))(c, 0xD10CBEEDu) ||
      ((int (*)(uint32_t, uint32_t))W(W(c, 0), 0xC))(c, 0x850E4705u))) return 1; } // UIComponent: the picture of a button next to a text, too
   return 0;
}

// Objects that had a cloud of particles in this level (cloud() below). When the particles are gone is up to a job on
// another core as well: they keep the size of the cloud, or one console would leave them alone a frame earlier.
#define CLOUDS 4096
static struct { void *actor; int on; } sClouds[CLOUDS];
static int sCloudCount;
static int *cloudy(void *actor, int add)
{
   for (uint32_t h = ((uint32_t)actor >> 4) * 2654435761u >> 20, n = 0; n < CLOUDS; n++, h = (h + 1) % CLOUDS) {
      if (sClouds[h].actor == actor) return &sClouds[h].on;
      if (sClouds[h].actor) continue;
      if (!add || sCloudCount >= CLOUDS / 2) return NULL;
      sCloudCount++;
      sClouds[h].actor = actor;
      return &sClouds[h].on;
   }
   return NULL;
}
static void clouds_reset(void) { memset(sClouds, 0, sizeof(sClouds)); sCloudCount = 0; }
static int cloud(uint8_t *actor);

// "zoomtest": by itself through the levels of sd:/rayman/zoom_levels.txt (tag, name), jumping to what was not seen yet
static int sTour, sTourAt;
static struct { float x, y; } sTourSeen[256], sTourTo;
static int sTourCount;
static float sTourFar;
static void tour_actor(void *actor)
{
   float x = F(actor, 0xA4), y = F(actor, 0xA8), z = F(actor, 0xAC), near = 1e9f;
   if (z < -6 || z > 6 || !(x * x + y * y > 1)) return;
   for (int i = 0; i < sTourCount; i++) { float a = x - sTourSeen[i].x, b = y - sTourSeen[i].y, d = a * a + b * b; if (d < near) near = d; }
   if (near > sTourFar) { sTourFar = near; sTourTo.x = x; sTourTo.y = y; }
}
void port_actor(void *actor) // Actor::update, after its components
{
   int *had = port_sync && sFrame >= 0 ? cloudy(actor, 0) : NULL;
   if (had && *had) cloud(actor);
   port_actor_game(actor);
   if (!port_sync || menu_sound(actor)) return;
   sActors++;
   if (sTour) tour_actor(actor);
   dump(actor);
   if (sSeen && sFrame >= 0 && sActors <= SEEN) {
      uint32_t i = (uint32_t)sFrame % SEEN_FRAMES, parts = W(actor, 0x114), list = W(actor, 0x110);
      uint32_t a = parts > 0 && list ? W(list, 0) : 0, b = parts > 1 && list ? W(list, 4) : 0;
      sSeen[i * SEEN + sActors - 1] = (Seen){parts, a ? W(a, 0) : 0, b ? W(b, 0) : 0, F(actor, 0xA4), F(actor, 0xA8), F(actor, 0xAC), {W(actor, 0x90), W(actor, 0x94), W(actor, 0x98), W(actor, 0x9C)}, W(actor, 0x1C), W(actor, 0x24), {0}};
      for (uint32_t n = 2; n < parts && n < 8 && list; n++) { uint32_t c = W(list, n * 4); sSeen[i * SEEN + sActors - 1].more[n - 2] = c ? W(c, 0) : 0; }
      sSeenCount[i] = (uint16_t)sActors;
      sSeenRand[i] = sRandCalls;
   }
   static int apart = -1; // "uiteentest": player 2 says that its fourth object is elsewhere, until the level is loaded again; "uiteentest3": always
   if (apart < 0) apart = port_cfg("uiteentest3") ? 2 : port_cfg("uiteentest") ? 1 : 0;
   if (apart && port_net_me == 1 && sActors == 4 && sFrame >= 400 && (apart == 2 || sMendStep < MEND_LEVEL)) sHash ^= 1;
   static int off = -1; // "afwijktest": this console says that its fourth object is elsewhere, for a moment and twice
   if (off < 0) off = port_cfg("afwijktest");
   if (off && sActors == 4 && sFrame >= 400 && sFrame % 300 >= 100 && sFrame % 300 < 107 && sFrame < 800) {
      sHash ^= 1;
      if (sSeen) sSeen[(uint32_t)sFrame % SEEN_FRAMES * SEEN + 3].y += 1.5f;
   }
   if (port_net && !text_box(actor)) for (int o = 0xA4; o <= 0xAC; o += 4) sHash = (sHash ^ W(actor, o)) * 16777619u;
   if (sFrame >= 0 && sFrame < FRAMES && sOut) {
      struct rec r = {(uint32_t)actor, W(actor, 0), F(actor, 0xA4), F(actor, 0xA8), F(actor, 0xAC), F(actor, 0xC0)};
      fwrite(&r, sizeof(r), 1, sOut);
   }
}

// FXControllerComponent::isPlaying for something that goes when its effect is over. Sounds
// go by the real clock and particles by a job on another core, so on one console it ends a frame earlier than on the
// other: online it lasts 90 frames at least, and a longer one ends 60, 120, ... frames after that.
int port_fx_playing_game(uint8_t *c, uint32_t i);
STUB(port_fx_playing_game, "0xDEAD003E");
#define FX_FRAMES 90
#define FX_STEP 60
static int fx_young(uint8_t *c, uint32_t i) // asked for the first time less than 90 frames ago, or not now a time to end
{
   static struct { uint8_t *c; uint32_t i; int from, last; } seen[64];
   if (!port_sync || sFrame < 0) return 0;
   int k = 0;
   for (int n = 0; n < 64; n++) {
      if (seen[n].c == c && seen[n].i == i && seen[n].last <= sFrame) { k = n; break; }
      if (seen[n].last > sFrame) seen[n].last = -1; // from a level before
      if (seen[n].last < seen[k].last) k = n;
   }
   if (seen[k].c != c || seen[k].i != i || seen[k].last < sFrame - 1) { seen[k].c = c; seen[k].i = i; seen[k].from = sFrame; }
   seen[k].last = sFrame;
   int age = sFrame - seen[k].from - FX_FRAMES;
   return age < 0 || age % FX_STEP;
}
int port_fx_playing(uint8_t *c, uint32_t i) { return fx_young(c, i) || port_fx_playing_game(c, i); }

// KeepAliveComponent::Update: an object that is to go stays until none of its parts has sound or particles left. In place
// of "none so far" (r29) before it asks them; r26 is the component. +0x14: it is to go
int port_keep_alive_c(uint8_t *c) { return fx_young(c, ~0u); }
__asm__(".section .text.port_keep_alive,\"ax\",@progbits\n.global port_keep_alive\n.type port_keep_alive,@function\n"
        "port_keep_alive: stwu 1,-16(1)\nmflr 0\nstw 0,20(1)\nmr 3,26\nbl port_keep_alive_c\nmr 29,3\nlwz 0,20(1)\nmtlr 0\naddi 1,1,16\nblr\n.previous\n");

// Four more that go when their effect is over read the number of effects playing themselves: "lwz r0, 0x74(rN)" with the
// FXControllerComponent in rN. Beaten enemies are among them. Only r0 changes, as with the load.
int port_fx_count_c(uint8_t *c) { return fx_young(c, ~1u) || W(c, 0x74); }
#define FX_COUNT(name, reg) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" \
           #name ": stwu 1,-80(1)\nmflr 0\nstw 0,84(1)\n" \
           "stw 3,8(1)\nstw 4,12(1)\nstw 5,16(1)\nstw 6,20(1)\nstw 7,24(1)\nstw 8,28(1)\nstw 9,32(1)\nstw 10,36(1)\nstw 11,40(1)\nstw 12,44(1)\n" \
           "stfd 0,48(1)\nstfd 1,56(1)\nstfd 2,64(1)\nmr 3," #reg "\nbl port_fx_count_c\nmr 0,3\nlfd 0,48(1)\nlfd 1,56(1)\nlfd 2,64(1)\n" \
           "lwz 12,84(1)\nmtlr 12\nlwz 3,8(1)\nlwz 4,12(1)\nlwz 5,16(1)\nlwz 6,20(1)\nlwz 7,24(1)\nlwz 8,28(1)\nlwz 9,32(1)\nlwz 10,36(1)\nlwz 11,40(1)\nlwz 12,44(1)\n" \
           "addi 1,1,80\nblr\n.previous\n")
FX_COUNT(port_fx_count_r3, 3);
FX_COUNT(port_fx_count_r4, 4);

// Actor::growRelativeAABB for a cloud of particles. A job on another core measures the cloud, so one console can have its
// size a frame later than the other, and an object at the edge of the picture then stops a frame later. Online every
// cloud has the same size around its object. The object's box is at +0x70, or at +0x80 while +0xDC is set
void port_fx_box_game(uint8_t *actor, const float *box);
STUB(port_fx_box_game, "0xDEAD0043");
void port_fx_box_there_game(uint8_t *actor, const float *box);
STUB(port_fx_box_there_game, "0xDEAD0044");
#define CLOUD 6.0f
static int cloud(uint8_t *actor)
{
   if (!port_sync || sFrame < 0) return 0;
   float *b = &F(actor, W(actor, 0xDC) ? 0x80 : 0x70);
   for (int i = 0; i < 2; i++) { if (b[i] > -CLOUD) b[i] = -CLOUD; if (b[i + 2] < CLOUD) b[i + 2] = CLOUD; }
   int *c = cloudy(actor, 1);
   if (c) *c = 1;
   return 1;
}
void port_fx_box(uint8_t *actor, const float *box) { if (!cloud(actor)) port_fx_box_game(actor, box); }
void port_fx_box_there(uint8_t *actor, const float *box) { if (!cloud(actor)) port_fx_box_there_game(actor, box); }

// The call is in ApplicationFramework::update, which has the game's singletons in r30
uint8_t *volatile port_singletons;
__asm__(".section .text.port_frame,\"ax\",@progbits\n.global port_frame\n.type port_frame,@function\n"
        "port_frame: lis 12, port_singletons@ha\nstw 30, port_singletons@l(12)\nb port_frame_c\n.previous\n");
void port_load_map_game(void *gm, const uint32_t *tag);
STUB(port_load_map_game, "0xDEAD0023");
// Ray_GameManager::resetToWorldMap: after a level, or from its pause menu. Online there is no world map: both go back to
// the online menu, in the same room
// For a test: preloadEndLevelMap, isPreloadedMapLoaded and switchToPreloadedEndLevelMap
void port_back_game(void *gm, uint32_t *player); // triggerRestoreDeath
STUB(port_back_game, "0xDEAD004C");
void port_give_game(void *controller, const uint32_t *event); // Ray_PlayerControllerComponent::processPowerUp, what a nymph does
STUB(port_give_game, "0xDEAD004D");
void port_kill_game(void *controller); // Ray_PlayerControllerComponent::processInstantKill
STUB(port_kill_game, "0xDEAD0051");
void port_end_prepare_game(void *gm);
STUB(port_end_prepare_game, "0xDEAD0046");
int port_map_prepared_game(void *gm, uint32_t *map);
STUB(port_map_prepared_game, "0xDEAD0049");
void port_end_game(void *gm);
STUB(port_end_game, "0xDEAD004A");
static int sEnding;
void port_to_map_more(void);
STUB(port_to_map_more, "0xDEAD0045");
__asm__(".section .text.port_to_map_game,\"ax\",@progbits\n.global port_to_map_game\n.type port_to_map_game,@function\n"
        "port_to_map_game: stwu 1,-0xE0(1)\nb port_to_map_more\n.previous\n");
void port_to_map_game(void *gm, int how);
void port_online_again(void); // mainmenu.c
void port_to_map(uint8_t *gm, int how)
{
   if (!port_sync || sFrame < 0) { port_to_map_game(gm, how); return; }
   if (W(gm, 0x68)) return;
   WHBLogPrintf("[sync] the level is over, back to the online menu");
   port_online_again();
   W(gm, 0x68) = 1;
}
static uint8_t *game_manager_now(void) { extern uint8_t *game_manager; return game_manager; }

// When the consoles stay different (a second or two happens and passes by itself) they put it right together. Whoever sees it
// sends a button that no controller has along with the buttons, so all of them act on it in the same frame. First back to the last
// checkpoint, as after a death, which puts every object in its place again; is that not enough, the level is loaded again; and
// if even that does not help, back to the room, which says why. After five quiet minutes it begins with the first again.
#define MEND_KEY 0x0100    // of the Classic Controller's buttons the one bit that is not a button
#define MEND_AFTER 300     // frames that were not the same
#define MEND_REST 600      // after one: what is still on its way from before does not count
volatile int port_mend, port_mend_left;
static int sMendAsk, sMendNow, sMends;
static uint32_t sMendAt; // the frame of the last one + 1
static void mend_begin(void) { sMendAsk = sMendNow = sMends = sMendStep = 0; sMendAt = 0; port_mend = port_mend_left = 0; sInLevel = 1; }
static void mend(void) // at the end of a frame
{
   uint8_t *gm = game_manager_now();
   if (!port_net || sFrame < 0 || !gm || port_net_state != NET_PLAYING) return;
   uint32_t f = (uint32_t)sFrame;
   if (port_mend && f - sMendAt > 240) port_mend = MEND_NONE;
   if (sMendNow) {
      sMendNow = 0;
      if (sMendAt && f + 1 - sMendAt < MEND_REST) return; // two consoles asked for the same thing
      if (sMendAt && f + 1 - sMendAt > 18000) sMendStep = 0;
      sMendAt = f + 1;
      sMendAsk = 0;
      port_mend = ++sMendStep > MEND_STOP ? MEND_STOP : sMendStep;
      port_net_apart_from(f + (port_mend == MEND_LEVEL ? 300 : 180));
      WHBLogPrintf("[mend] frame %u: %s", (unsigned)f, port_mend == MEND_BACK ? "back to the checkpoint" : port_mend == MEND_LEVEL ? "the level again" : "back to the room");
      sMaps = 1000 + 100 * ++sMends; // one of them may have loaded more than the other
      if (port_mend == MEND_STOP) { port_mend_left = 1; port_to_map(gm, 0); }
      else if (port_mend == MEND_LEVEL) { uint32_t tag = W(gm, 0x160); if (!W(gm, 0x80)) port_load_map_game(gm, &tag); }
      else if (sInLevel && !W(gm, 0x80)) { uint32_t nobody = 0; port_back_game(gm, &nobody); }
      return;
   }
   if (!port_net_mend || sMendAsk || port_net_apart < MEND_AFTER || W(gm, 0x80) || W(gm, 0x68) || !sInLevel) return;
   if (sMendAt && f + 1 - sMendAt < MEND_REST) return;
   WHBLogPrintf("[mend] frame %u: %u frames were not the same, the last %u; asks for it", (unsigned)f, (unsigned)port_net_apart, (unsigned)port_net_apart_last);
   sMendAsk = 1;
}

// The characters the players chose, before the first level is loaded
uint8_t *port_player_info_game(void *gm, const uint32_t *id);
STUB(port_player_info_game, "0xDEAD0021");
void port_player_set_game(void *player, void *info);
STUB(port_player_set_game, "0xDEAD0022");
uint32_t port_characters[PLAYERS];
static void characters(void)
{
   uint8_t *gm = game_manager_now();
   for (int i = 0; gm && i < sPlayers; i++) {
      void *p = player_actor(i);
      if (!p || !port_characters[i]) continue;
      void *info = port_player_info_game(gm, &port_characters[i]);
      WHBLogPrintf("[sync] player %d is %08x: %s", i + 1, (unsigned)port_characters[i], info ? "there" : "NOT THERE");
      if (info) port_player_set_game(p, info);
   }
}

// Not online: a character of the workshop for a player. Only the player gets it, not the file that is being played, which keeps
// the costume of the game; so nothing is lost when the skin is taken away. It is there from the next time the player appears.
// Beside those of the game in the three rooms of the Snoring Tree: the free stretches between those, filled from the start. A jump goes 3.3 up
// and takes a bubble from 0.9 under it: higher than 4.1 above the ground is out of reach. At least 13 fit, up to 16 when there are teensies: theirs are smaller
#define BELL 2.3f       // how much room one takes
#define BELL_SMALL 1.75f
static const struct { float from, to, y; } kBells[] = { // the first is the end where the game's bubble is
   {-998.0f, -1005.7f, 484.6f}, {-987.0f, -984.2f, 484.6f}, {-874.3f, -867.9f, 481.4f}, {-878.75f, -883.3f, 481.5f}, {-863.25f, -859.7f, 481.4f},
   {-766.55f, -769.1f, 481.7f}, {-763.0f, -760.6f, 482.7f}, {-760.2f, -757.8f, 484.6f}, {-747.2f, -744.8f, 486.4f}};
#define BELLS (int)(sizeof(kBells) / sizeof(kBells[0]))
static int bubble_place(float used[BELLS], int small, float at[3]) // 0: no room left
{
   float wide = small ? BELL_SMALL : BELL;
   for (int i = 0; i < BELLS; i++) {
      float d = kBells[i].to - kBells[i].from, way = d < 0 ? -1.0f : 1.0f;
      if (used[i] + wide > d * way + 0.01f) continue;
      at[0] = kBells[i].from + way * (used[i] + wide / 2); at[1] = kBells[i].y; at[2] = 0;
      used[i] += wide;
      return 1;
   }
   return 0;
}
// The bubbles of the Workshop's characters in the Snoring Tree, beside those of the game (ws_skin.h: ws_bell)
STUB(port_bubble_there_game, "0xDEAD0059");
STUB(port_bubble_seen_game, "0xDEAD005A");
STUB(port_path_game, "0xDEAD005B");
STUB(port_path_end_game, "0xDEAD005C");
STUB(port_scene_game, "0xDEAD005D");
STUB(port_spawn_game, "0xDEAD005E");
int port_bubble_there_game(void *manager, const uint32_t *id);
int port_bubble_seen_game(void *gm, const uint32_t *id);
void port_path_game(void *path, const char *s);
void port_path_end_game(void *path, int how);
void *port_scene_game(void *actor);
uint8_t *port_spawn_game(void *actors, const float *at, void *scene, const void *path, int now, void *group);
static volatile int sTreeLives;  // and the game's own bubbles are there
static int ws_of(uint32_t id) { for (int i = 0; i < port_ws_characters(); i++) if (port_ws_id(i) == id) return i; return -1; }
__asm__(".section .text.port_bubble_there,\"ax\",@progbits\n.global port_bubble_there\n.type port_bubble_there,@function\n"
        "port_bubble_there: mr 5,26\nb port_bubble_there_c\n.previous\n"); // calculateState has the bubble in r26
int port_bubble_there_c(void *manager, const uint32_t *id, uint8_t *bubble)
{
   static int say = -1;
   static uint32_t said[64];
   if (say < 0) say = port_cfg("beltest");
   for (int i = 0; say && i < 64; i++) {
      if (said[i] == *id) break;
      if (said[i]) continue;
      const float *at = (const float *)(W(bubble, 8) + 164);
      said[i] = *id;
      WHBLogPrintf("[bubble] %08x at %.2f %.2f %.2f", (unsigned)*id, at[0], at[1], at[2]);
      break;
   }
   int ws = ws_of(*id);
   sTreeLives = 1;
   return ws >= 0 ? port_ws_on(port_ws_key(ws)) : port_bubble_there_game(manager, id);
}
int port_bubble_seen(void *gm, const uint32_t *id) { return ws_of(*id) >= 0 ? 1 : port_bubble_seen_game(gm, id); }
// Not while the tree is being loaded: the game waits for them then, and for ever
static uint32_t sTree;           // what the bubbles of the tree belong to, that has not got those of the Workshop yet
STUB(port_ref_actor_game, "0xDEAD005F");
uint8_t *port_ref_actor_game(uint32_t *ref);
void port_bubbles(uint8_t *gm, uint8_t *actor) { (void)gm; sTree = W(actor, 4); sTreeLives = 0; }
static void bubbles_step(void)
{
   static const char *const fam[3] = {"rayman", "globox", "teensy"};
   if (!sTree || !sTreeLives || port_sync || port_net || !port_singletons) return;
   uint32_t ref = sTree;
   uint8_t *actor = port_ref_actor_game(&ref);
   sTree = 0;
   if (!actor) return;
   const float *from = (const float *)(actor + 164);
   void *scene = port_scene_game(actor);
   if (port_cfg("beltest")) WHBLogPrintf("[bubble] the manager is at %.2f %.2f %.2f", from[0], from[1], from[2]);
   float used[BELLS] = {0};
   for (int j = 0, all = port_ws_characters(); j < 2 * all; j++) { // the large ones first, the teensies fit in what is left
      int i = j % all;
      uint32_t key = port_ws_key(i);
      const WsMine *m = NULL;
      for (int k = 0; k < port_ws_count; k++) if (port_ws_mine[k].kind == WS_KIND_SKIN && port_ws_mine[k].key == key) m = &port_ws_mine[k];
      if (!m || m->fam > 2 || (m->fam == 2) != (j >= all) || !port_ws_on(key)) continue;
      char name[100];
      uint32_t path[32] = {0};
      float at[3];
      if (!bubble_place(used, m->fam == 2, at)) { WHBLogPrintf("[bubble] no room for a%u", (unsigned)m->num); continue; }
      snprintf(name, sizeof(name), "world/0_introduction/playablecharacters/costume/%scostume_a%u.act", fam[m->fam], (unsigned)m->num);
      port_path_game(path, name);
      uint8_t *is = port_spawn_game((void *)W(port_singletons, 124), at, scene, path, 1, NULL);
      port_path_end_game(path, -1);
      WHBLogPrintf("[bubble] %s at %.1f %.1f: %s", name, at[0], at[1], is ? "there" : "NOT THERE");
   }
}

// The player puts on a costume of the game itself (Ray_PlayerCostumeComponent::applyCostume)
void port_costume_game(void *gm, void *player, void *info);
STUB(port_costume_game, "0xDEAD0058");
static volatile uint32_t sCostume; // bit i: player i has just done that
void port_costume(void *gm, uint8_t *player, void *info)
{
   uint32_t i = W(player, 16);
   int ws = -1;
   for (int k = 0; info && k < port_ws_characters(); k++) { uint32_t id = port_ws_id(k); if (port_player_info_game(gm, &id) == info) ws = k; }
   if (ws >= 0) { // a bubble of the Workshop: the save file keeps the costume of the game
      WHBLogPrintf("[workshop] player %u takes %08x in the tree", (unsigned)i + 1, (unsigned)port_ws_id(ws));
      if (i < PLAYERS && !port_net) port_ws_wear(port_ws_key(ws), (int)i);
      port_player_set_game(player, info);
      return;
   }
   if (i < PLAYERS) sCostume |= 1u << i;
   port_costume_game(gm, player, info);
}

static uint8_t *body(int i);
static void own_characters(void)
{
   static uint32_t was[PLAYERS], map; // what was put on, and in which level
   uint8_t *gm = game_manager_now();
   uint32_t chosen = sCostume;
   bubbles_step();
   sCostume = 0;
   if (!gm || port_net || !port_ws_characters()) return;
   for (int i = 0; i < PLAYERS; i++) {
      uint8_t *p = player_actor(i);
      const uint8_t *in = p && sTreeLives && port_cfg("beltest") ? body(i) : NULL;
      if (in) { // how high a jump goes
         static float top;
         static int count;
         const float *at = (const float *)(in + 164);
         if (at[1] > top + 0.2f || count++ % 30 == 0) { top = at[1]; WHBLogPrintf("[bubble] player %d at %.2f %.2f", i + 1, at[0], at[1]); }
      }
      int at = port_ws_find(port_ws_player[i]);
      if (!p || at < 0) { was[i] = 0; continue; }
      uint32_t id = port_ws_id(at), now = W(p, 28);
      if (chosen >> i & 1) {
         WHBLogPrintf("[workshop] player %d takes %08x from the game", i + 1, (unsigned)now);
         port_ws_play_none(i);
         was[i] = 0;
         continue;
      }
      if (now == id) { was[i] = id; continue; }
      void *info = port_player_info_game(gm, &id);
      if (info) port_player_set_game(p, info);
      if (was[i] != id || map != W(gm, 0x160)) WHBLogPrintf("[workshop] player %d is %08x (was %08x): %s", i + 1, (unsigned)id, (unsigned)now, info ? "there" : "NOT THERE");
      was[i] = id;
   }
   map = W(gm, 0x160);
}

// Ray_ShooterGameModeController::createPlayers looks up the character of each player in the list of the level, for the
// mosquito it flies on: only the 13 of the game are in it. An extra character gets the mosquito of the one it is like;
// without one it was gone as soon as the flying began. The list: +4 the lines of 60 bytes (first the character), +8 how many.
static int shooter_has(const uint8_t *list, uint32_t id)
{
   for (uint32_t i = 0; i < W(list, 8); i++) if (W(W(list, 4), i * 60) == id) return 1;
   return 0;
}
uint32_t port_shooter_id_c(const uint8_t *player, const uint8_t *list)
{
   uint32_t id = W(player, 28), to = 0;
   if (shooter_has(list, id) || port_cfg("oudemug")) return id; // "oudemug": as it was, for a test
   for (int i = CHARACTERS; i < CHARACTERS + port_extras && !to; i++) if (port_character_id(i) == id) to = kCharacters[port_character_like(i)];
   if (!to || !shooter_has(list, to)) to = W(list, 8) ? W(W(list, 4), 0) : id; // any mosquito is better than none
   WHBLogPrintf("[sync] %08x flies on the mosquito of %08x", (unsigned)id, (unsigned)to);
   return to;
}
// In place of "lwz r0, 0x1C(r3)", in a loop that counts in CTR; r28 is the list. Only r0 changes, as with the load.
__asm__(".section .text.port_shooter_id,\"ax\",@progbits\n.global port_shooter_id\n.type port_shooter_id,@function\n"
        "port_shooter_id: stwu 1,-48(1)\nmflr 0\nstw 0,52(1)\nstw 3,8(1)\nstw 4,12(1)\nstw 5,16(1)\nmfctr 0\nstw 0,20(1)\n"
        "mr 4,28\nbl port_shooter_id_c\nmr 0,3\nlwz 3,20(1)\nmtctr 3\nlwz 3,52(1)\nmtlr 3\nlwz 3,8(1)\nlwz 4,12(1)\nlwz 5,16(1)\n"
        "addi 1,1,48\nblr\n.previous\n");

// CameraControllerManager: whom the camera follows, +0x11C lines of 32 bytes (first who, +12: a player), +0x120 how many.
// The game keeps it at a fixed distance from r13, which is read from the end of activatePlayerForCurMode.
void port_shooter_code_game(void);
STUB(port_shooter_code_game, "0xDEAD0054");
void port_camera_off_game(uint8_t *camera, const uint32_t *who); // unregisterSubject
STUB(port_camera_off_game, "0xDEAD0055");
void port_camera_to_game(uint8_t *camera, const float *to); // teleport
STUB(port_camera_to_game, "0xDEAD0056");
uint8_t *port_player_of_game(void *gm, const uint32_t *who, int always); // GameManager::getPlayerFromActor
STUB(port_player_of_game, "0xDEAD0057");
static const uint32_t *shooter_code(void)
{
   const uint32_t *code = (const uint32_t *)port_shooter_code_game;
   if (code[0] >> 26 == 18) code += (int32_t)((code[0] & 0x03FFFFFC) << 6) >> 8;
   return code;
}
static uint8_t *camera(void)
{
   const uint32_t *code = shooter_code();
   if (code[57] >> 16 != 0x806D) return NULL; // lwz r3, x(r13)
   uint8_t *small;
   __asm__ volatile("mr %0,13" : "=r"(small));
   return *(uint8_t **)(small + (int16_t)code[57]);
}
// Who has left stays in that list, or comes back into it. While all others are in a doorway the camera then went to where that
// character was left behind, and those who came out of the door were out of the picture: dead, and back to the start.
static void camera_leaves(void)
{
   static int old = -1; // "oudecamera": as it was, for a test
   if (old < 0) old = port_cfg("oudecamera");
   uint8_t *gm = game_manager_now(), *c = sOff && gm && !W(gm, 0x80) ? camera() : NULL;
   if (!c) return;
   for (uint32_t i = 0; i < W(c, 0x120) && i < 64; i++) {
      uint32_t *line = (uint32_t *)(W(c, 0x11C) + i * 32), who = line[0];
      uint8_t *p = line[3] ? port_player_of_game(gm, &who, 1) : NULL;
      if (!p || W(p, 0x20)) continue;
      static int told;
      if (!old || told != sFrame / 60) WHBLogPrintf("[sync] frame %d: the camera still follows player %u, who has left", sFrame, (unsigned)W(p, 0x10) + 1);
      told = sFrame / 60;
      if (old) continue;
      port_camera_off_game(c, &who);
      return; // the list has changed: the rest in the next frame
   }
}

// Someone has left: all consoles take that character out in the same frame. The first who is still there is the main player,
// who can pause and answers messages.
void port_player_off_game(void *gm, uint32_t player); // GameManager::deactivatePlayer
STUB(port_player_off_game, "0xDEAD0038");
static void who_left(void)
{
   uint8_t *gm = game_manager_now();
   if (sPlayers < 3 || port_net_state != NET_PLAYING || !gm || W(gm, 0x80)) return; // of two the other stays where it is; and not while a level is being loaded
   for (int i = 0; i < sPlayers; i++) {
      if (sOff >> i & 1 || port_net_there(i, (uint32_t)sFrame)) continue;
      sOff |= 1 << i;
      uint8_t *p = player_actor(i);
      int lead = port_net_lead((uint32_t)sFrame);
      WHBLogPrintf("[sync] player %d is taken out at frame %d, player %d leads", i + 1, sFrame, lead + 1);
      if (W(gm, 0x6C) == (uint32_t)i) port_main_player_game(gm, (uint32_t)lead);
      if (p && W(p, 0x20)) port_player_off_game(gm, (uint32_t)i);
   }
}

// Where the names of the players go: over their heads, from the place in the level to the picture as the game does it
// itself (GFXAdapter::compute3DTo2D). GFXAdapter: the matrix of the level's camera at +0x234.
NameTag port_tag[PLAYERS];
void port_gfx_code_game(void); // CleanupThread, not called: a branch to where its code is, which reads where GFXAdapter is
STUB(port_gfx_code_game, "0xDEAD0052");
static uint8_t *gfx(void)
{
   static uint32_t *where;
   if (!where) {
      extern char _SDA_BASE_[];
      uint32_t at = (uint32_t)port_gfx_code_game;
      const uint32_t *code = (const uint32_t *)(at + ((int32_t)((*(volatile uint32_t *)at & 0x03FFFFFC) << 6) >> 6));
      for (int i = 0; i < 120 && !where; i++) if (code[i] >> 16 == 0x806D && code[i + 1] >> 26 == 18 && code[i + 1] & 1) where = (uint32_t *)(_SDA_BASE_ + (int16_t)code[i]);
      WHBLogPrintf("[sync] the camera is %s", where ? "found" : "NOT found");
      if (!where) return NULL;
   }
   return (uint8_t *)*where;
}
uint32_t port_mem_end(void); // wii_vi.c
static int inside(uint32_t p) { return p >= 0x10000000u && p < port_mem_end() - 4 && !(p & 3); }
static uint8_t *body(int i) // the object of player i in the level
{
   uint8_t *c = sController[i], *p = player_actor(i);
   if (!c || !p || !W(p, 0x20) || W(c, 0x5C) != (uint32_t)i || !inside(W(c, 8))) return NULL;
   return (uint8_t *)W(c, 8);
}
static void tags(void)
{
   uint8_t *g = sFrame >= 0 && port_net && port_net_names && !port_result.finished ? gfx() : NULL, *gm = game_manager_now();
   int off = !g || !gm || W(gm, 0x80) || W(gm, 0x1C);
   for (int i = 0; i < PLAYERS; i++) {
      uint8_t *a = off || i >= sPlayers ? NULL : body(i);
      if (!a) { port_tag[i].on = 0; continue; }
      const float *m = &F(g, 0x234);
      float x = F(a, 0xA4), y = F(a, 0xA8) + 1.75f, z = F(a, 0xAC);
      float w = m[3] * x + m[7] * y + m[11] * z + m[15], u = m[0] * x + m[4] * y + m[8] * z + m[12], v = m[1] * x + m[5] * y + m[9] * z + m[13];
      if (!(w > 0.01f || w < -0.01f)) { port_tag[i].on = 0; continue; }
      port_tag[i].x = 640 + 640 * u / w;
      port_tag[i].y = 360 - 360 * v / w;
      y -= 1.75f;
      w = m[3] * x + m[7] * y + m[11] * z + m[15];
      v = m[1] * x + m[5] * y + m[9] * z + m[13];
      port_tag[i].foot = w > 0.01f || w < -0.01f ? 360 - 360 * v / w : port_tag[i].y;
      port_tag[i].on = 1;
      if (sAuto && sFrame % 300 == 0) WHBLogPrintf("[sync] name of player %d at %d, %d; in the level at %d, %d", i + 1, (int)port_tag[i].x, (int)port_tag[i].y, (int)(x * 100), (int)(y * 100 + 175));
   }
}
void port_sync_lum(uint8_t *lum) // for the podium: the one who is nearest has taken it. Ray_AILums2Behavior +0x18: its object
{
   if (!port_net || sFrame < 0 || !inside(W(lum, 0x18))) return;
   uint8_t *at = (uint8_t *)W(lum, 0x18);
   float best = 1e9f;
   int who = -1;
   for (int i = 0; i < sPlayers; i++) {
      uint8_t *a = body(i);
      if (!a) continue;
      float x = F(a, 0xA4) - F(at, 0xA4), y = F(a, 0xA8) - F(at, 0xA8), d = x * x + y * y;
      if (d < best) { best = d; who = i; }
   }
   static int told;
   if (sAuto && told++ < 5) WHBLogPrintf("[sync] a Lum for player %d, %d away", who + 1, (int)(best * 100));
   if (who >= 0) port_result.lums[who]++;
}

// sd:/rayman/sync_go.txt, "frame x y" up to 8 times: a test puts all players there, as the game does it itself (EventTeleport,
// as in Ray_ShooterGameModeController::activatePlayerForCurMode, where its class is read from)
extern char port_zoom_name[40]; // gx_zoom.h
extern volatile int port_zoom_level;
static void teleport_test(void)
{
   static int have = -1;
   static struct { int frame; float x, y; } go[8];
   if (sTour && sFrame >= 0) {
      if (sFrame % 90 == 0 && sFrame >= 150) {
         have = 0;
         if (sTourFar > 36 && sTourCount < 256) { go[0].frame = sFrame; go[0].x = sTourTo.x; go[0].y = sTourTo.y; have = 1; sTourSeen[sTourCount].x = sTourTo.x; sTourSeen[sTourCount++].y = sTourTo.y; }
         else if (sTourCount > 6) sTourAt = 1 << 30; // all of it seen
      }
      sTourFar = 0;
   }
   if (have < 0) {
      have = 0;
      FILE *f = fopen("fs:/vol/external01/rayman/sync_go.txt", "r");
      while (f && have < 8 && fscanf(f, "%d %f %f", &go[have].frame, &go[have].x, &go[have].y) == 3) have++;
      if (f) fclose(f);
   }
   for (int n = 0; n < have; n++) {
      if (go[n].frame != sFrame) continue;
      const uint32_t *code = shooter_code();
      if (code[34] >> 16 != 0x3C60 || code[35] >> 16 != 0x3803) { WHBLogPrintf("[sync] no teleport: %08x %08x", (unsigned)code[34], (unsigned)code[35]); return; }
      for (int i = 0; i < sPlayers; i++) {
         uint8_t *a = body(i);
         if (!a) continue;
         struct { uint32_t vt, sender, on; float x, y, z, angle; uint32_t reset, b, c; } e = {(code[34] << 16) + (int16_t)code[35], 0, 1, go[n].x + (float)i * 0.4f, go[n].y, F(a, 0xAC), 0, 1, 0, 0};
         ((void (*)(void *, void *))W(W(a, 0), 176))(a, &e);
      }
      float to[3] = {go[n].x, go[n].y, 0};
      if (camera()) port_camera_to_game(camera(), to);
      WHBLogPrintf("[sync] all to %.1f %.1f, for the test, frame %d", go[n].x, go[n].y, sFrame);
   }
}
void port_frame_c(void *worlds) // once a frame, before anything of the level is updated
{
   if (sStall) { // from the clock, so different in each run
      uint32_t v = (uint32_t)OSGetSystemTime() * 2654435761u >> 16;
      if (v % 8 == 0) OSSleepTicks(OSMillisecondsToTicks(v / 8 % 45));
   }
   if (!port_sync) own_characters();
   if (port_sync) {
      static uint32_t last;
      uint8_t *app = port_singletons;
      if (sTotal == 0) characters();
      static FILE *tour;
      static int most = 2400;
      if (sTotal == 0 && port_cfg("zoomtest") && (tour = fopen("fs:/vol/external01/rayman/zoom_levels.txt", "r"))) { sTour = 1; sTourAt = 1 << 30; }
      if (tour && sFrame > 200 && ++sTourAt > most) {
         unsigned tag;
         char name[40];
         if (fscanf(tour, "%x %39s", &tag, name) == 2) {
            WHBLogPrintf("[zoom] on to %s after %d places", name, sTourCount);
            strcpy(port_zoom_name, name);
            port_zoom_level++;
            sTourAt = sTourCount = 0;
            uint32_t to = tag;
            port_load_map_game(game_manager_now(), &to);
         } else { WHBLogPrintf("[zoom] the end"); strcpy(port_zoom_name, "end"); port_zoom_level++; fclose(tour); tour = NULL; sTour = 0; }
      }
      if (sNext && sFrame == (int)sNextAt) { WHBLogPrintf("[sync] on to level %08x", (unsigned)sNext); uint32_t tag = sNext; if (sTourList[sTourNow].tag) { sNext = sTourList[sTourNow].tag; sNextAt = sTourList[sTourNow++].at; } port_load_map_game(game_manager_now(), &tag); }
      float dt = app ? F(app, 0xE0) : 0;
      if (sTotal % 60 == 0 || (sActors != last && sTotal < 4000 && (sActors > 2 * last || last > 2 * sActors)))
         WHBLogPrintf("[sync] frame %d (level %d): %u objects, level parts %u, dt %u us, rand %u, player %p", sTotal, sFrame, (unsigned)sActors, (unsigned)sPartMost, (unsigned)(dt * 1e6f), (unsigned)sRandCalls, player_actor(0));
         sPartMost = 0;
      last = sActors;
      extern uint8_t *game_manager;
      if (sTotal == 200 && !port_net && game_manager && app) { // what "press any button" on the title screen does
         port_main_player_game(game_manager, 0);
         uint32_t in = W(app, 0x30);
         if (in) ((void (*)(uint32_t, uint32_t, int, int))W(W(in, 0), 0x38))(in, 0, 1, 1);
         WHBLogPrintf("[sync] main player %d, input %08x", (int)W(game_manager, 0x6C), (unsigned)in);
      }
      if (game_manager && sFrame >= 0 && sFrame % 300 == 0) {
         uint32_t z = W(game_manager, 0x224);
         WHBLogPrintf("[sync] input %08x, mode %u, enabled %u, listeners %u/%u, wii pad %u", (unsigned)z, (unsigned)W(game_manager, 0x22C), z ? (unsigned)W(z, 0x24) : 9, z ? (unsigned)W(W(z, 0x18), 4) : 9, z ? (unsigned)W(W(z, 0x18), 16) : 9, z ? (unsigned)W(z, 0x38) : 9);
         for (int i = 0; z && i < 4; i++) {
            uint32_t d = i < (int)W(z, 0x38) ? W(W(z, 0x34), 4 * i) : 0;
            WHBLogPrintf("[sync] config %d %08x, device %08x: %08x %08x %08x %08x", i, (unsigned)W(z, 0x4C + 4 * i), (unsigned)d, d ? (unsigned)W(d, 4) : 0, d ? (unsigned)W(d, 8) : 0, d ? (unsigned)W(d, 12) : 0, d ? (unsigned)W(d, 16) : 0);
         }
         // the action maps: a red-black tree from +0x28 (first node at +8), node: left, parent, right, ..., map at +0x10
         uint32_t node = z ? W(z, 0x30) : 0, end = z + 0x28;
         for (int i = 0; node && node != end && i < 12; i++) {
            WHBLogPrintf("[sync] map %08x: actions %u, config %08x, category %u, on %u", (unsigned)node, (unsigned)W(node, 0x14), (unsigned)W(node, 0x1C), (unsigned)W(node, 0x20), (unsigned)W(node, 0x24));
            if (W(node, 4)) { node = W(node, 4); while (W(node, 0)) node = W(node, 0); }
            else { uint32_t up = W(node, 8) & ~1u; while (up != end && node == W(up, 4)) { node = up; up = W(node, 8) & ~1u; } node = up; }
         }
      }
      if (game_manager && sFrame >= 0 && sFrame % 300 == 0)
         for (int i = 0; i < sPlayers; i++) { uint8_t *p = player_actor(i); WHBLogPrintf("[sync] player %d: active %u, gone %u, characters %u/%u", i + 1, (unsigned)W(p, 0x20), (unsigned)W(p, 0x30), (unsigned)W(p, 0x44), (unsigned)W(p, 0x38)); }
      if (sAuto && sFrame == 420) { static int leave = -1; if (leave < 0) leave = port_cfg("leavetest"); if (leave) { WHBLogPrintf("[sync] leaves, for the test"); port_net_leave(); } }
      if (port_sync && sFrame < 0 && sTotal % 60 == 10 && game_manager && W(game_manager, 0x14)) { // on its way to the level
         uint8_t *g = game_manager, *c = (uint8_t *)(uintptr_t)W(g, 0x14);
         WHBLogPrintf("[sync] loading %d: screen %08x step %u, own map %u, map %08x, to load %u, prepared %u, paused %u, picture %.40s", sTotal, (unsigned)W(c, 0), (unsigned)W(c, 0x54),
                      (unsigned)W(c, 0x44), (unsigned)W(c, 0x3C), (unsigned)W(g, 0x124), (unsigned)W(g, 0x138), (unsigned)W(g, 0x1C), (char *)g + 0x258);
         for (uint32_t i = 0; i < W(g, 0x124) && i < 4; i++) WHBLogPrintf("[sync]   to load %08x", (unsigned)W(W(g, 0x120), i * 4));
         for (uint32_t i = 0; i < W(g, 0x138) && i < 4; i++) WHBLogPrintf("[sync]   prepared %08x", (unsigned)W(W(g, 0x134), i * 4));
      }
      // Dead one after the other: soon, late, and in the same frame
      static const int apart[4] = {40, 5, 150, 0};
      for (int i = 0; sAuto && i < 2 && port_cfg("doodtest"); i++) {
         int n = sFrame / 420, at = sFrame % 420, second = i != (n & 1);
         if (sFrame < 200 || at != 200 + (second ? apart[n & 3] : 0) || !sController[i]) continue;
         WHBLogPrintf("[sync] player %d dies, for the test, frame %d", i + 1, sFrame);
         port_kill_game(sController[i]);
      }
      if (sAuto && port_net_me == 1 && sFrame == 500 && sController[0] && port_cfg("uiteendood")) { // really different: player 1 dies on this console only
         WHBLogPrintf("[sync] player 1 dies here only, for the test, frame %d", sFrame);
         port_kill_game(sController[0]);
      }
      if (sAuto && (sFrame == 200 || sFrame == 300) && port_cfg("deurtest") && sController[0]) { // powers they have already
         static const uint32_t powers[5] = { 0xF48D2059u, 0x4C673AFEu, 0xF02301C2u, 0xBD699071u, 0x9A6F5797u };
         for (int i = 0; i < 5; i++) { uint32_t event[4] = { 0, 0, powers[i], 1 }; port_give_game(sController[0], event); }
         WHBLogPrintf("[sync] all five powers given once more, for the test, frame %d", sFrame);
      }
      if (sAuto && sFrame >= 420 && sFrame % 420 == 0 && port_cfg("deurtest")) { // black, and back to the last checkpoint
         WHBLogPrintf("[sync] black, for the test, frame %d", sFrame);
         uint32_t nobody = 0;
         port_back_game(game_manager, &nobody);
      }
      if ((sAuto || !port_net) && sFrame >= 0) teleport_test();
      if (!port_net && sFrame == 250 && port_cfg("uitval")) for (int i = 2; i < sPlayers; i++) { // players 3 and 4 leave
         uint8_t *p = player_actor(i);
         sOff |= 1 << i;
         WHBLogPrintf("[sync] player %d leaves, for the test, active %u", i + 1, p ? (unsigned)W(p, 0x20) : 9);
         if (p && W(p, 0x20)) port_player_off_game(game_manager, (uint32_t)i);
      }
      if (!port_net && sFrame >= 0 && sFrame % 10 == 0) for (int i = 0; i < sPlayers && i < 2; i++) { // how they are: active, in a bubble or dead
         uint8_t *p = player_actor(i), *b = body(i);
         if (p) WHBLogPrintf("[how] %d player %d: %d %d, active %u, mode %u, %u", sFrame, i + 1, b ? (int)(F(b, 0xA4) * 10) : 0, b ? (int)(F(b, 0xA8) * 10) : 0, (unsigned)W(p, 0x20), (unsigned)W(p, 0x40), (unsigned)W(p, 0xD4));
      }
      if (!port_net) camera_leaves();
      if ((sAuto || !port_net) && sFrame >= 0 && sFrame % 60 == 0 && camera()) { uint8_t *c = camera(); for (uint32_t i = 0; i < W(c, 0x120) && i < 8; i++) { uint32_t *l = (uint32_t *)(W(c, 0x11C) + i * 32), who = l[0]; uint8_t *p = port_player_of_game(game_manager, &who, 1); WHBLogPrintf("[where] %d camera %u: %08x, player %d", sFrame, (unsigned)i, (unsigned)who, p ? (int)W(p, 0x10) + 1 : 0); } }
      int end = port_cfg("laateinde") ? 1800 : 240;
      if (sAuto && sFrame >= end && port_cfg("endtest")) { // the end of the level, as Ray_AIMedalBehavior::processEndLevel
         if (sFrame == end) { sEnding = 0; port_end_prepare_game(game_manager); }
         uint32_t map = W(game_manager, 0x11D0);
         if (sFrame >= end + 60 && !sEnding && map && port_map_prepared_game(game_manager, &map)) {
            WHBLogPrintf("[sync] the end of the level, for the test, frame %d", sFrame);
            sEnding = 1;
            ((void (*)(void *, int, int))W(W(game_manager, 0), 0xB4))(game_manager, 1, 1);
            port_end_game(game_manager);
         }
      }
      if ((sAuto || !port_net) && sFrame >= 0 && sFrame % 60 == 0) for (int i = 0; i < sPlayers; i++) { uint8_t *a = body(i); if (a) WHBLogPrintf("[where] %d player %d: %.1f %.1f", sFrame, i + 1, F(a, 0xA4), F(a, 0xA8)); }
      if (sAuto && sFrame == 420 && port_cfg("maptest")) { WHBLogPrintf("[sync] to the map, for the test"); port_to_map(game_manager, 0); }
      if (sAuto && sFrame == 420 && port_cfg("titletest")) { WHBLogPrintf("[sync] to the title, for the test"); W(game_manager, 0x68) = 1; }
      sTotal++;
      if (sFrame >= 0) {
         if (sInputFrame != sFrame) { // the game did not read the controllers this time
            NetInput all[PLAYERS];
            WHBLogPrintf("[sync] no controllers read in frame %d", sFrame);
            port_sync_inputs(0, 0, 0, all);
         }
         if (port_net) {
            uint8_t *gm = game_manager_now();
            if (sInLevel && gm && !W(gm, 0x80) && !port_result.finished) port_result.frames++;
            who_left();
            camera_leaves();
            mend();
         }
         if (port_net) port_net_hash((uint32_t)sFrame, sHash);
         sFrame++;
         seed_set((uint32_t)sFrame * 2654435761u + (uint32_t)sMaps);
         record();
      }
      sHash = 2166136261u;
      if (sClock) { sClock++; W(app, 0xEC) = 0; W(app, 0xF0) = sClock * 1012500u; }
      if (sFrame >= 0 && sFrame < FRAMES && sOut) {
         struct rec r = {0xFFFFFFFFu, (uint32_t)sFrame, dt, 0, 0, 0};
         uint32_t calls = sRandCalls;
         memcpy(&r.y, &calls, 4);
         fwrite(&r, sizeof(r), 1, sOut);
      }
      if (sFrame == FRAMES && sOut) { fclose(sOut); sOut = NULL; WHBLogPrintf("[sync] done"); }
      sActors = 0;
   }
   extern int port_net_stop; // net.c: enough of waiting
   if (port_net_stop && sFrame >= 0 && port_sync) { port_net_stop = 0; WHBLogPrintf("[sync] stops"); port_to_map(game_manager_now(), 0); }
   tags();
   port_mainmenu_frame();
   port_awards_frame();
   port_frame_game(worlds);
}

// Ray_PlayerControllerComponent::Receive: a button reaches a character
__asm__(".section .text.port_receive,\"ax\",@progbits\n.global port_receive\n.type port_receive,@function\n"
        "port_receive: stwu 1,-48(1)\nmflr 0\nstw 0,52(1)\nstw 3,8(1)\nstw 4,12(1)\nstw 5,16(1)\nstfd 1,24(1)\n"
        "bl port_receive_c\nlwz 3,8(1)\nlwz 4,12(1)\nlwz 5,16(1)\nlfd 1,24(1)\nlwz 0,52(1)\nmtlr 0\naddi 1,1,48\n"
        "lwz 0,0x5c(3)\nb port_receive_game\n.previous\n");
STUB(port_receive_game, "0xDEAD001C");
void port_receive_c(uint8_t *c, uint32_t player, uint32_t *action, float v)
{
   if (W(c, 0x5C) < PLAYERS) sController[W(c, 0x5C)] = c;
   static int n;
   if (sFrame > 260 && n < 40) {
      n++;
      WHBLogPrintf("[sync] frame %d: action %08x of player %u, value %d%%, to player %u (on %u, off %u)", sFrame, (unsigned)*action, (unsigned)player, (int)(v * 100), (unsigned)W(c, 0x5C), (unsigned)W(W(c, 8), 0x24), (unsigned)W(c, 0x11C8C));
   }
}

int port_sync_frame(void) { return sFrame; }

// From the online menu to the level that was chosen (mainmenu.c), as clean as a game that has just been started: the
// title screen ran for another time on each console, with other players there.
void port_save_online(void); // wii_nand.c
void port_base_map_game(void *gm); // GameManager::mayLoadBaseMap
STUB(port_base_map_game, "0xDEAD0047");
void port_base_map_off_game(void *gm); // GameManager::mayUnloadBaseMap
STUB(port_base_map_off_game, "0xDEAD0048");
void port_sync_online(uint32_t tag)
{
   uint8_t *gm = game_manager_now(), *app = port_singletons;
   WHBLogPrintf("[sync] online, level %08x", (unsigned)tag);
   for (int i = 1; i < 4; i++) { uint8_t *p = player_actor(i); if (p && W(p, 0x20)) port_player_off_game(gm, (uint32_t)i); }
   sPlay = !port_cfg("synctest");
   if (sPlay && port_cfg("autoplay")) {
      sAuto = 1;
      if (port_cfg("rondreis")) {
         FILE *f = fopen("fs:/vol/external01/rayman/online_next.txt", "r");
         memset(sTourList, 0, sizeof(sTourList));
         for (int i = 0; f && i < 11; i++) { unsigned t, a; if (fscanf(f, "%x %u", &t, &a) != 2) break; sTourList[i].tag = t; sTourList[i].at = a; }
         if (f) fclose(f);
         sNext = sTourList[0].tag; sNextAt = sTourList[0].at; sTourNow = 1;
      }
      if (port_cfg("vogeltest")) { sNext = 0xE13B4183u; sNextAt = 60; } // the bird boss
      if (!sOut && (sOut = fopen("fs:/vol/external01/rayman/sync.bin", "wb"))) setvbuf(sOut, NULL, _IOFBF, 1 << 16);
   }
   if (!sSeen) sSeen = MEMAllocFromDefaultHeapEx(SEEN_FRAMES * SEEN * sizeof(Seen), 64);
   sFrame = -1;
   sInputFrame = -2;
   sPlayers = port_net_players;
   sOff = 0;
   memset(sController, 0, sizeof(sController));
   sTotal = sMaps = 0;
   sClock = 0;
   sActors = 0;
   sRand = 1;
   seed_set(1);
   clouds_reset();
   port_save_online();
   port_sync = 1; // from here on it saves in the folder of online play
   if (sPlay) port_pads_online();
   // The game's clocks run from when the console was started, and what is loaded now keeps the time it was loaded at (a
   // cage: hits by falling on it count from a second later). They start from nothing here, so that all of it is before
   // the time port_map_loaded gives them: with a console that had been on for 38 minutes a cage could not be opened.
   if (app && port_cfg("langaan")) W(app, 0xE8) = 137000; // for a test: on for that long
   if (app && !port_cfg("oudeklok")) { W(app, 0xE8) = 1000; F(app, 0xD0) = 1.0f; F(app, 0xD4) = 1.0f; }
   ((void (*)(void *))W(W(gm, 0), 0x9C))(gm); // clearWholeGameState, as for a new file
   port_main_player_game(gm, 0);
   uint32_t in = app ? W(app, 0x30) : 0;
   if (in) ((void (*)(uint32_t, uint32_t, int, int))W(W(in, 0), 0x38))(in, 0, 1, 1);
   // The map that is always there, with the players in it: a console that came back to the title screen has thrown it away,
   // and a level waits for it. One that has just been started still has it: that one loads it again too, as its objects
   // otherwise come in another order.
   port_base_map_off_game(gm);
   port_base_map_game(gm);
   gm[0x258] = 0; // the picture of the loading screen, from the world this console was in last: none, on both
   W(gm, 0x288) = 0;
   port_load_map_game(gm, &tag);
}

// Back on the title screen after playing online: everything as on this console alone
void port_sync_offline(void)
{
   if (sFrame < 0) return;
   WHBLogPrintf("[sync] offline again");
   port_net_leave();
   if (sOut) { fclose(sOut); sOut = NULL; }
   port_sync = 0;
   sFrame = -1;
   sClock = 0;
   memset(port_characters, 0, sizeof(port_characters));
   ((void (*)(void *))W(W(game_manager_now(), 0), 0x9C))(game_manager_now());
   port_pads_local();
}

// The buttons (Classic Controller) of each player in this frame
static uint32_t test_buttons(int player, float *x)
{
   *x = 0;
   if (sFrame < 0) return 0;
   int f = sFrame;
   if (sSkip && port_skip.frame && port_skip.frame + 2 >= (uint32_t)f) { // "syncskip": player 1 wants to skip, player 2 a while later
      uint32_t in = (uint32_t)f - port_skip.since, from = player ? 60 : 10;
      return in >= from && in < from + 6 ? 0x10 : 0;
   }
   if (sShift && player == 0 && f >= 300 && f < 420) f--;
   if (player && f < 240) return f % 60 < 6 ? 0x40 : 0; // joins with a button
   uint32_t part = (uint32_t)f / 24, at = (uint32_t)f % 24, h = 0;
   uint32_t v = (part * 2654435761u) ^ ((uint32_t)player * 0x9E3779B9u + 77u);
   v ^= v >> 15; v *= 0x2C1B3C6Du; v ^= v >> 12;
   *x = part % 24 < 20 || (v & 1) ? 1.0f : -1.0f;       // to the right, now and then back
   if ((v >> 4 & 3) < 2 && at < 18) h |= 0x40;           // jump, held
   else if ((v >> 4 & 3) == 2) h |= (at / 6 & 1) ? 0x20 : 0; // attack, twice
   return h;
}

// For the controllers (wii_kpad.c), once a frame: what this console's player holds now, and what all players hold in
// the frame that begins.
int port_sync_real(void) { return sPlay; }
int port_sync_players(void) { return sPlayers; }
void port_sync_inputs(uint16_t hold, float x, float y, NetInput all[PLAYERS])
{
   static NetInput kept[PLAYERS];
   if (sFrame < 0) { memset(all, 0, sizeof(kept)); return; }
   if (sInputFrame == sFrame) { memcpy(all, kept, sizeof(kept)); return; }
   int f = sInputFrame = sFrame;
   NetInput now[PLAYERS] = {{hold, (int8_t)(x * 100), (int8_t)(y * 100)}};
   if (!sPlay || sAuto) {
      for (int i = 0; i < sPlayers; i++) { float tx; now[i].hold = (uint16_t)test_buttons(i, &tx); now[i].x = (int8_t)(tx * 100); now[i].y = 0; if (!port_net && sOff >> i & 1) memset(&now[i], 0, sizeof(now[i])); }
      if (port_net) now[0] = now[port_net_me & 3];
   }
   if (port_net) {
      now[0].hold = (uint16_t)(sMendAsk ? now[0].hold | MEND_KEY : now[0].hold & ~MEND_KEY);
      port_net_frame((uint32_t)f, now[0], all);
      for (int i = 0; i < sPlayers; i++) if (all[i].hold & MEND_KEY) { all[i].hold &= (uint16_t)~MEND_KEY; sMendNow = 1; }
   }
   else memcpy(all, now, sizeof(now));
   // The others join by themselves, and one after the other: the game hands out the characters in the order in which players
   // come in. Until then their buttons do nothing (any button would let them in), but for the vote to skip a scene.
   int scene = port_skip.frame && (uint32_t)f - port_skip.frame <= 2, turn = 1;
   for (int i = 1; sPlay && i < sPlayers; i++) {
      uint8_t *p = player_actor(i);
      if (!p || W(p, 0x20) || scene) continue;
      memset(&all[i], 0, sizeof(all[i]));
      if (sOff >> i & 1 || (port_net && !port_net_there(i, (uint32_t)f))) continue;
      if (turn && f > 60 && f % 30 < 6) all[i].hold = 0x40;
      turn = 0;
   }
   memcpy(kept, all, sizeof(kept));
}

// GameManager::onMapLoaded: everything of the level is there and it begins. From here on both consoles do the same.
void port_map_loaded_game(uint8_t *manager, uint32_t *world);
STUB(port_map_loaded_game, "0xDEAD001D");
volatile uint32_t port_board_tag;
void port_map_loaded(uint8_t *manager, uint32_t *world)
{
   if (W(manager, 0x160) != port_board_tag) { // the level's tag; the end of a level is a map too, and leaves it as it is
      port_board_tag = W(manager, 0x160);
      WHBLogPrintf("[board] level %08x", (unsigned)port_board_tag);
   }
   uint8_t *app = port_singletons;
   sMaps++;
   WHBLogPrintf("[sync] map loaded at frame %d, %u objects so far", sTotal, (unsigned)sActors);
   // A console that has been on the world map shows its loading screen as a map of its own, one that has just been
   // started does not: only the level itself is the beginning
   uint32_t screen = W(manager, 0x14);
   int level = screen && ((int (*)(uint32_t, uint32_t))W(W(screen, 0), 0xC))(screen, 0xF9D0FE7Du);
   if (port_sync && sFrame < 0) WHBLogPrintf("[sync] it is %s", level ? "the level" : "a loading screen");
   if (port_sync && sFrame >= 0) { // online: the end of a level is not the level any more; the level again is
      WHBLogPrintf("[sync] frame %d: a map, %s", sFrame, level ? "the level" : "not a level");
      sInLevel = level;
      if (level && port_mend == MEND_LEVEL) { // from the beginning, so all of it
         memset(port_result.lums, 0, sizeof(port_result.lums)); memset(port_result.hits, 0, sizeof(port_result.hits)); memset(port_result.bubbles, 0, sizeof(port_result.bubbles));
         port_result.frames = 0;
      }
   }
   if (port_sync && app && sFrame < 0 && (level || !sPlay)) {
      if (port_net) port_net_begin();
      mend_begin();
      sMaps = 1; // port_view_ready: the same number on both consoles
      F(app, 0xD0) = F(app, 0xD4) = port_cfg("oudeklok") ? 10.0f : 1000.0f; // later than anything that was loaded, see port_sync_online
      W(app, 0xE8) = 100000;
      sClock = 1;
      W(app, 0xEC) = 0;
      W(app, 0xF0) = 1012500u;
      sRand = 1;
      seed_set(1);
      clouds_reset();
      sRandCalls = 0;
      sFrame = 0;
      sActors = 0;
      sHash = 2166136261u;
   }
   else if (port_sync && app) { sRand = (uint32_t)sMaps; sClock = (sClock + 599) / 600 * 600; }
   port_map_loaded_game(manager, world);
}

// PhysWorld::update. The ropes of a level hang in it while the rest is still being loaded, and that takes longer on one
// console than on the other: keep them still until the level begins.
void port_physics_game(void *physics, float dt);
STUB(port_physics_game, "0xDEAD001E");
void port_physics(uint8_t *physics, float dt)
{
   extern uint8_t *game_manager;
   if (port_sync && (sFrame < 0 || (game_manager && W(game_manager, 0x80)))) return; // +0x80: a level is being loaded
   port_physics_game(physics, dt);
}

// World::isPhysicalReady, for a view and for all of it: the answer both consoles have. The question is told from
// others by where it is asked (the distance from the start of the game's code), how many levels began, and the place.
extern char __game_text_start[];
int port_view_ready_game(void *world, void *box);
STUB(port_view_ready_game, "0xDEAD001F");
int port_view_ready(void *world, uint8_t *view)
{
   int here = port_view_ready_game(world, view + 0x24);
   if (!port_net || sFrame < 0) return here;
   uint32_t k = ((uint32_t)__builtin_return_address(0) - (uint32_t)__game_text_start) * 2654435761u + (uint32_t)sMaps * 40503u;
   uint32_t kind = k ^ k >> 16;
   for (int i = 0; i < 0x10; i += 4) k = (k ^ W(view, 0x24 + i)) * 16777619u; // two corners; what follows is not the same on both
   static uint32_t told;
   if (sAuto && k != told) {
      told = k;
      WHBLogPrintf("[sync] frame %d: is it there, %.4f %.4f to %.4f %.4f (%08x %08x): %d", sFrame, F(view, 0x24), F(view, 0x28), F(view, 0x2C), F(view, 0x30), (unsigned)W(view, 0x34), (unsigned)W(view, 0x38), here);
   }
   k ^= k >> 16;
   if (sAuto && port_net_me == 1 && port_cfg("deurtest")) k++; // for a test: never the same place
   return port_net_ready((uint16_t)((kind ^ kind >> 8) << 8 | (k & 0xFF)), here);
}

int port_world_ready_game(void *world);
int port_world_ready_more(void *world);
STUB(port_world_ready_more, "0xDEAD0020");
__asm__(".section .text.port_world_ready_game,\"ax\",@progbits\n.global port_world_ready_game\n.type port_world_ready_game,@function\n"
        "port_world_ready_game: stwu 1,-0x20(1)\nb port_world_ready_more\n.previous\n");
static int sOneMap;
int port_world_ready(void *world)
{
   int here = port_world_ready_game(world);
   if (!port_net || sFrame < 0 || sOneMap) return here;
   uint32_t k = ((uint32_t)__builtin_return_address(0) - (uint32_t)__game_text_start) * 2654435761u + (uint32_t)sMaps * 40503u;
   k ^= k >> 16;
   return port_net_ready((uint16_t)((k ^ k >> 8) << 8 | 0x5A), here);
}

// GameManager::isPreloadedMapLoaded: several maps are loaded beforehand (the end of the level, a loading screen) and the
// question above does not say which: one console went to the end when the other had only the other map. So it goes by map.
int port_map_ready_game(void *gm, const uint32_t *map);
void port_map_ready_more(void);
STUB(port_map_ready_more, "0xDEAD0053");
__asm__(".section .text.port_map_ready_game,\"ax\",@progbits\n.global port_map_ready_game\n.type port_map_ready_game,@function\n"
        "port_map_ready_game: stwu 1,-16(1)\nb port_map_ready_more\n.previous\n");
// The number of a map tells how many were loaded before it, so it is another one on a console that played other levels: with
// four players none got to the end, and the level went on behind a white picture. Its file has the same name everywhere:
// GameManager +0x248 is a tree of them (a node: the two under it, at +0xC the name, at +0x44 the number).
static const char *map_name(uint32_t node, uint32_t map, int deep)
{
   if (node < 0x10000000u || (node & 3) || deep > 24) return NULL;
   if (W(node, 0x44) == map) return (const char *)(uintptr_t)(node + 0xC);
   const char *n = map_name(W(node, 0), map, deep + 1);
   return n ? n : map_name(W(node, 4), map, deep + 1);
}
int port_map_ready(void *gm, const uint32_t *map)
{
   sOneMap++;
   int here = port_map_ready_game(gm, map);
   sOneMap--;
   if (!port_net || sFrame < 0) return here;
   const char *name = map_name(W(gm, 0x248), *map, 0);
   uint32_t k = 2166136261u;
   for (int i = 0; name && i < 48 && name[i]; i++) k = (k ^ (uint8_t)name[i]) * 16777619u;
   k ^= k >> 16;
   k = (k ^ k >> 8) & 0xFF;
   static uint32_t told[4];
   static int at;
   if (*map != told[0] && *map != told[1] && *map != told[2] && *map != told[3]) {
      told[at++ & 3] = *map;
      WHBLogPrintf("[sync] frame %d: map %08x is %.48s (%02x), %s", sFrame, (unsigned)*map, name ? name : "without a name", (unsigned)k, here ? "loaded" : "not loaded yet");
   }
   if (port_cfg("oudekaart")) k = ((*map + (port_net_me == 1 && *map == W(gm, 0x11D0) ? 0x01000000u : 0)) * 2654435761u) >> 24; // for a test: as it was, and another history on the second console
   return port_net_ready((uint16_t)(0xA7 << 8 | k), here);
}

// An object takes part from the frame in which its pictures are loaded, and that is up to the SD card: on one console a
// frame later, or two objects the other way round. While the list of what moves in this frame is made (addObjectInGroup-
// ForUpdate), online waits for them instead. Nearly all were loaded long before; this is for the odd one that was not.
#define READY_HOOK(name) \
   int name##_game(void *o); void name##_more(void); STUB(name##_more, "0xDEAD0053"); \
   __asm__(".section .text." #name "_game,\"ax\",@progbits\n.global " #name "_game\n.type " #name "_game,@function\n" #name "_game: stwu 1,-16(1)\nb " #name "_more\n.previous\n");
#define ADD_HOOK(name, frame) \
   int name##_game(void *o, void *group, int on); void name##_more(void); STUB(name##_more, "0xDEAD0053"); \
   __asm__(".section .text." #name "_game,\"ax\",@progbits\n.global " #name "_game\n.type " #name "_game,@function\n" #name "_game: stwu 1," #frame "(1)\nb " #name "_more\n.previous\n");
READY_HOOK(port_actor_ready)
READY_HOOK(port_scene_ready)
ADD_HOOK(port_add, -32)
ADD_HOOK(port_scene_add, -48)
ADD_HOOK(port_active, -32)
// ResourceManager::synchronize gives what was asked for to the thread that loads, and takes in what has come. It also frees
// what nobody uses and tells objects about their files: once a frame, not while waiting.
static int sPumping;
void port_res_destroy_game(void *manager, int a, int b);
STUB(port_res_destroy_game, "0xDEAD0053");
void port_res_tell_game(void *manager);
STUB(port_res_tell_game, "0xDEAD0053");
void port_res_destroy(void *manager, int a, int b) { if (!sPumping) port_res_destroy_game(manager, a, b); }
void port_res_tell(void *manager) { if (!sPumping) port_res_tell_game(manager); }
int port_irq_enable_for_block(void);
void port_irq_restore_after_block(int);
static int sAdding;
static void *sResources;
void port_files_game(void *manager);
STUB(port_files_game, "0xDEAD0053");
void port_files(void *manager) { sResources = manager; port_files_game(manager); } // ResourceManager::synchronize, once a frame
static uint32_t sLoadWaits, sLoadMs, sLoadMost, sLoadLate;
#define LOAD_MOST 3000 // ms
static int ready(void *o, int (*game)(void *))
{
   int is = game(o);
   static int off = -1; // "nietwachten": as it was before, for a test
   if (off < 0) off = port_cfg("nietwachten");
   if (off || is || !sResources || !sAdding || !port_sync || sFrame < 0) return is;
   int state = (int)W(o, 0x10);
   static struct { void *o; int frame; } late[64]; // these did not come: not every frame again
   uint32_t h = ((uint32_t)o >> 4) % 64;
   if (late[h].o == o && late[h].frame <= sFrame && sFrame - late[h].frame < 600) return 0;
   static int gave = -1; // up, in this frame
   if (gave == sFrame) return 0;
   OSTime t0 = OSGetSystemTime();
   uint32_t ms = 0;
   if (!W(o, 0xA0)) ((void (*)(void *))W(W(o, 0), 152))(o); // its files are not asked for yet: loadResources, as World::loadInRangeResources does later in the frame
   while (!is && ms < LOAD_MOST) {
      int irq = port_irq_enable_for_block();
      OSSleepTicks(OSMicrosecondsToTicks(300));
      port_irq_restore_after_block(irq);
      sPumping++;
      port_files_game(sResources);
      sPumping--;
      is = game(o);
      ms = (uint32_t)OSTicksToMilliseconds(OSGetSystemTime() - t0);
   }
   sLoadWaits++;
   sLoadMs += ms;
   if (ms > sLoadMost) sLoadMost = ms;
   if (!is) { gave = sFrame; sLoadLate++; late[h].o = o; late[h].frame = sFrame; }
   if (ms > 30 || !is || sAuto) WHBLogPrintf("[sync] frame %d: an object was loaded after %u ms%s, at %.1f %.1f, state %d to %d, %08x %08x", sFrame, (unsigned)ms, is ? "" : ": NOT", F(o, 0xA4), F(o, 0xA8), state, (int)W(o, 0x10), (unsigned)W(o, 0), (unsigned)W(o, 4));
   return is;
}
int port_actor_ready(void *o) { return ready(o, port_actor_ready_game); }
int port_scene_ready(void *o) { return ready(o, port_scene_ready_game); }
int port_add(void *o, void *group, int on) { sAdding++; int at = port_add_game(o, group, on); sAdding--; return at; }
// World::buildActiveObjectsList, for one of four views: which objects take part. What belongs to a group (SubSceneActor) gets
// its place in the level when the group is loaded, and the list of that place may have been read by then: it came a frame
// later than on a console where the group was there already. So first the same round in which nothing happens but waiting,
// until nothing new turns up. A place (Cell) is read once for each frame number: these rounds have their own.
static int sTrying, sTurnedUp;
void port_active(void *o, void *frame) // Pickable::setActiveForFrame
{
   sAdding++;
   if (!sTrying) { port_active_game(o, frame, 0); sPart++; }
   else if (!(W(o, 0x1C) & (1u << 26 | 1u << 29)) && ((int (*)(void *))W(W(o, 0), 160))(o)) sTurnedUp = 1;
   sAdding--;
}
void port_build_game(void *world, int view, uint32_t *cells, uint32_t frame);
STUB(port_build_game, "0xDEAD0053");
// The number of this frame, where the game itself reads it: a Cell is read once for each number (Cell::enable), and what
// it holds only takes part in the round that reads it. With the same number in the waiting rounds the level stayed empty.
void port_start_frame_game(void *world);
STUB(port_start_frame_game, "0xDEAD0053");
static uint32_t *frame_number(uint32_t frame)
{
   static uint32_t *at;
   if (!at) {
      const uint32_t *code = (const uint32_t *)port_start_frame_game; // a branch to World::startFrame
      if (code[0] >> 26 == 18) code += (int32_t)((code[0] & 0x03FFFFFC) << 6) >> 8;
      // lis r3 at 0x24, addi r3,r3 at 0x28, lwz r31,x(r3) at 0x30
      if (code[9] >> 16 != 0x3C60 || code[10] >> 16 != 0x3863 || code[12] >> 16 != 0x83E3) OSFatal("frame number");
      at = (uint32_t *)((code[9] << 16) + (int16_t)code[10] + (int16_t)code[12]);
   }
   return *at == frame ? at : NULL;
}
void port_build(void *world, int view, uint32_t *cells, uint32_t frame)
{
   static int off = -1;
   if (off < 0) off = port_cfg("nietwachten");
   if (view == 0) { if (sPart > sPartMost) sPartMost = sPart; sPart = 0; }
   uint32_t *number = view == 0 && !off && port_sync && sFrame >= 0 && sResources ? frame_number(frame) : NULL;
   if (number) {
      sTrying = 1;
      for (int i = 0; i < 8; i++) {
         sTurnedUp = 0;
         *number = (frame ^ 0x40000000u) + (uint32_t)(i & 1) * 0x10000000u;
         for (int v = 0; v < 4; v++) { cells[v * 5 + 1] = 0; port_build_game(world, v, cells + v * 5, *number); }
         if (!sTurnedUp) break;
         if (sAuto) WHBLogPrintf("[sync] frame %d: something new turned up, round %d", sFrame, i + 1);
      }
      sTrying = 0;
      *number = frame;
      cells[1] = 0;
   }
   port_build_game(world, view, cells, frame);
}
int port_scene_add(void *o, void *group, int on) { sAdding++; int at = port_scene_add_game(o, group, on); sAdding--; return at; }

// Ray_PlayerControllerComponent::isPowerUpEnabled, for what the nymphs give (attack, glide, wall run, dive, get small).
// Online begins with an empty file, so there is nothing yet: both players have it all, in every level
int port_power_game(void *powers, const uint32_t *id);
STUB(port_power_game, "0xDEAD004B");
int port_power(void *powers, const uint32_t *id)
{
   int has = port_power_game(powers, id);
   if (!port_sync) return has;
   static uint32_t told[8];
   for (int i = 0; i < 8 && sAuto && told[i] != *id; i++)
      if (!told[i]) { told[i] = *id; WHBLogPrintf("[sync] power %08x: %d in the file, on", (unsigned)*id, has); break; }
   return 1;
}

// The bird boss: "vogeltest" hits its lump now and then, as a player does it, so that a test sees the whole fight
void port_bird_game(uint8_t *ai, float dt);
STUB(port_bird_game, "0xDEAD0053");
void port_bird_event(uint8_t *ai, const uint32_t *event); // Ray_BossBirdAIComponent::onEvent
STUB(port_bird_event, "0xDEAD0053");
void port_bird_bubo(uint8_t *ai);
STUB(port_bird_bubo, "0xDEAD0053");
void port_bird(uint8_t *ai, float dt)
{
   static uint32_t was = 99;
   static int since, test = -1;
   if (W(ai, 0xB4) != was) { was = W(ai, 0xB4); since = sFrame; WHBLogPrintf("[sync] frame %d: the bird is in phase %u", sFrame, (unsigned)was); }
   if (test < 0) test = port_cfg("vogeltest");
   if (test && was > 0 && sFrame - since == 110) {
      const uint32_t *code = (const uint32_t *)port_bird_bubo; // triggerBubo makes an EventTrigger: lis at 0x2C, addi at 0x34
      if (code[0] >> 26 == 18) code += (int32_t)((code[0] & 0x03FFFFFC) << 6) >> 8;
      if (code[11] >> 16 != 0x3C80 || code[13] >> 16 != 0x38A4) { WHBLogPrintf("[sync] no hit: %08x %08x", (unsigned)code[11], (unsigned)code[13]); test = 0; }
      else { uint32_t e[12] = {(code[11] << 16) + (int16_t)code[13], W(ai, 0xC0), 0, 1}; port_bird_event(ai, e); }
   }
   port_bird_game(ai, dt);
}
