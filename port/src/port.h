// Rayman Origins Wii U port - shared declarations.
#pragma once
#include <coreinit/thread.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// trampoline.S
void game_set_sda(void);
uint32_t game_call(void *fn, uint32_t a0, uint32_t a1, uint32_t a2);
uint32_t read_r2(void);
uint32_t read_r13(void);

// wii_os.c
void port_mem_init(void);
void port_register_boot_thread(OSThread *cafe);
int32_t stub_hit(const char *name, int32_t ret);
uint32_t trace_calls(void);
uint32_t trace_distinct(void);
void trace_report(void (*line)(const char *), uint32_t width);
void trace_summary(char *buf, size_t size, uint32_t nfirst, uint32_t nlast);

// wii_dvd.c
void port_dvd_init(void);
uint32_t port_dvd_files(void);
const char *port_dvd_file_name(uint32_t i);

// wii_vi.c
void port_vi_init(void);
uint32_t port_vi_retrace_count(void);

// wii_gx.c
void port_gx_retrace(void);
uint32_t port_gx_breakpoints(void);
uint32_t port_gx_copy_clear(void);
uint32_t port_gx_copy_disp(void);
int port_vi_black(void);

// screen.c
void port_screen_init(void);
void port_screen_draw(void);
void port_screen_free(void);
void port_render_start(void);
void port_shaders_prepare(void);
int gx_describe(char *buf, int size);
int port_cfg(const char *word);
// Where the game data lives: an installed title carries it in its own content
// ("fs:/vol/content": files/, mods/) and saves in its save area; started from the SD card
// (.rpx / .wuhb), everything is under sd:/rayman as before (main.c).
void port_nand_start(void);
void port_nand_store(void); // the game's saves, if there is something new
extern int port_installed;
extern volatile uint32_t port_board_tag; // the level the board at its end belongs to (sync.c, gx_hd.h)
int port_skins(void); // the extra characters are there (wii_dvd.c)
const char *port_data_root(void);  // ".../files" and ".../mods" below it
const char *port_save_root(void);  // NAND emulation root
#define PORT_LOG_COLS 240
int port_log_snapshot(char out[][PORT_LOG_COLS], int rows);
void port_log_udp_start(void);
void port_home_pressed(const char *who);
// Closing the game (main.c): threads that write to the SD card or the network stop by themselves and say so.
enum { CLOSE_LOG, CLOSE_TRACE, CLOSE_WATCH, CLOSE_COUNT };
extern volatile int port_closing;
extern volatile uint8_t port_closed[CLOSE_COUNT];
void port_ax_close(void);
uint32_t port_log_count(void);
struct GX2Surface;
int port_make_surface(struct GX2Surface *s, uint32_t w, uint32_t h);
void port_fill(struct GX2Surface *s, uint32_t rgba);
void port_text(struct GX2Surface *s, int x, int y, int scale, const char *str, uint32_t fg);
void port_upload(struct GX2Surface *s);
void port_blit(struct GX2Surface *src, struct GX2Surface *dst, int x, int y);

// controls.c: the player's settings, from the Controls page of the pause menus
enum { CONTROL_JUMP, CONTROL_BUTTONS, CONTROL_RUMBLE, CONTROL_PADPLAYER, CONTROL_LANGUAGE, CONTROL_PADSCREEN, CONTROL_MUSIC, CONTROLS }; // the music: 0 the game's own, or a song (music_tab.h)
extern int port_controls[CONTROLS]; // jump: 0 A and B, 1 A, 2 B; buttons: 1 Xbox places; rumble: 1 off; padplayer: who has the GamePad;
                                    // language: 0 not chosen, else 1 + the one of loc_hook.c; padscreen: 1 the GamePad has its own screen
