// The friends list of the Wii U (nn_fp), for the online menu: who is a friend, their names, and whether they are online.
// With Protarium the console's own friends service does all this. Without it, or without an account that is online, there
// is no list, and playing with a room's code goes on as usual. All calls are on a thread of their own, as they may take long.
#include <coreinit/memdefaultheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <stdio.h>
#include <string.h>
#include <whb/log.h>
#include "net.h"
#include "port.h"

typedef int32_t Result32; // nn::Result: below zero is an error
typedef void (*Done)(Result32, void *);
Result32 fpInitialize(void) __asm__("Initialize__Q2_2nn2fpFv");
Result32 fpFinalize(void) __asm__("Finalize__Q2_2nn2fpFv");
Result32 fpLogin(Done, void *) __asm__("LoginAsync__Q2_2nn2fpFPFQ2_2nn6ResultPv_vPv");
uint8_t fpHasLoggedIn(void) __asm__("HasLoggedIn__Q2_2nn2fpFv");
uint8_t fpIsOnline(void) __asm__("IsOnline__Q2_2nn2fpFv");
Result32 fpFriends(uint32_t *out, uint32_t *count, uint32_t from, uint32_t most) __asm__("GetFriendList__Q2_2nn2fpFPUiT1UiT3");
Result32 fpNames(uint16_t (*out)[11], const uint32_t *who, uint32_t count, uint8_t, uint8_t *) __asm__("GetFriendScreenName__Q2_2nn2fpFPA11_wPCUiUibPUc");
Result32 fpPresence(uint8_t *out, const uint32_t *who, uint32_t count) __asm__("GetFriendPresence__Q2_2nn2fpFPQ3_2nn2fp14FriendPresencePCUiUi"); // 0x34 bytes each, +0x30: online
Result32 fpMyName(uint16_t *out) __asm__("GetMyScreenName__Q2_2nn2fpFPw");
Result32 fpRequest(uint32_t who, uint8_t, const uint16_t *text, uint8_t, const uint16_t *, Done, void *) __asm__("AddFriendRequestAsync__Q2_2nn2fpFUiUcPCwT2T3PFQ2_2nn6ResultPv_vPv");
Result32 actInitialize(void) __asm__("Initialize__Q2_2nn3actFv");
uint32_t actPrincipal(void) __asm__("GetPrincipalId__Q2_2nn3actFv");
uint8_t actIsNetwork(void) __asm__("IsNetworkAccount__Q2_2nn3actFv");
Result32 actMiiName(uint16_t *out) __asm__("GetMiiName__Q2_2nn3actFPw");

Friend port_friends[FRIENDS];
volatile int port_friend_count, port_friends_state, port_friend_asked;
static OSThread sThread __attribute__((aligned(16)));
static uint8_t sStack[0x8000] __attribute__((aligned(16)));
static volatile OSTime sWanted;           // the menu was there
static volatile uint32_t sAdd;            // send a request to this one
static volatile int sLogin;               // 0 not asked, 1 busy, 2 answered

static void name_copy(uint16_t *to, const uint16_t *from) // of a Mii, at most 10 letters
{
   int i = 0;
   for (; i < 10 && from[i]; i++) to[i] = from[i];
   for (; i < NAME; i++) to[i] = 0;
}
static void logged_in(Result32 r, void *p) { (void)p; WHBLogPrintf("[friends] login: %08x", (unsigned)r); sLogin = 2; }
static void asked(Result32 r, void *p) { (void)p; WHBLogPrintf("[friends] request: %08x", (unsigned)r); port_friend_asked = r < 0 ? 3 : 2; }

static void refresh(void)
{
   static uint32_t who[FRIENDS] __attribute__((aligned(64)));
   static uint16_t names[FRIENDS][11] __attribute__((aligned(64)));
   static uint8_t there[FRIENDS][0x34] __attribute__((aligned(64))), more[FRIENDS] __attribute__((aligned(64)));
   static Friend now[FRIENDS];
   static uint32_t n __attribute__((aligned(64)));
   static int told = -1;
   n = 0;
   Result32 r = fpFriends(who, &n, 0, FRIENDS);
   if (r < 0 || n > FRIENDS) { if (told != -2) WHBLogPrintf("[friends] no list: %08x", (unsigned)r); told = -2; return; }
   memset(names, 0, sizeof(names));
   memset(there, 0, sizeof(there));
   memset(now, 0, sizeof(now));
   int named = n && fpNames(names, who, n, 1, more) >= 0, seen = n && fpPresence(there[0], who, n) >= 0;
   int online = 0;
   for (uint32_t i = 0; i < n; i++) {
      now[i].id = who[i];
      if (named) name_copy(now[i].name, names[i]);
      now[i].online = seen && there[i][0x30];
      online += now[i].online;
   }
   if (told != (int)n) WHBLogPrintf("[friends] %u friends, %d online (names %d, presence %d)", (unsigned)n, online, named, seen);
   told = (int)n;
   if (memcmp(port_friends, now, sizeof(now)) || port_friend_count != (int)n) { port_friend_count = 0; memcpy(port_friends, now, sizeof(now)); __sync_synchronize(); port_friend_count = (int)n; }
}

