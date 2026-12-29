// The online menu, behind the title screen (gx_online.h draws it, and gx_lobby.h the screen with the levels). A step each
// frame, on the game's thread. Who made the room picks the level; each player picks a character; when all are ready the
// maker's console says so, and all load the level.
#include <coreinit/memdefaultheap.h>
#include <coreinit/time.h>
#include <coreinit/thread.h>
#include <stdio.h>
#include <string.h>
#include <whb/log.h>
#include "lobby.h"
#include "mainmenu.h"
#include "net.h"
#include "net_levels.h"
#include "workshop.h"
#include "port.h"

const uint32_t kCharacters[CHARACTERS] = {0xB223CCE9u, 0x25470236u, 0xE4C24A87u, 0x33DA5C7Au, 0x3222498Eu, 0xDD4A3107u, 0x91E347D6u, 0xED913B65u,
                                          0xC935346Du, 0xBF748AC5u, 0x4C48ED29u, 0x3CC3E54Du, 0x8783D7D0u};
int port_extras, port_extras_shared;
const uint8_t *port_extra;
static int sMost = CHARACTERS; // of these can be chosen: those that all in the room have
uint32_t port_character_id(int who) { return who < CHARACTERS ? kCharacters[who] : ((const Extra *)(port_extra + 8))[who - CHARACTERS].id; }
int port_character_like(int who) { return who < CHARACTERS ? who : who - CHARACTERS < port_extras ? (int)((const Extra *)(port_extra + 8))[who - CHARACTERS].like : 0; }
Lobby port_lobby = {.code = "AAAA", .kind = ROOM_FRIENDS, .size = 4, .names = 1};
Result port_result;

enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, OK = 16, BACK = 32, NEXT = 64, PREV = 128, MORE = 256, LESS = 512 };

static uint32_t held(void)
{
   uint32_t m = port_mainmenu_held(), h = 0; // wii_kpad.c: of all controllers
   if (m & MM_UP) h |= UP;
   if (m & MM_DOWN) h |= DOWN;
   if (m & MM_LEFT) h |= LEFT;
   if (m & MM_RIGHT) h |= RIGHT;
   if (m & MM_A) h |= OK;
   if (m & MM_B) h |= BACK;
   if (m & MM_L) h |= PREV;
   if (m & MM_R) h |= NEXT;
   if (m & MM_PLUS) h |= port_pad_kind_of() == 3 ? NEXT : MORE; // a Wii Remote has no L and R
   if (m & MM_MINUS) h |= port_pad_kind_of() == 3 ? PREV : LESS;
   return h;
}

// "lobbytest" in port.cfg: the buttons from sd:/rayman/lobby_keys.txt, one letter every half second
static uint32_t test_keys(void)
{
   static char keys[400];
   static int have = -1;
   static OSTime from;
   if (have < 0) {
      have = 0;
      FILE *f = port_cfg("lobbytest") ? fopen("fs:/vol/external01/rayman/lobby_keys.txt", "r") : NULL;
      if (f) { have = fgets(keys, sizeof(keys), f) != NULL; fclose(f); }
      from = OSGetSystemTime();
   }
   static int was;
   if (!port_lobby.shown) from = OSGetSystemTime();
   if (was && !port_lobby.shown && port_cfg("backtest")) strcpy(keys, "............B......B......B......B"); // the second time: out of it again
   was = port_lobby.shown;
   if (!have) return 0;
   uint32_t ms = (uint32_t)OSTicksToMilliseconds(OSGetSystemTime() - from), i = ms / 500;
   if (i >= strcspn(keys, "\r\n") || ms % 500 > 250) return 0;
   switch (keys[i]) {
   case 'U': return UP;
   case 'D': return DOWN;
   case 'L': return LEFT;
   case 'R': return RIGHT;
   case 'A': return OK;
   case 'B': return BACK;
   case '>': return NEXT;
   case '<': return PREV;
   case '+': return MORE;
   case '-': return LESS;
   }
   return 0;
}

static uint32_t pressed(void) // once a frame; a direction repeats while it is held
{
   static uint32_t before;
   static int since;
   uint32_t h = held() | test_keys(), p = h & ~before;
   since = h && h == before ? since + 1 : 0;
   if (since > 24 && since % 5 == 0) p |= h & (UP | DOWN | LEFT | RIGHT | NEXT | PREV);
   before = h;
   return p;
}

static const char kLetters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // not I, O, 0 and 1, which look like others

static void new_code(char *code)
{
   uint32_t r = (uint32_t)OSGetTime() * 2654435761u;
   for (int i = 0; i < 4; i++) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; code[i] = kLetters[r >> 8 & 31]; }
   code[4] = 0;
   if (port_cfg("lobbytest")) strcpy(code, "AAAA");
}

