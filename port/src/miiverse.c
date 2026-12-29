// Rayman Origins Wii U port - Miiverse: the community of the game on Protaverse (Protarium's server).
//
// The player is known there by the account on the console: nn::act gives a token for Miiverse, which is only ever sent to
// api.protarium.online, over https, checked against the certificates in miiverse_ca.h. It is not kept and never logged. All
// of it is on a thread of its own, that starts when the page is opened the first time. Nothing is posted unless the player
// says so on the screen that shows the message.
//
// "miitest" in port.cfg: a server on this PC, without an account (runs/miiserver.py). "miicemu": Cemu has no token to give.
#include <coreinit/cache.h>
#include <coreinit/dynload.h>
#include <coreinit/mcp.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <coreinit/title.h>
#include <coreinit/userconfig.h>
#include <gx2/mem.h>
#include <gx2/registers.h>
#include <gx2/surface.h>
#include <gx2/texture.h>
#include <nsysnet/nssl.h>
#include <whb/log.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "miiverse.h"
#include "miiverse_ca.h"
#include "miiverse_jpeg.h"
#include "port.h"

#define SERVER "https://api.protarium.online"
#define TEST_SERVER "http://127.0.0.1:4480"
#define COMMUNITY "161"
#define CLIENT "87cd32617f1985439ea608c2746e4610" // Miiverse, for the account server
// What Aroma makes of "wiiu/apps/rayman-origins.wuhb" (each letter: 37 times what there was, plus the letter); it belongs to the
// community. With the program under another name or in a folder of its own, this stays the number for Miiverse.
#define TITLE_ID 0x0005000F2D418908ull

Miiverse port_mv;

enum { OPT_URL = 10002, OPT_TIMEOUT = 13, OPT_USERAGENT = 10018, OPT_CONNECTTIMEOUT = 78, OPT_WRITE = 20011, OPT_WRITEDATA = 10001, OPT_POST = 47,
       OPT_POSTFIELDS = 10015, OPT_POSTSIZE = 60, OPT_HTTPHEADER = 10023, OPT_NOSIGNAL = 99, OPT_FOLLOW = 52, OPT_NSSL_CONTEXT = 210, OPT_NSSL_VERIFY = 211,
       INFO_STATUS = 0x200002 };
#define VERIFY 3 // the certificate and the name in it; not its dates, as the console's clock can be wrong

static struct {
   int (*global_init)(long);
   void *(*init)(void);
   int (*setopt)(void *, int, ...), (*perform)(void *), (*getinfo)(void *, int, ...);
   void (*cleanup)(void *);
} sCurl;
static int (*sCompress)(uint8_t *, uint32_t *, const uint8_t *, uint32_t);
static int (*sUncompress)(uint8_t *, uint32_t *, const uint8_t *, uint32_t);

static OSThread sThread __attribute__((aligned(16)));
static uint8_t sStack[0x18000] __attribute__((aligned(16)));
static volatile int sRunning, sWantList, sWantPost;
static char sYeah[40];              // the post to give one to
static volatile int sWantYeah;
static char sSelf[16];              // the player's number on the network, as in "pid" of a post
static char sToken[1100], sParam[400];
static OSTime sTokenAt;
static int sSsl = -1, sTest;

typedef struct { char *p; uint32_t n, max; } Answer;
#define ANSWER_MOST (4u << 20)

// ---------------------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------------------
static const char kAbc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static uint32_t to64(const uint8_t *in, uint32_t n, char *out) // 4 letters for every 3 bytes, and a 0
{
   char *o = out;
   for (uint32_t i = 0; i < n; i += 3) {
      uint32_t left = n - i, v = (uint32_t)in[i] << 16 | (left > 1 ? in[i + 1] : 0) << 8 | (left > 2 ? in[i + 2] : 0);
      *o++ = kAbc[v >> 18]; *o++ = kAbc[v >> 12 & 63]; *o++ = left > 1 ? kAbc[v >> 6 & 63] : '='; *o++ = left > 2 ? kAbc[v & 63] : '=';
   }
   *o = 0;
   return (uint32_t)(o - out);
}
static uint32_t from64(const char *in, uint32_t n, uint8_t *out)
{
   uint32_t v = 0, have = 0, o = 0;
   for (uint32_t i = 0; i < n && in[i] != '='; i++) {
      char c = in[i];
      int d = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
      if (d < 0) continue; // the end of a line
      v = v << 6 | (uint32_t)d;
      if ((have += 6) >= 8) { have -= 8; out[o++] = (uint8_t)(v >> have); }
   }
   return o;
}

