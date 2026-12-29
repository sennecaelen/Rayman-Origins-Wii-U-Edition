// Draws the online menu (lobby.c) on the TV and the GamePad, with the parts and letters of the GamePad's screen
// (gx_pad.h). Included by gx_render.c.
#include "lobby.h"
#include "net_levels.h"
#include "net_info.h"

enum { L_ROOM, L_PICK, L_LOOK, L_LEVEL, L_BOSS, L_CHEST, L_FLY, L_FIND, L_COUNT };
static const uint16_t *const kLobbyTexts[LANGUAGES][L_COUNT] = {
   {u"Room", u"Up and down: level   Left and right: world   A: go on", u"The maker of the room chooses the level   A: go on", u"Level", u"Boss fight", u"Catch the treasure chest", u"Flying on the mosquito", u"Electoons to find"},
   {u"Salle", u"Haut et bas : niveau   Gauche et droite : monde   A : continuer", u"Le créateur choisit le niveau   A : continuer", u"Niveau", u"Combat de boss", u"Attrape le coffre au trésor", u"Vol à dos de moustique", u"Électoons à trouver"},
   {u"Raum", u"Hoch und runter: Level   Links und rechts: Welt   A: weiter", u"Der Ersteller wählt das Level   A: weiter", u"Level", u"Bosskampf", u"Fang die Schatztruhe", u"Flug auf dem Moskito", u"Elektoons zu finden"},
   {u"Sala", u"Arriba y abajo: nivel   Izquierda y derecha: mundo   A: seguir", u"El creador elige el nivel   A: seguir", u"Nivel", u"Combate contra un jefe", u"Atrapa el cofre del tesoro", u"Vuelo en mosquito", u"Electoons por encontrar"},
   {u"Stanza", u"Su e giù: livello   Sinistra e destra: mondo   A: avanti", u"Il creatore sceglie il livello   A: avanti", u"Livello", u"Lotta col boss", u"Prendi il forziere", u"In volo sulla zanzara", u"Electoon da trovare"},
   {u"Kamer", u"Omhoog en omlaag: level   Links en rechts: wereld   A: verder", u"De maker kiest het level   A: verder", u"Level", u"Baasgevecht", u"Vang de schatkist", u"Vliegen op de mug", u"Electoons te vinden"}};

// ---------------------------------------------------------------------------------------
// The drawing goes in batches, one per picture: the menu's own, and the characters' (textures.hd).
// ---------------------------------------------------------------------------------------
#define LOBBY_QUADS 3600
#define LOBBY_BATCHES 160
static struct { GX2Texture *t; PadVertex *v; int quads; } sLobbyBatch[LOBBY_BATCHES];
static int sLobbyBatches, sLobbyUsed;
static GX2Texture *sLobbyOwn;
static PadVertex *sLobbyVerts;

static void lobby_end(GX2Texture *t) // what was drawn since the last time is a batch
{
   if (!sPadN) return;
   if (sLobbyBatches < LOBBY_BATCHES) {
      sLobbyBatch[sLobbyBatches].t = t;
      sLobbyBatch[sLobbyBatches].v = sPadV;
      sLobbyBatch[sLobbyBatches++].quads = sPadN;
      sPadV += 6 * sPadN;
      sLobbyUsed += sPadN;
   }
   sPadN = 0;
}

// ---------------------------------------------------------------------------------------
// The characters: lobby.bin, made from the user's game by art/lobby.py. Their pieces are placed for each frame, as the
// game does it, and drawn with the game's HD pictures.
// ---------------------------------------------------------------------------------------
typedef struct { uint16_t frames, back, fps; const uint32_t *at; const uint8_t *data; } Clip;
#define CLIPS 8 // standing, the pose, four dances, the dance at a freed cage, ready (only Rayman and those built like him; the others take the pose)
typedef struct { uint32_t id; int pictures, picture[8]; GX2Texture see[8]; Clip clip[CLIPS]; } Figure; // see: with their transparency
static Figure sFigure[FIGURES];
static int sFigures;

