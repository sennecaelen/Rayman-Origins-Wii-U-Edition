// Draws the online menu (lobby.c) in the style of the Dream menu, and what is over the game while playing online: the names of
// the players, who is waited for. In points of 1280 x 720. The drawings are work/achievements/online_menus.py. Included by
// gx_render.c, after gx_menu.h.
enum { OT_ONLINE, OT_MAKE, OT_MAKE2, OT_PUBLIC, OT_ROOMSOPEN, OT_CODE, OT_CODE2, OT_ADD, OT_ADD2, OT_FRIENDS, OT_JOIN, OT_FULL, OT_INVITE, OT_INMENU, OT_INROOM, OT_PLAYS, OT_ISON, OT_ISOFF,
       OT_CONNECTED, OT_CONNECTING, OT_NOTCONNECTED, OT_NOLIST, OT_NOFRIENDS, OT_NOROOMS, OT_OLDSERVER, OT_YOURFRIEND, OT_MAKER, OT_SAME, OT_REFRESH,
       OT_WHO, OT_WHO2, OT_EVERYONE, OT_WITHCODE, OT_HOWMANY, OT_NAMES, OT_NAMES2, OT_OPEN,
       OT_ROOM, OT_CAN0, OT_CAN1, OT_CAN2, OT_YOU, OT_FRIEND, OT_NEW, OT_READY, OT_NOTYET, OT_FREE, OT_INVITEFRIEND, OT_WAIT, OT_WAVE, OT_LEVEL, OT_LEAVE, OT_TOFRIENDS, OT_NOTREADY, OT_FIND,
       OT_INVITES, OT_INVITES2, OT_NOTNOW, OT_AWAY, OT_AWAY2, OT_ALONE, OT_LEFT,
       OT_WON, OT_LUMS, OT_HITS, OT_BUBBLES, OT_GOOD, OT_NEXT, OT_AGAIN, OT_TOROOM, OT_ADDAS, OT_ADDAS2, OT_ASKED, OT_FAILED, OT_PLAYED, OT_NOPLAYED, OT_SEND, OT_ALREADY, OT_PLAYER, OT_PLACES, OT_OLDER,
       OT_SAY, OT_COUNT = OT_SAY + SAY_COUNT };
static const uint16_t *const kOnlineTexts[LANGUAGES][OT_COUNT] = {
   {u"Online", u"Make a room", u"invite friends or open it to all", u"Public rooms", u"rooms open", u"Join with a code", u"enter the code of a friend", u"Add a friend", u"sends a request through Protarium", u"Friends", u"Join", u"Room full", u"Invite", u"In the online menu", u"In a room", u"Playing online", u"Online", u"Offline",
    u"Connected to Protarium", u"Connecting...", u"Not connected to Protarium", u"There is no friends list. With a code you can always play together.", u"There is nobody in your friends list yet.", u"There are no public rooms yet. Make one!", u"This server has no public rooms yet.", u"your friend", u"maker", u"Only rooms with the same version as yours", u"Refresh",
    u"Who can join?", u"friends see your room in their list", u"Everyone", u"With a code", u"How many players?", u"Show names", u"over the players in the level", u"Open the room",
    u"Room", u"only this code opens it", u"can join", u"can join", u"you", u"friend", u"is new here", u"Ready!", u"Not yet", u"Free place", u"Invite a friend", u"Waiting for other players. Tell them the code!", u"Wave", u"Other level", u"Leave", u"To friends", u"Not ready after all", u"Electoons to find",
    u"invites you", u"to play together online", u"Not now", u"is away for a moment", u"The game waits until the connection is back.", u"Go on without", u"has left the game",
    u"complete!", u"King of Lums", u"Best fighter", u"Bubble champion", u"Well played", u"Next level", u"Once more", u"To the room", u"add as", u"a friend?", u"Request sent", u"That did not work", u"The last ones you played with", u"Play together first. The others are here after that.", u"Send request", u"your friend", u"Player", u"players", u"older build",
    u"", u"There is no server in online.txt", u"Connecting...", u"The server does not answer", u"There is no room with this code", u"This room is full", u"The room has another version of the game", u"They have already started"},
   {u"En ligne", u"Créer une salle", u"invite des amis ou ouvre-la à tous", u"Salles publiques", u"salles ouvertes", u"Rejoindre avec un code", u"entre le code d'un ami", u"Ajouter un ami", u"envoie une demande via Protarium", u"Amis", u"Rejoindre", u"Salle pleine", u"Inviter", u"Dans le menu en ligne", u"Dans une salle", u"Joue en ligne", u"En ligne", u"Hors ligne",
    u"Connecté à Protarium", u"Connexion...", u"Pas connecté à Protarium", u"Pas de liste d'amis. Avec un code, vous pouvez toujours jouer ensemble.", u"Il n'y a encore personne dans ta liste d'amis.", u"Pas encore de salle publique. Crées-en une !", u"Ce serveur n'a pas encore de salles publiques.", u"ton ami", u"créateur", u"Seulement les salles avec la même version que toi", u"Actualiser",
    u"Qui peut participer ?", u"tes amis voient ta salle dans leur liste", u"Tous", u"Avec un code", u"Combien de joueurs ?", u"Montrer les noms", u"au-dessus des joueurs dans le niveau", u"Ouvrir la salle",
    u"Salle", u"seulement avec le code", u"peuvent participer", u"peuvent participer", u"toi", u"ami", u"est nouveau ici", u"Prêt !", u"Pas encore", u"Place libre", u"Inviter un ami", u"En attente d'autres joueurs. Donne-leur le code !", u"Saluer", u"Autre niveau", u"Partir", u"Vers les amis", u"Finalement pas prêt", u"Électoons à trouver",
    u"t'invite", u"à jouer ensemble en ligne", u"Pas maintenant", u"est absent un moment", u"Le jeu attend que la connexion revienne.", u"Continuer sans", u"a quitté la partie",
    u"terminé !", u"Roi des Lums", u"Meilleur bagarreur", u"Champion des bulles", u"Bien joué", u"Niveau suivant", u"Encore une fois", u"Vers la salle", u"ajouter comme", u"ami ?", u"Demande envoyée", u"Ça n'a pas marché", u"Tes derniers partenaires de jeu", u"Jouez d'abord ensemble. Les autres seront ensuite ici.", u"Envoyer", u"ton ami", u"Joueur", u"joueurs", u"version plus ancienne",
    u"", u"Pas de serveur dans online.txt", u"Connexion...", u"Le serveur ne répond pas", u"Aucune salle avec ce code", u"Cette salle est pleine", u"La salle a une autre version du jeu", u"Ils ont déjà commencé"},
   {u"Online", u"Raum erstellen", u"lade Freunde ein oder öffne ihn für alle", u"Öffentliche Räume", u"Räume offen", u"Mit Code beitreten", u"gib den Code eines Freundes ein", u"Freund hinzufügen", u"sendet eine Anfrage über Protarium", u"Freunde", u"Mitspielen", u"Raum voll", u"Einladen", u"Im Online-Menü", u"In einem Raum", u"Spielt online", u"Online", u"Offline",
    u"Mit Protarium verbunden", u"Verbinden...", u"Nicht mit Protarium verbunden", u"Keine Freundesliste. Mit einem Code könnt ihr immer zusammen spielen.", u"In deiner Freundesliste ist noch niemand.", u"Noch keine öffentlichen Räume. Mach einen auf!", u"Dieser Server hat noch keine öffentlichen Räume.", u"dein Freund", u"Ersteller", u"Nur Räume mit der gleichen Version wie deine", u"Aktualisieren",
    u"Wer darf mitspielen?", u"Freunde sehen deinen Raum in ihrer Liste", u"Alle", u"Mit Code", u"Wie viele Spieler?", u"Namen zeigen", u"über den Spielern im Level", u"Raum öffnen",
    u"Raum", u"nur mit dem Code", u"können mitspielen", u"können mitspielen", u"du", u"Freund", u"ist neu hier", u"Bereit!", u"Noch nicht", u"Freier Platz", u"Freund einladen", u"Warten auf andere Spieler. Sag ihnen den Code!", u"Winken", u"Anderes Level", u"Verlassen", u"Zu den Freunden", u"Doch nicht bereit", u"Elektoons zu finden",
    u"lädt dich ein", u"zusammen online zu spielen", u"Nicht jetzt", u"ist kurz weg", u"Das Spiel wartet, bis die Verbindung zurück ist.", u"Weiter ohne", u"hat das Spiel verlassen",
    u"geschafft!", u"Lum-König", u"Bester Kämpfer", u"Blasen-Champion", u"Gut gespielt", u"Nächstes Level", u"Noch einmal", u"Zum Raum", u"als Freund", u"hinzufügen?", u"Anfrage gesendet", u"Das hat nicht geklappt", u"Mit wem du zuletzt gespielt hast", u"Spielt erst zusammen. Danach stehen die anderen hier.", u"Anfragen", u"dein Freund", u"Spieler", u"Spieler", u"ältere Version",
    u"", u"Kein Server in online.txt", u"Verbinden...", u"Der Server antwortet nicht", u"Kein Raum mit diesem Code", u"Dieser Raum ist voll", u"Der Raum hat eine andere Version des Spiels", u"Sie haben schon angefangen"},
   {u"En línea", u"Crear una sala", u"invita a amigos o ábrela a todos", u"Salas públicas", u"salas abiertas", u"Entrar con un código", u"escribe el código de un amigo", u"Añadir un amigo", u"envía una solicitud por Protarium", u"Amigos", u"Entrar", u"Sala llena", u"Invitar", u"En el menú en línea", u"En una sala", u"Juega en línea", u"En línea", u"Desconectado",
    u"Conectado a Protarium", u"Conectando...", u"Sin conexión con Protarium", u"No hay lista de amigos. Con un código siempre podéis jugar juntos.", u"Todavía no hay nadie en tu lista de amigos.", u"Todavía no hay salas públicas. ¡Crea una!", u"Este servidor todavía no tiene salas públicas.", u"tu amigo", u"creador", u"Solo salas con la misma versión que la tuya", u"Actualizar",
    u"¿Quién puede entrar?", u"tus amigos ven tu sala en su lista", u"Todos", u"Con código", u"¿Cuántos jugadores?", u"Mostrar nombres", u"sobre los jugadores en el nivel", u"Abrir la sala",
    u"Sala", u"solo con el código", u"pueden entrar", u"pueden entrar", u"tú", u"amigo", u"es nuevo aquí", u"¡Listo!", u"Aún no", u"Sitio libre", u"Invitar a un amigo", u"Esperando a otros jugadores. ¡Diles el código!", u"Saludar", u"Otro nivel", u"Salir", u"A los amigos", u"Aún no estoy listo", u"Electoons por encontrar",
    u"te invita", u"a jugar juntos en línea", u"Ahora no", u"se ha ido un momento", u"El juego espera a que vuelva la conexión.", u"Seguir sin", u"ha dejado la partida",
    u"¡completado!", u"Rey de los Lums", u"Mejor luchador", u"Campeón de burbujas", u"Bien jugado", u"Siguiente nivel", u"Otra vez", u"A la sala", u"¿añadir como", u"amigo?", u"Solicitud enviada", u"No ha funcionado", u"Los últimos con los que jugaste", u"Jugad juntos primero. Después los demás estarán aquí.", u"Solicitar", u"tu amigo", u"Jugador", u"jugadores", u"versión más antigua",
    u"", u"No hay servidor en online.txt", u"Conectando...", u"El servidor no responde", u"No hay sala con este código", u"Esta sala está llena", u"La sala tiene otra versión del juego", u"Ya han empezado"},
   {u"Online", u"Crea una stanza", u"invita amici o aprila a tutti", u"Stanze pubbliche", u"stanze aperte", u"Entra con un codice", u"scrivi il codice di un amico", u"Aggiungi un amico", u"invia una richiesta con Protarium", u"Amici", u"Entra", u"Stanza piena", u"Invita", u"Nel menu online", u"In una stanza", u"Gioca online", u"Online", u"Offline",
    u"Connesso a Protarium", u"Connessione...", u"Non connesso a Protarium", u"Nessuna lista amici. Con un codice potete sempre giocare insieme.", u"Non c'è ancora nessuno nella tua lista amici.", u"Ancora nessuna stanza pubblica. Creane una!", u"Questo server non ha ancora stanze pubbliche.", u"tuo amico", u"creatore", u"Solo stanze con la tua stessa versione", u"Aggiorna",
    u"Chi può entrare?", u"gli amici vedono la tua stanza nella lista", u"Tutti", u"Con codice", u"Quanti giocatori?", u"Mostra i nomi", u"sopra i giocatori nel livello", u"Apri la stanza",
    u"Stanza", u"solo con il codice", u"possono entrare", u"possono entrare", u"tu", u"amico", u"è nuovo qui", u"Pronto!", u"Non ancora", u"Posto libero", u"Invita un amico", u"In attesa di altri giocatori. Digli il codice!", u"Saluta", u"Altro livello", u"Esci", u"Agli amici", u"Non più pronto", u"Electoon da trovare",
    u"ti invita", u"a giocare insieme online", u"Non ora", u"è via un momento", u"Il gioco aspetta che torni la connessione.", u"Continua senza", u"ha lasciato la partita",
    u"completato!", u"Re dei Lum", u"Miglior lottatore", u"Campione di bolle", u"Ben giocato", u"Prossimo livello", u"Ancora una volta", u"Alla stanza", u"aggiungere", u"agli amici?", u"Richiesta inviata", u"Non ha funzionato", u"Gli ultimi con cui hai giocato", u"Prima giocate insieme. Dopo troverai qui gli altri.", u"Richiedi", u"tuo amico", u"Giocatore", u"giocatori", u"versione più vecchia",
    u"", u"Nessun server in online.txt", u"Connessione...", u"Il server non risponde", u"Nessuna stanza con questo codice", u"Questa stanza è piena", u"La stanza ha un'altra versione del gioco", u"Hanno già iniziato"},
   {u"Online", u"Kamer maken", u"nodig vrienden uit of zet hem open", u"Openbare kamers", u"kamers open", u"Meedoen met code", u"tik de code van een vriend in", u"Vriend toevoegen", u"stuurt een verzoek via Protarium", u"Vrienden", u"Meedoen", u"Kamer vol", u"Uitnodigen", u"In het onlinemenu", u"In een kamer", u"Speelt online", u"Online", u"Offline",
    u"Verbonden met Protarium", u"Verbinden...", u"Niet verbonden met Protarium", u"Geen vriendenlijst. Met een code kun je altijd samen spelen.", u"Er staat nog niemand in je vriendenlijst.", u"Er zijn nog geen openbare kamers. Maak er een!", u"Deze server heeft nog geen openbare kamers.", u"je vriend", u"maker", u"Alleen kamers met dezelfde versie als jij", u"Vernieuwen",
    u"Wie mag meedoen?", u"vrienden zien je kamer in hun lijst", u"Iedereen", u"Met code", u"Hoeveel spelers?", u"Namen tonen", u"boven de spelers in het level", u"Kamer openen",
    u"Kamer", u"alleen met de code", u"kunnen meedoen", u"kan meedoen", u"jij", u"vriend", u"is nieuw hier", u"Klaar!", u"Nog niet", u"Vrije plek", u"Vriend uitnodigen", u"Wachten op andere spelers. Geef de code door!", u"Zwaaien", u"Ander level", u"Weggaan", u"Naar vrienden", u"Toch niet klaar", u"Electoons te vinden",
    u"nodigt je uit", u"om samen online te spelen", u"Nu niet", u"is even weg", u"Het spel wacht tot de verbinding terug is.", u"Verder zonder", u"is uit het spel gestapt",
    u"gehaald!", u"Lum-koning", u"Beste mepper", u"Bubbelkampioen", u"Goed gespeeld", u"Volgend level", u"Nog een keer", u"Naar de kamer", u"toevoegen als", u"vriend?", u"Verzoek verstuurd", u"Dat lukte niet", u"Met wie je het laatst speelde", u"Speel eerst samen. Daarna staan de anderen hier.", u"Verzoek sturen", u"al je vriend", u"Speler", u"spelers", u"oudere build",
    u"", u"Er staat geen server in online.txt", u"Verbinden...", u"De server antwoordt niet", u"Er is geen kamer met deze code", u"Deze kamer is vol", u"De kamer heeft een andere versie van het spel", u"Ze zijn al begonnen"}};

