// workshop.c: skins and standees from GameBanana, in the game (workshop.h). The game only fetches what the player chooses, from
// GameBanana itself, and turns it into a character on the console: nothing of the makers' work is in this program.
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <coreinit/cache.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/mutex.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <errno.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <whb/log.h>
#include "port.h"
#include "ws_skin.h"
#include "workshop.h"
#include "ws_ca.h"
#include "net_levels.h"
#include "miiverse_jpeg.h"
void ws_say(const char *form, ...)
{
   char s[200];
   va_list a;
   va_start(a, form);
   vsnprintf(s, sizeof(s), form, a);
   va_end(a);
   WHBLogPrintf("[workshop] %s", s);
}
// The HOME Menu: before it gets the console the Workshop lies still, with no question to the network and no file being written. The console once
// froze right there, while pictures of mods came in.
extern volatile int port_paused;
static volatile int sAwake, sHush; // its thread is at work; what it asked was cut off for the HOME Menu, not by trouble
static void shop_hold(void)
{
   if (!port_paused) { sAwake = 1; return; }
   sAwake = 0;
   while (port_paused && !port_closing) OSSleepTicks(OSMillisecondsToTicks(10));
   sAwake = 1;
}
void ws_breathe(void) { shop_hold(); OSYieldThread(); }
#include "ws_load.h"
#include "ws_shop.h"
