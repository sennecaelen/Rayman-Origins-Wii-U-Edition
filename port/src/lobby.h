// lobby.c: the online menu: friends, public rooms, make a room or join one, the room, the podium after a level.
#pragma once
#include <stdint.h>
#include "net.h"
enum { LOBBY_OFF, LOBBY_START, LOBBY_ROOMS, LOBBY_MAKE, LOBBY_CODE, LOBBY_PLAYED, LOBBY_ROOM };
enum { SAY_NOTHING, SAY_NO_SERVER, SAY_CONNECTING, SAY_NO_ANSWER, SAY_NO_ROOM, SAY_FULL, SAY_VERSION, SAY_STARTED, SAY_COUNT };
#define PLAYED 6 // the last ones played with
#define EMOTES 5
typedef struct {
   int there, place, who, ok, emote; // emote: 0 none, 1 + which one
   int64_t emoteFrom;
   NetPerson is;
   uint32_t build;
   int wire; // who, for those that do not have this character of the workshop: one of the characters that all have
} LobbyPlayer;
typedef struct {
   volatile int screen;   // LOBBY_*
   volatile int shown;    // the render thread drew it
   int choice;            // LOBBY_START: 0 make a room, 1 public rooms, 2 with a code, 3 add a friend; else the row
   int list, spot;        // LOBBY_START: in the list of friends, and which one
   int side;              // LOBBY_START: on the right 0 the friends, 1 the leaderboard
   int rank, by;          // of the leaderboard: 0 all levels, else 1 + in kLevels; by: 0 time, 1 Lums, 2 enemies
   int say;               // SAY_*
   char code[7];
   int place;             // LOBBY_CODE: the letter that changes
   int kind, size, names; // LOBBY_MAKE: 0 with the code, 1 friends, 2 everyone; places
   int me;                // the number of this player in the room, as they stand there
   int host;              // the one who chooses the level
   int count;             // players there
   LobbyPlayer player[PLAYERS]; // from the left to the right
   int level;             // in kLevels
   int map;               // LOBBY_ROOM: the level's screen is open
   int invite;            // LOBBY_ROOM: the friends are open
   int starting;          // all are ready
   int result;            // LOBBY_ROOM: the podium is open
   int added;             // on it: asked to be friends
   const uint8_t *volatile art; // lobby.bin
} Lobby;
extern Lobby port_lobby;
#define CHARACTERS 13
extern const uint32_t kCharacters[CHARACTERS];
// Extra characters, from sd:/rayman/skins (skins/figuren.py, maak.py)
#define EXTRAS 60
#define FIGURES (CHARACTERS + EXTRAS)
typedef struct { uint32_t id, like, at, size; } Extra; // like: the one of kCharacters it is built and sounds like; at: its pictures and dances, in the file
extern int port_extras;             // here
extern int port_extras_shared;      // the first of them are of sd:/rayman/skins: every console with those has the same; the others are the workshop's
extern const uint8_t *port_extra;   // the file: 'RSK1', number, an Extra for each
uint32_t port_character_id(int who);
int port_character_like(int who);
// The level that was played last: how each player did (awards.c)
typedef struct { int players, finished, me, level, who[PLAYERS]; int lums[PLAYERS], hits[PLAYERS], bubbles[PLAYERS]; NetPerson is[PLAYERS]; uint32_t frames; } Result; // frames: without the loading
extern Result port_result;
extern int port_share; // the name on the leaderboard: 0 not told yet, 1 shown (unless the player hides it), 2 hidden
int port_share_load(void);
extern NetPerson port_played[PLAYED];
extern volatile int port_invited;  // an invitation is on the screen
extern NetPerson port_invited_by;
void port_invite_step(int plus, int minus); // once a frame in the menus of the title screen
void port_lobby_open(void);
void port_lobby_keep(void); // the next time it opens it goes back to this room
int port_lobby_step(uint32_t *tag); // once a frame. 0: goes on, -1: closed, 1: all are ready for this level
int port_friend_rows(uint8_t order[FRIENDS]); // who is online first
const NetSeen *port_friend_seen(uint32_t id);
// In the game: where the names go (sync.c), in points of 1280 x 720
typedef struct { volatile int on; volatile float x, y, foot; } NameTag; // foot: how low the character stands
extern NameTag port_tag[PLAYERS];