// What is between <tag> and </tag>, from `at` to `end`; NULL: not there
static const char *between(const char *at, const char *end, const char *tag, uint32_t *n)
{
   char open[40], shut[40];
   uint32_t a = (uint32_t)snprintf(open, sizeof(open), "<%s>", tag), b = (uint32_t)snprintf(shut, sizeof(shut), "</%s>", tag);
   for (const char *p = at; p + a <= end; p++) {
      if (!(p = memchr(p, '<', (size_t)(end - p))) || p + a > end) return NULL;
      if (memcmp(p, open, a)) continue;
      p += a;
      for (const char *q = p; q + b <= end; q++) {
         if (!(q = memchr(q, '<', (size_t)(end - q))) || q + b > end) return NULL;
         if (!memcmp(q, shut, b)) { *n = (uint32_t)(q - p); return p; }
      }
      return NULL;
   }
   return NULL;
}
static int number(const char *at, const char *end, const char *tag)
{
   uint32_t n;
   const char *p = between(at, end, tag, &n);
   int v = 0;
   for (uint32_t i = 0; p && i < n && i < 9 && p[i] >= '0' && p[i] <= '9'; i++) v = v * 10 + p[i] - '0';
   return v;
}
static void plain(const char *p, uint32_t n, char *out, uint32_t size) // an address or a number; no signs that do not belong there
{
   uint32_t o = 0;
   for (uint32_t i = 0; p && i < n && o + 1 < size; i++) {
      if (n - i >= 5 && !memcmp(p + i, "&amp;", 5)) { out[o++] = '&'; i += 4; continue; }
      if (p[i] > ' ' && p[i] < 127 && p[i] != '"' && p[i] != '<' && p[i] != '>') out[o++] = p[i];
   }
   out[o] = 0;
}
static void words(const char *p, uint32_t n, uint16_t *out, uint32_t size) // UTF-8 with &lt; and such; a new line is a space
{
   uint32_t o = 0;
   if (p && n > 12 && !memcmp(p, "<![CDATA[", 9)) { p += 9; n -= 12; }
   for (uint32_t i = 0; p && i < n && o + 1 < size;) {
      uint32_t c = (uint8_t)p[i++];
      if (c == '&') {
         static const struct { const char *t; char c; } known[] = {{"amp;", '&'}, {"lt;", '<'}, {"gt;", '>'}, {"quot;", '"'}, {"apos;", '\''}};
         int found = 0;
         for (int k = 0; k < 5 && !found; k++) { uint32_t l = strlen(known[k].t); if (n - i >= l && !memcmp(p + i, known[k].t, l)) { c = (uint8_t)known[k].c; i += l; found = 1; } }
         if (!found && i < n && p[i] == '#') {
            uint32_t v = 0, j = i + 1, hex = j < n && (p[j] == 'x' || p[j] == 'X');
            for (j += hex; j < n && p[j] != ';' && j < i + 9; j++) { int d = p[j] <= '9' ? p[j] - '0' : (p[j] | 32) - 'a' + 10; if (d < 0 || d > 15) break; v = v * (hex ? 16 : 10) + (uint32_t)d; }
            if (j < n && p[j] == ';') { c = v; i = j + 1; }
         }
      } else if (c >= 0xC0) {
         int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
         c &= 0x3Fu >> more;
         while (more-- && i < n && ((uint8_t)p[i] & 0xC0) == 0x80) c = c << 6 | ((uint8_t)p[i++] & 0x3F);
      } else if (c >= 0x80) continue;
      if (c < ' ') { if (o && out[o - 1] != ' ') out[o++] = ' '; continue; }
      if (c == 0x2019 || c == 0x2018) c = '\'';
      if (c == 0x201C || c == 0x201D) c = '"';
      if (c == 0x2013 || c == 0x2014) c = '-';
      if (c == 0x2026) { for (int k = 0; k < 2 && o + 2 < size; k++) out[o++] = '.'; c = '.'; }
      out[o++] = c < 0x10000 ? (uint16_t)c : '?';
   }
   out[o] = 0;
}
static uint32_t utf8(const uint16_t *t, char *out)
{
   char *o = out;
   for (; *t; t++) {
      uint32_t c = *t;
      if (c >= 0xD800 && c < 0xDC00 && t[1] >= 0xDC00 && t[1] < 0xE000) c = 0x10000 + ((c & 0x3FF) << 10) + (*++t & 0x3FF);
      if (c < 0x80) *o++ = (char)c;
      else if (c < 0x800) { *o++ = (char)(0xC0 | c >> 6); *o++ = (char)(0x80 | (c & 63)); }
      else if (c < 0x10000) { *o++ = (char)(0xE0 | c >> 12); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
      else { *o++ = (char)(0xF0 | c >> 18); *o++ = (char)(0x80 | (c >> 12 & 63)); *o++ = (char)(0x80 | (c >> 6 & 63)); *o++ = (char)(0x80 | (c & 63)); }
   }
   *o = 0;
   return (uint32_t)(o - out);
}

// ---------------------------------------------------------------------------------------
// The connection
// ---------------------------------------------------------------------------------------
static uint32_t setting(const char *name, uint32_t otherwise)
{
   uint32_t v __attribute__((aligned(64))) = 0;
   UCSysConfig c __attribute__((aligned(64)));
   int h = UCOpen();
   if (h < 0) return otherwise;
   memset(&c, 0, sizeof(c));
   snprintf(c.name, sizeof(c.name), "%s", name);
   c.access = 0x777;
   c.dataType = UC_DATATYPE_UNSIGNED_INT;
   c.dataSize = 4;
   c.data = &v;
   int r = UCReadSysConfig(h, 1, &c);
   UCClose(h);
   return r == 0 ? v : otherwise;
}

static int connect_init(void)
{
   static int done;
   if (done) return done > 0;
   done = -1;
   sTest = port_cfg("miitest");
   OSDynLoad_Module curl, zlib;
   int e = OSDynLoad_Acquire("nlibcurl.rpl", &curl);
   if (e) { WHBLogPrintf("[miiverse] no nlibcurl: %08X", (unsigned)e); return 0; }
   static const struct { const char *name; void **to; } need[] = {
      {"curl_global_init", (void **)&sCurl.global_init}, {"curl_easy_init", (void **)&sCurl.init}, {"curl_easy_setopt", (void **)&sCurl.setopt},
      {"curl_easy_perform", (void **)&sCurl.perform}, {"curl_easy_getinfo", (void **)&sCurl.getinfo}, {"curl_easy_cleanup", (void **)&sCurl.cleanup}};
   for (unsigned i = 0; i < sizeof(need) / sizeof(need[0]); i++)
      if (OSDynLoad_FindExport(curl, OS_DYNLOAD_EXPORT_FUNC, need[i].name, need[i].to)) { WHBLogPrintf("[miiverse] nlibcurl has no %s", need[i].name); return 0; }
   if (OSDynLoad_Acquire("zlib125.rpl", &zlib) || OSDynLoad_FindExport(zlib, OS_DYNLOAD_EXPORT_FUNC, "uncompress", (void **)&sUncompress)) { sUncompress = NULL; WHBLogPrintf("[miiverse] no zlib125: no drawings"); }
   else if (OSDynLoad_FindExport(zlib, OS_DYNLOAD_EXPORT_FUNC, "compress", (void **)&sCompress)) sCompress = NULL;
   NSSLInit();
   sCurl.global_init(0);
   if (!sTest) {
      sSsl = NSSLCreateContext(0);
      if (sSsl < 0) { WHBLogPrintf("[miiverse] NSSLCreateContext: %d", sSsl); return 0; }
      static uint8_t cert[2][2048] __attribute__((aligned(64)));
      memcpy(cert[0], kRootX1, sizeof(kRootX1));
      memcpy(cert[1], kRootYR, sizeof(kRootYR));
      int a = NSSLAddServerPKIExternal(sSsl, cert[0], sizeof(kRootX1), 0), b = NSSLAddServerPKIExternal(sSsl, cert[1], sizeof(kRootYR), 0);
      WHBLogPrintf("[miiverse] certificates: %d %d", a, b);
   }
   return done = 1;
}

static int account_init(void) // the token; 0: there, else what to tell the player
{
   if (sToken[0] && OSGetSystemTime() - sTokenAt < (OSTime)OSSecondsToTicks(20 * 3600)) return 0;
   uint32_t region = 4;
   MCPSysProdSettings prod __attribute__((aligned(64)));
   int mcp = MCP_Open();
   if (mcp >= 0) { if (MCP_GetSysProdSettings(mcp, &prod) == 0 && prod.game_region) region = (uint32_t)prod.game_region; MCP_Close(mcp); }
   uint32_t country = setting("cafe.cntry_reg", 0), language = setting("cafe.language", 1);
   char p[200];
   int n = snprintf(p, sizeof(p), "\\platform_id\\1\\title_id\\%llu\\region_id\\%u\\country_id\\%u\\language_id\\%u\\", (unsigned long long)TITLE_ID,
                    (unsigned)region, (unsigned)country, (unsigned)language);
   strcpy(sParam, "x-nintendo-parampack: ");
   to64((uint8_t *)p, (uint32_t)n, sParam + strlen(sParam));
   WHBLogPrintf("[miiverse] title id sent %016llX, of this process %016llX; region %u, country %u, language %u", (unsigned long long)TITLE_ID,
                (unsigned long long)OSGetTitleID(), (unsigned)region, (unsigned)country, (unsigned)language);
   strcpy(sToken, "x-nintendo-servicetoken: ");
   char *to = sToken + strlen(sToken);
   if (sTest) { strcpy(sSelf, "1234567890"); strcpy(to, "test"); sTokenAt = OSGetSystemTime(); return 0; }
   OSDynLoad_Module act;
   uint32_t (*init)(void), (*token)(char *, const char *);
   int (*online)(void);
   if (OSDynLoad_Acquire("nn_act.rpl", &act) || OSDynLoad_FindExport(act, OS_DYNLOAD_EXPORT_FUNC, "Initialize__Q2_2nn3actFv", (void **)&init) ||
       OSDynLoad_FindExport(act, OS_DYNLOAD_EXPORT_FUNC, "IsNetworkAccount__Q2_2nn3actFv", (void **)&online) ||
       OSDynLoad_FindExport(act, OS_DYNLOAD_EXPORT_FUNC, "AcquireIndependentServiceToken__Q2_2nn3actFPcPCc", (void **)&token)) {
      WHBLogPrintf("[miiverse] no nn_act");
      sToken[0] = 0;
      return MV_NO_ACCOUNT;
   }
   static int began;
   if (!began) { began = 1; WHBLogPrintf("[miiverse] nn::act::Initialize: %08X", (unsigned)init()); }
   static char got[1024] __attribute__((aligned(64)));
   memset(got, 0, sizeof(got));
   int is = online() & 0xFF;
   uint32_t (*self)(void);
   if (is && !OSDynLoad_FindExport(act, OS_DYNLOAD_EXPORT_FUNC, "GetPrincipalId__Q2_2nn3actFv", (void **)&self)) { uint32_t pid = self(); if (pid) snprintf(sSelf, sizeof(sSelf), "%u", (unsigned)pid); }
   uint32_t r = is ? token(got, CLIENT) : 0;
   WHBLogPrintf("[miiverse] account %d, token: %08X, %u letters", is, (unsigned)r, (unsigned)strnlen(got, sizeof(got)));
   got[sizeof(got) - 1] = 0;
   if (!is || (r & 0x80000000u) || !got[0]) { sToken[0] = 0; return MV_NO_ACCOUNT; }
   snprintf(to, sizeof(sToken) - (size_t)(to - sToken), "%s", got);
   memset(got, 0, sizeof(got));
   sTokenAt = OSGetSystemTime();
   return 0;
}

static size_t on_body(void *data, size_t size, size_t count, void *user)
{
   Answer *a = user;
   uint32_t n = (uint32_t)(size * count);
   if (port_closing || a->n + n + 1 > ANSWER_MOST) return 0;
   if (a->n + n + 1 > a->max) {
      uint32_t max = a->max ? a->max : 32768;
      while (max < a->n + n + 1) max *= 2;
      char *p = realloc(a->p, max);
      if (!p) return 0;
      a->p = p;
      a->max = max;
   }
   memcpy(a->p + a->n, data, n);
   a->n += n;
   a->p[a->n] = 0;
   return n;
}

// The status of the answer, or below 0: no connection. post NULL: only asks. account: with the token.
static int ask(const char *url, const char *type, const uint8_t *post, uint32_t size, int account, Answer *a)
{
   memset(a, 0, sizeof(*a));
   void *c = sCurl.init();
   if (!c) return -1;
   struct List { const char *text; struct List *next; } line[4]; // curl_slist, made here: Cemu's curl_slist_append crashes
   int lines = 0;
   if (account) { line[lines++].text = sToken; line[lines++].text = sParam; }
   if (type) line[lines++].text = type;
   if (post) line[lines++].text = "Expect:";
   for (int i = 0; i < lines; i++) line[i].next = i + 1 < lines ? &line[i + 1] : NULL;
   sCurl.setopt(c, OPT_URL, url);
   sCurl.setopt(c, OPT_USERAGENT, "Wii-U-Edition");
   sCurl.setopt(c, OPT_NOSIGNAL, 1);
   sCurl.setopt(c, OPT_FOLLOW, 0); // the token goes nowhere else
   sCurl.setopt(c, OPT_CONNECTTIMEOUT, 10);
   sCurl.setopt(c, OPT_TIMEOUT, 40);
   sCurl.setopt(c, OPT_WRITE, on_body);
   sCurl.setopt(c, OPT_WRITEDATA, a);
   if (lines) sCurl.setopt(c, OPT_HTTPHEADER, line);
   if (post) { sCurl.setopt(c, OPT_POST, 1); sCurl.setopt(c, OPT_POSTFIELDS, post); sCurl.setopt(c, OPT_POSTSIZE, (int)size); }
   if (sSsl >= 0) { sCurl.setopt(c, OPT_NSSL_CONTEXT, sSsl); sCurl.setopt(c, OPT_NSSL_VERIFY, VERIFY); }
   int r = sCurl.perform(c);
   long status = 0;
   sCurl.getinfo(c, INFO_STATUS, &status);
   sCurl.cleanup(c);
   WHBLogPrintf("[miiverse] %s %s: curl %d, status %d, %u bytes", post ? "to" : "from", strncmp(url, "http", 4) ? url : strchr(url + 8, '/') ? strchr(url + 8, '/') : url, r, (int)status, (unsigned)a->n);
   if (r) { free(a->p); memset(a, 0, sizeof(*a)); return -r; }
   if (status != 200 && a->n) WHBLogPrintf("[miiverse] it says: %.120s", a->p);
   return (int)status;
}
static int meaning(int status, const Answer *a) // MV_*
{
   port_mv.code = status;
   if (status < 0) return MV_NO_NET;
   if (status == 401) { sToken[0] = 0; return MV_NOT_SET_UP; }
   if (status == 429) return MV_TOO_MANY;
   if (status != 200) return MV_FAILED;
   int e = a->p ? number(a->p, a->p + a->n, "has_error") : 0;
   return e ? MV_FAILED : MV_OK;
}

// ---------------------------------------------------------------------------------------
// The posts
// ---------------------------------------------------------------------------------------
static MvFeed sFeed[2];
static Answer sKeep; // of the feed that is shown: the drawings are in it

static void list_read(void)
{
   int e = account_init();
   if (e) { port_mv.state = e; return; }
   Answer a;
   char url[200];
   snprintf(url, sizeof(url), "%s/v1/communities/" COMMUNITY "/posts?with_mii=1&limit=%d&language_id=254&allow_spoiler=0", sTest ? TEST_SERVER : SERVER, MV_POSTS);
   e = meaning(ask(url, NULL, NULL, 0, 1, &a), &a);
   if (e != MV_OK) { free(a.p); port_mv.state = e; return; }
   MvFeed *f = port_mv.feed == &sFeed[0] ? &sFeed[1] : &sFeed[0];
   memset(f, 0, sizeof(*f));
   const char *at = a.p, *end = a.p + a.n, *p;
   uint32_t n;
   while (at && f->count < MV_POSTS && (p = between(at, end, "post", &n))) {
      const char *q = p + n, *v;
      uint32_t m;
      MvPost *o = &f->post[f->count];
      at = q;
      if (!(v = between(p, q, "id", &m))) continue;
      plain(v, m, o->id, sizeof(o->id));
      if (!o->id[0] || strpbrk(o->id, "/?&#%\\")) continue;
      if ((v = between(p, q, "body", &m))) words(v, m, o->body, sizeof(o->body) / 2);
      if ((v = between(p, q, "screen_name", &m))) words(v, m, o->name, sizeof(o->name) / 2);
      o->yeahs = number(p, q, "empathy_count");
      o->yeah = number(p, q, "empathy_added") > 0;
      o->replies = number(p, q, "reply_count");
      char by[16] = "";
      if ((v = between(p, q, "pid", &m))) plain(v, m, by, sizeof(by));
      o->own = by[0] && !strcmp(by, sSelf);
      const char *w;
      uint32_t k;
      if ((v = between(p, q, "painting", &m)) && (w = between(v, v + m, "content", &k)) && k > 16) { o->picture = 1; o->at = (int)(w - a.p); o->size = (int)k; }
      if ((v = between(p, q, "screenshot", &m)) && (w = between(v, v + m, "url", &k))) { plain(w, k, o->shot, sizeof(o->shot)); if (o->shot[0]) o->picture = 2; }
      f->count++;
   }
   WHBLogPrintf("[miiverse] %d posts", f->count);
   free(sKeep.p);
   sKeep = a;
   __sync_synchronize();
   port_mv.feed = f;
   port_mv.state = MV_OK;
}

// ---------------------------------------------------------------------------------------
// Their pictures: the last few, each with a texture of its own
// ---------------------------------------------------------------------------------------
#define PICTURES 5
#define PICTURE_MOST 480
static struct { char id[40]; volatile int state; volatile uint32_t used; GX2Texture tex; } sPicture[PICTURES]; // state: 1 there, -1 cannot be shown
static MvPost sWantPicture;
static volatile int sPictureAsked;
static volatile uint32_t sFrameNow;

static uint8_t *drawing(const MvPost *p, int *w, int *h) // base64, zlib, and then TGA or BMP
{
   if (!sUncompress || !sKeep.p || (uint32_t)(p->at + p->size) > sKeep.n) return NULL;
   uint8_t *packed = malloc((size_t)p->size), *raw = NULL, *out = NULL;
   uint32_t size = 1u << 20, n = packed ? from64(sKeep.p + p->at, (uint32_t)p->size, packed) : 0;
   if (n) raw = malloc(size);
   if (raw && sUncompress(raw, &size, packed, n) == 0 && size > 54) {
      int bits, top, bmp = raw[0] == 'B' && raw[1] == 'M';
      uint32_t from, line, colours = 0;
      if (bmp) {
         *w = raw[18] | raw[19] << 8; *h = raw[22] | raw[23] << 8; bits = raw[28]; top = 0;
         from = (uint32_t)(raw[10] | raw[11] << 8); line = ((uint32_t)(*w * bits + 31) / 32) * 4; colours = 14u + raw[14];
      } else { *w = raw[12] | raw[13] << 8; *h = raw[14] | raw[15] << 8; bits = raw[16]; top = raw[17] & 0x20; from = 18u + raw[0]; line = (uint32_t)(*w * bits / 8); if (raw[2] != 2) bits = 0; }
      if ((bits == 32 || bits == 24 || (bmp && bits == 1)) && *w > 0 && *h > 0 && *w <= PICTURE_MOST && *h <= 320 && (uint64_t)from + (uint64_t)line * (uint32_t)*h <= size && (bits != 1 || colours + 8 <= size) &&
          (out = malloc((size_t)(4 * *w * *h)))) {
         for (int y = 0; y < *h; y++) for (int x = 0; x < *w; x++) {
            const uint8_t *s = raw + from + line * (uint32_t)(top ? y : *h - 1 - y);
            s = bits == 1 ? raw + colours + 4 * (s[x >> 3] >> (7 - (x & 7)) & 1) : s + x * bits / 8;
            uint8_t *t = out + 4 * (y * *w + x);
            t[0] = s[2]; t[1] = s[1]; t[2] = s[0]; t[3] = 255;
         }
      }
   }
   free(raw);
   free(packed);
   return out;
}

static void picture_read(void)
{
   MvPost p = sWantPicture;
   int k = 0, w = 0, h = 0;
   for (int i = 1; i < PICTURES; i++) if (sPicture[i].used < sPicture[k].used) k = i;
   while (sFrameNow - sPicture[k].used < 8 && sPicture[k].used && !port_closing) OSSleepTicks(OSMillisecondsToTicks(20)); // the GPU may still have it
   uint8_t *px = NULL;
   sPicture[k].state = 0;
   __sync_synchronize();
   if (p.picture == 1) px = drawing(&p, &w, &h);
   else {
      // only from Protarium itself, and without the token
      static const char home[] = ".protarium.online/";
      const char *slash = !strncmp(p.shot, "https://", 8) ? strchr(p.shot + 8, '/') : NULL;
      int ok = sTest || (slash && slash - p.shot > 8 + (int)sizeof(home) - 2 && !memcmp(slash - (sizeof(home) - 2), home, sizeof(home) - 1) && !memchr(p.shot + 8, '@', (size_t)(slash - p.shot - 8)));
      if (!ok) WHBLogPrintf("[miiverse] a picture from elsewhere is not read: %.90s", p.shot);
      Answer a = {0};
      if (ok && ask(p.shot, NULL, NULL, 0, 0, &a) == 200) px = jpeg_read((uint8_t *)a.p, (int)a.n, PICTURE_MOST, &w, &h);
      free(a.p);
   }
   GX2Texture *t = &sPicture[k].tex;
   void *old = t->surface.image;
   memset(t, 0, sizeof(*t));
   if (old) MEMFreeToDefaultHeap(old);
   if (px) {
      t->surface.dim = GX2_SURFACE_DIM_TEXTURE_2D;
      t->surface.use = GX2_SURFACE_USE_TEXTURE;
      t->surface.width = (uint32_t)w; t->surface.height = (uint32_t)h; t->surface.depth = t->surface.mipLevels = 1;
      t->surface.format = GX2_SURFACE_FORMAT_UNORM_R8_G8_B8_A8;
      t->surface.tileMode = GX2_TILE_MODE_LINEAR_ALIGNED;
      t->viewNumMips = t->viewNumSlices = 1;
      t->compMap = 0x00010203;
      GX2CalcSurfaceSizeAndAlignment(&t->surface);
      GX2InitTextureRegs(t);
      uint8_t *m = MEMAllocFromDefaultHeapEx(t->surface.imageSize, (int)t->surface.alignment);
      if (m) for (int y = 0; y < h; y++) memcpy(m + 4 * t->surface.pitch * (uint32_t)y, px + 4 * w * y, (size_t)(4 * w));
      if (m) DCFlushRange(m, t->surface.imageSize);
      t->surface.image = m;
      free(px);
   }
   memcpy(sPicture[k].id, p.id, sizeof(p.id));
   sPicture[k].used = sFrameNow;
   WHBLogPrintf("[miiverse] picture of a post: %dx%d%s", w, h, t->surface.image ? "" : ", cannot be shown");
   __sync_synchronize();
   sPicture[k].state = t->surface.image ? 2 : -1; // 2: new, the renderer tells the GPU (only it may: from another thread, with the HOME Menu open, that crashed)
}

GX2Texture *port_mv_picture(const MvPost *p, uint32_t frame)
{
   sFrameNow = frame;
   if (!p || !p->picture) return NULL;
   for (int i = 0; i < PICTURES; i++) if (sPicture[i].state && !strcmp(sPicture[i].id, p->id)) {
      sPicture[i].used = frame;
      if (sPicture[i].state == 2) { GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, sPicture[i].tex.surface.image, sPicture[i].tex.surface.imageSize); sPicture[i].state = 1; }
      return sPicture[i].state > 0 ? &sPicture[i].tex : NULL; }
   if (!sPictureAsked && port_mv.state != MV_BUSY) { sWantPicture = *p; __sync_synchronize(); sPictureAsked = 1; }
   return NULL;
}
int port_mv_failed(const MvPost *p)
{
   for (int i = 0; i < PICTURES; i++) if (sPicture[i].state < 0 && !strcmp(sPicture[i].id, p->id)) return 1;
   return 0;
}

