// Rayman Origins Wii U port - Wii Remote input (KPAD/WPAD) on top of the Wii U's padscore.
//
// The Wii U ships its own KPAD/WPAD libraries for Wii Remotes, descended from the Wii SDK:
// KPADStatus has the same 0xF0-byte layout (buttons, accelerometer, pointer, Nunchuk /
// Classic data, MotionPlus) and WPADInfo is identical. So most calls are forwarded, with
// callbacks routed back into game code through game_call (game r2/r13).
#include <padscore/kpad.h>
#include <padscore/wpad.h>
#include <vpad/input.h>
#include <coreinit/time.h>
#include <whb/log.h>

#include <stdint.h>
#include <string.h>

#include "mainmenu.h"
#include "net.h"
#include "port.h"

#define NUM_CHAN 4
#define WII_KPAD_STATUS_SIZE 0xF0
#define NUNCHUK_BUTTONS (WPAD_BUTTON_Z | WPAD_BUTTON_C)

_Static_assert(sizeof(KPADStatus) == WII_KPAD_STATUS_SIZE, "KPADStatus layout differs from the Wii's");
_Static_assert(sizeof(WPADInfo) == 0x18, "WPADInfo layout differs from the Wii's");

static void *sConnectCb[NUM_CHAN];
static void *sSamplingCb[NUM_CHAN];
static void *sExtensionCb[NUM_CHAN];
static void *sInfoCb[NUM_CHAN];
static int sDpdEnabled[NUM_CHAN];
static int sInitialized;

// ---------------------------------------------------------------------------------------
// Wii U GamePad, presented to the game as a Classic Controller (Pro), at first as player 1:
// every GamePad button has the Classic Controller button of the same name and place, so the
// game's Classic Controller controls and button prompts apply. Wii U Pro Controllers on any
// channel are turned into Classic Controllers the same way.
// "padnunchuk" in port.cfg: GamePad as Wii Remote + Nunchuk instead (the first-boot 46 mapping).
// "padswap" in port.cfg: swaps A<->B and X<->Y (for the Xbox-style positions).
// ---------------------------------------------------------------------------------------
static uint32_t sPadPrev;       // previous synthesised hold
static int sPadReported;        // the game was told channel 0 is connected (GamePad)
// Times both sticks were clicked in together, on the GamePad (0) or a Pro Controller (1).
volatile uint32_t port_stick_clicks;
static void stick_clicks(int pad, int both)
{
   static int held[2];
   if (both && !held[pad]) port_stick_clicks++;
   held[pad] = both;
}
volatile uint32_t port_pad_raw_hold; // raw GamePad buttons (the render thread's screen toggle)
// Which controller the player used last, for the texts and icon the game shows for its
// "Classic Controller" (all three reach the game as one): 0 Classic (or other), 1 GamePad, 2 Pro.
volatile int port_pad_kind = 1;

// Which controller each player has, always one: the game's channel c is player c + 1; sSlot[c] is the console's channel
// it gets, or PAD for the GamePad. That makes five for four players, so one is left out: the console's last channel,
// or whichever the Players page (controls.c) put aside. The GamePad starts as player 1.
#define PAD -1
#define NOBODY -1
static int sSlot[NUM_CHAN] = {PAD, 0, 1, 2};
static int sPadChan;             // the game's channel the GamePad is on, or NOBODY
static int sTold[NUM_CHAN] = {-1, -1, -1, -1}; // the type of controller the game knows there
static uint8_t sWait[NUM_CHAN];  // just got its controller: nothing counts until its buttons are let go
static uint8_t sMoved[NUM_CHAN]; // has another controller than the game thinks (sync_extension)
static int phys(int chan) { return chan >= 0 && chan < NUM_CHAN ? sSlot[chan] : -1; } // -1: none
static int logical(int chan) // NUM_CHAN: none
{
   int c = 0;
   while (c < NUM_CHAN && sSlot[c] != chan) c++;
   return c;
}

static int has_remote(int chan) // the console's channel
{
   WPADExtensionType ext;
   return WPADProbe((WPADChan)chan, &ext) == 0;
}
static int remote_present(int chan) { return phys(chan) >= 0 && has_remote(phys(chan)); } // the game's channel
extern int port_sync; // sync.c: players 1 and 2 are played by the test
int port_sync_real(void);
void port_sync_inputs(uint16_t hold, float x, float y, NetInput all[PLAYERS]);
int port_sync_players(void);
static int has_controller(int chan) { if (port_sync) return chan >= 0 && chan < port_sync_players(); return chan == sPadChan || remote_present(chan); }

static uint32_t pad_buttons(const VPADStatus *v)
{
   static const struct { uint32_t vpad, wpad; } map[] = {
      {VPAD_BUTTON_A, WPAD_BUTTON_A},       {VPAD_BUTTON_X, WPAD_BUTTON_A},       {VPAD_BUTTON_B, WPAD_BUTTON_B},
      {VPAD_BUTTON_Y, WPAD_BUTTON_B},       {VPAD_BUTTON_ZR, WPAD_BUTTON_Z},      {VPAD_BUTTON_R, WPAD_BUTTON_Z},
      {VPAD_BUTTON_ZL, WPAD_BUTTON_C},      {VPAD_BUTTON_L, WPAD_BUTTON_C},       {VPAD_BUTTON_PLUS, WPAD_BUTTON_PLUS},
      {VPAD_BUTTON_MINUS, WPAD_BUTTON_MINUS}, {VPAD_BUTTON_LEFT, WPAD_BUTTON_LEFT}, {VPAD_BUTTON_RIGHT, WPAD_BUTTON_RIGHT},
      {VPAD_BUTTON_UP, WPAD_BUTTON_UP},     {VPAD_BUTTON_DOWN, WPAD_BUTTON_DOWN},
   };
   uint32_t h = 0;
   for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
      if (v->hold & map[i].vpad) h |= map[i].wpad;
   return h;
}

static int pad_nunchuk(void)
{
   static int v = -1;
   if (v < 0) v = port_cfg("padnunchuk");
   return v;
}

static uint32_t classic_buttons(uint32_t vh)
{
   static int swap = -1;
   if (swap < 0) swap = port_cfg("padswap");
   static const struct { uint32_t vpad, cl; } map[] = {
      {VPAD_BUTTON_A, WPAD_CLASSIC_BUTTON_A},         {VPAD_BUTTON_B, WPAD_CLASSIC_BUTTON_B},
      {VPAD_BUTTON_X, WPAD_CLASSIC_BUTTON_X},         {VPAD_BUTTON_Y, WPAD_CLASSIC_BUTTON_Y},
      {VPAD_BUTTON_L, WPAD_CLASSIC_BUTTON_L},         {VPAD_BUTTON_R, WPAD_CLASSIC_BUTTON_R},
      {VPAD_BUTTON_ZL, WPAD_CLASSIC_BUTTON_ZL},       {VPAD_BUTTON_ZR, WPAD_CLASSIC_BUTTON_ZR},
      {VPAD_BUTTON_PLUS, WPAD_CLASSIC_BUTTON_PLUS},   {VPAD_BUTTON_MINUS, WPAD_CLASSIC_BUTTON_MINUS},
      {VPAD_BUTTON_UP, WPAD_CLASSIC_BUTTON_UP},       {VPAD_BUTTON_DOWN, WPAD_CLASSIC_BUTTON_DOWN},
      {VPAD_BUTTON_LEFT, WPAD_CLASSIC_BUTTON_LEFT},   {VPAD_BUTTON_RIGHT, WPAD_CLASSIC_BUTTON_RIGHT},
   };
   uint32_t h = 0;
   for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++)
      if (vh & map[i].vpad) h |= map[i].cl;
   if (swap) {
      uint32_t ab = h & (WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_B), xy = h & (WPAD_CLASSIC_BUTTON_X | WPAD_CLASSIC_BUTTON_Y);
      h &= ~(ab | xy);
      if (ab & WPAD_CLASSIC_BUTTON_A) h |= WPAD_CLASSIC_BUTTON_B;
      if (ab & WPAD_CLASSIC_BUTTON_B) h |= WPAD_CLASSIC_BUTTON_A;
      if (xy & WPAD_CLASSIC_BUTTON_X) h |= WPAD_CLASSIC_BUTTON_Y;
      if (xy & WPAD_CLASSIC_BUTTON_Y) h |= WPAD_CLASSIC_BUTTON_X;
   }
   return h;
}

