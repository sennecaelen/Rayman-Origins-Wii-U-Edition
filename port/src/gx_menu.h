#define SONG_NAMES
#include "music_tab.h"
// Draws the main menu, the Dream menu, the list of achievements and their notice (mainmenu.c, awards.c). The main menu is over the forest of the title screen, on the TV and the GamePad. Its parts and letters are
// one picture in own.hd, made by edition/art/menu_screen.py, which also makes gx_menu_tab.h. Included by gx_render.c.
#include "gx_menu_tab.h"
#include "mainmenu.h"
#include "gx_dream_tab.h"
#define TEXTS_PLAYER_OF(p) (9200u + 10u * (uint32_t)(p)) // controls.c
static PadInfo sMenuPad;
#define MENU_ID 0x5749504Du // the picture's "hash" in own.hd
#define DREAM_ID 0x4452454Du
#define MENU_QUADS 1800
static int sMenuPicture = -1, sDreamPicture = -1, sMenuN, sDreamN;
static PadVertex *sMenuVerts, *sMenuV, *sDreamVerts, *sDreamV;
#define DREAM_QUADS 320
#define FIGURE_QUADS 200

static void menu_init(void) // render thread, after pad_init
{
   for (uint32_t i = 0; i < sHdCount; i++)
      if (sHdFile[i].own && sHdFile[i].hash[0] == MENU_ID && sHdFile[i].hash[1] == MENU_CHECK) sMenuPicture = (int)i;
   for (uint32_t i = 0; i < sHdCount; i++)
      if (sHdFile[i].own && sHdFile[i].hash[0] == DREAM_ID && sHdFile[i].hash[1] == DREAM_CHECK) sDreamPicture = (int)i;
   if (sPadVerts && sMenuPicture >= 0 && sDreamPicture >= 0) sDreamVerts = MEMAllocFromDefaultHeapEx(4 * 6 * DREAM_QUADS * sizeof(PadVertex), 256);
   if (sDreamVerts) sMenuVerts = MEMAllocFromDefaultHeapEx(4 * 6 * MENU_QUADS * sizeof(PadVertex), 256);
   if (!sMenuVerts) { WHBLogPrintf("[menu] no picture for the main menu"); return; }
   hd_use((uint32_t)sMenuPicture * 2 + 1, 0);
   port_mainmenu.ready = 1;
}

// A piece of the picture, sx by sy times its size, with its point ox, oy at x, y (points of 1280 x 720)
static void menu_piece(float u, float v, float w, float h, float ox, float oy, float x, float y, float sx, float sy, uint32_t rgb, float alpha)
{
   static const uint8_t corner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
   if (sMenuN >= MENU_QUADS || alpha <= 0) return;
   PadVertex *q = sMenuV + 6 * sMenuN++;
   for (int i = 0; i < 6; i++, q++) {
      float a = corner[i][0] * w, b = corner[i][1] * h;
      q->pos[0] = (x + (a - ox) * sx) / 640.0f - 1.0f;
      q->pos[1] = 1.0f - (y + (b - oy) * sy) / 360.0f;
      q->pos[2] = (u + a) / MENU_W;
      q->pos[3] = (v + b) / MENU_H;
      q->col[0] = (float)(rgb >> 16 & 255) / 255.0f;
      q->col[1] = (float)(rgb >> 8 & 255) / 255.0f;
      q->col[2] = (float)(rgb & 255) / 255.0f;
      q->col[3] = alpha;
   }
}
static void menu_part(int p, float x, float y, float sx, float sy, uint32_t rgb, float alpha)
{
   menu_piece(kMenu[p].x, kMenu[p].y, kMenu[p].w, kMenu[p].h, kMenu[p].ox, kMenu[p].oy, x, y, sx, sy, rgb, alpha);
}

// The same from the other picture, which is always under this one
static void dream_piece(int p, float x, float y, float sx, float sy, float cut, float alpha) // cut: how much of its width
{
   static const uint8_t corner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
   if (sDreamN >= DREAM_QUADS || alpha <= 0) return;
   PadVertex *q = sDreamV + 6 * sDreamN++;
   for (int i = 0; i < 6; i++, q++) {
      float a = corner[i][0] * kDream[p].w * cut, b = corner[i][1] * kDream[p].h;
      q->pos[0] = (x + (a - kDream[p].ox) * sx) / 640.0f - 1.0f;
      q->pos[1] = 1.0f - (y + (b - kDream[p].oy) * sy) / 360.0f;
      q->pos[2] = (kDream[p].x + a * kDream[p].fine) / DREAM_W;
      q->pos[3] = (kDream[p].y + b * kDream[p].fine) / DREAM_H;
      q->col[0] = q->col[1] = q->col[2] = 1;
      q->col[3] = alpha;
   }
}
static void dream_slice(int p, float from, float to, float x, float y, float wide, float z) // only a strip of it, made as wide as asked
{
   int first = 6 * sDreamN;
   dream_piece(p, x, y, 1, z, 1, 1);
   if (first == 6 * sDreamN) return;
   for (int i = 0; i < 6; i++) {
      PadVertex *q = sDreamV + first + i;
      int right = i == 1 || i == 2 || i == 4;
      q->pos[0] = (x + (right ? wide : 0)) / 640.0f - 1.0f;
      q->pos[2] = (kDream[p].x + (right ? to : from) * kDream[p].fine) / DREAM_W;
   }
}
static void dream_tab(int p, float x, float y, float wide) // a tab of any width: only its middle is stretched, not its edges and the notch
{
   float w = kDream[p].w, l = 42, r = 74, all = wide + w - 178, left = x - kDream[p].ox;
   if (all < l + r + 4) all = l + r + 4;
   dream_slice(p, 0, l, left, y, l, 1);
   dream_slice(p, l, w - r, left + l, y, all - l - r, 1);
   dream_slice(p, w - r, w, left + all - r, y, r, 1);
}
static void dream_turn(int p, float x, float y, float z, float turn, float alpha) // turned about its point, in radians
{
   int first = 6 * sDreamN;
   dream_piece(p, x, y, z, z, 1, alpha);
   float c = cosf(turn), s = sinf(turn), cx = x / 640.0f - 1.0f, cy = 1.0f - y / 360.0f;
   for (PadVertex *q = sDreamV + first; q < sDreamV + 6 * sDreamN; q++) {
      float a = (q->pos[0] - cx) * 640, b = (q->pos[1] - cy) * 360;
      q->pos[0] = cx + (a * c - b * s) / 640;
      q->pos[1] = cy + (a * s + b * c) / 360;
   }
}
static void dream_part(int p, float x, float y, float z, float alpha) { dream_piece(p, x, y, z, z, 1, alpha); }

static int menu_letter(int font, uint32_t code)
{
   for (int i = kMenuFonts[font].first, n = i + kMenuFonts[font].count; i < n; i++) if (kMenuLetters[i].code == code) return i;
   return -1;
}
#define NO_EDGES 0xFFFFFFFFu
// y: the top of a capital, size: its height; at: 0 x is the left, 0.5 the middle, 1 the right. Returns the width.
static float menu_write(const uint16_t *t, float x, float y, float size, uint32_t rgb, uint32_t edge, float at, float alpha)
{
   if (!t) return 0; // a text the localisation.loc on the card does not have
   int font = size <= 18 ? 0 : size <= 26 ? 1 : 2; // never from smaller letters
   float z = size / kMenuFonts[font].size, wide = 0;
   for (const uint16_t *p = t; *p; p++) { int g = menu_letter(font, *p); wide += g < 0 ? MENU_SPACE * kMenuFonts[font].size : kMenuLetters[g].next; }
   x -= wide * z * at;
   for (int layer = edge == NO_EDGES; layer < 2; layer++) {
      float q = x;
      for (const uint16_t *p = t; *p; p++) {
         int g = menu_letter(font, *p);
         if (g < 0) { q += MENU_SPACE * kMenuFonts[font].size * z; continue; }
         menu_piece(layer ? kMenuLetters[g].x : kMenuLetters[g].ex, layer ? kMenuLetters[g].y : kMenuLetters[g].ey, kMenuLetters[g].w, kMenuLetters[g].h, 0, 0,
                    q + kMenuLetters[g].dx * z, y + kMenuLetters[g].dy * z, z, z, layer ? rgb : edge, alpha);
         q += kMenuLetters[g].next * z;
      }
   }
   return wide * z;
}

static float menu_wide(const uint16_t *t, float size)
{
   if (!t) return 0; // a text the localisation.loc on the card does not have
   int font = size <= 18 ? 0 : size <= 26 ? 1 : 2; // never from smaller letters
   float wide = 0;
   for (const uint16_t *p = t; *p; p++) { int g = menu_letter(font, *p); wide += g < 0 ? MENU_SPACE * kMenuFonts[font].size : kMenuLetters[g].next; }
   return wide * size / kMenuFonts[font].size;
}
static void menu_fit(const uint16_t *t, float x, float y, float size, uint32_t rgb, uint32_t edge, float at, float most, float alpha) // smaller if it has to be
{
   if (!t) return; // a text the localisation.loc on the card does not have
   float w = menu_wide(t, size), z = w > most ? most / w : 1;
   menu_write(t, x, y + size * (1 - z) / 2, size * z, rgb, edge, at, alpha);
}
static const uint16_t *menu_ascii(const char *s)
{
   static uint16_t t[8][40];
   static int n;
   uint16_t *o = t[n++ & 7];
   int i = 0;
   for (; s[i] && i < 39; i++) o[i] = (uint8_t)s[i];
   o[i] = 0;
   return o;
}
static const uint16_t *menu_join(const char *a, const uint16_t *b, const char *c) // "12 of 36"
{
   static uint16_t t[4][64];
   static int n;
   uint16_t *o = t[n++ & 3];
   int i = 0;
   for (; *a && i < 20; a++) o[i++] = (uint8_t)*a;
   o[i++] = ' ';
   while (*b && i < 40) o[i++] = *b++;
   o[i++] = ' ';
   while (*c && i < 63) o[i++] = (uint8_t)*c++;
   o[i] = 0;
   return o;
}

