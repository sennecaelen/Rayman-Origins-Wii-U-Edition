// The achievements. The game reports what happens to a reward system of its own (RewardManager) that it never shows on the
// Wii; its functions pass by here first. What a file on the save screen already has counts too: it is read on the world map.
// The counters and the dates are one file next to the saves, for all files together. gx_menu.h draws the notice and the list.
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "mainmenu.h"
#include "lobby.h"
#include "net.h"
#include "net_levels.h"
#include "net_info.h"
#include "port.h"

#define W(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
enum { GM_UNIVERSE = 0x15C, GM_LEVEL = 0x160 };
extern uint8_t *game_manager; // wii_kpad.c

enum { C_LUMS, C_KINGS, C_ELECTOONS, C_TEETH, C_MEDALS, C_CUPS, C_TIMES, C_POPPED, C_BUBBLED, C_VACUUMED, C_HOVER, C_RUN, C_SWIM, C_DEATHS, C_HITS, COUNTERS }; // hover: ms, run and swim: cm
enum { A_LEVEL, A_BOSS, A_CAGE = 8, A_CHEST = 12, A_FOUR = 25, A_ALIVE = 27, A_TWO = 32, A_FOURPLAYERS, A_COSTUME = 35 };
static const uint32_t kBoss[] = {0x7FA419A0u, 0xE13B4183u, 0x0E620087u, 0x429026D4u, 0xB4229749u, 0xB4101955u, 0x4466E79Fu}; // A_BOSS and on
static const struct { uint8_t award, counter; uint32_t goal; } kGoals[] = {
   {9, C_ELECTOONS, 25}, {10, C_ELECTOONS, 100}, {11, C_ELECTOONS, 246}, {13, C_TEETH, 10}, {14, C_LUMS, 1000}, {15, C_LUMS, 25000}, {16, C_KINGS, 50},
   {17, C_MEDALS, 1}, {18, C_MEDALS, 25}, {19, C_CUPS, 1}, {20, C_CUPS, 10}, {21, C_CUPS, 31}, {22, C_TIMES, 25}, {23, C_POPPED, 50}, {24, C_BUBBLED, 250},
   {26, C_VACUUMED, 50}, {28, C_HOVER, 10 * 60000}, {29, C_RUN, 4200000}, {30, C_SWIM, 1000000}, {31, C_DEATHS, 100}, {34, C_HITS, 50}};
#define GOALS (sizeof(kGoals) / sizeof(kGoals[0]))

typedef struct { uint16_t year; uint8_t month, day; } Date; // year 0: not yet
typedef struct { uint32_t magic, size, count[COUNTERS]; Date date[AWARDS]; } AwardFile;
#define MAGIC 0x52415731u // RAW1
static AwardFile sNow = {MAGIC, sizeof(AwardFile)};
static volatile uint32_t sChanges, sSaved, sUrgent;
static uint8_t sQueue[AWARDS];
static int sQueued;
static float sPart[COUNTERS]; // less than one
static int sDied;             // in this level
volatile int port_award_notice;
volatile int64_t port_award_from;
static OSThread sThread __attribute__((aligned(16)));
static uint8_t sStack[0x4000] __attribute__((aligned(16)));

static void award_path(char *out, size_t size, const char *name) { snprintf(out, size, "%s/%s", port_save_root(), name); }

static int read_file(const char *name)
{
   char path[160];
   static AwardFile f;
   award_path(path, sizeof(path), name);
   FILE *in = fopen(path, "rb");
   if (!in) return 0;
   int ok = fread(&f, 1, sizeof(f), in) == sizeof(f) && f.magic == MAGIC && f.size == sizeof(f);
   fclose(in);
   if (ok) sNow = f;
   return ok;
}

