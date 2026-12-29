// Rayman Origins Wii U port - is there a newer version on GitHub?
//
// Once per start, on a thread of its own: asks https://github.com/<repository>/releases/latest, which answers with the
// address of the newest release, and takes the version number out of that address. Nothing is sent about the player or the
// console, and nothing is downloaded or changed. The title screen then says that there is a newer one (gx_pad.h); getting
// it is done on the PC (Update.bat). Without a network nothing happens. "noupdate" in port.cfg switches it off;
// "updatetest" acts as if this is version 1.0.
//
// The connection is the Workshop's (ws_shop.h): the console's own does not know the authority that GitHub's certificate is from.
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>

#include <stdio.h>
#include <string.h>

#include "port.h"

#define RELEASES "https://github.com/sennecaelen/Rayman-Origins-Wii-U-Edition/releases/"

extern volatile int port_paused; // main.c: the HOME Menu
static OSThread sThread __attribute__((aligned(16)));
static uint8_t sStack[0x40000] __attribute__((aligned(16)));
static int sFound[3], sGot;
static char sNewer[16];
static volatile int sReady;

const char *port_update_version(void) { return sReady ? sNewer : NULL; }

// "v1.2" or "v1.1.2", with nothing after it
static int read_version(const char *s, int v[3])
{
   v[2] = 0;
   int n = 0, m = 0;
   if (sscanf(s, "v%3d.%3d%n.%3d%n", &v[0], &v[1], &n, &v[2], &m) < 2) return 0;
   char after = s[m ? m : n];
   return v[0] >= 0 && v[1] >= 0 && v[2] >= 0 && (after <= ' ' || after == '"');
}

int port_net_redirect(const char *url, char *to, size_t max); // ws_shop.h
static void ask(void)
{
   static const char want[] = RELEASES "tag/";
   char to[200];
   int e = port_net_redirect(RELEASES "latest", to, sizeof(to));
   if (!e && !strncmp(to, want, sizeof(want) - 1)) sGot = read_version(to + sizeof(want) - 1, sFound);
   WHBLogPrintf("[update] asked GitHub: %d, %s", e, sGot ? "answered" : "no version");
}

static int update_main(int argc, const char **argv)
{
   OSSleepTicks(OSSecondsToTicks(4)); // not during the busiest part of the start
   int own[3];
   const char *v = strrchr(port_version(), 'v');
   if (!v || !read_version(v, own)) { WHBLogPrintf("[update] own version not clear"); return 0; }
   if (port_cfg("updatetest")) { own[0] = 1; own[1] = own[2] = 0; }
   for (int i = 0; i < 3 && !port_closing; i++) { // the network can take a while after the console starts
      if (i) OSSleepTicks(OSSecondsToTicks(10));
      while (port_paused && !port_closing) OSSleepTicks(OSMillisecondsToTicks(100));
      if (port_closing) return 0;
      ask();
      if (sGot) break;
   }
   if (!sGot) return 0;
   int newer = 0;
   for (int i = 0; i < 3 && !newer; i++) newer = sFound[i] - own[i];
   WHBLogPrintf("[update] newest %d.%d.%d, this one %d.%d.%d: %s", sFound[0], sFound[1], sFound[2], own[0], own[1], own[2], newer > 0 ? "there is an update" : "up to date");
   if (newer <= 0) return 0;
   if (sFound[2]) snprintf(sNewer, sizeof(sNewer), "v%d.%d.%d", sFound[0], sFound[1], sFound[2]);
   else snprintf(sNewer, sizeof(sNewer), "v%d.%d", sFound[0], sFound[1]);
   __sync_synchronize();
   sReady = 1;
   return 0;
}

void port_update_start(void)
{
   if (port_cfg("noupdate")) return;
   if (!OSCreateThread(&sThread, (OSThreadEntryPointFn)update_main, 0, NULL, sStack + sizeof(sStack), sizeof(sStack), 28, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&sThread, "Rayman update");
   OSResumeThread(&sThread);
}
