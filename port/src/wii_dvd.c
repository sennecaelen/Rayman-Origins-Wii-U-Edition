// Rayman Origins Wii U port - Wii DVD API on top of game files on the SD card.
//
// Disc file "files/<path>" is read from sd:/rayman/files/<path>.
//
// The game's file layer (ITF::hwFile) relies on real Wii semantics:
//  - DVDFileInfo / DVDCommandBlock keep the Wii layout; the game stores its wake-up data in
//    cb.userData and reads cb.state through DVDGetCommandBlockStatus.
//  - reads are asynchronous: after DVDReadAsyncPrio the caller suspends itself until the read
//    callback resumes it. The callback therefore runs on a separate worker thread, which sits
//    on the game's core so the caller's interrupt-disabled check-then-suspend stays atomic.
#include <coreinit/messagequeue.h>
#include <coreinit/thread.h>
#include <whb/log.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "workshop.h"
#include "port.h"

static const char *disc_root(void)
{
   static char p[64];
   if (!p[0]) snprintf(p, sizeof(p), "%s/files", port_data_root());
   return p;
}
static const char *mods_root(void)
{
   static char p[64];
   if (!p[0]) snprintf(p, sizeof(p), "%s/mods", port_data_root());
   return p;
}
#define DISC_ROOT disc_root()

// Wii structures (RVL SDK layout)
typedef struct WiiDVDCommandBlock {
   struct WiiDVDCommandBlock *next, *prev; // 0x00
   uint32_t command;                       // 0x08
   volatile int32_t state;                 // 0x0C
   uint32_t offset;                        // 0x10
   uint32_t length;                        // 0x14
   void *addr;                             // 0x18
   uint32_t currTransferSize;              // 0x1C
   uint32_t transferredSize;               // 0x20
   void *id;                               // 0x24
   void *callback;                         // 0x28
   void *userData;                         // 0x2C
} WiiDVDCommandBlock;

typedef struct {
   WiiDVDCommandBlock cb;                  // 0x00
   uint32_t startAddr;                     // 0x30
   uint32_t length;                        // 0x34
   void *callback;                         // 0x38 void (*)(int32_t result, DVDFileInfo *)
} WiiDVDFileInfo;

_Static_assert(sizeof(WiiDVDCommandBlock) == 0x30, "DVDCommandBlock layout");
_Static_assert(sizeof(WiiDVDFileInfo) == 0x3C, "DVDFileInfo layout");

enum { DVD_STATE_END = 0, DVD_STATE_BUSY = 1, DVD_STATE_FATAL = -1, DVD_COMMAND_READ = 1 };
enum { DVD_RESULT_FATAL = -1 };

// ---------------------------------------------------------------------------------------
// Entry numbers: one per distinct path the game asks about
// ---------------------------------------------------------------------------------------
#define MAX_ENTRIES 1024
static char *sEntryPath[MAX_ENTRIES];
static uint32_t sEntrySize[MAX_ENTRIES];
static int32_t sEntryCount;

static void keys_prepare(FILE *f, int32_t entry, uint32_t size);
static void year_prepare(FILE *f, int32_t entry);
#define MODS_ROOT mods_root()
static char *sEntryReal[MAX_ENTRIES]; // resolved SD path (a mod file replaces the disc file)

// sd:/rayman/skins: the extra characters (skins/maak.py, skins/figuren.py). Its files belong together: all of them, or none.
int port_skins(void)
{
   static int all = -1;
   if (all >= 0) return all;
   if (!port_cfg("oudeskins")) return all = 0; // the 19 of before are not part of the game any more: skins come from the Workshop
   static const char *const need[] = {"secure_fat.gf", "worldmap_WII.ipk", "bootsequence_WII.ipk", "skins.hd", "skins.bin"};
   int n = 0;
   for (unsigned i = 0; i < sizeof(need) / sizeof(need[0]); i++) {
      char path[200];
      snprintf(path, sizeof(path), "%s/skins/%s", port_data_root(), need[i]);
      FILE *f = fopen(path, "rb");
      if (f) { fclose(f); n++; }
   }
   if (n && n < 5) WHBLogPrintf("[skins] %d of the 5 files are there: not used", n);
   return all = n == 5;
}

