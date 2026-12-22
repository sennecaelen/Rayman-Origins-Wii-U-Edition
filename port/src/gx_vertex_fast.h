// Rayman Origins Wii U port - vertices decoded a block at a time (included by gx_core.c after Plan).
//
// decode_fast walks the attributes of one vertex after the other and decides for each what it is: 35000
// vertices a frame (the end of Geyser Blast) took the GX worker 15 ms. Here every attribute has its own
// loop over a small block of vertices, with the decisions taken once, outside of it. What a plan needs
// beyond the usual (post matrices, coordinates made from positions, ...) still goes through decode_fast.
#define FAST_BLOCK 32
#define ALWAYS static inline __attribute__((always_inline))

ALWAYS const uint8_t *fast_src(const Step *s, const uint8_t *q, int mode)
{
   if (mode == AT_DIRECT) return q;
   if (mode == AT_INDEX8) return s->array + (uint32_t)q[0] * s->stride;
   return s->array + (uint32_t)be16(q) * s->stride;
}

ALWAYS float fast_comp(const uint8_t *p, int type, float scale)
{
   if (type == CT_F32) return bef(p);
   if (type == CT_S16) return (float)(int16_t)be16(p) * scale;
   return comp(p, type, scale);
}

ALWAYS void fast_pos(const Plan *pl, const Step *s, const uint8_t *p, uint32_t vs, GxVertex *o, uint32_t n, int mode, int type)
{
   const uint8_t *q = p + s->off;
   const int pn = pl->pnmtx, z = s->cnt != 0, size = s->csize;
   const float scale = s->scale;
   uint32_t cur = G.curPosMtx > 9 ? 0 : G.curPosMtx;
   const float *m = G.posMtx[cur];
   float a0 = m[0], a1 = m[1], a2 = m[2], a3 = m[3], b0 = m[4], b1 = m[5], b2 = m[6], b3 = m[7];
   float c0 = m[8], c1 = m[9], c2 = m[10], c3 = m[11];
   for (; n; n--, p += vs, q += vs, o++) {
      if (pn) {
         uint32_t want = p[0] / 3;
         if (want > 9) want = 0;
         if (want != cur) {
            cur = want;
            m = G.posMtx[cur];
            a0 = m[0]; a1 = m[1]; a2 = m[2]; a3 = m[3]; b0 = m[4]; b1 = m[5]; b2 = m[6]; b3 = m[7];
            c0 = m[8]; c1 = m[9]; c2 = m[10]; c3 = m[11];
         }
      }
      const uint8_t *src = fast_src(s, q, mode);
      float x = fast_comp(src, type, scale), y = fast_comp(src + size, type, scale);
      float w = z ? fast_comp(src + 2 * size, type, scale) : 0.0f;
      float px = a0 * x + a1 * y + a2 * w + a3, py = b0 * x + b1 * y + b2 * w + b3, pz = c0 * x + c1 * y + c2 * w + c3;
      if (px != px || py != py || pz != pz) { px = py = pz = 0; gx_nan_verts++; } // NaN: collapse (invisible)
      o->pos[0] = px; o->pos[1] = py; o->pos[2] = pz;
   }
}

ALWAYS void fast_tex(const Step *s, const float *m, int rows, const uint8_t *q, uint32_t vs, float *tc, uint32_t n, int mode, int type)
{
   const int two = s->cnt != 0, size = s->csize;
   const float scale = s->scale;
   const uint32_t step = sizeof(GxVertex) / 4;
   if (!m) {
      for (; n; n--, q += vs, tc += step) {
         const uint8_t *src = fast_src(s, q, mode);
         tc[0] = fast_comp(src, type, scale);
         tc[1] = two ? fast_comp(src + size, type, scale) : 0.0f;
         tc[2] = 1.0f;
      }
      return;
   }
   // (s, t, 1, 1) through the texture matrix
   float a0 = m[0], a1 = m[1], a2 = m[2] + m[3], b0 = m[4], b1 = m[5], b2 = m[6] + m[7], c0 = m[8], c1 = m[9], c2 = m[10] + m[11];
   for (; n; n--, q += vs, tc += step) {
      const uint8_t *src = fast_src(s, q, mode);
      float u = fast_comp(src, type, scale), v = two ? fast_comp(src + size, type, scale) : 0.0f;
      tc[0] = a0 * u + a1 * v + a2;
      tc[1] = b0 * u + b1 * v + b2;
      tc[2] = rows == 3 ? c0 * u + c1 * v + c2 : 1.0f;
   }
}

// The loops above, once for each way the data can be stored.
#define FAST_FORMS(call) do { \
   if (s->type == CT_F32) { \
      if (s->mode == AT_DIRECT) call(AT_DIRECT, CT_F32); else if (s->mode == AT_INDEX8) call(AT_INDEX8, CT_F32); else call(AT_INDEX16, CT_F32); \
   } else if (s->type == CT_S16) { \
      if (s->mode == AT_DIRECT) call(AT_DIRECT, CT_S16); else if (s->mode == AT_INDEX8) call(AT_INDEX8, CT_S16); else call(AT_INDEX16, CT_S16); \
   } else call(s->mode, s->type); \
} while (0)

