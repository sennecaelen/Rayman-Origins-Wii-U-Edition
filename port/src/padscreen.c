// Rayman Origins Wii U port - the GamePad's own screen: what it shows, and its touch buttons.
//
// The game's thread looks up the level, the Lums, the Electoons and the players every frame (port_pad_tick) and gives
// the render thread a copy (port_pad_info), which draws it (gx_pad.h). The GamePad starts with the game's picture; a
// touch shows a button to go to this screen, and the choice is kept (controls.c).
#include <coreinit/memdefaultheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/log.h>

#include <stdint.h>
#include <string.h>

#include "mainmenu.h"
#include "port.h"

#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")
// The game's own functions (tools/game_patch.py)
void port_level_empty_game(void *gm);                                         // GameManager::emptyCurrentLevelGameState
STUB(port_level_empty_game, "0xDEAD000C");
void port_lum_music_game(void *lum, int red, int king);                       // Ray_AILums2Behavior::playLumPickingMusic
STUB(port_lum_music_game, "0xDEAD000D");
uint8_t *port_map_config_game(void *config, const uint32_t *tag);             // Ray_GameManagerConfig_Template::getMapConfig
STUB(port_map_config_game, "0xDEAD000E");
uint32_t *port_mission_game(void *gm, const uint32_t *type, int orDefault);   // Ray_GameManager::findMissionConfigByType
STUB(port_mission_game, "0xDEAD000F");
int port_lum_goal_game(void *gm, const uint32_t *tag, uint32_t n);            // Ray_GameManager::getLumAttackThreshold
STUB(port_lum_goal_game, "0xDEAD0010");
uint32_t port_electoon_mask_game(const uint32_t *type, void *level, void *actor, uint32_t without, int *all); // Ray_AIUtils::computeElectoonMask
STUB(port_electoon_mask_game, "0xDEAD0011");
uint32_t port_relic_mask_game(void *level);                                   // Ray_PersistentGameData_Level::getTakenRelicMask
STUB(port_relic_mask_game, "0xDEAD0012");
uint32_t port_electoons_game(void *gm);                                       // Ray_GameManager::getElectoonsCount
STUB(port_electoons_game, "0xDEAD0013");
uint8_t *port_menu_selected_game(void *menu);                                 // UIMenu::getUIComponentSelected
STUB(port_menu_selected_game, "0xDEAD0014");
void port_menu_action_game(void *menus);                                      // UIMenuManager::applyMenuItemAction
STUB(port_menu_action_game, "0xDEAD0015");

// Ray_GameManager
#define GM(type, at) (*(type *)(gm + (at)))
#define GM_SCREEN 0x10      // which of the game's screens (StringID): the menu, loading, playing
#define GM_IS_PAUSED 0x1C
#define GM_UNIVERSE 0x15C
#define GM_TAG 0x160      // the level (StringID)
#define GM_CONFIG 0x2E4
#define GM_LEVEL 0xF54    // Ray_PersistentGameData_Level, by value
#define GM_LUMS 0x1024    // int *, one for each player, and how many
#define GM_ATTACK 0x1058  // against the clock, and its time
#define GM_ATTACK_TIME 0x1064
// a level in Ray_GameManagerConfig_Template
#define MAP_WORLD 4
#define MAP_TYPE 8
#define MAP_NAME 0x98
#define NONE 0xFFFFFFFFu
#define SCREEN_LOADING 0x6CDF762Au // Ray_GameScreen_WorldMapLoading, before every level

static PadInfo sInfo; // the render thread's copy
static volatile uint32_t sSeq;
static PadInfo sNow;
static int sReset;
static OSTime sTime, sLast;

void port_pad_info(PadInfo *out)
{
   for (int tries = 0; tries < 100; tries++) {
      uint32_t s = sSeq;
      __sync_synchronize();
      memcpy(out, &sInfo, sizeof(*out));
      __sync_synchronize();
      if (!(s & 1) && s == sSeq) return;
   }
}

// The level is left or starts again. In place of the call in Ray_GameManager::emptyCurrentLevelGameState.
void port_level_empty(void *gm)
{
   sReset = 1;
   WHBLogPrintf("[awards] level begins or ends");
   port_award_restart();
   port_level_empty_game(gm);
}

// A Lum is taken: is it a king? In place of the calls in Ray_AILums2Behavior::setState.
void port_sync_lum(uint8_t *lum); // sync.c: whose it is
void port_lum_picked(uint8_t *lum, int red, int king)
{
   int isKing = *(int *)(*(uint8_t **)(lum + 4) + 0x18) != 0;
   if (isKing) sNow.kings++;
   port_award_lum(isKing);
   port_sync_lum(lum);
   port_lum_music_game(lum, red, king);
}