// The Wii version jumps and confirms with the Classic Controller's lower button (b) and goes back with a. On the
// Wii U A confirms: a and b trade places, on every controller that reaches the game as a Classic Controller.
// "abwii" in port.cfg: as on the Wii (wii_dvd.c looks at it too).
static uint32_t swap_ab(uint32_t h)
{
   static int off = -1;
   if (off < 0) off = port_cfg("abwii");
   if (off) return h;
   uint32_t a = h & WPAD_CLASSIC_BUTTON_A, b = h & WPAD_CLASSIC_BUTTON_B;
   return (h & ~(uint32_t)(WPAD_CLASSIC_BUTTON_A | WPAD_CLASSIC_BUTTON_B)) | (a ? WPAD_CLASSIC_BUTTON_B : 0) | (b ? WPAD_CLASSIC_BUTTON_A : 0);
}

// The settings of the Controls page, then swap_ab. "Jump: A" (or B) leaves the other button to attack, but not in
// menus, and a button keeps for as long as it is held what it was when it went down.
static uint32_t classic_settings(int chan, uint32_t h)
{
   static uint8_t down[NUM_CHAN], attacks[NUM_CHAN];
   enum { A = WPAD_CLASSIC_BUTTON_A, B = WPAD_CLASSIC_BUTTON_B, X = WPAD_CLASSIC_BUTTON_X, Y = WPAD_CLASSIC_BUTTON_Y };
   if (port_controls[CONTROL_BUTTONS])
      h = (h & ~(uint32_t)(A | B | X | Y)) | (h & A ? B : 0) | (h & B ? A : 0) | (h & X ? Y : 0) | (h & Y ? X : 0);
   uint32_t other = port_controls[CONTROL_JUMP] == 1 ? B : port_controls[CONTROL_JUMP] == 2 ? A : 0;
   if (h & other) {
      if (!down[chan]) { down[chan] = 1; attacks[chan] = !port_in_menu(); }
      if (attacks[chan]) h = (h & ~other) | Y;
   } else {
      down[chan] = 0;
   }
   return swap_ab(h);
}

static int stick_used(const KPADVec2D *s) { return s->x * s->x + s->y * s->y > 0.04f; }

// A Wii U Pro Controller sample, rewritten as the Wii's Classic Controller (same button bits).
static void pro_to_classic(KPADStatus *s)
{
   // HOME (0x0800) belongs to the system HOME Menu, not the game's own Wii one.
   uint32_t h = s->pro.hold & 0xF7FF, t = s->pro.trigger & 0xF7FF, r = s->pro.release & 0xF7FF;
   KPADVec2D l = s->pro.leftStick, rs = s->pro.rightStick;
   memset(&s->classic, 0, sizeof(s->classic));
   s->extensionType = WPAD_EXT_CLASSIC;
   s->classic.hold = h; s->classic.trigger = t; s->classic.release = r;
   s->classic.leftStick = l; s->classic.rightStick = rs;
   s->classic.leftTrigger = (h & WPAD_CLASSIC_BUTTON_L) ? 1.0f : 0.0f;
   s->classic.rightTrigger = (h & WPAD_CLASSIC_BUTTON_R) ? 1.0f : 0.0f;
}

static uint32_t wii_ext(WPADExtensionType ext)
{
   return ext == WPAD_EXT_PRO_CONTROLLER ? WPAD_EXT_CLASSIC : (uint32_t)ext;
}

// For the console's keyboard (gx_miiverse.h), which listens to one GamePad: that as it was read last, with every press since the
// last time, and what is held on the other controllers as if it were on the GamePad. `first`: what is held already does not count
static volatile uint32_t sOtherXY[NUM_CHAN];
static VPADStatus sPadLast;
static volatile uint32_t sPadPressed, sPadLet, sPadReads;
void port_pad_status(VPADStatus *out, int first)
{
   static const struct { uint32_t mm, vpad; } map[] = {{MM_A, VPAD_BUTTON_A}, {MM_B, VPAD_BUTTON_B}, {MM_UP, VPAD_BUTTON_UP}, {MM_DOWN, VPAD_BUTTON_DOWN}, {MM_LEFT, VPAD_BUTTON_LEFT},
      {MM_RIGHT, VPAD_BUTTON_RIGHT}, {MM_L, VPAD_BUTTON_L}, {MM_R, VPAD_BUTTON_R}, {MM_MINUS, VPAD_BUTTON_MINUS}, {MM_PLUS, VPAD_BUTTON_PLUS}};
   static uint32_t seen, before;
   static int test = -1; // "miipro": player 1's buttons as if from a Pro Controller
   if (test < 0) test = port_cfg("miipro");
   if (first) { sPadPressed = sPadLet = 0; seen = sPadReads; }
   if (sPadReads == seen) sPadLast.trigger = sPadLast.release = 0;
   else { sPadLast.trigger = sPadPressed; sPadLast.release = sPadLet; sPadPressed = sPadLet = 0; seen = sPadReads; }
   if (sPadReads) *out = sPadLast; else memset(out, 0, sizeof(*out));
   uint32_t m = 0, h = 0;
   for (int c = 0; c < NUM_CHAN; c++) if (c != sPadChan || test) { m |= port_mainmenu_hold[c]; h |= sOtherXY[c]; }
   for (unsigned i = 0; i < sizeof(map) / sizeof(map[0]); i++) if (m & map[i].mm) h |= map[i].vpad;
   if (first) before = h;
   out->hold |= h;
   out->trigger |= h & ~before;
   out->release |= before & ~h;
   if (test && (h & ~before)) WHBLogPrintf("[miiverse] test: the keyboard gets %04X", (unsigned)(h & ~before));
   before = h;
}

