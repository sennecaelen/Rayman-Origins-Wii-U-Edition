// The main menu between "Press any button" and the save slots: Play, online, achievements, options and the credits. The
// Dream menu has everything that is not the game itself, on pages with tabs: progress, achievements, players, controls,
// language, online. It also opens with - on the world map and in the pause menu, over the game's own pause, and from the
// GamePad's own screen. gx_menu.h draws them. The title screen (Ray_GameScreen_MainMenu) goes on as before, it only finds
// its page of save slots opened later.
#include <coreinit/memdefaultheap.h>
#include <coreinit/time.h>
#include <stdio.h>
#include <string.h>
#include <padscore/wpad.h>
#include <whb/log.h>
#include "lobby.h"
#include "mainmenu.h"
#include "net.h"
#include "workshop.h"
#include "port.h"
#include "music_tab.h"
#include "miiverse.h"

#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")
void port_title_page_game(void *menus, int priority, const uint32_t *page, int show, void *listener, int back); // UIMenuManager::showMenuPage
STUB(port_title_page_game, "0xDEAD0030");
void port_title_update_game(void *screen); // Ray_GameScreen_MainMenu::updatePadStatus
STUB(port_title_update_game, "0xDEAD0031");
void port_menu_hide_game(void *menus, int priority); // UIMenuManager::hideMenu
STUB(port_menu_hide_game, "0xDEAD0032");
void port_menu_sound_play(const void *menus, const uint32_t *page, const uint32_t *what, const uint32_t *item); // UIMenuManager::sendActionToSoundPlayer
STUB(port_menu_sound_play, "0xDEAD0033");
void port_title_fill_game(void *screen, int deleted); // Ray_GameScreen_MainMenu::fillSaveGameSlots
STUB(port_title_fill_game, "0xDEAD0034");
void port_title_icons_game(void *icons, int a, int b, int c, int d); // ContextIconsManager::show
STUB(port_title_icons_game, "0xDEAD0035");
void port_map_join_game(void *handler); // Ray_JoinLeaveGameHandler::update
STUB(port_map_join_game, "0xDEAD0036");
int port_map_can_pause_game(void *screen); // Ray_GameScreen_WorldMap::canPause
STUB(port_map_can_pause_game, "0xDEAD0037");
void port_menu_back_game(void *menus); // controls.c: UIMenuManager::showPreviousMenu
extern uint8_t *volatile port_menus;   // controls.c
extern uint8_t *game_manager;          // wii_kpad.c
void port_sync_online(uint32_t tag);   // sync.c
void port_sync_offline(void);

#define W(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
enum { GM_PAUSED = 0x1C, GM_TO_TITLE = 0x68, GM_PAUSER = 0x70, GM_SLOT = 0x11F8, SAVE_GAME = 0xA4, ENTER_PAUSE = 0xF0, LEAVE_PAUSE = 0xF4 };
#define PRIORITY 2 // of the menus, as opposed to messages and hints
#define PAGE_PAUSE 0xE58A9C0Du    // menupause

MainMenu port_mainmenu;
volatile uint32_t port_mainmenu_hold[4]; // wii_kpad.c: MM_* each player holds
static struct { void *menus, *listener; int priority; uint32_t slots; } sPage; // the page the game wanted to open
static OSTime sTitle, sChosen; // when the title screen was last there; when A was pressed
static int sWait, sGoing;      // until all buttons are up; the button pressed is about to open its page
static uint32_t sBefore, sOpen; // sOpen: the page opened from here
static int sFrom;               // the screen it was opened from
static volatile int sAsk, sTouch; // the page asked for from the GamePad + 1; the tile touched there + 1
static OSTime sAskEnd;
static int sOnline;            // on the way to the title screen, for the online menu
static int sPress;             // and there now, at "Press any button"
static OSTime sStart; // the first "Press any button"

uint32_t port_mainmenu_held(void)
{
   uint32_t h = 0;
   for (int i = 0; i < 4; i++) h |= port_mainmenu_hold[i];
   return h;
}

#define CHOSEN 0x0B12DD20u
#define MOVED 0x988F0191u
static void sound(uint32_t what) // as "Restart level" in the pause menu
{
   static const uint32_t page = PAGE_PAUSE, item = 0xAF4C2EBFu;
   void *m = sPage.menus ? sPage.menus : port_menus;
   if (m) port_menu_sound_play(m, &page, &what, &item);
}
void port_mainmenu_sound(int chosen) { sound(chosen ? CHOSEN : MOVED); }

