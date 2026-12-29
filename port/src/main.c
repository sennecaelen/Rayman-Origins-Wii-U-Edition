// Rayman Origins Wii U port - first boot.
//
// Runs the original Wii game code on top of the replacement layer and reports how far it
// gets: live log on the TV/GamePad (and UDP port 4405), and an OSFatal screen with the
// crash location if game code faults.
#include <coreinit/title.h>
#include <coreinit/core.h>
#include <coreinit/debug.h>
#include <coreinit/exception.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/systeminfo.h>
#include <coreinit/mutex.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>
#include <whb/log_console.h>
#include <whb/log_udp.h>
#include <coreinit/exit.h>
#include <whb/proc.h>
#include <proc_ui/procui.h>

#include <nn/save.h>
#include <sys/stat.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "workshop.h"
#include "port.h"
#include "build_number.h" // made by edition/steps.py

#define PORT_VERSION "Wii U Edition v2.0"
#define GAME_STACK_SIZE (4u << 20)

// Read by the patched game code in place of the Wii's 0x800000F8.
uint32_t wii_OSBusClock = 243000000u;

static OSThread sGameThread __attribute__((aligned(16)));
static volatile int sStage; // 0 start, 1 ctors running, 2 main running, 3 main returned
static volatile uint32_t sCtorIndex, sCtorCount;

static const char *exception_name(OSExceptionType type)
{
   switch (type) {
   case OS_EXCEPTION_TYPE_DSI: return "DSI (bad data access)";
   case OS_EXCEPTION_TYPE_ISI: return "ISI (bad code address)";
   case OS_EXCEPTION_TYPE_PROGRAM: return "PROGRAM (illegal instruction)";
   case OS_EXCEPTION_TYPE_ALIGNMENT: return "ALIGNMENT (float at an odd address)";
   default: return "exception";
   }
}

uint32_t port_stack_up(uint32_t sp, const OSThread *t); // wii_vi.c
static BOOL crash(OSExceptionType type, OSContext *ctx)
{
   // Only the first crash reports (several cores may fault at once, or the report itself).
   static volatile uint32_t sCrashing;
   if (__sync_lock_test_and_set(&sCrashing, 1)) { for (;;) {} }
   static char msg[1024];
   uint32_t gameStart = (uint32_t)__game_text_start, gameEnd = (uint32_t)__game_text_end;
   uint32_t pc = ctx->srr0;
   int n = snprintf(msg, sizeof(msg),
                    "Rayman port %s - crash: %s\n"
                    "PC=%08X %s+%X  LR=%08X (g+%X)  DAR=%08X\n"
                    "r1=%08X r3=%08X r4=%08X r2=%08X r13=%08X\n"
                    "stage=%d ctor=%u/%u  game=%08X\n",
                    PORT_VERSION, exception_name(type), (unsigned)pc,
                    (pc >= gameStart && pc < gameEnd) ? "game" : "port",
                    (unsigned)((pc >= gameStart && pc < gameEnd) ? pc - gameStart : pc),
                    (unsigned)ctx->lr, (unsigned)(ctx->lr - gameStart), (unsigned)ctx->dar, (unsigned)ctx->gpr[1], (unsigned)ctx->gpr[3],
                    (unsigned)ctx->gpr[4], (unsigned)ctx->gpr[2], (unsigned)ctx->gpr[13], sStage,
                    (unsigned)sCtorIndex, (unsigned)sCtorCount, (unsigned)gameStart);
   // Call stack: walk the PowerPC back chain, print return addresses relative to game code.
   n += snprintf(msg + n, sizeof(msg) - n, "stack:");
   uint32_t sp = ctx->gpr[1];
   for (int depth = 0; depth < 6 && n < (int)sizeof(msg); depth++) {
      if (!(sp = port_stack_up(sp, NULL))) break;
      uint32_t ra = *(uint32_t *)(sp + 4);
      if (ra >= gameStart && ra < gameEnd) {
         n += snprintf(msg + n, sizeof(msg) - n, " g+%X", (unsigned)(ra - gameStart));
      } else {
         n += snprintf(msg + n, sizeof(msg) - n, " %08X", (unsigned)ra);
      }
   }
   OSThread *t = OSGetCurrentThread();
   n += snprintf(msg + n, sizeof(msg) - n, "\nthread: %s (CPU%d)\n", t && t->name ? t->name : "?", (int)OSGetCoreId());
   extern volatile const char *gx_last_api, *gx_render_step;
   n += snprintf(msg + n, sizeof(msg) - n, "gx worker: %s  renderer: %s\n", (const char *)gx_last_api, (const char *)gx_render_step);
   trace_summary(msg + n, sizeof(msg) - n, 12, 6);
   // Into the log as well: the sender thread on CPU0 gets a moment before the fatal screen.
   WHBLogPrintf("[crash] %s", msg);
   // The log sender may run on any core (screen.c), so another core sends this while we wait.
   OSTime t0 = OSGetSystemTime();
   while (OSGetSystemTime() - t0 < OSMillisecondsToTicks(500)) {}
   OSFatal(msg);
   return FALSE;
}