static void write_file(void)
{
   char fresh[160], path[160];
   award_path(fresh, sizeof(fresh), "awards.new");
   award_path(path, sizeof(path), "awards.bin");
   for (char *p = fresh + strlen("fs:/vol/"); *p; p++) if (*p == '/') { *p = 0; mkdir(fresh, 0777); *p = '/'; }
   static AwardFile f;
   f = sNow;
   FILE *out = fopen(fresh, "wb");
   int ok = out && fwrite(&f, 1, sizeof(f), out) == sizeof(f);
   if (out) ok &= fclose(out) == 0;
   if (ok) { remove(path); ok = rename(fresh, path) == 0; }
   if (ok && port_installed) ok = port_save_flush();
   if (!ok) WHBLogPrintf("[awards] could not save %s", path);
}

// Writes on a core and at a priority where the game does not notice: soon after an achievement, else once a minute
static int save_main(int argc, const char **argv)
{
   uint32_t urgent = 0;
   for (int s = 0; !port_closing; s++) {
      OSSleepTicks(OSMillisecondsToTicks(500));
      uint32_t c = sChanges, u = sUrgent;
      if (c == sSaved || (u == urgent && s < 120)) continue;
      write_file();
      sSaved = c;
      urgent = u;
      s = 0;
   }
   if (sChanges != sSaved) write_file();
   return 0;
}

void port_ax_award_load(void); // wii_ax.c: the sound
void port_ax_award(void);
void port_awards_load(void)
{
   static int done;
   if (done++) return;
   int ok = read_file("awards.bin") || read_file("awards.new");
   WHBLogPrintf("[awards] %s, %d of %d", ok ? "read" : "none yet", port_awards_done(), AWARDS);
   port_ax_award_load();
   OSCreateThread(&sThread, (OSThreadEntryPointFn)save_main, 0, NULL, sStack + sizeof(sStack), sizeof(sStack), 25, OS_THREAD_ATTRIB_AFFINITY_CPU0);
   OSSetThreadName(&sThread, "Rayman achievements");
   OSResumeThread(&sThread);
}

int port_awards_done(void)
{
   int n = 0;
   for (int i = 0; i < AWARDS; i++) n += sNow.date[i].year != 0;
   return n;
}

void port_award_state(int i, AwardState *o)
{
   memset(o, 0, sizeof(*o));
   if (i < 0 || i >= AWARDS) return;
   Date d = sNow.date[i];
   o->done = d.year != 0; o->year = d.year; o->month = d.month; o->day = d.day;
   for (unsigned g = 0; g < GOALS; g++) {
      if (kGoals[g].award != i) continue;
      uint32_t by = kGoals[g].counter == C_HOVER ? 60000 : kGoals[g].counter == C_RUN || kGoals[g].counter == C_SWIM ? 100000 : 1; // in minutes, km
      o->now = sNow.count[kGoals[g].counter] / by;
      o->goal = kGoals[g].goal / by;
      if (o->now > o->goal) o->now = o->goal;
      if (o->goal == 1) o->goal = 0;
   }
}

static void award(int i)
{
   if (sNow.date[i].year) return;
   OSCalendarTime t;
   OSTicksToCalendarTime(OSGetTime(), &t);
   sNow.date[i] = (Date){(uint16_t)t.tm_year, (uint8_t)(t.tm_mon + 1), (uint8_t)t.tm_mday};
   sChanges++;
   sUrgent++;
   if (sQueued < AWARDS) sQueue[sQueued++] = (uint8_t)i;
   WHBLogPrintf("[awards] %d achieved", i);
}

static void counted(int c)
{
   sChanges++;
   for (unsigned g = 0; g < GOALS; g++) if (kGoals[g].counter == c && sNow.count[c] >= kGoals[g].goal) award(kGoals[g].award);
}
static void add(int c, float amount)
{
   if (!(amount > 0) || amount > 1e6f) return;
   sPart[c] += amount;
   uint32_t whole = (uint32_t)sPart[c];
   if (!whole) return;
   sPart[c] -= (float)whole;
   sNow.count[c] += whole;
   counted(c);
}
static void at_least(int c, uint32_t n) { if (n > sNow.count[c]) { sNow.count[c] = n; counted(c); } }

