// The page Miiverse of the Dream menu (miiverse.c), the console's own keyboard for it, and the last picture of the game before
// the menu came over it. Included by gx_render.c, before gx_menu.h.
#include <coreinit/filesystem.h>
#include <vpad/input.h>
#include "mainmenu.h"
#include "miiverse.h"
extern volatile int port_recording; // sync.c

// ---------------------------------------------------------------------------------------
// The picture of the game: a small one is made a few times a second, on the GPU, while the game goes on. What is there when a
// menu opens is what can go with a post.
// ---------------------------------------------------------------------------------------
#define SHOT_W 800
#define SHOT_H 450
static GX2ColorBuffer sShot[2];
static GX2Texture sShotTex[2];
static int sShotNow = -1; // the newest
static uint32_t sShotFrame;
static int shot_init(void)
{
   static int done;
   if (done) return done > 0;
   done = -1;
   for (int i = 0; i < 2; i++) {
      GX2Surface *s = &sShot[i].surface;
      s->dim = GX2_SURFACE_DIM_TEXTURE_2D;
      s->use = GX2_SURFACE_USE_TEXTURE | GX2_SURFACE_USE_COLOR_BUFFER;
      s->width = SHOT_W; s->height = SHOT_H; s->depth = s->mipLevels = 1;
      s->format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
      s->tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
      sShot[i].viewNumSlices = 1;
      GX2CalcSurfaceSizeAndAlignment(s);
      s->image = MEMAllocFromDefaultHeapEx(s->imageSize, (int)s->alignment);
      if (!s->image) { WHBLogPrintf("[miiverse] no memory for a picture of the game"); return 0; }
      memset(s->image, 0, s->imageSize);
      DCFlushRange(s->image, s->imageSize);
      GX2InitColorBufferRegs(&sShot[i]);
      sShotTex[i].surface = *s;
      sShotTex[i].surface.use = GX2_SURFACE_USE_TEXTURE;
      sShotTex[i].viewNumMips = sShotTex[i].viewNumSlices = 1;
      sShotTex[i].compMap = 0x00010205;
      GX2InitTextureRegs(&sShotTex[i]);
   }
   return done = 1;
}
static void present_tv(const GxPacket *pk);
static void shot_take(const GxPacket *pk) // between the TV and the GamePad: both set all they need themselves
{
   if (!port_playing || pk->black || port_recording || sFrame - sShotFrame < 20 || !shot_init()) return;
   int i = sShotNow == 0;
   sShotFrame = sFrame;
   GX2SetColorBuffer(&sShot[i], GX2_RENDER_TARGET_0);
   GX2SetViewport(0, 0, SHOT_W, SHOT_H, 0, 1);
   GX2SetScissor(0, 0, SHOT_W, SHOT_H);
   present_tv(pk);
   GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER | GX2_INVALIDATE_MODE_TEXTURE, sShot[i].surface.image, sShot[i].surface.imageSize);
   sShotNow = i;
   // The TV's own back: what is set here is kept in its context, for the next frames too
   GX2ColorBuffer *tv = WHBGfxGetTVColourBuffer();
   GX2SetColorBuffer(tv, GX2_RENDER_TARGET_0);
   GX2SetViewport(0, 0, (float)tv->surface.width, (float)tv->surface.height, 0, 1);
   GX2SetScissor(0, 0, tv->surface.width, tv->surface.height);
}
const uint8_t *port_shot(int *wide, int *high, int *pitch) // long after it was made: the GPU is done with it
{
   static uint32_t of;
   static int there;
   if (sShotNow < 0) return NULL;
   GX2Surface *s = &sShot[sShotNow].surface;
   DCInvalidateRange(s->image, s->imageSize);
   if (of != sShotFrame) { // nothing to see on it while a level loads: then there is no picture to send
      int light = 0;
      for (int y = 20; y < SHOT_H; y += 30) for (int x = 20; x < SHOT_W; x += 30) { const uint8_t *p = (uint8_t *)s->image + 4 * ((uint32_t)y * s->pitch + (uint32_t)x); light += p[0] + p[1] + p[2] > 60; }
      there = light > 20;
      of = sShotFrame;
   }
   if (!there) return NULL;
   *wide = SHOT_W; *high = SHOT_H; *pitch = (int)s->pitch * 4;
   return s->image;
}