// ---------------------------------------------------------------------------------------
// Posting
// ---------------------------------------------------------------------------------------
uint8_t port_ink[INK_H][INK_W];
volatile uint32_t port_ink_turn;
volatile int port_ink_tool = TOOL_PEN, port_ink_under, port_ink_said;
#define STEPS 10
static uint8_t sInkWas[STEPS][INK_H][INK_W]; // before each of the last lines
static int sInkSteps;
int port_ink_any(void)
{
   for (int i = 0; i < INK_W * INK_H; i++) if (port_ink[0][i]) return 1;
   return 0;
}
static void ink_keep(void)
{
   if (sInkSteps == STEPS) memmove(sInkWas[0], sInkWas[1], sizeof(sInkWas[0]) * (size_t)--sInkSteps);
   memcpy(sInkWas[sInkSteps++], port_ink, sizeof(port_ink));
}
static void ink_line(float x0, float y0, float x1, float y1) // round, as thick as the pen
{
   static const float thick[] = {0.6f, 1.6f, 3.6f, 6.5f};
   float r = thick[port_ink_tool & 3], dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy;
   int ink = port_ink_tool != TOOL_RUBBER, a = (int)((x0 < x1 ? x0 : x1) - r - 1), b = (int)((x0 > x1 ? x0 : x1) + r + 1), c = (int)((y0 < y1 ? y0 : y1) - r - 1), d = (int)((y0 > y1 ? y0 : y1) + r + 1);
   for (int y = c < 0 ? 0 : c; y <= d && y < INK_H; y++) for (int x = a < 0 ? 0 : a; x <= b && x < INK_W; x++) {
      float px = (float)x + 0.5f - x0, py = (float)y + 0.5f - y0, t = l > 0 ? (px * dx + py * dy) / l : 0;
      t = t < 0 ? 0 : t > 1 ? 1 : t;
      px -= t * dx; py -= t * dy;
      if (px * px + py * py <= r * r) port_ink[y][x] = (uint8_t)ink;
   }
   port_ink_turn++;
}
// The stylus on the GamePad (854 x 480), at every reading of it
void port_ink_touch(int down, int x, int y)
{
   static int was, line, began;
   static float lx, ly;
   int at = 0;
   if (down && y >= 344 && y < 420 && x >= INK_X && x < INK_X + 6 * 88) at = 1 + (x - INK_X) / 88;
   if (down && x >= 580 && x < 812) at = y >= 330 && y < 390 ? 1 + TOOL_DONE : y >= 396 && y < 456 ? 1 + TOOL_BACK : at;
   if (down) {
      float px = (float)(x - INK_X) / 2.5f, py = (float)(y - INK_Y) / 2.5f;
      if (!was) {
         began = at;
         line = px >= 0 && py >= 0 && px < INK_W && py < INK_H;
         if (line) { ink_keep(); ink_line(px, py, px, py); }
      } else if (line) ink_line(lx, ly, px, py);
      lx = px; ly = py;
      port_ink_under = line || at != began ? 0 : at;
   } else if (was) {
      int t = port_ink_under - 1;
      port_ink_under = line = 0;
      if (t >= TOOL_FINE && t <= TOOL_RUBBER) port_ink_tool = t;
      if (t == TOOL_UNDO && sInkSteps) { memcpy(port_ink, sInkWas[--sInkSteps], sizeof(port_ink)); port_ink_turn++; }
      if (t == TOOL_CLEAR && port_ink_any()) { ink_keep(); memset(port_ink, 0, sizeof(port_ink)); port_ink_turn++; }
      if (t >= TOOL_DONE) port_ink_said = t + 1;
   }
   was = down;
}
void port_ink_test(void) // "miitest": a face, a line that is taken back, and Done
{
   static int n;
   int i = n++;
   #define ROUND(from, cx, cy, r, a, b) if (i >= from && i <= from + 40) { float q = a + (b - a) * (float)(i - from) / 39; port_ink_touch(i < from + 40, (int)(cx + r * cosf(q)), (int)(cy + r * sinf(q))); }
   ROUND(20, 420, 165, 125, 0, 6.3f)
   ROUND(70, 380, 130, 14, 0, 6.3f)
   ROUND(120, 460, 130, 14, 0, 6.3f)
   if (i == 165) port_ink_touch(1, INK_X + 2 * 88 + 40, 380);
   if (i == 168) port_ink_touch(0, 0, 0);
   ROUND(170, 420, 170, 70, 0.4f, 2.7f)
   ROUND(220, 120, 165, 60, 0, 5)
   if (i == 265) port_ink_touch(1, INK_X + 4 * 88 + 40, 380);
   if (i == 268) port_ink_touch(0, 0, 0);
   if (i == 700) port_ink_touch(1, 700, 360);
   if (i == 703) { port_ink_touch(0, 0, 0); n = 0; }
}
static uint32_t ink_pack(char *out) // as Miiverse has it: a TGA, packed, as letters
{
   uint32_t size = 18 + 4 * INK_W * INK_H, small = size + 1000, n = 0;
   uint8_t *raw = calloc(1, size), *packed = malloc(small);
   if (raw && packed && sCompress) {
      raw[2] = 2; raw[12] = INK_W & 255; raw[13] = INK_W >> 8; raw[14] = INK_H; raw[16] = 32; raw[17] = 8;
      for (int y = 0; y < INK_H; y++) for (int x = 0; x < INK_W; x++) {
         uint8_t *p = raw + 18 + 4 * ((INK_H - 1 - y) * INK_W + x);
         p[0] = p[1] = p[2] = port_ink[y][x] ? 0 : 255;
         p[3] = 255;
      }
      if (sCompress(packed, &small, raw, size) == 0 && small <= 49000) n = to64(packed, small, out);
   }
   free(raw);
   free(packed);
   return n;
}