void port_award_restart(void) { sDied = 0; }
void port_award_lum(int king) { add(C_LUMS, 1); if (king) add(C_KINGS, 1); } // padscreen.c

static int mine(uint32_t player) { return !port_net || player == (uint32_t)port_net_me; } // online: not what the other one does

// RewardManager::Action_New(tag, player, amount)
void port_award_new_c(uint32_t tag, uint32_t player, float amount)
{
   static uint32_t seen[2];
   if (tag < 64 && !(seen[tag / 32] >> (tag & 31) & 1)) { seen[tag / 32] |= 1u << (tag & 31); WHBLogPrintf("[awards] first of event %u: player %u, %d/1000", (unsigned)tag, (unsigned)player, (int)(amount * 1000)); }
   if (port_net && player < PLAYERS && (tag == 0x15 || tag == 0x07)) { // for the podium: the same on all consoles
      if (tag == 0x15) port_result.hits[player] += (int)(amount + 0.5f);
      if (tag == 0x07) port_result.bubbles[player] += (int)(amount + 0.5f);
   }
   switch (tag) {
   case 0x03: if (!port_net || !mine(player)) add(C_HITS, amount); break; // the player is the one who is hit
   case 0x06: award(A_CAGE); break;
   case 0x07: if (mine(player)) add(C_BUBBLED, amount); break;
   case 0x08: if (mine(player)) { sDied = 1; add(C_DEATHS, amount); } break;
   case 0x0C: if (mine(player)) add(C_RUN, amount * 100); break;
   case 0x0D: if (mine(player)) add(C_SWIM, amount * 100); break;
   case 0x15: if (mine(player)) add(C_POPPED, amount); break;
   case 0x18: if (mine(player)) add(C_VACUUMED, amount); break;
   case 0x1C: award(A_FOUR); break;
   case 0x1D: award(A_COSTUME); break;
   }
}

static void finished(uint32_t tag)
{
   award(A_LEVEL);
   for (unsigned i = 0; i < sizeof(kBoss) / sizeof(kBoss[0]); i++) if (tag == kBoss[i]) award(A_BOSS + (int)i);
   for (int i = 0; i < LEVELS; i++) if (kLevels[i].tag == tag && kLevelInfo[i].kind == 2) award(A_CHEST);
}

// RewardManager::Action_GlobalEvent(tag, id)
void port_award_event_c(uint32_t tag, const uint32_t *id)
{
   uint32_t level = game_manager ? W(game_manager, GM_LEVEL) : 0;
   WHBLogPrintf("[awards] event %02x, id %08x, level %08x", (unsigned)tag, (unsigned)*id, (unsigned)level);
   if (tag != 0x26) return;
   if (port_net && !port_result.finished) {
      port_result.finished = 1;
      // The game's own counters: also the Lums out of bubbles and enemies, and without what was lost by going back to a checkpoint
      int *own = game_manager ? *(int **)(game_manager + 0x1024) : NULL, all = 0, *lums = port_result.lums;
      WHBLogPrintf("[awards] %u frames; Lums picked up %d %d %d %d", (unsigned)port_result.frames, lums[0], lums[1], lums[2], lums[3]);
      for (int i = 0; own && i < port_net_players; i++) all += own[i];
      for (int i = 0; all > 0 && all < 4000 && i < port_net_players; i++) lums[i] = own[i];
      WHBLogPrintf("[awards] Lums by the game %d %d %d %d; enemies %d %d %d %d", lums[0], lums[1], lums[2], lums[3],
         port_result.hits[0], port_result.hits[1], port_result.hits[2], port_result.hits[3]);
      port_net_score(level, port_result.frames, port_share_load() == 1, lums, port_result.hits);
   }
   finished(level);
   uint8_t **players = game_manager ? *(uint8_t ***)(game_manager + 0xBC) : NULL;
   int n = 0;
   for (int i = 0; players && i < 4; i++) n += players[i] && W(players[i], 0x20);
   if (n >= 2) award(A_TWO);
   if (n >= 4) award(A_FOURPLAYERS);
   if (!sDied) award(A_ALIVE);
   sDied = 0;
}