static BOOL crash_dsi(OSContext *c) { return crash(OS_EXCEPTION_TYPE_DSI, c); }
static BOOL crash_isi(OSContext *c) { return crash(OS_EXCEPTION_TYPE_ISI, c); }
static BOOL crash_align(OSContext *c) { return crash(OS_EXCEPTION_TYPE_ALIGNMENT, c); }
static BOOL crash_program(OSContext *c) { return crash(OS_EXCEPTION_TYPE_PROGRAM, c); }

int port_stage(void) { return sStage; }
const char *port_version(void) { return PORT_VERSION; }
OSThread *port_boot_thread(void) { return &sGameThread; }

static int game_thread(int argc, const char **argv)
{
   port_register_boot_thread(OSGetCurrentThread());
   game_set_sda();

   sStage = 1;
   sCtorCount = (uint32_t)(__game_ctors_end - __game_ctors_start);
   WHBLogPrintf("[boot] running %u game static constructors", (unsigned)sCtorCount);
   for (sCtorIndex = 0; sCtorIndex < sCtorCount; sCtorIndex++) {
      game_call((void *)__game_ctors_start[sCtorIndex], 0, 0, 0);
   }
   WHBLogPrintf("[boot] constructors done");

   sStage = 2;
   WHBLogPrintf("[boot] calling game main()");
   int ret = (int)game_call((void *)rayman_main, 0, 0, 0);
   sStage = 3;
   WHBLogPrintf("[boot] game main() returned %d", ret);
   return ret;
}

int port_installed;
const char *port_data_root(void)
{
   return port_installed ? "fs:/vol/content" : "fs:/vol/external01/rayman";
}
const char *port_save_root(void)
{
   return port_installed ? "fs:/vol/save/common/nand" : "fs:/vol/external01/rayman/save/nand";
}
static void detect_installed(void)
{
   struct stat st;
   port_installed = stat("fs:/vol/content/files/bootsequence_WII.ipk", &st) == 0;
   if (port_installed) {
      SAVEInit();
      SAVEInitSaveDir(0xFF); // common save directory: /vol/save/common
   }
   if (!port_installed && (OSGetTitleID() >> 32) == 0x00050000 && (uint32_t)OSGetTitleID() == 0x10525543)
      WHBLogPrintf("[boot] WARNING: this is the installed title, but its game data is not visible (update without references?)");
   WHBLogPrintf("[boot] %s: game data in %s, saves in %s", port_installed ? "installed title" : "started from the SD card",
                port_data_root(), port_save_root());
   port_nand_start();
}

