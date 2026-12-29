// Draws the GamePad's own screen (padscreen.c says what is on it). All its parts and letters are in one picture in
// own.hd, made by edition/art/pad_screen.py, which also makes gx_pad_tab.h; so it is one draw. "nopadscreen" in port.cfg
// leaves it out. Included by gx_render.c.
#include <math.h>
#include "gx_pad_tab.h"
#define PAD_ID 0x57495041u // the picture's "hash" in own.hd
#define PAD_QUADS 700

typedef struct { float pos[4], col[4]; } PadVertex;
static int sPadPicture = -1, sPadPictureTv = -1, uPadTex;
#define PAD_TV_ID 0x57495051u // the same, one and a half times as large: for the TV, in the menus (edition/art/pad_tv.py)
static int sPadOnTv;
static PadVertex *sPadVerts, *sPadV; // for 4 frames; the current one
static int sPadN;

static void pad_init(void) // render thread, after hd_init
{
   for (uint32_t i = 0; i < sHdCount; i++)
      if (sHdFile[i].own && sHdFile[i].hash[0] == PAD_ID) {
         if (sHdFile[i].hash[1] == PAD_CHECK) sPadPicture = (int)i;
         else WHBLogPrintf("[pad screen] own.hd is of another version");
      }
   for (uint32_t i = 0; i < sHdCount; i++) if (sHdFile[i].own && sHdFile[i].hash[0] == PAD_TV_ID && sHdFile[i].hash[1] == PAD_CHECK) sPadPictureTv = (int)i;
   if (sHavePad && sPadPicture >= 0 && !port_cfg("nopadscreen")) sPadVerts = MEMAllocFromDefaultHeapEx(4 * 6 * PAD_QUADS * sizeof(PadVertex), 256);
   if (!sPadVerts) {
      WHBLogPrintf("[pad screen] none (shader %d, picture %d)", sHavePad, sPadPicture);
      port_pad_no_screen();
      return;
   }
   WHBGfxInitShaderAttribute(&sPad, "aPos", 0, offsetof(PadVertex, pos), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   WHBGfxInitShaderAttribute(&sPad, "aCol", 0, offsetof(PadVertex, col), GX2_ATTRIB_FORMAT_FLOAT_32_32_32_32);
   WHBGfxInitFetchShader(&sPad);
   uPadTex = sampler_loc(sPad.pixelShader, "uPad");
   hd_use((uint32_t)sPadPicture * 2 + 1, 0);
   WHBLogPrintf("[pad screen] ready");
}

// ---------------------------------------------------------------------------------------
// Parts and letters. Places are in points of the GamePad, 854 x 480.
// ---------------------------------------------------------------------------------------
typedef struct { float sx, sy, angle; uint32_t rgb; float alpha; } PadLook; // size, turned (degrees, clockwise), coloured
static const PadLook kAsIs = {1, 1, 0, 0xFFFFFF, 1};

// A piece of the picture, with its point ox, oy at x, y
static void pad_piece(float u, float v, float w, float h, float ox, float oy, float x, float y, const PadLook *k)
{
   static const uint8_t corner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
   if (sPadN >= PAD_QUADS || k->alpha <= 0) return;
   PadVertex *q = sPadV + 6 * sPadN++;
   float c = 1, s = 0;
   if (k->angle) { c = cosf(k->angle * 0.017453293f); s = sinf(k->angle * 0.017453293f); }
   for (int i = 0; i < 6; i++, q++) {
      float a = corner[i][0] * w, b = corner[i][1] * h, dx = (a - ox) * k->sx, dy = (b - oy) * k->sy;
      q->pos[0] = (x + dx * c - dy * s) / 427.0f - 1.0f;
      q->pos[1] = 1.0f - (y + dx * s + dy * c) / 240.0f;
      q->pos[2] = (u + a) / PAD_W;
      q->pos[3] = (v + b) / PAD_H;
      q->col[0] = (float)(k->rgb >> 16 & 255) / 255.0f;
      q->col[1] = (float)(k->rgb >> 8 & 255) / 255.0f;
      q->col[2] = (float)(k->rgb & 255) / 255.0f;
      q->col[3] = k->alpha;
   }
}

static void pad_look(int part, float x, float y, PadLook k)
{
   pad_piece(kPad[part].x, kPad[part].y, kPad[part].w, kPad[part].h, kPad[part].ox, kPad[part].oy, x, y, &k);
}
static void pad_part(int part, float x, float y) { pad_look(part, x, y, kAsIs); }
static void pad_sized(int part, float x, float y, float size, float alpha) { pad_look(part, x, y, (PadLook){size, size, 0, 0xFFFFFF, alpha}); }

static int pad_letter(int font, uint32_t code)
{
   int a = kPadFonts[font].first, b = a + kPadFonts[font].count;
   while (a < b) {
      int m = (a + b) / 2;
      if (kPadLetters[m].code == code) return m;
      if (kPadLetters[m].code < code) a = m + 1; else b = m;
   }
   return -1;
}

#define NO_EDGE 0xFFFFFFFFu
// The game's font. y: the top of a capital, size: its height; at: 0 x is the left, 0.5 the middle. Made smaller when it
// is wider than max (0: no matter). Returns the width.
static float pad_write(const uint16_t *t, float x, float y, float size, uint32_t rgb, uint32_t edge, float at, float max)
{
   if (!t) return 0;
   int font = size < 18 ? 0 : 1;
   if (size > 30) { // the large letters are digits only
      font = 2;
      for (const uint16_t *p = t; *p; p++) if (pad_letter(2, *p) < 0) font = 1;
   }
   float z = 1, wide = 0;
   for (const uint16_t *p = t; *p; p++) {
      int g = pad_letter(font, *p);
      wide += g < 0 ? PAD_SPACE * kPadFonts[font].size : kPadLetters[g].next;
   }
   z = size / kPadFonts[font].size;
   if (max > 0 && wide * z > max) { y += size * (1 - max / (wide * z)) / 2; z = max / wide; }
   x -= wide * z * at;
   for (int layer = edge == NO_EDGE ? 1 : 0; layer < 2; layer++) {
      PadLook k = {z, z, 0, layer ? rgb : edge, 1};
      float q = x;
      for (const uint16_t *p = t; *p; p++) {
         int g = pad_letter(font, *p);
         if (g < 0) { q += PAD_SPACE * kPadFonts[font].size * z; continue; }
         float gx = q + kPadLetters[g].dx * z, gy = y + kPadLetters[g].dy * z;
         if (z == 1) { gx = floorf(gx + 0.5f); gy = floorf(gy + 0.5f); }
         pad_piece(layer ? kPadLetters[g].x : kPadLetters[g].ex, layer ? kPadLetters[g].y : kPadLetters[g].ey, kPadLetters[g].w, kPadLetters[g].h, 0, 0, gx, gy, &k);
         q += kPadLetters[g].next * z;
      }
   }
   return wide * z;
}

static const uint16_t *pad_ascii(const char *s) // until the next call
{
   static uint16_t t[48];
   int i = 0;
   for (; s[i] && i < 47; i++) t[i] = (uint8_t)s[i];
   t[i] = 0;
   return t;
}
static const uint16_t *pad_number(int n)
{
   char s[16];
   snprintf(s, sizeof(s), "%d", n);
   return pad_ascii(s);
}

enum { T_PICTURE = 9320, T_PAUSE, T_SCREEN, T_LUMS, T_ELECTOONS, T_OF, T_FOUND, T_PRESS, T_BUTTON, T_LANGUAGE = 9104 }; // loc_patch.py
static const uint16_t *pad_words(uint32_t id)
{
   static const char *const english[] = {"Game picture", "Pause", "GamePad screen", "Lums", "Electoons", "of", "Found", "Press", "a button"};
   const uint16_t *t = port_text_of(id);
   if (t) return t;
   return id == T_LANGUAGE ? pad_ascii("Language") : id >= T_PICTURE && id <= T_BUTTON ? pad_ascii(english[id - T_PICTURE]) : NULL;
}

// ---------------------------------------------------------------------------------------
// What moves
// ---------------------------------------------------------------------------------------
#define FLY 0.35f        // a Lum on its way to the counter
#define HAPPY 0.55f      // how long the Lum on the screen is glad with it
#define CROWN 3.0f       // and wears the king's crown
#define JUMP 0.75f       // an Electoon on its way to the medallion
#define SPARKS 8
static struct {
   int known;            // PadInfo.starts these are about
   uint32_t kings, won, tag;
   int real, lums;       // the counter, and what it shows: behind by what is still flying
   struct { double from; int lums; } spark[SPARKS];
   int sparks;
   double start, lum, king, goal[3], electoon[8]; // when it last happened
} sMove;

static void pad_follow(const PadInfo *p, double now)
{
   int fresh = sMove.known != (int)p->starts + 1 || sMove.tag != p->tag;
   if (fresh) {
      memset(&sMove, 0, sizeof(sMove));
      sMove.known = (int)p->starts + 1;
      sMove.tag = p->tag;
      sMove.start = now;
      sMove.kings = p->kings;
      sMove.won = p->won;
      sMove.lum = sMove.king = -99;
      for (int i = 0; i < 3; i++) sMove.goal[i] = -99;
      for (int i = 0; i < 8; i++) sMove.electoon[i] = -99;
   }
   int more = p->lums - sMove.real;
   if (fresh || !p->name || more < 0 || more > 30 || now < sMove.start + 0.5) { // not collected: a level begins, or goes back to a checkpoint
      sMove.real = sMove.lums = p->lums;
      sMove.sparks = 0;
   } else if (more > 0) {
      sMove.real = p->lums;
      if (sMove.sparks == SPARKS || (sMove.sparks && now - sMove.spark[sMove.sparks - 1].from < 0.05)) {
         sMove.spark[sMove.sparks - 1].lums += more;
      } else {
         sMove.spark[sMove.sparks].from = now;
         sMove.spark[sMove.sparks++].lums = more;
      }
   }
   while (sMove.sparks && now - sMove.spark[0].from >= FLY) { // there
      int was = sMove.lums;
      sMove.lums += sMove.spark[0].lums;
      sMove.lum = now;
      for (int i = 0; i < 3; i++) if (p->goal[i] && was < p->goal[i] && sMove.lums >= p->goal[i]) {
         sMove.goal[i] = now;
         WHBLogPrintf("[pad screen] goal %d reached", p->goal[i]);
      }
      memmove(sMove.spark, sMove.spark + 1, sizeof(sMove.spark[0]) * (size_t)--sMove.sparks);
   }
   if (p->kings != sMove.kings) { sMove.kings = p->kings; sMove.king = now + FLY; WHBLogPrintf("[pad screen] Lum King, %d Lums", p->lums); }
   uint32_t won = p->won & ~sMove.won;
   sMove.won = p->won;
   if (now > sMove.start + 1.5) for (int i = 0; i < 8; i++) if (won >> i & 1) { sMove.electoon[i] = now; WHBLogPrintf("[pad screen] Electoon in place %d", i); }
}

static float pad_wave(double t, float seconds) { return sinf((float)(fmod(t, seconds) / seconds) * 6.2831853f); }

static void pad_draw_lum(float cx, float cy, double now)
{
   float d = (float)(now - sMove.lum) * 20, bob = 3 * pad_wave(now, 1), hop = 0, squash = 0.025f * pad_wave(now, 1), turn = 0;
   int king = now >= sMove.king && now < sMove.king + CROWN, happy = king || d < HAPPY * 20;
   if (d < 8) { hop = 7 * sinf(3.14159f * d / 8); squash = 0.16f * cosf(0.785398f * d) * (1 - d / 8); }
   if (happy) turn = 7 * pad_wave(now, king ? 0.8f : 0.5f);
   float flap = happy ? 24 * pad_wave(now, 0.2f) : 9 * pad_wave(now, 0.5f);
   float glow = 0.8f + (d < 11 ? 0.2f * (1 - d / 11) : 0) + (king ? 0.12f + 0.05f * pad_wave(now, 0.6f) : 0);
   pad_sized(PAD_GLOW, cx, cy - hop, glow, happy ? 1 : 0.7f);
   PadLook k = {1 + squash, 1 - squash, turn, 0xFFFFFF, 1};
   float y = cy + bob - hop, c = cosf(turn * 0.0174533f), s = sinf(turn * 0.0174533f), wx = 10 * k.sx, wy = -24 * k.sy;
   PadLook l = k, r = k;
   l.angle += -10 - flap;
   r.angle += 10 + flap;
   pad_look(PAD_WING_L, cx - wx * c - wy * s, y - wx * s + wy * c, l);
   pad_look(PAD_WING_R, cx + wx * c - wy * s, y + wx * s + wy * c, r);
   pad_look(king ? PAD_LUM_KING : happy ? PAD_LUM_HAPPY : PAD_LUM, cx, y, k);
   for (int i = 0; i < sMove.sparks; i++) {
      float q = 1 - (float)(now - sMove.spark[i].from) / FLY;
      if (q >= 0) pad_part(PAD_SPARK, cx + 320 * q, cy - 50 * sinf(3.14159f * q));
   }
}

// Something reached: rays of light around it, for t from 0 to 1
static void pad_burst(float x, float y, float t, float size)
{
   if (t < 0 || t >= 1) return;
   pad_sized(PAD_GLOW, x, y, size * (0.4f + 0.7f * t), 1 - t);
   for (int i = 0; i < 8; i++) {
      float a = 0.785398f * (float)i + 0.4f, r = size * 62 * (1 - (1 - t) * (1 - t));
      pad_sized(PAD_SPARK, x + r * cosf(a), y + r * sinf(a), 0.8f * (1 - t), 1 - t * t);
   }
}

// ---------------------------------------------------------------------------------------
// The screen
// ---------------------------------------------------------------------------------------
#define DARK 0x7A2A00
#define EDGE 0x5A0000

static void pad_draw_bar(const PadInfo *p, double now)
{
   const float X = 42, Y = 226, W = 344;
   static const float place[4][3] = {{0}, {0.97f}, {0.55f, 0.97f}, {0.42f, 0.75f, 0.97f}};
   int which[3], n = 0;
   for (int i = 0; i < 3; i++) if (p->goal[i] > (n ? p->goal[which[n - 1]] : 0)) which[n++] = i;
   if (!n) return;
   float at = 0, from = 0;
   int low = 0;
   for (int i = 0; i < n; i++) { // the goals are not as far apart on the bar as in Lums
      int g = p->goal[which[i]];
      if (sMove.lums >= g) at = place[n][i];
      else { at = from + (place[n][i] - from) * (float)(sMove.lums - low) / (float)(g - low); break; }
      from = place[n][i]; low = g;
      if (i == n - 1) at = 1;
   }
   pad_part(PAD_BAR, X, Y);
   float fill = (W - 8) * at;
   if (fill > 0) {
      if (fill < 14) fill = 14;
      const float u = kPad[PAD_FILL].x, v = kPad[PAD_FILL].y, w = kPad[PAD_FILL].w, h = kPad[PAD_FILL].h;
      pad_piece(u, v, fill - 7 + 1, h, 1, 1, X + 4, Y + 4, &kAsIs);
      pad_piece(u + w - 8, v, 8, h, 0, 1, X + 4 + fill - 7, Y + 4, &kAsIs); // its round end
   }
   for (int i = 0; i < n; i++) {
      int g = p->goal[which[i]], medal = which[i] == 2, there = sMove.lums >= g;
      float x = floorf(X + W * place[n][i]), y = Y + 11, t = (float)(now - sMove.goal[which[i]]) / 0.7f, size = 1;
      if (t < 1) size = 1 + 0.55f * sinf(3.14159f * t) + 0.12f * sinf(9.42478f * t);
      pad_burst(x, y, t, 0.8f);
      pad_sized(medal ? (there ? PAD_LUMMEDAL : PAD_LUMMEDAL_OFF) : there ? PAD_ELECTOON_S : PAD_ELECTOON_OFF, x, y, size, 1);
      pad_write(pad_number(g), x, Y + 37, 13, DARK, NO_EDGE, 0.5f, 0);
   }
}

// jumping: only the Electoons on their way, which go over everything else; otherwise all but those
static void pad_draw_medal(const PadInfo *p, double now, int jumping)
{
   // the holes, from the middle: for cages, Lums, time
   static const float six[3][3][2] = {{{1.4f, -41.5f}, {-38.6f, -13.9f}, {40.2f, -12.6f}}, {{-22.1f, 32.4f}, {26.7f, 35.6f}}, {{1.6f, -2.1f}}};
   static const float three[3][3][2] = {{{2.9f, -39.1f}}, {{-36.1f, 14.3f}, {32.5f, 21.1f}}, {{0, 0}}};
   static const uint8_t group[4] = {0, 2, 1, 0}, room[2][3] = {{1, 2, 0}, {3, 2, 1}};
   const float X = 542, Y = 193;
   int big = p->slots > 3, used[3] = {0}, count = 0;
   if (!jumping) pad_part(big ? PAD_MEDAL6 : PAD_MEDAL3, X, Y);
   for (int i = 0; i < p->slots; i++) {
      int g = group[p->kind[i] & 3], k = used[g]++;
      if (!(p->won >> i & 1) || k >= room[big][g]) continue;
      const float *hole = big ? six[g][k] : three[g][k];
      float x = X + hole[0], y = Y + hole[1], t = (float)(now - sMove.electoon[i]) / JUMP;
      if ((t < 1.6f) != jumping) continue;
      if (t >= 1 && t < 1.6f) { // landed: it bounces a little
         float b = (t - 1) / 0.6f, q = 0.22f * cosf(9.42478f * b) * (1 - b);
         pad_burst(x, y, b, 0.8f);
         pad_look(PAD_ELECTOON_S, x, y, (PadLook){1 + q, 1 - q, 0, 0xFFFFFF, 1});
      } else if (t < 1) {
         float s = 1.25f - 0.82f * t, fx = 700, fy = 330;
         pad_look(PAD_ELECTOON, fx + (x - fx) * t, fy + (y - fy) * t - 130 * sinf(3.14159f * t), (PadLook){s, s, -360 * (1 - t), 0xFFFFFF, 1});
      } else {
         pad_part(PAD_ELECTOON_S, floorf(x + 0.5f), floorf(y + 0.5f));
      }
   }
   if (jumping) return;
   for (int i = 0; i < p->slots; i++) count += (p->won >> i & 1) && now - sMove.electoon[i] >= JUMP;
   float w = pad_write(pad_number(count), 648, 114, 46, 0xFF8FD8, 0x6A0A52, 0, 0);
   w = 648 + w + 14;
   if (w < 706) w = 706;
   w += pad_write(pad_words(T_OF), w, 136, 23, DARK, NO_EDGE, 0, 0) + 8;
   pad_write(pad_number(p->slots), w, 136, 23, DARK, NO_EDGE, 0, 0);
}

#include "lobby.h"
static int pad_head(uint32_t who)
{
   static const struct { uint32_t id; uint8_t head; } heads[] = {
      {0xB223CCE9u, PAD_HEAD_RAYMAN_A1}, {0x3222498Eu, PAD_HEAD_RAYMAN_A2}, {0xDD4A3107u, PAD_HEAD_RAYMAN_A3},
      {0x25470236u, PAD_HEAD_GLOBOX_A1}, {0x91E347D6u, PAD_HEAD_GLOBOX_A2}, {0xED913B65u, PAD_HEAD_GLOBOX_A3},
      {0xE4C24A87u, PAD_HEAD_TEENSY_A1}, {0x33DA5C7Au, PAD_HEAD_TEENSY_A2}, {0x7B3B573Bu, PAD_HEAD_TEENSY_A2}, // teensy, teensy_mago, teensy_a2
      {0xC935346Du, PAD_HEAD_TEENSY_A3}, {0xBF748AC5u, PAD_HEAD_TEENSY_A4}, {0x4C48ED29u, PAD_HEAD_TEENSY_A5},
      {0x3CC3E54Du, PAD_HEAD_TEENSY_A6}, {0x8783D7D0u, PAD_HEAD_TEENSY_A7}, {0x6191D1D3u, PAD_HEAD_TEENSY_A8},
      {0xD1B2A380u, PAD_HEAD_TEENSY_A9}, {0x99141D4Eu, PAD_HEAD_TEENSY_A10}};
   for (unsigned i = 0; i < sizeof(heads) / sizeof(heads[0]); i++) if (heads[i].id == who) return heads[i].head;
   for (int i = CHARACTERS; i < CHARACTERS + port_extras; i++) if (port_character_id(i) == who) return pad_head(kCharacters[port_character_like(i)]);
   static uint32_t logged;
   if (who != logged) { logged = who; WHBLogPrintf("[pad screen] no head for character %08X", (unsigned)who); }
   return -1;
}

static void pad_draw_players(const PadInfo *p)
{
   static const int8_t pads[6] = {-1, PAD_HAS_GAMEPAD, PAD_HAS_REMOTE, PAD_HAS_NUNCHUK, PAD_HAS_CLASSIC, PAD_HAS_PRO}; // port_player_has
   for (int i = 0; i < 4; i++) {
      float x = 18 + 206 * (float)i;
      char name[4] = {'P', (char)('1' + i), 0};
      if (!p->players[i].playing) {
         pad_look(PAD_NOPLAYER, x, 308, (PadLook){1, 1, 0, 0xFFFFFF, 0.6f});
         pad_write(pad_ascii(name), x + 96, 322, 22, 0x9FC9BD, NO_EDGE, 0.5f, 0);
         pad_write(pad_words(T_PRESS), x + 96, 352, 13, 0x9FC9BD, NO_EDGE, 0.5f, 170);
         pad_write(pad_words(T_BUTTON), x + 96, 372, 13, 0x9FC9BD, NO_EDGE, 0.5f, 170);
         continue;
      }
      pad_part(PAD_PLAYER0 + i, x, 308);
      int head = pad_head(p->players[i].who), has = p->players[i].has < 6 ? pads[p->players[i].has] : -1;
      if (head >= 0) pad_part(head, x + 48, 354);
      pad_write(pad_ascii(name), x + 98, 318, 20, 0xFFFFFF, EDGE, 0, 0);
      if (has >= 0) pad_part(has, x + 97, 343);
   }
}

extern int port_net; // net.h
static const uint16_t *menu_dream_word(void); // gx_menu.h
static void pad_draw_button(int i, uint32_t text, int down)
{
   float x = 18 + 278 * (float)i, z = down ? 0.95f : 1;
   PadLook k = {z, z, 0, down ? 0xD0C0B0 : 0xFFFFFF, 1};
   pad_look(PAD_BUTTON0 + i, x + 131 * (1 - z), 416 + 25 * (1 - z), k);
   pad_write(text == T_LANGUAGE && !port_net ? menu_dream_word() : pad_words(text), x + 131, 430, 22, 0xFFFFFF, EDGE, 0.5f, 236);
}

static uint32_t pad_world_colour(uint32_t world)
{
   static const struct { uint32_t id, rgb; } worlds[] = {
      {0xA59FB0C9u, 0x43EBBD}, {0x9031C476u, 0x6FE36A}, // the jungle: ju_a, ju_b
      {0x1D1B3BA9u, 0xFFB24A}, {0xCCAC235Au, 0xFF8F4E}, // the desert: mu
      {0x0084AE6Bu, 0x8FDCFF}, {0x6668EB7Fu, 0xFF7A52}, // ice and fire: fo
      {0xA2FCB2F6u, 0x4FC4FF}, {0xB504D874u, 0x4A9CFF}, // the sea: oc
      {0xDF474BC7u, 0xB9A4FF}, {0x3C44DAA9u, 0xD69BE8}};// the mountain: mo
   for (unsigned i = 0; i < sizeof(worlds) / sizeof(worlds[0]); i++) if (worlds[i].id == world) return worlds[i].rgb;
   return 0x43EBBD;
}

static void pad_build(const PadInfo *p, double now)
{
   PadLook back = kAsIs;
   back.rgb = pad_world_colour(p->world);
   pad_piece(kPad[PAD_SHADE].x, kPad[PAD_SHADE].y, 854, 480, 0, 0, 0, 0, &back);
   if (p->name) {
      pad_part(PAD_TITLE, 18, 14);
      pad_write(port_text_of(p->name), 38, 23, 25, 0xFFFFFF, EDGE, 0, 520);
      pad_write(port_text_of(p->worldName), 39, 56, 13, 0xFFB52E, NO_EDGE, 0, 520);
      pad_part(PAD_TIME, 598, 14);
      char s[16];
      int t = p->seconds < 0 ? 0 : p->seconds;
      snprintf(s, sizeof(s), t < 6000 ? "%02d:%02d" : "%d:%02d", t / 60, t % 60);
      pad_write(pad_ascii(s), 676, 27, 34, 0xFFFFFF, EDGE, 0, 146);
   } else {
      pad_part(PAD_TITLE, 147, 14);
      pad_write(pad_ascii("Rayman Origins"), 427, 32, 25, 0xFFFFFF, EDGE, 0.5f, 520);
   }
   pad_part(PAD_PANELA, 18, 92);
   if (p->name) {
      int goals = p->goal[0] || p->goal[1] || p->goal[2];
      float y = goals ? 0 : 28, d = (float)(now - sMove.lum) * 20, z = d < 6 ? 1 + 0.16f * (1 - d / 6) : 1;
      pad_draw_lum(88, 160 + y, now);
      float w = pad_write(pad_number(sMove.lums), 148 - 74 * (z - 1), 118 + y - 28 * (z - 1), 56 * z, 0xFFD21F, DARK, 0, 0) / z;
      pad_write(pad_words(T_LUMS), w > 140 ? 164 + w : 312, 148 + y, 25, DARK, NO_EDGE, 0, 408 - (w > 140 ? 164 + w : 312));
      pad_draw_bar(p, now);
   } else {
      pad_draw_lum(218, 142, now);
      pad_part(PAD_LOGO, 218, 242);
   }
   pad_part(PAD_PANELB, 436, 92);
   if (p->name && p->slots) {
      pad_draw_medal(p, now, 0);
      pad_write(pad_words(T_ELECTOONS), 648, 180, 20, DARK, NO_EDGE, 0, 170);
      if (p->tooth) {
         pad_part(PAD_TOOTH, 650, 212);
         pad_write(pad_words(T_FOUND), 696, 236, 17, DARK, NO_EDGE, 0, 124);
      }
   } else { // all of them
      pad_sized(PAD_ELECTOON, 520, 192 + 3 * pad_wave(now, 1.6f), 1.2f, 1);
      pad_write(pad_number(p->total), 598, 142, 56, 0xFF8FD8, 0x6A0A52, 0, 220);
      pad_write(pad_words(T_ELECTOONS), 600, 218, 23, DARK, NO_EDGE, 0, 220);
   }
   pad_draw_players(p);
   if (p->name && p->slots) pad_draw_medal(p, now, 1);
   int down = port_pad_down;
   pad_draw_button(0, T_PICTURE, down == 0);
   pad_draw_button(1, T_PAUSE, down == 1);
   pad_draw_button(2, T_LANGUAGE, down == 2);
}

static int sZoomNow;
static void zoom_own(const GX2Texture *t, const PadVertex *q, int quads, int tv);
static void pad_submit(GX2Texture *t, PadVertex *verts, int quads)
{
   if (sPadOnTv && sPadPictureTv >= 0 && t == hd_use((uint32_t)sPadPicture * 2 + 1, sFrame)) {
      GX2Texture *large = hd_use((uint32_t)sPadPictureTv * 2 + 1, sFrame);
      if (large) t = large;
   }
   if (sZoomNow && t != &sShowTex[0]) zoom_own(t, verts, quads, sPadOnTv);
   uint32_t bytes = (uint32_t)quads * 6 * sizeof(PadVertex);
   DCFlushRange(verts, bytes);
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, verts, bytes);
   const WHBGfxShaderGroup *g = t == &sShowTex[0] ? &sShow : &sPad; // the moving picture has a shader of its own
   GX2SetShaderMode(g->vertexShader->mode);
   GX2SetFetchShader(&g->fetchShader);
   GX2SetVertexShader(g->vertexShader);
   GX2SetPixelShader(g->pixelShader);
   GX2Sampler smp;
   GX2InitSampler(&smp, GX2_TEX_CLAMP_MODE_CLAMP, GX2_TEX_XY_FILTER_MODE_LINEAR);
   if (g == &sShow) {
      int y = sampler_loc(g->pixelShader, "uLuma"), c = sampler_loc(g->pixelShader, "uChroma");
      GX2SetPixelTexture(&sShowTex[0], (uint32_t)y);
      GX2SetPixelSampler(&smp, (uint32_t)y);
      GX2SetPixelTexture(&sShowTex[1], (uint32_t)c);
      GX2SetPixelSampler(&smp, (uint32_t)c);
   } else {
      GX2SetPixelTexture(t, (uint32_t)uPadTex);
      GX2SetPixelSampler(&smp, (uint32_t)uPadTex);
   }
   GX2SetColorControl(GX2_LOGIC_OP_COPY, 1, FALSE, TRUE);
   GX2SetBlendControl(GX2_RENDER_TARGET_0, GX2_BLEND_MODE_SRC_ALPHA, GX2_BLEND_MODE_INV_SRC_ALPHA, GX2_BLEND_COMBINE_MODE_ADD, FALSE,
                      GX2_BLEND_MODE_ZERO, GX2_BLEND_MODE_ONE, GX2_BLEND_COMBINE_MODE_ADD);
   GX2SetTargetChannelMasks(GX2_CHANNEL_MASK_RGBA, 0, 0, 0, 0, 0, 0, 0);
   GX2SetDepthOnlyControl(FALSE, FALSE, GX2_COMPARE_FUNC_ALWAYS);
   GX2SetCullOnlyControl(GX2_FRONT_FACE_CCW, FALSE, FALSE);
   GX2SetAttribBuffer(0, bytes, sizeof(PadVertex), verts);
   GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, (uint32_t)quads * 6, 0, 1);
}