// Action_TimerResume and Action_TimerPause(tag, player): 3 is hovering
static OSTime sHover[4];
void port_award_timer_c(uint32_t tag, uint32_t player, int runs)
{
   if (tag != 3 || player >= 4 || !mine(player)) return;
   OSTime now = OSGetSystemTime();
   if (runs && !sHover[player]) sHover[player] = now;
   if (!runs && sHover[player]) {
      uint32_t ms = (uint32_t)OSTicksToMilliseconds(now - sHover[player]);
      sHover[player] = 0;
      if (ms < 60000) add(C_HOVER, (float)ms);
   }
}

#define PASS(name, call, more) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" \
           #name ": stwu 1,-48(1)\nmflr 0\nstw 0,52(1)\nstw 3,8(1)\nstw 4,12(1)\nstw 5,16(1)\nstw 6,20(1)\nstfd 1,24(1)\n" \
           "mr 3,4\nmr 4,5\n" more "bl " #call "\nlwz 3,8(1)\nlwz 4,12(1)\nlwz 5,16(1)\nlwz 6,20(1)\nlfd 1,24(1)\nlwz 0,52(1)\nmtlr 0\naddi 1,1,48\n" \
           "stwu 1,-0x20(1)\nb " #name "_game\n.previous\n")
#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")
PASS(port_award_new, port_award_new_c, "");
STUB(port_award_new_game, "0xDEAD0039");
PASS(port_award_event, port_award_event_c, "");
STUB(port_award_event_game, "0xDEAD003A");
PASS(port_award_resume, port_award_timer_c, "li 5,1\n");
STUB(port_award_resume_game, "0xDEAD003B");
PASS(port_award_pause, port_award_timer_c, "li 5,0\n");
STUB(port_award_pause_game, "0xDEAD003C");

// What the file being played has: PersistentGameData_Universe keeps its levels in a tree (root at +8; a node: the two
// under it, at +0xC its tag, at +0x10 the level), a level its cages in another
uint32_t port_award_teeth_game(void *gm); // Ray_GameManager::getTotalTakenToothCount
STUB(port_award_teeth_game, "0xDEAD003D");
int port_award_electoons_game(void *gm); // Ray_GameManager::getElectoonsCount
STUB(port_award_electoons_game, "0xDEAD0040");
uint32_t port_mem_end(void); // wii_vi.c
static int good(uint32_t p) { return p >= 0x10000000u && p < port_mem_end() - 4 && !(p & 3); }
static uint32_t cages(uint32_t node, int deep)
{
   if (!good(node) || deep > 24) return 0;
   uint32_t part = W(node, 0x10);
   return (good(part) ? W(part, 0x68) : 0) | cages(W(node, 0), deep + 1) | cages(W(node, 4), deep + 1);
}
typedef struct { uint32_t electoons, medals, cups, times, lums; int some; } Tally;
static void tally(uint32_t node, int deep, Tally *t)
{
   if (!good(node) || deep > 24) return;
   tally(W(node, 0), deep + 1, t);
   tally(W(node, 4), deep + 1, t);
   uint32_t tag = W(node, 0xC), level = W(node, 0x10);
   if (!good(level)) return;
   uint32_t cage = cages(W(level, 8), 0), won = W(level, 0x30), have = (uint32_t)(__builtin_popcount(cage) + __builtin_popcount(won & 0x17));
   if (cage) t->some = 1;
   t->electoons += have;
   for (int i = 0; i < LEVELS; i++) if (kLevels[i].tag == tag && kLevelInfo[i].slots && have >= kLevelInfo[i].slots) t->medals++;
   if (won & 8) t->cups++;
   uint32_t best = W(level, 0x34); // seconds, -1: none yet
   if (best && best < 3600) t->times++;
   if (W(level, 0x38) < 1000) t->lums += W(level, 0x38);
   if (W(level, 0x5C) == 4 && !W(level, 0x64)) finished(tag);
}