#define EDGE "----RaymanOriginsWiiU7f3a91c2"
static void part(char *b, uint32_t *n, const char *name) { *n += (uint32_t)sprintf(b + *n, "--" EDGE "\r\nContent-Disposition: form-data; name=\"%s\"\r\n\r\n", name); }
static void post_send(void)
{
   int e = account_init();
   if (e) { port_mv.sent = e; return; }
   enum { JPEG_MOST = 700000 };
   int w, h, pitch, shot = 0;
   const uint8_t *px = port_mv.withShot ? port_shot(&w, &h, &pitch) : NULL;
   uint8_t *jpeg = px ? malloc(JPEG_MOST) : NULL;
   char *b = malloc(70000 + (jpeg ? JPEG_MOST * 4 / 3 : 0));
   if (!b || (px && !jpeg)) { free(b); free(jpeg); port_mv.sent = MV_FAILED; return; }
   if (px) for (int q = 88; q > 30 && !(shot = jpeg_write(px, w, h, pitch, q, jpeg, JPEG_MOST)); q -= 15) {}
   uint32_t n = 0;
   part(b, &n, "community_id"); n += (uint32_t)sprintf(b + n, COMMUNITY "\r\n");
   part(b, &n, "language_id"); n += (uint32_t)sprintf(b + n, "%u\r\n", (unsigned)setting("cafe.language", 1));
   part(b, &n, "feeling_id"); n += (uint32_t)sprintf(b + n, "0\r\n");
   part(b, &n, "is_spoiler"); n += (uint32_t)sprintf(b + n, "0\r\n");
   if (port_mv.drawn) {
      part(b, &n, "painting");
      uint32_t got = ink_pack(b + n);
      WHBLogPrintf("[miiverse] the drawing: %u letters", (unsigned)got);
      if (!got) { free(b); free(jpeg); port_mv.sent = MV_FAILED; return; }
      n += got;
      n += (uint32_t)sprintf(b + n, "\r\n");
   } else if (port_mv.text[0]) { part(b, &n, "body"); n += utf8(port_mv.text, b + n); n += (uint32_t)sprintf(b + n, "\r\n"); }
   if (shot) { part(b, &n, "screenshot"); n += to64(jpeg, (uint32_t)shot, b + n); n += (uint32_t)sprintf(b + n, "\r\n"); }
   n += (uint32_t)sprintf(b + n, "--" EDGE "--\r\n");
   Answer a;
   char url[80];
   snprintf(url, sizeof(url), "%s/v1/posts", sTest ? TEST_SERVER : SERVER);
   e = meaning(ask(url, "Content-Type: multipart/form-data; boundary=" EDGE, (uint8_t *)b, n, 1, &a), &a);
   WHBLogPrintf("[miiverse] posted, picture of %d bytes: %d", shot, e);
   free(a.p);
   free(b);
   free(jpeg);
   port_mv.sentAt = OSGetSystemTime();
   __sync_synchronize();
   port_mv.sent = e;
}