// sd:/rayman/mods/<path> replaces disc file <path> when it exists (e.g. edited text).
static void make_sd_path(char *out, size_t size, const char *discPath)
{
   while (*discPath == '/') discPath++;
   if ((!strcmp(discPath, "secure_fat.gf") || !strcmp(discPath, "worldmap_WII.ipk") || !strcmp(discPath, "bootsequence_WII.ipk")) && port_skins()) {
      snprintf(out, size, "%s/skins/%s", port_data_root(), discPath);
      WHBLogPrintf("[dvd] using %s", out);
      return;
   }
   snprintf(out, size, "%s/%s", MODS_ROOT, discPath);
   FILE *m = fopen(out, "rb");
   if (m) {
      fclose(m);
      WHBLogPrintf("[dvd] using mod file %s", out);
      extern volatile int port_loc_has_pad_texts;
      if (strstr(out, "localisation.loc")) port_loc_has_pad_texts = 1;
      return;
   }
   snprintf(out, size, "%s/%s", DISC_ROOT, discPath);
}

FILE *port_disc_open(const char *discPath)
{
   char path[512];
   make_sd_path(path, sizeof(path), discPath);
   return fopen(path, "rb");
}

int32_t wii_DVDConvertPathToEntrynum(const char *path)
{
   for (int32_t i = 0; i < sEntryCount; i++) {
      if (strcasecmp(sEntryPath[i], path) == 0) return i;
   }
   char sd[512];
   make_sd_path(sd, sizeof(sd), path);
   FILE *f = fopen(sd, "rb");
   if (!f) {
      WHBLogPrintf("[dvd] missing: %s", path);
      return -1;
   }
   fseek(f, 0, SEEK_END);
   long size = ftell(f);
   if (sEntryCount < MAX_ENTRIES) size = (long)port_ws_archive(sEntryCount, path, f, (uint32_t)size); // with the workshop's characters
   if (sEntryCount >= MAX_ENTRIES) { fclose(f); return -1; }
   int32_t e = sEntryCount++;
   sEntryPath[e] = strdup(path);
   sEntryReal[e] = strdup(sd);
   sEntrySize[e] = (uint32_t)size;
   if (strstr(path, "bootsequence_WII.ipk")) keys_prepare(f, e, (uint32_t)size);
   if (strstr(path, "menus_WII.ipk")) year_prepare(f, e);
   fclose(f);
   WHBLogPrintf("[dvd] #%d %s (%u bytes)", (int)e, path, (unsigned)size);
   return e;
}

// ---------------------------------------------------------------------------------------
int port_sync_frame(void);
// The levels' Classic Controller settings, changed while bootsequence_WII.ipk is read: BUTTON_A (B on the
// controller, see swap_ab in wii_kpad.c) jumps like BUTTON_B instead of attacking like BUTTON_Y. The new list is
// longer, so it goes behind the archive's end and the archive's index points there.
// List: 16 bytes, the last word a count; per entry an action, 0, 1.0f, 1, then button, test and 4 zero words.
// ---------------------------------------------------------------------------------------
#define KEYS_FILE_SIZE 11571648u
#define KEYS_INDEX 113264u   // its index entry: 1, size, 0, time (8), offset (8)
#define KEYS_AT 1439109u
#define KEYS_BASE 208074u
#define KEYS_SIZE 1328u
#define KEYS_ROOM 2048u
static uint8_t sKeys[KEYS_ROOM] __attribute__((aligned(32)));
static int32_t sKeysEntry = -1; // the archive's entry, when changed
static uint32_t sKeysSize, sKeysBehind; // where it goes: behind the archive

static void keys_prepare(FILE *f, int32_t entry, uint32_t size)
{
   enum { BUTTON_A = 0xDC0CB76D, BUTTON_B = 0x8CDACCC2 };
   static const uint32_t attack[] = {0xD931D9C9, 0x0196FA01, 0xC081A149, 0x55EAB3CB, 0x9A3EC0AE}; // with BUTTON_A: left out
   static const uint32_t jump[] = {0x8D84424B, 0xEFD70046, 0x1168BD8B, 0xAF8C4F9C, 0xD99FC56C, 0x5128F49B}; // also with BUTTON_A
   static uint32_t old[KEYS_SIZE / 4];
   uint32_t ix[7], *out = (uint32_t *)sKeys, n = 4, count = 0, left = 0, added = 0;
   if (size < KEYS_FILE_SIZE || port_cfg("abwii")) return; // longer: with extra characters (skins/maak.py), checked below
   if (fseek(f, KEYS_INDEX, SEEK_SET) || fread(ix, 1, 28, f) != 28 || fseek(f, KEYS_AT, SEEK_SET) || fread(old, 1, KEYS_SIZE, f) != KEYS_SIZE) return;
   if (ix[0] != 1 || ix[1] != KEYS_SIZE || ix[2] || ix[5] || ix[6] != KEYS_AT - KEYS_BASE || old[0] != 0x4C300722) {
      WHBLogPrintf("[keys] another version of the game: button settings left alone");
      return;
   }
   memcpy(out, old, 16);
   for (uint32_t i = 4, e = 0; e < old[3]; e++) {
      uint32_t words = 4 + 6 * old[i + 3], drop = 0, copy = 0;
      if (i + words > KEYS_SIZE / 4 || 4 * (n + 2 * words) > KEYS_ROOM) return;
      for (unsigned k = 0; k < sizeof(attack) / 4; k++) drop |= old[i] == attack[k] && old[i + 4] == BUTTON_A;
      for (unsigned k = 0; k < sizeof(jump) / 4; k++) copy |= old[i] == jump[k] && old[i + 4] == BUTTON_B;
      if (!drop) { memcpy(out + n, old + i, 4 * words); n += words; count++; }
      if (copy) { memcpy(out + n, old + i, 4 * words); out[n + 4] = BUTTON_A; n += words; count++; }
      left += drop; added += copy;
      i += words;
   }
   out[3] = count;
   sKeysSize = 4 * n;
   sKeysEntry = entry;
   sKeysBehind = size;
   sEntrySize[entry] = size + KEYS_ROOM;
   WHBLogPrintf("[keys] B jumps too: %u attacks out, %u jumps in, %u bytes", (unsigned)left, (unsigned)added, (unsigned)sKeysSize);
}