// "awardtest" in port.cfg: some achievements at the start, and progress in the file on the map
void *port_award_level_game(uint32_t universe, const uint32_t *tag); // PersistentGameData_Universe::getLevel
STUB(port_award_level_game, "0xDEAD0041");
void *port_award_part_game(void *level, const char *path); // PersistentGameData_Level::getISD
STUB(port_award_part_game, "0xDEAD0042");
static void test_progress(uint8_t *gm, uint32_t u)
{
   static int done;
   if (done++ || !port_cfg("awardtest")) return;
   for (int i = 0; i < 16; i++) {
      uint32_t tag = kLevels[i].tag;
      uint8_t *l = port_award_level_game(u, &tag);
      W(port_award_part_game(l, "test"), 0x68) = !kLevelInfo[i].slots ? 0 : kLevelInfo[i].slots == 6 ? i & 1 ? 7 : 1 : i & 1;
      W(l, 0x30) = kLevelInfo[i].slots == 6 ? i & 1 ? 0x2F : 0x01 : !kLevelInfo[i].slots ? 0 : kLevelInfo[i].kind == 1 ? 0x36 : i & 1 ? 0x26 : 0;
      W(l, 0x34) = 60 + (uint32_t)i;
      W(l, 0x38) = i & 1 ? 356 : 120;
      W(l, 0x5C) = 4;
      W(l, 0x64) = 0;
   }
   ((void (*)(void *, int, uint32_t, int))W(W(gm, 0), 0xA4))(gm, 0, W(gm, 0x11F8), 0); // saveGameState
}

void port_awards_map(uint8_t *gm) // on the world map, now and then
{
   uint32_t u = W(gm, GM_UNIVERSE);
   if (!good(u)) return;
   test_progress(gm, u);
   Tally t = {0};
   tally(W(u, 8), 0, &t);
   uint32_t teeth = port_award_teeth_game(gm);
   static Tally said;
   if (memcmp(&said, &t, sizeof(t))) {
      said = t;
      WHBLogPrintf("[awards] this file: %u Electoons, %u full medallions, %u trophies, %u times, %u Lums, %u teeth; the game says %d", (unsigned)t.electoons, (unsigned)t.medals, (unsigned)t.cups, (unsigned)t.times, (unsigned)t.lums, (unsigned)teeth, port_award_electoons_game(gm));
   }
   if (t.some) award(A_CAGE);
   at_least(C_ELECTOONS, t.electoons);
   at_least(C_MEDALS, t.medals);
   at_least(C_CUPS, t.cups);
   at_least(C_TIMES, t.times);
   at_least(C_LUMS, t.lums);
   at_least(C_TEETH, teeth <= 10 ? teeth : 0);
   sDied = 0;
}