static void art_read(void) // the start of lobby.bin: Rayman is the first in it
{
   static int done;
   if (done++) return;
   char path[200];
   snprintf(path, sizeof(path), "%s/mods/hd/lobby.bin", port_data_root());
   FILE *f = fopen(path, "rb");
   if (!f) return;
   enum { ENOUGH = 1 << 20 };
   uint8_t *p = MEMAllocFromDefaultHeapEx(ENOUGH, 64);
   if (p && fread(p, 1, ENOUGH, f) > 1000) { __sync_synchronize(); port_mainmenu.art = p; }
   else if (p) MEMFreeToDefaultHeap(p);
   fclose(f);
}

static void open_menu(int screen)
{
   if (screen) art_read();
   port_mainmenu.screen = screen;
   sWait = 1;
   sGoing = 0;
   port_mainmenu.pressed = 0;
   port_mainmenu.touched = -1;
}

// The pages of the Dream menu
static void open_tab(int tab)
{
   MainMenu *k = &port_mainmenu;
   k->tab = tab;
   k->side = k->list = k->spot = 0;
   k->rows = tab == TAB_PLAYERS || tab == TAB_CONTROLS ? 4 : tab == TAB_LANGUAGE ? LANGUAGES : tab == TAB_MUSIC ? SONGS + 1 : 0;
   if (tab == TAB_MIIVERSE) { port_mv_open(); k->rows = MV_FIRST; }
   k->row = tab == TAB_LANGUAGE ? port_language() : tab == TAB_MUSIC ? port_controls[CONTROL_MUSIC] : 0;
   if (k->row < 0 || k->row >= k->rows) k->row = 0;
}
static void open_tabs(int tab)
{
   port_texts_load();
   port_mainmenu.ask = 0;
   if (port_mainmenu.map) port_award_progress(game_manager);
   sTouch = 0;
   open_tab(tab);
   open_menu(MM_TABS);
}

// On the map the menu lies over the game's pause menu, which gets no buttons meanwhile
int port_mainmenu_grabs(void) { return port_mainmenu.map && port_mainmenu.screen; }

// Ray_GameScreen_MainMenu::leave_ShowingPressStart opens the save slots
void port_title_page(void *menus, int priority, const uint32_t *page, int show, void *listener, int back)
{
   if (!port_mainmenu.ready || port_cfg("nomainmenu")) { port_title_page_game(menus, priority, page, show, listener, back); return; }
   sPage.menus = menus; sPage.listener = listener; sPage.priority = priority; sPage.slots = *page;
   port_mainmenu.choice = 0;
   port_mainmenu.map = 0;
   open_menu(MM_MAIN);
   WHBLogPrintf("[menu] main menu");
   if (sOnline) {
      sOnline = 0;
      port_mainmenu.choice = MM_TO_ONLINE;
      port_lobby_open();
   }
}

// After a level that was played online (sync.c): from the title screen straight to the room
void port_online_again(void) { sOnline = 1; port_lobby_keep(); }

// Ray_GameScreen_WorldMap as the listener of the pause menu's buttons
static void *map_listener(void) { return (uint8_t *)W(game_manager, 0x14) + 0x2C; }

// Back: from the first page behind one of these menus to it
void port_menu_previous(void *menus)
{
   uint32_t *m = menus;
   WHBLogPrintf("[menu] back from page %08x (opened %08x), %u under it, the title %u ms ago", (unsigned)m[0x20 / 4], (unsigned)sOpen, (unsigned)m[0x18 / 4],
                (unsigned)OSTicksToMilliseconds(OSGetSystemTime() - sTitle));
   if (sOpen && m[0x20 / 4] == sOpen && !m[0x18 / 4] && (port_mainmenu.map || OSGetSystemTime() - sTitle < (OSTime)OSMillisecondsToTicks(300))) {
      for (int i = 0; i < 7; i++) // the title screen opens its pages at another priority than the pause menu
         if (m[0x3C / 4 + i] == sOpen) port_menu_hide_game(menus, i);
      WHBLogPrintf("[menu] page hidden, now %08x, open %u", (unsigned)m[0x20 / 4], (unsigned)m[0x24 / 4]);
      if (port_mainmenu.map) port_title_page_game(menus, PRIORITY, &(uint32_t){PAGE_PAUSE}, 1, map_listener(), 0); // the pause menu, under this one
      sOpen = 0;
      open_menu(sFrom);
      return;
   }
   port_menu_back_game(menus);
}

// UIMenuManager::executeMenuPageAction: while the game is paused B ends the pause on a page with none before it. Not on
// one that was opened from the Dream menu: that goes back to it.
uint32_t port_pause_back_c(uint8_t *gm) { return port_mainmenu.map && sOpen ? 0 : W(gm, GM_PAUSED); }
__asm__(".section .text.port_pause_back,\"ax\",@progbits\n.global port_pause_back\n.type port_pause_back,@function\n"
        "port_pause_back: stwu 1,-16(1)\nmflr 0\nstw 0,20(1)\nbl port_pause_back_c\nlwz 0,20(1)\nmtlr 0\nmr 0,3\naddi 1,1,16\nblr\n.previous\n");