// Reads the GamePad; returns 1 and fills `out` (Wii KPADStatus layout) when it has a sample.
static int pad_sample(KPADStatus *out)
{
   static VPADStatus v;
   static int have;
   VPADReadError e = VPAD_READ_SUCCESS;
   VPADStatus nv;
   if (VPADRead(VPAD_CHAN_0, &nv, 1, &e) == 1 && e == VPAD_READ_SUCCESS) { v = nv; have = 1; sPadLast = nv; sPadPressed |= nv.trigger; sPadLet |= nv.release; sPadReads++; if (nv.trigger & VPAD_BUTTON_HOME) port_home_pressed("the GamePad"); }
   if (!have) return 0;
   port_pad_raw_hold = v.hold;
   VPADTouchData touch;
   VPADGetTPCalibratedPoint(VPAD_CHAN_0, &touch, &v.tpNormal);
   if (sPadReads) sPadLast.tpNormal = touch; // the console's keyboard wants places on the screen
   if (!v.tpNormal.touched || !v.tpNormal.validity) port_pad_touch(v.tpNormal.touched != 0, touch.x * 854 / 1280, touch.y * 480 / 720);
   stick_clicks(0, (v.hold & (VPAD_BUTTON_STICK_L | VPAD_BUTTON_STICK_R)) == (VPAD_BUTTON_STICK_L | VPAD_BUTTON_STICK_R));
   float sx = v.leftStick.x, sy = v.leftStick.y;
   if (!pad_nunchuk()) {
      uint32_t ch = classic_buttons(v.hold);
      float rx = v.rightStick.x, ry = v.rightStick.y;
      if (ch || sx * sx + sy * sy > 0.04f || rx * rx + ry * ry > 0.04f) port_pad_kind = 1;
      memset(out, 0, sizeof(*out));
      out->acc.y = -1.0f;
      out->accMagnitude = 1.0f;
      out->down.y = 1.0f;
      out->angle.x = 1.0f;
      out->dist = 2.0f;
      out->extensionType = WPAD_EXT_CLASSIC;
      out->classic.hold = ch;
      out->classic.trigger = ch & ~sPadPrev;
      out->classic.release = sPadPrev & ~ch;
      sPadPrev = ch;
      out->classic.leftStick.x = sx; out->classic.leftStick.y = sy;
      out->classic.rightStick.x = rx; out->classic.rightStick.y = ry;
      out->classic.leftTrigger = (ch & WPAD_CLASSIC_BUTTON_L) ? 1.0f : 0.0f;
      out->classic.rightTrigger = (ch & WPAD_CLASSIC_BUTTON_R) ? 1.0f : 0.0f;
      return 1;
   }
   uint32_t hold = pad_buttons(&v);
   memset(out, 0, sizeof(*out));
   out->hold = hold;
   out->trigger = hold & ~sPadPrev;
   out->release = sPadPrev & ~hold;
   sPadPrev = hold;
   out->acc.y = -1.0f; // held still, pointing at the screen
   out->accMagnitude = 1.0f;
   out->down.y = 1.0f;
   out->angle.x = 1.0f;
   out->dist = 2.0f;
   out->extensionType = WPAD_EXT_NUNCHUK;
   out->error = 0;
   out->posValid = 0;
   out->nunchuk.stick.x = sx;
   out->nunchuk.stick.y = sy;
   out->nunchuk.acc.y = -1.0f;
   out->nunchuk.accMagnitude = 1.0f;
   out->nunchuk.hold = hold & NUNCHUK_BUTTONS;
   out->nunchuk.trigger = out->trigger & NUNCHUK_BUTTONS;
   out->nunchuk.release = out->release & NUNCHUK_BUTTONS;
   return 1;
}

static uint8_t sLed[NUM_CHAN];
static void connect_cb(WPADChan chan, int32_t reason)
{
   if (port_sync) return;
   WHBLogPrintf("[pad] chan %d %s", (int)chan, reason == 0 ? "connected" : "disconnected");
   int c = logical(chan);
   if (chan < NUM_CHAN) sLed[chan] = (uint8_t)(1 << chan);
   if (c == NUM_CHAN && reason == 0) { // left out so far: to the first player without a controller
      for (c = 0; c < NUM_CHAN && has_controller(c); c++) {}
      if (c < NUM_CHAN) sSlot[c] = chan;
   }
   if (c < NUM_CHAN) { sMoved[c] = 0; sTold[c] = -1; } // the game asks for the type
   if (c < NUM_CHAN && sConnectCb[c]) game_call(sConnectCb[c], (uint32_t)c, (uint32_t)reason, 0);
}

static void sampling_cb(WPADChan chan)
{
   int c = logical(chan);
   if (c < NUM_CHAN && sSamplingCb[c]) game_call(sSamplingCb[c], (uint32_t)c, 0, 0);
}

// ---------------------------------------------------------------------------------------
// The game asks for a controller's type only when it connects. So it is told here when players swapped controllers
// (a Wii Remote on its own is the game's sideways style, or with a Nunchuk). The old type first gets a few samples with nothing
// pressed: the game keeps separate button states per type, and a button held during the change would stay down.
// ---------------------------------------------------------------------------------------
#define EXT_NEUTRAL_READS 3

static void nothing_pressed(KPADStatus *s, int ext)
{
   memset(s, 0, sizeof(*s));
   s->acc.y = -1.0f;
   s->accMagnitude = 1.0f;
   s->down.y = 1.0f;
   s->angle.x = 1.0f;
   s->dist = 2.0f;
   s->extensionType = (uint8_t)ext;
}

static uint32_t any_button(const KPADStatus *s) // but HOME
{
   uint32_t h = s->hold & ~0x8000u;
   if (s->extensionType == WPAD_EXT_PRO_CONTROLLER) return h | (s->pro.hold & 0xF7FF);
   if (s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) return h | (s->classic.hold & ~0x0800u);
   if (s->extensionType == WPAD_EXT_NUNCHUK || s->extensionType == WPAD_EXT_MPLUS_NUNCHUK) return h | s->nunchuk.hold;
   return h;
}

static int32_t sync_extension(int chan, KPADStatus *buf, int32_t n)
{
   if (port_sync) { sMoved[chan] = 0; return n; } // online the game knows a Classic Controller for each player, on all consoles
   static int neutral[NUM_CHAN];
   uint32_t ext = wii_ext((WPADExtensionType)buf[0].extensionType);
   if (ext > WPAD_EXT_MPLUS_CLASSIC || !sExtensionCb[chan]) return n; // still starting up
   if (!sMoved[chan] && (chan != sPadChan || (int)ext == sTold[chan])) { neutral[chan] = 0; return n; }
   if (sTold[chan] >= 0 && neutral[chan] < EXT_NEUTRAL_READS) {
      neutral[chan]++;
      nothing_pressed(&buf[0], sTold[chan]);
      return 1;
   }
   neutral[chan] = 0;
   sMoved[chan] = 0;
   if ((int)ext == sTold[chan]) return n;
   WHBLogPrintf("[pad] player %d now uses type %d (was %d)", chan + 1, (int)ext, sTold[chan]);
   sTold[chan] = (int)ext;
   game_call(sExtensionCb[chan], (uint32_t)chan, ext, 0);
   return n;
}

static void told(int chan, uint32_t ext) { sTold[chan] = ext <= WPAD_EXT_MPLUS_CLASSIC ? (int)ext : -1; }

static void extension_cb(WPADChan chan, WPADExtensionType ext)
{
   if (port_sync) return;
   WHBLogPrintf("[pad] chan %d extension %d", (int)chan, (int)ext);
   int c = logical(chan);
   if (c < NUM_CHAN && sMoved[c]) return; // sync_extension tells the game
   if (c < NUM_CHAN) told(c, wii_ext(ext));
   if (c < NUM_CHAN && sExtensionCb[c]) game_call(sExtensionCb[c], (uint32_t)c, wii_ext(ext), 0);
}