static void yeah_send(void)
{
   char url[160];
   Answer a;
   if (account_init()) return;
   snprintf(url, sizeof(url), "%s/v1/posts/%s/empathies", sTest ? TEST_SERVER : SERVER, sYeah);
   int status = ask(url, NULL, (const uint8_t *)"", 0, 1, &a), ok = meaning(status, &a) == MV_OK;
   free(a.p);
   if (ok) return;
   MvFeed *f = (MvFeed *)port_mv.feed; // not there after all
   for (int i = 0; f && i < f->count; i++) if (!strcmp(f->post[i].id, sYeah) && f->post[i].yeah) { f->post[i].yeah = 0; f->post[i].yeahs--; if (status == 403) f->post[i].own = 1; }
}

static int miiverse_main(int argc, const char **argv)
{
   extern volatile int port_paused;
   while (!port_closing) {
      if (port_paused) { OSSleepTicks(OSMillisecondsToTicks(10)); continue; } // nothing new while the HOME Menu is open
      if (!sWantList && !sWantPost && !sWantYeah && !sPictureAsked) { OSSleepTicks(OSMillisecondsToTicks(40)); continue; }
      if (!connect_init()) {
         if (sWantPost) port_mv.sent = MV_NO_NET;
         port_mv.state = MV_NO_NET;
         sWantList = sWantPost = sWantYeah = sPictureAsked = 0;
      }
      if (sWantPost) { post_send(); sWantPost = 0; }
      if (sWantYeah) { yeah_send(); sWantYeah = 0; }
      if (sWantList) { list_read(); sWantList = 0; }
      if (sPictureAsked) { picture_read(); sPictureAsked = 0; }
   }
   return 0;
}