// The copyright line on the title screen (menus_WII.ipk, not packed): 2026, as in the Enhanced Edition.
#define YEAR_AT 70823u // of the (c) sign before it
static int32_t sYearEntry = -1;
static void year_prepare(FILE *f, int32_t entry)
{
   char t[14];
   if (fseek(f, YEAR_AT, SEEK_SET) || fread(t, 1, 14, f) != 14 || memcmp(t, "\xA9 2011 UBISOFT", 14)) {
      WHBLogPrintf("[year] another version of the game: copyright line left alone");
      return;
   }
   sYearEntry = entry;
   WHBLogPrintf("[year] copyright line: 2026");
}

static void keys_put(uint8_t *to, uint32_t from, uint32_t len, uint32_t at, const void *src, uint32_t n)
{
   uint32_t a = from > at ? from : at, b = from + len < at + n ? from + len : at + n;
   if (a < b) memcpy(to + (a - from), (const uint8_t *)src + (a - at), b - a);
}

// A read of `len` bytes at `from` got `n`: puts the changes in, returns how many there are now.
static size_t keys_apply(int32_t entry, uint8_t *to, uint32_t from, uint32_t len, size_t n)
{
   if (entry >= 0 && entry == sYearEntry) keys_put(to, from, (uint32_t)n, YEAR_AT + 2, "2026", 4);
   if (entry < 0 || entry != sKeysEntry) return n;
   uint32_t rel[2] = {0, sKeysBehind - KEYS_BASE};
   keys_put(to, from, len, KEYS_INDEX + 4, &sKeysSize, 4);
   keys_put(to, from, len, KEYS_INDEX + 20, rel, 8);
   keys_put(to, from, len, sKeysBehind, sKeys, KEYS_ROOM);
   uint32_t end = sKeysBehind + KEYS_ROOM;
   return from >= end ? 0 : from + len > end ? end - from : len;
}

// ---------------------------------------------------------------------------------------
// Open files: DVDFileInfo -> FILE*
// ---------------------------------------------------------------------------------------
#define MAX_OPEN 64
static struct { WiiDVDFileInfo *fi; FILE *f; } sOpen[MAX_OPEN];

static FILE *file_of(WiiDVDFileInfo *fi)
{
   for (int i = 0; i < MAX_OPEN; i++) {
      if (sOpen[i].fi == fi) return sOpen[i].f;
   }
   return NULL;
}

int wii_DVDFastOpen(int32_t entry, WiiDVDFileInfo *fi)
{
   if (entry < 0 || entry >= sEntryCount) return 0;
   FILE *f = fopen(sEntryReal[entry], "rb");
   if (!f) return 0;
   int slot = -1;
   for (int i = 0; i < MAX_OPEN; i++) {
      if (sOpen[i].fi == fi) { fclose(sOpen[i].f); slot = i; break; }
      if (slot < 0 && !sOpen[i].fi) slot = i;
   }
   if (slot < 0) { fclose(f); return 0; }
   sOpen[slot].fi = fi;
   sOpen[slot].f = f;
   fi->startAddr = (uint32_t)entry;
   fi->length = sEntrySize[entry];
   fi->callback = NULL;
   fi->cb.state = DVD_STATE_END;
   return 1;
}