// The online menu is done and the game begins, with a controller for each of the two players. It asked for them before
// that menu, when only the ones of this console were there, so it is told again.
void port_pads_online(void)
{
   for (int c = 0; c < NUM_CHAN; c++) {
      int was = c == sPadChan || remote_present(c), now = c < port_sync_players();
      WHBLogPrintf("[pad] online: player %d %s -> %s", c + 1, was ? "there" : "not there", now ? "there" : "not there");
      sMoved[c] = 0;
      if (now != was && sConnectCb[c]) game_call(sConnectCb[c], (uint32_t)c, now ? 0 : (uint32_t)-1, 0);
      if (!now) continue;
      sTold[c] = WPAD_EXT_CLASSIC;
      if (sExtensionCb[c]) game_call(sExtensionCb[c], (uint32_t)c, WPAD_EXT_CLASSIC, 0);
      else WHBLogPrintf("[pad] online: the game does not listen for player %d's controller", c + 1);
   }
}

// And back: the game hears which controllers this console really has
void port_pads_local(void)
{
   for (int c = 0; c < NUM_CHAN; c++) {
      int was = c < port_sync_players(), now = c == sPadChan || remote_present(c);
      // It was told of a Classic Controller. Told again without need, it shows "You are now using ..." over the menu
      sTold[c] = was && now ? WPAD_EXT_CLASSIC : -1;
      sMoved[c] = now;
      if (now != was && sConnectCb[c]) game_call(sConnectCb[c], (uint32_t)c, now ? 0 : (uint32_t)-1, 0);
   }
}

static void info_cb(WPADChan chan, WPADError status)
{
   int c = logical(chan);
   if (c < NUM_CHAN && sInfoCb[c]) game_call(sInfoCb[c], (uint32_t)c, (uint32_t)status, 0);
}

// ---------------------------------------------------------------------------------------
// The Players page (controls.c), all from the game's thread
// ---------------------------------------------------------------------------------------
static int sRestore; // still to do: the GamePad to the player it had last time

static void set_slots(const int *slots)
{
   int was[NUM_CHAN], changed[NUM_CHAN];
   for (int c = 0; c < NUM_CHAN; c++) {
      was[c] = has_controller(c);
      changed[c] = slots[c] != sSlot[c];
   }
   memcpy(sSlot, slots, sizeof(sSlot));
   sPadChan = logical(PAD);
   if (sPadChan == NUM_CHAN) sPadChan = NOBODY;
   for (int c = 0; c < NUM_CHAN; c++) {
      if (!changed[c]) continue;
      sWait[c] = 1;
      int now = has_controller(c);
      sMoved[c] = now && was[c];
      if (now != was[c] && sConnectCb[c]) game_call(sConnectCb[c], (uint32_t)c, now ? 0 : (uint32_t)-1, 0);
      if (phys(c) >= 0 && sDpdEnabled[c]) KPADEnableDPD((KPADChan)phys(c));
   }
   WHBLogPrintf("[pad] players: %d %d %d %d (-1 the GamePad)", slots[0], slots[1], slots[2], slots[3]);
}

// The pause menu listens to one player only. When that player's controller goes to another one, so does the menu:
// it stays with whoever is holding it.
static void menu_follows(int a, int b);

static void swap_players(int a, int b)
{
   int s[NUM_CHAN];
   memcpy(s, sSlot, sizeof(s));
   s[a] = sSlot[b]; s[b] = sSlot[a];
   set_slots(s);
   menu_follows(a, b);
}

// A short buzz tells which controller a player has.
static OSTime sBuzzEnd;
static int sBuzzPhys = -1, sBuzzPad;
static void buzz_stop(void)
{
   if (!sBuzzEnd) return;
   if (sBuzzPhys >= 0) WPADControlMotor((WPADChan)sBuzzPhys, 0);
   if (sBuzzPad) VPADStopMotor(VPAD_CHAN_0);
   sBuzzEnd = 0;
}

static void buzz(int chan, int ms) // at most a second (the GamePad's pattern)
{
   static uint8_t pattern[15] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
   buzz_stop();
   if (port_controls[CONTROL_RUMBLE] || !has_controller(chan)) return;
   sBuzzPhys = remote_present(chan) ? phys(chan) : -1;
   sBuzzPad = chan == sPadChan;
   if (sBuzzPhys >= 0) WPADControlMotor((WPADChan)sBuzzPhys, 1);
   if (sBuzzPad) VPADControlMotor(VPAD_CHAN_0, pattern, 120);
   sBuzzEnd = OSGetSystemTime() + OSMillisecondsToTicks(ms);
}

// "Vibration" was switched: on, and the controller it was done with shows it for a second.
static int sPressed; // the game's channel a button was last pressed on
void port_rumble_changed(void)
{
   if (port_controls[CONTROL_RUMBLE]) buzz_stop();
   else buzz(sPressed, 1000);
}

// Gives a player the next controller, in the console's order; whoever had that one gets this player's. Players without
// one only get a controller nobody has, so the game never misses one. The player with the GamePad gets that one first:
// with four other controllers the GamePad is the one to put aside.
void port_player_next(int chan)
{
   sRestore = 0;
   int left = 0;
   while (left < NUM_CHAN && logical(left) != NUM_CHAN) left++; // the console's channel nobody has
   int from = chan == sPadChan && left < NUM_CHAN && has_remote(left) ? left - 1 : phys(chan);
   for (int k = 1; k < NUM_CHAN + 1; k++) {
      int p = (from + 1 + k) % (NUM_CHAN + 1) - 1, c = logical(p); // PAD, 0, 1, 2, 3
      if (c == NUM_CHAN) {
         if (p != PAD && !has_remote(p)) continue;
         int s[NUM_CHAN];
         memcpy(s, sSlot, sizeof(s));
         s[chan] = p;
         set_slots(s);
      } else {
         if (!has_controller(chan) || !has_controller(c)) continue;
         swap_players(chan, c);
      }
      break;
   }
   port_controls[CONTROL_PADPLAYER] = sPadChan < 0 ? 0 : sPadChan;
   buzz(chan, 400);
}

// What a player has: 0 nothing, 1 GamePad, 2 Wii Remote, 3 with Nunchuk, 4 Classic, 5 Pro.
int port_player_has(int chan)
{
   WPADExtensionType ext;
   if (chan == sPadChan) return 1;
   if (WPADProbe((WPADChan)phys(chan), &ext) != 0) return 0;
   return ext == WPAD_EXT_NUNCHUK || ext == WPAD_EXT_MPLUS_NUNCHUK ? 3 : ext == WPAD_EXT_CLASSIC || ext == WPAD_EXT_MPLUS_CLASSIC ? 4 :
          ext == WPAD_EXT_PRO_CONTROLLER ? 5 : 2;
}

// ---------------------------------------------------------------------------------------
// Players switched off (controls.c): their controller does nothing, and the game is told what it is told when a
// player's controller is gone for good, so it takes the character out as soon as the level allows it. On again, the
// player joins with a button, as always. The game never takes out its main player, and only the player who opened
// the pause menu can use it: those two stay on. Not saved: everybody is on when the game starts.
// ---------------------------------------------------------------------------------------
uint8_t *game_manager; // port_players
#define GM_MAIN 0x6C     // number of the main player, or -1
#define GM_PAUSED 0x70   // number of the player who paused, or -1
#define GM_PLAYERS 0xBC  // Player **, and how many
#define PLAYER_WHO 0x1C    // the character (StringID)
#define PLAYER_ACTIVE 0x20
#define PLUS_READS 5       // for as many samples "plus" is held
#define PLAYER_GONE 0x30 // Ray_GameManager::updateDisconnectedPlayersStatus
static uint8_t sOff[NUM_CHAN];