void port_controls_load(void);
void port_controls_save(void);
void port_control_next(int setting, int by);
extern uint8_t *volatile port_menus; // the game's UIMenuManager
#define BUTTON_LANGUAGES 0x5755000Fu // the button that opens the Language page, and that page ("menuback")
#define PAGE_LANGUAGE 0x6045B9CAu
uint32_t port_controls_text(uint32_t id);
int port_page_open(void); // one of the game's own menu pages
enum { UI_MOVE, UI_OK = 3, UI_BACK, UI_SWITCH, UI_JOIN, UI_LEAVE, UI_WAVE, UI_START, UI_NO, UI_INVITED, UI_PARTY };
void port_ax_ui(int what); // sounds of the online menu (art/poses.py)
enum { MUSIC_GAME, MUSIC_MENU, MUSIC_ONLINE, MUSIC_PODIUM };
void port_ax_music(int where); // wii_ax.c: once a frame, where we are; the song chosen on the music page goes first
int port_ax_music_on(void);    // the song that plays now, 0: none of ours
double port_ax_music_time(void);
int port_pad_kind_of(void); // wii_kpad.c, the last one used: 0 Classic, 1 GamePad, 2 Pro, 3 Wii Remote, 4 with a Nunchuk
int port_save_flush(void); // have the console write an installed title's saves to its memory now
int port_in_menu(void);
// wii_kpad.c: which controller each player has
void port_player_next(int chan);
void port_rumble_changed(void);
int port_player_state(int chan);
void port_player_toggle(int chan);
int port_player_has(int chan);
void port_player_who(int chan, uint8_t *playing, uint32_t *who);
void port_press_plus(void);
// loc_hook.c: English, French, German, Spanish, Italian, Dutch
#define LANGUAGES 6
int port_language(void);
int port_language_set(int language);
void port_texts_load(void);
const uint16_t *port_text_of(uint32_t id); // in the language shown, NULL: not read (yet)
// padscreen.c: the GamePad's own screen
typedef struct {
   uint32_t tag, world;        // the level and its world (StringID)
   uint32_t name, worldName;   // their text numbers, 0: not in a level
   uint32_t starts, kings;     // how often a level began, and a Lum King was taken: to see changes
   int seconds, paused, lums, goal[3], total; // goal 0: none; total: all Electoons freed
   int slots;                  // places in the medallion, what each is for (0 and 3 a cage, 1 time, 2 Lums), the ones won
   uint8_t kind[8];
   uint32_t won, tooth;
   struct { uint8_t has, playing; uint32_t who; } players[4]; // port_player_has; the character (StringID)
} PadInfo;
void port_pad_info(PadInfo *out);
int port_pad_screen(void);
void port_pad_no_screen(void);
void port_pad_touch(int down, int x, int y);
void port_pad_tick(uint8_t *gm);
extern volatile int port_pad_down;
extern volatile int64_t port_pad_hint;
FILE *port_disc_open(const char *discPath); // wii_dvd.c
extern volatile int port_icon_kind; // loc_hook.c: whose picture stands for the Classic Controller: 1 GamePad, 2 Pro

// update.c
void port_update_start(void);
void port_sync_init(void);
extern uint8_t *volatile port_singletons;
const char *port_update_version(void); // "v1.2": there is a newer version than this one; else NULL

// watch.c
void port_watch_start(void);

// main.c
int port_stage(void);
const char *port_version(void);
OSThread *port_boot_thread(void);

// wii_os.c (shared helpers)
void *port_map_get(const void *key, uint32_t kind, uint32_t size, int *created);
int port_irq_enable_for_block(void);
void port_irq_restore_after_block(int was);
enum { PORT_MAP_RR_MUTEX = 16, PORT_MAP_RR_SEM, PORT_MAP_RR_THREAD };

// wii_rad.c
int port_rad_threads(OSThread **out, int max);

// wii_os.c (threads)
int port_game_threads(OSThread **out, int max);

// game_final.o
int rayman_main(int argc, char **argv);
extern char __game_text_start[], __game_text_end[];
extern void (*__game_ctors_start[])(void);
extern void (*__game_ctors_end[])(void);

// linker script
extern char _SDA_BASE_[], _SDA2_BASE_[];