static int goal(void *gm, const uint32_t *tag, uint32_t n)
{
   int g = port_lum_goal_game(gm, tag, n);
   return g > 0 && g < 10000 ? g : 0;
}

static void look_up_level(uint8_t *gm)
{
   PadInfo *p = &sNow;
   uint32_t tag = GM(uint32_t, GM_TAG);
   void *config = GM(void *, GM_CONFIG);
   uint8_t *map = config && tag != NONE ? port_map_config_game(config, &tag) : NULL;
   uint32_t world = map ? *(uint32_t *)(map + MAP_WORLD) : NONE;
   if (tag != p->tag) {
      WHBLogPrintf("[pad screen] level %08X, name %d, world %08X", (unsigned)tag, map ? *(int *)(map + MAP_NAME) : -1, (unsigned)world);
      sReset = 1;
   }
   p->tag = tag;
   p->world = world;
   p->name = p->worldName = p->slots = p->won = p->tooth = 0;
   memset(p->goal, 0, sizeof(p->goal));
   if (!map || world == NONE || *(uint32_t *)(map + MAP_NAME) >= 10000) return; // the title, the world map, a loading screen
   p->name = *(uint32_t *)(map + MAP_NAME);
   uint8_t *w = port_map_config_game(config, &world);
   if (w && *(uint32_t *)(w + MAP_NAME) < 10000) p->worldName = *(uint32_t *)(w + MAP_NAME);
   uint32_t *mission = port_mission_game(gm, (uint32_t *)(map + MAP_TYPE), 1);
   if (mission && mission[1] && mission[1] <= 8) {
      p->slots = (int)mission[1];
      for (int i = 0; i < p->slots; i++) p->kind[i] = (uint8_t)((uint32_t *)mission[0])[3 * i];
      int all;
      p->won = port_electoon_mask_game((uint32_t *)(map + MAP_TYPE), gm + GM_LEVEL, NULL, 0, &all);
      for (uint32_t i = 0; i < 3; i++) p->goal[i] = goal(gm, &tag, i);
   }
   p->tooth = port_relic_mask_game(gm + GM_LEVEL) != 0;
}

// ---------------------------------------------------------------------------------------
// Touch: from wherever the GamePad is read (wii_kpad.c)
// ---------------------------------------------------------------------------------------
volatile int port_pad_down = -1;   // the button under the finger
volatile OSTime port_pad_hint;     // until when the button over the game's picture shows
static volatile int sAsk;          // 1: the pause menu, 2: its Language page
static OSTime sAskEnd;
static volatile int sPicture = 1;  // there is a picture to draw with (gx_pad.h)
static int sSave;

void port_pad_no_screen(void) { sPicture = 0; }
int port_pad_screen(void) { return port_controls[CONTROL_PADSCREEN] && sPicture; }

static int button_at(int x, int y) // 0 the game's picture, 1 pause, 2 language, -1 none
{
   if (y < 406) return -1;
   for (int i = 0; i < 3; i++)
      if (x >= 12 + 278 * i && x < 286 + 278 * i) return i;
   return -1;
}

void port_pad_touch(int down, int x, int y) // 854 x 480
{
   static int was, started = -1;
   OSTime now = OSGetTime();
   if (port_mainmenu_touch(down, x, y)) { was = down; started = port_pad_down = -1; return; }
   if (!sPicture) return;
   if (!port_pad_screen()) {
      if (down && !was) {
         if (now < port_pad_hint && button_at(x, y) == 1) {
            port_controls[CONTROL_PADSCREEN] = 1;
            WHBLogPrintf("[pad screen] own screen");
            sSave = 1;
            port_pad_hint = 0;
         } else {
            port_pad_hint = now + OSSecondsToTicks(3);
         }
      }
      started = -1;
   } else if (down) {
      int b = button_at(x, y);
      if (!was) started = b;
      port_pad_down = started >= 0 && b == started ? b : -1;
   } else if (was) {
      int b = port_pad_down;
      port_pad_down = started = -1;
      if (b == 0) {
         port_controls[CONTROL_PADSCREEN] = 0;
         WHBLogPrintf("[pad screen] game picture");
         sSave = 1;
      } else if (b > 0 && (b != 2 || !port_mainmenu_ask(TAB_PROGRESS))) { // online: the language, as before
         sAsk = b;
      }
   }
   was = down;
}

