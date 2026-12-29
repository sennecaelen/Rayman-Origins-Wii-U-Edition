// "zoomtest" in port.cfg: how far every texture is stretched on the screen, in points of the screen for each point of the
// texture (1 is sharp). The game thread names a level (port_zoom_level); its list goes to sd:/rayman/zoom/<name>.txt. Included by gx_render.c.
#include <sys/stat.h>
char port_zoom_name[40];           // sync.c: what is on the screen now
volatile int port_zoom_level;      // goes up when it changes: the list so far belongs to the one before
typedef struct { uint32_t a, b, id; uint16_t w, h, tw, th; uint8_t fmt, kind; float most, area, soft; } Zoom; // kind: 1 of the game, 2 ours. area: the largest part of the screen; soft: that of what is over 1.5
#define ZOOMS 2048
static Zoom *sZoom;
static int sZoomOn = -1;
static Zoom *zoom_find(uint32_t a, uint32_t b)
{
   uint32_t h = (a * 2654435761u ^ b * 40503u) >> 7;
   for (int n = 0; n < ZOOMS; n++, h++) { Zoom *z = &sZoom[h % ZOOMS]; if (!z->kind || (z->a == a && z->b == b)) return z; }
   return NULL;
}
static void zoom_write(const char *name)
{
   char path[100];
   mkdir("fs:/vol/external01/rayman/zoom", 0777);
   snprintf(path, sizeof(path), "fs:/vol/external01/rayman/zoom/%s.txt", name[0] ? name : "menu");
   FILE *f = fopen(path, "w");
   int n = 0;
   for (int i = 0; f && i < ZOOMS; i++) {
      Zoom *z = &sZoom[i];
      if (!z->kind || z->most <= 0) continue;
      n++;
      fprintf(f, "%d %08X %08X %u %u %u %u %u %.2f %.4f %.4f\n", z->kind, (unsigned)z->id, (unsigned)z->b, z->fmt, z->w, z->h, z->tw, z->th, z->most, z->area, z->soft);
   }
   if (f) fclose(f);
   WHBLogPrintf("[zoom] %s: %d textures", name, n);
}
static int zoom_frame(void)
{
   if (sZoomOn < 0) { sZoomOn = port_cfg("zoomtest"); if (sZoomOn) sZoom = calloc(ZOOMS, sizeof(Zoom)); if (!sZoom) sZoomOn = 0; }
   if (!sZoomOn) return 0;
   static int level;
   static char name[40];
   if (level != port_zoom_level || sFrame % 1200 == 1199) {
      zoom_write(name);
      if (level != port_zoom_level) { level = port_zoom_level; strcpy(name, port_zoom_name); memset(sZoom, 0, ZOOMS * sizeof(Zoom)); }
   }
   return sFrame % 8 == 0;
}
// One triangle: places in points of the screen, u and v in points of the texture. Returns its area on the screen
static float zoom_triangle(const float *x, const float *y, const float *u, const float *v, float wide, float high, float *most)
{
   float cx[3], cy[3];
   for (int k = 0; k < 3; k++) { cx[k] = x[k] < 0 ? 0 : x[k] > wide ? wide : x[k]; cy[k] = y[k] < 0 ? 0 : y[k] > high ? high : y[k]; }
   float seen = __builtin_fabsf((cx[1] - cx[0]) * (cy[2] - cy[0]) - (cx[2] - cx[0]) * (cy[1] - cy[0])) / 2;
   float all = __builtin_fabsf((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) / 2;
   float tex = __builtin_fabsf((u[1] - u[0]) * (v[2] - v[0]) - (u[2] - u[0]) * (v[1] - v[0])) / 2;
   *most = tex > 0.5f ? sqrtf(all / tex) : 0;
   return seen;
}
static void zoom_draw(const GxPacket *pk, const GxCmd *c)
{
   const GxState *st = &pk->states[c->state];
   const float *m = st->proj;
   const GxVertex *vs = pk->verts + c->first;
   uint32_t per = c->a[0] == 19 ? 4 : 3, step = c->a[0] == 5 || c->a[0] == 6 ? 1 : per, done = 0;
   int stages = (int)st->misc[0][0];
   if (state_indirect(st)) return;
   for (int s = 0; s < stages; s++) {
      const float (*q)[4] = &st->stage[s * 7];
      int slot = rnd(q[5][0]), coord = rnd(q[5][1]);
      if (slot < 0 || slot >= GX_MAX_SLOTS || coord < 0 || coord > 3 || done >> slot & 1) continue;
      done |= 1u << slot;
      const GxTexKey *k = &st->tex[slot];
      if (!k->image || !k->width) continue;
      TexEntry *e = NULL;
      uint32_t i = sTexSlot[(k->image >> 5) & 4095];
      if (i < sNumTex && sTex[i].key.image == k->image) e = &sTex[i];
      for (i = 0; !e && i < sNumTex; i++) if (sTex[i].key.image == k->image && sTex[i].key.width == k->width) e = &sTex[i];
      if (!e || e->render) continue;
      Zoom *z = zoom_find(k->image, e->hash);
      if (!z) continue;
      if (!z->kind) {
         z->a = k->image; z->b = e->hash; z->kind = 1; z->fmt = k->fmt; z->w = z->tw = k->width; z->h = z->th = k->height;
         if (e->hd) { z->tw = sHdFile[(e->hd - 1) / 2].w; z->th = sHdFile[(e->hd - 1) / 2].h; }
         uint32_t h = 2166136261u;
         if (k->fmt == 14) { const uint32_t *p = (const uint32_t *)k->image; for (uint32_t n = 0; n < (uint32_t)k->width * k->height / 8; n++) h = (h ^ p[n]) * 16777619u; if (!h) h = 1; }
         z->id = h;
      }
      float area = 0, soft = 0, tw = (float)z->tw * q[6][1], th = (float)z->th * q[6][2];
      for (uint32_t n = 0; n + per <= c->count; n += step) {
         float x[4], y[4], u[4], v[4];
         for (uint32_t j = 0; j < per; j++) {
            const GxVertex *g = &vs[c->a[0] == 5 && !j ? 0 : n + j];
            const float *p = g->pos;
            float w = m[12] * p[0] + m[13] * p[1] + m[14] * p[2] + m[15], t = __builtin_fabsf(g->tc[coord][2]) < 1e-6f ? 1 : g->tc[coord][2];
            if (!(w > 1e-4f)) w = 1e-4f;
            x[j] = ((m[0] * p[0] + m[1] * p[1] + m[2] * p[2] + m[3]) / w + 1) * 640;
            y[j] = (1 - (m[4] * p[0] + m[5] * p[1] + m[6] * p[2] + m[7]) / w) * 360;
            u[j] = g->tc[coord][0] / t * tw; v[j] = g->tc[coord][1] / t * th;
         }
         if (vs[n].c0[3] < 24) continue;
         float most, a = zoom_triangle(x, y, u, v, 1280, 720, &most);
         if (per == 4) a *= 2;
         area += a;
         if (most > 1.5f) soft += a;
         if (a > 150 && most > z->most) z->most = most;
      }
      if (area / 921600 > z->area) z->area = area / 921600;
      if (soft / 921600 > z->soft) z->soft = soft / 921600;
   }
}
// Our own pictures: each piece by where it is in the picture
static void zoom_own(const GX2Texture *t, const PadVertex *q, int quads, int tv)
{
   float wide = tv ? 1280 : 854, high = tv ? 720 : 480, tw = (float)t->surface.width, th = (float)t->surface.height;
   for (int n = 0; n < quads; n++, q += 6) {
      float x[3], y[3], u[3], v[3], most;
      for (int j = 0; j < 3; j++) { x[j] = (q[j].pos[0] + 1) * wide / 2; y[j] = (1 - q[j].pos[1]) * high / 2; u[j] = q[j].pos[2] * tw; v[j] = q[j].pos[3] * th; }
      float a = 2 * zoom_triangle(x, y, u, v, wide, high, &most);
      if (a < 60 || q[0].col[3] < 0.1f) continue;
      uint32_t at = (uint32_t)(u[0] + 0.5f) << 16 | (uint32_t)(v[0] + 0.5f);
      Zoom *z = zoom_find((uint32_t)t->surface.width << 16 | t->surface.height | (tv ? 0 : 1u << 31), at);
      if (!z) return;
      if (!z->kind) { z->a = (uint32_t)t->surface.width << 16 | t->surface.height | (tv ? 0 : 1u << 31); z->b = at; z->kind = 2; z->id = z->a; z->w = (uint16_t)(u[1] - u[0] + 0.5f); z->h = (uint16_t)(v[2] - v[0] + 0.5f); z->tw = (uint16_t)tw; z->th = (uint16_t)th; }
      if (most > z->most) z->most = most;
      if (a / (wide * high) > z->area) z->area = a / (wide * high);
      if (most > 1.5f) z->soft = z->area;
   }
}