int port_pad_kind_of(void); // padscreen.c
static int step(int v, int by, int n) { return (v + by + n) % n; }

static void leave(Lobby *l, int say)
{
   port_net_leave();
   l->screen = say == SAY_NO_ROOM && port_cfg("lobbytest") ? LOBBY_CODE : LOBBY_START; // a test tries again
   l->say = say;
}

void port_ax_poses_load(void); // wii_ax.c
void port_ax_pose(int player, int who);

static void art_read(Lobby *l) // the characters
{
   char path[200];
   snprintf(path, sizeof(path), "%s/mods/hd/lobby.bin", port_data_root());
   FILE *f = fopen(path, "rb");
   if (!f) { WHBLogPrintf("[lobby] no lobby.bin: heads instead of characters"); return; }
   fseek(f, 0, SEEK_END);
   uint32_t size = (uint32_t)ftell(f);
   fseek(f, 0, SEEK_SET);
   uint8_t *p = MEMAllocFromDefaultHeapEx((size + 63) & ~63u, 64);
   if (p && fread(p, 1, size, f) == size) { __sync_synchronize(); l->art = p; }
   else if (p) MEMFreeToDefaultHeap(p);
   fclose(f);
}

static uint8_t *whole(const char *name, uint32_t *size)
{
   char path[200];
   snprintf(path, sizeof(path), "%s/%s", port_data_root(), name);
   FILE *f = fopen(path, "rb");
   if (!f) return NULL;
   fseek(f, 0, SEEK_END);
   *size = (uint32_t)ftell(f);
   fseek(f, 0, SEEK_SET);
   uint8_t *p = MEMAllocFromDefaultHeapEx((*size + 63) & ~63u, 64);
   if (p && fread(p, 1, *size, f) != *size) { MEMFreeToDefaultHeap(p); p = NULL; }
   fclose(f);
   return p;
}
static void extras_read(void) // stays: the names of the characters are needed in the game too
{
   static int done;
   if (done++) return;
   uint32_t size = 0;
   uint8_t *p = port_skins() ? whole("skins/skins.bin", &size) : NULL;
   if (!p && !port_ws_characters()) return;
   if (p) {
      uint32_t n = size > 8 && !memcmp(p, "RSK1", 4) ? *(const uint32_t *)(p + 4) : 0;
      const Extra *e = (const Extra *)(p + 8);
      int ok = n && n <= EXTRAS && size > 8 + n * sizeof(Extra);
      for (uint32_t i = 0; ok && i < n; i++) ok = e[i].like < CHARACTERS && e[i].at < size && e[i].size <= size - e[i].at;
      if (!ok) { MEMFreeToDefaultHeap(p); p = NULL; }
      else port_extras_shared = (int)n;
   }
   if (port_ws_characters()) { // and those of the workshop, behind them
      uint8_t *q = port_ws_figures(p, size);
      if (q) { if (p) MEMFreeToDefaultHeap(p); p = q; }
      else WHBLogPrintf("[lobby] no memory for the characters of the workshop");
   }
   if (!p) return;
   port_extra = p;
   __sync_synchronize();
   port_extras = (int)*(const uint32_t *)(p + 4);
   WHBLogPrintf("[lobby] %d extra characters", port_extras);
}

static int sMaking, sTries, sKeep, sAgain; // sAgain: back in the room of the level before
static int sPlace;           // my place in the room before
static uint32_t sInviteTo;   // this friend, once there is a room
static uint8_t sEmote;       // the one sent last: its number in the upper half
static uint8_t sEmoteSeen[PLAYERS];
static OSTime sAsked, sPosed;

// The last ones played with, to add as a friend
NetPerson port_played[PLAYED];
static void played_file(char *path, int size) { snprintf(path, (size_t)size, "%s/online_played.bin", port_data_root()); }
static void played_load(void)
{
   static int done;
   char path[200];
   if (done++) return;
   played_file(path, sizeof(path));
   FILE *f = fopen(path, "rb");
   if (!f) return;
   if (fread(port_played, sizeof(NetPerson), PLAYED, f) != PLAYED) memset(port_played, 0, sizeof(port_played));
   for (int i = 0; i < PLAYED; i++) port_played[i].name[NAME - 1] = 0;
   fclose(f);
}
int port_share;
static void share_file(char *path, int size) { snprintf(path, (size_t)size, "%s/online_share.bin", port_data_root()); }
int port_share_load(void)
{
   static int done;
   char path[200];
   if (done++) return port_share;
   share_file(path, sizeof(path));
   FILE *f = fopen(path, "rb");
   int c = f ? fgetc(f) : 0;
   if (f) fclose(f);
   return port_share = c == 1 || c == 2 ? c : 0;
}
static void share_set(int v)
{
   char path[200];
   port_share = v;
   share_file(path, sizeof(path));
   FILE *f = fopen(path, "wb");
   if (f) { fputc(v, f); fclose(f); }
}
static void played_add(const Result *r)
{
   int any = 0;
   played_load();
   for (int i = r->players - 1; i >= 0; i--) {
      if (i == r->me || !r->is[i].id) continue;
      int at = 0;
      while (at < PLAYED - 1 && port_played[at].id != r->is[i].id) at++;
      memmove(port_played + 1, port_played, (size_t)at * sizeof(NetPerson));
      port_played[0] = r->is[i];
      any = 1;
   }
   if (!any) return;
   char path[200];
   played_file(path, sizeof(path));
   FILE *f = fopen(path, "wb");
   if (!f) return;
   fwrite(port_played, sizeof(NetPerson), PLAYED, f);
   fclose(f);
}