static void start(void)
{
   if (sRunning) return;
   if (!OSCreateThread(&sThread, (OSThreadEntryPointFn)miiverse_main, 0, NULL, sStack + sizeof(sStack), sizeof(sStack), 28, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   sRunning = 1;
   OSSetThreadName(&sThread, "Rayman Miiverse");
   OSResumeThread(&sThread);
}
void port_mv_open(void)
{
   static OSTime last;
   port_mv.screen = MV_LIST;
   if (port_mv.state == MV_BUSY || (port_mv.state == MV_OK && OSGetSystemTime() - last < (OSTime)OSSecondsToTicks(15))) return;
   last = OSGetSystemTime();
   port_mv.state = MV_BUSY;
   __sync_synchronize();
   sWantList = 1;
   start();
}
void port_mv_yeah(int i)
{
   MvFeed *f = (MvFeed *)port_mv.feed;
   if (!f || i < 0 || i >= f->count || f->post[i].yeah || f->post[i].own || sWantYeah) return;
   memcpy(sYeah, f->post[i].id, sizeof(sYeah));
   f->post[i].yeah = 1; // shown at once
   f->post[i].yeahs++;
   __sync_synchronize();
   sWantYeah = 1;
}
void port_mv_post(void)
{
   port_mv.sent = MV_BUSY;
   __sync_synchronize();
   sWantPost = 1;
   start();
}