static uint32_t *player_field(int chan, int field) // NULL: no such player yet
{
   uint8_t *gm = game_manager;
   if (!gm || (uint32_t)chan >= *(uint32_t *)(gm + GM_PLAYERS + 4)) return NULL;
   uint8_t *p = (*(uint8_t ***)(gm + GM_PLAYERS))[chan];
   return p ? (uint32_t *)(p + field) : NULL;
}

static int main_player(void) { return game_manager ? *(int *)(game_manager + GM_MAIN) : -1; }

static void menu_follows(int a, int b)
{
   if (!game_manager) return;
   int *who = (int *)(game_manager + GM_PAUSED), to = *who == a ? b : *who == b ? a : -1;
   if (to < 0) return;
   *who = to;
   sOff[to] = 0;
}

// 0 on, 1 off, 2 always on (the main player, or the one using the menu)
int port_player_state(int chan)
{
   if (chan == main_player() || (game_manager && chan == *(int *)(game_manager + GM_PAUSED))) return 2;
   return sOff[chan];
}

// Off, and the main player still has a controller to go on with.
static int is_off(int chan)
{
   int m = main_player();
   return chan >= 0 && chan < NUM_CHAN && port_player_state(chan) == 1 && m >= 0 && m < NUM_CHAN && has_controller(m);
}

void port_player_toggle(int chan)
{
   if (port_player_state(chan) == 2) return;
   sOff[chan] = !sOff[chan];
   uint32_t *gone = player_field(chan, PLAYER_GONE);
   if (!sOff[chan] && gone && has_controller(chan)) *gone = 0; // back before the game took the character out
   WHBLogPrintf("[pad] player %d switched %s", chan + 1, sOff[chan] ? "off" : "on");
}

// In place of the game's call of Ray_GameManager::updateDisconnectedPlayersStatus, every frame (tools/game_patch.py).
void port_players_game(void *gm);
__asm__(".section .text.port_players_game,\"ax\",@progbits\n.global port_players_game\n.type port_players_game,@function\n"
        "port_players_game: .long 0xDEAD0007\n.previous\n");
void port_players(uint8_t *gm)
{
   game_manager = gm;
   for (int c = 0; c < NUM_CHAN; c++) {
      if (sOff[c] && c == main_player()) sOff[c] = 0; // became the main player on the title screen
      uint32_t *active = player_field(c, PLAYER_ACTIVE);
      if (active && *active && is_off(c)) *player_field(c, PLAYER_GONE) = 1; // only with a character in the game
   }
   port_players_game(gm);
   port_pad_tick(gm);
}

// For the GamePad's screen (padscreen.c)
void port_player_who(int chan, uint8_t *playing, uint32_t *who)
{
   uint32_t *active = player_field(chan, PLAYER_ACTIVE);
   *playing = active && *active;
   *who = active ? *player_field(chan, PLAYER_WHO) : 0;
}

// Plus is pressed for a moment, by the player with the GamePad, or the main player when that one is not in the game.
static int sPlusChan, sPlus;
void port_press_plus(void)
{
   uint32_t *active = player_field(sPadChan, PLAYER_ACTIVE);
   int m = main_player();
   sPlusChan = sPadChan >= 0 && ((active && *active) || m < 0) ? sPadChan : m;
   if (sPlusChan >= 0 && sPlusChan < NUM_CHAN && has_controller(sPlusChan)) sPlus = PLUS_READS;
}

static void press_plus(KPADStatus *s, int first, int last)
{
   if (s->extensionType == WPAD_EXT_PRO_CONTROLLER) s->pro.hold |= WPAD_PRO_BUTTON_PLUS;
   else if (s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) s->classic.hold |= WPAD_CLASSIC_BUTTON_PLUS;
   else if (last) s->release |= WPAD_BUTTON_PLUS;
   else {
      s->hold |= WPAD_BUTTON_PLUS;
      if (first) s->trigger |= WPAD_BUTTON_PLUS;
   }
}

// Every time the game reads player 1's controller.
static uint8_t sLed[NUM_CHAN] = {1, 2, 4, 8}; // by the console's channel, which is what the console lights
static void players_tick(void)
{
   static uint32_t t;
   if (sBuzzEnd && OSGetSystemTime() >= sBuzzEnd) buzz_stop();
   if (++t % 30) return;
   int want = port_controls[CONTROL_PADPLAYER];
   // Not in the main menu: the game only listens to player 1 there. In a level, or its pause menu, which follows.
   uint32_t *playing = player_field(0, PLAYER_ACTIVE);
   int now = port_in_menu() ? game_manager && *(int *)(game_manager + GM_PAUSED) >= 0 : playing && *playing;
   if (sRestore && now && remote_present(want)) { sRestore = 0; swap_players(0, want); }
   for (int p = 0; p < NUM_CHAN; p++) { // the lights show the player
      WPADExtensionType ext;
      int c = logical(p);
      if (c == NUM_CHAN || sLed[p] == 1 << c || WPADProbe((WPADChan)p, &ext) != 0) continue;
      sLed[p] = (uint8_t)(1 << c);
      WPADControlLed((WPADChan)p, (WPADLed)sLed[p], NULL);
   }
}

// ---------------------------------------------------------------------------------------
// KPAD
// ---------------------------------------------------------------------------------------
void wii_KPADInitEx(void *uniRingBufs, uint32_t length)
{
   if (!sInitialized) {
      port_controls_load();
      port_awards_load();
      sRestore = port_controls[CONTROL_PADPLAYER] > 0; // when that player has a controller to swap with
      KPADInit();
      WPADEnableURCC(TRUE); // without this the console never reports a Wii U Pro Controller
      sInitialized = 1;
      WHBLogPrintf("[pad] KPAD initialised");
   }
}

void wii_KPADReset(void) {}

void wii_KPADShutdown(void)
{
   if (sInitialized) {
      KPADShutdown();
      sInitialized = 0;
   }
}

void *wii_KPADSetConnectCallback(int32_t chan, void *cb)
{
   if (chan < 0 || chan >= NUM_CHAN) return NULL;
   void *old = sConnectCb[chan];
   sConnectCb[chan] = cb;
   KPADSetConnectCallback((KPADChan)chan, cb ? (KPADConnectCallback)connect_cb : NULL);
   // A remote that was connected before the game registered its callback: report it now,
   // as the Wii would have done when it connected.
   if (cb && has_controller(chan)) {
      if (chan == sPadChan) { sPadReported = 1; WHBLogPrintf("[pad] GamePad is player %d (%s)", chan + 1, pad_nunchuk() ? "Wii Remote + Nunchuk" : "Classic Controller"); }
      game_call(cb, (uint32_t)chan, 0, 0);
   }
   return old;
}

void *wii_KPADSetSamplingCallback(int32_t chan, void *cb)
{
   if (chan < 0 || chan >= NUM_CHAN) return NULL;
   void *old = sSamplingCb[chan];
   sSamplingCb[chan] = cb;
   KPADSetSamplingCallback((KPADChan)chan, cb ? (KPADSamplingCallback)sampling_cb : NULL);
   return old;
}