static const uint8_t *figure_read(Figure *f, const uint8_t *p, uint32_t i) // returns where the next one is
{
   {
      f->id = *(const uint32_t *)p;
      f->pictures = *(const uint16_t *)(p + 4);
      int many = *(const uint16_t *)(p + 6);
      if (f->pictures > 8) { f->pictures = 0; return NULL; }
      p += 8;
      for (int j = 0; j < f->pictures; j++, p += 4) {
         f->picture[j] = -1;
         for (uint32_t k = 0; k < sHdCount; k++) if (sHdFile[k].own != 1 && sHdFile[k].hash[0] == *(const uint32_t *)p) { f->picture[j] = (int)k; break; }
         if (f->picture[j] < 0) WHBLogPrintf("[lobby] character %u: picture %d is not in textures.hd", (unsigned)i, j);
      }
      for (int c = 0; c < many; c++) {
         const uint16_t *h = (const uint16_t *)p;
         Clip k = {h[0], h[1], h[2], (const uint32_t *)(p + 8), p + 8 + 4 * (h[0] + 1)};
         if (c < CLIPS) f->clip[c] = k;
         p = k.data + k.at[h[0]];
      }
   }
   return p;
}

static void figures_init(const uint8_t *p)
{
   if (memcmp(p, "RLB1", 4)) return;
   uint32_t n = *(const uint32_t *)(p + 4);
   p += 8;
   for (uint32_t i = 0; i < n && i < CHARACTERS; i++) {
      if (!(p = figure_read(&sFigure[i], p, i))) return;
      sFigures = (int)i + 1;
   }
   for (int i = 0; sFigures == CHARACTERS + i && i < port_extras; i++) { // the extra ones: those without clips move as the one they are like
      const Extra *e = (const Extra *)(port_extra + 8) + i;
      Figure *f = &sFigure[CHARACTERS + i];
      memset(f, 0, sizeof(*f));
      if (!figure_read(f, port_extra + e->at, (uint32_t)(CHARACTERS + i))) break;
      if (!f->clip[0].frames) memcpy(f->clip, sFigure[e->like].clip, sizeof(f->clip));
      sFigures++;
   }
   WHBLogPrintf("[lobby] %d characters", sFigures);
}

// who stands with their feet at x, y; t: seconds since this clip began; size: points per unit of the game; way: -1 looks left
static int figure_draw_of(Figure *f, int clip, double t, float x, float y, float size, float way, uint32_t rgb, float alpha)
{
   GX2Texture *tex[8];
   int all = 1;
   for (int i = 0; i < f->pictures; i++) {
      tex[i] = f->picture[i] >= 0 ? hd_use((uint32_t)f->picture[i] * 2 + 1, sFrame) : NULL;
      if (!tex[i]) { all = 0; continue; }
      if (f->see[i].surface.image != tex[i]->surface.image) { // the game takes colour and alpha apart (gx_hd.h)
         f->see[i] = *tex[i];
         f->see[i].compMap = 0x00010203;
         GX2InitTextureRegs(&f->see[i]);
      }
      tex[i] = &f->see[i];
   }
   if (!all) return 0;
   if (clip >= CLIPS || !f->clip[clip].frames) clip = f->clip[1].frames ? 1 : 0; // a lobby.bin from before the dances
   const Clip *c = &f->clip[clip];
   if (!c->frames) return 0;
   double at = t < 0 ? 0 : t * c->fps;
   int last = c->frames - 1;
   if (at > last) at = c->back + fmod(at - last, last - c->back + 1);
   int i = (int)at, j = i < last ? i + 1 : c->back;
   float u = (float)(at - i);
   const uint8_t *a = c->data + c->at[i], *b = c->data + c->at[j];
   int n = *(const uint16_t *)a, same = *(const uint16_t *)b == n;
   lobby_end(sLobbyOwn);
   GX2Texture *now = NULL;
   float cr = (float)(rgb >> 16 & 255) / 255.0f, cg = (float)(rgb >> 8 & 255) / 255.0f, cb = (float)(rgb & 255) / 255.0f;
   a += 4; b += 4;
   for (int k = 0; k < n; k++, a += 82, b += 82) {
      if (sLobbyUsed + sPadN + 4 > LOBBY_QUADS) break;
      if (tex[a[0]] != now) { lobby_end(now); now = tex[a[0]]; }
      int16_t pa[40], pb[40];
      memcpy(pa, a + 2, 80);
      memcpy(pb, b + 2, 80);
      float w = same && a[0] == b[0] && pa[2] == pb[2] && pa[3] == pb[3] ? u : 0; // another piece: no in-between
      float al = alpha * ((float)a[1] + ((float)b[1] - (float)a[1]) * w) / 255.0f;
      PadVertex p[10];
      for (int v = 0; v < 10; v++) {
         const int16_t *q = pa + 4 * v, *r = pb + 4 * v;
         float px = ((float)q[0] + (float)(r[0] - q[0]) * w) / 8192.0f, py = ((float)q[1] + (float)(r[1] - q[1]) * w) / 8192.0f;
         p[v] = (PadVertex){{(x + px * size * way) / 427.0f - 1, 1 - (y - py * size) / 240.0f, (float)(uint16_t)q[2] / 65535.0f, (float)(uint16_t)q[3] / 65535.0f}, {cr, cg, cb, al}};
      }
      for (int s = 0; s < 4; s++) {
         PadVertex *o = sPadV + 6 * sPadN++;
         const PadVertex *z = p + 2 * s;
         o[0] = z[0]; o[1] = z[1]; o[2] = z[2]; o[3] = z[2]; o[4] = z[1]; o[5] = z[3];
      }
   }
   lobby_end(now);
   return 1;
}
static int figure_draw(int who, int clip, double t, float x, float y, float size, float way, uint32_t rgb, float alpha)
{
   return who >= 0 && who < sFigures && alpha > 0.01f ? figure_draw_of(&sFigure[who], clip, t, x, y, size, way, rgb, alpha) : 0;
}

