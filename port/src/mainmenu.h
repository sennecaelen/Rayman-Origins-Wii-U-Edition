// mainmenu.c: the menu after the title screen, and the Dream menu: tabs, also with - on the world map and in the pause menu
#pragma once
#include <stdint.h>
enum { MM_OFF, MM_MAIN, MM_CREDITS, MM_TABS, MM_SHOP };
enum { MM_PLAY, MM_TO_ONLINE, MM_TO_AWARDS, MM_TO_OPTIONS, MM_TO_CREDITS, MM_TO_SHOP, MM_TILES = MM_TO_CREDITS };
enum { TAB_PROGRESS, TAB_AWARDS, TAB_MUSIC, TAB_MIIVERSE, TAB_PLAYERS, TAB_CONTROLS, TAB_LANGUAGE, TAB_ONLINE, TABS }; // progress and online not from the title screen
enum { MM_A = 1, MM_B = 2, MM_UP = 4, MM_DOWN = 8, MM_L = 16, MM_LEFT = 32, MM_RIGHT = 64, MM_R = 128, MM_MINUS = 256, MM_PLUS = 512 };
typedef struct {
   volatile int screen;  // MM_*
   volatile int choice, pressed, covered; // covered: a message of the game is over it
   volatile int tab, award; // the page of the Dream menu; chosen in the list of achievements
   volatile int row, rows, side; // chosen on the pages with settings; side: of a player, 0 the controller, 1 on or off
   volatile int map;     // opened while playing: on the world map, or in a level
   volatile int level;   // in a level
   volatile int touched; // the tile under a finger on the GamePad, TABS: back to the game, -1: none
   volatile int ask;     // on the map: "to the title screen, for online?"
   volatile int ready;   // the render thread has its picture
   volatile int hint;    // - opens the Dream menu: 1 on the world map, 2 in the pause menu of a level
   volatile int world, list, spot; // progress: the world chosen, whether its levels are shown, and the level chosen
   const uint8_t *volatile art; // Rayman, standing (the first character of lobby.bin); stays
} MainMenu;
extern MainMenu port_mainmenu;
extern volatile uint32_t port_mainmenu_hold[4];
uint32_t port_mainmenu_test(void); // buttons of a Classic Controller
int port_title_waits(void); // "Press any button" is there: whoever does becomes player 1 (wii_kpad.c)
uint32_t port_mainmenu_held(void); // of all players together
int port_mainmenu_grabs(void);     // the game gets no buttons now
void port_mainmenu_frame(void);    // once a frame, everywhere
void port_mainmenu_sound(int chosen);
int port_mainmenu_touch(int down, int x, int y); // on the GamePad, 854 x 480; whether it was for the Dream menu
int port_mainmenu_ask(int tab);                  // open it at this page, from the GamePad's own screen; 0: not now
// awards.c
#define WORLDS 5
#define WORLD_LEVELS 16
#define LEVELS_MOST 64
enum { WANT_CAGE, WANT_TIME, WANT_LUMS, WANT_BOSS }; // what an Electoon is for
typedef struct {
   uint32_t name;
   uint8_t open, slots, kind[8], have; // have: a bit for each Electoon
   uint8_t cup, most, tooth;                    // the trophy, the medal for the most Lums; tooth: 1 to get, 2 there
   uint16_t goal[3], time[2], lums, best;       // Lums for two Electoons and the medal, seconds for one and the trophy; the best so far
} LevelState;
extern LevelState port_level_state[LEVELS_MOST]; // as net_levels.h
typedef struct { int percent, electoons, allElectoons, medals, allMedals, cups, teeth; struct { uint32_t name; int have, all, open, levels; uint8_t level[WORLD_LEVELS]; } world[WORLDS]; } Progress; // of the file being played
extern Progress port_progress;
void port_award_progress(uint8_t *gm);
#define AWARDS 36
typedef struct { uint8_t done; uint32_t now, goal; uint16_t year; uint8_t month, day; } AwardState; // goal 0: no counting
void port_award_state(int i, AwardState *out);
int port_awards_done(void);
void port_awards_load(void);
void port_awards_frame(void);
extern volatile int port_award_notice;   // the achievement being announced + 1
extern volatile int64_t port_award_from; // since when
void port_award_lum(int king);
void port_award_restart(void); // a level begins (again)
void port_awards_map(uint8_t *gm);