// What the main menu (mainmenu.c) needs of a sample, as the game gets it
static volatile int sLastKind = 1;
int port_pad_kind_of(void) { return sLastKind; }
static uint32_t menu_buttons(const KPADStatus *s)
{
   uint32_t h, o = 0; // the Classic Controller's A and B are the other way round by now (swap_ab)
   float x = 0, y = 0;
   if (s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) {
      h = s->classic.hold; x = s->classic.leftStick.x; y = s->classic.leftStick.y;
      o = (h & WPAD_CLASSIC_BUTTON_B ? MM_A : 0) | (h & WPAD_CLASSIC_BUTTON_A ? MM_B : 0) | (h & (WPAD_CLASSIC_BUTTON_L | WPAD_CLASSIC_BUTTON_ZL) ? MM_L : 0) | (h & (WPAD_CLASSIC_BUTTON_R | WPAD_CLASSIC_BUTTON_ZR) ? MM_R : 0) |
          (h & WPAD_CLASSIC_BUTTON_MINUS ? MM_MINUS : 0) | (h & WPAD_CLASSIC_BUTTON_PLUS ? MM_PLUS : 0) |
          (h & WPAD_CLASSIC_BUTTON_LEFT ? MM_LEFT : 0) | (h & WPAD_CLASSIC_BUTTON_RIGHT ? MM_RIGHT : 0) |
          (h & WPAD_CLASSIC_BUTTON_UP ? MM_UP : 0) | (h & WPAD_CLASSIC_BUTTON_DOWN ? MM_DOWN : 0);
   } else {
      int nunchuk = s->extensionType == WPAD_EXT_NUNCHUK || s->extensionType == WPAD_EXT_MPLUS_NUNCHUK;
      h = s->hold;
      if (nunchuk) { x = s->nunchuk.stick.x; y = s->nunchuk.stick.y; }
      o = (h & (nunchuk ? WPAD_BUTTON_A : WPAD_BUTTON_2) ? MM_A : 0) | (h & (nunchuk ? WPAD_BUTTON_B : WPAD_BUTTON_1) ? MM_B : 0) | (h & WPAD_BUTTON_MINUS ? MM_MINUS : 0) | (h & WPAD_BUTTON_PLUS ? MM_PLUS : 0) |
          (h & (nunchuk ? WPAD_BUTTON_LEFT : WPAD_BUTTON_UP) ? MM_LEFT : 0) | (h & (nunchuk ? WPAD_BUTTON_RIGHT : WPAD_BUTTON_DOWN) ? MM_RIGHT : 0) |
          (h & (nunchuk ? WPAD_BUTTON_UP : WPAD_BUTTON_RIGHT) ? MM_UP : 0) | (h & (nunchuk ? WPAD_BUTTON_DOWN : WPAD_BUTTON_LEFT) ? MM_DOWN : 0); // on its side
      if (o || x * x + y * y > 0.25f) sLastKind = nunchuk ? 4 : 3;
      return o | (y > 0.5f ? MM_UP : y < -0.5f ? MM_DOWN : 0) | (x > 0.5f ? MM_RIGHT : x < -0.5f ? MM_LEFT : 0);
   }
   o |= (y > 0.5f ? MM_UP : y < -0.5f ? MM_DOWN : 0) | (x > 0.5f ? MM_RIGHT : x < -0.5f ? MM_LEFT : 0);
   if (o) sLastKind = port_pad_kind;
   return o;
}

// "Press any button" on the title screen: whoever does becomes player 1, with any controller. The game listens to player 1
// only, so that controller changes places with player 1's, and its press is given to the game once more: by then the game
// may have been told of another type of controller, and the button let go.
int port_pro_pressed;
static uint8_t sLetGo[NUM_CHAN + 1]; // by the console's channel + 1 (PAD is -1): its buttons were up on this title screen
static int sStartPress;
static int title_press(int p, uint32_t pressed)
{
   if (!port_title_waits() || port_sync) { memset(sLetGo, 0, sizeof(sLetGo)); return 0; }
   if (!pressed) { sLetGo[p + 1] = 1; return 0; }
   if (!sLetGo[p + 1] || sStartPress) return 0;
   sLetGo[p + 1] = 0;
   return 1;
}

static void title_player(int p) // the console's channel, or PAD
{
   int c = logical(p);
   sRestore = 0;
   if (c != 0) {
      WHBLogPrintf("[pad] title screen: controller %d (-1 the GamePad) becomes player 1", p);
      int s[NUM_CHAN];
      memcpy(s, sSlot, sizeof(s));
      if (c < NUM_CHAN) s[c] = sSlot[0]; // left out so far: player 1's is now
      s[0] = p;
      set_slots(s);
      sOff[0] = 0;
      if (c < NUM_CHAN) sOff[c] = 0;
      sStartPress = PLUS_READS;
      buzz(0, 250);
   }
   port_controls[CONTROL_PADPLAYER] = sPadChan < 0 ? 0 : sPadChan;
}

static void press_start(KPADStatus *s, int first, int last)
{
   uint32_t a = port_controls[CONTROL_BUTTONS] ? WPAD_CLASSIC_BUTTON_B : WPAD_CLASSIC_BUTTON_A;
   if (s->extensionType == WPAD_EXT_PRO_CONTROLLER) { s->pro.hold |= a; return; }
   if (s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) { s->classic.hold |= a; return; }
   uint32_t b = s->extensionType == WPAD_EXT_NUNCHUK || s->extensionType == WPAD_EXT_MPLUS_NUNCHUK ? WPAD_BUTTON_A : WPAD_BUTTON_2;
   if (last) { s->hold &= ~b; s->release |= b; return; }
   s->hold |= b;
   if (first) s->trigger |= b;
}