// English, French, German, Spanish, Italian, Dutch
enum { MT_PLAY, MT_DREAM, MT_CREDITS, MT_BACK, MT_GAME, MT_EDITION, MT_PORT, MT_CLOUD, MT_HELP, MT_ONLINE, MT_AWARDS, MT_PLAYERS, MT_CONTROLS, MT_LANGUAGE,
       MT_ONLINE2, MT_PLAYERS2, MT_CONTROLS2, MT_LANGUAGE2, MT_OF, MT_OPEN, MT_TO_GAME, MT_NEW, MT_DONE, MT_ASK, MT_ASK2, MT_YES, MT_NO,
       MT_PROGRESS, MT_OPTIONS, MT_PLAY3, MT_ONLINE3, MT_OPTIONS3, MT_FOUND, MT_MEDALS, MT_CUPS, MT_TEETH, MT_WORLDS, MT_TAB, MT_CHANGE, MT_CHOOSE, MT_ON, MT_OFF,
       MT_JUMP, MT_BUTTONS, MT_RUMBLE, MT_SCREEN, MT_WHO, MT_WHOON, MT_LANG, MT_ONLINE4, MT_SHORT,
       MT_CAGES, MT_WITHIN, MT_NOTYET, MT_BOSS, MT_ONETOOTH, MT_HIDDEN, MT_ALL, MT_LUMS, MT_LEVELS, MT_BEST, MT_COUNT };
static const uint16_t *const kMenuTexts[LANGUAGES][MT_COUNT] = {
   {u"Play", u"Dream Menu", u"Credits", u"Back", u"The game", u"Wii U Edition", u"The native Wii U port", u"Cloudflare manager", u"Made with", u"Online", u"Achievements", u"Players", u"Controls", u"Language",
    u"Play together, each at home", u"who plays with what", u"buttons and rumble", u"English", u"of", u"Open", u"Back to the game", u"Achievement unlocked!", u"Unlocked", u"Go online?", u"Your game is saved, then you go to the title screen.", u"Yes", u"No",
    u"Progress", u"Options", u"choose a save", u"together, each at home", u"controls, players, language", u"discovered", u"Full medallions", u"Trophies", u"Skull Teeth", u"World by world", u"Other tab", u"Change", u"Choose", u"On", u"Off", u"Which button makes you jump.", u"Where A, B, X and Y are: as on Nintendo or as on Xbox.", u"The controller shakes when something hits you.", u"The GamePad shows Lums, Electoons and players instead of the game.", u"A: give this player another controller.", u"A: this player joins in or not.", u"The whole game changes at once.", u"Play together over the internet, each on their own Wii U.", u"achievements, players, controls",
    u"Cages", u"Within", u"Not yet", u"The boss", u"Skull Tooth", u"Not discovered yet", u"Everything found!", u"Lums", u"All levels", u"best"},
   {u"Jouer", u"Menu des rêves", u"Crédits", u"Retour", u"Le jeu", u"Wii U Edition", u"Le portage natif sur Wii U", u"Responsable Cloudflare", u"Réalisé avec", u"En ligne", u"Succès", u"Joueurs", u"Commandes", u"Langue",
    u"Jouer ensemble, chacun chez soi", u"qui joue avec quoi", u"boutons et vibrations", u"Français", u"sur", u"Ouvrir", u"Retour au jeu", u"Succès déverrouillé !", u"Obtenu", u"Aller en ligne ?", u"Ta partie est sauvegardée, puis tu vas à l'écran titre.", u"Oui", u"Non",
    u"Progression", u"Options", u"choisir une sauvegarde", u"ensemble, chacun chez soi", u"commandes, joueurs, langue", u"découvert", u"Médaillons complets", u"Trophées", u"Dents de crâne", u"Monde par monde", u"Autre onglet", u"Changer", u"Choisir", u"Oui", u"Non", u"Le bouton pour sauter.", u"La place de A, B, X et Y : comme chez Nintendo ou Xbox.", u"La manette vibre quand tu es touché.", u"Le GamePad montre Lums, Electoons et joueurs au lieu du jeu.", u"A : donner une autre manette à ce joueur.", u"A : ce joueur participe ou non.", u"Tout le jeu change aussitôt.", u"Jouer ensemble par internet, chacun sur sa Wii U.", u"succès, joueurs, commandes",
    u"Cages", u"En moins de", u"Pas encore", u"Le boss", u"Dent de crâne", u"Pas encore découvert", u"Tout est trouvé !", u"Lums", u"Tous les niveaux", u"record"},
   {u"Spielen", u"Traummenü", u"Credits", u"Zurück", u"Das Spiel", u"Wii U Edition", u"Die native Wii-U-Portierung", u"Cloudflare-Manager", u"Gemacht mit", u"Online", u"Erfolge", u"Spieler", u"Steuerung", u"Sprache",
    u"Zusammen spielen, jeder zu Hause", u"wer womit spielt", u"Tasten und Vibration", u"Deutsch", u"von", u"Öffnen", u"Zurück zum Spiel", u"Erfolg freigeschaltet!", u"Geschafft", u"Online gehen?", u"Dein Spiel wird gespeichert, dann geht es zum Titelbild.", u"Ja", u"Nein",
    u"Fortschritt", u"Optionen", u"Spielstand wählen", u"zusammen, jeder zu Hause", u"Steuerung, Spieler, Sprache", u"entdeckt", u"Volle Medaillons", u"Pokale", u"Totenkopfzähne", u"Welt für Welt", u"Anderer Reiter", u"Ändern", u"Wählen", u"An", u"Aus", u"Mit welcher Taste du springst.", u"Wo A, B, X und Y liegen: wie bei Nintendo oder Xbox.", u"Der Controller vibriert, wenn dich etwas trifft.", u"Das GamePad zeigt Lums, Electoons und Spieler statt des Spiels.", u"A: diesem Spieler einen anderen Controller geben.", u"A: dieser Spieler macht mit oder nicht.", u"Das ganze Spiel wechselt sofort.", u"Zusammen über das Internet spielen, jeder auf seiner Wii U.", u"Erfolge, Spieler, Steuerung",
    u"Käfige", u"Unter", u"Noch nicht", u"Der Boss", u"Totenkopfzahn", u"Noch nicht entdeckt", u"Alles gefunden!", u"Lums", u"Alle Levels", u"Rekord"},
   {u"Jugar", u"Menú de los sueños", u"Créditos", u"Atrás", u"El juego", u"Wii U Edition", u"El port nativo para Wii U", u"Encargado de Cloudflare", u"Hecho con", u"En línea", u"Logros", u"Jugadores", u"Controles", u"Idioma",
    u"Jugar juntos, cada uno en casa", u"quién juega con qué", u"botones y vibración", u"Español", u"de", u"Abrir", u"Volver al juego", u"¡Logro desbloqueado!", u"Conseguido", u"¿Jugar en línea?", u"Se guarda tu partida y vas a la pantalla de título.", u"Sí", u"No",
    u"Progreso", u"Opciones", u"elegir partida", u"juntos, cada uno en casa", u"controles, jugadores, idioma", u"descubierto", u"Medallones completos", u"Trofeos", u"Dientes de calavera", u"Mundo por mundo", u"Otra pestaña", u"Cambiar", u"Elegir", u"Sí", u"No", u"Con qué botón saltas.", u"Dónde están A, B, X e Y: como en Nintendo o en Xbox.", u"El mando vibra cuando algo te golpea.", u"El GamePad muestra Lums, Electoons y jugadores en vez del juego.", u"A: dar otro mando a este jugador.", u"A: este jugador participa o no.", u"Todo el juego cambia al momento.", u"Jugar juntos por internet, cada uno en su Wii U.", u"logros, jugadores, controles",
    u"Jaulas", u"En menos de", u"Todavía no", u"El jefe", u"Diente de calavera", u"Aún sin descubrir", u"¡Todo encontrado!", u"Lums", u"Todos los niveles", u"récord"},
   {u"Gioca", u"Menu dei sogni", u"Crediti", u"Indietro", u"Il gioco", u"Wii U Edition", u"Il port nativo per Wii U", u"Responsabile Cloudflare", u"Fatto con", u"Online", u"Obiettivi", u"Giocatori", u"Comandi", u"Lingua",
    u"Giocare insieme, ognuno a casa", u"chi gioca con cosa", u"pulsanti e vibrazione", u"Italiano", u"di", u"Apri", u"Torna al gioco", u"Obiettivo sbloccato!", u"Ottenuto", u"Andare online?", u"La partita viene salvata, poi vai alla schermata del titolo.", u"Sì", u"No",
    u"Progressi", u"Opzioni", u"scegli un salvataggio", u"insieme, ognuno a casa", u"comandi, giocatori, lingua", u"scoperto", u"Medaglioni completi", u"Trofei", u"Denti di teschio", u"Mondo per mondo", u"Altra scheda", u"Cambia", u"Scegli", u"Sì", u"No", u"Con quale pulsante salti.", u"Dove sono A, B, X e Y: come su Nintendo o su Xbox.", u"Il controller vibra quando vieni colpito.", u"Il GamePad mostra Lum, Electoon e giocatori al posto del gioco.", u"A: dai un altro controller a questo giocatore.", u"A: questo giocatore partecipa o no.", u"Tutto il gioco cambia subito.", u"Giocare insieme via internet, ognuno sulla propria Wii U.", u"obiettivi, giocatori, comandi",
    u"Gabbie", u"Entro", u"Non ancora", u"Il boss", u"Dente di teschio", u"Non ancora scoperto", u"Trovato tutto!", u"Lum", u"Tutti i livelli", u"record"},
   {u"Spelen", u"Droommenu", u"Credits", u"Terug", u"Het spel", u"Wii U Edition", u"De native Wii U-port", u"Cloudflare-manager", u"Gemaakt met", u"Online", u"Achievements", u"Spelers", u"Besturing", u"Taal",
    u"samen spelen, elk thuis", u"wie speelt waarmee", u"knoppen en trillen", u"Nederlands", u"van", u"Openen", u"Terug naar het spel", u"Achievement behaald!", u"Behaald", u"Online gaan?", u"Je spel wordt opgeslagen, daarna ga je naar het titelscherm.", u"Ja", u"Nee",
    u"Voortgang", u"Opties", u"save kiezen", u"samen, elk thuis", u"besturing, spelers, taal", u"ontdekt", u"Volle medaillons", u"Bokalen", u"Schedeltanden", u"Per wereld", u"Ander tabblad", u"Wijzigen", u"Kiezen", u"Aan", u"Uit", u"Met welke knop je springt.", u"Waar A, B, X en Y zitten: zoals bij Nintendo of bij Xbox.", u"De controller trilt als iets je raakt.", u"De GamePad toont Lums, Electoons en spelers in plaats van het spel.", u"A: deze speler een andere controller geven.", u"A: deze speler doet mee of niet.", u"Het hele spel verandert meteen.", u"Samen spelen via internet, elk op je eigen Wii U.", u"achievements, spelers, besturing",
    u"Kooien", u"Binnen", u"Nog niet", u"De baas", u"Schedeltand", u"Nog niet ontdekt", u"Alles gevonden!", u"Lums", u"Alle levels", u"record"}};