// Two layers, each: parts, figures, letters. Buffers of its own, as a notice of the menus can be there at the same time.
#define ONLINE_PARTS 260
#define ONLINE_LETTERS 2000
static PadVertex *sOnParts, *sOnLetters;
static struct { int parts, letters, batches; } sOnFirst, sOnAll; // where the second layer begins; all
static int sOnQuadsD, sOnQuadsM;

static int online_begin(void) // the drawing functions of gx_menu.h go to these buffers until online_end
{
   if (!sMenuVerts) return 0;
   if (!sOnParts) sOnParts = MEMAllocFromDefaultHeapEx(4 * 6 * ONLINE_PARTS * sizeof(PadVertex), 256);
   if (sOnParts && !sOnLetters) sOnLetters = MEMAllocFromDefaultHeapEx(4 * 6 * ONLINE_LETTERS * sizeof(PadVertex), 256);
   if (!sOnLetters) return 0;
   sOnQuadsD = sDreamN;
   sOnQuadsM = sMenuN;
   sDreamV = sOnParts + 6 * ONLINE_PARTS * (sFrame & 3);
   sMenuV = sOnLetters + 6 * ONLINE_LETTERS * (sFrame & 3);
   sDreamN = sMenuN = 0;
   sPadN = sLobbyBatches = sLobbyUsed = 0;
   return 1;
}
static void online_over(void) { sOnFirst.parts = sDreamN; sOnFirst.letters = sMenuN; sOnFirst.batches = sLobbyBatches; } // what follows is over all before it
static void online_end(void) { sOnAll.parts = sDreamN; sOnAll.letters = sMenuN; sOnAll.batches = sLobbyBatches; sDreamN = sOnQuadsD; sMenuN = sOnQuadsM; }
static void online_submit(GX2Texture *d, GX2Texture *t)
{
   PadVertex *p = sOnParts + 6 * ONLINE_PARTS * (sFrame & 3), *l = sOnLetters + 6 * ONLINE_LETTERS * (sFrame & 3);
   if (sOnFirst.parts) pad_submit(d, p, sOnFirst.parts);
   for (int i = 0; i < sOnFirst.batches; i++) pad_submit(sLobbyBatch[i].t, sLobbyBatch[i].v, sLobbyBatch[i].quads);
   if (sOnFirst.letters) pad_submit(t, l, sOnFirst.letters);
   if (sOnAll.parts > sOnFirst.parts) pad_submit(d, p + 6 * sOnFirst.parts, sOnAll.parts - sOnFirst.parts);
   for (int i = sOnFirst.batches; i < sOnAll.batches; i++) pad_submit(sLobbyBatch[i].t, sLobbyBatch[i].v, sLobbyBatch[i].quads);
   if (sOnAll.letters > sOnFirst.letters) pad_submit(t, l + 6 * sOnFirst.letters, sOnAll.letters - sOnFirst.letters);
}