// ---------------------------------------------------------------------------------------
// The console's own keyboard (swkbd.rpl), on the TV and the GamePad; typed on the GamePad. All of it on the render thread.
// ---------------------------------------------------------------------------------------
static struct {
   int on, tried, how, away_for, seen; // seen: it is on the GamePad's picture
   // how: what the player did, and for how many frames it has been fading since
   void *work;
   FSClient *fs;
   uint32_t (*size)(uint32_t);
   int (*create)(void *, int, uint32_t, FSClient *), (*appear)(const void *), (*away)(void), (*ok)(void *), (*cancel)(void *), (*font)(void), (*predict)(void), (*state)(void);
   void (*version)(int), (*mute)(int);
   void (*destroy)(void), (*calc)(const void *), (*tv)(void), (*drc)(void), (*do_font)(void), (*do_predict)(void);
   const uint16_t *(*text)(void);
} sKeys;
static int keys_find(void)
{
   static int found;
   if (found) return found > 0;
   found = -1;
   OSDynLoad_Module m;
   int e = OSDynLoad_Acquire("swkbd.rpl", &m);
   if (e) { WHBLogPrintf("[miiverse] no swkbd: %08X", (unsigned)e); return 0; }
   const struct { const char *name; void **to; } need[] = {
      {"SwkbdCreate__3RplFPUcQ3_2nn5swkbd10RegionTypeUiP8FSClient", (void **)&sKeys.create},
      {"SwkbdDestroy__3RplFv", (void **)&sKeys.destroy}, {"SwkbdAppearInputForm__3RplFRCQ3_2nn5swkbd9AppearArg", (void **)&sKeys.appear},
      {"SwkbdDisappearInputForm__3RplFv", (void **)&sKeys.away}, {"SwkbdCalc__3RplFRCQ3_2nn5swkbd14ControllerInfo", (void **)&sKeys.calc},
      {"SwkbdDrawTV__3RplFv", (void **)&sKeys.tv}, {"SwkbdDrawDRC__3RplFv", (void **)&sKeys.drc}, {"SwkbdIsDecideOkButton__3RplFPb", (void **)&sKeys.ok},
      {"SwkbdIsDecideCancelButton__3RplFPb", (void **)&sKeys.cancel}, {"SwkbdGetInputFormString__3RplFv", (void **)&sKeys.text},
      {"SwkbdGetStateInputForm__3RplFv", (void **)&sKeys.state}, {"SwkbdIsNeedCalcSubThreadFont__3RplFv", (void **)&sKeys.font},
      {"SwkbdIsNeedCalcSubThreadPredict__3RplFv", (void **)&sKeys.predict}, {"SwkbdCalcSubThreadFont__3RplFv", (void **)&sKeys.do_font},
      {"SwkbdCalcSubThreadPredict__3RplFv", (void **)&sKeys.do_predict}};
   for (unsigned i = 0; i < sizeof(need) / sizeof(need[0]); i++)
      if (OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_FUNC, need[i].name, need[i].to)) { WHBLogPrintf("[miiverse] swkbd has no %s", need[i].name); return 0; }
   // only Cemu's has the first; the console's always takes the same (as wut's own swkbd.cpp)
   if (OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_FUNC, "SwkbdGetWorkMemorySize__3RplFUi", (void **)&sKeys.size)) sKeys.size = NULL;
   if (OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_FUNC, "SwkbdSetVersion__3RplFi", (void **)&sKeys.version)) sKeys.version = NULL;
   if (OSDynLoad_FindExport(m, OS_DYNLOAD_EXPORT_FUNC, "SwkbdMuteAllSound__3RplFb", (void **)&sKeys.mute)) sKeys.mute = NULL;
   found = 1;
   return 1;
}
static void keys_close(void)
{
   if (sKeys.on) { GX2DrawDone(); sKeys.destroy(); }
   if (sKeys.fs) { FSDelClient(sKeys.fs, FS_ERROR_FLAG_ALL); MEMFreeToDefaultHeap(sKeys.fs); }
   if (sKeys.work) MEMFreeToDefaultHeap(sKeys.work);
   if (sKeys.tried) sHdLend = 0;
   sKeys.on = sKeys.tried = sKeys.how = sKeys.away_for = sKeys.seen = 0;
   sKeys.fs = NULL;
   sKeys.work = NULL;
}
static void keys_done(int how) { port_mv.typed = how; keys_close(); }
extern void port_pad_status(VPADStatus *out, int first); // wii_kpad.c
static void keys_frame(void) // once a frame, before anything is drawn
{
   if (port_mv.screen != MV_TYPE || port_mv.typed || port_mainmenu.screen != MM_TABS) { if (sKeys.on || sKeys.tried) keys_close(); return; }
   if (port_cfg("miitest") && !port_cfg("miikeys")) return; // mainmenu.c has a text for it
   if (!sKeys.on) {
      if (!keys_find()) { keys_done(-1); return; }
      uint32_t cemu = sKeys.size != NULL, size = cemu ? 0x100000 : 0x1600000; // Cemu needs none, and says of all it does that it failed
      if (!sKeys.tried) WHBLogPrintf("[miiverse] the keyboard wants %u KB", (unsigned)(size >> 10));
      sKeys.work = MEMAllocFromDefaultHeapEx(size, 0x1000);
      sKeys.fs = MEMAllocFromDefaultHeapEx(sizeof(FSClient), 0x20);
      if (!sKeys.work || !sKeys.fs) { // the textures give some of theirs, in a few frames
         if (sKeys.work) MEMFreeToDefaultHeap(sKeys.work);
         if (sKeys.fs) MEMFreeToDefaultHeap(sKeys.fs);
         sKeys.work = NULL;
         sKeys.fs = NULL;
         sHdLend = size + (8u << 20) + (uint32_t)(sKeys.tried / 30) * (8u << 20);
         if (++sKeys.tried > 180) { WHBLogPrintf("[miiverse] no memory for the keyboard"); keys_done(-1); }
         return;
      }
      sKeys.tried++;
      FSAddClient(sKeys.fs, FS_ERROR_FLAG_ALL);
      if (sKeys.version) sKeys.version(3);
      int made = sKeys.create(sKeys.work, 2, 0, sKeys.fs); // Europe: it has all six languages. wut does not look at the answer either
      WHBLogPrintf("[miiverse] the keyboard is made: %08X", (unsigned)made);
      if (sKeys.mute) sKeys.mute(1); // its click for OK would still play when its samples are gone
      static uint8_t a[0xE0] __attribute__((aligned(16))); // nn::swkbd::AppearArg
      static uint16_t before[MV_LETTERS + 1];
      static const uint8_t language[LANGUAGES] = {1, 2, 3, 5, 4, 8};
      #define A32(o) (*(uint32_t *)(a + (o)))
      memset(a, 0, sizeof(a));
      memcpy(before, port_mv.text, sizeof(before));
      int l = port_language();
      A32(0x00) = language[l >= 0 && l < LANGUAGES ? l : 0];
      A32(0x04) = 4;        // with the GamePad
      A32(0x0C) = 0x7FFFF;
      A32(0x10) = 19;       // the layout of the language
      A32(0x14) = 0xFFFFFFFF;
      a[0x2B] = 1;          // no new lines
      A32(0x9C) = 1;
      A32(0xA4) = 0xFFFFFFFF;
      A32(0xB4) = A32(0xBC) = 0xFFFFFFFF;
      A32(0xC0) = 1;        // a page to write on
      A32(0xC4) = 0xFFFFFFFF;
      A32(0xC8) = (uint32_t)before;
      A32(0xD0) = MV_LETTERS;
      sKeys.on = 1;
      if (!(sKeys.appear(a) & 0xFF) && !cemu) { WHBLogPrintf("[miiverse] the keyboard does not appear"); keys_done(-1); return; }
      WHBLogPrintf("[miiverse] the keyboard is there");
      static VPADStatus held;
      port_pad_status(&held, 1); // the A that opened it is no letter
   }
   static VPADStatus v;
   struct { VPADStatus *pad; void *remote[4]; } with = {&v, {0}};
   port_pad_status(&v, 0);
   if (sKeys.how) memset(&v, 0, sizeof(v));
   sKeys.calc(&with);
   if (sKeys.font() & 0xFF) sKeys.do_font();
   if (sKeys.predict() & 0xFF) sKeys.do_predict();
   if (sKeys.how) { // it fades out first: destroyed in the frame of OK, consoles crash
      if (++sKeys.away_for > 15 && (sKeys.state() == 0 || sKeys.away_for > 120)) { WHBLogPrintf("[miiverse] the keyboard is gone after %d frames", sKeys.away_for); keys_done(sKeys.how); }
      return;
   }
   if (sKeys.ok(NULL) & 0xFF) {
      const uint16_t *t = sKeys.text();
      int n = 0;
      for (; t && t[n] && n < MV_LETTERS; n++) port_mv.text[n] = t[n] < ' ' ? ' ' : t[n];
      port_mv.text[n] = 0;
      sKeys.how = 1;
   } else if (sKeys.cancel(NULL) & 0xFF) sKeys.how = -1;
   if (sKeys.how) sKeys.away();
}
static void keys_draw(int pad) // with a state of its own: what it sets must not stay behind in ours
{
   static GX2ContextState *own;
   if (!sKeys.on) return;
   if (!pad) { // it draws nothing for the TV while a GamePad works it: the TV shows the GamePad's last picture
      static GX2Texture t;
      static PadVertex *verts;
      const GX2Surface *from = &WHBGfxGetDRCColourBuffer()->surface;
      if (!sKeys.seen || (!verts && !(verts = MEMAllocFromDefaultHeapEx(4 * 6 * sizeof(PadVertex), 256)))) return;
      if (t.surface.image != from->image) {
         memset(&t, 0, sizeof(t));
         t.surface = *from;
         t.surface.use = GX2_SURFACE_USE_TEXTURE;
         t.viewNumMips = t.viewNumSlices = 1;
         t.compMap = 0x00010205;
         GX2InitTextureRegs(&t);
      }
      GX2Invalidate(GX2_INVALIDATE_MODE_COLOR_BUFFER | GX2_INVALIDATE_MODE_TEXTURE, from->image, from->imageSize);
      sPadV = verts + 6 * (sFrame & 3);
      sPadN = 0;
      lobby_quad(0, 0, 854, 480, 0, 0, 1, 1, 0xFFFFFF, 1);
      sPadN = 0;
      pad_submit(&t, verts + 6 * (sFrame & 3), 1);
      return;
   }
   if (!own) {
      if (!(own = MEMAllocFromDefaultHeapEx(sizeof(GX2ContextState), GX2_CONTEXT_STATE_ALIGNMENT))) return;
      GX2SetupContextStateEx(own, TRUE);
   }
   GX2ColorBuffer *to = WHBGfxGetDRCColourBuffer();
   GX2SetContextState(own);
   GX2SetShaderMode(GX2_SHADER_MODE_UNIFORM_BLOCK);
   GX2SetColorBuffer(to, GX2_RENDER_TARGET_0);
   GX2SetViewport(0, 0, (float)to->surface.width, (float)to->surface.height, 0, 1);
   GX2SetScissor(0, 0, to->surface.width, to->surface.height);
   sKeys.drc();
   WHBGfxBeginRenderDRC(); // and back to ours
   sKeys.seen = 1;
}