static int sWaits;
extern int port_pro_pressed; // wii_kpad.c, only for the test "propad"
int port_title_waits(void) { return sWaits && OSGetSystemTime() - sTitle < (OSTime)OSMillisecondsToTicks(500); }

static OSTime sMap; // last time the world map was there

// "menutest" in port.cfg: presses what is in menu_keys.txt, a letter each second from "Press any button" on; * waits for the world map,
// ^ presses A until the main menu is there
uint32_t port_mainmenu_test(void)
{
   // Back from a level that was played online: "Press any button" is pressed for the player, on the way to the room
   if (sPress && OSGetSystemTime() - sTitle < (OSTime)OSMillisecondsToTicks(200))
      return OSTicksToMilliseconds(OSGetSystemTime()) % 600 < 150 ? WPAD_CLASSIC_BUTTON_A : 0;
   static int on = -1, count;
   static char keys[400];
   if (on < 0 && (on = port_cfg("menutest")) != 0) {
      char path[256];
      snprintf(path, sizeof(path), "%s/menu_keys.txt", port_data_root());
      FILE *f = fopen(path, "r");
      count = f ? (int)fread(keys, 1, sizeof(keys), f) : 0;
      if (f) fclose(f);
      WHBLogPrintf("[menu] test: %d keys from %s", count, path);
   }
   if (!on || !sStart || port_sync) return 0;
   static int pro = -1;
   if (pro < 0) pro = port_cfg("propad");
   if (pro && !port_pro_pressed) return 0; // the other controller does it (wii_kpad.c)
   static int i;
   static OSTime from;
   OSTime now = OSGetSystemTime();
   if (!from) from = now;
   if (i < count && keys[i] == '*' && now - sMap > (OSTime)OSMillisecondsToTicks(100)) { from = now; return 0; }
   if (i < count && keys[i] == '!' && (port_lobby.screen || port_mainmenu.screen != MM_MAIN)) { from = now; return 0; } // out of the room again
   if (i < count && keys[i] == '%' && (port_shop.job == JOB_LOADING || port_shop.job == JOB_BUILDING)) { from = now; return 0; } // until the download is done
   if (i < count && keys[i] == '^' && port_lobby.shown) { from = now; return 0; }
   if (i < count && keys[i] == '^' && (port_mainmenu.screen != MM_MAIN || port_mainmenu.covered)) { from = now; return OSTicksToMilliseconds(now) % 2000 < 400 ? WPAD_CLASSIC_BUTTON_A : 0; }
   if (now - from > (OSTime)OSMillisecondsToTicks(1000)) { from = now; i++; }
   if (i < count) switch (keys[i]) { // held for the whole second: walking and jumping, for a test in the game itself
   case 'r': return WPAD_CLASSIC_BUTTON_RIGHT;
   case 'l': return WPAD_CLASSIC_BUTTON_LEFT;
   case 'j': return WPAD_CLASSIC_BUTTON_A;
   case 'J': return WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_RIGHT;
   case 'H': return WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_LEFT;
   }
   if (i >= count || now - from > (OSTime)OSMillisecondsToTicks(150)) return 0;
   switch (keys[i]) {
   case 'A': return WPAD_CLASSIC_BUTTON_A;
   case 'B': return WPAD_CLASSIC_BUTTON_B;
   case 'U': return WPAD_CLASSIC_BUTTON_UP;
   case 'D': return WPAD_CLASSIC_BUTTON_DOWN;
   case 'L': return WPAD_CLASSIC_BUTTON_LEFT;
   case 'R': return WPAD_CLASSIC_BUTTON_RIGHT;
   case '-': return WPAD_CLASSIC_BUTTON_MINUS;
   case '+': return WPAD_CLASSIC_BUTTON_PLUS;
   case '<': return WPAD_CLASSIC_BUTTON_L;
   case '>': return WPAD_CLASSIC_BUTTON_R;
   case 'P': { static int asked = -1; if (asked != i) { asked = i; port_mainmenu_ask(TAB_PROGRESS); } return 0; } // on the GamePad: the button to come here,
   case '1': case '2': case '3': case '4': case '5': case '6': case '7': case '8': case '9': { // and its tiles
      static int touched = -1;
      int b = keys[i] - '1';
      if (touched == i) return 0;
      touched = i;
      port_mainmenu_touch(1, b < 8 ? 100 + 207 * (b % 4) : 700, b < 8 ? 150 + 198 * (b / 4) : 30);
      port_mainmenu_touch(0, 0, 0);
      return 0;
   }
   }
   return 0;
}