static const uint16_t *menu_dream_word(void) { int l = port_language(); return kMenuTexts[l >= 0 && l < LANGUAGES ? l : 0][MT_DREAM]; }

static float menu_ease(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return 1 - (1 - t) * (1 - t) * (1 - t); }
#define MENU_EDGE 0x3A0204

// Bottom left, at the height of the game's own "Select (A)" on the right
static void menu_key(int part, const uint16_t *text, float alpha)
{
   menu_part(part, 118, 638, 1.1f, 1.1f, 0xFFFFFF, alpha);
   menu_write(text, 158, 627, 22, 0xFFFFFF, 0x1A0808, 0, alpha);
}

#define RED_EDGE 0x5A0000
#define BROWN 0x9C5A20
#define DARK_RED 0x7A2A00
static float menu_wave(double now, float period) { return sinf((float)fmod(now, period) / period * 6.2831853f); }
static float menu_spring(float t) { return t < 0 ? 0 : t > 0.45f ? 1 : 1 - cosf(t * 20) * (1 - t / 0.45f); } // to 1, a little past it, and still

// The buttons at the bottom; of a Wii Remote on its side 2 and 1, - and +
typedef struct { uint8_t key; const uint16_t *text; } Hint; // no text: right before the next one
static void hints(const Hint *h, int n, float x, float y, int remote)
{
   for (int i = 0; i < n; i++) {
      int k = h[i].key;
      if (remote) k = k == DP_HINT_A ? DP_HINT_TWO : k == DP_HINT_B ? DP_HINT_ONE : k == DP_HINT_L ? DP_HINT_MINUS : k == DP_HINT_R ? DP_HINT_PLUS : k;
      dream_part(k, x, y, 1, 1);
      x += h[i].text ? 28 : 42;
      if (h[i].text) x += menu_write(h[i].text, x, y - 9, 18, 0xFFFFFF, RED_EDGE, 0, 1) + 40;
   }
}

// ---------------------------------------------------------------------------------------
// Rayman, who really stands there: the game's own animation (figure_draw_of in gx_lobby.h)
// ---------------------------------------------------------------------------------------
static Figure sHome;
static PadVertex *sHomeVerts;
static struct { GX2Texture *t; PadVertex *v; int quads; } sHomeBatch[48];
static int sHomeBatches;
static void rayman_draw(float x, float y, float size, double now) // x, y: his feet, in points of 1280 x 720
{
   if (!sHome.pictures && port_mainmenu.art && !memcmp(port_mainmenu.art, "RLB1", 4)) figure_read(&sHome, port_mainmenu.art + 8, 0);
   if (!sHome.pictures) return;
   if (!sHomeVerts && !(sHomeVerts = MEMAllocFromDefaultHeapEx(4 * 6 * FIGURE_QUADS * sizeof(PadVertex), 256))) return;
   sPadV = sHomeVerts + 6 * FIGURE_QUADS * (sFrame & 3);
   sPadN = sLobbyBatches = sLobbyUsed = 0;
   figure_draw_of(&sHome, 0, fmod(now, 1000), x / 1.5f, y / 1.5f, size / 1.5f, 1, 0xFFFFFF, 1);
   for (; sHomeBatches < sLobbyBatches && sHomeBatches < 48; sHomeBatches++) {
      sHomeBatch[sHomeBatches].t = sLobbyBatch[sHomeBatches].t;
      sHomeBatch[sHomeBatches].v = sLobbyBatch[sHomeBatches].v;
      sHomeBatch[sHomeBatches].quads = sLobbyBatch[sHomeBatches].quads;
   }
   sLobbyBatches = 0;
}

static const uint16_t *menu_sum(int a, const uint16_t *of, int b)
{
   char p[12], q[12];
   snprintf(p, sizeof(p), "%d", a);
   snprintf(q, sizeof(q), "%d", b);
   return menu_join(p, of, q);
}
static void menu_round(int p, float end, float x, float y, float wide, float z) // a round bar of any width: only its middle is made longer. x, y: its corner
{
   float w = kDream[p].w, edge = kDream[p].ox, a = (end + edge) * z, mid = wide - 2 * end * z;
   dream_slice(p, 0, end + edge, x - edge * z, y, a, z);
   if (mid > 0) dream_slice(p, end + edge, w - end - edge, x + end * z, y, mid, z);
   dream_slice(p, w - end - edge, w, x + end * z + (mid > 0 ? mid : 0), y, a, z);
}
static void menu_bar(float x, float y, float wide, float high, float part)
{
   float z = high / 26, in = wide - 6 * z, fill = in * (part > 1 ? 1 : part);
   menu_round(DP_BAR, 13, x, y, wide, z);
   if (part > 0) menu_round(DP_FILL, 10, x + 3 * z, y + 3 * z, fill > 20 * z ? fill : 20 * z, z);
}
enum { MU_TAB, MU_SUB, MU_OWN, MU_OWN2, MU_PLAY, MU_NOW, MU_HELP, MU_COUNT };
static const uint16_t *menu_music_text(int i)
{
   static const uint16_t *const texts[LANGUAGES][MU_COUNT] = {
      {u"Music", u"choose a song", u"Standard music", u"every level its own song", u"Play", u"Now playing", u"The song you choose plays everywhere, in the levels too."},
      {u"Musique", u"choisis un morceau", u"Musique d'origine", u"chaque niveau a la sienne", u"Écouter", u"En cours de lecture", u"Le morceau choisi passe partout, aussi dans les niveaux."},
      {u"Musik", u"wähle ein Lied", u"Standardmusik", u"jedes Level hat sein eigenes Lied", u"Abspielen", u"Läuft gerade", u"Das gewählte Lied läuft überall, auch in den Levels."},
      {u"Música", u"elige una canción", u"Música original", u"cada nivel tiene la suya", u"Reproducir", u"Sonando ahora", u"La canción elegida suena en todas partes, también en los niveles."},
      {u"Musica", u"scegli un brano", u"Musica originale", u"ogni livello ha la sua", u"Ascolta", u"In riproduzione", u"Il brano scelto suona ovunque, anche nei livelli."},
      {u"Muziek", u"kies een nummer", u"Standaardmuziek", u"elk level zijn eigen muziek", u"Afspelen", u"Speelt nu", u"Het gekozen nummer speelt overal, ook in de levels."}};
   int l = port_language();
   return texts[l >= 0 && l < LANGUAGES ? l : 0][i];
}
static uint8_t menu_tab_name(int tab)
{
   static const uint8_t names[TABS] = {MT_PROGRESS, MT_AWARDS, MT_COUNT, MT_COUNT, MT_PLAYERS, MT_CONTROLS, MT_LANGUAGE, MT_ONLINE};
   return names[tab];
}
static const uint16_t *menu_tab_text(const uint16_t *const *t, int i) { return i == TAB_MUSIC ? menu_music_text(MU_TAB) : i == TAB_MIIVERSE ? mv_text(MW_TAB) : t[menu_tab_name(i)]; }

static void menu_two(const uint16_t *s, float x, float y, float size, float most) // on two lines when it is long
{
   uint16_t a[48];
   int n = 0, half = -1;
   for (; s && s[n] && n < 47; n++) a[n] = s[n];
   a[n] = 0;
   if (menu_wide(a, size) > most) for (int i = 1; i < n; i++) if (a[i] == ' ' && (half < 0 || abs(2 * i - n) < abs(2 * half - n))) half = i;
   if (half < 0) { menu_fit(a, x, y, size, 0xFFFFFF, RED_EDGE, 0.5f, most, 1); return; }
   a[half] = 0;
   menu_fit(a, x, y - size * 0.7f, size, 0xFFFFFF, RED_EDGE, 0.5f, most, 1);
   menu_fit(a + half + 1, x, y + size * 0.7f, size, 0xFFFFFF, RED_EDGE, 0.5f, most, 1);
}