// ---------------------------------------------------------------------------------------
// The screens
// ---------------------------------------------------------------------------------------
#define FLOOR 356.0f

static void lobby_shadow(float x, float size, float alpha)
{
   pad_look(PAD_GLOW, x, FLOOR + 2, (PadLook){1.25f * size, 0.2f * size, 0, 0x000000, 0.8f * alpha});
}

static void lobby_beam(float x, float wide, float alpha) // a light from above
{
   for (int i = 0; i < 3; i++) {
      PadLook k = {wide * (0.55f + 0.25f * (float)i), 2.3f, 0, 0xFFF3C0, alpha * 0.20f};
      pad_look(PAD_GLOW, x, FLOOR - 150, k);
   }
}

static void lobby_sparks(float x, float y, float t) // when a character is chosen
{
   if (t < 0 || t > 1.1f) return;
   for (int i = 0; i < 18; i++) {
      float a = 6.2831853f * (float)i / 18 + 0.4f * (float)(i % 3), v = 150 + 40 * (float)(i * 7 % 5), z = (1.1f - t) * (0.5f + 0.15f * (float)(i % 4));
      pad_look(PAD_SPARK, x + cosf(a) * v * t, y + sinf(a) * v * 0.8f * t + 170 * t * t, (PadLook){z, z, 0, 0xFFFFFF, 1.1f - t});
   }
}

// ---------------------------------------------------------------------------------------
// The level's screen: the levels of its world, a moving picture of it (gx_show.h) and what there is
// to find
// ---------------------------------------------------------------------------------------
static void lobby_quad(float x, float y, float w, float h, float u, float v, float du, float dv, uint32_t rgb, float alpha)
{
   static const uint8_t corner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
   if (sPadN >= PAD_QUADS || alpha <= 0) return;
   PadVertex *q = sPadV + 6 * sPadN++;
   for (int i = 0; i < 6; i++)
      q[i] = (PadVertex){{(x + corner[i][0] * w) / 427.0f - 1, 1 - (y + corner[i][1] * h) / 240.0f, u + corner[i][0] * du, v + corner[i][1] * dv},
                         {(float)(rgb >> 16 & 255) / 255.0f, (float)(rgb >> 8 & 255) / 255.0f, (float)(rgb & 255) / 255.0f, alpha}};
}
static void lobby_box(float x, float y, float w, float h, uint32_t rgb, float alpha) // plain
{
   lobby_quad(x, y, w, h, (kPad[PAD_WHITE].x + kPad[PAD_WHITE].w / 2.0f) / PAD_W, (kPad[PAD_WHITE].y + kPad[PAD_WHITE].h / 2.0f) / PAD_H, 0, 0, rgb, alpha);
}