// The button hints at the bottom: "Delete file" only with the save slots
void port_title_icons(void *icons, int left, int right, int c, int d)
{
   const uint32_t *m = sPage.menus;
   if (m && (port_mainmenu.screen || m[0x20 / 4] != sPage.slots)) left = -1;
   if (port_mainmenu.screen) right = -1;
   port_title_icons_game(icons, left, right, c, d);
}

// A button that opens a page of the game: not before all is let go, or that page would see this A too
static int going(void)
{
   if (port_mainmenu_held()) sChosen = OSGetSystemTime();
   if (OSGetSystemTime() - sChosen < (OSTime)OSMillisecondsToTicks(150)) return 0; // the game itself sees the buttons a little later
   sGoing = 0;
   return 1;
}
static void go(void) { sound(CHOSEN); sGoing = port_mainmenu.pressed = 1; sChosen = OSGetSystemTime(); }

static void to_page(uint32_t page)
{
   MainMenu *k = &port_mainmenu;
   sFrom = k->screen;
   k->screen = MM_OFF;
   sOpen = page;
   WHBLogPrintf("[menu] opens page %08x", (unsigned)page);
   port_title_page_game(sPage.menus, sPage.priority, &sOpen, 1, sPage.listener, 0);
}

static void unpause(void)
{
   MainMenu *k = &port_mainmenu;
   k->screen = MM_OFF;
   k->map = k->level = k->ask = 0;
   sOpen = 0;
   uint8_t *gm = game_manager;
   if (gm && W(gm, GM_PAUSED)) ((void (*)(void *, int))W(W(gm, 0), LEAVE_PAUSE))(gm, 1);
}

static void awards_keys(uint32_t press)
{
   MainMenu *k = &port_mainmenu;
   int was = k->award, x = was % 9, y = was / 9;
   if (press & MM_LEFT) x = (x + 8) % 9;
   if (press & MM_RIGHT) x = (x + 1) % 9;
   if (press & MM_UP) y = (y + 3) % 4;
   if (press & MM_DOWN) y = (y + 1) % 4;
   k->award = y * 9 + x;
   if (k->award != was) sound(MOVED);
}

static void to_online(void) // from the map: the game is saved, and it goes on from the title screen
{
   MainMenu *k = &port_mainmenu;
   sound(CHOSEN);
   sOnline = 1;
   k->screen = MM_OFF;
   k->map = k->level = k->ask = 0;
   // Ray_Pause_MenuItemActionListener::pause_saveAndExit
   uint8_t *gm = game_manager;
   ((void (*)(void *, int, uint32_t, int))W(W(gm, 0), SAVE_GAME))(gm, 0, W(gm, GM_SLOT), 0);
   W(gm, GM_TO_TITLE) = 1;
   WHBLogPrintf("[menu] to the title screen, for online");
}

static void close_tabs(void)
{
   sound(CHOSEN);
   if (port_mainmenu.map) unpause();
   else open_menu(MM_MAIN);
}

// Progress: a world, and its levels in two columns
static void progress_keys(uint32_t press)
{
   MainMenu *k = &port_mainmenu;
   int world = k->world, spot = k->spot, n = port_progress.world[world].levels, rows = (n + 1) / 2;
   if (!k->list) {
      if (press & (MM_LEFT | MM_UP)) world = (world + WORLDS - 1) % WORLDS;
      if (press & (MM_RIGHT | MM_DOWN)) world = (world + 1) % WORLDS;
      if (world != k->world) { k->world = world; k->spot = 0; sound(MOVED); }
      else if (press & MM_A && port_progress.world[world].open && n) { k->spot = 0; k->list = 1; sound(CHOSEN); }
      return;
   }
   if (press & MM_UP) spot = (spot + n - 1) % n;
   if (press & MM_DOWN) spot = (spot + 1) % n;
   if (press & MM_LEFT && spot >= rows) spot -= rows;
   else if (press & MM_RIGHT && spot < rows) spot = spot + rows < n ? spot + rows : n - 1;
   if (spot != k->spot) { k->spot = spot; sound(MOVED); }
}

