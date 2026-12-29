// Rayman Origins Wii U port - the Controls, Players and Language pages of the pause menus, and the one to
// switch players off.
//
// The button and the page are added to the game's own menu scenes by tools/menu_patch.py, their texts by
// tools/loc_patch.py. Here: what the buttons do, the settings and their file. wii_kpad.c applies them, loc_hook.c the language.
#include <coreinit/filesystem.h>
#include <coreinit/atomic.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <nn/save.h>
#include <whb/log.h>

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "mainmenu.h"
#include "port.h"
#include "music_tab.h"

#define NUM_PLAYERS 4
int port_controls[CONTROLS]; // see port.h

static const struct { const char *name; int choices; } sItems[CONTROLS] = {{"jump", 3}, {"buttons", 2}, {"rumble", 2}, {"padplayer", NUM_PLAYERS}, {"language", LANGUAGES + 1}, {"padscreen", 2}, {"music", SONGS + 1}};

// Next to the saves: sd:/rayman/save/nand/controls.txt, or in the installed title's save area.
static void settings_path(char *out, size_t size) { snprintf(out, size, "%s/controls.txt", port_save_root()); }

void port_controls_load(void)
{
   static int done;
   if (done) return;
   done = 1;
   char path[128], line[64], name[16];
   settings_path(path, sizeof(path));
   FILE *f = fopen(path, "r");
   while (f && fgets(line, sizeof(line), f)) {
      int v;
      if (sscanf(line, "%15[a-z] = %d", name, &v) != 2) continue;
      for (int i = 0; i < CONTROLS; i++)
         if (!strcmp(name, sItems[i].name) && v >= 0 && v < sItems[i].choices) port_controls[i] = v;
   }
   if (f) fclose(f);
   WHBLogPrintf("[controls] %s: jump %d, buttons %d, rumble %d, gamepad %d, language %d, own GamePad screen %d", f ? "settings read" : "no settings yet", port_controls[0], port_controls[1],
                port_controls[2], port_controls[3], port_controls[4], port_controls[5]);
}

// Have the console write an installed title's saves to its memory now.
int port_save_flush(void)
{
   static FSClient client __attribute__((aligned(32)));
   static FSCmdBlock block __attribute__((aligned(32)));
   static int ready;
   static volatile uint32_t busy; // several threads save something
   while (!OSCompareAndSwapAtomic(&busy, 0, 1)) OSSleepTicks(OSMillisecondsToTicks(1));
   int ok = 0;
   if (ready || FSAddClient(&client, FS_ERROR_FLAG_ALL) == FS_STATUS_OK) {
      ready = 1;
      FSInitCmdBlock(&block);
      ok = SAVEFlushQuota(&client, &block, 0xFF, FS_ERROR_FLAG_ALL) == FS_STATUS_OK; // 0xFF: "common"
   }
   OSSwapAtomic(&busy, 0);
   return ok;
}

void port_controls_save(void)
{
   char path[128];
   settings_path(path, sizeof(path));
   for (char *p = path + strlen("fs:/vol/"); *p; p++) { // existing folders just fail
      if (*p != '/') continue;
      *p = 0;
      mkdir(path, 0777);
      *p = '/';
   }
   FILE *f = fopen(path, "w");
   int ok = f != NULL;
   for (int i = 0; f && i < CONTROLS; i++) ok &= fprintf(f, "%s = %d\n", sItems[i].name, port_controls[i]) > 0;
   if (f) ok &= fclose(f) == 0;
   if (ok && port_installed) ok = port_save_flush();
   if (!ok) WHBLogPrintf("[controls] could not save %s", path);
}