// A whole Lum, its wings going up and down behind it (as pad_draw_lum). flap: seconds for one beat
static void lobby_lum(float x, float y, float size, float turn, float flap, int happy, float alpha, double now)
{
   float beat = 22 * pad_wave(now, flap), q = 0.03f * pad_wave(now, 1.1f), c = cosf(turn * 0.0174533f), s = sinf(turn * 0.0174533f), wx = 10 * size, wy = -24 * size;
   PadLook k = {size * (1 + q), size * (1 - q), turn, 0xFFFFFF, alpha}, l = k, r = k;
   l.sx = l.sy = r.sx = r.sy = size * 1.25f; // so that they show at this size
   l.angle += -14 - beat;
   r.angle += 14 + beat;
   pad_sized(PAD_GLOW, x, y, size * 0.9f, 0.5f * alpha);
   pad_look(PAD_WING_L, x - wx * c - wy * s, y - wx * s + wy * c, l);
   pad_look(PAD_WING_R, x + wx * c - wy * s, y + wx * s + wy * c, r);
   pad_look(happy ? PAD_LUM_HAPPY : PAD_LUM, x, y, k);
}

static void lobby_level(int level, float x, float y, float w, float h, double now, double since)
{
   static int was = -1, at;
   static double began;
   if (was != level) { was = level; at = show_of(kLevels[level].tag); began = 0; }
   lobby_box(x - 5, y - 5, w + 10, h + 10, 0x2A0000, 1);
   lobby_box(x - 3, y - 3, w + 6, h + 6, 0xFFB52E, 1);
   lobby_box(x, y, w, h, 0x0A2A26, 1);
   GX2Texture *t = since > 0.2 ? show_use(at, now) : NULL; // not for every level that passes by
   if (!t) {
      if (at < 0) pad_write(pad_ascii("?"), x + w / 2, y + h / 2 - 50, 90, 0xFFFFFF, 0x0A2A26, 0.5f, 0);
      else for (int i = 0; i < 3; i++) lobby_lum(x + w / 2 + 52 * (float)(i - 1), y + h / 2 + 8 * pad_wave(now - 0.15 * i, 0.8f), 0.55f, 0, 0.3f, 0, 1, now + 0.1 * i);
      return;
   }
   if (!began) began = now;
   float in = (float)(now - began) / 0.35f;
   lobby_end(sLobbyOwn);
   lobby_quad(x, y, w, h, 0.5f / SHOW_W, 0.5f / SHOW_H, 1 - 1.0f / SHOW_W, 1 - 1.0f / SHOW_H, 0xFFFFFF, in < 1 ? in : 1);
   lobby_end(t);
}

// 0 to 1, a little past it and back: how something comes in, delay seconds after the screen opened
static float lobby_in(double since, float delay)
{
   float t = ((float)since - delay) / 0.38f;
   if (t <= 0) return 0;
   if (t >= 1) return 1;
   t -= 1;
   return 1 + 2.4f * t * t * t + 1.4f * t * t;
}

// Lights that drift about, on every screen; now and then a Lum flies past
static void lobby_air(double now)
{
   for (int i = 0; i < 16; i++) {
      float speed = 9 + 5 * (float)(i % 4), x = fmodf((float)fmod(now * speed, 960) + 131 * (float)i, 960) - 50;
      float y = 110 + (float)(i * 83 % 300) + 22 * pad_wave(now + i * 1.7, 5 + (float)(i % 3)), a = 0.45f + 0.35f * pad_wave(now + i * 0.9, 2.3f + 0.4f * (float)(i % 4));
      pad_look(PAD_GLOW, x, y, (PadLook){0.10f, 0.10f, 0, 0xFFF3A0, a});
      pad_sized(PAD_SPARK, x, y, 0.16f + 0.05f * (float)(i % 3), a);
   }
   double t = fmod(now, 13);
   int turn = (int)(now / 13);
   if (t < 6) {
      float x = -60 + 165 * (float)t, y = 120 + (float)(turn * 97 % 190) + 34 * pad_wave(now, 1.9f);
      if (turn & 1) x = 854 - x;
      lobby_lum(x, y, 0.5f, 8 * pad_wave(now, 1.1f), 0.18f, 1, 1, now);
   }
}

