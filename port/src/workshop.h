// workshop.c: skins and standees from GameBanana, fetched by the player on the console itself. Each is one file (ws_skin.h),
// sd:/rayman/workshop/*.skin; the game finds the characters in them at its start.
#pragma once
#include <stdint.h>
#include <stdio.h>
#define WS_PACKS 24          // of all kinds
#define WS_CHARACTERS 20     // each takes up to 1 MB for its dances
#ifndef WS_KIND_SKIN
#define WS_KIND_SKIN 1
#define WS_KIND_BOARDS 2
#endif
#define WS_OWN 8             // HdFile.own of the first pack
typedef struct { char path[80]; uint32_t kind, key, fam, num, like, mod, download, inside; char name[64], maker[48], place[24]; int off, fresh; } WsMine; // fresh: only there after a restart; off: gone after it
extern WsMine port_ws_mine[WS_PACKS];
extern volatile int port_ws_count;
void port_ws_start(void);
// wii_dvd.c: the game's archives, with the characters in them
uint32_t port_ws_archive(int32_t entry, const char *path, FILE *f, uint32_t size); // how large it is now
int port_ws_reads(int32_t entry);
size_t port_ws_read(int32_t entry, FILE *f, uint8_t *to, uint32_t from, uint32_t len);
// lobby.c
uint8_t *port_ws_figures(const uint8_t *base, uint32_t size); // skins.bin, longer
uint32_t port_ws_key(int i); // of the i-th character
uint32_t port_ws_id(int i);  // and how the game knows it
int port_ws_find(uint32_t key);
int port_ws_characters(void);
// Who plays with which character when it is not online; the key of each, 0: the one of the game (sync.c puts it on)
extern uint32_t port_ws_player[4];
int port_ws_plays(uint32_t key);         // the player, or -1
void port_ws_play(uint32_t key, int by); // the next one: off, on, player 1, 2, 3, 4
int port_ws_on(uint32_t key);            // on: it has a bubble in the Snoring Tree and can be chosen online
void port_ws_wear(uint32_t key, int player);
void port_ws_play_none(int player);
// gx_hd.h: 32 bytes each, as HdFile. boards: the standees and not the rest
uint32_t port_ws_pictures(int boards, void *out, uint32_t room);
FILE *port_ws_file(uint32_t own);

// The screen (gx_workshop.h, mainmenu.c). The thread in ws_shop.h does the rest.
#define SHOP_MODS 400
#define SHOP_FILES 16
enum { SHOP_BEST, SHOP_SKINS, SHOP_BOARDS, SHOP_MINE, SHOP_TABS };
enum { SHOP_IDLE, SHOP_BUSY, SHOP_OK, SHOP_NO_NET, SHOP_FAILED };
enum { JOB_NONE, JOB_LOADING, JOB_BUILDING, JOB_DONE, JOB_NO_NET, JOB_DAMAGED, JOB_RAR, JOB_NOTHING, JOB_FULL, JOB_BIG, JOB_PARTS, JOB_CARD };
typedef struct { uint32_t id; uint16_t likes; uint8_t kind, spare; char name[64], maker[40], pic[40]; } ShopMod; // kind: WS_KIND_*, or 0
typedef struct { int count, rows[SHOP_MINE]; uint16_t row[SHOP_MINE][SHOP_MODS]; ShopMod mod[SHOP_MODS]; } ShopList;
typedef struct { uint32_t id, size; int rar; char name[72], md5[33]; } ShopFile;
typedef struct { uint32_t mod; volatile int state; int count; ShopFile file[SHOP_FILES]; } ShopFiles;
typedef struct {
   volatile int state;
   const ShopList *volatile list; // NULL: nothing yet
   int tab, row, spot, files;     // chosen; files: the files of a mod are open, spot: the one chosen
   volatile int job, made;        // JOB_*: of the last download; how many it gave
   volatile uint32_t jobFile, got, size;
   volatile int restart;          // something changes at the next start
} Shop;
extern Shop port_shop;
void port_shop_open(void);
int port_shop_rows(int tab);
const ShopMod *port_shop_mod(int tab, int row);    // NULL: on the page with what is on the card
const ShopFiles *port_shop_files(const ShopMod *m); // NULL: not there (yet)
int port_shop_have(uint32_t mod, uint32_t file); // on the card and not taken away; file 0: any of it
void port_shop_get(const ShopMod *m, const ShopFile *f);
void port_shop_toggle(int mine);            // take away, or put back
struct GX2Texture *port_shop_picture(const char *pic, int large, uint32_t frame);