const NetSeen *port_friend_seen(uint32_t id)
{
   const NetLook *l = port_net_looked();
   for (int i = 0; l && i < l->friends; i++) if (l->seen[i].id == id) return &l->seen[i];
   return NULL;
}
static int friend_rank(const Friend *f)
{
   const NetSeen *s = port_friend_seen(f->id);
   return s ? s->code[0] ? 0 : s->state == 1 ? 1 : 2 : f->online ? 3 : 4;
}
int port_friend_rows(uint8_t order[FRIENDS]) // who is online first
{
   int n = port_friend_count, k = 0;
   for (int r = 0; r < 5; r++) for (int i = 0; i < n; i++) if (friend_rank(&port_friends[i]) == r) order[k++] = (uint8_t)i;
   return k;
}

// An invitation: shown on the title screen's menus too
volatile int port_invited;
NetPerson port_invited_by;
static char sInvited[7], sInvitedBefore[7];
static uint32_t sInvitedFrom;
static OSTime sInvitedAt;
static void join(const char *code);
void port_invite_step(int plus, int minus)
{
   const NetLook *l = port_net_looked();
   int in = port_lobby.screen == LOBBY_ROOM;
   if (l && l->from.id && port_friend_is(l->from.id) && !in && (strcmp(l->code, sInvitedBefore) || l->from.id != sInvitedFrom || OSGetSystemTime() - sInvitedAt > (OSTime)OSSecondsToTicks(70))) {
      strcpy(sInvited, l->code);
      strcpy(sInvitedBefore, l->code);
      sInvitedFrom = l->from.id;
      sInvitedAt = OSGetSystemTime();
      port_invited_by = l->from;
      port_invited = 1;
      port_ax_ui(UI_INVITED);
      WHBLogPrintf("[lobby] invited to a room");
   }
   if (!port_invited) return;
   if (in || minus) { port_invited = 0; return; }
   if (OSGetSystemTime() - sInvitedAt > (OSTime)OSSecondsToTicks(30)) { // not seen: the next one counts, for the same room too
      port_invited = 0;
      sInvitedBefore[0] = 0;
      return;
   }
   if (!plus) return;
   port_invited = 0;
   port_ax_ui(UI_OK);
   if (!port_lobby.screen) port_lobby_open();
   join(sInvited);
}

void port_lobby_keep(void)
{
   sKeep = port_net && port_net_state == NET_PLAYING; // not when the others have left
   if (port_result.finished) played_add(&port_result);
}

void port_lobby_open(void)
{
   Lobby *l = &port_lobby;
   if (l->screen) return;
   l->say = port_net_server() ? SAY_NOTHING : SAY_NO_SERVER;
   l->side = l->rank = l->by = 0;
   port_share_load();
   l->choice = l->shown = l->map = l->list = l->spot = l->invite = l->starting = l->result = l->added = 0;
   if (!port_share) l->side = l->list = 1; // the first time: that your name is on the leaderboard, and how to hide it
   memset(l->player, 0, sizeof(l->player));
   l->count = 0;
   sMaking = sTries = 0;
   sPosed = 0;
   sInviteTo = 0;
   port_friend_asked = 0;
   port_texts_load();
   played_load();
   extras_read();
   if (!l->art) art_read(l);
   port_ax_poses_load();
   port_friends_open();
   port_net_look(1);
   l->screen = LOBBY_START;
   sAgain = sKeep;
   sKeep = 0;
   if (port_cfg("podiumtest")) { // only the podium, with made-up results
      static const NetPerson p[PLAYERS] = {{1, u"RayFan"}, {1000, u"BluBuddy"}, {1001, u"TeenyTom"}, {5, u"MoskiMax"}};
      port_result = (Result){port_cfg("drie") ? 3 : port_cfg("twee") ? 2 : 4, 1, 0, 2, {0, 1, 3, 5}, {214, 187, 96, 41}, {12, 19, 8, 3}, {4, 2, 7, 1}, {p[0], p[1], p[2], p[3]}};
      l->screen = LOBBY_ROOM;
      l->host = l->result = 1;
      return;
   }
   if (sAgain) { // each on the place of before; who chooses the level begins with the next one
      l->say = SAY_CONNECTING;
      l->screen = LOBBY_ROOM;
      l->result = port_result.finished;
      if (l->host && l->result && l->level < LEVELS - 1) l->level++;
      port_net_join(l->code, (NetWish){(uint8_t)l->size, (uint8_t)l->kind, 0, 1, (uint8_t)sPlace, (uint8_t)l->level});
      sAsked = OSGetSystemTime();
   }
   WHBLogPrintf("[lobby] open%s", sAgain ? ", the same room" : "");
}