static void lobby_map(const Lobby *l, int level, double now, const uint16_t *const *t, double since, double open)
{
   const float X = 380, Y = 86, W = 448, H = 252;
   uint32_t where = kLevels[level].where;
   int first = level, last = level;
   while (first && kLevels[first - 1].where == where) first--;
   while (last + 1 < LEVELS && kLevels[last + 1].where == where) last++;
   // the levels of this world; the chosen one stays in the middle. Another world: they come in again.
   static float roll;
   static uint32_t whereWas;
   static double came;
   if (whereWas != where || open < 0.05) { whereWas = where; came = now; }
   float to = (float)(level - first), most = (float)(last - first) - 4, least = 4;
   to = most < least ? (float)(last - first) / 2 : to < least ? least : to > most ? most : to;
   roll = now - came < 0.05 ? to : roll + (to - roll) * 0.16f;
   for (int i = first; i <= last; i++) {
      float d = (float)(i - first) - roll, m = fabsf(d), alpha = m < 4.1f ? 1 : m < 4.7f ? (4.7f - m) / 0.6f : 0;
      if (alpha <= 0) continue;
      int on = i == level;
      const uint16_t *name = port_text_of(kLevels[i].name);
      float in = lobby_in(now - came, 0.035f * (d + 4)), pop = on && since < 0.25 ? 0.10f * (1 - (float)since / 0.25f) : 0;
      float z = on ? 1.04f + pop + 0.015f * pad_wave(now, 1) : 0.92f;
      float x = 186 - 380 * (1 - in) + (on ? 10 : 0) + 2 * pad_wave(now + 0.23 * i, 3.1f), y = 244 + 35 * d + 1.2f * pad_wave(now + 0.31 * i, 2.7f);
      const float bw = kPad[PAD_BUTTON0].w, bh = kPad[PAD_BUTTON0].h;
      PadLook k = {300 * z / bw, 34 * z / bh, (on ? 1.3f : 0.7f) * pad_wave(now + 0.41 * i, on ? 1.4f : 3.7f), on ? 0xFFFFFF : 0x9A9A9A, alpha};
      pad_piece(kPad[PAD_BUTTON0].x, kPad[PAD_BUTTON0].y, bw, bh, bw / 2, bh / 2, x, y, &k);
      if (name && alpha > 0.9f) pad_write(name, x, y - 8 * z, 15 * z, on ? 0xFFFFFF : 0xE0E0E0, EDGE, 0.5f, 262);
   }
   // the picture: grows in, and jumps a little at another level
   float in = lobby_in(open, 0.08f), z = 0.7f + 0.3f * in + (since < 0.2 ? -0.035f * (1 - (float)since / 0.2f) : 0) + 0.004f * pad_wave(now, 4);
   float w = W * z, h = H * z, px = X + (W - w) / 2 + 500 * (1 - in), py = Y + (H - h) / 2 + 1.5f * pad_wave(now, 5.3f);
   lobby_level(level, px, py, w, h, now, since);
   int kind = kLevelInfo[level].kind, slots = kLevelInfo[level].slots;
   if (kind == 1) { float b = 32 + 2.5f * pad_wave(now, 0.8f); pad_write(pad_ascii("BOSS"), px + w - 12, py + 26 - b / 2, b, 0xFF5A3C, 0x2A0000, 1, 0); }
   // under it: the name, and what there is to find
   const uint16_t *name = port_text_of(kLevels[level].name);
   float up = lobby_in(since, 0.05f), under = Y + H + 12, left = X + (slots ? 112 : 6);
   if (name) pad_write(name, left + 40 * (1 - up), under, 23, 0xFFFFFF, EDGE, 0, X + W - left);
   if (slots) {
      static const float six[6][2] = {{1.4f, -41.5f}, {-38.6f, -13.9f}, {40.2f, -12.6f}, {-22.1f, 32.4f}, {26.7f, 35.6f}, {1.6f, -2.1f}}, three[3][2] = {{2.9f, -39.1f}, {-36.1f, 14.3f}, {32.5f, 21.1f}};
      int big = slots > 3;
      float mz = 0.56f * up, turn = 5 * pad_wave(now, 2.6f) - 200 * (1 - up), mx = X + 50, my = under + 40, c = cosf(turn * 0.017453293f), s = sinf(turn * 0.017453293f);
      pad_look(PAD_GLOW, mx, my, (PadLook){0.9f, 0.9f, 0, 0xFFD870, 0.35f + 0.15f * pad_wave(now, 2)});
      pad_look(big ? PAD_MEDAL6 : PAD_MEDAL3, mx, my, (PadLook){mz, mz, turn, 0xFFFFFF, 1});
      for (int i = 0; i < slots && i < (big ? 6 : 3); i++) { // the Electoons jump in, and hop one after the other
         const float *o = big ? six[i] : three[i];
         float e = lobby_in(since, 0.2f + 0.07f * (float)i), hop = (float)fmod(now - 0.13 * i, 2.4) / 0.32f;
         hop = hop < 1 && since > 1 ? 7 * sinf(3.14159f * hop) : 0;
         if (e > 0) pad_look(PAD_ELECTOON_S, mx + (o[0] * c - o[1] * s) * mz, my + (o[0] * s + o[1] * c) * mz - hop - 40 * (1 - e), (PadLook){mz * e, mz * e, turn + 6 * pad_wave(now + 0.3 * i, 1.3f), 0xFFFFFF, 1});
      }
      float x = left + 40 * (1 - lobby_in(since, 0.12f));
      char a[8];
      snprintf(a, sizeof(a), "%d", slots);
      x += pad_write(pad_ascii(a), x, under + 29, 19, 0xFF8FD8, 0x6A0A52, 0, 0) + 8;
      if (kind) pad_sized(PAD_ELECTOON_S, x + 12, under + 39, 0.5f, 1);
      else pad_write(t[L_FIND], x, under + 32, 14, 0xFFFFFF, EDGE, 0, 300);
      x = left + 12;
      for (int i = 0; i < 3; i++) {
         int g = kLevelInfo[level].goal[i];
         float e = lobby_in(since, 0.2f + 0.08f * (float)i), count = ((float)since - 0.2f) / 0.5f;
         if (!g || e <= 0) continue;
         lobby_lum(x, under + 72 + 2 * pad_wave(now + i * 0.35, 1.6f), 0.34f * e, 6 * pad_wave(now + i * 0.5, 2.1f), 0.42f, 0, 1, now + 0.13 * i);
         snprintf(a, sizeof(a), "%d", count < 1 ? (int)((float)g * count) : g); // counts up
         pad_write(pad_ascii(a), x + 26, under + 60, 17, 0xFFD21F, EDGE, 0, 0);
         x += 106;
      }
   }
   if (kind) pad_write(t[L_LEVEL + kind], slots ? X + W : X + 6, under + 34, 17 + 0.6f * pad_wave(now, 1.3f), 0xFFB52E, EDGE, slots ? 1 : 0, slots ? 190 : W);
}