// ---------------------------------------------------------------------------------------
// The page
// ---------------------------------------------------------------------------------------
enum { MW_TAB, MW_SUB, MW_WRITE, MW_WRITE2, MW_BUSY, MW_NONE, MW_NO_NET, MW_ACCOUNT, MW_SET_UP, MW_MANY, MW_FAILED, MW_AGAIN, MW_POST, MW_CHANGE, MW_PICTURE, MW_ON, MW_OFF, MW_PUBLIC, MW_SENDING, MW_SENT, MW_YEAH, MW_MORE, MW_DRAW, MW_DRAW2, MW_REDRAW, MW_DONE, MW_OWN, MW_COUNT };
static const uint16_t *mv_text(int i)
{
   static const uint16_t *const texts[LANGUAGES][MW_COUNT] = {
      {u"Miiverse", u"posts by players", u"Write a post", u"with the Wii U keyboard", u"Reading the posts...", u"Nobody has posted here yet. Be the first!", u"No connection to Miiverse.", u"Sign in on this Wii U with a Protarium account first.", u"Open Miiverse on the Wii U Menu once first, and finish its setup.", u"That was a lot at once. Wait a minute.", u"Miiverse could not do that. Try again later.", u"Try again", u"Post it", u"Change the text", u"Picture of the game", u"goes with it", u"stays here", u"Everyone on Miiverse can see this post.", u"Posting...", u"Your post is on Miiverse!", u"Yeah!", u"replies", u"Make a drawing", u"with the stylus on the GamePad", u"Change the drawing", u"Done", u"Yeah! (your own post)"},
      {u"Miiverse", u"messages des joueurs", u"Écrire un message", u"avec le clavier de la Wii U", u"Lecture des messages...", u"Aucun message pour l'instant. Sois le premier !", u"Pas de connexion à Miiverse.", u"Connecte d'abord un compte Protarium sur cette Wii U.", u"Ouvre d'abord Miiverse depuis le menu Wii U et termine sa configuration.", u"Ça fait beaucoup d'un coup. Attends une minute.", u"Miiverse n'a pas pu le faire. Réessaie plus tard.", u"Réessayer", u"Publier", u"Modifier le texte", u"Image du jeu", u"jointe au message", u"non jointe", u"Tout le monde sur Miiverse peut voir ce message.", u"Publication...", u"Ton message est sur Miiverse !", u"Ouais !", u"réponses", u"Faire un dessin", u"au stylet, sur le GamePad", u"Modifier le dessin", u"Terminé", u"Ouais ! (ton message)"},
      {u"Miiverse", u"Beiträge der Spieler", u"Beitrag schreiben", u"mit der Wii U-Tastatur", u"Beiträge werden geladen...", u"Hier gibt es noch keine Beiträge. Sei der Erste!", u"Keine Verbindung zu Miiverse.", u"Melde dich auf dieser Wii U zuerst mit einem Protarium-Konto an.", u"Öffne Miiverse zuerst einmal im Wii U-Menü und richte es fertig ein.", u"Das war viel auf einmal. Warte eine Minute.", u"Miiverse konnte das nicht tun. Versuche es später noch einmal.", u"Noch einmal", u"Posten", u"Text ändern", u"Bild aus dem Spiel", u"wird mitgeschickt", u"bleibt hier", u"Alle auf Miiverse können diesen Beitrag sehen.", u"Wird gepostet...", u"Dein Beitrag ist auf Miiverse!", u"Yeah!", u"Antworten", u"Bild zeichnen", u"mit dem Touchpen auf dem GamePad", u"Zeichnung ändern", u"Fertig", u"Yeah! (dein Beitrag)"},
      {u"Miiverse", u"mensajes de jugadores", u"Escribir un mensaje", u"con el teclado de Wii U", u"Cargando los mensajes...", u"Todavía no hay mensajes. ¡Sé el primero!", u"No hay conexión con Miiverse.", u"Primero inicia sesión en esta Wii U con una cuenta de Protarium.", u"Primero abre Miiverse una vez desde el menú de Wii U y termina de configurarlo.", u"Han sido muchos seguidos. Espera un minuto.", u"Miiverse no ha podido hacerlo. Prueba más tarde.", u"Reintentar", u"Publicar", u"Cambiar el texto", u"Imagen del juego", u"va incluida", u"no se incluye", u"Todos en Miiverse pueden ver este mensaje.", u"Publicando...", u"¡Tu mensaje está en Miiverse!", u"¡Mola!", u"respuestas", u"Hacer un dibujo", u"con el lápiz en el GamePad", u"Cambiar el dibujo", u"Listo", u"¡Mola! (tu mensaje)"},
      {u"Miiverse", u"messaggi dei giocatori", u"Scrivi un messaggio", u"con la tastiera di Wii U", u"Caricamento dei messaggi...", u"Ancora nessun messaggio. Sii il primo!", u"Nessuna connessione a Miiverse.", u"Prima accedi su questa Wii U con un account Protarium.", u"Prima apri Miiverse una volta dal menu Wii U e completa la configurazione.", u"Sono tanti in una volta. Aspetta un minuto.", u"Miiverse non ci è riuscito. Riprova più tardi.", u"Riprova", u"Pubblica", u"Cambia il testo", u"Immagine del gioco", u"allegata", u"non allegata", u"Tutti su Miiverse possono vedere questo messaggio.", u"Pubblicazione...", u"Il tuo messaggio è su Miiverse!", u"Yeah!", u"risposte", u"Fai un disegno", u"con lo stilo sul GamePad", u"Cambia il disegno", u"Fatto", u"Yeah! (il tuo messaggio)"},
      {u"Miiverse", u"berichten van spelers", u"Schrijf een bericht", u"met het toetsenbord van de Wii U", u"Berichten ophalen...", u"Hier staat nog niets. Plaats jij het eerste bericht?", u"Geen verbinding met Miiverse.", u"Meld je eerst op deze Wii U aan met een Protarium-account.", u"Open Miiverse eerst één keer in het Wii U-menu en stel het helemaal in.", u"Dat waren er veel achter elkaar. Wacht een minuutje.", u"Dat lukte niet op Miiverse. Probeer het straks opnieuw.", u"Opnieuw proberen", u"Plaatsen", u"Tekst aanpassen", u"Beeld uit het spel", u"gaat mee", u"gaat niet mee", u"Iedereen op Miiverse kan dit bericht zien.", u"Plaatsen...", u"Je bericht staat op Miiverse!", u"Yeah!", u"reacties", u"Maak een tekening", u"met de stylus op de GamePad", u"Tekening aanpassen", u"Klaar", u"Yeah! (je eigen bericht)"}};
   int l = port_language();
   return texts[l >= 0 && l < LANGUAGES ? l : 0][i];
}
static const uint16_t *mv_problem(int state)
{
   return mv_text(state == MV_NO_NET ? MW_NO_NET : state == MV_NO_ACCOUNT ? MW_ACCOUNT : state == MV_NOT_SET_UP ? MW_SET_UP : state == MV_TOO_MANY ? MW_MANY : MW_FAILED);
}