static void shut(Lobby *l)
{
   port_net_leave();
   l->screen = LOBBY_OFF;
   WHBLogPrintf("[lobby] closed");
}

static void enter(Lobby *l) // a room, made or joined
{
   memset(l->player, 0, sizeof(l->player));
   l->count = l->map = l->invite = l->starting = l->result = 0;
   l->me = l->host = 0;
   sAgain = 0;
   sPosed = 0;
   sAsked = OSGetSystemTime();
   l->say = SAY_CONNECTING;
   l->screen = LOBBY_ROOM;
}
static void make(void)
{
   Lobby *l = &port_lobby;
   sMaking = 1;
   sTries = 0;
   new_code(l->code);
   port_net_join(l->code, (NetWish){(uint8_t)l->size, (uint8_t)l->kind, 1, 0, 0xFF, (uint8_t)l->level});
   enter(l);
}
static void join(const char *code)
{
   Lobby *l = &port_lobby;
   sMaking = 0;
   if (code != l->code) snprintf(l->code, sizeof(l->code), "%s", code);
   if (port_net) port_net_leave();
   port_net_join(l->code, (NetWish){2, ROOM_CODE, 0, 0, 0xFF, 0});
   enter(l);
}

// What can be done with a friend: 0 nothing, 1 join, 2 invite
static int friend_does(const Friend *f)
{
   const NetSeen *s = port_friend_seen(f->id);
   return !s ? 0 : s->state == 1 ? 2 : s->code[0] ? 1 : 0;
}

static void start_step(Lobby *l, uint32_t p)
{
   uint8_t order[FRIENDS];
   int n = port_friend_rows(order);
   if (p & NEXT && port_share) { l->side = !l->side; l->list = l->side; l->spot = 0; port_ax_ui(UI_MOVE); return; } // the friends or the leaderboard
   if (l->list && l->side) {
      if (!port_share) {
         if (p & (OK | BACK | LESS | PREV)) { share_set(p & (LESS | PREV) ? 2 : 1); l->side = l->list = 0; port_ax_ui(UI_OK); }
         return;
      }
      if (p & (LESS | PREV)) share_set(port_share == 1 ? 2 : 1);
      if (p & BACK || (p & LEFT && !l->by)) { l->list = 0; return; }
      if (p & LEFT) l->by--;
      if (p & RIGHT && l->by < 2) l->by++;
      if (p & DOWN) l->rank = step(l->rank, 1, LEVELS + 1);
      if (p & UP) l->rank = step(l->rank, -1, LEVELS + 1);
      return;
   }
   if (l->list) {
      if (l->spot >= n) l->spot = n ? n - 1 : 0;
      if (!n || p & (BACK | LEFT)) { l->list = 0; return; }
      if (p & DOWN) l->spot = step(l->spot, 1, n);
      if (p & UP) l->spot = step(l->spot, -1, n);
      if (!(p & OK)) return;
      const Friend *f = &port_friends[order[l->spot]];
      int does = friend_does(f);
      if (does == 1) join(port_friend_seen(f->id)->code);
      if (does == 2) { sInviteTo = f->id; if (l->kind == ROOM_CODE) l->kind = ROOM_FRIENDS; make(); }
      return;
   }
   if (p & DOWN) l->choice = step(l->choice, 1, 4);
   if (p & UP) l->choice = step(l->choice, -1, 4);
   if (p & RIGHT && (n || l->side)) { l->list = 1; l->spot = 0; return; }
   if (p & BACK) { shut(l); return; }
   if (!(p & OK)) return;
   if (!port_net_server()) { l->say = SAY_NO_SERVER; return; }
   l->say = SAY_NOTHING;
   l->spot = l->place = 0;
   l->screen = l->choice == 0 ? LOBBY_MAKE : l->choice == 1 ? LOBBY_ROOMS : l->choice == 2 ? LOBBY_CODE : LOBBY_PLAYED;
   if (l->screen == LOBBY_ROOMS) port_net_look_now();
   if (l->screen == LOBBY_MAKE) l->spot = 3;
   port_friend_asked = 0;
}