// Without the game's own files it would crash a little later, with a screen that tells nobody anything
static void check_files(void)
{
   static const char *const need[] = {"files/bootsequence_WII.ipk", "files/secure_fat.gf", "files/menus_WII.ipk", "files/worldmap_WII.ipk"};
   static char text[1200];
   if (port_installed) return;
   struct stat st;
   char path[128];
   int n = 0, missing = 0;
   n += snprintf(text + n, sizeof(text) - n, "Rayman Origins: the game's files are not complete.\n\nNot found on the SD card, or empty:\n");
   for (unsigned i = 0; i < sizeof(need) / sizeof(need[0]); i++) {
      snprintf(path, sizeof(path), "%s/%s", port_data_root(), need[i]);
      if (stat(path, &st) == 0 && st.st_size > 0) continue;
      missing++;
      n += snprintf(text + n, sizeof(text) - n, "  sd:/rayman/%s\n", need[i]);
   }
   if (!missing) return;
   static const char *const wrong[] = {"klein/rayman", "volledig/rayman", "sd/rayman", "wiiu/rayman", "wiiu/apps/rayman", "rayman/rayman"};
   for (unsigned i = 0; i < sizeof(wrong) / sizeof(wrong[0]); i++) {
      snprintf(path, sizeof(path), "fs:/vol/external01/%s", wrong[i]);
      if (stat(path, &st) == 0) n += snprintf(text + n, sizeof(text) - n, "\nThere is a folder sd:/%s: move it to sd:/rayman.\n", wrong[i]);
   }
   n += snprintf(text + n, sizeof(text) - n, "\nCopy the files of your own Rayman Origins disc (Wii) to\nsd:/rayman/files and start again.\n\nHold the POWER button to turn the console off.");
   WHBLogPrintf("[boot] %s", text);
   OSFatal(text);
}

// sd:/rayman/port.cfg: words that switch features off for testing (e.g. "noefb nocopy").
static char sCfg[256];
int port_cfg(const char *word)
{
   static int loaded;
   if (!loaded) {
      loaded = 1;
      FILE *f = fopen("fs:/vol/external01/rayman/port.cfg", "r");
      if (f) {
         size_t n = fread(sCfg, 1, sizeof(sCfg) - 1, f);
         sCfg[n] = 0;
         fclose(f);
      }
   }
   size_t len = strlen(word);
   for (const char *p = sCfg; (p = strstr(p, word)); p += len) {
      char after = p[len];
      if ((p == sCfg || p[-1] <= ' ' || p[-1] == ',') && (after <= ' ' || after == ',')) return 1;
   }
   return 0;
}

// ---------------------------------------------------------------------------------------
// HOME Menu / background: ProcUI callbacks on the main thread (inside WHBProcIsRunning)
// ---------------------------------------------------------------------------------------
volatile int port_paused;          // read by the renderer and the audio mixer
volatile int port_render_parked;   // set by the renderer once it stopped using the GPU
static int sGameSuspended;

volatile int port_game_parked;     // set by the game thread while it waits in VIWaitForRetrace

// Both callbacks run on CPU2, where WHBGfx frees (release) and re-creates (acquire) the
// screen buffers. ProcUI's order between callbacks is not documented, so each is registered
// twice (before and after WHBGfx's own); only the first call of a pair does anything.
// Release: the game stops at its next frame and the renderer parks (GPU idle) before the
// buffers go. Acquire: the renderer waits until the buffers exist again (gx_render.c).
// HOME Menu trace, also written to sd:/rayman/home_log.txt (the network log may stop while the
// HOME Menu is open, so a freeze there would otherwise leave no trace).
static OSMutex sSdLogLock;
static int sSdLogReady;
void port_home_log(const char *fmt, ...)
{
   char line[256];
   va_list ap;
   va_start(ap, fmt);
   vsnprintf(line, sizeof(line), fmt, ap);
   va_end(ap);
   WHBLogPrintf("[home] %s", line);
   if (!sSdLogReady) return;
   OSLockMutex(&sSdLogLock);
   FILE *f = fopen("fs:/vol/external01/rayman/home_log.txt", "a");
   if (f) {
      fprintf(f, "%8u ms  %s\n", (unsigned)OSTicksToMilliseconds(OSGetSystemTime()), line);
      fclose(f);
   }
   OSUnlockMutex(&sSdLogLock);
}
static void home_log_init(void)
{
   OSInitMutex(&sSdLogLock);
   remove("fs:/vol/external01/rayman/home_log_prev.txt");
   rename("fs:/vol/external01/rayman/home_log.txt", "fs:/vol/external01/rayman/home_log_prev.txt");
   FILE *f = fopen("fs:/vol/external01/rayman/home_log.txt", "w");
   if (f) { fprintf(f, "Rayman port %s - HOME Menu trace\n", PORT_VERSION); fclose(f); }
   sSdLogReady = 1;
}