// Pictures of posts, between the menu's parts and its letters
#define MV_DRAWS 9 // the Workshop has the most
static PadVertex *sMvVerts;
static struct { GX2Texture *t; int pad; } sMvDraw[MV_DRAWS];
static int sMvDraws;
static int sMvPad; // what is made now is for the GamePad
static void mv_picture(GX2Texture *t, float x, float y, float w, float h) // as large as fits, in the middle
{
   if (!sMvVerts && !(sMvVerts = MEMAllocFromDefaultHeapEx(4 * MV_DRAWS * 6 * sizeof(PadVertex), 256))) return;
   if (!t || sMvDraws >= MV_DRAWS) return;
   float tw = (float)t->surface.width, th = (float)t->surface.height, z = w / tw < h / th ? w / tw : h / th;
   sPadV = sMvVerts + 6 * (MV_DRAWS * (sFrame & 3) + (uint32_t)sMvDraws);
   sPadN = 0;
   lobby_quad((x + (w - tw * z) / 2) / 1.5f, (y + (h - th * z) / 2) / 1.5f, tw * z / 1.5f, th * z / 1.5f, 0.5f / tw, 0.5f / th, 1 - 1 / tw, 1 - 1 / th, 0xFFFFFF, 1);
   sPadN = 0;
   sMvDraw[sMvDraws].pad = sMvPad;
   sMvDraw[sMvDraws++].t = t;
}
static void mv_draw(int pad) { for (int i = 0; i < sMvDraws; i++) if (sMvDraw[i].pad == pad) pad_submit(sMvDraw[i].t, sMvVerts + 6 * (MV_DRAWS * (sFrame & 3) + (uint32_t)i), 1); }