static void make_step(Lobby *l, uint32_t p)
{
   if (p & BACK) { l->screen = LOBBY_START; return; }
   if (p & DOWN) l->spot = step(l->spot, 1, 4);
   if (p & UP) l->spot = step(l->spot, -1, 4);
   if (l->spot == 3) { if (p & OK) make(); return; }
   int by = p & (RIGHT | OK) ? 1 : p & LEFT ? -1 : 0;
   if (!by) return;
   if (l->spot == 0) l->kind = step(l->kind, -by, 3); // from the left: everyone, friends, with the code
   if (l->spot == 1) l->size = 2 + step(l->size - 2, by, 3);
   if (l->spot == 2) l->names = !l->names;
}

static void code_step(Lobby *l, uint32_t p)
{
   const char *at = strchr(kLetters, l->code[l->place]);
   int i = at ? (int)(at - kLetters) : 0;
   if (p & UP) i = step(i, 1, 32);
   if (p & DOWN) i = step(i, -1, 32);
   l->code[l->place] = kLetters[i];
   l->code[4] = 0;
   if (p & LEFT && l->place) l->place--;
   if (p & RIGHT && l->place < 3) l->place++;
   if (p & BACK) { l->screen = LOBBY_START; l->say = SAY_NOTHING; return; }
   if (!(p & OK)) return;
   if (l->place < 3) { l->place++; return; }
   join(l->code);
}

static int in_order(int place) // the number of who has this place, -1: nobody
{
   for (int i = 0; i < port_lobby.count; i++) if (port_lobby.player[i].place == place) return i;
   return -1;
}
static int taken(int who) // by someone else
{
   const Lobby *l = &port_lobby;
   for (int i = 0; i < l->count; i++) if (i != l->me && l->player[i].who == who) return 1;
   return 0;
}

// The characters of the workshop are behind those that every console has. Someone without this one sees another in its place,
// which is taken then: no two players can be the same character.
static int sWire;
static int shop_first(void) { return CHARACTERS + port_extras_shared; }
static int is_shop(int who) { return who >= shop_first() && who < CHARACTERS + port_extras; }
static int wire_taken(int wire)
{
   const Lobby *l = &port_lobby;
   for (int i = 0; i < l->count; i++) if (i != l->me && l->player[i].wire == wire) return 1;
   return 0;
}
static int wire_for(int who) // -1: this character cannot be chosen now
{
   if (!is_shop(who)) return who < sMost && !wire_taken(who) ? who : -1;
   if (taken(who) || !port_ws_on(port_ws_key(who - shop_first()))) return -1;
   static const uint8_t family[CHARACTERS] = {0, 1, 2, 2, 0, 0, 1, 1, 2, 2, 2, 2, 2}; // Rayman, Globox, a teensy
   int like = port_character_like(who), cross = port_cfg("dwarstest"); // "dwarstest": of another kind, for a test
   for (int kind = 0; kind < 2; kind++) for (int i = 0; i < CHARACTERS; i++) {
      int c = (like + i) % CHARACTERS;
      if ((family[c] != family[like]) == (kind ^ cross) && !wire_taken(c)) return c; // of the same kind when there is one
   }
   return -1;
}
static int next_who(int who, int by)
{
   int all = CHARACTERS + port_extras;
   for (int i = 0; i < all; i++) { who = step(who, by, all); int w = wire_for(who); if (w >= 0) { sWire = w; return who; } }
   return who;
}

static int begin(Lobby *l, int mask, const uint8_t chars[PLAYERS])
{
   memset(port_characters, 0, sizeof(port_characters));
   memset(&port_result, 0, sizeof(port_result));
   sPlace = port_net_me;
   port_net_start(mask);
   for (int i = 0; i < port_net_players; i++) {
      int who = chars[i] < shop_first() ? chars[i] : i, place = -1, at;
      for (int k = 0, n = -1; k < PLAYERS && n < i; k++) if (mask >> k & 1) { n++; place = k; }
      if ((at = in_order(place)) >= 0 && is_shop(l->player[at].who) && l->player[at].wire == chars[i]) who = l->player[at].who; // it is here too
      port_characters[i] = port_character_id(who);
      port_result.who[i] = who;
      port_result.is[i] = port_net_person[i];
      port_ax_pose(i, port_character_like(who));
   }
   port_net_mend = 1;
   for (int i = 0; i < l->count; i++) if (l->player[i].build != port_build_number()) port_net_mend = 0;
   port_result.players = port_net_players;
   port_result.me = port_net_me;
   port_result.level = l->level;
   l->starting = 1;
   l->map = l->invite = l->result = 0;
   sPosed = OSGetSystemTime(); // the poses first
   port_ax_ui(UI_START);
   return 0;
}