static const uint16_t *online_two(const uint16_t *a, const uint16_t *b) // with a space
{
   static uint16_t t[12][120];
   static int n;
   uint16_t *o = t[n++ % 12];
   int i = 0;
   while (a && *a && i < 60) o[i++] = *a++;
   if (i && b && *b) o[i++] = ' ';
   while (b && *b && i < 119) o[i++] = *b++;
   o[i] = 0;
   return o;
}
static const uint16_t *small(const uint16_t *t) // without its capital, but not in German
{
   static uint16_t s[24];
   int i = 0;
   for (; t[i] && i < 23; i++) s[i] = t[i];
   s[i] = 0;
   if (port_language() != 2 && (s[0] < 128)) s[0] |= 32;
   return s;
}
static const uint16_t *online_name(const NetPerson *p, int i, const uint16_t *const *o) // "Player 2" for someone without a name
{
   char n[4] = {(char)('1' + i), 0};
   for (const uint16_t *c = p->name; *c; c++) if (menu_letter(1, *c) >= 0) return p->name; // some of it can be shown
   return online_two(o[OT_PLAYER], menu_ascii(n));
}
// The face of who has no character here: one of all of them, by chance, but always the same for the same player
// The sizes of a face: _M in the lists, _T for who is in a room. Only drawn at 1 and on whole pixels they are at their sharpest
static void online_small(int face, int set, float x, float y, float alpha) { dream_part(set + face - DP_FACE0, floorf(x + 0.5f), floorf(y + 0.5f), 1, alpha); }
static int online_face(uint32_t id, int i) { return DP_FACE0 + (int)((id ? id * 2654435761u >> 16 : (uint32_t)i) % CHARACTERS); }
static void online_figure(int who, int clip, double t, float x, float y, float size, float way, float alpha)
{
   if (!figure_draw(who, clip, t, x / 1.5f, y / 1.5f, size / 1.5f, way, 0xFFFFFF, alpha) && who >= 0) dream_part(DP_FACE0 + port_character_like(who), x, y - 90, 1.8f, alpha); // not read yet
}
static float menu_fit_wide(const uint16_t *t, float x, float y, float size, float most) { float w = menu_wide(t, size); menu_fit(t, x, y, size, 0xFFFFFF, NO_EDGES, 0, most, 1); return w > most ? most : w; }
static float online_in(double since, float wait) { return menu_ease(((float)since - wait) / 0.28f); }
_Static_assert(DP_O_NAME1 == DP_O_NAME0 + 4 && DP_O_TAG3 == DP_O_TAG0 + 12, "four parts for each player");
static float online_age(int64_t from) { return from ? (float)OSTicksToMilliseconds(OSGetSystemTime() - from) / 1000 : 1e6f; }

static void online_title(const uint16_t *const *o, const uint16_t *name, float in)
{
   float up = -110 * (1 - in);
   dream_part(DP_O_HEAD, 34, 20 + up, 1, 1);
   dream_part(DP_O_GLOBE, 82, 56 + up, 1, 1);
   menu_fit(name, 130, 39 + up, 34, 0xFFFFFF, RED_EDGE, 0, 500, 1);
   dream_part(DP_O_WHO, 880, 20 + up, 1, 1);
   online_small(online_face(port_me.id, 0), DP_FACE_M0, 922, 56 + up, 1);
   menu_fit(online_name(&port_me, 0, o), 960, 33 + up, 23, 0xFFFFFF, RED_EDGE, 0, 270, 1);
   int s = port_friends_state;
   dream_part(s == 2 ? DP_O_DOTON : DP_O_DOTOFF, 968, 74 + up, 1, 1);
   menu_fit(o[s == 2 ? OT_CONNECTED : s ? OT_CONNECTING : OT_NOTCONNECTED], 984, 67 + up, 13, 0xFFCF9A, NO_EDGES, 0, 250, 1);
}