// On the GamePad, whose buffer is bound. Returns whether the own screen was drawn; if not, the game's picture goes there,
// and pad_draw(1) after it draws the button to come here.
static int pad_draw(int hint)
{
   if (!sPadVerts || (hint ? OSGetTime() >= port_pad_hint : !port_pad_screen())) return 0;
   GX2Texture *t = hd_use((uint32_t)sPadPicture * 2 + 1, sFrame);
   if (!t) return 0;
   static uint32_t ring;
   sPadV = sPadVerts + 6 * PAD_QUADS * (ring++ & 3);
   sPadN = 0;
   if (hint) {
      pad_draw_button(1, T_SCREEN, 0);
   } else {
      static PadInfo info;
      port_pad_info(&info);
      double now = (double)OSTicksToMicroseconds(OSGetSystemTime()) / 1e6;
      pad_follow(&info, now);
      pad_build(&info, now);
   }
   pad_submit(t, sPadV, sPadN);
   return 1;
}

// ---------------------------------------------------------------------------------------
// "v1.2 is out!" over the game's picture, while its logo is on the screen (update.c, gx_banner.h)
// ---------------------------------------------------------------------------------------
#define NOTICE_QUADS 200
static void notice_draw(void) // after the game's picture, on the TV and on the GamePad; built once a frame
{
   static const uint16_t *const texts[LANGUAGES][2] = {{u" is out!", u"Run Update.bat on your PC"},
                                                       {u" est disponible !", u"Lance Update.bat sur ton PC"},
                                                       {u" ist da!", u"Starte Update.bat auf deinem PC"},
                                                       {u" ya está aquí!", u"Abre Update.bat en tu PC"},
                                                       {u" è disponibile!", u"Avvia Update.bat sul tuo PC"},
                                                       {u" is uit!", u"Start Update.bat op je pc"}};
   static PadVertex *verts;
   static uint32_t built = ~0u, from;
   static int quads;
   const char *v = port_update_version();
   if (!v || !sPadVerts || !sLogoFrame || sFrame - sLogoFrame > 3) { from = 0; return; }
   GX2Texture *t = hd_use((uint32_t)sPadPicture * 2 + 1, sFrame);
   if (!t) return;
   if (!verts && !(verts = MEMAllocFromDefaultHeapEx(4 * 6 * NOTICE_QUADS * sizeof(PadVertex), 256))) return;
   PadVertex *now = verts + 6 * NOTICE_QUADS * (sFrame & 3);
   if (built != sFrame) {
      built = sFrame;
      if (!from) { from = sFrame; WHBLogPrintf("[update] notice shown: %s", v); }
      uint32_t age = sFrame - from;
      float in = age < 20 ? (float)age / 20 : 1, y = 20 - 110 * (1 - in) * (1 - in); // slides in from above
      int l = port_language();
      uint16_t line[48];
      int n = 0;
      if (l == 3) line[n++] = 0xA1; // Spanish: an exclamation mark in front too
      for (; *v && n < 20; v++) line[n++] = (uint8_t)*v;
      for (const uint16_t *p = texts[l][0]; *p && n < 47; p++) line[n++] = *p;
      line[n] = 0;
      sPadV = now;
      sPadN = 0;
      pad_part(PAD_TITLE, 147, y);
      pad_write(line, 427, y + 9, 25, 0xFFFFFF, EDGE, 0.5f, 500);
      pad_write(texts[l][1], 427, y + 43, 13, 0xFFB52E, NO_EDGE, 0.5f, 500);
      quads = sPadN;
   }
   if (quads <= NOTICE_QUADS) pad_submit(t, now, quads);
}