// Miiverse: the posts, and under the first row a post of one's own. 1: the keys were for this
static int miiverse_keys(uint32_t press)
{
   MainMenu *k = &port_mainmenu;
   Miiverse *m = &port_mv;
   int row = k->row;
   if (m->screen == MV_TYPE) { // gx_miiverse.h has the keyboard
      if (port_cfg("miitest") && !port_cfg("miikeys")) { static const uint16_t t[] = u"Level uit met z'n tweeën! Énorm <leuk> & alle Lums gepakt :D"; memcpy(m->text, t, sizeof(t)); m->typed = 1; }
      if (!m->typed) return 1;
      int any = 0;
      for (int i = 0; m->text[i]; i++) any |= m->text[i] != ' ';
      m->screen = m->typed > 0 && any ? MV_ASK : MV_LIST;
      m->typed = 0;
      m->sent = MV_IDLE;
      k->row = 0;
      sWait = 1;
      return 1;
   }
   if (m->screen == MV_DRAW) {
      if (port_cfg("miitest")) port_ink_test();
      int said = port_ink_said - 1;
      port_ink_said = 0;
      if (press & MM_A) said = TOOL_DONE;
      if (press & MM_B) said = TOOL_BACK;
      if (said < 0 || (said == TOOL_DONE && !port_ink_any())) return 1;
      sound(CHOSEN);
      m->screen = said == TOOL_DONE ? MV_ASK : MV_LIST;
      m->sent = MV_IDLE;
      k->row = said == TOOL_DONE ? 0 : 1;
      return 1;
   }
   if (m->screen == MV_SEND) {
      if (m->sent == MV_BUSY) return 1;
      m->screen = m->sent == MV_OK ? MV_LIST : MV_ASK;
      if (m->sent == MV_OK) { if (m->drawn) { memset(port_ink, 0, sizeof(port_ink)); port_ink_turn++; } else m->text[0] = 0; m->state = MV_IDLE; port_mv_open(); port_ax_ui(UI_OK); k->row = 0; }
      return 1;
   }
   if (m->screen == MV_ASK) {
      int w, h, p, rows = port_shot(&w, &h, &p) ? 3 : 2;
      if (press & MM_B) { sound(CHOSEN); m->screen = MV_LIST; k->row = m->drawn; return 1; } // what was written stays for the next time
      if (press & MM_UP) row = (row + rows - 1) % rows;
      if (press & MM_DOWN) row = (row + 1) % rows;
      if (row != k->row) { k->row = row; sound(MOVED); return 1; }
      if (row == 2 && press & (MM_A | MM_LEFT | MM_RIGHT)) { m->withShot = !m->withShot; sound(CHOSEN); }
      else if (press & MM_A && row == 1) { sound(CHOSEN); m->typed = port_ink_said = 0; m->screen = m->drawn ? MV_DRAW : MV_TYPE; }
      else if (press & MM_A && row == 0) { sound(CHOSEN); m->screen = MV_SEND; port_mv_post(); }
      return 1;
   }
   k->rows = !m->feed && m->state > MV_OK ? 1 : MV_FIRST + (m->feed ? m->feed->count : 0);
   if (k->row >= k->rows) k->row = k->rows - 1;
   if (!(press & MM_A)) return 0;
   if (k->row >= MV_FIRST) { if (!m->feed->post[k->row - MV_FIRST].yeah && !m->feed->post[k->row - MV_FIRST].own) { port_mv_yeah(k->row - MV_FIRST); sound(CHOSEN); } return 1; }
   sound(CHOSEN);
   if (m->state > MV_OK && !k->row) { port_mv_open(); return 1; }
   m->drawn = k->row == 1;
   m->withShot = !m->drawn; // a drawing goes by itself, unless the player wants the picture too
   m->typed = port_ink_said = 0;
   m->screen = m->drawn ? MV_DRAW : MV_TYPE;
   return 1;
}

static void tabs_keys(uint32_t press)
{
   MainMenu *k = &port_mainmenu;
   int touch = sTouch - 1;
   sTouch = 0;
   if (k->ask) {
      if (press & MM_B) { sound(CHOSEN); k->ask = 0; }
      if (press & MM_A) to_online();
      return;
   }
   if (k->tab == TAB_MIIVERSE && miiverse_keys(press)) return;
   int first = k->map ? TAB_PROGRESS : TAB_AWARDS, n = (k->map && !k->level ? TAB_ONLINE : TAB_LANGUAGE) - first + 1;
   if (port_pad_kind_of() == 3) press = (press & ~(uint32_t)(MM_MINUS | MM_PLUS)) | (press & MM_MINUS ? MM_L : 0) | (press & MM_PLUS ? MM_R : 0); // a Wii Remote has no L and R
   if (k->list && (press & MM_B || touch == TAB_PROGRESS)) { k->list = 0; sound(CHOSEN); return; }
   if (touch == TABS || press & (MM_B | MM_MINUS | MM_PLUS)) { close_tabs(); return; }
   int tab = k->tab;
   if (press & MM_L) tab = first + (tab - first + n - 1) % n;
   if (press & MM_R) tab = first + (tab - first + 1) % n;
   if (touch >= first && touch < first + n) tab = touch;
   if (tab != k->tab) { open_tab(tab); sound(touch >= 0 ? CHOSEN : MOVED); return; }
   if (tab == TAB_PROGRESS) { progress_keys(press); return; }
   if (tab == TAB_AWARDS) { awards_keys(press); return; }
   if (tab == TAB_ONLINE && press & MM_A) { sound(CHOSEN); k->ask = 1; return; }
   if (!k->rows) return;
   int row = k->row, side = k->side;
   if (press & MM_UP) row = (row + k->rows - 1) % k->rows;
   if (press & MM_DOWN) row = (row + 1) % k->rows;
   if (tab == TAB_MUSIC && press & MM_LEFT) row = row > 5 ? row - 5 : 0;
   if (tab == TAB_MUSIC && press & MM_RIGHT) row = row + 5 < k->rows ? row + 5 : k->rows - 1;
   if (tab == TAB_PLAYERS && press & (MM_LEFT | MM_RIGHT)) side = !side;
   if (row != k->row || side != k->side) { k->row = row; k->side = side; sound(MOVED); return; }
   int by = press & MM_A ? 1 : tab == TAB_CONTROLS && press & MM_RIGHT ? 1 : tab == TAB_CONTROLS && press & MM_LEFT ? -1 : 0;
   if (!by) return;
   sound(CHOSEN);
   if (tab == TAB_CONTROLS) port_control_next(row < 3 ? row : CONTROL_PADSCREEN, by);
   else if (tab == TAB_MUSIC) {
      if (port_controls[CONTROL_MUSIC] == row) return;
      port_controls[CONTROL_MUSIC] = row;
      port_controls_save();
   } else if (tab == TAB_LANGUAGE) {
      if (port_language() == row || !port_language_set(row)) return;
      port_controls[CONTROL_LANGUAGE] = row + 1;
      port_controls_save();
   } else if (side) port_player_toggle(row);
   else {
      int was = port_controls[CONTROL_PADPLAYER];
      port_player_next(row);
      if (port_controls[CONTROL_PADPLAYER] != was) port_controls_save();
   }
}