static int friends_main(int argc, const char **argv)
{
   (void)argc; (void)argv;
   actInitialize();
   uint16_t mii[11] = {0};
   if (actMiiName(mii) >= 0) { NetPerson me = port_me; name_copy(me.name, mii); port_me = me; }
   int network = actIsNetwork();
   if (network) port_me.id = actPrincipal();
   Result32 r = network ? fpInitialize() : -1;
   WHBLogPrintf("[friends] account online: %d, friends service: %08x", network, (unsigned)r);
   if (r < 0) { port_friends_state = 0; return 0; }
   port_friends_state = 1;
   OSTime tried = 0;
   while (!port_closing) {
      int wanted = OSGetSystemTime() - sWanted < (OSTime)OSSecondsToTicks(2);
      if (!wanted || port_sync) { OSSleepTicks(OSMillisecondsToTicks(200)); continue; }
      if (!fpHasLoggedIn() || !fpIsOnline()) {
         port_friends_state = 1;
         if (sLogin != 1 && (!tried || OSGetSystemTime() - tried > (OSTime)OSSecondsToTicks(15))) {
            tried = OSGetSystemTime();
            sLogin = 1;
            if ((r = fpLogin(logged_in, NULL)) < 0) { sLogin = 0; WHBLogPrintf("[friends] can't log in: %08x", (unsigned)r); }
         }
         OSSleepTicks(OSMillisecondsToTicks(300));
         if (sLogin == 1 && OSGetSystemTime() - tried > (OSTime)OSSecondsToTicks(30)) sLogin = 0;
         continue;
      }
      if (port_friends_state != 2) {
         static uint16_t mine[17] __attribute__((aligned(64)));
         if (fpMyName(mine) >= 0 && mine[0]) { NetPerson me = port_me; name_copy(me.name, mine); port_me = me; }
         port_friends_state = 2;
         WHBLogPrintf("[friends] connected");
      }
      if (sAdd) {
         uint32_t id = sAdd;
         sAdd = 0;
         static const uint16_t text[] = u"Rayman Origins: Wii U Edition", none[] = u"";
         r = fpRequest(id, 0, text, 0, none, asked, NULL);
         if (r < 0) asked(r, NULL);
      }
      refresh();
      for (int i = 0; i < 20 && !sAdd && !port_closing; i++) OSSleepTicks(OSMillisecondsToTicks(150));
   }
   return 0;
}

void port_friends_open(void)
{
   static int started;
   sWanted = OSGetSystemTime();
   if (started++) return;
   if (port_cfg("nofriends")) return;
   if (port_cfg("friendstest")) { // for the screen, in the emulator: a list that is made up
      static const char *const names[] = {"BluBuddy", "TeenyTom", "MoskiMax", "LumLotte", "Didgerik", "Murfy99", "Barbara", "Zeeman"};
      for (int i = 0; i < 8; i++) { port_friends[i] = (Friend){1000u + (uint32_t)i, {0}, i < 3}; for (int k = 0; names[i][k]; k++) port_friends[i].name[k] = (uint8_t)names[i][k]; }
      static const char *const mine[] = {"RayFan", "BluBuddy"};
      int other = port_cfg("friendtwo");
      port_me.id = other ? 1000 : 999;
      if (other) { port_friends[0].id = 999; memset(port_friends[0].name, 0, sizeof(port_friends[0].name)); for (int k = 0; mine[0][k]; k++) port_friends[0].name[k] = (uint8_t)mine[0][k]; }
      for (int k = 0; mine[other][k]; k++) port_me.name[k] = (uint8_t)mine[other][k];
      port_friend_count = 8;
      port_friends_state = 2;
      return;
   }
   OSCreateThread(&sThread, (OSThreadEntryPointFn)friends_main, 0, NULL, sStack + sizeof(sStack), sizeof(sStack), 24, OS_THREAD_ATTRIB_AFFINITY_CPU0);
   OSSetThreadName(&sThread, "Rayman friends");
   OSResumeThread(&sThread);
}
void port_friends_step(void) { port_friends_open(); }

int port_friend_is(uint32_t id)
{
   for (int i = 0; id && i < port_friend_count; i++) if (port_friends[i].id == id) return 1;
   return 0;
}
int port_friend_add_id(uint32_t id, const uint16_t *name)
{
   (void)name;
   if (!id || port_friends_state != 2 || port_friend_asked == 1) return 0;
   port_friend_asked = 1;
   if (port_cfg("friendstest")) { port_friend_asked = 2; return 1; }
   sAdd = id;
   return 1;
}