// For the Dream menu: how far this file is, and of each level what there is to get and what of it is there. The game knows
// that by the kind of level (Ray_AIUtils::computeElectoonMask): a list of 3 words for each Electoon, what it is for and
// which cage, how many Lums or in how many seconds. Of a level, +0x30 is what has been won (Ray_GameManager::setChallengeWon):
// 1 the first time, 2 and 4 Lums, 8 the trophy (the second time), 0x10 the boss, 0x20 the most Lums
uint8_t *port_map_config_game(void *config, const uint32_t *tag); // padscreen.c has these
uint32_t *port_mission_game(void *gm, const uint32_t *type, int orDefault);
int port_lum_goal_game(void *gm, const uint32_t *tag, uint32_t n);
uint32_t port_relic_mask_game(void *level);
uint32_t port_electoon_mask_game(const uint32_t *type, void *level, void *actor, uint32_t without, int *all);
enum { GM_CONFIG = 0x2E4, MAP_TYPE = 8, MAP_TIME = 0xBC };
LevelState port_level_state[LEVELS_MOST];
static void level_wants(uint8_t *gm, int i, LevelState *s) // the same for every file
{
   memset(s, 0, sizeof(*s));
   uint32_t tag = kLevels[i].tag;
   void *config = (void *)W(gm, GM_CONFIG);
   s->name = kLevels[i].name;
   s->tooth = kLevelInfo[i].kind == 2;
   uint8_t *map = config && kLevelInfo[i].slots ? port_map_config_game(config, &tag) : NULL;
   uint32_t *mission = map ? port_mission_game(gm, (uint32_t *)(map + MAP_TYPE), 1) : NULL;
   if (!mission || !mission[1] || mission[1] > 8) return;
   s->slots = (uint8_t)mission[1];
   for (int k = 0; k < s->slots; k++) {
      uint32_t *e = (uint32_t *)mission[0] + 3 * k;
      s->kind[k] = (uint8_t)e[0];
      if (e[0] == WANT_TIME) for (int n = 0; n < 2; n++) {
         int own = *(int *)(map + MAP_TIME + 4 * n), sec = own >= 0 ? own : (int)e[1 + n];
         s->time[n] = (uint16_t)(sec < 0 ? n ? 60 : 90 : sec);
      }
      if (e[0] == WANT_LUMS) for (uint32_t n = 0; n < 3; n++) {
         int g = port_lum_goal_game(gm, &tag, n);
         s->goal[n] = (uint16_t)(g > 0 && g < 10000 ? g : 0);
      }
   }
}
static void level_has(uint8_t *gm, int i, uint32_t level, LevelState *s)
{
   uint32_t tag = kLevels[i].tag, won = W(level, 0x30), best = W(level, 0x34), lums = W(level, 0x38);
   uint8_t *map = s->slots ? port_map_config_game((void *)W(gm, GM_CONFIG), &tag) : NULL;
   int all;
   if (map) s->have = (uint8_t)port_electoon_mask_game((uint32_t *)(map + MAP_TYPE), (void *)level, NULL, 0, &all);
   s->cup = (won & 8) != 0;
   s->most = (won & 0x20) != 0;
   s->tooth = s->tooth && port_relic_mask_game((void *)level) ? 2 : s->tooth;
   s->best = (uint16_t)(best && best < 3600 ? best : 0);
   s->lums = (uint16_t)(lums < 1000 ? lums : 0);
   s->open = W(level, 0x5C) > 1 || s->have || !i; // 1: the first of each world, from the start
}
Progress port_progress = {.allElectoons = 1, .allMedals = 1};
static void worlds(uint32_t node, int deep, Progress *p, LevelState *s)
{
   if (!good(node) || deep > 24) return;
   worlds(W(node, 0), deep + 1, p, s);
   worlds(W(node, 4), deep + 1, p, s);
   uint32_t tag = W(node, 0xC), level = W(node, 0x10);
   if (!good(level)) return;
   for (int i = 0; i < LEVELS; i++) {
      if (kLevels[i].tag != tag) continue;
      level_has(game_manager, i, level, &s[i]);
      for (int w = 0; w < WORLDS; w++) {
         if (p->world[w].name != kLevels[i].where) continue;
         p->world[w].have += __builtin_popcount(cages(W(level, 8), 0)) + __builtin_popcount(W(level, 0x30) & 0x17);
         if (W(level, 0x5C) > 1 || port_cfg("alleopen")) p->world[w].open = 1; // 1: where each world begins, from the start
         if (port_cfg("menutest")) WHBLogPrintf("[awards] level %s: state %u, %u", kLevels[i].path, (unsigned)W(level, 0x5C), (unsigned)W(level, 0x64));
      }
   }
}
void port_award_progress(uint8_t *gm)
{
   Progress p = {0};
   static LevelState s[LEVELS_MOST];
   _Static_assert(LEVELS <= LEVELS_MOST, "more levels");
   int n = 0;
   for (int i = 0; i < LEVELS && gm; i++) level_wants(gm, i, &s[i]);
   for (int i = 0; i < LEVELS; i++) {
      if (!kLevelInfo[i].slots) continue;
      int w = 0;
      while (w < n && p.world[w].name != kLevels[i].where) w++;
      if (w == WORLDS) continue;
      if (w == n) p.world[n++].name = kLevels[i].where;
      p.world[w].all += kLevelInfo[i].slots;
      p.allElectoons += kLevelInfo[i].slots;
      p.allMedals++;
   }
   uint32_t u = gm ? W(gm, GM_UNIVERSE) : 0;
   if (good(u)) {
      Tally t = {0};
      tally(W(u, 8), 0, &t);
      worlds(W(u, 8), 0, &p, s);
      uint32_t teeth = port_award_teeth_game(gm);
      p.electoons = (int)t.electoons; p.medals = (int)t.medals; p.cups = (int)t.cups; p.teeth = teeth <= 10 ? (int)teeth : 0;
   }
   for (int w = 0; w < WORLDS; w++) if (p.world[w].have) p.world[w].open = 1;
   p.world[0].open = 1;
   int cups = 0, all = 0;
   for (int i = 0; i < LEVELS; i++) {
      if (port_cfg("alleopen") || !i) s[i].open = 1;
      cups += s[i].time[1] != 0;
      all += s[i].slots;
      if (!s[i].slots && !s[i].tooth) continue; // nothing to get
      for (int w = 0; w < n; w++) if (p.world[w].name == kLevels[i].where && p.world[w].levels < WORLD_LEVELS) p.world[w].level[p.world[w].levels++] = (uint8_t)i;
   }
   memcpy(port_level_state, s, sizeof(s));
   if (port_cfg("menutest")) WHBLogPrintf("[awards] the game has %d Electoons and %d trophies to get", all, cups);
   p.percent = 100 * (p.electoons + p.medals + p.cups + p.teeth) / (p.allElectoons + p.allMedals + 31 + 10);
   if (p.percent > 100) p.percent = 100;
   port_progress = p;
   WHBLogPrintf("[awards] progress %d%%: %d of %d Electoons, %d of %d medallions, %d trophies, %d teeth; worlds %d %d %d %d %d, open %d%d%d%d%d", p.percent, p.electoons, p.allElectoons, p.medals, p.allMedals, p.cups, p.teeth,
                p.world[0].have, p.world[1].have, p.world[2].have, p.world[3].have, p.world[4].have, p.world[0].open, p.world[1].open, p.world[2].open, p.world[3].open, p.world[4].open);
}

#define SHOWS 4200 // ms
void port_awards_frame(void)
{
   static OSTime quiet;
   OSTime now = OSGetSystemTime();
   if (port_award_notice) {
      if (now - port_award_from < (OSTime)OSMillisecondsToTicks(SHOWS)) return;
      port_award_notice = 0;
      quiet = now;
      return;
   }
   static int test = -1, frames;
   if (test < 0) test = port_cfg("awardtest");
   if (test && ++frames == 60) { award(A_LEVEL); award(33); at_least(C_LUMS, 640); at_least(C_ELECTOONS, 31); }
   if (!sQueued || !port_mainmenu.ready || (quiet && now - quiet < (OSTime)OSMillisecondsToTicks(400))) return;
   int i = sQueue[0];
   memmove(sQueue, sQueue + 1, (size_t)--sQueued);
   port_award_from = now;
   port_award_notice = i + 1;
   port_ax_award();
}