int wii_DVDClose(WiiDVDFileInfo *fi)
{
   for (int i = 0; i < MAX_OPEN; i++) {
      if (sOpen[i].fi == fi) {
         fclose(sOpen[i].f);
         sOpen[i].fi = NULL;
         sOpen[i].f = NULL;
         return 1;
      }
   }
   return 0;
}

// ---------------------------------------------------------------------------------------
// Asynchronous reads
// ---------------------------------------------------------------------------------------
static OSMessageQueue sQueue;
static OSMessage sQueueMsgs[64];
static OSThread sWorker __attribute__((aligned(16)));
static uint8_t sWorkerStack[0x8000] __attribute__((aligned(16)));

static int dvd_worker(int argc, const char **argv)
{
   for (;;) {
      OSMessage m;
      OSReceiveMessage(&sQueue, &m, OS_MESSAGE_FLAGS_BLOCKING);
      WiiDVDFileInfo *fi = (WiiDVDFileInfo *)m.message;
      FILE *f = file_of(fi);
      int32_t result = DVD_RESULT_FATAL;
      if (f && (port_ws_reads((int32_t)fi->startAddr) || fseek(f, (long)fi->cb.offset, SEEK_SET) == 0)) {
         static int slow = -1; // "trageschijf": a slow SD card once the level runs, for a test
         if (slow < 0) slow = port_cfg("trageschijf");
         if (slow && port_sync_frame() >= 0) OSSleepTicks(OSMillisecondsToTicks(60));
         size_t n = port_ws_reads((int32_t)fi->startAddr) ? port_ws_read((int32_t)fi->startAddr, f, fi->cb.addr, fi->cb.offset, fi->cb.length) : fread(fi->cb.addr, 1, fi->cb.length, f);
         static int trace = -1;
         if (trace < 0) trace = port_cfg("dvdtrace");
         if (trace) WHBLogPrintf("[read] at %u ms: #%d %u + %u", (unsigned)OSTicksToMilliseconds(OSGetSystemTime()), (int)fi->startAddr, (unsigned)fi->cb.offset, (unsigned)fi->cb.length);
         n = keys_apply((int32_t)fi->startAddr, fi->cb.addr, fi->cb.offset, fi->cb.length, n);
         result = (int32_t)n;
         fi->cb.transferredSize = (uint32_t)n;
         fi->cb.currTransferSize = (uint32_t)n;
      }
      fi->cb.state = (result >= 0) ? DVD_STATE_END : DVD_STATE_FATAL;
      if (result < 0) WHBLogPrintf("[dvd] read failed: entry %u", (unsigned)fi->startAddr);
      void *cb = fi->callback;
      if (cb) {
         game_call(cb, (uint32_t)result, (uint32_t)fi, 0);
      }
   }
   return 0;
}

void port_dvd_init(void)
{
   OSInitMessageQueue(&sQueue, sQueueMsgs, 64);
   // Same core as the game, above every game thread: behaves like the Wii's DVD interrupt.
   OSCreateThread(&sWorker, (OSThreadEntryPointFn)dvd_worker, 0, NULL, sWorkerStack + sizeof(sWorkerStack),
                  sizeof(sWorkerStack), 1, OS_THREAD_ATTRIB_AFFINITY_CPU1);
   OSSetThreadName(&sWorker, "Rayman DVD");
   OSResumeThread(&sWorker);
}

int wii_DVDReadAsyncPrio(WiiDVDFileInfo *fi, void *addr, int32_t length, int32_t offset, void *callback,
                         int32_t prio)
{
   if (!file_of(fi)) return 0;
   fi->cb.command = DVD_COMMAND_READ;
   fi->cb.addr = addr;
   fi->cb.length = (uint32_t)length;
   fi->cb.offset = (uint32_t)offset;
   fi->cb.transferredSize = 0;
   fi->cb.currTransferSize = 0;
   fi->callback = callback;
   fi->cb.state = DVD_STATE_BUSY;
   OSMessage m = { .message = fi };
   OSSendMessage(&sQueue, &m, OS_MESSAGE_FLAGS_BLOCKING);
   return 1;
}

int32_t wii_DVDGetCommandBlockStatus(const WiiDVDCommandBlock *cb)
{
   return cb->state;
}

int32_t wii_DVDCancel(WiiDVDCommandBlock *cb)
{
   // Reads complete quickly from SD; report the block as finished.
   return 0;
}

int32_t wii_DVDGetDriveStatus(void) { return DVD_STATE_END; }

uint32_t port_dvd_files(void) { return (uint32_t)sEntryCount; }
const char *port_dvd_file_name(uint32_t i) { return i < (uint32_t)sEntryCount ? sEntryPath[i] : ""; }