// The drawing, on white paper; made again when a line is added, each time in another texture (the GPU may still have the last)
static GX2Texture *ink_texture(void)
{
   static GX2Texture t[4];
   static int now = -1;
   static uint32_t turn;
   uint32_t is = port_ink_turn;
   if (now >= 0 && is == turn) return &t[now];
   int i = (now + 1) & 3;
   if (!t[i].surface.image) {
      GX2Surface *s = &t[i].surface;
      s->dim = GX2_SURFACE_DIM_TEXTURE_2D;
      s->use = GX2_SURFACE_USE_TEXTURE;
      s->width = INK_W; s->height = INK_H; s->depth = s->mipLevels = 1;
      s->format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
      s->tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
      t[i].viewNumMips = t[i].viewNumSlices = 1;
      t[i].compMap = 0x00010203;
      GX2CalcSurfaceSizeAndAlignment(s);
      GX2InitTextureRegs(&t[i]);
      if (!(s->image = MEMAllocFromDefaultHeapEx(s->imageSize, (int)s->alignment))) return NULL;
   }
   uint32_t *to = t[i].surface.image;
   for (int y = 0; y < INK_H; y++) for (int x = 0; x < INK_W; x++) to[(uint32_t)y * t[i].surface.pitch + (uint32_t)x] = port_ink[y][x] ? 0x1A0808FF : 0xFFFFFFFF;
   DCFlushRange(to, t[i].surface.imageSize);
   GX2Invalidate(GX2_INVALIDATE_MODE_CPU_TEXTURE, to, t[i].surface.imageSize);
   turn = is;
   now = i;
   return &t[i];
}