static void shop_keys(uint32_t press) // the Workshop
{
   Shop *s = &port_shop;
   if (port_pad_kind_of() == 3) press = (press & ~(uint32_t)(MM_MINUS | MM_PLUS)) | (press & MM_MINUS ? MM_L : 0) | (press & MM_PLUS ? MM_R : 0);
   if (press & MM_B) { sound(CHOSEN); if (s->files) s->files = 0; else open_menu(MM_MAIN); return; }
   if (press & (MM_L | MM_R)) { s->tab = (s->tab + (press & MM_R ? 1 : SHOP_TABS - 1)) % SHOP_TABS; s->row = s->spot = s->files = 0; sound(MOVED); return; }
   const ShopMod *m = port_shop_mod(s->tab, s->row);
   const ShopFiles *f = m && (s->files || press & MM_A) ? port_shop_files(m) : NULL;
   if (f && f->state != SHOP_OK) f = NULL;
   int rows = s->files ? (f ? f->count : 0) : port_shop_rows(s->tab), at = s->files ? s->spot : s->row, to = at, mine = s->tab == SHOP_MINE;
   if (to >= rows) to = rows ? rows - 1 : 0;
   if (!rows) { s->spot = 0; if (!s->files) { s->row = 0; if (press & MM_A && s->state > SHOP_OK && !mine) { sound(CHOSEN); port_shop_open(); } } return; }
   if (press & MM_UP) to = (to + rows - 1) % rows;
   if (press & MM_DOWN) to = (to + 1) % rows;
   if (!mine && press & MM_LEFT) to = to > 5 ? to - 5 : 0;
   if (!mine && press & MM_RIGHT) to = to + 5 < rows ? to + 5 : rows - 1;
   if (to != at) { if (s->files) s->spot = to; else s->row = to; sound(MOVED); return; }
   if (mine) {
      const WsMine *w = &port_ws_mine[at];
      if (press & MM_A) { sound(CHOSEN); port_shop_toggle(at); }
      else if (press & (MM_LEFT | MM_RIGHT) && w->kind == 1 && !w->off) { sound(MOVED); port_ws_play(w->key, press & MM_RIGHT ? 1 : -1); }
      return;
   }
   if (!(press & MM_A) || !m) return;
   sound(CHOSEN);
   if (s->job == JOB_LOADING || s->job == JOB_BUILDING) return; // one at a time
   if (s->files) { if (f) port_shop_get(m, &f->file[at]); }
   else if (f && f->count == 1) port_shop_get(m, &f->file[0]);
   else { s->files = 1; s->spot = 0; }
}