static int32_t local_read(int32_t chan, uint8_t *wiiBufs, uint32_t length, int32_t *err)
{
   static KPADStatus buf[32];
   if (length > 32) length = 32;
   KPADError e = KPAD_ERROR_OK;
   if (chan == 0) players_tick();
   int32_t n = phys(chan) >= 0 ? KPADReadEx((KPADChan)phys(chan), buf, length, &e) : 0;
   int kind = port_pad_kind;
   if (chan == sPadChan && pad_sample(&buf[0])) n = 1;
   static int test = -1; // "propad": a Pro Controller presses A on the title screen
   if (test < 0) test = port_cfg("propad");
   if (test && n > 0 && chan != sPadChan && port_title_waits()) {
      static int reads;
      if (++reads == 1) WHBLogPrintf("[pad] test: title screen, chan %d has type %d", (int)chan, (int)buf[0].extensionType);
      if (reads > 105) port_pro_pressed = 1;
      if (reads > 100 && reads < 107) for (int32_t i = 0; i < n; i++) buf[i].pro.hold |= WPAD_CLASSIC_BUTTON_A;
   }
   uint32_t pressed = n > 0 ? any_button(&buf[0]) : 0;
   if (n > 0 && e == KPAD_ERROR_OK && title_press(phys(chan), pressed)) {
      title_player(phys(chan));
      if (chan != 0) { // this one has another controller now
         for (int32_t i = 0; i < n; i++) nothing_pressed(&buf[i], (int)wii_ext((WPADExtensionType)buf[i].extensionType));
         pressed = 0;
      }
   }
   if (chan == 0 && port_title_waits()) { // and the controller no player has
      int left = 0;
      while (left < NUM_CHAN && logical(left) != NUM_CHAN) left++;
      if (left < NUM_CHAN && has_remote(left)) {
         static KPADStatus other[4];
         KPADError oe = KPAD_ERROR_OK;
         if (KPADReadEx((KPADChan)left, other, 4, &oe) > 0 && oe == KPAD_ERROR_OK && title_press(left, any_button(&other[0]))) {
            title_player(left);
            if (err) *err = 0;
            return 0;
         }
      } else if (sPadChan < 0) {
         KPADStatus g;
         int k = port_pad_kind;
         if (pad_sample(&g) && title_press(PAD, any_button(&g))) { title_player(PAD); if (err) *err = 0; return 0; }
         port_pad_kind = k;
      }
   }
   if (n > 0 && e == KPAD_ERROR_OK && chan >= 0 && chan < NUM_CHAN) n = sync_extension(chan, buf, n);
   if (n > 0 && sWait[chan] && !(pressed && e == KPAD_ERROR_OK)) sWait[chan] = 0;
   if (n > 0 && (sWait[chan] || is_off(chan))) {
      if (!sWait[chan]) port_pad_kind = kind;
      for (int32_t i = 0; i < n; i++) nothing_pressed(&buf[i], (int)wii_ext((WPADExtensionType)buf[i].extensionType));
   }
   if (chan == 0 && sPadChan < 0) { // no player has the GamePad: still its touch screen
      KPADStatus unused;
      int k = port_pad_kind;
      pad_sample(&unused);
      port_pad_kind = k;
   }
   if (n > 0 && chan == 0 && sStartPress && !sMoved[0] && e == KPAD_ERROR_OK) {
      for (int32_t i = 0; i < n; i++) press_start(&buf[i], sStartPress == PLUS_READS && i == n - 1, sStartPress == 1 && i == 0);
      sStartPress--;
   }
   if (n > 0 && sPlus && chan == sPlusChan) {
      for (int32_t i = 0; i < n; i++) press_plus(&buf[i], sPlus == PLUS_READS && i == n - 1, sPlus == 1 && i == 0);
      sPlus--;
   }
   if (err) *err = (int32_t)e;
   if (n <= 0 && chan >= 0 && chan < NUM_CHAN && phys(chan) < 0 && chan != sPadChan) port_mainmenu_hold[chan] = sOtherXY[chan] = 0;
   static uint32_t sReads[NUM_CHAN], sEvents;
   if (chan >= 0 && chan < NUM_CHAN && sReads[chan]++ == 0) WHBLogPrintf("[pad] game reads chan %d: %d samples, err %d", (int)chan, (int)n, (int)e);
   for (int32_t i = n - 1; i >= 0; i--) { // the newest sample is the first
      KPADStatus *s = &buf[i];
      if (s->extensionType == WPAD_EXT_PRO_CONTROLLER) {
         stick_clicks(1, (s->pro.hold & (WPAD_PRO_BUTTON_STICK_L | WPAD_PRO_BUTTON_STICK_R)) == (WPAD_PRO_BUTTON_STICK_L | WPAD_PRO_BUTTON_STICK_R));
         pro_to_classic(s);
         if (s->classic.hold || stick_used(&s->classic.leftStick)) port_pad_kind = 2;
      } else if (s->extensionType == WPAD_EXT_CLASSIC && s->classic.hold && !(chan == sPadChan && s == &buf[0])) {
         port_pad_kind = 0; // a real Classic Controller
      }
      static uint8_t homeHeld[NUM_CHAN];
      int home = (s->hold & 0x8000u) || ((s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) && (s->classic.hold & 0x0800u));
      if (home && !homeHeld[chan]) port_home_pressed(chan == 0 ? "player 1's controller" : chan == 1 ? "player 2's controller" : chan == 2 ? "player 3's controller" : "player 4's controller");
      homeHeld[chan] = (uint8_t)home;
      // HOME opens the system HOME Menu; the game must not see it (its own Wii menu would open too).
      s->hold &= ~0x8000u; s->trigger &= ~0x8000u; s->release &= ~0x8000u;
      if (s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) {
         s->classic.hold &= ~0x0800u; s->classic.trigger &= ~0x0800u; s->classic.release &= ~0x0800u;
         static uint32_t held[NUM_CHAN];
         sOtherXY[chan] = (s->classic.hold & WPAD_CLASSIC_BUTTON_X ? VPAD_BUTTON_X : 0) | (s->classic.hold & WPAD_CLASSIC_BUTTON_Y ? VPAD_BUTTON_Y : 0);
         if (chan == 0) s->classic.hold |= port_mainmenu_test();
         uint32_t h = classic_settings(chan, s->classic.hold);
         s->classic.hold = h; s->classic.trigger = h & ~held[chan]; s->classic.release = held[chan] & ~h;
         held[chan] = h;
      }
      // Wii reports Nunchuk C/Z in the core button bits.
      if (s->extensionType == WPAD_EXT_NUNCHUK || s->extensionType == WPAD_EXT_MPLUS_NUNCHUK) {
         s->hold |= s->nunchuk.hold & NUNCHUK_BUTTONS;
         s->trigger |= s->nunchuk.trigger & NUNCHUK_BUTTONS;
         s->release |= s->nunchuk.release & NUNCHUK_BUTTONS;
      }
      if (i == 0) port_mainmenu_hold[chan] = menu_buttons(s);
      if (port_mainmenu_grabs()) nothing_pressed(s, (int)s->extensionType);
      memcpy(wiiBufs + i * WII_KPAD_STATUS_SIZE, s, WII_KPAD_STATUS_SIZE);
      if (s->trigger || ((s->extensionType == WPAD_EXT_CLASSIC || s->extensionType == WPAD_EXT_MPLUS_CLASSIC) && s->classic.trigger)) sPressed = chan;
      if (s->extensionType == WPAD_EXT_CLASSIC && s->classic.trigger && sEvents < 40) {
         sEvents++;
         WHBLogPrintf("[pad] chan %d classic press %04X (held %04X, sticks %d,%d %d,%d)", (int)chan, (unsigned)s->classic.trigger,
                      (unsigned)s->classic.hold, (int)(s->classic.leftStick.x * 100), (int)(s->classic.leftStick.y * 100),
                      (int)(s->classic.rightStick.x * 100), (int)(s->classic.rightStick.y * 100));
      }
      if (s->trigger && sEvents < 40) {
         sEvents++;
         WHBLogPrintf("[pad] chan %d press %04X (held %04X, ext %d, stick %d,%d)", (int)chan, (unsigned)s->trigger,
                      (unsigned)s->hold, (int)s->extensionType, (int)(s->nunchuk.stick.x * 100), (int)(s->nunchuk.stick.y * 100));
      }
   }
   return n;
}

// While the game waits for another player (net.c): what is held here, MM_*
uint32_t port_pads_look(void)
{
   static uint8_t raw[32 * WII_KPAD_STATUS_SIZE] __attribute__((aligned(8)));
   uint32_t h = 0;
   for (int c = 0; c < 2; c++) { int32_t e = 0; local_read(c, raw, 32, &e); h |= port_mainmenu_hold[c]; }
   static int test = -1; // "houdtest": a short press while waiting for a player, then one that is held
   if (test < 0) test = port_cfg("houdtest");
   if (test && (port_net_waited % 1000 < 400 || port_net_waited > 7000) && port_net_waited > 3500) h |= 1;
   return h;
}