// ---------------------------------------------------------------------------------------
// The game's menus. Both functions are called in place of a call of the game's (tools/game_patch.py).
// ---------------------------------------------------------------------------------------
#define STUB(name, word) \
   __asm__(".section .text." #name ",\"ax\",@progbits\n.global " #name "\n.type " #name ",@function\n" #name ": .long " word "\n.previous\n")

// UIMenuManager::showMenuPage shows or hides a page: World::setActive(page, show), with the menu manager in r26.
uint8_t *volatile port_menus;
__asm__(".section .text.port_menu_show,\"ax\",@progbits\n.global port_menu_show\n.type port_menu_show,@function\n"
        "port_menu_show: lis 12, port_menus@ha\nstw 26, port_menus@l(12)\nb port_menu_show_game\n.previous\n");
STUB(port_menu_show_game, "0xDEAD0004");
void port_menu_back_game(void *menus); // UIMenuManager::showPreviousMenu
STUB(port_menu_back_game, "0xDEAD0005");

// Is a menu open, as opposed to one of the pages the game draws over a level?
int port_page_open(void)
{
   static const uint32_t over[] = {0x8EEE0DA4, 0x2BDB9EB1, 0x2373FE07, 0x3F936298}; // contexticons, sequencetext, tutorial_menu, trcsavenotification
   uint8_t *m = port_menus;
   if (!m || !*(uint32_t *)(m + 0x24)) return 0;
   uint32_t page = *(uint32_t *)(m + 0x20);
   for (unsigned i = 0; i < sizeof(over) / sizeof(over[0]); i++)
      if (page == over[i]) return 0;
   return 1;
}

int port_in_menu(void) { return port_mainmenu.screen || port_page_open(); }
void port_menu_previous(void *menus); // mainmenu.c: showPreviousMenu, or the main menu

#define BUTTON_OPEN 0x57550000u
#define BUTTON_BACK 0x57550005u
#define BUTTON_PLAYERS 0x57550004u
#define BUTTON_PLAYER 0x57550006u // four
#define BUTTON_SWITCHES 0x5755000Au // the page to switch players on and off
#define BUTTON_SWITCH 0x5755000Bu // four
#define BUTTON_LANGUAGE 0x57550010u // six
#define TEXTS 9110u // 10 for each setting that has a button
#define TEXTS_PLAYER 9200u // 10 for each player: port_player_has
#define TEXTS_SWITCH 9240u // 10 for each player: port_player_state
#define TEXTS_LANGUAGE 9300u // the languages, 10 further as the one shown

// UIMenuManager::applyMenuItemAction tells the menu's listener which button was chosen.
void port_menu_item(void *listener, uint8_t *item)
{
   uint32_t id = *(uint32_t *)(item + 0xA0);
   if (id < BUTTON_OPEN || id >= BUTTON_LANGUAGE + LANGUAGES) {
      ((void (*)(void *, void *))(*(void ***)listener)[2])(listener, item);
      return;
   }
   if (id == BUTTON_OPEN || id == BUTTON_PLAYERS || id == BUTTON_SWITCHES || id == BUTTON_LANGUAGES) return; // the game opens the page itself
   if (id == BUTTON_BACK) { port_menu_previous(port_menus); return; }
   if (id >= BUTTON_LANGUAGE) {
      int l = (int)(id - BUTTON_LANGUAGE);
      if (port_controls[CONTROL_LANGUAGE] == l + 1 || !port_language_set(l)) return;
      port_controls[CONTROL_LANGUAGE] = l + 1;
      port_controls_save();
      return;
   }
   if (id >= BUTTON_SWITCH) { port_player_toggle((int)(id - BUTTON_SWITCH)); return; }
   if (id >= BUTTON_PLAYER) {
      int was = port_controls[CONTROL_PADPLAYER];
      port_player_next((int)(id - BUTTON_PLAYER));
      if (port_controls[CONTROL_PADPLAYER] != was) port_controls_save();
      return;
   }
   port_control_next((int)(id - BUTTON_OPEN) - 1, 1);
}

void port_control_next(int k, int by) // also of the Dream menu
{
   port_controls[k] = (port_controls[k] + by + sItems[k].choices) % sItems[k].choices;
   WHBLogPrintf("[controls] %s: %d", sItems[k].name, port_controls[k]);
   if (k == CONTROL_RUMBLE) port_rumble_changed();
   port_controls_save();
}

// The game's menu sounds are a table (uimenusoundplayer.act): the page, what happened (another button chosen, A pressed,
// back, closed) and the button give the sound. It has no rows for the buttons and pages added here, and "menustart" has
// one with another sound. So ask for the rows of the game's own: "Restart level" of the pause page for a button,
// "No" of the page behind that for Back, and that page for everything else.
int port_menu_sound_game(const void *table, const uint32_t *page, const uint32_t *what, const uint32_t *item, uint32_t *sound); // UIMenuSoundComponent_Template::getDataFromMenuActionSelection
STUB(port_menu_sound_game, "0xDEAD000B");

int port_menu_sound(const void *table, const uint32_t *page, const uint32_t *what, const uint32_t *item, uint32_t *sound)
{
   static const uint32_t pause = 0xE58A9C0Du, restart = 0xCC4F1CA9u; // menupause, menuconfirmationrestart
   static const uint32_t pressed = 0x0B12DD20u, item_restart = 0xAF4C2EBFu, item_no = 0x354136D7u;
   static const uint32_t pages[] = {0xA1445F38u, 0xEAE72C15u, 0xEE4A1E30u, 0x6045B9CAu}; // menuplay, menumain, menustart, menuback
   int button = *item >= BUTTON_OPEN && *item < BUTTON_LANGUAGE + LANGUAGES;
   if (*what == pressed && button && *item != BUTTON_BACK) return port_menu_sound_game(table, &pause, what, &item_restart, sound);
   for (unsigned i = 0; i < sizeof(pages) / sizeof(pages[0]); i++)
      if (*page == pages[i]) return port_menu_sound_game(table, &restart, what, *item == BUTTON_BACK ? &item_no : item, sound);
   return port_menu_sound_game(table, page, what, item, sound);
}

// The text to show for the number a button asks for; others stay as they are.
uint32_t port_controls_text(uint32_t id)
{
   if (id >= TEXTS_PLAYER && id < TEXTS_PLAYER + 10 * NUM_PLAYERS) {
      uint32_t p = (id - TEXTS_PLAYER) / 10;
      return TEXTS_PLAYER + 10 * p + (uint32_t)port_player_has((int)p);
   }
   if (id >= TEXTS_SWITCH && id < TEXTS_SWITCH + 10 * NUM_PLAYERS) {
      uint32_t p = (id - TEXTS_SWITCH) / 10;
      return TEXTS_SWITCH + 10 * p + (uint32_t)port_player_state((int)p);
   }
   if (id >= TEXTS_LANGUAGE && id < TEXTS_LANGUAGE + LANGUAGES) return id + (id - TEXTS_LANGUAGE == (uint32_t)port_language() ? 10 : 0);
   if (id < TEXTS || id >= TEXTS + 10 * CONTROL_PADPLAYER) return id;
   uint32_t k = (id - TEXTS) / 10;
   return TEXTS + 10 * k + (uint32_t)port_controls[k];
}

// UIMenuItemText::Update hands its text number (item in r31, number to r30) to the text box every frame, which gets
// the text again when the number is another one. In place of that load: so a page always shows how things are now.
__asm__(".section .text.port_item_text,\"ax\",@progbits\n.global port_item_text\n.type port_item_text,@function\n"
        "port_item_text: stwu 1, -16(1)\nmflr 0\nstw 0, 20(1)\nlwz 3, 0x4C(31)\nbl port_controls_text\nmr 30, 3\n"
        "lwz 0, 20(1)\nmtlr 0\naddi 1, 1, 16\nblr\n.previous\n");