// The GamePad, while the tabs are on the TV over a game being played: its tiles (gx_menu.h), 854 x 480
int port_mainmenu_touch(int down, int x, int y)
{
   MainMenu *k = &port_mainmenu;
   static int began = -1, was;
   if (k->screen == MM_TABS && k->tab == TAB_MIIVERSE && port_mv.screen == MV_DRAW) { if (!port_cfg("miitest")) port_ink_touch(down, x, y); was = down; began = k->touched = -1; return 1; }
   if (k->screen == MM_TABS && k->tab == TAB_MIIVERSE && port_mv.screen != MV_LIST) { began = k->touched = -1; was = down; return 1; } // no other page now
   if (k->screen != MM_TABS || !k->map) { began = k->touched = -1; was = down; return 0; }
   if (down) {
      int at = x >= 612 && y < 70 ? TABS : -1;
      if (y >= 80 && y < 462) { int c = (x - 13) / 207, r = (y - 80) / 198; if (x >= 13 && c < 4 && r < 2 && 4 * r + c < TABS) at = 4 * r + c; }
      if (at == TAB_ONLINE && k->level) at = -1;
      if (!was) began = at;
      k->touched = at >= 0 && at == began ? at : -1;
   } else if (was) {
      if (k->touched >= 0 && !k->ask) sTouch = k->touched + 1;
      began = k->touched = -1;
   }
   was = down;
   return 1;
}

int port_mainmenu_ask(int tab)
{
   if (!port_mainmenu.ready || port_sync || port_net) return 0;
   sAsk = tab + 1;
   sAskEnd = OSGetSystemTime() + (OSTime)OSSecondsToTicks(3);
   return 1;
}

// The buttons that were just pressed; 0 while the screen waits for all to be let go
static uint32_t pressed(void)
{
   uint32_t hold = port_mainmenu_held(), press = hold & ~sBefore;
   sBefore = hold;
   if (!sWait) return press;
   if (!hold) sWait = 0;
   return 0;
}

// Every frame of the title screen
void port_title_update(uint8_t *screen)
{
   port_title_update_game(screen);
   MainMenu *k = &port_mainmenu;
   int state = *(int *)(screen + 0x30);
   sTitle = OSGetSystemTime();
   if (state == 3 && !sStart) sStart = sTitle;
   k->hint = 0;
   if (state == 3) { k->map = k->level = 0; sOpen = 0; if (port_sync) port_sync_offline(); }
   if (state < 4 || state == 0x1D) { k->screen = MM_OFF; if (!port_net) port_net_look(0); } // "Press any button", or on its way out
   k->covered = port_page_open(); // a message of the game goes first
   static uint32_t own; // the page of "Press any button" itself: with another one, a message, it is up to the player
   uint32_t page = port_menus ? W(port_menus, 0x20) : 0;
   if (state != 3) own = 0; else if (!own) own = page;
   if (state == 3 && sOnline && page == own && !sPress) WHBLogPrintf("[menu] on to the room, page %08x", (unsigned)page);
   sPress = state == 3 && sOnline && page == own;
   sWaits = state == 3 && !sOnline && page == own && !port_net && !port_sync;
   if (!k->screen) return;
   if (port_lobby.screen) { // the online menu
      uint32_t tag = 0;
      int r = port_lobby_step(&tag);
      sBefore = port_mainmenu_held();
      sWait = 1;
      if (r > 0) { k->screen = MM_OFF; port_sync_online(tag); }
      return;
   }
   uint32_t press = pressed();
   if (k->covered) { sWait = 1; return; }
   if (k->screen == MM_MAIN && port_net_server() && !port_cfg("nolook")) { // friends can invite from here on
      port_friends_step();
      port_net_look(port_me.id != 0);
      int asked = port_invited;
      port_invite_step(asked && press & MM_PLUS, asked && press & MM_MINUS);
      if (port_lobby.screen) return;
   } else port_net_look(0);
   if (k->screen == MM_TABS) { tabs_keys(press); return; }
   if (sGoing) {
      if (!going()) return;
      if (k->choice == MM_TO_ONLINE) { k->pressed = 0; port_lobby_open(); return; }
      if (k->choice == MM_TO_AWARDS) { open_tabs(TAB_AWARDS); return; }
      if (k->choice == MM_TO_OPTIONS) { open_tabs(TAB_CONTROLS); return; }
      if (k->choice == MM_TO_CREDITS) { open_menu(MM_CREDITS); return; }
      if (k->choice == MM_TO_SHOP) { port_texts_load(); port_shop.files = 0; port_shop_open(); open_menu(MM_SHOP); return; }
      to_page(sPage.slots);
      if (state >= 7) port_title_fill_game(screen, 0); // the game did it when the page was not there yet
      return;
   }
   if (k->screen == MM_SHOP) { shop_keys(press); return; }
   if (k->screen == MM_CREDITS) {
      if (press & (MM_A | MM_B)) { sound(CHOSEN); open_menu(MM_MAIN); }
      return;
   }
   if (press & MM_A) { go(); return; }
   static int under = MM_TO_OPTIONS; // four tiles in a row; Credits is over the last
   int c = k->choice, to = c;
   if (c < MM_TILES) {
      if (press & MM_RIGHT) to = (c + 1) % MM_TILES;
      if (press & MM_LEFT) to = (c + MM_TILES - 1) % MM_TILES;
      if (press & (MM_UP | MM_DOWN)) { under = c; to = press & MM_UP ? MM_TO_SHOP : MM_TO_CREDITS; }
   } else if (press & (MM_LEFT | MM_RIGHT)) to = under;
   else if (press & MM_UP) to = c == MM_TO_SHOP ? MM_TO_CREDITS : under;
   else if (press & MM_DOWN) to = c == MM_TO_CREDITS ? MM_TO_SHOP : under;
   if (to != c) { k->choice = to; sound(MOVED); }
}