// Online and in the test, all players' buttons come from sync.c. This console's player can use the GamePad, or the first
// other controller (a Wii U Pro or Classic Controller).
int32_t wii_KPADReadEx(int32_t chan, uint8_t *wiiBufs, uint32_t length, int32_t *err)
{
   if (!port_sync) return local_read(chan, wiiBufs, length, err);
   static uint32_t before[PLAYERS];
   static NetInput both[PLAYERS];
   if (err) *err = 0;
   if (chan < 0 || chan >= port_sync_players()) return 0;
   if (chan == 0) {
      uint32_t hold = 0;
      float x = 0, y = 0;
      for (int c = 0; port_sync_real() && c < 2; c++) {
         static uint8_t raw[32 * WII_KPAD_STATUS_SIZE] __attribute__((aligned(8)));
         KPADStatus k;
         int32_t e = 0;
         if (local_read(c, raw, 32, &e) <= 0 || e) continue;
         memcpy(&k, raw, WII_KPAD_STATUS_SIZE);
         if (k.extensionType != WPAD_EXT_CLASSIC && k.extensionType != WPAD_EXT_MPLUS_CLASSIC) continue;
         hold |= k.classic.hold;
         if (stick_used(&k.classic.leftStick)) { x = k.classic.leftStick.x; y = k.classic.leftStick.y; }
      }
      x = x > 1 ? 1 : x < -1 ? -1 : x;
      y = y > 1 ? 1 : y < -1 ? -1 : y;
      port_sync_inputs((uint16_t)hold, x, y, both);
   }
   KPADStatus s;
   nothing_pressed(&s, WPAD_EXT_CLASSIC);
   uint32_t h = both[chan].hold;
   s.classic.hold = h;
   s.classic.trigger = h & ~before[chan];
   s.classic.release = before[chan] & ~h;
   s.classic.leftStick.x = both[chan].x / 100.0f;
   s.classic.leftStick.y = both[chan].y / 100.0f;
   before[chan] = h;
   memcpy(wiiBufs, &s, WII_KPAD_STATUS_SIZE);
   // The title screen, skipped here, is where the game starts to look at the type of controller
   uint32_t *wiipad = (uint32_t *)(wiiBufs - 0x320), *adapter = (uint32_t *)((uint8_t *)wiipad - 0xA98 - 0x2608 * chan);
   if (wiipad[0x314 / 4] == 4) { wiipad[0x318 / 4] = 4; adapter[0xA88 / 4 + chan] = 5; adapter[0xA74 / 4] = 1; }
   return 1;
}

void wii_KPADEnableDPD(int32_t chan)
{
   if (chan >= 0 && chan < NUM_CHAN) sDpdEnabled[chan] = 1;
   if (phys(chan) >= 0) KPADEnableDPD((KPADChan)phys(chan));
}

void wii_KPADDisableDPD(int32_t chan)
{
   if (chan >= 0 && chan < NUM_CHAN) sDpdEnabled[chan] = 0;
   if (phys(chan) >= 0) KPADDisableDPD((KPADChan)phys(chan));
}

void wii_KPADDisableMpls(int32_t chan) { if (phys(chan) >= 0) KPADDisableMpls((KPADChan)phys(chan)); }
uint8_t wii_KPADGetMplsStatus(int32_t chan) { return phys(chan) >= 0 ? KPADGetMplsStatus((KPADChan)phys(chan)) : 0; }

// ---------------------------------------------------------------------------------------
// WPAD
// ---------------------------------------------------------------------------------------
void wii_WPADRegisterAllocator(void *alloc, void *free) {}

int32_t wii_WPADProbe(int32_t chan, uint32_t *type)
{
   WPADExtensionType ext = WPAD_EXT_DEV_NOT_FOUND;
   int32_t r = phys(chan) >= 0 ? WPADProbe((WPADChan)phys(chan), &ext) : -1;
   uint32_t t = wii_ext(ext);
   if (r == 0) { told(chan, t); sMoved[chan] = 0; }
   if (port_sync) { int there = chan >= 0 && chan < port_sync_players(); r = there ? 0 : -1; t = there ? WPAD_EXT_CLASSIC : WPAD_EXT_DEV_NOT_FOUND; if (type) *type = t; return r; }
   if (chan == sPadChan) { r = 0; t = pad_nunchuk() ? WPAD_EXT_NUNCHUK : WPAD_EXT_CLASSIC; } // GamePad
   if (type) *type = t;
   return r;
}

void *wii_WPADSetExtensionCallback(int32_t chan, void *cb)
{
   if (chan < 0 || chan >= NUM_CHAN) return NULL;
   void *old = sExtensionCb[chan];
   sExtensionCb[chan] = cb;
   sTold[chan] = -1;
   if (cb) WPADSetExtensionCallback((WPADChan)chan, extension_cb); // stays: extension_cb looks at the game's
   if (cb && phys(chan) >= 0) WPADSetExtensionCallback((WPADChan)phys(chan), extension_cb);
   if (port_sync) { if (cb && chan >= 0 && chan < port_sync_players()) game_call(cb, (uint32_t)chan, WPAD_EXT_CLASSIC, 0); return old; }
   if (chan == sPadChan && cb) game_call(cb, (uint32_t)chan, pad_nunchuk() ? WPAD_EXT_NUNCHUK : WPAD_EXT_CLASSIC, 0); // GamePad
   return old;
}

void wii_WPADDisconnect(int32_t chan) { if (phys(chan) >= 0) WPADDisconnect((WPADChan)phys(chan)); }
void wii_WPADControlMotor(int32_t chan, uint32_t cmd)
{
   if (port_controls[CONTROL_RUMBLE] || is_off(chan)) cmd = 0; // "Vibration: Off"
   if (sBuzzEnd && ((sBuzzPhys >= 0 && phys(chan) == sBuzzPhys) || (sBuzzPad && chan == sPadChan))) return; // buzz() has it
   if (phys(chan) >= 0) WPADControlMotor((WPADChan)phys(chan), cmd != 0);
   if (chan != sPadChan) return;
   static int on;
   int want = cmd != 0;
   if (want == on) return;
   on = want;
   if (on) {
      static uint8_t pattern[15] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
      VPADControlMotor(VPAD_CHAN_0, pattern, 120);
   } else {
      VPADStopMotor(VPAD_CHAN_0);
   }
}
int wii_WPADIsMotorEnabled(void) { return WPADIsMotorEnabled(); }
uint8_t wii_WPADGetSensorBarPosition(void) { return 0; } // sensor bar below the TV
int wii_WPADIsDpdEnabled(int32_t chan) { return (chan >= 0 && chan < NUM_CHAN) ? sDpdEnabled[chan] : 0; }

int32_t wii_WPADGetInfoAsync(int32_t chan, WPADInfo *info, void *cb)
{
   if (chan < 0 || chan >= NUM_CHAN) return -1;
   sInfoCb[chan] = cb;
   if (chan == sPadChan) { // GamePad: a healthy remote with a Nunchuk
      if (info) { memset(info, 0, sizeof(*info)); info->extensionAttached = 1; info->batteryLevel = 4; info->led = (uint8_t)(1 << chan); }
      if (cb) game_call(cb, (uint32_t)chan, WPAD_ERROR_NONE, 0);
      return 0;
   }
   return WPADGetInfoAsync((WPADChan)phys(chan), info, cb ? info_cb : NULL);
}