// While the HOME Menu is open the console stops all threads on CPU0 and CPU1. This one, on CPU2, goes on: it shows
// whether the console itself is still alive. In a file of its own that stays open, as a thread that was stopped can
// hold the locks of the other one and of the heap.
static OSThread sHomeThread __attribute__((aligned(16)));
static uint8_t sHomeStack[0x4000] __attribute__((aligned(16)));
static volatile uint32_t sMainLoops;             // the main thread is alive while this counts
static OSThread *sMainThread;
static const char *volatile sHomeStage = "none"; // the last callback that ran
static volatile uint32_t sHomePresses;
static const char *volatile sHomeWho = "";

// From the button code: HOME was pressed. The line in home_bg.txt comes from the thread below.
void port_home_pressed(const char *who)
{
   sHomeWho = who;
   sHomePresses++;
   WHBLogPrintf("[home] HOME pressed on %s", who);
}

static int home_main(int argc, const char **argv)
{
   // the traces of the session before stay readable: after a freeze the game is started again
   remove("fs:/vol/external01/rayman/home_bg_prev.txt");
   rename("fs:/vol/external01/rayman/home_bg.txt", "fs:/vol/external01/rayman/home_bg_prev.txt");
   int fd = open("fs:/vol/external01/rayman/home_bg.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
   static char line[400] __attribute__((aligned(64)));
   extern volatile const char *gx_render_step;
   extern volatile uint32_t port_park_loops;
   uint32_t presses = 0;
   int n = 0, since = -1; // tenths of a second in the background, and since HOME was pressed
   if (fd < 0) { port_closed[CLOSE_TRACE] = 1; return 0; }
   for (;;) {
      OSSleepTicks(OSMillisecondsToTicks(100));
      if (port_closing) { close(fd); port_closed[CLOSE_TRACE] = 1; return 0; }
      const char *what = NULL;
      if (port_paused) {
         since = -1;
         if (n % 5 == 0 && n < 300) what = "background";       // twice a second for 30 s
         else if (n % 100 == 0 && n < 6000) what = "background"; // then every 10 s for 10 minutes
         n++;
      } else {
         if (n) what = "back in the game";
         n = 0;
         if (sHomePresses != presses) { presses = sHomePresses; since = 0; what = "HOME pressed"; }
         else if (since >= 0 && ++since % 20 == 0) { // no release callback yet
            what = "HOME pressed, no HOME Menu yet";
            if (since >= 200) since = -1;
         }
      }
      if (!what) continue;
      OSThread *t = sMainThread;
      int len = snprintf(line, sizeof(line), "%8u ms  %s (%s) %d.%d s: foreground %d, last callback %s, renderer %s (step %s, %u), game %s, main thread loops %u state %d at %08X from %08X, own GamePad screen %d\n",
                         (unsigned)OSTicksToMilliseconds(OSGetSystemTime()), what, sHomeWho, port_paused ? n / 10 : since > 0 ? since / 10 : 0,
                         port_paused ? n % 10 : since > 0 ? since % 10 : 0, (int)ProcUIInForeground(), sHomeStage, port_render_parked ? "parked" : "running",
                         (const char *)gx_render_step, (unsigned)port_park_loops, port_game_parked ? "parked" : "not parked", (unsigned)sMainLoops,
                         t ? (int)t->state : -1, t ? (unsigned)t->context.srr0 : 0, t ? (unsigned)t->context.lr : 0, port_pad_screen());
      if (len >= (int)sizeof(line)) len = sizeof(line) - 1;
      write(fd, line, (size_t)len);
      fsync(fd);
   }
   return 0;
}

static uint32_t home_note(void *arg)
{
   sHomeStage = (const char *)arg;
   port_home_log("%s on CPU%d (game %s)", (const char *)arg, (int)OSGetCoreId(), port_paused ? "paused" : "running");
   return 0;
}

static uint32_t home_release(void *arg)
{
   sHomeStage = arg ? "release late" : "release early";
   port_home_log("release callback (%s) on CPU%d", arg ? "late" : "early", (int)OSGetCoreId());
   if (port_paused) return 0;
   port_paused = 1;
   // The game thread is never suspended: it may hold locks (file system, heap) that everything
   // else needs, which froze the console. It keeps running in the background and stops by
   // itself at its next frame (VIWaitForRetrace); only the GPU and the sound have to be idle.
   for (int i = 0; i < 200 && !port_render_parked; i++) OSSleepTicks(OSMillisecondsToTicks(5));
   int port_shop_hush(void), hushed = port_shop_hush();
   port_home_log("the Workshop lies still after %d ms", hushed);
   extern volatile const char *gx_render_step;
   extern volatile uint32_t port_park_swaps, port_park_flips, port_park_ms;
   port_home_log("paused (renderer %s, step %s), pictures queued %u shown %u after %u ms, own GamePad screen %d", port_render_parked ? "parked" : "NOT parked", (const char *)gx_render_step,
                 (unsigned)port_park_swaps, (unsigned)port_park_flips, (unsigned)port_park_ms, port_pad_screen());
   return 0;
}

static uint32_t home_acquire(void *arg)
{
   sHomeStage = arg ? "acquire late" : "acquire early";
   port_home_log("acquire callback (%s) on CPU%d", arg ? "late" : "early", (int)OSGetCoreId());
   if (!port_paused) return 0;
   if (sGameSuspended) { OSResumeThread(&sGameThread); sGameSuspended = 0; }
   port_paused = 0;
   port_home_log("resumed");
   return 0;
}

// ---------------------------------------------------------------------------------------
// Closing the game. main() used to return: the C library then closes every file, frees the heap and disconnects the SD
// card while our threads on the other cores still use them. The console once froze there (test 35). So: first the
// threads that write stop, then the system's own exit is called, without that clean-up; the system frees everything.
// ---------------------------------------------------------------------------------------
volatile int port_closing;
volatile uint8_t port_closed[CLOSE_COUNT];
static int sExitFd = -1; // sd:/rayman/home_exit.txt: open from the start, so closing needs no heap and no locks of others

static void exit_log_init(void)
{
   remove("fs:/vol/external01/rayman/home_exit_prev.txt");
   rename("fs:/vol/external01/rayman/home_exit.txt", "fs:/vol/external01/rayman/home_exit_prev.txt");
   sExitFd = open("fs:/vol/external01/rayman/home_exit.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
}
static void exit_log(const char *what)
{
   static char line[160] __attribute__((aligned(64)));
   if (sExitFd < 0) return;
   int len = snprintf(line, sizeof(line), "%8u ms  %s (stopped: log %d, trace %d, watchdog %d; game %s, renderer %s)\n", (unsigned)OSTicksToMilliseconds(OSGetSystemTime()),
                      what, port_closed[CLOSE_LOG], port_closed[CLOSE_TRACE], port_closed[CLOSE_WATCH], port_game_parked ? "parked" : "not parked",
                      port_render_parked ? "parked" : "running");
   write(sExitFd, line, (size_t)len);
   fsync(sExitFd);
}

static void close_game(void)
{
   exit_log("1 closing");
   port_paused = 1; // the game and the renderer stop at their next frame
   port_ax_close();
   port_closing = 1;
   for (int i = 0; i < 200; i++) { // 1 s at most
      int n = 0;
      for (int k = 0; k < CLOSE_COUNT; k++) n += port_closed[k];
      if (n == CLOSE_COUNT && port_render_parked) break;
      OSSleepTicks(OSMillisecondsToTicks(5));
   }
   port_nand_store(); // the last save, when the game is closed right after it
   exit_log("2 threads stopped");
   // The memory of the network stays with the system: asking it back before the end (socket_lib_finish) left the real console hanging on the way
   // to the Wii U Menu, and without that it closed well (28 December).
   int port_net_memory_back(void);
   if (port_cfg("netback")) exit_log(port_net_memory_back() ? "2b network memory back" : "2b the network keeps our memory");
   WHBProcShutdown();
   exit_log("3 to the system");
   close(sExitFd);
   RPLWRAP(exit)(0);
}

int main(int argc, char **argv)
{
   WHBProcInit();
   // The system HOME Menu: while it is open the game thread is suspended, the renderer is
   // parked (GPU idle) and the audio plays silence (home_release/home_acquire below).
   // "nohome" in port.cfg disables it (the HOME button then does nothing).
   port_screen_init(); // TV: status page, GamePad: log
   port_log_udp_start(); // UDP from one sender thread only
   WHBLogPrintf("== Rayman Origins Wii U port - %s ==", PORT_VERSION);
   WHBLogPrintf("[boot] build %u", BUILD_NUMBER);

   wii_OSBusClock = OSGetSystemInfo()->busClockSpeed;
   WHBLogPrintf("[boot] bus clock %u Hz", (unsigned)wii_OSBusClock);
   WHBLogPrintf("[boot] game code %p-%p (%u KiB)", __game_text_start, __game_text_end,
                (unsigned)((__game_text_end - __game_text_start) >> 10));
   WHBLogPrintf("[boot] sda anchors r13=%p r2=%p (os had %08X %08X)", _SDA_BASE_, _SDA2_BASE_,
                (unsigned)read_r13(), (unsigned)read_r2());

   detect_installed();
   check_files();
   port_mem_init();
   port_sync_init();
   port_watch_start(); // first, so it reports even if start-up hangs
   port_ws_start(); // the workshop's characters
   port_dvd_init();
   port_vi_init(); // on the main thread = CPU1, where the game runs
   port_render_start(); // GX front end + GX2 back end on CPU2: TV = game, GamePad = log
   port_shaders_prepare(); // CafeGLSL: load + compile before the game starts

   OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_DSI, crash_dsi);
   OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ISI, crash_isi);
   OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_ALIGNMENT, crash_align);
   OSSetExceptionCallbackEx(OS_EXCEPTION_MODE_GLOBAL_ALL_CORES, OS_EXCEPTION_TYPE_PROGRAM, crash_program);

   void *stack = MEMAllocFromDefaultHeapEx(GAME_STACK_SIZE, 16);
   if (!stack || !OSCreateThread(&sGameThread, (OSThreadEntryPointFn)game_thread, 0, NULL,
                                 (uint8_t *)stack + GAME_STACK_SIZE, GAME_STACK_SIZE, 16,
                                 OS_THREAD_ATTRIB_AFFINITY_CPU1)) {
      OSFatal("Rayman port: could not create game thread");
   }
   OSSetThreadName(&sGameThread, "Rayman game");
   OSResumeThread(&sGameThread);
   home_log_init();
   exit_log_init();
   sMainThread = OSGetCurrentThread();
   OSCreateThread(&sHomeThread, (OSThreadEntryPointFn)home_main, 0, NULL, sHomeStack + sizeof(sHomeStack), sizeof(sHomeStack), 20, OS_THREAD_ATTRIB_AFFINITY_CPU2);
   OSSetThreadName(&sHomeThread, "Rayman HOME trace");
   OSResumeThread(&sHomeThread);
   port_update_start();
   if (port_cfg("nohome")) {
      OSEnableHomeButtonMenu(FALSE);
   } else {
      OSEnableHomeButtonMenu(TRUE);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_RELEASE, home_release, NULL, 255, 2);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_RELEASE, home_release, (void *)1, 0, 2);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_RELEASE, home_note, "release message", 255, 1);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_RELEASE, home_note, "release message", 255, 0);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_ACQUIRE, home_note, "acquire message", 255, 1);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_ACQUIRE, home_acquire, NULL, 255, 2);
      ProcUIRegisterCallbackCore(PROCUI_CALLBACK_ACQUIRE, home_acquire, (void *)1, 0, 2);
   }

   // Console drawing and progress reporting run on the watchdog (CPU0), so a busy game
   // thread on CPU1 cannot freeze the screen. The main thread only serves ProcUI.
   while (WHBProcIsRunning()) {
      static int wasFg = 1;
      sMainLoops++;
      int fg = ProcUIInForeground();
      if (fg != wasFg) { port_home_log("main loop: %s", fg ? "foreground again" : "in background"); wasFg = fg; }
      OSSleepTicks(OSMillisecondsToTicks(100));
      static int hometest; if (!hometest) hometest = port_cfg("hometest") ? 1 : -1;
      if (hometest > 0 && sMainLoops > 200 && sMainLoops % (port_cfg("homeslow") ? 60 : 25) == 0) { home_release(NULL); OSSleepTicks(OSSecondsToTicks(1)); home_acquire(NULL); } // as if the HOME Menu came, over and over
      if ((sMainLoops == 150 && port_cfg("exittest")) || (sMainLoops == 450 && port_cfg("exitlate"))) break; // to try closing without the HOME Menu
   }
   port_home_log("main loop ended (exit requested)");
   close_game();
   return 0;
}
