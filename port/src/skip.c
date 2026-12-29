// Skipping a cutscene (SequencePlayerComponent). Alone the game listens to the main player; online all players vote,
// and it is skipped once all have pressed the button. The buttons are the same on all consoles, so the votes are too.
#include <stdint.h>
#include <whb/log.h>
#include "net.h"
#include "port.h"

#define W(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
enum { MAIN_PLAYER = 0x6C, BUSY = 0x1C, LISTENS = 0xEC, WANTED = 0xF0 }; // WANTED: [confirm], [back]
extern uint8_t *game_manager; // wii_kpad.c
volatile PortSkip port_skip;
static uint8_t sVotes[2]; // of the button to confirm, to go back; a bit for each player
static uint8_t *sFor;

int port_icon_type_game(void *manager, int icon);
__asm__(".section .text.port_icon_type_game,\"ax\",@progbits\n.global port_icon_type_game\n.type port_icon_type_game,@function\nport_icon_type_game: .long 0xDEAD0024\n.previous\n");

static int voting(void) { return port_net && port_net_state == NET_PLAYING; }

// Receive: a button in the menu's input, while a scene can be skipped
void port_skip_button(uint8_t *c, uint32_t player, float v, const uint32_t *action)
{
   (void)v;
   if (!W(c, LISTENS) || !game_manager || W(game_manager, BUSY)) return;
   int which = *action == 0x40A15156u ? 0 : *action == 0x93ACE78Cu ? 1 : -1;
   if (which < 0) return;
   if (voting()) {
      if (player < PLAYERS && sFor == c && !(sVotes[which] >> player & 1)) {
         sVotes[which] |= (uint8_t)(1u << player);
         WHBLogPrintf("[skip] player %u wants to skip, button %d, frame %d", (unsigned)player + 1, which, port_sync_frame());
      }
      return;
   }
   uint32_t main = W(game_manager, MAIN_PLAYER);
   if (player == (main == 0xFFFFFFFFu ? 0 : main) || (port_net && player == (uint32_t)port_net_me)) W(c, WANTED + 4 * which) = 1;
}

// skipSequenceRequested: every frame while a scene can be skipped
int port_skip_asked(uint8_t *c, int icon)
{
   int which = port_icon_type_game(NULL, icon);
   if (which < 0 || which > 1) return 0;
   uint32_t f = (uint32_t)port_sync_frame();
   if (sFor != c || f - port_skip.frame > 2) { // another scene
      sFor = c;
      sVotes[0] = sVotes[1] = 0;
      port_skip.since = f;
      WHBLogPrintf("[skip] a scene can be skipped, frame %u, button %d", (unsigned)f, which);
   }
   port_skip.frame = f;
   port_skip.votes = sVotes[which];
   if (!voting()) return (int)W(c, WANTED + 4 * which);
   for (int i = 0; i < PLAYERS; i++) if (port_net_there(i, f) && !(sVotes[which] >> i & 1)) return 0; // not all of them
   WHBLogPrintf("[skip] all want it, frame %u", (unsigned)f);
   sFor = NULL;
   return 1;
}