// The levels of a world, and of the one chosen what there is to get
#define GREEN 0x2E8B2E
static int level_done(const LevelState *s) // nothing left
{
   return s->open && s->have == (1u << s->slots) - 1 && (!s->time[1] || s->cup) && (!s->goal[2] || s->most) && s->tooth != 1;
}
static void want(int part, float size, const uint16_t *what, const uint16_t *state, int have, float x, float y, float wide)
{
   dream_part(part, x + 24, y + 22, size, have ? 1 : 0.35f);
   menu_fit(what, x + 52, y + 2, 17, DARK_RED, NO_EDGES, 0, wide - 58, 1);
   menu_fit(state, x + 52, y + 27, 15, have ? GREEN : BROWN, NO_EDGES, 0, wide - 58, 1);
}
static const uint16_t *want_time(const uint16_t *before, int seconds) // "Within 1:30"
{
   static uint16_t o[4][40];
   static int k;
   char a[12];
   uint16_t *p = o[k++ & 3];
   int n = 0;
   snprintf(a, sizeof(a), "%d:%02d", seconds / 60, seconds % 60);
   for (; *before && n < 28; before++) p[n++] = *before;
   p[n++] = ' ';
   for (const char *c = a; *c; c++) p[n++] = (uint8_t)*c;
   p[n] = 0;
   return p;
}
static const uint16_t *want_lums(int n, const uint16_t *t)
{
   static uint16_t o[4][24];
   static int k;
   char a[12];
   uint16_t *p = o[k++ & 3];
   int i = 0;
   snprintf(a, sizeof(a), "%d ", n);
   for (const char *c = a; *c; c++) p[i++] = (uint8_t)*c;
   while (*t && i < 23) p[i++] = *t++;
   p[i] = 0;
   return p;
}
static void levels_build(const uint16_t *const *t, double now, double since, float in)
{
   const Progress *p = &port_progress;
   int w = port_mainmenu.world, n = p->world[w].levels, rows = (n + 1) / 2, spot = port_mainmenu.spot;
   static int was;
   static double moved, seen;
   if (spot != was || now - seen > 0.2) moved = now;
   was = spot;
   seen = now;
   menu_fit(port_text_of(p->world[w].name), 46, 114, 26, 0xFFD21F, RED_EDGE, 0, 640, 1);
   menu_fit(menu_sum(p->world[w].have, t[MT_OF], p->world[w].all), 1000, 117, 21, 0xFFFFFF, RED_EDGE, 1, 200, 1);
   menu_bar(1016, 115, 230, 24, menu_ease((float)since / 0.8f) * (float)p->world[w].have / (float)p->world[w].all);
   for (int k = 0; k < n; k++) {
      int i = k < spot ? k : k + 1; // the chosen one last, over the others
      if (k == n - 1) i = spot;
      const LevelState *s = &port_level_state[p->world[w].level[i]];
      float x = (i < rows ? 34 : 652) + 900 * (1 - menu_ease((float)since / 0.25f - 0.05f * (float)(i % rows))), y = 152 + 48 * (float)(i % rows);
      int on = i == spot;
      if (on) dream_piece(DP_LEFTSEL, x, y, 1.19f, 0.6f, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_piece(DP_LEFT, x, y, 1.19f, 0.6f, 1, 1);
      if (!s->open) { menu_write(menu_ascii("?"), x + 20, y + 13, 18, 0xB08A7A, NO_EDGES, 0, 1); continue; }
      menu_fit(port_text_of(s->name), x + 20, y + 13, 18, level_done(s) ? 0xFFD21F : on ? 0xFFFFFF : 0xFFCF9A, NO_EDGES, 0, s->tooth ? 490 : 286, 1);
      for (int e = 0; e < s->slots; e++) dream_part(DP_ELECTOON_S, x + 332 + 30 * (float)e, y + 21, 1, s->have >> e & 1 ? 1 : 0.22f);
      if (s->goal[2]) dream_part(DP_MEDAL, x + 526, y + 21, 0.6f, s->most ? 1 : 0.22f);
      if (s->time[1]) dream_part(DP_CUP, x + 564, y + 21, 0.44f, s->cup ? 1 : 0.22f);
      if (s->tooth) dream_part(DP_TOOTH, x + 564, y + 21, 0.62f, s->tooth == 2 ? 1 : 0.22f);
   }
   if (spot >= n) return;
   const LevelState *s = &port_level_state[p->world[w].level[spot]];
   float dy = 546 + 200 * (1 - in), hop = 6 * (1 - menu_spring((float)(now - moved)));
   dream_part(DP_DETAIL, 34, dy, 1, 1);
   if (!s->open) { menu_fit(t[MT_HIDDEN], 640, dy + 48 + hop, 26, BROWN, NO_EDGES, 0.5f, 1000, 1); return; }
   int all = level_done(s), cagesHave = 0, cagesAll = 0, lums = 0, boss = -1, time = -1, cells = 0;
   menu_fit(port_text_of(s->name), 62, dy + 18, 24, DARK_RED, NO_EDGES, 0, all ? 760 : 1120, 1);
   if (all) menu_fit(t[MT_ALL], 1216, dy + 20, 21, GREEN, NO_EDGES, 1, 340, 1);
   for (int e = 0; e < s->slots; e++) {
      int have = s->have >> e & 1;
      if (s->kind[e] == WANT_CAGE) { cagesAll++; cagesHave += have; }
      else if (s->kind[e] == WANT_TIME) time = have;
      else if (s->kind[e] == WANT_LUMS) lums |= (have ? 0x11 : 0x10) << (lums >> 4 & 1);
      else boss = have;
   }
   cells = (cagesAll > 0) + (boss >= 0) + (lums >> 4 & 1) + (lums >> 5 & 1) + (lums && s->goal[2]) + 2 * (time >= 0) + (s->tooth > 0);
   if (!cells) return;
   float x = 54, y = dy + 60 + hop, wide = cells > 4 ? 1172 / (float)cells : 270;
   const uint16_t *yes = t[MT_DONE], *no = t[MT_NOTYET], *best = s->best ? want_time(t[MT_BEST], s->best) : no;
   if (cagesAll) { want(DP_ELECTOON, 0.55f, t[MT_CAGES], menu_sum(cagesHave, t[MT_OF], cagesAll), cagesHave == cagesAll, x, y, wide); x += wide; }
   if (boss >= 0) { want(DP_ELECTOON, 0.55f, t[MT_BOSS], boss ? yes : no, boss, x, y, wide); x += wide; }
   for (int k = 0; k < 3; k++) {
      int have = k == 2 ? s->most : lums >> k & 1;
      if (!lums || (k < 2 ? !(lums >> (4 + k) & 1) : !s->goal[2])) continue;
      want(k == 2 ? DP_MEDAL : DP_ELECTOON, k == 2 ? 0.78f : 0.55f, want_lums(s->goal[k], t[MT_LUMS]), have ? yes : s->lums ? menu_sum(s->lums, t[MT_OF], s->goal[k]) : no, have, x, y, wide);
      x += wide;
   }
   if (time >= 0) {
      want(DP_ELECTOON, 0.55f, want_time(t[MT_WITHIN], s->time[0]), time ? yes : best, time, x, y, wide);
      want(DP_CUP, 0.58f, want_time(t[MT_WITHIN], s->time[1]), s->cup ? yes : best, s->cup, x + wide, y, wide);
      x += 2 * wide;
   }
   if (s->tooth) want(DP_TOOTH, 0.78f, t[MT_ONETOOTH], s->tooth == 2 ? yes : no, s->tooth == 2, x, y, wide);
}

static void progress_build(const uint16_t *const *t, double now, double since, float in)
{
   const Progress *p = &port_progress;
   float slide = 900 * (1 - in), grow = menu_ease((float)since / 0.8f); // the bars fill up
   char a[16];
   snprintf(a, sizeof(a), "%d%%", (int)((float)p->percent * grow + 0.5f));
   menu_write(menu_ascii(a), 200, 126, 54, 0xFFD21F, RED_EDGE, 0.5f, 1);
   menu_fit(t[MT_FOUND], 200, 192, 20, 0xFFFFFF, RED_EDGE, 0.5f, 300, 1);
   dream_part(DP_CARD, 390 + slide, 124, 1, 1);
   const struct { uint8_t part; const uint16_t *name; int have, all; } rows[] = {
      {DP_ELECTOON, u"Electoons", p->electoons, p->allElectoons}, {DP_MEDAL, t[MT_MEDALS], p->medals, p->allMedals}, {DP_CUP, t[MT_CUPS], p->cups, 31}, {DP_TOOTH, t[MT_TEETH], p->teeth, 10}};
   for (int i = 0; i < 4; i++) {
      float y = 160 + 63 * (float)i;
      dream_part(rows[i].part, 430 + slide, y, i == 0 || i == 2 ? 0.7f : 1, 1);
      menu_fit(rows[i].name, 470 + slide, y - 12, 23, DARK_RED, NO_EDGES, 0, 250, 1);
      menu_bar(735 + slide, y - 13, 330, 26, grow * (float)rows[i].have / (float)rows[i].all);
      menu_fit(menu_sum(rows[i].have, t[MT_OF], rows[i].all), 1222 + slide, y - 11, 21, DARK_RED, NO_EDGES, 1, 140, 1);
   }
   menu_write(t[MT_WORLDS], 392 + slide, 412, 24, 0xFFFFFF, RED_EDGE, 0, 1);
   for (int i = 0; i < WORLDS; i++) {
      float x = 392 + 172 * (float)i, y = 448 + 300 * (1 - menu_ease((float)since / 0.3f - 0.15f * (float)i));
      if (i == port_mainmenu.world) dream_piece(DP_PADSEL, x + 81, y + 93, 0.85f, 1.02f, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(p->world[i].open ? DP_WORLD0 + i : DP_CLOSED, x, y, 1, 1);
      menu_two(port_text_of(p->world[i].name), x + 81, y + 100, 16, 146);
      menu_bar(x + 16, y + 136, 130, 16, grow * (float)p->world[i].have / (float)p->world[i].all);
      menu_fit(menu_sum(p->world[i].have, t[MT_OF], p->world[i].all), x + 81, y + 159, 15, 0xFFFFFF, NO_EDGES, 0.5f, 146, 1);
   }
}

static void menu_row(int part, float x, float y, int on, double moved, double now) // under the text
{
   if (on) dream_part(part + 1, x, y, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
   (void)moved;
   dream_part(part, x, y, 1, 1);
}

// Players, controls, language
static void settings_build(const uint16_t *const *t, int tab, double now, double since, double moved, float in)
{
   int row = port_mainmenu.row;
   const uint16_t *help = NULL;
   for (int i = 0; i < port_mainmenu.rows; i++) {
      float x = 440 + 900 * (1 - menu_ease((float)since / 0.25f - 0.12f * (float)i)), y = (tab == TAB_LANGUAGE ? 126 : 150) + (tab == TAB_LANGUAGE ? 82 : 98) * (float)i;
      int on = i == row;
      uint32_t rgb = on ? 0xFFFFFF : 0xFFCF9A;
      if (tab == TAB_PLAYERS) {
         const PadInfo *info = &sMenuPad;
         int side = on ? port_mainmenu.side : -1;
         uint32_t who = info->players[i].who;
         int f = -1;
         for (int k = 0; k < CHARACTERS + port_extras; k++) if (port_character_id(k) == who) f = port_character_like(k);
         menu_row(DP_LEFT, x, y, side == 0, moved, now);
         menu_row(DP_RIGHT, x + 514, y, side == 1, moved, now);
         if (f >= 0) dream_part(DP_FACE0 + f, x + 44, y + 36, 1, info->players[i].playing ? 1 : 0.4f);
         menu_fit(port_text_of(TEXTS_PLAYER_OF(i) + (uint32_t)port_player_has(i)), x + 88, y + 24, 25, side == 0 ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 390, 1);
         menu_fit(t[port_player_state(i) == 1 ? MT_OFF : MT_ON], x + 514 + 123, y + 24, 25, port_player_state(i) == 1 ? 0xB08A7A : side == 1 ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0.5f, 220, 1);
         if (on) help = t[side ? MT_WHOON : MT_WHO];
      } else {
         menu_row(DP_ROW, x, y, on, moved, now);
         if (tab == TAB_CONTROLS) {
            static const uint8_t helps[] = {MT_JUMP, MT_BUTTONS, MT_RUMBLE, MT_SCREEN};
            if (i < 3) menu_fit(port_text_of(9110 + 10 * (uint32_t)i + (uint32_t)port_controls[i]), x + 34, y + 23, 27, rgb, RED_EDGE, 0, 690, 1);
            else {
               const uint16_t *name = port_text_of(9322); // not in a localisation.loc from before v1.1
               float w = menu_write(name && *name ? name : u"GamePad", x + 34, y + 23, 27, rgb, RED_EDGE, 0, 1);
               menu_write(menu_ascii(":"), x + 36 + w, y + 23, 27, rgb, RED_EDGE, 0, 1);
               menu_write(t[port_controls[CONTROL_PADSCREEN] ? MT_ON : MT_OFF], x + 56 + w, y + 23, 27, rgb, RED_EDGE, 0, 1);
            }
            if (on) help = t[helps[i]];
         } else {
            int mine = i == port_language();
            menu_write(kMenuTexts[i][MT_LANGUAGE2], x + 34, y + 23, 27, mine ? 0xFFD21F : rgb, RED_EDGE, 0, 1);
            if (mine) dream_part(DP_ELECTOON, x + 710, y + 36, 0.7f, 1);
            help = t[MT_LANG];
         }
      }
   }
   if (help) menu_fit(help, 445 + 900 * (1 - in), 628, 19, 0xFFE2A0, RED_EDGE, 0, 790, 1);
}

// The music: a list of songs, and the cover of the one chosen with its record
static void music_build(double now, double since, double moved, float in)
{
   int row = port_mainmenu.row, rows = SONGS + 1, pick = port_controls[CONTROL_MUSIC], first = row - 2, la = port_language();
   if (la < 0 || la >= LANGUAGES) la = 0;
   if (first > rows - 6) first = rows - 6;
   if (first < 0) first = 0;
   static double from, seen; // since when this cover is there
   static int was = -1;
   if (row != was || now - seen > 0.3) from = now;
   was = row;
   seen = now;
   int plays = row == pick;
   float out = menu_spring((float)(now - from) / 1.4f), slide = -460 * (1 - in), bump = plays ? 1 + 0.012f * menu_wave(now, 0.5f) : 1;
   dream_turn(DP_RECORD, 200 + 100 * out + slide, 282, 1, plays ? (float)fmod(now, 3) * 2.0944f : 0.4f, 1);
   dream_part(DP_COVER0 + row, 58 + slide - 132 * (bump - 1), 150 - 132 * (bump - 1), bump, 1);
   const uint16_t *name = row ? kSongs[row - 1].name[la] : menu_music_text(MU_OWN), *where = row ? port_text_of(kLevels[kSongs[row - 1].level].where) : menu_music_text(MU_OWN2);
   menu_fit(name, 225 + slide, 446, 30, 0xFFFFFF, RED_EDGE, 0.5f, 390, 1);
   menu_fit(where, 225 + slide, 494, 17, 0xFFE2A0, RED_EDGE, 0.5f, 390, 1);
   if (plays) menu_fit(menu_music_text(MU_NOW), 225 + slide, 534 + 2 * menu_wave(now, 1.6f), 19, 0xFFD21F, RED_EDGE, 0.5f, 390, 1);
   for (int i = first; i < first + 6 && i < rows; i++) {
      float x = 452 + 900 * (1 - menu_ease((float)since / 0.25f - 0.1f * (float)(i - first))), y = 124 + 82 * (float)(i - first);
      int on = i == row;
      menu_row(DP_ROW, x, y, on, moved, now);
      dream_part(DP_THUMB0 + i, x + 14, y + 8, 1, 1);
      menu_fit(i ? kSongs[i - 1].name[la] : menu_music_text(MU_OWN), x + 88, y + 14, 25, i == pick ? 0xFFD21F : on ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 580, 1);
      menu_fit(i ? port_text_of(kLevels[kSongs[i - 1].level].where) : menu_music_text(MU_OWN2), x + 88, y + 47, 14, on ? 0xFFE2A0 : 0xD8A888, NO_EDGES, 0, 580, 1);
      if (i == pick) for (int b = 0; b < 4; b++) dream_piece(DP_BEAT, x + 690 + 13 * (float)b, y + 52, 1, 0.62f + 0.38f * menu_wave(now + 0.37 * b, 0.62f + 0.11f * (float)(b * 3 % 4)), 1, 1);
   }
   menu_fit(menu_music_text(MU_HELP), 452 + 900 * (1 - in), 628, 17, 0xFFE2A0, RED_EDGE, 0, 680, 1);
   char a[16];
   snprintf(a, sizeof(a), "%d / %d", row + 1, rows);
   menu_write(menu_ascii(a), 1210 + 900 * (1 - in), 628, 17, 0xFFE2A0, RED_EDGE, 1, 1);
}

static int sMvMiddle; // x is the middle of the lines
static void mv_wrap(const uint16_t *s, float x, float y, float size, float wide, int lines, uint32_t rgb) // a text on lines; what does not fit ends in ...
{
   uint16_t a[280];
   int n = 0;
   for (; s[n] && n < 270; n++) a[n] = s[n];
   a[n] = 0;
   for (int i = 0, line = 0; i < n && line < lines; line++) {
      int end = i, space = -1;
      uint16_t keep;
      for (; end < n; end++) {
         keep = a[end + 1];
         a[end + 1] = 0;
         float w = menu_wide(a + i, size);
         a[end + 1] = keep;
         if (w > wide) break;
         if (a[end] == ' ') space = end;
      }
      int to = end >= n ? n : space > i ? space : end > i ? end : i + 1;
      keep = a[to];
      a[to] = 0;
      if (sMvMiddle) { menu_write(a + i, x, y, size, rgb, RED_EDGE, 0.5f, 1); a[to] = keep; y += size * 1.45f; for (i = to; a[i] == ' '; i++) {} continue; }
      float w = menu_write(a + i, x, y, size, rgb, NO_EDGES, 0, 1);
      if (line == lines - 1 && to < n) menu_write(u"...", x + w, y, size, rgb, NO_EDGES, 0, 1);
      a[to] = keep;
      y += size * 1.6f;
      for (i = to; a[i] == ' '; i++) {}
   }
}
static uint32_t mv_mark(const uint16_t *s) { uint32_t h = 5381; while (*s) h = h * 33 + *s++; return h | 1; }

// What was written, before it is posted
static void mv_ask_build(double now, float in)
{
   int row = port_mainmenu.row, busy = port_mv.screen == MV_SEND, w_, h_, p_, shot = port_shot(&w_, &h_, &p_) != NULL;
   float x = 212 + 900 * (1 - in);
   dream_part(DP_CARD, x, 124, 1, 1);
   if (port_mv.drawn) mv_picture(ink_texture(), x + 30, 146, shot ? 400 : 796, 224);
   else mv_wrap(port_mv.text, x + 36, 158, 24, shot ? 380 : 780, 5, DARK_RED);
   if (shot) {
      mv_picture(&sShotTex[sShotNow], x + 456, 146, 370, 208);
      if (!port_mv.withShot) menu_fit(mv_text(MW_OFF), x + 641, 366, 14, BROWN, NO_EDGES, 0.5f, 360, 1);
   }
   if (busy || port_mv.sent > MV_OK) menu_fit(busy ? mv_text(MW_SENDING) : mv_problem(port_mv.sent), 640, 420 + 2 * menu_wave(now, 1.4f), 22, busy ? 0xFFD21F : 0xFFFFFF, RED_EDGE, 0.5f, 1100, 1);
   else menu_fit(mv_text(MW_PUBLIC), 640, 422, 19, 0xFFE2A0, RED_EDGE, 0.5f, 1100, 1);
   for (int i = 0; i < 2 + shot && !busy; i++) {
      float y = 456 + 72 * (float)i, z = 0.72f;
      if (i == row) dream_part(DP_ROWSEL, 367, y, z, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(DP_ROW, 367, y, z, 1);
      menu_fit(mv_text(i == 0 ? MW_POST : i == 1 ? (port_mv.drawn ? MW_REDRAW : MW_CHANGE) : MW_PICTURE), i == 2 ? 392 : 640, y + 16, 22, i == row ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, i == 2 ? 0 : 0.5f, i == 2 ? 290 : 500, 1);
      if (i == 2) menu_fit(mv_text(port_mv.withShot ? MW_ON : MW_OFF), 890, y + 18, 18, port_mv.withShot ? 0xFFD21F : 0xD8A888, RED_EDGE, 1, 180, 1);
   }
}

static void mv_paper(float x, float y, float z) // the drawing 320 * z wide, with an edge
{
   dream_piece(DP_CARD, x - 12, y - 12, (INK_W * z + 24) / 856, (INK_H * z + 24) / 268, 1, 1);
   mv_picture(ink_texture(), x, y, INK_W * z, INK_H * z);
}
// On the GamePad while drawing: the paper and what to draw with (port_ink_touch has the same places)
static void mv_canvas_build(double now)
{
   dream_part(DP_BACK, 0, 0, 1, 1);
   mv_paper(1.5f * INK_X, 1.5f * INK_Y, 1.5f * 2.5f);
   for (int i = 0; i <= TOOL_CLEAR; i++) {
      float x = 1.5f * (INK_X + 88 * (float)i + 42), y = 1.5f * 382, z = port_ink_under == i + 1 ? 0.93f : 1;
      if (i == port_ink_tool) dream_part(DP_M_TOOLSEL, x, y, z, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(DP_M_TOOL0 + i, x, y, z, 1);
   }
   for (int i = 0; i < 2; i++) {
      float y = 1.5f * (332 + 66 * (float)i);
      dream_part(DP_PADBUTTON, 1.5f * 582, y, port_ink_under == TOOL_DONE + 1 + i ? 1.48f : 1.55f, 1);
      menu_fit(i ? kMenuTexts[port_language() >= 0 && port_language() < LANGUAGES ? port_language() : 0][MT_BACK] : mv_text(MW_DONE), 1.5f * 582 + 169, y + 25, 28, 0xFFFFFF, RED_EDGE, 0.5f, 290, 1);
   }
}

static void miiverse_build(double now, double since, double moved, float in)
{
   if (port_mv.screen == MV_ASK || port_mv.screen == MV_SEND) { mv_ask_build(now, in); return; }
   if (port_mv.screen == MV_DRAW) {
      mv_paper(240, 176, 2.5f);
      menu_fit(mv_text(MW_DRAW), 640, 522, 30, 0xFFFFFF, RED_EDGE, 0.5f, 900, 1);
      menu_fit(mv_text(MW_DRAW2), 640, 572, 19, 0xFFE2A0, RED_EDGE, 0.5f, 900, 1);
      return;
   }
   const MvFeed *f = port_mv.feed;
   int row = port_mainmenu.row, state = port_mv.state, rows = !f && state > MV_OK ? 1 : MV_FIRST + (f ? f->count : 0), first = row - 2;
   if (first > rows - 6) first = rows - 6;
   if (first < 0) first = 0;
   static double chosen; // when: the picture is only read once the choice stays
   static int was;
   if (row != was) { was = row; chosen = now; }
   float slide = -460 * (1 - in);
   const MvPost *p = f && row >= MV_FIRST && row < rows ? &f->post[row - MV_FIRST] : NULL;
   int fresh = port_mv.sent == MV_OK && OSGetSystemTime() - port_mv.sentAt < (OSTime)OSSecondsToTicks(6);
   if (!p) {
      dream_turn(DP_M_LOGO, 225 + slide, 290 - 8 * fabsf(menu_wave(now, fresh ? 1.0f : 2.4f)), 1, 0.06f * menu_wave(now, 3.1f), 1);
      const uint16_t *s = fresh ? mv_text(MW_SENT) : !f && state == MV_BUSY ? mv_text(MW_BUSY) : state > MV_OK ? mv_problem(state) : f && !f->count ? mv_text(MW_NONE) : mv_text(MW_SUB);
      sMvMiddle = 1;
      mv_wrap(s, 225 + slide, 456, 21, 380, 5, 0xFFFFFF);
      sMvMiddle = 0;
   } else {
      GX2Texture *t = now - chosen > 0.25 ? port_mv_picture(p, sFrame) : NULL;
      float y = 150;
      int who = (int)(mv_mark(p->name) % CHARACTERS);
      dream_part(DP_LEFT, 30 + slide, 130, 0.78f, 1);
      dream_part(DP_FACE_M0 + who, 72 + slide, 158, 0.8f, 1);
      menu_fit(p->name, 108 + slide, 148, 22, 0xFFFFFF, RED_EDGE, 0, 290, 1);
      y = 206;
      if (p->picture && !port_mv_failed(p)) {
         if (t) {
            float w = 380, h = w * (float)t->surface.height / (float)t->surface.width;
            if (h > 214) h = 214;
            mv_picture(t, 35 + slide, y, w, h);
            y += h + 18;
         } else { dream_turn(DP_ICON0 + 2 * TAB_MIIVERSE, 225 + slide, y + 104, 1.6f, (float)fmod(now, 2) * 3.1416f, 0.7f); y += 232; }
      }
      mv_wrap(p->body, 36 + slide, y + 4, 20, 384, (int)((600 - y) / 32), 0xFFFFFF);
      char a[16];
      snprintf(a, sizeof(a), "%d", p->yeahs);
      float w = menu_write(menu_ascii(a), 36 + slide, 618, 22, p->yeah ? 0xFFD21F : 0xFFE2A0, RED_EDGE, 0, 1);
      w += 10 + menu_write(mv_text(p->own ? MW_OWN : MW_YEAH), 46 + w + slide, 618, 22, p->yeah ? 0xFFD21F : 0xFFE2A0, RED_EDGE, 0, 1);
      if (p->replies) { snprintf(a, sizeof(a), "%d", p->replies); w += 40 + menu_write(menu_ascii(a), 76 + w + slide, 621, 17, 0xFFE2A0, RED_EDGE, 0, 1); menu_write(mv_text(MW_MORE), 46 + w + slide, 621, 17, 0xFFE2A0, RED_EDGE, 0, 1); }
   }
   for (int i = first; i < first + 6 && i < rows; i++) {
      float x = 452 + 900 * (1 - menu_ease((float)since / 0.25f - 0.1f * (float)(i - first))), y = 124 + 82 * (float)(i - first);
      int on = i == row;
      menu_row(DP_ROW, x, y, on, moved, now);
      if (i < MV_FIRST) {
         int again = !i && state > MV_OK;
         dream_part(i ? DP_M_TOOL0 + 1 : DP_ICON0 + 2 * TAB_MIIVERSE, x + 45, y + 36, i ? 0.52f : 0.95f, 1);
         menu_fit(mv_text(again ? MW_AGAIN : i ? MW_DRAW : MW_WRITE), x + 88, y + 14, 25, on ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 640, 1);
         menu_fit(again ? mv_problem(state) : mv_text(i ? MW_DRAW2 : MW_WRITE2), x + 88, y + 47, 14, on ? 0xFFE2A0 : 0xD8A888, NO_EDGES, 0, 640, 1);
         continue;
      }
      const MvPost *q = &f->post[i - MV_FIRST];
      dream_part(DP_FACE_M0 + (int)(mv_mark(q->name) % CHARACTERS), x + 45, y + 36, 0.9f, 1);
      menu_fit(q->name, x + 88, y + 12, 21, on ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 480, 1);
      mv_wrap(q->body, x + 88, y + 45, 15, 540, 1, on ? 0xFFE2A0 : 0xD8A888);
      char a[24];
      snprintf(a, sizeof(a), "%d", q->yeahs);
      float w = menu_write(menu_ascii(a), x + 734, y + 28, 19, q->yeah ? 0xFFD21F : 0xFFE2A0, RED_EDGE, 1, 1);
      dream_part(DP_ICON0 + 2 * TAB_MIIVERSE, x + 714 - w, y + 38, 0.42f, q->yeah ? 1 : 0.6f);
      if (!q->body[0] && q->picture == 1) dream_part(DP_M_TOOL0 + 1, x + 101, y + 52, 0.24f, 1); // a drawing
   }
   if (!f && state == MV_BUSY) menu_fit(mv_text(MW_BUSY), 832, 260 + 3 * menu_wave(now, 1.4f), 22, 0xFFE2A0, RED_EDGE, 0.5f, 700, 1);
}

static void online_tab_build(const uint16_t *const *t, double now, float in)
{
   float x = 820 + 900 * (1 - in);
   dream_part(DP_CARD, x - 428, 200, 1, 1);
   dream_part(DP_GLOBE, x, 220 + 5 * menu_wave(now, 3), 0.8f, 1);
   menu_fit(t[MT_ONLINE], x, 354, 38, DARK_RED, NO_EDGES, 0.5f, 700, 1);
   menu_fit(t[MT_ONLINE4], x, 414, 21, BROWN, NO_EDGES, 0.5f, 790, 1);
}

static void awards_build(const uint16_t *const *t, int language, double now, float in);

static void tabs_build(const uint16_t *const *t, int language, double now, float opened, int remote)
{
   static int was = -1, rowWas;
   static double from, moved, seen;
   int tab = port_mainmenu.tab, row = port_mainmenu.row * 2 + port_mainmenu.side;
   int list = tab == TAB_PROGRESS && port_mainmenu.list, page = tab + (list ? 100 : 0);
   if (page != was || now - seen > 0.2) from = now;
   if (row != rowWas) moved = now;
   was = page;
   rowWas = row;
   seen = now;
   double since = now - from;
   float in = menu_ease((float)since / 0.25f), top = -110 * (1 - opened);
   int n = 0, first = port_mainmenu.map ? TAB_PROGRESS : TAB_AWARDS, last = port_mainmenu.map && !port_mainmenu.level ? TAB_ONLINE : TAB_LANGUAGE;
   dream_part(DP_BACK, 0, 0, 1, 1);
   if (tab != TAB_AWARDS && tab != TAB_MUSIC && tab != TAB_MIIVERSE && !list) {
      dream_part(DP_LIGHT, 200, 628, 1, 1);
      rayman_draw(200, 640, 470, now);
   }
   if (list) levels_build(t, now, since, in);
   else if (tab == TAB_PROGRESS) progress_build(t, now, since, in);
   else if (tab == TAB_AWARDS) awards_build(t, language, now, in);
   else if (tab == TAB_MUSIC) music_build(now, since, moved, in);
   else if (tab == TAB_MIIVERSE) miiverse_build(now, since, moved, in);
   else if (tab == TAB_ONLINE) online_tab_build(t, now, in);
   else settings_build(t, tab, now, since, moved, in);
   dream_part(DP_STRIP, 0, top, 1, 1);
   n = last - first + 1;
   float wide[TABS], all = -8, size = 19; // as wide as their names, and together no wider than the screen
   for (int i = first; i <= last; i++) all += 86 + menu_wide(menu_tab_text(t, i), size);
   if (all > 1100) { size *= (1100 - 86 * (float)n) / (all - 86 * (float)n); all = 1100; }
   for (int i = first; i <= last; i++) wide[i] = 78 + menu_wide(menu_tab_text(t, i), size);
   float x = 640 - all / 2;
   dream_part(remote ? DP_HINT_MINUS : DP_HINT_L, x - 34, 56 + top, 1.1f, 1);
   dream_part(remote ? DP_HINT_PLUS : DP_HINT_R, x + all + 34, 56 + top, 1.1f, 1);
   for (int i = first; i <= last; x += wide[i++] + 8) {
      int on = i == tab;
      float up = on ? 6 * (1 - menu_spring((float)since)) : 0;
      dream_tab(on ? DP_TAB0 + 2 * i : DP_TABOFF, x, (on ? 12 : 24) + top + up, wide[i]);
      dream_part(DP_ICON0 + 2 * i, x + 32, 56 + top + up, 1, 1);
      menu_fit(menu_tab_text(t, i), x + 62, 47 + top + up + (19 - size) / 2, size, on ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 400, 1);
   }
   if (port_mainmenu.ask) {
      menu_part(MENU_PANEL, 252, 270, 1, 0.5f, 0xFFFFFF, 1);
      menu_fit(t[MT_ASK], 640, 310, 34, 0xFFFFFF, RED_EDGE, 0.5f, 700, 1);
      menu_fit(t[MT_ASK2], 640, 372, 18, 0xFFB14A, MENU_EDGE, 0.5f, 710, 1);
      menu_fit(menu_ascii(remote ? "2:" : "A:"), 520, 432, 26, 0xFFD21F, RED_EDGE, 1, 100, 1);
      menu_write(t[MT_YES], 532, 432, 26, 0xFFFFFF, RED_EDGE, 0, 1);
      menu_fit(menu_ascii(remote ? "1:" : "B:"), 730, 432, 26, 0xFFD21F, RED_EDGE, 1, 100, 1);
      menu_write(t[MT_NO], 742, 432, 26, 0xFFFFFF, RED_EDGE, 0, 1);
      return;
   }
   Hint h[4];
   int k = 0;
   if (tab == TAB_MIIVERSE && port_mv.screen != MV_LIST) { // writing a post
      if (port_mv.screen == MV_DRAW) h[k++] = (Hint){DP_HINT_A, mv_text(MW_DONE)}, h[k++] = (Hint){DP_HINT_B, t[MT_BACK]};
      if (port_mv.screen == MV_ASK) {
         h[k++] = (Hint){DP_HINT_A, t[MT_CHOOSE]};
         h[k++] = (Hint){DP_HINT_B, t[MT_BACK]};
      }
      hints(h, k, 60, 682, remote);
      return;
   }
   const int post = port_mainmenu.row - MV_FIRST;
   if (tab == TAB_MIIVERSE && !(post >= 0 && port_mv.feed && post < port_mv.feed->count && port_mv.feed->post[post].own)) h[k++] = (Hint){DP_HINT_A, port_mainmenu.row >= MV_FIRST ? mv_text(MW_YEAH) : t[MT_CHOOSE]};
   if (tab == TAB_PROGRESS && !list && port_progress.world[port_mainmenu.world].open) h[k++] = (Hint){DP_HINT_A, t[MT_LEVELS]};
   if (tab == TAB_MUSIC) h[k++] = (Hint){DP_HINT_A, menu_music_text(MU_PLAY)};
   if (tab >= TAB_PLAYERS) h[k++] = (Hint){DP_HINT_A, t[tab == TAB_ONLINE ? MT_OPEN : tab == TAB_LANGUAGE ? MT_CHOOSE : MT_CHANGE]};
   h[k++] = (Hint){DP_HINT_L, NULL};
   h[k++] = (Hint){DP_HINT_R, t[MT_TAB]};
   h[k++] = (Hint){DP_HINT_B, t[port_mainmenu.map && !list ? MT_TO_GAME : MT_BACK]};
   hints(h, k, 60, tab == TAB_AWARDS || list ? 696 : 682, remote);
}

// On the GamePad, while the tabs are on the TV: six tiles to touch (854 x 480, drawn one and a half times as large)
static void tiles_build(const uint16_t *const *t)
{
   char a[16];
   snprintf(a, sizeof(a), "%d%%", port_progress.percent);
   uint16_t found[48];
   int n = 0;
   for (const char *p = a; *p; p++) found[n++] = (uint8_t)*p;
   found[n++] = ' ';
   for (const uint16_t *p = t[MT_FOUND]; *p && n < 47; p++) found[n++] = *p;
   found[n] = 0;
   const uint16_t *sub[TABS] = {found, menu_sum(port_awards_done(), t[MT_OF], AWARDS), menu_music_text(MU_SUB), mv_text(MW_SUB), t[MT_PLAYERS2], t[MT_CONTROLS2], t[MT_LANGUAGE2], t[MT_ONLINE3]};
   dream_part(DP_BACK, 0, 0, 1, 1);
   dream_part(DP_HEAD, 24, 18, 1, 1);
   dream_part(DP_ELECTOON, 72, 54, 1, 1);
   menu_fit(t[MT_DREAM], 124, 37, 34, 0xFFFFFF, RED_EDGE, 0, 440, 1);
   int down = port_mainmenu.touched;
   dream_part(DP_PADBUTTON, 930, 18, down == TABS ? 1.44f : 1.5f, 1);
   menu_fit(t[MT_TO_GAME], 1093, 41, 28, 0xFFFFFF, RED_EDGE, 0.5f, 290, 1);
   for (int i = 0; i < TABS; i++) {
      float x = 1.5f * (13 + 207 * (float)(i % 4) + 103), y = 1.5f * (80 + 198 * (float)(i / 4) + 92), z = i == down ? 1.42f : 1.5f, al = i == TAB_ONLINE && port_mainmenu.level ? 0.4f : 1;
      if (i == port_mainmenu.tab) dream_part(DP_PADSEL, x, y, z, 1);
      dream_part(DP_PAD0 + i, x, y, z, al);
      menu_fit(menu_tab_text(t, i), x, y + 1.5f * 28, 29, 0xFFFFFF, RED_EDGE, 0.5f, 268, al);
      menu_fit(sub[i], x, y + 1.5f * 60, 17, 0xFFE2A0, NO_EDGES, 0.5f, 272, al);
   }
}

// Over the game: on the map, where - opens this menu, and next to the pause menu of a level
static void hint_build(const uint16_t *const *t, double now)
{
   static double from, seen;
   static int kind;
   int k = port_mainmenu.hint;
   if (now - seen > 0.3 || k != kind) from = now;
   seen = now;
   kind = k;
   float in = menu_ease(((float)(now - from) - (k == 1 ? 1.5f : 0)) / 0.35f); // the map is still loading at first
   if (k == 1) {
      float x = 640 - (menu_wide(t[MT_DREAM], 22) + 44) / 2, y = 676 + 80 * (1 - in);
      float w = menu_wide(t[MT_DREAM], 22);
      dream_piece(DP_TABOFF, x - 14, y - 27, (w + 72) / 178, 54 / 64.0f, 1, 0.9f);
      dream_part(DP_HINT_MINUS, x + 14, y, 1.05f + 0.05f * menu_wave(now, 1.6f), 1);
      menu_write(t[MT_DREAM], x + 42, y - 11, 22, 0xFFFFFF, RED_EDGE, 0, 1);
      return;
   }
   float x = 440, y = 610 + 140 * (1 - in);
   dream_part(DP_DREAMBUTTON, x, y, 1, 1);
   dream_part(DP_ELECTOON, x + 52, y + 46 + 2 * menu_wave(now, 2.2f), 1, 1);
   menu_fit(t[MT_DREAM], x + 104, y + 20, 27, 0xFFFFFF, RED_EDGE, 0, 280, 1);
   menu_fit(t[MT_SHORT], x + 104, y + 57, 15, 0xFFF2C8, NO_EDGES, 0, 280, 1);
   dream_part(DP_HINT_MINUS, x + 440, y + 46, 1.25f + 0.06f * menu_wave(now, 1.6f), 1);
}

static const char *menu_number(uint32_t v, char *out) // 25.000
{
   if (v >= 1000) snprintf(out, 16, "%u.%03u", (unsigned)(v / 1000), (unsigned)(v % 1000));
   else snprintf(out, 16, "%u", (unsigned)v);
   return out;
}

static void awards_build(const uint16_t *const *t, int language, double now, float in)
{
   static int was;
   static double moved, seen;
   int c = port_mainmenu.award, done = port_awards_done();
   if (c != was || now - seen > 0.2) moved = now;
   seen = now;
   was = c;
   char a[16], b[16];
   float cx = 900 + 380 * (1 - in);
   menu_fit(menu_sum(done, t[MT_OF], AWARDS), cx + 200, 687, 21, 0xFFD21F, RED_EDGE, 1, 200, 1);
   menu_bar(cx + 215, 685, 116, 22, (float)done / AWARDS);
   AwardState st;
   for (int k = 0; k < AWARDS; k++) {
      int i = k < c ? k : k + 1;
      if (k == AWARDS - 1) i = c;
      int on = i == c;
      float pop = menu_ease(((float)in - 0.02f * (float)(i % 9)) * 1.3f), z = 92 / 114.0f * pop;
      float x = 112 + 132 * (float)(i % 9), y = 166 + 106 * (float)(i / 9);
      if (on) { z *= 1 + 0.22f * menu_spring((float)(now - moved)); dream_part(DP_HALO, x, y, 0.95f + 0.05f * menu_wave(now, 1.8f), 1); y -= 2; }
      port_award_state(i, &st);
      dream_part((st.done ? DP_DONE0 : DP_OPEN0) + i, x, y, z, 1);
   }
   port_award_state(c, &st);
   float dy = 546 + 200 * (1 - in);
   dream_part(DP_DETAIL, 34, dy, 1, 1);
   dream_part((st.done ? DP_DONE0 : DP_OPEN0) + c, 110, dy + 62, 0.98f, 1);
   float most = st.done || st.goal ? 700 : 1030;
   menu_fit(kAwardTexts[language][c][0], 188, dy + 24, 32, DARK_RED, NO_EDGES, 0, most, 1);
   menu_fit(kAwardTexts[language][c][1], 188, dy + 76, 19, BROWN, NO_EDGES, 0, most, 1);
   if (st.done) {
      menu_write(t[MT_DONE], 1078, dy + 28, 24, 0x2E8B2E, NO_EDGES, 0.5f, 1);
      snprintf(a, sizeof(a), "%02d-%02d-%04d", st.day, st.month, st.year);
      menu_write(menu_ascii(a), 1078, dy + 74, 17, BROWN, NO_EDGES, 0.5f, 1);
   } else if (st.goal) {
      menu_fit(menu_join(menu_number(st.now, a), t[MT_OF], menu_number(st.goal, b)), 1078, dy + 27, 24, DARK_RED, NO_EDGES, 0.5f, 290, 1);
      menu_bar(928, dy + 68, 300, 26, (float)st.now / (float)st.goal);
   }
}

// "Achievement unlocked!", over everything
static void notice_build(int which, int language, double now)
{
   static int shown;
   static double from;
   if (shown != which) { shown = which; from = now; }
   float t = (float)(now - from), y = 28 - 170 * (t < 0.45f ? 1 - menu_ease(t / 0.45f) : t > 3.8f ? menu_ease((t - 3.8f) / 0.35f) : 0), x = 370;
   if (t > 4.15f) return;
   dream_part(DP_HALO, x + 58, y + 50, 1.04f + 0.04f * menu_wave(now, 0.9f), 1);
   dream_part(DP_NOTICE, x + 40, y + 10, 1, 1);
   for (int i = 0; i < 8; i++) {
      float q = 1.75f + 0.4f * (float)i, far = 66 + 24 * menu_ease((t - 0.35f) / 0.4f) + 3 * menu_wave(now + 0.2 * i, 0.8f);
      dream_part(DP_SPARK, x + 58 + far * cosf(q), y + 50 + far * sinf(q), i & 1 ? 0.65f : 1, 1);
   }
   dream_part(DP_DONE0 + which, x + 58, y + 50, 1.07f * menu_spring(t - 0.2f), 1);
   menu_fit(kMenuTexts[language][MT_NEW], x + 134, y + 24, 17, 0xFFB52E, NO_EDGES, 0, 385, 1);
   menu_fit(kAwardTexts[language][which][0], x + 134, y + 52, 26, 0xFFFFFF, RED_EDGE, 0, 385, 1);
}

#include "gx_workshop.h"

static void menu_build(double now)
{
   static int screen, choice;
   static double opened, moved;
   int l = port_language(), s = port_mainmenu.screen, c = port_mainmenu.choice;
   if (l < 0 || l >= LANGUAGES) l = 0;
   const uint16_t *const *t = kMenuTexts[l];
   if (s != screen) { opened = moved = now; screen = s; }
   if (c != choice) { moved = now; choice = c; }
   if (now - opened > 1000) opened = now;
   float in = menu_ease((float)(now - opened) / 0.25f);
   int remote = port_pad_kind_of() == 3; // a Wii Remote on its side: 2 and 1
   if (s == MM_TABS) { tabs_build(t, l, now, in, remote); return; }
   if (s == MM_SHOP) { workshop_build(now, in, remote); return; }
   if (!s) return;
   if (s == MM_CREDITS) {
      menu_part(MENU_SHADE, 640, 500, 430 / 62.0f, 290 / 62.0f, 0x001A18, 0.5f * in);
      menu_part(MENU_PANEL, 252, 178, 1, 1, 0xFFFFFF, in);
      menu_part(MENU_LOGO, 630, 4, 0.5f, 0.5f, 0xFFFFFF, in);
      static const uint16_t *const protarium[LANGUAGES] = {u"Protarium: online server, friends and Miiverse", u"Protarium : serveur en ligne, amis et Miiverse", u"Protarium: Online-Server, Freunde und Miiverse",
         u"Protarium: servidor en línea, amigos y Miiverse", u"Protarium: server online, amici e Miiverse", u"Protarium: onlineserver, vrienden en Miiverse"};
      int la = port_language();
      const struct { const uint16_t *head, *name; } who[] = {{t[MT_GAME], u"Ubisoft Montpellier"}, {t[MT_EDITION], u"sennecaelen"}, {t[MT_PORT], u"PeperNuts"},
         {protarium[la >= 0 && la < LANGUAGES ? la : 0], u"Katsu"}, {t[MT_CLOUD], u"rule86ofinternet"}};
      float y = 196;
      menu_write(t[MT_CREDITS], 640, y, 32, 0xFFFFFF, MENU_EDGE, 0.5f, in);
      y += 48;
      for (unsigned i = 0; i < sizeof(who) / sizeof(who[0]); i++, y += 51) {
         menu_write(who[i].head, 640, y, 15, 0xFFB14A, MENU_EDGE, 0.5f, in);
         menu_write(who[i].name, 640, y + 20, 21, 0xFFFFFF, MENU_EDGE, 0.5f, in);
      }
      menu_write(t[MT_HELP], 640, y, 15, 0xFFB14A, MENU_EDGE, 0.5f, in);
      menu_write(u"CafeGLSL (Exzap)   curl (Daniel Stenberg)", 640, y + 25, 17, 0xFFFFFF, MENU_EDGE, 0.5f, in);
      menu_write(u"decomp-toolkit (encounter)   wut (devkitPro)", 640, y + 51, 17, 0xFFFFFF, MENU_EDGE, 0.5f, in);
      menu_key(remote ? MENU_KEY_ONE : MENU_KEY_B, t[MT_BACK], in);
      return;
   }
   float bob = 4 * menu_wave(now, 4.2f), puff = 0.008f * menu_wave(now, 2.8f), drop = 60 * (1 - menu_spring((float)(now - opened)));
   menu_part(MENU_LOGO, 619, 16 + bob - drop, 1 + puff, 1 - puff, 0xFFFFFF, in);
   menu_part(MENU_BANNER, 640, 276 + 0.6f * bob - drop, 1, 1, 0xFFFFFF, in);
   for (int i = 0; i < 14; i++) { // fireflies in the forest
      float up = (float)fmod(now * (0.035 + 0.006 * (i % 5)) + i * 0.273, 1), x = 60 + (float)(i * 367 % 1160) + 26 * menu_wave(now + i, 5 + 0.4f * (float)(i % 4));
      float glow = sinf(up * 3.1416f) * (0.6f + 0.4f * menu_wave(now + 0.7 * i, 1.7f)) * in;
      dream_part(DP_HALO, x, 500 - 420 * up, 0.13f, 0.7f * glow);
      dream_part(DP_SPARK, x, 500 - 420 * up, 0.5f, glow);
   }
   // four tiles in a row, and Credits in the corner
   dream_part(DP_DUSK, 0, 486 + 240 * (1 - in), 1, 1);
   float q = (float)(now - moved);
   static const uint8_t name[MM_TILES] = {MT_PLAY, MT_ONLINE, MT_AWARDS, MT_OPTIONS};
   const uint16_t *sub[MM_TILES] = {t[MT_PLAY3], t[MT_ONLINE3], menu_sum(port_awards_done(), t[MT_OF], AWARDS), t[MT_OPTIONS3]};
   for (int k = 0; k <= MM_TILES; k++) { // the chosen one last, over the others
      int i = k < MM_TILES ? k : c;
      if ((k < MM_TILES && i == c) || i >= MM_TILES) continue;
      int on = i == c;
      float z = on ? 1 + 0.06f * menu_spring(q) + 0.004f * menu_wave(now, 2.2f) : 1, x = 62 + 294 * (float)i + 136, y = 581 + 300 * (1 - menu_ease((float)(now - opened) / 0.3f - 0.15f * (float)i));
      if (on && port_mainmenu.pressed) z = 0.97f;
      if (on) dream_part(DP_TITLESEL, x, y, z, 1);
      dream_part(DP_TITLE0 + i, x, y, z, 1);
      // the picture on it sways; livelier on the chosen one
      dream_turn(DP_TPIC0 + i, x, y - 27 * z - (on ? 5 * fabsf(menu_wave(now - moved, 1.3f)) : 1.5f * menu_wave(now + 0.55 * i, 2.6f)), z, (on ? 0.12f : 0.05f) * menu_wave(now + 0.55 * i, on ? 1.3f : 2.6f), 1);
      menu_fit(t[name[i]], x, y + 21 * z, 25 * z, 0xFFFFFF, RED_EDGE, 0.5f, 246 * z, 1);
      menu_fit(sub[i], x, y + 57 * z, 15 * z, 0xFFE2A0, NO_EDGES, 0.5f, 250 * z, 1);
   }
   rayman_draw(186 - 300 * (1 - in), 494, 210, now);
   hints(&(Hint){DP_HINT_A, t[MT_CHOOSE]}, 1, 590, 698 + 60 * (1 - in), remote);
   float cy = 48 - 100 * (1 - in), z = c == MM_TO_CREDITS ? 1 + 0.06f * menu_spring(q) : 1;
   if (c == MM_TO_CREDITS) dream_part(DP_SMALLSEL, 1160, cy, z, 1);
   dream_part(DP_SMALL, 1160, cy, z, 1);
   menu_fit(t[MT_CREDITS], 1160, cy - 10 * z, 20 * z, 0xFFFFFF, RED_EDGE, 0.5f, 150, 1);
   z = c == MM_TO_SHOP ? 1 + 0.06f * menu_spring(q) : 1;
   cy += 74;
   if (c == MM_TO_SHOP) dream_part(DP_SMALLSEL, 1160, cy, z, 1);
   dream_part(DP_SMALL, 1160, cy, z, 1);
   menu_fit(shop_text(SW_NAME), 1160, cy - 10 * z, 20 * z, 0xFFFFFF, RED_EDGE, 0.5f, 150, 1);
}

static void menu_draw(int pad) // after the game's picture, on the TV and then on the GamePad; built once a frame, on the TV
{
   static uint32_t built = ~0u;
   static int quads, under, quads0, under0, quadsPad, underPad;
   if (!sMenuVerts) return;
   int award = port_award_notice, hint = port_mainmenu.hint;
   int menu = port_mainmenu.screen && !port_mainmenu.covered && !port_lobby.screen, draws = menu && port_mainmenu.screen == MM_TABS && port_mainmenu.tab == TAB_MIIVERSE && port_mv.screen == MV_DRAW,
       tiles = menu && port_mainmenu.screen == MM_TABS && (port_mainmenu.map || draws);
   if (!menu && !award && !hint) { quads = under = quadsPad = underPad = 0; return; }
   GX2Texture *d = hd_use((uint32_t)sDreamPicture * 2 + 1, sFrame);
   GX2Texture *t = hd_use((uint32_t)sMenuPicture * 2 + 1, sFrame);
   if (!t || !d) return;
   PadVertex *beneath = sDreamVerts + 6 * DREAM_QUADS * (sFrame & 3);
   PadVertex *now = sMenuVerts + 6 * MENU_QUADS * (sFrame & 3);
   if (built != sFrame) {
      built = sFrame;
      sMenuV = now;
      sMenuN = 0;
      sDreamV = beneath;
      sDreamN = 0;
      sHomeBatches = 0;
      sMvDraws = 0;
      double at = (double)OSTicksToMicroseconds(OSGetSystemTime()) / 1e6;
      int l = port_language();
      if (l < 0 || l >= LANGUAGES) l = 0;
      if (menu) { port_pad_info(&sMenuPad); menu_build(at); }
      else if (hint) hint_build(kMenuTexts[l], at);
      quads0 = sMenuN;
      under0 = sDreamN;
      if (award) notice_build(award - 1, l, at);
      quads = sMenuN;
      under = sDreamN;
      sMvPad = 1;
      if (draws) mv_canvas_build(at); else if (tiles) tiles_build(kMenuTexts[l]);
      sMvPad = 0;
      quadsPad = sMenuN - quads;
      underPad = sDreamN - under;
   }
   if (pad && underPad && tiles) {
      pad_submit(d, beneath + 6 * under, underPad);
      mv_draw(1);
      if (quadsPad) pad_submit(t, now + 6 * quads, quadsPad);
      return;
   }
   // the notice is over all of the menu
   if (under0) pad_submit(d, beneath, under0);
   for (int i = 0; i < sHomeBatches; i++) pad_submit(sHomeBatch[i].t, sHomeBatch[i].v, sHomeBatch[i].quads);
   if (menu) mv_draw(0);
   if (quads0) pad_submit(t, now, quads0);
   if (under > under0) pad_submit(d, beneath + 6 * under0, under - under0);
   if (quads > quads0) pad_submit(t, now + 6 * quads0, quads - quads0);
}