static int room_step(Lobby *l, uint32_t p)
{
   if (l->result && !port_net && port_cfg("podiumtest")) return 0;
   static int who = -1; // the character of this player, also in the next room
   if (port_net_state == NET_REFUSED) {
      int why = port_net_reason;
      if (why == REFUSED_TAKEN && sMaking && ++sTries < 5) { // someone has this code already
         port_net_leave();
         new_code(l->code);
         port_net_join(l->code, (NetWish){(uint8_t)l->size, (uint8_t)l->kind, 1, 0, 0xFF, (uint8_t)l->level});
         return 0;
      }
      leave(l, why == REFUSED_FULL ? SAY_FULL : why == REFUSED_VERSION ? SAY_VERSION : why == REFUSED_NONE ? SAY_NO_ROOM : why == REFUSED_PLAYING ? SAY_STARTED : SAY_NO_ANSWER);
      return 0;
   }
   if (p & BACK && !l->result && !l->map && !l->invite && !(l->count && l->player[l->me].ok)) { leave(l, SAY_NOTHING); return 0; }
   if (port_net_me < 0) {
      if (l->result && p & (OK | BACK | PREV)) l->result = 0;
      if (OSGetSystemTime() - sAsked > OSSecondsToTicks(8)) leave(l, SAY_NO_ANSWER);
      return 0;
   }
   int place = port_net_me;
   if (l->say == SAY_CONNECTING) { // in the room
      if (!port_net_new && sMaking && place && ++sTries < 5) { // a server from before says nothing about a code that is in use
         port_net_leave();
         new_code(l->code);
         port_net_join(l->code, (NetWish){2, ROOM_CODE, 1, 0, 0xFF, 0});
         return 0;
      }
      if (!port_net_new && !sMaking && !sAgain && !place) { leave(l, SAY_NO_ROOM); return 0; }
      l->say = SAY_NOTHING;
      if (who < 0 || (is_shop(who) && !port_ws_on(port_ws_key(who - shop_first())))) sWire = who = place; // switched off since
      memset(sEmoteSeen, 0, sizeof(sEmoteSeen));
      sEmote = 0;
   }
   l->size = sMaking || sAgain ? l->size : port_net_size;
   if (!port_net_new) l->size = 2;
   if (!sMaking && port_net_new) { l->size = port_net_size; l->kind = port_net_kind; }
   // who is there, from the left to the right by their places
   LobbyPlayer now[PLAYERS];
   NetLobby theirs[PLAYERS];
   int n = 0, me = 0, mine = l->count && l->me < l->count ? l->player[l->me].ok : 0;
   memset(now, 0, sizeof(now));
   sMost = shop_first();
   for (int i = 0; i < PLAYERS; i++) {
      if (i == place) {
         me = n;
         int at = in_order(place);
         now[n].emote = at >= 0 ? l->player[at].emote : 0;
         now[n].emoteFrom = at >= 0 ? l->player[at].emoteFrom : 0;
         now[n].is = port_me;
         now[n].build = port_build_number();
         now[n].who = who;
         now[n].wire = sWire;
         now[n].ok = mine;
      } else {
         if (!port_net_lobby_theirs(i, &theirs[n])) { sEmoteSeen[i] = 0; continue; }
         const NetLobby *t = &theirs[n];
         int at = in_order(i);
         if (at >= 0) now[n] = l->player[at];
         if (t->emote != sEmoteSeen[i]) { sEmoteSeen[i] = t->emote; now[n].emote = t->emote & 15; now[n].emoteFrom = OSGetSystemTime(); if (now[n].emote) port_ax_ui(UI_WAVE); }
         if (!now[n].there) port_ax_ui(UI_JOIN);
         now[n].is = t->is;
         if (at < 0 || now[n].build != t->build) WHBLogPrintf("[lobby] build %u here, %u at place %d%s", (unsigned)port_build_number(), (unsigned)t->build, i + 1, t->build == port_build_number() ? "" : ": NOT THE SAME");
         now[n].build = t->build;
         now[n].wire = t->who;
         now[n].who = t->who < shop_first() ? t->who : n;
         int shop = port_ws_find(t->skin);
         if (shop >= 0 && is_shop(shop_first() + shop)) now[n].who = shop_first() + shop;
         if (!now[n].ok && t->ok) port_ax_pose(n, port_character_like(now[n].who));
         if (CHARACTERS + (t->names >> 1) < sMost) sMost = CHARACTERS + (t->names >> 1);
         now[n].ok = t->ok;
      }
      now[n].there = 1;
      now[n++].place = i;
   }
   if (n < l->count) port_ax_ui(UI_LEAVE);
   int others = n - 1;
   memcpy(l->player, now, sizeof(now));
   l->count = n;
   l->me = me;
   l->host = me == 0;
   LobbyPlayer *is = &l->player[me];
   if (!others) is->ok = 0;
   if (!l->host) {
      const NetLobby *h = &theirs[0]; // the first one there
      if (h->level < LEVELS) l->level = h->level;
      l->names = h->names & 1;
      if (h->start >> place & 1) { port_net_names = h->names & 1; return begin(l, h->start, h->chars); }
      if (h->start) { leave(l, SAY_STARTED); return 0; }
   }
   static int fewer; // a console that has just come has not told what it has yet
   fewer = is->who >= sMost && !is_shop(is->who) ? fewer + 1 : 0;
   if (fewer > 90) { who = next_who(CHARACTERS - 1, 1); is->who = who; is->wire = sWire; } // someone came who has not got it
   for (int i = 0; i < me; i++) if ((l->player[i].wire == is->wire || l->player[i].who == is->who) && !is->ok) {
      int w = is_shop(who) ? wire_for(who) : -1; // the same character with another one in its place
      if (w >= 0) sWire = w;
      else who = next_who(who, 1);
      is->who = who;
      is->wire = sWire;
   } // who was there first keeps it
   if (l->result) {
      const Result *r = &port_result;
      if (p & MORE) for (int i = 0; i < r->players; i++) if (i != r->me && r->is[i].id && !port_friend_is(r->is[i].id)) { if (port_friend_add_id(r->is[i].id, r->is[i].name)) l->added = i + 1; break; }
      if (p & PREV && l->host) l->level = r->level;
      if (p & (OK | BACK | PREV)) l->result = 0;
      p = 0;
   } else if (l->invite) {
      uint8_t order[FRIENDS];
      int rows = port_friend_rows(order);
      if (l->spot >= rows) l->spot = rows ? rows - 1 : 0;
      if (p & (BACK | PREV)) l->invite = 0;
      if (p & DOWN && rows) l->spot = step(l->spot, 1, rows);
      if (p & UP && rows) l->spot = step(l->spot, -1, rows);
      if (p & OK && rows) {
         const Friend *f = &port_friends[order[l->spot]];
         if (friend_does(f) == 2) { port_net_invite(f->id); l->invite = 0; WHBLogPrintf("[lobby] an invitation sent"); }
      }
      p = 0;
   } else if (l->map) {
      if (p & (OK | BACK | MORE)) { l->map = 0; p = 0; }
   } else if (!is->ok) {
      if (p & (UP | DOWN | MORE)) { l->map = 1; p = 0; }
      else if (p & PREV && l->count < l->size && port_net_new) { l->invite = 1; l->spot = 0; port_net_look_now(); p = 0; }
   }
   if (sInviteTo && l->say == SAY_NOTHING) { port_net_invite(sInviteTo); sInviteTo = 0; WHBLogPrintf("[lobby] an invitation sent"); }
   if (p & NEXT && !l->map) { // wave
      static int turn;
      if (is->emote && OSGetSystemTime() - is->emoteFrom < (OSTime)OSMillisecondsToTicks(500)) turn += 0;
      else {
         turn = turn % EMOTES + 1;
         is->emote = turn;
         is->emoteFrom = OSGetSystemTime();
         sEmote = (uint8_t)(((sEmote >> 4) + 1) << 4 | turn);
      }
      p &= ~(uint32_t)NEXT;
   }
   if (p & BACK && is->ok) { is->ok = 0; p = 0; } // choose again
   if (!is->ok) {
      int by = l->map ? 0 : p & RIGHT ? 1 : p & LEFT ? -1 : 0;
      if (by) { who = next_who(who, by); is->who = who; is->wire = sWire; }
      if (l->host && l->map) {
         if (p & RIGHT) p |= NEXT;
         if (p & LEFT) p |= PREV;
         if (p & DOWN) l->level = step(l->level, 1, LEVELS);
         if (p & UP) l->level = step(l->level, -1, LEVELS);
         if (p & NEXT) { uint32_t w = kLevels[l->level].where; while (kLevels[l->level].where == w) l->level = step(l->level, 1, LEVELS); }
         if (p & PREV) { // to the first level of the world before
            uint32_t w = kLevels[l->level].where;
            while (kLevels[l->level].where == w) l->level = step(l->level, -1, LEVELS);
            w = kLevels[l->level].where;
            while (l->level && kLevels[l->level - 1].where == w) l->level--;
         }
      }
      if (p & OK && others && !l->map) { is->ok = 1; port_ax_pose(me, port_character_like(is->who)); }
   }
   port_net_room_level(l->level);
   NetLobby m = {(uint8_t)l->level, (uint8_t)is->wire, (uint8_t)is->ok, sEmote, 0, {0}, (uint8_t)(l->names | port_extras_shared << 1), port_me, 0, is_shop(is->who) ? port_ws_key(is->who - shop_first()) : 0};
   int all = l->host && others;
   for (int i = 0; i < n; i++) all = all && l->player[i].ok;
   if (all) {
      int mask = 0;
      for (int i = 0; i < n; i++) {
         mask |= 1 << l->player[i].place;
         int c = l->player[i].wire < sMost ? l->player[i].wire : i;
         for (int k = 0; k < i; k++) if (m.chars[k] == c) { c = step(c, 1, sMost); k = -1; }
         m.chars[i] = (uint8_t)c;
      }
      m.start = (uint8_t)mask;
      port_net_names = l->names;
      port_net_lobby_mine(&m);
      return begin(l, mask, m.chars);
   }
   port_net_lobby_mine(&m);
   return 0;
}