// Opens the Language page as if its button was chosen: the selected button is that one for a moment.
static int open_language(uint8_t *menus)
{
   uint32_t page = *(uint32_t *)(menus + 0x20);
   uint8_t **list = *(uint8_t ***)(menus + 8), *menu = NULL;
   for (uint32_t i = 0, n = *(uint32_t *)(menus + 0xC); i < n; i++)
      if (*(uint32_t *)(list[i] + 0x10) == page) { menu = list[i]; break; }
   uint8_t *item = menu ? port_menu_selected_game(menu) : NULL;
   if (!item) return 0;
   uint32_t *opens = (uint32_t *)(item + 0x5C), *id = (uint32_t *)(item + 0xA0), keep[2] = {*opens, *id};
   *opens = PAGE_LANGUAGE;
   *id = BUTTON_LANGUAGES;
   port_menu_action_game(menus);
   *opens = keep[0];
   *id = keep[1];
   return 1;
}

static void buttons_tick(void)
{
   static const uint32_t pages[] = {0xE58A9C0Du, 0xA0889DE8u, 0xF593188Fu, // menupause, menuworldmap, menuhomemap
                                    0xA1445F38u, 0xEAE72C15u, 0xEE4A1E30u}; // the pages added to them (controls.c)
   static int seen, language;
   int ask = sAsk;
   OSTime now = OSGetTime();
   int open = port_in_menu();
   if (ask) {
      sAsk = 0;
      language = ask == 2;
      if (ask == 1 || !open) port_press_plus(); // plus closes the menu too
      seen = 0;
      sAskEnd = now + OSSecondsToTicks(3);
   }
   if (!language) return;
   if (now > sAskEnd) { language = 0; return; }
   if (!open) { seen = 0; return; }
   if (++seen < 8) return; // it has just appeared
   language = 0;
   uint32_t page = *(uint32_t *)(port_menus + 0x20);
   for (unsigned i = 0; i < sizeof(pages) / sizeof(pages[0]); i++)
      if (page == pages[i]) { int ok = open_language(port_menus); WHBLogPrintf("[pad screen] language page: %s", ok ? "open" : "no button selected"); }
}

// Reading the texts of the language the game started in takes a moment: on a thread of its own.
static int texts_main(int argc, const char **argv)
{
   port_texts_load();
   return 0;
}

static void texts_start(void)
{
   static OSThread thread __attribute__((aligned(16)));
   static int done;
   if (done || !port_pad_screen()) return;
   done = 1;
   uint8_t *stack = MEMAllocFromDefaultHeapEx(32768, 16);
   if (!stack || !OSCreateThread(&thread, (OSThreadEntryPointFn)texts_main, 0, NULL, stack + 32768, 32768, 24, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&thread, "Rayman texts");
   OSResumeThread(&thread);
}

// Every frame, on the game's thread (port_players in wii_kpad.c)
void port_pad_tick(uint8_t *gm)
{
   static uint32_t frame;
   PadInfo *p = &sNow;
   OSTime now = OSGetTime();
   OSTime step = now - sLast;
   sLast = now;
   buttons_tick();
   if (sSave && port_in_menu()) { sSave = 0; port_controls_save(); } // writing takes a moment: not while playing
   if (!sPicture) return;
   texts_start();
   if (frame++ % 4 == 0) look_up_level(gm);
   if (sReset) {
      sReset = 0;
      sTime = 0;
      p->starts++;
      WHBLogPrintf("[pad screen] %s, %d places (won %02X), goals %d %d %d", p->name ? "level" : "no level", p->slots, (unsigned)p->won, p->goal[0], p->goal[1], p->goal[2]);
   }
   p->paused = GM(int, GM_IS_PAUSED) != 0;
   if (GM(uint32_t, GM_SCREEN) == SCREEN_LOADING) sTime = 0;
   if (!p->paused && step < OSMillisecondsToTicks(200)) sTime += step;
   p->seconds = GM(int, GM_ATTACK) ? (int)GM(float, GM_ATTACK_TIME) : (int)OSTicksToSeconds(sTime);
   int lums = 0;
   int *each = GM(int *, GM_LUMS);
   for (uint32_t i = 0; each && i < GM(uint32_t, GM_LUMS + 4) && i < 4; i++) lums += each[i];
   p->lums = lums;
   if (frame % 30 == 1) {
      p->total = GM(void *, GM_UNIVERSE) ? (int)port_electoons_game(gm) : 0;
      for (int c = 0; c < 4; c++) p->players[c].has = (uint8_t)port_player_has(c);
   }
   for (int c = 0; c < 4; c++) port_player_who(c, &p->players[c].playing, &p->players[c].who);
   sSeq++;
   __sync_synchronize();
   memcpy(&sInfo, p, sizeof(sInfo));
   __sync_synchronize();
   sSeq++;
}