// Every frame of the world map: - opens the Dream menu. In place of the call that lets players join.
static uint8_t *sMapScreen;
__asm__(".section .text.port_map_join,\"ax\",@progbits\n.global port_map_join\n.type port_map_join,@function\n"
        "port_map_join: mr 4, 31\nb port_map_join_c\n.previous\n");
void port_map_join_c(void *handler, uint8_t *screen)
{
   sMap = OSGetSystemTime();
   sMapScreen = screen;
   port_map_join_game(handler);
}

static int pause_page(void) // the first page of the game's pause menu, there for a moment already
{
   static const uint32_t pages[] = {PAGE_PAUSE, 0xA0889DE8u, 0xF593188Fu}; // menupause, menuworldmap, menuhomemap
   static int seen;
   int there = 0;
   if (port_page_open()) for (int i = 0; i < 3; i++) there |= W(port_menus, 0x20) == pages[i];
   seen = there ? seen + 1 : 0;
   return seen > 8;
}

volatile int port_playing;
void port_mainmenu_frame(void)
{
   MainMenu *k = &port_mainmenu;
   port_playing = !k->screen && sTitle && game_manager && !W(game_manager, GM_PAUSED) && OSGetSystemTime() - sTitle > (OSTime)OSMillisecondsToTicks(500);
   port_ax_music(port_lobby.screen ? port_lobby.screen == LOBBY_ROOM && port_lobby.result ? MUSIC_PODIUM : MUSIC_ONLINE : k->screen == MM_TABS ? MUSIC_MENU : MUSIC_GAME);
   uint8_t *gm = game_manager;
   if (!gm || !k->ready) return;
   if (k->map) {
      k->hint = 0;
      if (!W(gm, GM_PAUSED)) { if (k->screen || sOpen) WHBLogPrintf("[menu] the pause has ended"); k->map = k->level = k->screen = k->ask = 0; sOpen = 0; return; }
      if (k->screen == MM_TABS) tabs_keys(pressed());
      return;
   }
   int map = OSGetSystemTime() - sMap < (OSTime)OSMillisecondsToTicks(100), there = (uint8_t *)W(gm, 0x14) == sMapScreen, paused = W(gm, GM_PAUSED) != 0;
   static OSTime looked;
   if (!port_sync && map && OSGetSystemTime() - looked > (OSTime)OSSecondsToTicks(3)) {
      looked = OSGetSystemTime();
      port_awards_map(gm);
   }
   static uint32_t before;
   uint32_t hold = port_mainmenu_held(), press = hold & ~before;
   before = hold;
   int page = pause_page(), hint = 0;
   if (OSGetSystemTime() - sTitle < (OSTime)OSMillisecondsToTicks(300)) return; // the title screen sees to it itself
   if (port_sync || port_net) { k->hint = sAsk = 0; return; }
   if (sAsk && OSGetSystemTime() > sAskEnd) sAsk = 0;
   if (paused) hint = page ? 2 : 0;
   else if (map && there && !port_page_open() && port_map_can_pause_game(sMapScreen)) hint = 1;
   k->hint = hint;
   static int plus;
   if (!sAsk) plus = 0;
   if (sAsk && !hint && !paused && !map && !plus) { plus = 1; port_press_plus(); } // in a level: the game's pause first
   if (!hint || !(press & MM_MINUS || sAsk)) return;
   int tab = sAsk ? sAsk - 1 : TAB_PROGRESS;
   sAsk = 0;
   if (hint == 1) {
      int who = 0;
      while (who < 3 && !(port_mainmenu_hold[who] & MM_MINUS)) who++;
      if (!(port_mainmenu_hold[who] & MM_MINUS)) who = (int)W(gm, 0x6C) >= 0 && W(gm, 0x6C) < 4 ? (int)W(gm, 0x6C) : 0; // from the GamePad's screen: the main player
      W(gm, GM_PAUSER) = (uint32_t)who;
   }
   k->map = 1;
   k->level = !there;
   k->hint = 0;
   open_tabs(tab);
   sBefore = hold;
   if (hint == 1) ((void (*)(void *, int))W(W(gm, 0), ENTER_PAUSE))(gm, 1);
   sound(CHOSEN);
   WHBLogPrintf("[menu] dream menu %s", there ? "on the map" : "in a level");
}