static void lobby_build(const Lobby *l, double now)
{
   int language = port_language();
   const uint16_t *const *t = kLobbyTexts[language >= 0 && language < LANGUAGES ? language : 0];
   int level = l->level >= 0 && l->level < LEVELS ? l->level : 0;
   uint32_t to = pad_world_colour(kLevels[level].world);
   static float colour[3];
   PadLook back = kAsIs;
   back.rgb = 0;
   for (int i = 0; i < 3; i++) { // from one world's colour to the other's
      float c = (float)(to >> (16 - 8 * i) & 255);
      colour[i] = colour[i] ? colour[i] + (c - colour[i]) * 0.12f : c;
      back.rgb = back.rgb << 8 | (uint32_t)colour[i];
   }
   back.sx = back.sy = 1.07f + 0.012f * pad_wave(now, 11); // it sways slowly
   pad_piece(kPad[PAD_SHADE].x, kPad[PAD_SHADE].y, 854, 480, 427, 240, 427 + 13 * pad_wave(now, 17), 240 + 5 * pad_wave(now, 13), &back);
   static int view = -1;
   static double opened, seen;
   if (view < 0 || now - seen > 0.3) { view = 0; opened = now; }
   seen = now;
   double open = now - opened;
   lobby_air(now);
   const uint16_t *how;
   {
      static double changed;
      lobby_map(l, level, now, t, now - changed, open);
      // the level and the room, where the GamePad's screen has the level and the time
      const uint16_t *name = port_text_of(kLevels[level].name), *where = port_text_of(kLevels[level].where);
      static int shown = -1;
      if (shown != level) { shown = level; changed = now; }
      float in = (float)(now - changed) / 0.16f, slide = in < 1 ? 14 * (1 - in) : 0;
      char s[16];
      pad_part(PAD_TITLE, 18, 14);
      int from = level, to2 = level; // the level's place in its world
      while (from && kLevels[from - 1].where == kLevels[level].where) from--;
      while (to2 + 1 < LEVELS && kLevels[to2 + 1].where == kLevels[level].where) to2++;
      name = where;
      if (name) pad_write(name, 38 + slide, 23, 25, 0xFFFFFF, EDGE, 0, 400);
      snprintf(s, sizeof(s), "%d / %d", level - from + 1, to2 - from + 1);
      pad_write(pad_ascii(s), 540, 54, 13, 0xFFB52E, NO_EDGE, 1, 0);
      if (l->host) {
         float a = 1.5f * pad_wave(now, 1);
         pad_look(PAD_SPARK, 561, 30 - a, (PadLook){0.45f, 0.45f, 0, 0xFFFFFF, 1});
         pad_look(PAD_SPARK, 561, 60 + a, (PadLook){0.45f, 0.45f, 0, 0xFFFFFF, 1});
      }
      pad_look(PAD_TITLE, 598, 14, (PadLook){0.43f, 1, 0, 0xFFFFFF, 1});
      pad_write(t[L_ROOM], 615, 38, 15, 0xFFB52E, NO_EDGE, 0, 80);
      for (int i = 0; i < 4; i++) { char c[2] = {l->code[i], 0}; pad_write(pad_ascii(c), 712 + 32 * (float)i, 29 + 2.5f * pad_wave(now - 0.18 * i, 1.7f), 32, 0xFFD21F, EDGE, 0.5f, 0); } // a wave through the code
      how = t[L_PICK + !l->host];
   }
   pad_write(how, 427, 453, 13, 0xFFFFFF, EDGE, 0.5f, 820);
}

