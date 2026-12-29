// The Workshop on the screen: what is on GameBanana for this game, and what is on the card. Included by gx_menu.h; workshop.c does the work.
enum { SW_NAME, SW_BEST, SW_SKINS, SW_BOARDS, SW_MINE, SW_BY, SW_BUSY, SW_NO_NET, SW_FAILED, SW_NO_BOARDS, SW_NO_MINE, SW_FILES, SW_LOADING, SW_BUILDING, SW_DONE, SW_E_NET, SW_E_BAD, SW_E_RAR, SW_E_NOTHING,
       SW_E_FULL, SW_E_BIG, SW_E_PARTS, SW_E_CARD, SW_HAVE, SW_AFTER, SW_GOES, SW_GET, SW_REMOVE, SW_BACK, SW_PLAYER, SW_WHO, SW_SOURCE, SW_CHARACTER, SW_OFF, SW_BOARD, SW_ONLINE, SW_RESTART, SW_COUNT };
static const uint16_t *shop_text(int i)
{
   static const uint16_t *const texts[LANGUAGES][SW_COUNT] = {
      {u"Workshop", u"Recommended", u"Skins", u"Standees", u"Installed", u"by", u"Reading the list...", u"No connection to GameBanana.", u"GameBanana does not answer. Try again later.", u"There are no standees here yet.", u"Nothing here yet. Download something from the other tabs.",
       u"files", u"Downloading", u"Installing...", u"Installed! Start the game again to use it.", u"The download failed. Check the connection and try again.", u"The download was damaged. Try again.", u"This is a RAR file. The game can't open those.", u"Nothing in this file works in this game.",
       u"It's full. Remove something first and start the game again.", u"This file is too big.", u"bones.bin is missing in rayman/mods/hd on the SD card.", u"The SD card is full or can't be written to.", u"Installed", u"after a restart", u"goes away after a restart", u"Download", u"Remove", u"Put back",
       u"Player", u"Left or right: on, off or who plays with it. When it is on, its bubble is in the Snoring Tree (16 at most).", u"Everything comes from GameBanana and belongs to its maker.", u"Character", u"Off", u"Standees", u"On", u"Start the game again to see the changes."},
      {u"Workshop", u"Conseillés", u"Skins", u"Panneaux", u"Installés", u"par", u"Lecture de la liste...", u"Pas de connexion à GameBanana.", u"GameBanana ne répond pas. Réessaie plus tard.", u"Il n'y a pas encore de panneaux ici.", u"Encore rien ici. Télécharge quelque chose dans les autres onglets.",
       u"fichiers", u"Téléchargement", u"Installation...", u"Installé ! Redémarre le jeu pour l'utiliser.", u"Le téléchargement a échoué. Vérifie la connexion et réessaie.", u"Le fichier reçu est abîmé. Réessaie.", u"C'est un fichier RAR. Le jeu ne peut pas l'ouvrir.", u"Rien dans ce fichier ne marche dans ce jeu.",
       u"C'est plein. Supprime d'abord quelque chose et redémarre le jeu.", u"Ce fichier est trop gros.", u"bones.bin manque dans rayman/mods/hd sur la carte SD.", u"La carte SD est pleine ou protégée.", u"Installé", u"après un redémarrage", u"disparaît après un redémarrage", u"Télécharger", u"Supprimer", u"Remettre",
       u"Joueur", u"Gauche ou droite : activé, désactivé ou qui joue avec. Activé, sa bulle est dans l’Arbre Ronfleur (16 max.).", u"Tout vient de GameBanana et appartient à son auteur.", u"Personnage", u"Désactivé", u"Panneaux", u"Activé", u"Redémarre le jeu pour voir les changements."},
      {u"Workshop", u"Empfohlen", u"Skins", u"Aufsteller", u"Installiert", u"von", u"Liste wird geladen...", u"Keine Verbindung zu GameBanana.", u"GameBanana antwortet nicht. Versuch es später noch einmal.", u"Hier gibt es noch keine Aufsteller.", u"Noch nichts hier. Lade etwas aus den anderen Reitern herunter.",
       u"Dateien", u"Wird geladen", u"Wird installiert...", u"Installiert! Starte das Spiel neu, um es zu benutzen.", u"Der Download ging schief. Prüfe die Verbindung und versuch es noch einmal.", u"Die Datei kam beschädigt an. Versuch es noch einmal.", u"Das ist eine RAR-Datei. Die kann das Spiel nicht öffnen.", u"Nichts in dieser Datei läuft in diesem Spiel.",
       u"Es ist voll. Entferne erst etwas und starte das Spiel neu.", u"Diese Datei ist zu groß.", u"bones.bin fehlt in rayman/mods/hd auf der SD-Karte.", u"Die SD-Karte ist voll oder schreibgeschützt.", u"Installiert", u"nach einem Neustart", u"verschwindet nach einem Neustart", u"Herunterladen", u"Entfernen", u"Behalten",
       u"Spieler", u"Links oder rechts: an, aus oder wer damit spielt. Ist sie an, hängt ihre Blase im schnarchenden Baum (höchstens 16).", u"Alles kommt von GameBanana und gehört den Machern.", u"Figur", u"Aus", u"Aufsteller", u"An", u"Starte das Spiel neu, um die Änderungen zu sehen."},
      {u"Workshop", u"Recomendados", u"Skins", u"Paneles", u"Instalados", u"de", u"Cargando la lista...", u"No hay conexión con GameBanana.", u"GameBanana no responde. Inténtalo más tarde.", u"Todavía no hay paneles aquí.", u"Aún no hay nada. Descarga algo de las otras pestañas.",
       u"archivos", u"Descargando", u"Instalando...", u"¡Instalado! Reinicia el juego para usarlo.", u"La descarga ha fallado. Revisa la conexión e inténtalo otra vez.", u"El archivo llegó dañado. Inténtalo otra vez.", u"Es un archivo RAR. El juego no puede abrirlo.", u"Nada de este archivo funciona en este juego.",
       u"Está lleno. Quita algo primero y reinicia el juego.", u"Este archivo es demasiado grande.", u"Falta bones.bin en rayman/mods/hd de la tarjeta SD.", u"La tarjeta SD está llena o protegida.", u"Instalado", u"tras reiniciar", u"desaparece tras reiniciar", u"Descargar", u"Quitar", u"Recuperar",
       u"Jugador", u"Izquierda o derecha: sí, no o quién juega con él. Si está activado, su burbuja está en el Árbol Roncador (máx. 16).", u"Todo viene de GameBanana y es de sus autores.", u"Personaje", u"No", u"Paneles", u"Sí", u"Reinicia el juego para ver los cambios."},
      {u"Workshop", u"Consigliati", u"Skin", u"Sagome", u"Installati", u"di", u"Caricamento dell'elenco...", u"Nessuna connessione a GameBanana.", u"GameBanana non risponde. Riprova più tardi.", u"Qui non ci sono ancora sagome.", u"Ancora niente qui. Scarica qualcosa dalle altre schede.",
       u"file", u"Download", u"Installazione...", u"Installato! Riavvia il gioco per usarlo.", u"Il download non è riuscito. Controlla la connessione e riprova.", u"Il file è arrivato danneggiato. Riprova.", u"È un file RAR. Il gioco non può aprirlo.", u"Niente in questo file funziona in questo gioco.",
       u"È pieno. Togli prima qualcosa e riavvia il gioco.", u"Questo file è troppo grande.", u"Manca bones.bin in rayman/mods/hd sulla scheda SD.", u"La scheda SD è piena o protetta.", u"Installato", u"dopo il riavvio", u"sparisce dopo il riavvio", u"Scarica", u"Togli", u"Rimetti",
       u"Giocatore", u"Sinistra o destra: sì, no o chi lo usa. Se è attivo, la sua bolla è nell’albero sbadigliante (max 16).", u"Tutto viene da GameBanana e appartiene agli autori.", u"Personaggio", u"No", u"Sagome", u"Sì", u"Riavvia il gioco per vedere le modifiche."},
      {u"Workshop", u"Aanbevolen", u"Skins", u"Standees", u"Geïnstalleerd", u"door", u"De lijst ophalen...", u"Geen verbinding met GameBanana.", u"GameBanana antwoordt niet. Probeer het later nog eens.", u"Er zijn hier nog geen standees.", u"Hier staat nog niets. Download iets uit de andere tabbladen.",
       u"bestanden", u"Downloaden", u"Installeren...", u"Geïnstalleerd! Start het spel opnieuw om het te gebruiken.", u"Het downloaden is mislukt. Kijk de verbinding na en probeer opnieuw.", u"Het bestand kwam beschadigd aan. Probeer opnieuw.", u"Dit is een RAR-bestand. Dat kan het spel niet openen.", u"Niets in dit bestand werkt in dit spel.",
       u"Het is vol. Verwijder eerst iets en start het spel opnieuw.", u"Dit bestand is te groot.", u"bones.bin ontbreekt in rayman/mods/hd op de SD-kaart.", u"De SD-kaart is vol of beveiligd.", u"Geïnstalleerd", u"na opnieuw starten", u"weg na opnieuw starten", u"Downloaden", u"Verwijderen", u"Terugzetten",
       u"Speler", u"Links of rechts: aan, uit of wie ermee speelt. Staat hij aan, dan hangt zijn bubbel in de Snurkboom (hoogstens 16).", u"Alles komt van GameBanana en is van de makers.", u"Personage", u"Uit", u"Standees", u"Aan", u"Start het spel opnieuw om de veranderingen te zien."}};
   int l = port_language();
   return texts[l >= 0 && l < LANGUAGES ? l : 0][i];
}
static const uint16_t *shop_words(const char *s) // UTF-8; the last 8 stay
{
   static uint16_t t[8][80];
   static int n;
   uint16_t *o = t[n++ & 7];
   int i = 0;
   for (const uint8_t *p = (const uint8_t *)s; *p && i < 79;) {
      uint32_t c = *p++;
      if (c >= 0xC0) { int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1; c &= 0x3Fu >> more; while (more-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F); }
      if (c == 0x2019 || c == 0x2018) c = '\'';
      if (c == 0x2013 || c == 0x2014) c = '-';
      o[i++] = c < 0x10000 ? (uint16_t)c : ' ';
   }
   o[i] = 0;
   return o;
}
static const uint16_t *shop_two(const uint16_t *a, const uint16_t *b)
{
   static uint16_t t[4][130];
   static int n;
   uint16_t *o = t[n++ & 3];
   int i = 0;
   for (; *a && i < 64; a++) o[i++] = *a;
   if (i && *b) o[i++] = ' ';
   for (; *b && i < 129; b++) o[i++] = *b;
   o[i] = 0;
   return o;
}
static const uint16_t *shop_size(uint32_t n)
{
   char a[24];
   if (n >= 1000000) snprintf(a, sizeof(a), "%u.%u MB", (unsigned)(n / 1000000), (unsigned)(n / 100000 % 10)); else snprintf(a, sizeof(a), "%u KB", (unsigned)(n / 1000 + 1));
   return menu_ascii(a);
}
static const uint16_t *shop_job_text(void) // of the last download
{
   static const uint8_t say[] = {SW_COUNT, SW_LOADING, SW_BUILDING, SW_DONE, SW_E_NET, SW_E_BAD, SW_E_RAR, SW_E_NOTHING, SW_E_FULL, SW_E_BIG, SW_E_PARTS, SW_E_CARD};
   int j = port_shop.job;
   if (j <= JOB_NONE || j > JOB_CARD) return NULL;
   if (j != JOB_LOADING) return shop_text(say[j]);
   char a[8];
   uint32_t size = port_shop.size, got = port_shop.got;
   snprintf(a, sizeof(a), "%u%%", (unsigned)(size ? (got < size ? got : size) / (size / 100 + 1) : 0));
   return shop_two(shop_text(SW_LOADING), menu_ascii(a));
}
static void shop_pic(const char *pic, int large, float x, float y, float w, float h, double now)
{
   GX2Texture *t = port_shop_picture(pic, large, sFrame);
   if (!t && large) t = port_shop_picture(pic, 0, sFrame);
   if (t) mv_picture(t, x, y, w, h);
   else dream_turn(DP_ICON0 + 2 * TAB_AWARDS, x + w / 2, y + h / 2, large ? 1.6f : 0.8f, pic && pic[0] ? (float)fmod(now, 2) * 3.1416f : 0, 0.6f);
}
static void workshop_build(double now, float in, int remote)
{
   static double from, moved, chosen;
   static int tabWas = -1, rowWas;
   Shop still = port_shop; // a copy: the game's thread takes the keys while this one draws
   const Shop *s = &still;
   int page = s->tab + 10 * s->files, row = s->files ? s->spot : s->row;
   if (page != tabWas || !in) { from = moved = chosen = now; tabWas = page; rowWas = row; }
   if (row != rowWas) { moved = chosen = now; rowWas = row; }
   double since = now - from;
   float ease = menu_ease((float)since / 0.25f), slide = -460 * (1 - ease);
   dream_part(DP_BACK, 0, 0, 1, 1);
   const ShopMod *m = port_shop_mod(s->tab, s->row);
   const ShopFiles *f = m && now - chosen > 0.35 ? port_shop_files(m) : NULL;
   if (s->files && m) f = port_shop_files(m);
   int rows = s->files ? (f ? f->count : 0) : port_shop_rows(s->tab), first = row - 2;
   if (first > rows - 6) first = rows - 6;
   if (first < 0) first = 0;
   const WsMine *mine = s->tab == SHOP_MINE && s->row < port_ws_count ? &port_ws_mine[s->row] : NULL;
   const ShopList *list = s->list;
   const char *pic = m ? m->pic : "";
   if (mine && list) for (int i = 0; i < list->count; i++) if (list->mod[i].id == mine->mod) pic = list->mod[i].pic;
   // left: the one chosen
   if (m || mine) {
      shop_pic(pic, now - chosen > 0.25, 35 + slide, 122, 380, 214, now);
      menu_fit(shop_words(m ? m->name : mine->name), 225 + slide, 356, 27, 0xFFFFFF, RED_EDGE, 0.5f, 390, 1);
      menu_fit(shop_two(shop_text(SW_BY), shop_words(m ? m->maker : mine->maker)), 225 + slide, 396, 18, 0xFFE2A0, RED_EDGE, 0.5f, 390, 1);
      const uint16_t *say = NULL;
      uint32_t colour = 0xFFFFFF;
      if (m) {
         int now_ = 0; // the last download was of this one
         for (int i = 0; f && i < f->count; i++) now_ |= f->file[i].id == s->jobFile;
         if (now_ && s->job) { say = shop_job_text(); colour = s->job == JOB_DONE ? 0xFFD21F : s->job < JOB_DONE ? 0xFFFFFF : 0xFFB14A; }
         else if (port_shop_have(m->id, 0)) { say = shop_text(SW_HAVE); colour = 0xFFD21F; }
         else if (f && f->state != SHOP_OK) say = shop_text(f->state == SHOP_NO_NET ? SW_NO_NET : SW_FAILED);
         else if (f && f->count == 1 && f->file[0].rar) say = shop_text(SW_E_RAR);
         else if (f && f->count == 1) say = shop_size(f->file[0].size);
         else if (f) { char a[12]; snprintf(a, sizeof(a), "%d", f->count); say = shop_two(menu_ascii(a), shop_text(SW_FILES)); }
      } else say = shop_text(mine->off ? SW_GOES : mine->fresh ? SW_AFTER : mine->kind == WS_KIND_BOARDS ? SW_BOARD : SW_WHO);
      if (say) { sMvMiddle = 1; int small = say == shop_text(SW_WHO); mv_wrap(say, 225 + slide, 446, small ? 18 : 21, 380, small ? 5 : 4, colour); sMvMiddle = 0; }
   }
   sMvMiddle = 1;
   mv_wrap(shop_text(SW_SOURCE), 225 + slide, 598, 14, 380, 2, 0xD8A888);
   sMvMiddle = 0;
   for (int i = first; i < first + 6 && i < rows; i++) {
      float x = 452 + 900 * (1 - menu_ease((float)since / 0.25f - 0.1f * (float)(i - first))), y = 124 + 82 * (float)(i - first);
      int on = i == row;
      menu_row(DP_ROW, x, y, on, moved, now);
      uint32_t c1 = on ? 0xFFFFFF : 0xFFCF9A, c2 = on ? 0xFFE2A0 : 0xD8A888;
      if (s->files) {
         const ShopFile *q = &f->file[i];
         menu_fit(shop_words(q->name), x + 28, y + 14, 23, c1, RED_EDGE, 0, 700, 1);
         menu_fit(q->rar ? shop_text(SW_E_RAR) : shop_size(q->size), x + 28, y + 47, 14, c2, NO_EDGES, 0, 500, 1);
         if (port_shop_have(m->id, q->id)) menu_fit(shop_text(SW_HAVE), x + 734, y + 46, 16, 0xFFD21F, RED_EDGE, 1, 200, 1);
         continue;
      }
      const ShopMod *q = port_shop_mod(s->tab, i);
      if (q) {
         shop_pic(q->pic, 0, x + 12, y + 8, 100, 56, now);
         menu_fit(shop_words(q->name), x + 128, y + 14, 23, c1, RED_EDGE, 0, 600, 1);
         menu_fit(shop_two(shop_text(SW_BY), shop_words(q->maker)), x + 128, y + 47, 14, c2, NO_EDGES, 0, 400, 1);
         if (port_shop_have(q->id, 0)) menu_fit(shop_text(SW_HAVE), x + 734, y + 46, 16, 0xFFD21F, RED_EDGE, 1, 200, 1);
         continue;
      }
      if (s->tab != SHOP_MINE || i >= port_ws_count) continue;
      const WsMine *w = &port_ws_mine[i];
      const char *p = "";
      for (int k = 0; list && k < list->count; k++) if (list->mod[k].id == w->mod) p = list->mod[k].pic;
      shop_pic(p, 0, x + 12, y + 8, 100, 56, now);
      menu_fit(shop_words(w->name), x + 128, y + 14, 23, w->off ? 0xA07868 : c1, RED_EDGE, 0, 440, 1);
      menu_fit(w->off ? shop_text(SW_GOES) : w->fresh ? shop_text(SW_AFTER) : shop_text(w->kind == WS_KIND_BOARDS ? SW_BOARD : SW_CHARACTER), x + 128, y + 47, 14, c2, NO_EDGES, 0, 400, 1);
      if (w->kind == WS_KIND_SKIN && !w->off) {
         int who = port_ws_plays(w->key);
         char a[4];
         snprintf(a, sizeof(a), "%d", who + 1);
         menu_fit(who < 0 ? shop_text(port_ws_on(w->key) ? SW_ONLINE : SW_OFF) : shop_two(shop_text(SW_PLAYER), menu_ascii(a)), x + 734, y + 28, 19, who < 0 ? c2 : 0xFFD21F, RED_EDGE, 1, 150, 1);
      }
   }
   if (!rows) {
      const uint16_t *say = s->files ? (f && f->state != SHOP_OK ? shop_text(f->state == SHOP_NO_NET ? SW_NO_NET : SW_FAILED) : shop_text(SW_BUSY)) : s->tab == SHOP_MINE ? shop_text(SW_NO_MINE)
                          : list ? shop_text(SW_NO_BOARDS) : shop_text(s->state == SHOP_NO_NET ? SW_NO_NET : s->state == SHOP_FAILED ? SW_FAILED : SW_BUSY);
      menu_fit(say, 832, 300 + 3 * menu_wave(now, 1.4f), 23, 0xFFE2A0, RED_EDGE, 0.5f, 700, 1);
   } else {
      char a[16];
      snprintf(a, sizeof(a), "%d / %d", row + 1, rows);
      menu_write(menu_ascii(a), 1210, 628, 17, 0xFFE2A0, RED_EDGE, 1, 1);
   }
   if (s->restart && s->job != JOB_DONE) menu_fit(shop_text(SW_RESTART), 452, 628, 17, 0xFFD21F, RED_EDGE, 0, 600, 1);
   // the tabs
   static const uint8_t look[SHOP_TABS] = {TAB_AWARDS, TAB_PLAYERS, TAB_PROGRESS, TAB_CONTROLS};
   float top = -110 * (1 - in), wide[SHOP_TABS], all = -8;
   dream_part(DP_STRIP, 0, top, 1, 1);
   for (int i = 0; i < SHOP_TABS; i++) { wide[i] = 86 + menu_wide(shop_text(SW_BEST + i), 19); all += wide[i] + 8; }
   float x = 640 - all / 2;
   dream_part(remote ? DP_HINT_MINUS : DP_HINT_L, x - 34, 56 + top, 1.1f, 1);
   dream_part(remote ? DP_HINT_PLUS : DP_HINT_R, x + all + 34, 56 + top, 1.1f, 1);
   for (int i = 0; i < SHOP_TABS; x += wide[i++] + 8) {
      int on = i == s->tab;
      float up = on ? 6 * (1 - menu_spring((float)since)) : 0;
      dream_tab(on ? DP_TAB0 + 2 * look[i] : DP_TABOFF, x, (on ? 12 : 24) + top + up, wide[i]);
      dream_part(DP_ICON0 + 2 * look[i], x + 34, 56 + top + up, 1, 1);
      menu_fit(shop_text(SW_BEST + i), x + 66, 47 + top + up, 19, on ? 0xFFFFFF : 0xFFCF9A, RED_EDGE, 0, 400, 1);
   }
   int l = port_language(), k = 0;
   const uint16_t *const *t = kMenuTexts[l < 0 || l >= LANGUAGES ? 0 : l];
   Hint h[4];
   if (mine) h[k++] = (Hint){DP_HINT_A, shop_text(mine->off ? SW_BACK : SW_REMOVE)};
   else if (m) h[k++] = (Hint){DP_HINT_A, shop_text(SW_GET)};
   h[k++] = (Hint){DP_HINT_B, t[MT_BACK]};
   hints(h, k, 60, 682, remote);
}