static void fast_color(const Plan *pl, int c, const uint8_t *p, uint32_t vs, GxVertex *o, uint32_t n)
{
   uint8_t *out = c ? o->c1 : o->c0;
   const Step *s = pl->clr[c] >= 0 ? &pl->st[pl->clr[c]] : NULL;
   int mode = pl->cmode[c];
   if (mode == 1 || (mode == 3 && s)) {
      const uint8_t *q = p + s->off;
      if (mode == 1) {
         for (; n; n--, q += vs, out += sizeof(GxVertex)) __builtin_memcpy(out, fast_src(s, q, s->mode), 4);
         return;
      }
      for (; n; n--, q += vs, out += sizeof(GxVertex)) {
         const uint8_t *vb = fast_src(s, q, s->mode);
         for (int k = 0; k < 4; k++) {
            uint32_t m = pl->mVtx[c][k] ? vb[k] : pl->mReg[c][k];
            if (pl->en[c][k]) m = (m * (pl->aVtx[c][k] ? vb[k] : pl->aReg[c][k]) * 257u + 32768u) >> 16;
            out[k] = (uint8_t)m;
         }
      }
      return;
   }
   uint8_t v[4] = {0, 0, 0, 0}; // the same for every vertex
   if (mode == 2) __builtin_memcpy(v, pl->cconst[c], 4);
   else if (mode == 3)
      for (int k = 0; k < 4; k++) {
         uint32_t m = pl->mVtx[c][k] ? 255 : pl->mReg[c][k];
         if (pl->en[c][k]) m = (m * (pl->aVtx[c][k] ? 255 : pl->aReg[c][k]) * 257u + 32768u) >> 16;
         v[k] = (uint8_t)m;
      }
   for (; n; n--, out += sizeof(GxVertex)) __builtin_memcpy(out, v, 4);
}

static void fast_block(const Plan *pl, const uint8_t *p, uint32_t vs, GxVertex *o, uint32_t n)
{
   const Step *s = &pl->st[0]; // the position: plan_fast
#define CALL(mode, type) fast_pos(pl, s, p, vs, o, n, mode, type)
   FAST_FORMS(CALL);
#undef CALL
   fast_color(pl, 0, p, vs, o, n);
   fast_color(pl, 1, p, vs, o, n);
   for (int i = 0; i < GX_MAX_COORDS; i++) {
      float *tc = o->tc[i];
      const float *m = pl->tmtx[i];
      if (pl->tsrc[i] < 0) { // none, or an attribute that is not there: s = t = 0
         float a = m ? m[2] + m[3] : 0, b = m ? m[6] + m[7] : 0, q = m && pl->trows[i] == 3 ? m[10] + m[11] : 1;
         for (uint32_t k = 0; k < n; k++, tc += sizeof(GxVertex) / 4) { tc[0] = a; tc[1] = b; tc[2] = q; }
         continue;
      }
      s = &pl->st[pl->tsrc[i]];
#define CALL(mode, type) fast_tex(s, m, pl->trows[i], p + s->off, vs, tc, n, mode, type)
      FAST_FORMS(CALL);
#undef CALL
   }
}

// Can fast_block do this plan? Fills in what it needs. Returns 0, or why not.
static const char *plan_fast(int fmt, Plan *pl)
{
   uint32_t off = (pl->pnmtx ? 1u : 0u) + (uint32_t)pl->ntm;
   int tex[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
   pl->clr[0] = pl->clr[1] = -1;
   if (pl->ntm) return "matrix index per coordinate";
   if (!pl->nsteps || pl->st[0].attr != VA_POS) return "no position";
   for (int k = 0; k < pl->nsteps; k++) {
      Step *s = &pl->st[k];
      s->off = (uint16_t)off;
      off += s->mode == AT_DIRECT ? s->dsize : s->mode == AT_INDEX8 ? 1 : 2;
      if (s->mode != AT_DIRECT && !s->array) return "no array";
      if (s->attr >= VA_TEX0) tex[s->attr - VA_TEX0] = k;
      else if (s->attr == VA_CLR0 || s->attr == VA_CLR1) {
         int c = s->attr - VA_CLR0;
         if (pl->cmode[c] == 3 && !pl->rgba8[c]) return "colour format";
         pl->clr[c] = k;
      }
   }
   for (int i = 0; i < GX_MAX_COORDS; i++) {
      pl->tsrc[i] = -1; pl->tmtx[i] = NULL; pl->trows[i] = 2;
      if (i >= pl->ncoords) continue;
      const TexGen *tg = &G.texGen[i];
      if (tg->func > 1 || tg->src < 4 || tg->src > 11) return "coordinate source";
      if (tg->post != 125 && tg->post >= 64 && tg->post < 124) return "post matrix";
      pl->tsrc[i] = tex[tg->src - 4];
      if (tg->mtx >= 30 && tg->mtx < 60) { pl->tmtx[i] = G.texMtx[(tg->mtx - 30) / 3]; pl->trows[i] = tg->func == 0 ? 3 : 2; }
   }
   return NULL;
}
