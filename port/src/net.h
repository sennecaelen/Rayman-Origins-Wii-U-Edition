// net.c: online co-op
#pragma once
#include <stdint.h>
#define PLAYERS 4
typedef struct { uint16_t hold; int8_t x, y; } NetInput; // Classic Controller buttons, left stick
#define BEAT_OPS 6
typedef struct { uint8_t op, type; uint16_t a, b; float f; } BeatOp; // beat.c
enum { NET_OFF, NET_SEARCHING, NET_ROOM, NET_PLAYING, NET_LOST, NET_REFUSED };
extern int port_net;
extern volatile int port_net_me, port_net_state; // me: the place in the room; from port_net_start on the number of the player
extern volatile int port_net_players;            // in this game, as it began
extern volatile uint32_t port_net_desync;
extern volatile uint32_t port_net_apart;         // frames that were not the same, in this run of them; a second and a half the same ends it
extern volatile uint32_t port_net_apart_last;    // the last of them
void port_net_apart_from(uint32_t f);            // the count begins again with this frame
extern int port_net_mend;                        // all consoles have the same build, so they can put it right together (sync.c)
extern volatile int port_mend, port_mend_left;   // what they are doing about it, for the notice: MEND_*; left: back in the room because of it
enum { MEND_NONE, MEND_BACK, MEND_LEVEL, MEND_STOP };
typedef struct { uint32_t frame, since; int votes; } PortSkip; // the last frame in which a scene could be skipped, the first, who wants it
extern volatile PortSkip port_skip; // skip.c
int port_sync_frame(void);
extern volatile int port_net_waiting; // the game has stood still for these players for a while (a bit for each)
extern volatile uint32_t port_net_waited; // ms
extern volatile uint32_t port_net_holding; // ms, of 900: a button is held to go on without them, or to stop
#define READY_KEYS 8
int port_net_ready(uint16_t key, int here); // all consoles have it, as of the frame that runs

#define NAME 17
typedef struct { uint32_t id; uint16_t name[NAME]; } NetPerson; // id: the number of the account ("principal id"), 0: none
extern NetPerson port_me;                 // friends.c
extern NetPerson port_net_person[PLAYERS]; // of the players of this game
extern int port_net_names;                 // shown over the players
typedef struct { uint8_t level, who, ok, emote, start, chars[PLAYERS], names; NetPerson is; uint32_t build, skin; } NetLobby; // start: the players it starts with, a bit for each place
extern uint32_t port_characters[PLAYERS]; // sync.c
enum { REFUSED_FULL = 1, REFUSED_VERSION, REFUSED_SERVER, REFUSED_TAKEN, REFUSED_NONE, REFUSED_PLAYING };
extern volatile int port_net_reason; // of NET_REFUSED
extern volatile int port_net_size, port_net_kind, port_net_new; // of the room; new: the server knows more than rooms for two
enum { ROOM_CODE, ROOM_FRIENDS, ROOM_PUBLIC };
typedef struct { uint8_t size, kind, make, again, want, level; } NetWish;
int port_net_server(void);           // online.txt has one
void port_net_join(const char *room, NetWish w);
void port_net_room_level(int level); // for the list of rooms
void port_net_leave(void);
uint32_t port_build_number(void); // yymmddhhmm (build.py): the same for the same source; 0 of another player: from before there were numbers
void port_net_lobby_mine(const NetLobby *m);
int port_net_lobby_theirs(int place, NetLobby *t); // 0: nobody there
int port_net_trip(int place);        // ms there and back, -1: not known
int port_net_bars(int player);       // 0 to 3
void port_net_start(int mask);       // the game begins with these places
int port_net_there(int player, uint32_t f); // still in the game in this frame
int port_net_lead(uint32_t f);       // the first player who is
void port_net_drop(int mask);        // go on without them
extern int port_sync; // sync.c: playing online (or testing it)
int port_net_init(int join);
void port_net_begin(void);
void port_net_frame(uint32_t f, NetInput now, NetInput all[PLAYERS]);
void port_net_hash(uint32_t f, uint32_t hash);
int port_beat_take(BeatOp out[BEAT_OPS]);
void port_beat_apply(const BeatOp *o, int n);
int port_beat_begin(BeatOp out[BEAT_OPS]);

// What the server tells in the menu: public rooms, where friends are, an invitation
#define ROOMS 20
#define FRIENDS 100
typedef struct { char code[7]; uint8_t players, size, level; uint16_t name[NAME]; } NetRoom;
typedef struct { uint32_t id; uint8_t state, players, size; char code[7]; } NetSeen; // state: 1 in the menu, 2 in a room, 3 playing
typedef struct { int total, rooms, friends; NetRoom room[ROOMS]; NetSeen seen[FRIENDS]; NetPerson from; char code[7]; } NetLook; // from.id: there is an invitation
void port_net_look(int on);
void port_net_look_now(void);
const NetLook *port_net_looked(void);   // NULL: the server says nothing (yet)
void port_net_invite(uint32_t id);
// The leaderboard of the server. kind: 0 time (of all levels: records), 1 Lums, 2 enemies; tag 0: all levels
#define RANKS 5
typedef struct { int rank, names; uint32_t value; uint16_t name[PLAYERS][NAME]; } NetRank;
typedef struct { uint32_t tag, myValue; int kind, total, mine, rows; NetRank row[RANKS]; } NetBoard; // mine: my rank, 0: none
void port_net_board(int on, uint32_t tag, int kind);
const NetBoard *port_net_boarded(void); // NULL: not heard (yet)
int port_net_board_silent(void);        // the server has not answered for a while: it has no leaderboard
void port_net_score(uint32_t tag, uint32_t frames, int share, const int lums[PLAYERS], const int hits[PLAYERS]); // after a level
// friends.c: the friends list of the Wii U
typedef struct { uint32_t id; uint16_t name[NAME]; uint8_t online; } Friend;
extern Friend port_friends[FRIENDS];
extern volatile int port_friend_count, port_friends_state; // state: 0 not there, 1 connecting, 2 connected
void port_friends_open(void);
void port_friends_step(void);            // once a frame in the menu
int port_friend_is(uint32_t id);
int port_friend_add_id(uint32_t id, const uint16_t *name);
extern volatile int port_friend_asked;   // 0 nothing, 1 busy, 2 sent, 3 did not work