// The friends, on a card with its corner at x, y; which: the one chosen, -1 none
static void online_friends(const uint16_t *const *o, const uint16_t *const *t, float x, float y, int which, double now)
{
   uint8_t order[FRIENDS];
   int n = port_friend_rows(order), online = 0;
   dream_part(DP_O_LIST, x, y, 1, 1);
   menu_fit(o[OT_FRIENDS], x + 36, y + 22, 28, DARK_RED, NO_EDGES, 0, 380, 1);
   for (int i = 0; i < n; i++) online += port_friends[i].online || port_friend_seen(port_friends[i].id) != NULL;
   if (!n) {
      const uint16_t *s = port_friends_state == 1 ? o[OT_CONNECTING] : o[port_friends_state ? OT_NOFRIENDS : OT_NOLIST];
      dream_part(DP_O_HEADS, x + 347, y + 210, 1.6f, 0.5f);
      menu_fit(s, x + 347, y + 290, 19, BROWN, NO_EDGES, 0.5f, 630, 1);
      return;
   }
   menu_fit(online_two(menu_sum(online, t[MT_OF], n), small(o[OT_ISON])), x + 660, y + 28, 17, BROWN, NO_EDGES, 1, 260, 1);
   int first = which > 4 ? which - 4 : 0;
   if (first + 6 > n) first = n > 6 ? n - 6 : 0;
   for (int k = 0; k < 6 && first + k < n; k++) {
      const Friend *f = &port_friends[order[first + k]];
      const NetSeen *s = port_friend_seen(f->id);
      int on = s || f->online, chosen = first + k == which;
      float ry = y + 70 + 70 * (float)k;
      if (chosen) dream_part(DP_O_LISTSEL, x + 24, ry, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(on ? DP_O_ON : DP_O_OFF, x + 24, ry, 1, 1);
      online_small(online_face(f->id, k), DP_FACE_M0, x + 60, ry + 31, on ? 1 : 0.85f);
      dream_part(on ? DP_O_DOTON : DP_O_DOTOFF, x + 86, ry + 50, 1, 1);
      NetPerson p = {f->id, {0}};
      memcpy(p.name, f->name, sizeof(p.name));
      menu_fit(online_name(&p, order[first + k], o), x + 106, ry + 10, 21, on ? DARK_RED : 0x8A7A66, NO_EDGES, 0, 380, 1);
      const uint16_t *st = o[!on ? OT_ISOFF : !s ? OT_ISON : s->state == 1 ? OT_INMENU : s->state == 2 ? OT_INROOM : OT_PLAYS];
      char a[8];
      if (s && s->state > 1) { snprintf(a, sizeof(a), "(%d)", s->players); st = online_two(st, menu_ascii(a)); }
      menu_fit(st, x + 106, ry + 39, 14, on ? BROWN : 0x8A7A66, NO_EDGES, 0, 380, 1);
      int b = !s ? -1 : s->state == 1 ? 2 : s->code[0] ? 0 : s->state == 2 && s->players >= s->size ? 1 : -1;
      if (b < 0) continue;
      dream_part(DP_O_GREEN + b, x + 510, ry + 12, 1, 1);
      menu_fit(o[b == 0 ? OT_JOIN : b == 1 ? OT_FULL : OT_INVITE], x + 583, ry + 22, 16, 0xFFFFFF, NO_EDGES, 0.5f, 130, 1);
   }
}

enum { BT_BOARD, BT_FRIENDS, BT_ALL, BT_TIME, BT_RECORDS, BT_LUMS, BT_HITS, BT_NONE, BT_OLD, BT_YOU, BT_ASK, BT_ASK2, BT_YES, BT_NO, BT_SHARED, BT_HIDDEN, BT_COUNT };
static const uint16_t *const kBoardTexts[LANGUAGES][BT_COUNT] = {
   {u"Leaderboard", u"Friends", u"All levels", u"Fastest time", u"Records", u"Lums", u"Enemies", u"Nobody here yet. Finish this level online and be the first!", u"This server has no leaderboard yet.", u"You:", u"Your name is on the leaderboard", u"Everyone can see it, also on the public web page. You can hide it now, or later on the leaderboard.", u"OK", u"Hide my name", u"My name: shown", u"My name: hidden"},
   {u"Classement", u"Amis", u"Tous les niveaux", u"Meilleur temps", u"Records", u"Lums", u"Ennemis", u"Encore personne ici. Termine ce niveau en ligne et sois le premier !", u"Ce serveur n'a pas encore de classement.", u"Toi :", u"Ton nom est dans le classement", u"Tout le monde peut le voir, aussi sur la page web publique. Tu peux le cacher maintenant, ou plus tard dans le classement.", u"OK", u"Cacher mon nom", u"Mon nom : visible", u"Mon nom : caché"},
   {u"Rangliste", u"Freunde", u"Alle Level", u"Beste Zeit", u"Rekorde", u"Lums", u"Gegner", u"Noch niemand hier. Schaffe dieses Level online und sei der Erste!", u"Dieser Server hat noch keine Rangliste.", u"Du:", u"Dein Name steht in der Rangliste", u"Alle können ihn sehen, auch auf der öffentlichen Webseite. Du kannst ihn jetzt verstecken, oder später in der Rangliste.", u"OK", u"Namen verstecken", u"Mein Name: sichtbar", u"Mein Name: versteckt"},
   {u"Clasificación", u"Amigos", u"Todos los niveles", u"Mejor tiempo", u"Récords", u"Lums", u"Enemigos", u"Todavía no hay nadie. ¡Termina este nivel en línea y sé el primero!", u"Este servidor todavía no tiene clasificación.", u"Tú:", u"Tu nombre está en la clasificación", u"Todos pueden verlo, también en la página web pública. Puedes ocultarlo ahora, o más tarde en la clasificación.", u"OK", u"Ocultar mi nombre", u"Mi nombre: visible", u"Mi nombre: oculto"},
   {u"Classifica", u"Amici", u"Tutti i livelli", u"Miglior tempo", u"Record", u"Lum", u"Nemici", u"Ancora nessuno. Finisci questo livello online e sii il primo!", u"Questo server non ha ancora una classifica.", u"Tu:", u"Il tuo nome è nella classifica", u"Tutti possono vederlo, anche sulla pagina web pubblica. Puoi nasconderlo ora, o più tardi nella classifica.", u"OK", u"Nascondi il mio nome", u"Il mio nome: visibile", u"Il mio nome: nascosto"},
   {u"Ranglijst", u"Vrienden", u"Alle levels", u"Snelste tijd", u"Records", u"Lums", u"Vijanden", u"Hier staat nog niemand. Speel dit level online uit en wees de eerste!", u"Deze server heeft nog geen ranglijst.", u"Jij:", u"Je naam staat op de ranglijst", u"Iedereen kan hem zien, ook op de openbare webpagina. Je kunt hem nu verbergen, of later bij de ranglijst.", u"OK", u"Mijn naam verbergen", u"Mijn naam: zichtbaar", u"Mijn naam: verborgen"}};
static const uint16_t *const *board_texts(void) { int l = port_language(); return kBoardTexts[l >= 0 && l < LANGUAGES ? l : 0]; }
static const uint16_t *board_value(uint32_t v, int time)
{
   char a[16];
   uint32_t c = (v * 5 + 1) / 3; // hundredths
   if (time) snprintf(a, sizeof(a), "%u:%02u.%02u", (unsigned)(c / 6000), (unsigned)(c / 100 % 60), (unsigned)(c % 100));
   else snprintf(a, sizeof(a), "%u", (unsigned)v);
   return menu_ascii(a);
}
static void online_board(const Lobby *l, const uint16_t *const *o, float x, float y, double now)
{
   const uint16_t *const *b = board_texts();
   const NetBoard *k = port_net_boarded();
   dream_part(DP_O_LIST, x, y, 1, 1);
   menu_fit(b[BT_BOARD], x + 36, y + 22, 28, DARK_RED, NO_EDGES, 0, 250, 1);
   if (l->list && !port_share) {
      dream_part(DP_CUP, x + 347, y + 170, 1.3f, 1);
      menu_fit(b[BT_ASK], x + 347, y + 250, 24, DARK_RED, NO_EDGES, 0.5f, 620, 1);
      uint16_t line[100]; // its two sentences, each on a line
      const uint16_t *s = b[BT_ASK2];
      int n = 0;
      while (*s && n < 99) { line[n++] = *s++; if (line[n - 1] == '.' && *s == ' ') { s++; break; } }
      line[n] = 0;
      menu_fit(line, x + 347, y + 300, 19, BROWN, NO_EDGES, 0.5f, 620, 1);
      menu_fit(s, x + 347, y + 330, 19, BROWN, NO_EDGES, 0.5f, 620, 1);
      return;
   }
   if (l->list) { dream_part(DP_O_UP, x + 646, y + 26, 0.55f, 1); dream_part(DP_O_DOWN, x + 646, y + 49, 0.55f, 1); }
   menu_fit(l->rank ? port_text_of(kLevels[l->rank - 1].name) : b[BT_ALL], x + (l->list ? 622 : 656), y + 28, 20, l->list ? DARK_RED : BROWN, NO_EDGES, 1, 320, 1);
   for (int i = 0; i < 3; i++) {
      float at = x + 24 + 221 * (float)i;
      dream_part(i == l->by ? DP_O_PICKED3 : DP_O_PICK3, at, y + 68, 0.9f, 1);
      menu_fit(b[i ? BT_TIME + i + 1 : l->rank ? BT_TIME : BT_RECORDS], at + 101, y + 86, 18, i == l->by ? DARK_RED : 0xFFE2A0, NO_EDGES, 0.5f, 176, 1);
   }
   if (!k || !k->rows) {
      dream_part(DP_CUP, x + 347, y + 240, 1.2f, 0.55f + 0.1f * menu_wave(now, 3));
      menu_fit(k ? b[BT_NONE] : port_net_board_silent() ? b[BT_OLD] : o[OT_CONNECTING], x + 347, y + 312, 18, BROWN, NO_EDGES, 0.5f, 620, 1);
      return;
   }
   static const uint32_t medal[4] = {DARK_RED, 0xC98A00, 0x75838F, 0xA8561F};
   for (int i = 0; i < k->rows; i++) {
      const NetRank *r = &k->row[i];
      float ry = y + 138 + 65 * (float)i;
      uint16_t all[120];
      int n = 0;
      for (int j = 0; j < r->names; j++) {
         NetPerson p = {0, {0}};
         memcpy(p.name, r->name[j], sizeof(p.name));
         const uint16_t *s = p.name[0] ? online_name(&p, j, o) : o[OT_PLAYER];
         if (j) { all[n++] = ','; all[n++] = ' '; }
         while (*s && n < 116) all[n++] = *s++;
      }
      all[n] = 0;
      dream_part(DP_O_ON, x + 24, ry, 1, 1);
      menu_fit(board_value((uint32_t)r->rank, 0), x + 58, ry + 15, 28, medal[r->rank < 4 ? r->rank : 0], NO_EDGES, 0.5f, 60, 1);
      menu_fit(all, x + 100, ry + 19, 20, DARK_RED, NO_EDGES, 0, 410, 1);
      menu_fit(board_value(r->value, !k->kind && k->tag), x + 654, ry + 18, 22, BROWN, NO_EDGES, 1, 130, 1);
   }
   if (!k->mine) return;
   char a[16];
   snprintf(a, sizeof(a), "%d.", k->mine);
   menu_fit(online_two(online_two(b[BT_YOU], menu_ascii(a)), board_value(k->myValue, !k->kind && k->tag)), x + 347, y + 470, 17, GREEN, NO_EDGES, 0.5f, 500, 1);
}

static void online_home(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, double moved, int remote)
{
   online_title(o, o[OT_ONLINE], online_in(since, 0));
   const NetLook *k = port_net_looked();
   char a[8];
   snprintf(a, sizeof(a), "%d", k ? k->total : 0);
   static const uint16_t *const single[LANGUAGES] = {u"room open", u"salle ouverte", u"Raum offen", u"sala abierta", u"stanza aperta", u"kamer open"};
   int la = port_language();
   const uint16_t *open = k && k->total == 1 ? single[la >= 0 && la < LANGUAGES ? la : 0] : o[OT_ROOMSOPEN];
   const uint16_t *sub[4] = {o[OT_MAKE2], k ? online_two(menu_ascii(a), open) : u"...", o[OT_CODE2], o[OT_ADD2]};
   static const uint8_t name[4] = {OT_MAKE, OT_PUBLIC, OT_CODE, OT_ADD};
   for (int i = 0; i < 4; i++) {
      int on = !l->list && l->choice == i;
      float x = 44 - 560 * (1 - online_in(since, 0.05f * (float)i)) + (on ? 6 * menu_spring((float)(now - moved)) : 0), y = 122 + 132 * (float)i, sway = 0.06f * menu_wave(now + 0.6 * i, on ? 1.3f : 2.8f);
      if (on) dream_part(DP_O_TILESEL, x, y, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(on ? DP_O_TILEON : DP_O_TILE, x, y, 1, 1);
      if (i == 2) menu_write(menu_ascii("AB"), x + 54, y + 42 + 2 * menu_wave(now, 2.8f), 28, 0xFFD21F, RED_EDGE, 0.5f, 1);
      else dream_turn(i == 0 ? DP_ELECTOON : i == 1 ? DP_O_GLOBE : DP_O_HEADS, x + 54, y + 56, i == 3 ? 0.9f : 1, sway, 1);
      menu_fit(o[name[i]], x + 106, y + 28, 28, 0xFFFFFF, RED_EDGE, 0, 345, 1);
      menu_fit(sub[i], x + 106, y + 72, 15, on ? 0xFFE2A0 : 0xFFCF9A, NO_EDGES, 0, 345, 1);
   }
   static int side;
   static double turned;
   if (side != l->side) { side = l->side; turned = now; }
   const uint16_t *const *b = board_texts();
   float in = 552 + 760 * (1 - online_in(since, 0.05f)) + 760 * (1 - online_in(now - turned, 0));
   if (side) online_board(l, o, in, 122, now);
   else online_friends(o, t, in, 122, l->list ? l->spot : -1, now);
   if (side && l->list) {
      if (!port_share) hints((Hint[]){{DP_HINT_A, b[BT_YES]}, {DP_HINT_MINUS, b[BT_NO]}}, 2, 60, 682, remote);
      else hints((Hint[]){{DP_HINT_R, b[BT_FRIENDS]}, {DP_HINT_MINUS, b[port_share == 1 ? BT_SHARED : BT_HIDDEN]}, {DP_HINT_B, t[MT_BACK]}}, 3, 60, 682, remote);
      return;
   }
   if (l->list) hints((Hint[]){{DP_HINT_A, t[MT_CHOOSE]}, {DP_HINT_R, b[BT_BOARD]}, {DP_HINT_B, t[MT_BACK]}}, 3, 60, 682, remote);
   else hints((Hint[]){{DP_HINT_A, t[MT_CHOOSE]}, {DP_HINT_R, b[side ? BT_FRIENDS : BT_BOARD]}, {DP_HINT_B, t[MT_BACK]}}, 3, 60, 682, remote);
}

static void online_rooms(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, int remote)
{
   online_title(o, o[OT_PUBLIC], online_in(since, 0));
   const NetLook *k = port_net_looked();
   int n = k ? k->rooms : 0, first = l->spot > 2 ? l->spot - 2 : 0;
   if (first + 4 > n) first = n > 4 ? n - 4 : 0;
   if (!n) {
      dream_part(DP_O_WAIT, 290, 190, 1, 1);
      dream_part(DP_GLOBE, 640, 310 + 4 * menu_wave(now, 3), 0.55f, 1);
      menu_fit(o[k ? OT_NOROOMS : since > 5 ? OT_SAY + SAY_NO_ANSWER : OT_SAY + SAY_CONNECTING], 640, 424, 22, DARK_RED, NO_EDGES, 0.5f, 640, 1);
   }
   for (int i = first; i < n && i < first + 4; i++) {
      const NetRoom *r = &k->room[i];
      int level = r->level < LEVELS ? r->level : 0, on = i == l->spot, mine = 0;
      uint32_t id = 5381; // of the maker: a friend's own, or made from the name
      for (int c = 0; c < NAME && r->name[c]; c++) id = id * 33 + r->name[c];
      float x = 44 + 1300 * (1 - online_in(since, 0.05f * (float)(i - first))), y = 118 + 130 * (float)(i - first);
      if (on) dream_part(DP_O_ROWSEL, x, y, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(DP_O_ROW, x, y, 1, 1);
      dream_part(DP_O_PIC0 + level, x + 16, y + 12, 1, 1);
      menu_fit(port_text_of(kLevels[level].name), x + 200, y + 20, 27, DARK_RED, NO_EDGES, 0, 400, 1);
      menu_fit(port_text_of(kLevels[level].where), x + 200, y + 66, 17, BROWN, NO_EDGES, 0, 380, 1);
      NetPerson p = {0, {0}};
      memcpy(p.name, r->name, sizeof(p.name));
      for (int f = 0; f < port_friend_count; f++) if (r->name[0] && !memcmp(port_friends[f].name, r->name, 20)) { mine = 1; id = port_friends[f].id; }
      online_small(online_face(id, i), DP_FACE0, x + 636, y + 57, 1);
      menu_fit(online_name(&p, 0, o), x + 678, y + 30, 21, DARK_RED, NO_EDGES, 0, 170, 1);
      menu_fit(o[mine ? OT_YOURFRIEND : OT_MAKER], x + 678, y + 66, 15, mine ? GREEN : BROWN, NO_EDGES, 0, 170, 1);
      for (int j = 0; j < r->size && j < 4; j++) online_small(online_face(j ? id + 7919u * (uint32_t)j : id, i), DP_FACE_T0, x + 866 + 44 * (float)j, y + 44, j < r->players ? 1 : 0.18f);
      menu_fit(menu_sum(r->players, t[MT_OF], r->size), x + 932, y + 80, 15, BROWN, NO_EDGES, 0.5f, 170, 1);
      if (!on) continue;
      dream_part(DP_O_GREEN, x + 1034, y + 38, 1, 1);
      dream_part(remote ? DP_HINT_TWO : DP_HINT_A, x + 1056, y + 56, 0.8f, 1);
      menu_fit(o[OT_JOIN], x + 1122, y + 48, 16, 0xFFFFFF, NO_EDGES, 0.5f, 94, 1);
   }
   menu_fit(o[OT_SAME], 1236, 674, 14, 0xFFE2A0, NO_EDGES, 1, 480, 1);
   hints((Hint[]){{DP_HINT_A, o[OT_JOIN]}, {DP_HINT_R, o[OT_REFRESH]}, {DP_HINT_B, t[MT_BACK]}}, 3, 60, 682, remote);
}

static void online_make(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, int remote)
{
   online_title(o, o[OT_MAKE], online_in(since, 0));
   const uint16_t *op[3][3] = {{o[OT_EVERYONE], o[OT_FRIENDS], o[OT_WITHCODE]}, {u"2", u"3", u"4"}, {t[MT_ON], t[MT_OFF], NULL}};
   const int cur[3] = {2 - l->kind, l->size - 2, !l->names}, many[3] = {3, 3, 2};
   static const uint8_t name[3] = {OT_WHO, OT_HOWMANY, OT_NAMES};
   const uint16_t *sub[3] = {o[OT_WHO2], NULL, o[OT_NAMES2]};
   for (int r = 0; r < 3; r++) {
      float x = 44 + 1300 * (1 - online_in(since, 0.05f * (float)r)), y = 124 + 132 * (float)r, w = (700 - 14 * (float)(many[r] - 1)) / (float)many[r];
      if (l->spot == r) dream_part(DP_O_ROWSEL, x, y, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(DP_O_REDROW, x, y, 1, 1);
      menu_fit(o[name[r]], x + 32, y + (sub[r] ? 26 : 42), 27, 0xFFFFFF, RED_EDGE, 0, 400, 1);
      if (sub[r]) menu_fit(sub[r], x + 32, y + 70, 15, 0xFFCF9A, NO_EDGES, 0, 400, 1);
      for (int i = 0; i < many[r]; i++) {
         float ox = x + 464 + (w + 14) * (float)i;
         dream_part(many[r] == 3 ? i == cur[r] ? DP_O_PICKED3 : DP_O_PICK3 : i == cur[r] ? DP_O_PICKED : DP_O_PICK, ox, y + 24, 1, 1);
         menu_fit(op[r][i], ox + w / 2, y + 45, 21, i == cur[r] ? DARK_RED : 0xFFCF9A, NO_EDGES, 0.5f, w - 20, 1);
      }
   }
   float y = 534 + 260 * (1 - online_in(since, 0.15f));
   if (l->spot == 3) dream_part(DP_O_OPENSEL, 390, y, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
   dream_part(DP_O_OPEN, 390, y, 1, 1);
   menu_fit(o[OT_OPEN], 640, y + 27, 32, 0xFFFFFF, RED_EDGE, 0.5f, 460, 1);
   hints((Hint[]){{DP_HINT_A, t[MT_CHOOSE]}, {DP_HINT_B, t[MT_BACK]}}, 2, 60, 682, remote);
}

static void online_wide(int p, float x, float y, float wide, float alpha) // a plate made wider in its middle only
{
   const float full = kDream[p].w, end = 40;
   int first = 6 * sDreamN;
   dream_slice(p, 0, end, x, y, end, 1);
   dream_slice(p, end, full - end, x + end, y, wide - 2 * end, 1);
   dream_slice(p, full - end, full, x + wide - end, y, end, 1);
   for (PadVertex *q = sDreamV + first; q < sDreamV + 6 * sDreamN; q++) q->col[3] = alpha;
}
static void online_code(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, int remote)
{
   online_title(o, o[OT_CODE], online_in(since, 0));
   float in = online_in(since, 0.05f);
   dream_piece(DP_O_WAIT, 290, 190 + 600 * (1 - in), 1, 1, 1, 1);
   menu_fit(o[OT_CODE2], 640, 224 + 600 * (1 - in), 21, BROWN, NO_EDGES, 0.5f, 640, 1);
   for (int i = 0; i < 4; i++) {
      static const char online_letters[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // as kLetters in lobby.c
      char c[2] = {l->code[i], 0};
      int on = i == l->place;
      float x = 640 + 150 * ((float)i - 1.5f), y = 290 + 600 * (1 - in) - (on ? 4 * menu_wave(now, 1.2f) : 0);
      dream_part(on ? DP_O_KEYON : DP_O_KEY, x - 62, y, 1, 1);
      const char *at = c[0] ? strchr(online_letters, c[0]) : NULL;
      int first = 6 * sDreamN;
      const uint32_t rgb = on ? DARK_RED : 0xFFD21F;
      if (at) dream_part(DP_O_LETTER0 + (int)(at - online_letters), x, y + 33, 1, 1);
      for (PadVertex *q = sDreamV + first; q < sDreamV + 6 * sDreamN; q++) for (int k = 0; k < 3; k++) q->col[k] = (float)(rgb >> (16 - 8 * k) & 255) / 255.0f;
      if (on) { float hop = 2 * menu_wave(now, 0.8f); dream_part(DP_O_UP, x, y - 20 - hop, 1, 1); dream_part(DP_O_DOWN, x, y + 148 + hop, 1, 1); }
   }
   hints((Hint[]){{DP_HINT_A, l->place < 3 ? t[MT_CHOOSE] : o[OT_JOIN]}, {DP_HINT_B, t[MT_BACK]}}, 2, 60, 682, remote);
}

static void online_played(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, int remote)
{
   online_title(o, o[OT_ADD], online_in(since, 0));
   float x = 293, y = 122 + 640 * (1 - online_in(since, 0));
   int n = 0;
   while (n < PLAYED && port_played[n].id) n++;
   dream_part(DP_O_LIST, x, y, 1, 1);
   menu_fit(o[OT_PLAYED], x + 36, y + 22, 26, DARK_RED, NO_EDGES, 0, 620, 1);
   if (!n || port_friends_state != 2) { dream_part(DP_O_HEADS, x + 347, y + 210, 1.6f, 0.5f); menu_fit(o[n ? OT_NOTCONNECTED : OT_NOPLAYED], x + 347, y + 290, 19, BROWN, NO_EDGES, 0.5f, 630, 1); }
   else for (int i = 0; i < n; i++) {
      float ry = y + 70 + 70 * (float)i;
      int on = i == l->spot, is = port_friend_is(port_played[i].id), s = on ? port_friend_asked : 0;
      if (on) dream_part(DP_O_LISTSEL, x + 24, ry, 1, 0.85f + 0.15f * menu_wave(now, 1.6f));
      dream_part(DP_O_ON, x + 24, ry, 1, 1);
      online_small(online_face(port_played[i].id, i), DP_FACE_M0, x + 60, ry + 31, 1);
      menu_fit(online_name(&port_played[i], i, o), x + 106, ry + 21, 22, DARK_RED, NO_EDGES, 0, 350, 1);
      if (is || s >= 2) { menu_fit(o[is ? OT_ALREADY : s == 2 ? OT_ASKED : OT_FAILED], x + 583, ry + 23, 16, s == 3 && !is ? 0xC02010 : GREEN, NO_EDGES, 0.5f, 170, 1); continue; }
      dream_part(s ? DP_O_GREY : DP_O_BLUE, x + 510, ry + 12, 1, 1);
      menu_fit(s ? u"..." : o[OT_SEND], x + 583, ry + 22, 16, 0xFFFFFF, NO_EDGES, 0.5f, 134, 1);
   }
   hints((Hint[]){{DP_HINT_A, o[OT_SEND]}, {DP_HINT_B, t[MT_BACK]}}, 2, 60, 682, remote);
}

static void online_sparks(float x, float y, float t)
{
   if (t < 0 || t > 1.1f) return;
   for (int i = 0; i < 14; i++) {
      float a = 6.2831853f * (float)i / 14 + 0.4f * (float)(i % 3), v = 220 + 60 * (float)(i * 7 % 5);
      dream_part(DP_SPARK, x + cosf(a) * v * t, y + sinf(a) * v * 0.8f * t + 250 * t * t, (1.1f - t) * (1 + 0.2f * (float)(i % 4)), 1.1f - t);
   }
}

static void online_room(const Lobby *l, const uint16_t *const *o, const uint16_t *const *t, double now, double since, int remote)
{
   static double came[PLAYERS], ready[PLAYERS];
   static int was[PLAYERS], okWas[PLAYERS];
   float top = -170 * (1 - online_in(since, 0));
   int level = l->level >= 0 && l->level < LEVELS ? l->level : 0;
   dream_part(DP_O_ROOM, 34, 20 + top, 1, 1);
   dream_part(DP_O_GLOBE, 82, 56 + top, 1, 1);
   menu_fit(o[OT_ROOM], 130, 39 + top, 34, 0xFFFFFF, RED_EDGE, 0, 130, 1);
   for (int i = 0; i < 4 && l->code[i]; i++) { char c[2] = {l->code[i], 0}; menu_write(menu_ascii(c), 302 + 36 * (float)i, 35 + top + 2.5f * menu_wave(now - 0.18 * i, 1.7f), 40, 0xFFD21F, RED_EDGE, 0.5f, 1); }
   dream_part(DP_O_KIND, 474, 20 + top, 1, 1);
   dream_part(l->kind == ROOM_CODE ? DP_O_GLOBE : DP_O_HEADS, 520, 56 + top, l->kind == ROOM_CODE ? 0.8f : 0.86f, 1);
   menu_fit(o[l->kind == ROOM_PUBLIC ? OT_EVERYONE : l->kind == ROOM_FRIENDS ? OT_FRIENDS : OT_WITHCODE], 562, 34 + top, 22, 0xFFFFFF, RED_EDGE, 0, 168, 1);
   menu_fit(o[OT_CAN0 + l->kind], 562, 66 + top, 14, 0xFFCF9A, NO_EDGES, 0, 168, 1);
   dream_part(DP_O_LEVEL, 770, 20 + top, 1, 1);
   dream_part(DP_O_PIC0 + level, 784, 35 + top, 1, 1);
   menu_fit(port_text_of(kLevels[level].name), 962, 40 + top, 24, DARK_RED, NO_EDGES, 0, 266, 1);
   menu_fit(port_text_of(kLevels[level].where), 962, 74 + top, 14, BROWN, NO_EDGES, 0, 262, 1);
   if (kLevelInfo[level].slots) {
      char a[8];
      snprintf(a, sizeof(a), "%d", kLevelInfo[level].slots);
      dream_part(DP_ELECTOON_S, 978, 113 + top, 1, 1);
      menu_fit(online_two(menu_ascii(a), o[OT_FIND]), 1002, 105 + top, 15, BROWN, NO_EDGES, 0, 222, 1);
   }
   int connecting = l->say == SAY_CONNECTING;
   for (int i = 0; i < PLAYERS; i++) {
      const LobbyPlayer *p = &l->player[i];
      int there = i < l->count && p->there && !connecting;
      float x = 178 + 308 * (float)i;
      if (there && !was[i]) came[i] = now;
      if (there && p->ok && !okWas[i]) ready[i] = now;
      was[i] = there;
      okWas[i] = there && p->ok;
      if (!there) {
         if (i >= l->size) continue;
         float up = 200 * (1 - online_in(since, 0.1f + 0.05f * (float)i));
         dream_part(DP_O_SHADOW, x, 548 + up, 1, 1);
         dream_part(DP_O_EMPTY, x - 138, 566 + up, 1, 1);
         if (connecting) { dream_turn(DP_O_FREE, x, 430 + up, 1, (float)fmod(now, 6) * 1.0472f, 0.8f); continue; }
         dream_turn(DP_O_FREE, x, 430 + up, 1 + 0.03f * menu_wave(now + i, 2), (float)fmod(now, 24) * 0.2618f, 1);
         menu_write(menu_ascii("+"), x, 409 + up, 42, 0xFFE2A0, NO_EDGES, 0.5f, 1);
         menu_fit(o[OT_FREE], x, 512 + up, 20, 0xFFE2A0, NO_EDGES, 0.5f, 250, 1);
         menu_fit(o[port_net_new ? OT_INVITEFRIEND : OT_FREE], x, 588 + up, 20, 0xFFFFFF, NO_EDGES, 0.5f, 250, 1);
         continue;
      }
      float in = (float)(now - came[i]) / 0.45f, drop = in < 1 ? 420 * (1 - in) * (1 - in) : 0, age = (float)(now - ready[i]);
      dream_part(DP_LIGHT, x, 548, 0.79f, p->ok ? 1 : 0.7f);
      online_figure(p->who, p->ok ? 7 : 0, p->ok ? age : now + 0.4 * i, x, 550 - drop, p->who == 1 || p->who == 6 || p->who == 7 ? 325 : 390, 1, 1); // Globox is taller: below his sign
      dream_part(DP_O_NAME0 + 4 * i, x - 138, 566, 1, 1);
      menu_fit(online_name(&p->is, i, o), x - 122, 577, 23, 0xFFFFFF, RED_EDGE, 0, 200, 1);
      const uint16_t *sub = i == l->me ? o[OT_YOU] : port_friend_is(p->is.id) ? o[OT_FRIEND] : o[OT_NEW];
      if (i == 0) {
         static uint16_t both[40];
         int n = 0;
         for (const uint16_t *c = sub; *c && n < 18; c++) both[n++] = *c;
         both[n++] = ','; both[n++] = ' ';
         for (const uint16_t *c = o[OT_MAKER]; *c && n < 39; c++) both[n++] = *c;
         both[n] = 0;
         sub = both;
      }
      uint32_t newest = 0; // someone with an older file: the consoles would not stay the same
      for (int j = 0; j < l->count; j++) if (l->player[j].build > newest) newest = l->player[j].build;
      int older = p->build != newest;
      menu_fit(older ? o[OT_OLDER] : sub, x - 122, 609, 13, older ? 0xFFD21F : 0xFFFFFF, NO_EDGES, 0, 200, 1);
      dream_part(DP_O_BARS0 + port_net_bars(p->place), x + 98, 613, 0.95f, 1);
      float z = p->ok ? menu_spring(age) : 1;
      dream_piece(p->ok ? DP_O_READY : DP_O_NOTYET, x - 60 * z, 184 + 18 * (1 - z), z, z, 1, 1);
      menu_fit(o[p->ok ? OT_READY : OT_NOTYET], x, p->ok ? 194 : 195, p->ok ? 18 : 16, p->ok ? 0xFFFFFF : 0xFFCF9A, NO_EDGES, 0.5f, 108, 1);
      if (i == l->me && !p->ok && !l->starting) { // another character
         float a = 5 * menu_wave(now, 1);
         menu_write(menu_ascii("<"), x - 138 - a, 420, 34, 0xFFD21F, RED_EDGE, 0, 1);
         menu_write(menu_ascii(">"), x + 138 + a, 420, 34, 0xFFD21F, RED_EDGE, 1, 1);
      }
   }
   int me = l->me, ok = l->count > me && l->player[me].ok;
   Hint h[6];
   int k = 0;
   if (l->count > 1 && !ok) h[k++] = (Hint){DP_HINT_A, o[OT_READY]};
   if (l->count < l->size && !ok && port_net_new) h[k++] = (Hint){DP_HINT_L, o[OT_INVITE]};
   h[k++] = (Hint){DP_HINT_R, o[OT_WAVE]};
   if (!ok && !remote) h[k++] = (Hint){DP_HINT_PLUS, o[OT_LEVEL]};
   h[k++] = (Hint){DP_HINT_B, o[ok ? OT_NOTREADY : OT_LEAVE]};
   if (!l->starting && !l->invite) hints(h, k, 60, 682, remote);
   online_over();
   for (int i = 0; i < l->count; i++) { // waving
      const LobbyPlayer *p = &l->player[i];
      float age = online_age(p->emoteFrom), x = 178 + 308 * (float)i + (i == 3 ? -62 : 74);
      if (!p->emote || age > 2.6f) { if (p->ok) online_sparks(178 + 308 * (float)i, 380, (float)(now - ready[i])); continue; }
      float z = age < 2.3f ? menu_spring(age) : (2.6f - age) / 0.3f, y = 274 + 3 * menu_wave(now, 0.7f);
      dream_part(DP_O_BUBBLE, x, y, z, 1);
      dream_turn(DP_O_EMO0 + (p->emote - 1) % EMOTES, x, y - 7 * z, z * (0.92f + 0.08f * menu_wave(now, 0.5f)), 0.16f * menu_wave(now, 0.6f), 1);
   }
   if (l->count == 1 && !connecting && !l->invite) {
      dream_part(DP_O_WAITING, 340, 146, 1, 1);
      menu_fit(o[OT_WAIT], 640, 155, 18, 0xFFFFFF, RED_EDGE, 0.5f, 560, 1);
   }
   if (connecting) menu_fit(o[OT_SAY + SAY_CONNECTING], 640, 330 + 4 * menu_wave(now, 1.5f), 34, 0xFFFFFF, RED_EDGE, 0.5f, 700, 1);
   if (l->invite) {
      dream_piece(DP_O_DIM, 0, 0, 80, 45, 1, 0.6f);
      online_friends(o, t, 293, 122, l->spot, now);
      dream_part(DP_STRIP, 0, 640, 1, 1);
      hints((Hint[]){{DP_HINT_A, o[OT_INVITE]}, {DP_HINT_B, t[MT_BACK]}}, 2, 330, 680, remote);
   }
}

// After a level: everyone dances. The one with the most Lums stands in the middle, and ends each round of dances in the
// character's own pose
static void online_podium(const Lobby *l, const uint16_t *const *o, double now, double since, int remote)
{
   const Result *r = &port_result;
   int order[PLAYERS], n = r->players;
   for (int i = 0; i < n; i++) order[i] = i;
   for (int i = 0; i < n; i++) for (int k = i + 1; k < n; k++) if (r->lums[order[k]] > r->lums[order[i]]) { int q = order[i]; order[i] = order[k]; order[k] = q; }
   int hits = 0, bubbles = 0; // who has the most of these
   for (int i = 1; i < n; i++) { if (r->hits[i] > r->hits[hits]) hits = i; if (r->bubbles[i] > r->bubbles[bubbles]) bubbles = i; }
   float up = -120 * (1 - online_in(since, 0));
   int level = r->level >= 0 && r->level < LEVELS ? r->level : 0;
   dream_part(DP_O_WON, 330, 20 + up, 1, 1);
   menu_fit(online_two(port_text_of(kLevels[level].name), o[OT_WON]), 640, 46 + up, 34, 0xFFFFFF, RED_EDGE, 0.5f, 570, 1);
   static const float four[4] = {486, 178, 794, 1102}, three[3] = {640, 330, 950}, two[2] = {485, 795}, high[4] = {120, 84, 56, 34};
   const float *at = n > 3 ? four : n > 2 ? three : two;
   for (int j = n - 1; j >= 0; j--) {
      int i = order[j];
      float x = at[j], in = online_in(since, 0.25f * (float)(n - 1 - j)), h = high[j] * in, y = 536 - h;
      double beat = port_ax_music_time(), t = beat >= 0 && since > 0.25 * (n - 1 - j) + 0.3 ? beat : since - 0.25 * (n - 1 - j) - 0.3; // to the music
      dream_part(DP_LIGHT, x, y + 8, 0.8f, 0.8f + 0.2f * menu_wave(now, 0.967f));
      if (sDreamN < DREAM_QUADS) { // its foot is behind the card: only the top of it, as high as it is by now
         PadVertex *q = sDreamV + 6 * sDreamN;
         float cut = h + 14 + kDream[DP_O_STEP0].oy;
         dream_part(DP_O_STEP0 + 4 * i, x - 130, y, 1, 1);
         for (int k = 0; k < 6; k++) if (k == 2 || k > 3) { q[k].pos[1] = 1 - (y + h + 14) / 360; q[k].pos[3] = (kDream[DP_O_STEP0 + 4 * i].y + cut) / DREAM_H; }
      }
      // four dances, each twice for a beat of 0.75 s, twice over; the first one then takes the pose
      const double DANCE = 0.75;
      int clip, best = j == 0;
      float side = 0, look = j == 2 ? -1 : 1;
      double turn = best ? fmod(t, 20 * DANCE) : fmod(t, 16 * DANCE), local;
      if (turn < 0) { clip = 0; local = now; }
      else if (turn >= 16 * DANCE) { clip = 1; local = turn - 16 * DANCE; }
      else { int pair = (int)(turn / (2 * DANCE));
         clip = pair & 1 ? 2 + (pair / 2 + j) % 4 : 6; // together the hands up and down, then each a dance of their own
         int beat8 = (int)(turn / DANCE); // steps to the side and back, and turns around
         float step = sinf((float)(turn / (4 * DANCE)) * 6.2831853f);
         side = (best ? 26 : 16) * step;
         look = beat8 / 4 & 1 ? -1 : 1;
         local = fmod(turn, DANCE) * (58 / 60.0 / DANCE); }
      float hop = turn > 0 ? (best ? 16 : 7) * fabsf(sinf((float)(fmod(t, DANCE) / DANCE) * 6.2831853f)) : 0;
      if (clip == 1) { static double told; if (local < 0.1 && now - told > 1) { told = now; port_ax_ui(UI_PARTY); } hop = 0; online_sparks(x, y - 190, (float)local); }
      online_figure(r->who[i], clip, local, x + side, y + 6 - hop, best ? 345 : n > 3 ? 285 : 310, look, in);
      char a[12];
      snprintf(a, sizeof(a), "%d", j + 1);
      if (h > 26) menu_write(menu_ascii(a), x, y + h / 2 - (h > 50 ? 20 : 12), h > 50 ? 40 : 24, 0xFFFFFF, RED_EDGE, 0.5f, in);
      float cx = x - 145;
      const uint16_t *title = j == 0 && r->lums[i] ? o[OT_LUMS] : i == hits && r->hits[i] ? o[OT_HITS] : i == bubbles && r->bubbles[i] ? o[OT_BUBBLES] : o[OT_GOOD];
      dream_part(DP_O_CARD, cx, 536, 1, 1);
      menu_fit(online_name(&r->is[i], i, o), cx + 19, 548, 22, DARK_RED, NO_EDGES, 0, 160, 1);
      menu_fit(title, cx + 19, 586, 15, GREEN, NO_EDGES, 0, 170, 1);
      dream_part(DP_O_LUM, cx + 207, 562, 1, 1);
      snprintf(a, sizeof(a), "%d", (int)((float)r->lums[i] * menu_ease((float)since / 1.2f) + 0.5f));
      menu_write(menu_ascii(a), cx + 229, 553, 20, DARK_RED, NO_EDGES, 0, 1);
      dream_part(DP_O_HIT, cx + 207, 597, 0.9f, 1);
      snprintf(a, sizeof(a), "%d", r->hits[i]);
      menu_write(menu_ascii(a), cx + 229, 589, 16, BROWN, NO_EDGES, 0, 1);
   }
   int add = -1;
   for (int i = 0; i < n && add < 0; i++) if (i != r->me && r->is[i].id && !port_friend_is(r->is[i].id)) add = i;
   if (l->added) add = l->added - 1;
   if (add >= 0 && port_friends_state == 2) {
      float x = 38 - 300 * (1 - online_in(since, 0.8f));
      dream_part(DP_O_ADD, x, 130, 1, 1);
      dream_part(DP_O_HEADS, x + 46, 180, 0.95f, 1);
      menu_fit(online_name(&r->is[add], add, o), x + 90, 146, 19, 0xFFFFFF, RED_EDGE, 0, 146, 1);
      if (l->added) menu_fit(o[port_friend_asked == 3 ? OT_FAILED : OT_ASKED], x + 90, 180, 14, 0xFFFFFF, NO_EDGES, 0, 146, 1);
      else {
         menu_fit(o[OT_ADDAS], x + 90, 174, 14, 0xFFFFFF, NO_EDGES, 0, 146, 1);
         menu_fit(o[OT_ADDAS2], x + 90, 194, 14, 0xFFFFFF, NO_EDGES, 0, 110, 1);
         if (!remote) dream_part(DP_HINT_PLUS, x + 222, 210, 0.75f, 1);
      }
   }
   if (l->host) hints((Hint[]){{DP_HINT_A, o[OT_NEXT]}, {DP_HINT_L, o[OT_AGAIN]}, {DP_HINT_B, o[OT_TOROOM]}}, 3, 60, 682, remote);
   else hints((Hint[]){{DP_HINT_A, o[OT_TOROOM]}}, 1, 60, 682, remote);
}

static void online_invited(const uint16_t *const *o, double now, int remote) // over the menus
{
   static double from, seen;
   if (!port_invited) return;
   if (now - seen > 0.3) from = now;
   seen = now;
   float y = 24 - 170 * (1 - online_in(now - from, 0)), x = 24;
   dream_part(DP_O_INVITE, x, y, 1, 1);
   dream_part(online_face(port_invited_by.id, 1), x + 56, y + 58 + 3 * fabsf(menu_wave(now, 1.2f)), 1.2f, 1);
   menu_fit(online_two(online_name(&port_invited_by, 1, o), o[OT_INVITES]), x + 106, y + 18, 20, 0xFFD21F, NO_EDGES, 0, 320, 1);
   menu_fit(o[OT_INVITES2], x + 106, y + 48, 14, 0xFFCF9A, NO_EDGES, 0, 320, 1);
   (void)remote;
   dream_part(DP_HINT_PLUS, x + 122, y + 90, 0.8f, 1);
   float w = menu_fit_wide(o[OT_JOIN], x + 144, y + 83, 16, 110);
   dream_part(DP_HINT_MINUS, x + 172 + w, y + 90, 0.8f, 1);
   menu_fit(o[OT_NOTNOW], x + 194 + w, y + 83, 16, 0xFFFFFF, NO_EDGES, 0, 120, 1);
}

static void online_mended(double now);
static void online_build(const Lobby *l, double now)
{
   static int page = -1, spotWas;
   static double from, moved;
   int lang = port_language();
   if (lang < 0 || lang >= LANGUAGES) lang = 0;
   const uint16_t *const *o = kOnlineTexts[lang], *const *t = kMenuTexts[lang];
   int podium = l->screen == LOBBY_ROOM && l->result, v = l->screen * 2 + podium, spot = l->choice * 8 + l->spot, remote = port_pad_kind_of() == 3;
   if (v != page) { page = v; from = moved = now; }
   if (spot != spotWas) { spotWas = spot; moved = now; }
   double since = now - from;
   sOnFirst.parts = -1;
   dream_part(DP_BACK, 0, 0, 1, 1);
   for (int i = 0; i < 12; i++) { // fireflies
      float up = (float)fmod(now * (0.03 + 0.005 * (i % 5)) + i * 0.273, 1), x = 60 + (float)(i * 367 % 1160) + 26 * menu_wave(now + i, 5 + 0.4f * (float)(i % 4)), glow = sinf(up * 3.1416f) * (0.6f + 0.4f * menu_wave(now + 0.7 * i, 1.7f));
      dream_part(DP_HALO, x, 660 - 520 * up, 0.12f, 0.5f * glow);
      dream_part(DP_SPARK, x, 660 - 520 * up, 0.45f, glow);
   }
   if (podium) online_podium(l, o, now, since, remote);
   else if (l->screen == LOBBY_ROOM) online_room(l, o, t, now, since, remote);
   else if (l->screen == LOBBY_ROOMS) online_rooms(l, o, t, now, since, remote);
   else if (l->screen == LOBBY_MAKE) online_make(l, o, t, now, since, remote);
   else if (l->screen == LOBBY_CODE) online_code(l, o, t, now, since, remote);
   else if (l->screen == LOBBY_PLAYED) online_played(l, o, t, now, since, remote);
   else online_home(l, o, t, now, since, moved, remote);
   if (sOnFirst.parts < 0) online_over();
   if (l->say > SAY_CONNECTING) { // why it did not work
      dream_part(DP_O_WHY, 594, 642, 1, 1);
      menu_fit(o[OT_SAY + l->say], 894, 664, 22, 0xFFD21F, RED_EDGE, 0.5f, 560, 1);
   }
   else online_mended(now);
   online_invited(o, now, remote);
}

static void online_draw(void) // the online menu, on the TV and on the GamePad; built once a frame
{
   static uint32_t built = ~0u;
   if (port_lobby.map && port_lobby.screen == LOBBY_ROOM && !port_lobby.starting) { lobby_draw(); return; }
   if (!sMenuVerts) { port_lobby.shown = 1; return; }
   GX2Texture *d = hd_use((uint32_t)sDreamPicture * 2 + 1, sFrame), *t = hd_use((uint32_t)sMenuPicture * 2 + 1, sFrame);
   if (!t || !d) return;
   if (!sLobbyVerts && !(sLobbyVerts = MEMAllocFromDefaultHeapEx(4 * 6 * LOBBY_QUADS * sizeof(PadVertex), 256))) return;
   if (!sFigures && port_lobby.art) figures_init(port_lobby.art);
   if (built != sFrame) {
      built = sFrame;
      static uint32_t ring;
      if (!online_begin()) { port_lobby.shown = 1; return; }
      sPadV = sLobbyVerts + 6 * LOBBY_QUADS * (ring++ & 3);
      Lobby l = port_lobby;
      online_build(&l, (double)OSTicksToMicroseconds(OSGetSystemTime()) / 1e6);
      online_end();
   }
   online_submit(d, t);
   port_lobby.shown = 1;
}

// While playing: names over the players, the connection, who is waited for and who has left. And an invitation over the
// main menu of the title screen. After the game's picture, on the TV and on the GamePad.
static void online_tag(int i, const uint16_t *name, float x, float y)
{
   static float seen[PLAYERS] = {1, 1, 1, 1};
   float w = menu_wide(name, 17);
   if (w > 170) w = 170;
   w += 28;
   int p = DP_O_TAG0 + 4 * i, hides = 0;
   for (int k = 0; k < PLAYERS; k++) { // another player behind it: they can be seen through it
      const NameTag *t = &port_tag[k];
      if (k == i || !t->on) continue;
      float tall = t->foot - t->y, half = tall * 0.35f + 6, room = hides ? 0 : seen[i] < 0.99f ? 10 : 0; // a little more room to get back, or it would flicker
      if (x + w / 2 + 6 + room > t->x - half && x - w / 2 - 6 - room < t->x + half && y + 20 + room > t->y + tall * 0.1f && y - 18 - room < t->foot) hides = 1;
   }
   float to = hides ? 0.3f : 1;
   seen[i] += (to - seen[i]) * 0.18f;
   const float a = seen[i];
   const float full = kDream[p].w, end = 40;
   dream_part(DP_O_POINT0 + 4 * i, x, y + 13, 1, a);
   float left = x - w / 2 - 4;
   int first = 6 * sDreamN;
   dream_slice(p, 0, end, left, y - 16, end, 1);
   if (w + 12 > 2 * end) dream_slice(p, end, full - end, left + end, y - 16, w + 12 - 2 * end, 1);
   dream_slice(p, full - end, full, left + (w + 12 > 2 * end ? w + 12 - end : end), y - 16, end, 1);
   for (PadVertex *q = sDreamV + first; q < sDreamV + 6 * sDreamN; q++) q->col[3] = a;
   menu_fit(name, x, y - 9, 17, 0xFFFFFF, RED_EDGE, 0.5f, 170, a);
}
// The consoles were not the same any more: what they do about it (sync.c, mend)
static const uint16_t *const kMendTexts[LANGUAGES][2] = {
   {u"Getting back in step...", u"The consoles were out of step. Start the level again."},
   {u"Resynchronisation...", u"Les consoles étaient désynchronisées. Relancez le niveau."},
   {u"Wird wieder angeglichen...", u"Die Konsolen liefen auseinander. Startet das Level neu."},
   {u"Volviendo a sincronizar...", u"Las consolas se desincronizaron. Empezad el nivel de nuevo."},
   {u"Di nuovo in sincronia...", u"Le console non erano più in sincronia. Riavviate il livello."},
   {u"Even gelijkzetten...", u"De consoles liepen uit elkaar. Start het level opnieuw."}};
static void online_mended(double now) // in the room
{
   static double from;
   if (!port_mend_left || port_lobby.result) { from = now; return; }
   if (now - from > 8) { port_mend_left = 0; return; }
   int l = port_language();
   dream_part(DP_O_WHY, 594, 642, 1, 1);
   menu_fit(kMendTexts[l >= 0 && l < LANGUAGES ? l : 0][1], 894, 664, 22, 0xFFD21F, RED_EDGE, 0.5f, 560, 1);
}
static void online_game(double now)
{
   static int left, wait;
   static double leftFrom, waitFrom;
   int lang = port_language(), me = port_net_me, n = port_net_players, remote = port_pad_kind_of() == 3;
   if (lang < 0 || lang >= LANGUAGES) lang = 0;
   const uint16_t *const *o = kOnlineTexts[lang];
   int f = port_sync_frame(), gone = 0, worst = 3;
   for (int i = 0; i < n && f >= 0; i++) {
      if (!port_net_there(i, (uint32_t)f)) { gone |= 1 << i; continue; }
      if (port_tag[i].on && port_net_names) {
         float x = port_tag[i].x, y = port_tag[i].y;
         if (x > -40 && x < 1320 && y > -80 && y < 760) online_tag(i, online_name(&port_net_person[i], i, o), x < 100 ? 100 : x > 1180 ? 1180 : x, y < 30 ? 30 : y > 690 ? 690 : y);
      }
      if (i != me && port_net_bars(i) < worst) worst = port_net_bars(i);
   }
   online_over();
   if (f >= 0 && port_net_state == NET_PLAYING) dream_part(DP_O_BARS0 + worst, 1218, 58, 1.3f, 0.9f);
   static double mendFrom;
   static int mends;
   if (port_mend && port_mend != mends) mendFrom = now;
   mends = port_mend;
   if (port_mend) {
      float y = 26 - 130 * (1 - online_in(now - mendFrom, 0));
      online_wide(DP_O_NAME0, 368, y, 546, 1);
      menu_fit(kMendTexts[lang][0], 640, y + 22, 23, 0xFFFFFF, RED_EDGE, 0.5f, 480, 1);
   }
   int waiting = port_net_waiting;
   if (waiting && waiting != wait) waitFrom = now - port_net_waited / 1000.0;
   wait = waiting;
   if (waiting) {
      int who = 0;
      while (who < 3 && !(waiting >> who & 1)) who++;
      float in = online_in(now - waitFrom, 0.7f), y = 190 + 40 * (1 - in), part = 1 - (float)(now - waitFrom) / 20;
      dream_piece(DP_O_DIM, 0, 0, 80, 45, 1, 0.62f * in);
      dream_part(DP_O_WAIT, 290, y, 1, in);
      dream_part(DP_FACE0 + port_character_like(port_result.who[who]), 640, y + 72, 1.45f, 0.45f * in);
      dream_part(DP_O_BARS0, 690, y + 108, 1.4f, in);
      menu_fit(online_two(online_name(&port_net_person[who], who, o), o[OT_AWAY]), 640, y + 146, 34, DARK_RED, NO_EDGES, 0.5f, 640, in);
      menu_fit(o[OT_AWAY2], 640, y + 200, 18, BROWN, NO_EDGES, 0.5f, 640, in);
      menu_bar(440, y + 238, 400, 26, part < 0 ? 0 : part);
      if (port_net_waited > 3000) {
         static const uint16_t *const hold[LANGUAGES] = {u"Hold the button", u"Maintiens le bouton", u"Taste gedrückt halten", u"Mantén pulsado el botón", u"Tieni premuto il pulsante", u"Houd de knop ingedrukt"};
         int la = port_language();
         menu_fit(hold[la >= 0 && la < LANGUAGES ? la : 0], 640, 632, 16, 0xFFCF9A, RED_EDGE, 0.5f, 500, 1);
         if (port_net_holding) menu_bar(540, 660, 200, 16, port_net_holding >= 900 ? 1 : (float)port_net_holding / 900);
      }
      if (port_net_waited > 3000) hints((Hint[]){{DP_HINT_A, online_two(o[OT_ALONE], online_name(&port_net_person[who], who, o))}, {DP_HINT_B, o[OT_LEAVE]}}, 2, 400, 590, remote);
   }
   for (int i = 0; i < n; i++) if ((gone & ~left) >> i & 1) leftFrom = now;
   left = gone;
   if (gone && now - leftFrom < 6) {
      int who = 0;
      for (int i = 0; i < n; i++) if (gone >> i & 1) who = i;
      float y = 26 - 130 * (now - leftFrom > 5.6 ? menu_ease((float)(now - leftFrom - 5.6) / 0.4f) : 1 - online_in(now - leftFrom, 0));
      online_wide(DP_O_NAME0 + 4 * who, 368, y, 546, 1);
      menu_fit(online_two(online_name(&port_net_person[who], who, o), o[OT_LEFT]), 640, y + 22, 23, 0xFFFFFF, RED_EDGE, 0.5f, 480, 1);
   }
}
static void online_game_draw(void)
{
   static uint32_t built = ~0u;
   int game = port_net && port_sync && !port_lobby.screen, asked = port_invited && port_mainmenu.screen && !port_lobby.screen;
   if ((!game && !asked) || !sMenuVerts) return;
   GX2Texture *d = hd_use((uint32_t)sDreamPicture * 2 + 1, sFrame), *t = hd_use((uint32_t)sMenuPicture * 2 + 1, sFrame);
   if (!t || !d) return;
   if (built != sFrame) {
      built = sFrame;
      if (!online_begin()) return;
      double now = (double)OSTicksToMicroseconds(OSGetSystemTime()) / 1e6;
      int l = port_language();
      if (game) online_game(now); else { online_over(); online_invited(kOnlineTexts[l >= 0 && l < LANGUAGES ? l : 0], now, 0); }
      online_end();
   }
   online_submit(d, t);
}
