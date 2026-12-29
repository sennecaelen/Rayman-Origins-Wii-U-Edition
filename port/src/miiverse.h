// miiverse.c: the community of the game on Protaverse (Protarium's Miiverse). gx_miiverse.h draws it, mainmenu.c has its keys.
#pragma once
#include <stdint.h>
#include <gx2/texture.h>
#define MV_POSTS 20
#define MV_LETTERS 100 // of a post, as on the real one
enum { MV_LIST, MV_TYPE, MV_ASK, MV_SEND, MV_DRAW }; // the list, the keyboard, what is about to be posted, on its way, drawing
#define MV_FIRST 2 // rows before the posts: write, draw
enum { MV_IDLE, MV_BUSY, MV_OK, MV_NO_NET, MV_NO_ACCOUNT, MV_NOT_SET_UP, MV_TOO_MANY, MV_FAILED };
typedef struct {
   char id[40], shot[256];
   uint16_t name[24], body[260];
   int own; // this player's: Miiverse takes no Yeah for it
   int yeahs, replies, yeah, picture; // yeah: this player gave one; picture: 1 a drawing, 2 a screenshot
   int at, size;                      // the drawing, in the answer of the server
} MvPost;
typedef struct { int count; MvPost post[MV_POSTS]; } MvFeed;
typedef struct {
   volatile int screen;          // MV_LIST ..
   volatile int state, code;     // of the list: MV_IDLE .., and what the server said
   volatile int sent;            // of the last post
   volatile int64_t sentAt;
   volatile int typed;           // the keyboard is done: 1 OK, -1 not
   int withShot, drawn;          // drawn: the post is a drawing, no text
   uint16_t text[MV_LETTERS + 1];
   const MvFeed *volatile feed;  // NULL: nothing yet
} Miiverse;
extern Miiverse port_mv;
void port_mv_open(void);         // the page is there: (again) the newest posts
void port_mv_yeah(int i);
void port_mv_post(void);         // port_mv.text
GX2Texture *port_mv_picture(const MvPost *p, uint32_t frame); // NULL: not there (yet)
int port_mv_failed(const MvPost *p); // its picture cannot be shown
int port_mv_keys(uint32_t press); // 1: they were for this page
// The drawing: 320 x 120, 1 is ink. In points of the GamePad's 854 x 480 it is 2.5 times as large.
#define INK_W 320
#define INK_H 120
#define INK_X 27
#define INK_Y 15
enum { TOOL_FINE, TOOL_PEN, TOOL_THICK, TOOL_RUBBER, TOOL_UNDO, TOOL_CLEAR, TOOL_DONE, TOOL_BACK };
extern uint8_t port_ink[INK_H][INK_W];
extern volatile uint32_t port_ink_turn;   // goes up with every change
extern volatile int port_ink_tool, port_ink_under, port_ink_said; // the pen; what is under the stylus + 1; TOOL_DONE or TOOL_BACK + 1
int port_ink_any(void);
void port_ink_touch(int down, int x, int y);
void port_ink_test(void);
// gx_miiverse.h: the last picture of the game before the menu, as rows of RGBA
const uint8_t *port_shot(int *wide, int *high, int *pitch);
extern volatile int port_playing; // mainmenu.c: the game goes on, no menu over it