static void lobby_draw(void) // on the TV and on the GamePad; built once a frame
{
   static uint32_t built = ~0u;
   if (!sPadVerts) { port_lobby.shown = 1; return; } // as without the GamePad's screen
   sLobbyOwn = hd_use((uint32_t)sPadPicture * 2 + 1, sFrame);
   if (!sLobbyOwn) return;
   if (!sLobbyVerts && !(sLobbyVerts = MEMAllocFromDefaultHeapEx(4 * 6 * LOBBY_QUADS * sizeof(PadVertex), 256))) { port_lobby.shown = 1; return; }
   if (!sFigures && port_lobby.art) { figures_init(port_lobby.art); }
   if (built != sFrame) {
      built = sFrame;
      static uint32_t ring;
      sPadV = sLobbyVerts + 6 * LOBBY_QUADS * (ring++ & 3);
      sPadN = sLobbyBatches = sLobbyUsed = 0;
      Lobby l = port_lobby;
      lobby_build(&l, (double)OSTicksToMicroseconds(OSGetSystemTime()) / 1e6);
      lobby_end(sLobbyOwn);
   }
   for (int i = 0; i < sLobbyBatches; i++) pad_submit(sLobbyBatch[i].t, sLobbyBatch[i].v, sLobbyBatch[i].quads);
   port_lobby.shown = 1;
}

static void lobby_close(void) // the game begins: its memory back
{
   port_lobby.shown = 0;
   if (!sLobbyVerts) return;
   gpu_free_later(sLobbyVerts);
   sLobbyVerts = NULL;
   sFigures = 0;
   if (port_lobby.art) { MEMFreeToDefaultHeap((void *)port_lobby.art); port_lobby.art = NULL; }
}