// Once a frame. 0: goes on, -1: closed, 1: all are ready for this level
int port_lobby_step(uint32_t *tag)
{
   Lobby *l = &port_lobby;
   if (!l->shown) { pressed(); return 0; } // nothing on the screen yet
   if (sPosed) {
      if (OSGetSystemTime() - sPosed < (OSTime)OSMillisecondsToTicks(2200)) return 0;
      sPosed = 0;
      *tag = kLevels[l->level].tag;
      l->screen = LOBBY_OFF;
      port_net_look(0);
      WHBLogPrintf("[lobby] all ready: %s", kLevels[l->level].path);
      return 1;
   }
   uint32_t p = pressed();
   port_friends_step();
   if (l->screen != LOBBY_ROOM && port_invited) {
      port_invite_step(!!(p & (MORE | (port_pad_kind_of() == 3 ? NEXT : 0))), !!(p & (LESS | (port_pad_kind_of() == 3 ? PREV : 0))));
      p &= ~(uint32_t)(MORE | LESS);
      if (l->screen == LOBBY_ROOM) return 0;
   } else port_invite_step(0, 0);
   int say = l->say, screen = l->screen, ready = l->count && l->player[l->me].ok;
   if (p & BACK) port_ax_ui(UI_BACK);
   else if (p & OK && screen == LOBBY_MAKE && l->spot < 3) port_ax_ui(UI_SWITCH);
   else if (p & (OK | MORE)) port_ax_ui(UI_OK);
   else if (p & (LEFT | RIGHT) && screen == LOBBY_MAKE) port_ax_ui(UI_SWITCH);
   else if (p & NEXT && screen == LOBBY_ROOM && !l->map && !l->result) port_ax_ui(UI_WAVE);
   else if (p & (UP | DOWN | LEFT | RIGHT | NEXT | PREV) && !ready) port_ax_ui(UI_MOVE);
   port_net_board(l->screen == LOBBY_START && l->side, l->rank ? kLevels[l->rank - 1].tag : 0, l->by);
   switch (l->screen) {
   case LOBBY_START: start_step(l, p); break;
   case LOBBY_MAKE: make_step(l, p); break;
   case LOBBY_CODE: code_step(l, p); break;
   case LOBBY_ROOMS: {
      const NetLook *k = port_net_looked();
      int n = k ? k->rooms : 0;
      if (l->spot >= n) l->spot = n ? n - 1 : 0;
      if (p & DOWN && n) l->spot = step(l->spot, 1, n);
      if (p & UP && n) l->spot = step(l->spot, -1, n);
      if (p & NEXT) port_net_look_now();
      if (p & BACK) { l->screen = LOBBY_START; break; }
      if (p & OK && n) { char code[7]; memcpy(code, k->room[l->spot].code, 7); for (int i = 5; i > 0 && code[i] == ' '; i--) code[i] = 0; join(code); }
      break;
   }
   case LOBBY_PLAYED: {
      int n = 0;
      while (n < PLAYED && port_played[n].id) n++;
      if (l->spot >= n) l->spot = 0;
      if (p & DOWN && n) { l->spot = step(l->spot, 1, n); port_friend_asked = 0; }
      if (p & UP && n) { l->spot = step(l->spot, -1, n); port_friend_asked = 0; }
      if (p & BACK) { l->screen = LOBBY_START; break; }
      if (p & OK && n && !port_friend_is(port_played[l->spot].id)) port_friend_add_id(port_played[l->spot].id, port_played[l->spot].name);
      break;
   }
   case LOBBY_ROOM: room_step(l, p); break;
   }
   if (l->say != say && l->say > SAY_CONNECTING) port_ax_ui(UI_NO);
   return l->screen ? 0 : -1;
}
