// "WII U EDITION" under the game's logo (title screen and the loading before it). The logo is an animation of loose
// parts out of one texture (logo_a); the banner is a picture of its own in own.hd (hd/own/banner.py), drawn right
// after the red plate behind ORIGINS, with that draw's state: same colours, fade and blending. Its place follows
// from where the plate's corners are on screen. "nobanner" in port.cfg leaves it out. Included by gx_render.c.
#define BANNER_ID 0x57494955u // its "hash" in own.hd
#define LOGO_ID 0x3C44FF13u   // logo_a's colour half
static GxVertex *sBannerVerts; // 6 for each of 4 frames
static int sLogo = -1, sBanner = -1, sLogoDraw = 0; // numbers in sHdFile; the applied state draws with the logo's texture
static uint32_t sLogoFrame;                     // the last frame with the logo in it (sFrame)
static int sHdFrom = -1, sHdTo;                 // draw with this texture instead of that one

static void banner_init(void)
{
   if (port_cfg("nobanner")) return;
   for (uint32_t i = 0; i < sHdCount; i++) {
      if (sHdFile[i].hash[0] == LOGO_ID) sLogo = (int)i;
      if (sHdFile[i].hash[0] == BANNER_ID && sHdFile[i].own) sBanner = (int)i;
   }
   if (sLogo >= 0 && sBanner >= 0) sBannerVerts = MEMAllocFromDefaultHeapEx(24 * sizeof(GxVertex), 64);
   if (!sBannerVerts) sLogo = -1;
   else hd_use((uint32_t)sBanner * 2 + 1, 0); // there from the logo's first frame on
}

// Returns whether it drew: then the state and the vertices have to be set again.
static int banner_draw(const GxPacket *pk, const GxCmd *c)
{
   if (!sLogoDraw || sLogo < 0) return 0;
   // where the plate's corners are: position = a * u + b * v + c, over all its vertices
   double n = 0, su = 0, sv = 0, uu = 0, uv = 0, vv = 0, p[2][3] = {{0}};
   const GxVertex *one = NULL;
   for (uint32_t i = 0; i < c->count; i++) {
      const GxVertex *x = &pk->verts[c->first + i];
      double u = x->tc[0][0], v = x->tc[0][1];
      if (u < 0.535 || v < 0.872) continue;
      one = x; n++;
      su += u; sv += v; uu += u * u; uv += u * v; vv += v * v;
      for (int k = 0; k < 2; k++) { p[k][0] += x->pos[k] * u; p[k][1] += x->pos[k] * v; p[k][2] += x->pos[k]; }
   }
   if (n < 3) return 0;
   sLogoFrame = sFrame;
   int ready = hd_use((uint32_t)sBanner * 2 + 1, sFrame) != NULL;
   double mu = su / n, mv = sv / n, a = uu / n - mu * mu, b = uv / n - mu * mv, d = vv / n - mv * mv, det = a * d - b * b;
   if (det < 1e-10) return 0;
   float at[2], du[2], dv[2];
   for (int k = 0; k < 2; k++) {
      double m = p[k][2] / n, x = p[k][0] / n - mu * m, y = p[k][1] / n - mv * m;
      du[k] = (float)((x * d - y * b) / det);
      dv[k] = (float)((y * a - x * b) / det);
      at[k] = (float)(m - du[k] * mu - dv[k] * mv);
   }
   static uint32_t logged;
   if (logged < 2 || (logged < 1200 && logged % 200 == 0))
      WHBLogPrintf("[banner] at %u ms, frame %u ready %d: %.0f vertices, plate at %.2f %.2f, across %.2f %.2f, down %.2f %.2f, alpha %u, z %.2f", (unsigned)OSTicksToMilliseconds(OSGetSystemTime()), (unsigned)sFrame, ready, n,
                   at[0] + 0.768f * du[0] + 0.935f * dv[0], at[1] + 0.768f * du[1] + 0.935f * dv[1], du[0], du[1], dv[0], dv[1], one->c0[3], one->pos[2]);
   logged++;
   if (!ready) return 0;
   // in the plate's own measure (the logo texture is 1 by 1): 1024 x 256 for the banner's picture
   static const float px[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
   const float w = 0.4614f, h = w / 4, left = 0.7705f - w / 2, top = 0.9780f;
   GxVertex *q = sBannerVerts + 6 * (sFrame & 3);
   for (int i = 0; i < 6; i++) {
      q[i] = *one;
      float u = left + w * px[i][0], v = top + h * px[i][1];
      for (int k = 0; k < 2; k++) q[i].pos[k] = at[k] + du[k] * u + dv[k] * v;
      for (int t = 0; t < GX_MAX_COORDS; t++) { q[i].tc[t][0] = px[i][0]; q[i].tc[t][1] = px[i][1]; }
   }
   DCFlushRange(q, 6 * sizeof(GxVertex));
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_ATTRIBUTE_BUFFER, q, 6 * sizeof(GxVertex));
   sHdFrom = sLogo; sHdTo = sBanner;
   apply_state(&pk->states[c->state]);
   sHdFrom = -1;
   GX2SetAttribBuffer(0, 6 * sizeof(GxVertex), sizeof(GxVertex), q);
   GX2DrawEx(GX2_PRIMITIVE_MODE_TRIANGLES, 6, 0, 1);
   return 1;
}