// A cutscene that can be skipped: who wants to. Online all have to (skip.c).
static void skip_draw(void)
{
   static const uint16_t *const texts[LANGUAGES] = {u"Skip?", u"Passer ?", u"Überspringen?", u"¿Saltar?", u"Saltare?", u"Overslaan?"};
   static PadVertex *verts;
   static uint32_t built = ~0u;
   static int quads, votes;
   static double from, voted[PLAYERS], gone;
   if (!port_net || port_net_state != NET_PLAYING || !sPadVerts) return;
   double t = (double)OSTicksToMilliseconds(OSGetSystemTime()) / 1000;
   int f = port_sync_frame(), on = port_skip.frame && f >= 0 && (uint32_t)f - port_skip.frame <= 4, now = port_skip.votes;
   static int was;
   if (on && !was) { from = t; votes = 0; }
   if (!on && was) gone = t;
   was = on;
   if (on) for (int i = 0; i < PLAYERS; i++) if (now >> i & 1 && !(votes >> i & 1)) voted[i] = t;
   if (on) votes = now;
   float out = on ? 0 : (float)(t - gone) / 0.3f;
   if (!from || out >= 1) return;
   GX2Texture *p = hd_use((uint32_t)sPadPicture * 2 + 1, sFrame);
   if (!p) return;
   if (!verts && !(verts = MEMAllocFromDefaultHeapEx(4 * 6 * NOTICE_QUADS * sizeof(PadVertex), 256))) return;
   PadVertex *v = verts + 6 * NOTICE_QUADS * (sFrame & 3);
   if (built != sFrame) {
      built = sFrame;
      int l = port_language();
      float y = 392 + 100 * (1 - lobby_in(t - from, 0)) + 110 * out * out, x = 8;
      sPadV = v;
      sPadN = 0;
      pad_look(PAD_TITLE, x, y, (PadLook){0.5f + 0.088f * (float)(port_net_players - 2), 0.9f, 0, 0xFFFFFF, 1});
      pad_write(texts[l >= 0 && l < LANGUAGES ? l : 0], x + 12, y + 19, 18, 0xFFFFFF, EDGE, 0, 96);
      int there = 0, want = 0;
      for (int i = 0; i < port_net_players; i++) {
         if (!port_net_there(i, (uint32_t)f)) continue;
         there++;
         want += votes >> i & 1;
         int yes = votes >> i & 1;
         float s = (float)(t - voted[i]) / 0.3f, z = yes ? (s < 1 ? 1.5f - 0.5f * s : 1 + 0.03f * pad_wave(t + i * 0.4, 0.9f)) : 0.88f, cx = x + 137 + 50 * (float)i, cy = y + 29;
         char n[3] = {'P', (char)('1' + i), 0};
         PadLook k = {0.23f * z, 0.33f * z, yes ? 0 : 2 * pad_wave(t + i * 0.7, 1.8f), yes ? i == 3 ? 0x99E8FF : 0xFFFFFF : i == 3 ? 0x40606A : 0x6A6A6A, 1}; // the colours of the plates: red, blue, green, and purple out of the pink one
         static const uint8_t of[PLAYERS] = {PAD_PLAYER0, PAD_PLAYER0 + 1, PAD_PLAYER0 + 3, PAD_PLAYER0 + 2};
         pad_piece(kPad[of[i]].x, kPad[of[i]].y, kPad[of[i]].w, kPad[of[i]].h, kPad[of[i]].w / 2.0f, kPad[of[i]].h / 2.0f, cx, cy, &k);
         pad_write(pad_ascii(n), cx, cy - 9 * z, 15 * z, yes ? 0xFFFFFF : 0x9A9A9A, EDGE, 0.5f, 0);
         if (yes) lobby_sparks(cx, cy, s * 0.3f * 2);
      }
      char n[4] = {(char)('0' + want), '/', (char)('0' + there), 0};
      pad_write(pad_ascii(n), x + 124 + 50 * (float)port_net_players, y + 17, 21, 0xFFD21F, EDGE, 0, 0);
      quads = sPadN;
   }
   if (quads <= NOTICE_QUADS) pad_submit(p, v, quads);
}
