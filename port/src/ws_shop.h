// The Workshop's thread: the list of GameBanana, its pictures, and what the player chose to download. Included by workshop.c.
// It asks gamebanana.com for the list and the files, without anything about the player or the console. A download has to be the
// file GameBanana says it is (md5, from its own checked answer) before anything is done with it.
// "shoptest" in port.cfg: a server on this PC (runs/shopserver.py).
#define SHOP_HOST "https://gamebanana.com"
#define SHOP_PICS "https://images.gamebanana.com/img/ss/mods/"
#define SHOP_TEST "http://127.0.0.1:4481"
#define SHOP_GAME "5986"
#define FILE_MOST (40u << 20)
Shop port_shop;
// Those that make the game better, in this order. The first: a standee of its own for 50 levels
static const uint32_t kBest[] = {765250, 528941, 484443, 552340, 698174, 615396, 616687, 697371, 715844, 721171};

// The connection is our own libcurl with Mbed TLS (maak_curl.py): the console's does not say which site it wants, and GameBanana hangs up on that
enum { OPT_RESUME = 21, OPT_URL = 10002, OPT_TIMEOUT = 13, OPT_USERAGENT = 10018, OPT_CONNECTTIMEOUT = 78, OPT_WRITE = 20011, OPT_WRITEDATA = 10001, OPT_NOSIGNAL = 99, OPT_FOLLOW = 52,
       OPT_MAXREDIRS = 68, OPT_SLOW_LIMIT = 19, OPT_SLOW_TIME = 20, OPT_CA = 40309, OPT_CAPATH = 10097, OPT_FRESH = 74, OPT_VERBOSE = 41, OPT_DEBUG = 20094, OPT_FORBID = 75, OPT_VERIFYPEER = 64, OPT_VERIFYHOST = 81, OPT_NOPROGRESS = 43, OPT_PROGRESS = 20219,
       OPT_SOCKET = 20148, OPT_IPRESOLVE = 113, OPT_ERROR = 10010, OPT_REDIR_PROTOCOLS = 10319, INFO_STATUS = 0x200002, INFO_REDIRECT = 0x10001F };
int curl_global_init(long), curl_easy_setopt(void *, int, ...), curl_easy_perform(void *), curl_easy_getinfo(void *, int, ...);
void *curl_easy_init(void), curl_easy_cleanup(void *);
int socket_lib_init(void), socket_lib_finish(void);
static int sTest;
typedef struct { char *p; uint32_t n, max, most; int count; } Got;

static OSThread sShopThread __attribute__((aligned(16)));
static uint8_t sShopStack[0x40000] __attribute__((aligned(16)));
static OSMutex sShopLock;
static volatile int sWantList, sWantJob;
static volatile uint32_t sWantFiles, sShopFrame;
static ShopFiles sFiles[2];
static const ShopFiles *volatile sFilesNow;
static ShopMod sJobMod;
static ShopFile sJobFile;

// ---------------------------------------------------------------------------------------
// The connection
// ---------------------------------------------------------------------------------------
static int sSock = -1, sFresh = 1, sPollTest, sAsk; static int sTell = 60; // sFresh: every question gets a new connection. On the console the second one over the same got stuck, why is not known yet ("reusetest" does that)
// All connections of the console share a small pool of memory. That is why they come in slowly (a window of a few KB for each time there and back), and why
// one that asks for much takes the network of everything down with it. The system can be given more for it (nsysnet: somemopt); it keeps that until the
// game ends, and the call only comes back then, so it has a thread of its own. "netsmall" in port.cfg: without.
int somemopt(int request, void *buffer, uint32_t size, int flags);
#define POOL_SIZE 0x300000 // the most it takes
#define POOL_WINDOW 0x20000
static OSThread sPoolThread __attribute__((aligned(16)));
static uint8_t sPoolStack[0x4000] __attribute__((aligned(16)));
static volatile int sPoolRuns; // 1: the system has it
static int sTrouble, sWide; // the pool is there: a download may ask for much
static int pool_main(int argc, const char **argv)
{
   (void)argc; (void)argv;
   void *p = MEMAllocFromDefaultHeapEx(POOL_SIZE, 64);
   int r = p ? somemopt(1, p, POOL_SIZE, 0) : -1;
   if (!r && port_cfg("netwide")) return 0; // Cemu: as if the system had it, to try closing
   sPoolRuns = 0;
   if (r < 0 && !port_closing) { if (p) MEMFreeToDefaultHeap(p); somemopt(4, NULL, 0, 0); ws_say("no more memory for the network: %d", p ? r : -2); }
   return 0;
}
static void pool_start(void)
{
   if (port_cfg("netsmall") || !OSCreateThread(&sPoolThread, (OSThreadEntryPointFn)pool_main, 0, NULL, sPoolStack + sizeof(sPoolStack), sizeof(sPoolStack), 29, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
   OSSetThreadName(&sPoolThread, "Rayman network memory");
   sPoolRuns = 1;
   OSResumeThread(&sPoolThread);
   int n = somemopt(3, NULL, 0, 0); // waits for it
   sWide = n > 0 || port_cfg("netwide"); // netwide: for Cemu, that does not have this
   ws_say("memory for the network: %d", n);
}
// Only with "netback" in port.cfg (main.c: close_game): takes the memory back from the network, which ends for all.
static int pool_end(int argc, const char **argv)
{
   (void)argc; (void)argv;
   for (int i = 0; i < 4 && sPoolRuns; i++) { // it counts how often it was begun
      socket_lib_finish();
      for (int k = 0; k < 20 && sPoolRuns; k++) OSSleepTicks(OSMillisecondsToTicks(5));
   }
   return 0;
}
int port_net_memory_back(void) // 1: the system has none of ours (any more)
{
   static OSThread t __attribute__((aligned(16)));
   static uint8_t stack[0x4000] __attribute__((aligned(16)));
   if (!sPoolRuns) return 1;
   if (!OSCreateThread(&t, (OSThreadEntryPointFn)pool_end, 0, NULL, stack + sizeof(stack), sizeof(stack), 16, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return 0;
   OSResumeThread(&t);
   for (int i = 0; i < 300 && sPoolRuns; i++) OSSleepTicks(OSMillisecondsToTicks(5)); // 1.5 s at most: never wait for good here
   return !sPoolRuns;
}
static int curl_begin(void) // from two threads: this one and update.c
{
   static volatile int busy;
   static int done;
   while (__sync_lock_test_and_set(&busy, 1)) OSSleepTicks(OSMillisecondsToTicks(5));
   int r = done ? 0 : curl_global_init(3);
   if (!r) done = 1;
   __sync_lock_release(&busy);
   return r;
}
static int shop_connect(void)
{
   static int done;
   if (done) return done > 0;
   sTest = port_cfg("shoptest");
   socket_lib_init();
   sPollTest = port_cfg("polltest");
   sFresh = !port_cfg("reusetest");
   pool_start();
   int r = curl_begin();
   if (r) { ws_say("curl_global_init: %d", r); return 0; }
   return done = 1;
}
static volatile OSTime sBusy; // since when nothing came in, 0: no question is out
#include "ws_hide.h"
static int listed(const uint32_t *l, uint32_t n, uint32_t id) { while (n--) if (l[n] == id) return 1; return 0; }
static size_t shop_body(void *data, size_t size, size_t count, void *user)
{
   Got *a = user;
   uint32_t n = (uint32_t)(size * count);
   if (port_closing || n > a->most || a->n > a->most - n) return 0;
   if (a->n + n + 1 > a->max) {
      uint32_t max = a->max ? a->max : 32768;
      while (max < a->n + n + 1) max *= 2;
      if (max > a->most + 1) max = a->most + 1;
      char *p = realloc(a->p, max);
      if (!p) return 0;
      a->p = p;
      a->max = max;
   }
   memcpy(a->p + a->n, data, n);
   sBusy = OSGetTime();
   a->n += n;
   a->p[a->n] = 0;
   if (a->count) port_shop.got = a->n;
   return n;
}
// curl has its own: the game's rand has to stay the only one (coop needs the same numbers on every console)
static uint32_t sCurlRand = 1;
int port_curl_rand(void) { sCurlRand ^= OSGetSystemTick(); sCurlRand = sCurlRand * 1103515245u + 12345u; return (int)(sCurlRand >> 1); }
void port_curl_srand(unsigned n) { sCurlRand ^= n; }
// "Is there something already?" (0 ms) lets the select() of a real Wii U wait for ever on a quiet connection: so it is asked in another way.
// curl does that before it uses a connection again. "polltest" in port.cfg: like the console, on Cemu
static const char *volatile sStep = "";
int port_curl_poll(struct pollfd *f, nfds_t n, int wait)
{
   int r = 0;
   sStep = "poll";
   if (wait || (sPollTest && sAsk == 2 && n == 1 && (f[0].events & POLLIN) && !(f[0].events & POLLOUT))) r = poll(f, n, wait ? wait : -1);
   else for (nfds_t i = 0; i < n; i++) {
      f[i].revents = 0;
      if (f[i].fd < 0) continue;
      if (f[i].events & POLLIN) {
         char one;
         int got = recv(f[i].fd, &one, 1, MSG_PEEK | MSG_DONTWAIT);
         if (got >= 0) f[i].revents |= POLLIN;
         else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != ENOTCONN) f[i].revents |= POLLERR;
      }
      if (f[i].events & POLLOUT) {
         struct pollfd o = {f[i].fd, POLLOUT, 0};
         if (poll(&o, 1, 5) > 0) f[i].revents |= o.revents;
      }
      r += f[i].revents != 0;
   }
   sStep = "curl";
   return r;
}
static void shop_where(void) // what the thread is doing: for the log
{
   const OSContext *c = &sShopThread.context;
   char t[150];
   int n = snprintf(t, sizeof(t), "%08X %08X", (unsigned)c->srr0, (unsigned)c->lr);
   uint32_t low = (uint32_t)sShopStack, high = low + sizeof(sShopStack), at = c->gpr[1];
   for (int i = 0; i < 11 && at >= low && at < high - 8 && !(at & 3); i++) {
      uint32_t up = *(uint32_t *)at;
      if (up <= at || up >= high - 8) break;
      n += snprintf(t + n, sizeof(t) - n, " %08X", (unsigned)*(uint32_t *)(up + 4));
      at = up;
   }
   ws_say("stuck in %s, question %d, thread state %d: %s", sStep, sAsk, sShopThread.state, t);
}
static void shop_watch(void) // every frame, from the game: a connection that hangs in the console itself is cut, then the thread goes on
{
   static OSTime cut, seen;
   OSTime since = sBusy, now = OSGetTime();
   if (!since) return;
   if (since != seen) { seen = since; cut = 0; }
   if (now - since < (OSTime)OSSecondsToTicks(15) || (cut && now - cut < (OSTime)OSSecondsToTicks(10))) return;
   shop_where();
   if (sSock >= 0) { if (!cut) shutdown(sSock, SHUT_RDWR); else { close(sSock); sSock = -1; } }
   cut = now;
   sFresh = 1;
}
static int shop_debug(void *h, int kind, char *data, size_t n, void *user) // what curl says about the first questions
{
   (void)h; (void)user;
   while (n && (data[n - 1] == '\n' || data[n - 1] == '\r')) n--;
   if (!kind && sTell > 0) { sTell--; ws_say("curl: %.*s", n > 150 ? 150 : (int)n, data); }
   return 0;
}
static int shop_stop(void *user, long long a, long long b, long long c, long long d) { (void)user; (void)a; (void)b; (void)c; (void)d; return port_closing || port_paused; }
// Only with the pool: without it, 128 KB took the whole network of the console down after half a minute, each time
static int shop_socket(void *user, int s, int why)
{
   (void)user; (void)why;
   sSock = s;
   if (sWide) {
      int on = 1, room = POOL_WINDOW, got = 0;
      socklen_t l = sizeof(got);
      int a = setsockopt(s, SOL_SOCKET, SO_RUSRBUF, &on, sizeof(on)); // out of the pool
      if (a) { ws_say("not out of the pool: %d", errno); sWide = 0; return 0; }
      int b = setsockopt(s, SOL_SOCKET, SO_WINSCALE, &on, sizeof(on)), c = setsockopt(s, SOL_SOCKET, SO_TCPSACK, &on, sizeof(on)), d = setsockopt(s, SOL_SOCKET, SO_RCVBUF, &room, sizeof(room));
      getsockopt(s, SOL_SOCKET, SO_RCVBUF, &got, &l);
      static int told;
      if (told < 4) { told++; ws_say("window %d (%d %d %d)", got, b, c, d); }
   }
   return 0;
}
// The status of the answer, or below 0: none. first: how much room to take at once
static int shop_ask(const char *url, uint32_t first, uint32_t most, int count, Got *a)
{
   static void *c; // kept: the next question goes over the same connection
   memset(a, 0, sizeof(*a));
   a->most = most;
   a->count = count;
   if (first && (a->p = malloc(first + 1))) a->max = first + 1;
   for (int again = 0, all = 0;; again++, all++) { // again: times without anything new
      uint32_t had = a->n;
      if (!c && !(c = curl_easy_init())) return -1;
      static char why[256];
      why[0] = 0;
      curl_easy_setopt(c, OPT_URL, url);
      curl_easy_setopt(c, OPT_USERAGENT, "Wii-U-Edition");
      curl_easy_setopt(c, OPT_NOSIGNAL, 1);
      curl_easy_setopt(c, OPT_RESUME, (long)had); // a download goes on where it was cut off
      curl_easy_setopt(c, OPT_FOLLOW, 1);
      curl_easy_setopt(c, OPT_MAXREDIRS, 3);
      curl_easy_setopt(c, OPT_CONNECTTIMEOUT, 12);
      curl_easy_setopt(c, OPT_TIMEOUT, count ? 900 : 45);
      curl_easy_setopt(c, OPT_SLOW_LIMIT, 200);
      curl_easy_setopt(c, OPT_SLOW_TIME, 25);
      curl_easy_setopt(c, OPT_WRITE, shop_body);
      curl_easy_setopt(c, OPT_WRITEDATA, a);
      struct { const void *data; size_t n; unsigned flags; } ca = {kCa, sizeof(kCa) - 1, 0};
      curl_easy_setopt(c, OPT_CAPATH, NULL); // or it looks for a folder of the console
      curl_easy_setopt(c, OPT_CA, &ca);
      curl_easy_setopt(c, OPT_VERIFYPEER, 1L);
      curl_easy_setopt(c, OPT_VERIFYHOST, 2L);
      curl_easy_setopt(c, OPT_REDIR_PROTOCOLS, sTest ? "http" : "https");
      curl_easy_setopt(c, OPT_IPRESOLVE, 1L);
      curl_easy_setopt(c, OPT_NOPROGRESS, 0L);
      curl_easy_setopt(c, OPT_PROGRESS, shop_stop);
      curl_easy_setopt(c, OPT_SOCKET, shop_socket);
      curl_easy_setopt(c, OPT_ERROR, why);
      curl_easy_setopt(c, OPT_FRESH, (long)sFresh);
      curl_easy_setopt(c, OPT_FORBID, (long)sFresh);
      OSTime began = OSGetTime();
      sBusy = began;
      sAsk++;
      curl_easy_setopt(c, OPT_VERBOSE, sTell > 0 ? 1L : 0L);
      curl_easy_setopt(c, OPT_DEBUG, shop_debug);
      int r = curl_easy_perform(c), ms = (int)OSTicksToMilliseconds(OSGetTime() - began);
      sBusy = 0;
      sSock = -1;
      long status = 0;
      curl_easy_getinfo(c, INFO_STATUS, &status);
      if (r && (sHush || port_paused) && !port_closing) { // the HOME Menu came in between: asked again afterwards
         sHush = 0;
         curl_easy_cleanup(c);
         c = NULL;
         shop_hold();
         if (!count) a->n = 0;
         else ws_say("after the HOME Menu it goes on from %u bytes", (unsigned)a->n);
         again--;
         continue;
      }
      sHush = 0;
      if (!r) sTrouble = 0;
      if (!r) { if (a->n > 20000 || ms > 3000) ws_say("%u bytes in %d ms", (unsigned)a->n, ms); if (status != 200) ws_say("%.90s: status %d", url, (int)status); return had && status == 206 ? 200 : (int)status; }
      curl_easy_cleanup(c);
      c = NULL;
      ws_say("%.60s: curl %d, %.90s (%u bytes, %d ms)", url, r, why, (unsigned)a->n, ms);
      if (sWide && r != 33 && ++sTrouble >= 2) { sWide = 0; ws_say("back to the small window"); }
      if (!count || r == 33) a->n = 0; // 33: it does not go on halfway
      if (a->n > had) again = -1;
      if (again >= (count ? 5 : 1) || all >= 60 || port_closing || r == 23 || r == 60) { free(a->p); a->p = NULL; return -r; }
      for (int i = 0; count && i < 20 * (again + 2) && !port_closing; i++) OSSleepTicks(OSMillisecondsToTicks(100)); // the Wi-Fi of a Wii U can be gone for half a minute
   }
}

// Where an address sends you to, for update.c: a connection of its own, that asks for nothing more. 0: there, else curl's number
static size_t no_body(void *data, size_t size, size_t count, void *user) { (void)data; (void)user; return size * count; }
int port_net_redirect(const char *url, char *to, size_t max)
{
   static char why[256];
   to[0] = why[0] = 0;
   socket_lib_init();
   int r = curl_begin();
   void *c = r ? NULL : curl_easy_init();
   if (!c) return r ? r : -1;
   struct { const void *data; size_t n; unsigned flags; } ca = {kCa, sizeof(kCa) - 1, 0};
   curl_easy_setopt(c, OPT_URL, url);
   curl_easy_setopt(c, OPT_USERAGENT, "Wii-U-Edition");
   curl_easy_setopt(c, OPT_NOSIGNAL, 1L);
   curl_easy_setopt(c, OPT_FOLLOW, 0L);
   curl_easy_setopt(c, OPT_CONNECTTIMEOUT, 10L);
   curl_easy_setopt(c, OPT_TIMEOUT, 20L);
   curl_easy_setopt(c, OPT_WRITE, no_body);
   curl_easy_setopt(c, OPT_CAPATH, NULL);
   curl_easy_setopt(c, OPT_CA, &ca);
   curl_easy_setopt(c, OPT_VERIFYPEER, 1L);
   curl_easy_setopt(c, OPT_VERIFYHOST, 2L);
   curl_easy_setopt(c, OPT_IPRESOLVE, 1L);
   curl_easy_setopt(c, OPT_NOPROGRESS, 0L);
   curl_easy_setopt(c, OPT_PROGRESS, shop_stop); // stops at once for the HOME Menu and at the end
   curl_easy_setopt(c, OPT_ERROR, why);
   curl_easy_setopt(c, OPT_FORBID, 1L);
   r = curl_easy_perform(c);
   const char *at = NULL;
   if (!r && !curl_easy_getinfo(c, INFO_REDIRECT, &at) && at) snprintf(to, max, "%s", at);
   curl_easy_cleanup(c);
   if (r) WHBLogPrintf("[update] %.120s", why);
   return r;
}

// ---------------------------------------------------------------------------------------
// JSON: a value is where it begins; all of it lies before `end`, with a 0 there
// ---------------------------------------------------------------------------------------
static const char *js_space(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t' || *p == ',' || *p == ':') p++; return p; }
static const char *js_skip(const char *p) // behind a value; at the 0 when it is damaged
{
   int deep = 0;
   for (p = js_space(p); *p; p++) {
      if (*p == '"') { for (p++; *p && *p != '"'; p++) if (*p == '\\' && p[1]) p++; if (!*p) return p; }
      else if (*p == '{' || *p == '[') deep++;
      else if (*p == '}' || *p == ']') { if (deep <= 1) return deep ? p + 1 : p; deep--; }
      else if (!deep) { while (*p && !strchr(",}] \r\n\t", *p)) p++; return p; }
      if (!deep && *p == '"') return p + 1;
   }
   return p;
}
static const char *js_get(const char *o, const char *key) // of an object; NULL: not in it
{
   size_t l = strlen(key);
   if (!o || *(o = js_space(o)) != '{') return NULL;
   for (o = js_space(o + 1); *o == '"';) {
      const char *k = o + 1, *v = js_space(js_skip(o));
      if (!strncmp(k, key, l) && k[l] == '"') return *v ? v : NULL;
      o = js_space(js_skip(v));
   }
   return NULL;
}
static const char *js_first(const char *a) { if (!a || *(a = js_space(a)) != '[') return NULL; a = js_space(a + 1); return *a && *a != ']' ? a : NULL; }
static const char *js_next(const char *v) { v = js_space(js_skip(v)); return *v && *v != ']' ? v : NULL; }
static uint32_t js_number(const char *v) { uint32_t n = 0; if (v && *v == '"') v++; for (int i = 0; v && i < 10 && v[i] >= '0' && v[i] <= '9'; i++) n = n * 10 + (uint32_t)(v[i] - '0'); return n; }
static int js_true(const char *v) { return v && *v == 't'; }
static uint32_t js_hex(const char *p) { uint32_t v = 0; for (int i = 0; i < 4; i++) { int c = p[i] | 32, d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; if (d < 0) return 0; v = v << 4 | (uint32_t)d; } return v; }
static void js_text(const char *v, char *out, uint32_t size) // as UTF-8
{
   uint32_t o = 0;
   memset(out, 0, size);
   if (!v || *v++ != '"') return;
   while (*v && *v != '"') {
      uint32_t c = (uint8_t)*v++;
      int raw = c >= 0x80;
      if (c == '\\' && *v) {
         c = (uint8_t)*v++;
         if (c == 'n' || c == 'r' || c == 't') c = ' ';
         if (c == 'u') {
            if (!(c = js_hex(v))) return;
            v += 4;
            if (c >= 0xD800 && c < 0xDC00 && v[0] == '\\' && v[1] == 'u') { uint32_t d = js_hex(v + 2); if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c & 0x3FF) << 10) + (d & 0x3FF); v += 6; } }
         }
      } else if (c == '&') {
         static const struct { const char *t; char c; } known[] = {{"amp;", '&'}, {"lt;", '<'}, {"gt;", '>'}, {"quot;", '"'}, {"#039;", '\''}, {"#39;", '\''}};
         for (unsigned k = 0; k < 6; k++) if (!strncmp(v, known[k].t, strlen(known[k].t))) { c = (uint8_t)known[k].c; v += strlen(known[k].t); break; }
      }
      char b[4];
      uint32_t n = 0;
      if (raw) { b[n++] = (char)c; while ((*v & 0xC0) == 0x80 && n < 4) b[n++] = *v++; }
      else if (c < 0x80) b[n++] = (char)c;
      else if (c < 0x800) { b[n++] = (char)(0xC0 | c >> 6); b[n++] = (char)(0x80 | (c & 63)); }
      else if (c < 0x10000) { b[n++] = (char)(0xE0 | c >> 12); b[n++] = (char)(0x80 | (c >> 6 & 63)); b[n++] = (char)(0x80 | (c & 63)); }
      else { b[n++] = (char)(0xF0 | c >> 18); b[n++] = (char)(0x80 | (c >> 12 & 63)); b[n++] = (char)(0x80 | (c >> 6 & 63)); b[n++] = (char)(0x80 | (c & 63)); }
      if (o + n + 1 > size) break;
      memcpy(out + o, b, n);
      o += n;
   }
}
static int plain_name(const char *s) { if (!*s || *s == '.') return 0; for (; *s; s++) if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '.' || *s == '_' || *s == '-')) return 0; return 1; }

// ---------------------------------------------------------------------------------------
// The list: 50 at a time. What was there the last time is shown until the new one is complete.
// ---------------------------------------------------------------------------------------
static int has_word(const char *s, const char *w) { size_t l = strlen(w); for (; *s; s++) { size_t i = 0; while (i < l && (s[i] | 32) == w[i]) i++; if (i == l) return 1; } return 0; }
static void list_order(ShopList *l)
{
   memset(l->rows, 0, sizeof(l->rows));
   for (unsigned k = 0; k < sizeof(kBest) / sizeof(kBest[0]); k++) for (int i = 0; i < l->count; i++) if (l->mod[i].id == kBest[k]) { l->row[SHOP_BEST][l->rows[SHOP_BEST]++] = (uint16_t)i; break; }
   for (int i = 0; i < l->count; i++) {
      int t = l->mod[i].kind == WS_KIND_SKIN ? SHOP_SKINS : l->mod[i].kind == WS_KIND_BOARDS ? SHOP_BOARDS : -1;
      if (t < 0) continue;
      int at = l->rows[t]++;
      while (at && l->mod[l->row[t][at - 1]].likes < l->mod[i].likes) { l->row[t][at] = l->row[t][at - 1]; at--; } // the best liked first
      l->row[t][at] = (uint16_t)i;
   }
}
static void list_keep(const ShopList *l) // on the card, for the next time
{
   char path[200], tmp[200];
   ws_path(path, sizeof(path), "list.bin");
   ws_path(tmp, sizeof(tmp), "list.new");
   FILE *f = fopen(tmp, "wb");
   if (!f) return;
   uint32_t h[3] = {0x52575332, sizeof(ShopMod), (uint32_t)l->count};
   int ok = fwrite(h, 4, 3, f) == 3 && fwrite(l->mod, sizeof(ShopMod), (size_t)l->count, f) == (size_t)l->count;
   if (fclose(f)) ok = 0;
   remove(path);
   if (!ok || rename(tmp, path)) remove(tmp);
}
static void list_last(void)
{
   char path[200];
   uint32_t h[3];
   ws_path(path, sizeof(path), "list.bin");
   FILE *f = fopen(path, "rb");
   ShopList *l = f ? calloc(1, sizeof(ShopList)) : NULL;
   if (l && fread(h, 4, 3, f) == 3 && h[0] == 0x52575332 && h[1] == sizeof(ShopMod) && h[2] && h[2] <= SHOP_MODS && fread(l->mod, sizeof(ShopMod), h[2], f) == h[2]) {
      l->count = (int)h[2];
      for (int i = 0; i < l->count; i++) { ShopMod *m = &l->mod[i]; m->name[63] = m->maker[39] = m->pic[39] = 0; if (m->pic[0] && !plain_name(m->pic)) m->pic[0] = 0; }
      list_order(l);
      __sync_synchronize();
      port_shop.list = l;
   } else free(l);
   if (f) fclose(f);
}
static ShopList *sNext;
static int sPage;
static int list_page(void) // 1: go on with the next
{
   char url[200];
   Got a;
   if (!sPage) { free(sNext); if (!(sNext = calloc(1, sizeof(ShopList)))) { port_shop.state = SHOP_FAILED; return 0; } }
   snprintf(url, sizeof(url), "%s/apiv11/Mod/Index?_nPerpage=50&_aFilters%%5BGeneric_Game%%5D=" SHOP_GAME "&_nPage=%d", sTest ? SHOP_TEST : SHOP_HOST, sPage + 1);
   int r = shop_ask(url, 0, 4u << 20, 0, &a), had = 0;
   int hidden = 0;
   sStep = "list";
   const char *v = r == 200 && a.p ? js_first(js_get(a.p, "_aRecords")) : NULL;
   uint32_t all = r == 200 && a.p ? js_number(js_get(js_get(a.p, "_aMetadata"), "_nRecordCount")) : 0;
   for (; v; v = js_next(v)) {
      had++;
      if (sNext->count == SHOP_MODS || js_true(js_get(v, "_bHasContentRatings")) || !js_true(js_get(v, "_bHasFiles"))) continue; // not for everyone: left out
      uint32_t id = js_number(js_get(v, "_idRow")), changed = js_number(js_get(v, "_tsDateModified"));
      if (changed <= HIDE_SINCE && listed(kHideMods, sizeof(kHideMods) / 4, id)) { hidden++; continue; }
      ShopMod *m = &sNext->mod[sNext->count];
      char kind[24], base[80];
      if (!(m->id = js_number(js_get(v, "_idRow")))) continue;
      js_text(js_get(v, "_sName"), m->name, sizeof(m->name));
      js_text(js_get(js_get(v, "_aSubmitter"), "_sName"), m->maker, sizeof(m->maker));
      js_text(js_get(js_get(v, "_aRootCategory"), "_sName"), kind, sizeof(kind));
      uint32_t likes = js_number(js_get(v, "_nLikeCount"));
      m->likes = likes > 60000 ? 60000 : (uint16_t)likes;
      m->kind = has_word(m->name, "standee") ? WS_KIND_BOARDS : !strcmp(kind, "Skins") ? WS_KIND_SKIN : 0;
      const char *pic = js_first(js_get(js_get(v, "_aPreviewMedia"), "_aImages"));
      js_text(js_get(pic, "_sBaseUrl"), base, sizeof(base));
      if (!strcmp(base, "https://images.gamebanana.com/img/ss/mods")) js_text(js_get(pic, "_sFile"), m->pic, sizeof(m->pic));
      if (!plain_name(m->pic)) m->pic[0] = 0;
      int twice = 0;
      for (int i = 0; i < sNext->count; i++) twice |= sNext->mod[i].id == m->id; // one was added meanwhile
      if (!twice) sNext->count++;
      memset(&sNext->mod[sNext->count < SHOP_MODS ? sNext->count : SHOP_MODS - 1], 0, sNext->count < SHOP_MODS ? sizeof(ShopMod) : 0);
   }
   free(a.p);
   if (r != 200 || !had) { sPage = 0; port_shop.state = r < 0 ? SHOP_NO_NET : SHOP_FAILED; return 0; }
   sPage++;
   ws_say("page %d: %d, %u in all, %d cannot work here", sPage, had, (unsigned)all, hidden);
   if ((uint32_t)sPage * 50 < all && sPage < 12) return 1;
   sPage = 0;
   list_order(sNext);
   ws_say("%d mods: %d skins, %d with standees", sNext->count, sNext->rows[SHOP_SKINS], sNext->rows[SHOP_BOARDS]);
   list_keep(sNext);
   __sync_synchronize();
   port_shop.list = sNext; // the last one stays in memory: the screen may be reading it
   sNext = NULL;
   port_shop.state = SHOP_OK;
   return 0;
}
static void files_read(uint32_t mod)
{
   char url[160];
   Got a;
   ShopFiles *f = sFilesNow == &sFiles[0] ? &sFiles[1] : &sFiles[0];
   memset(f, 0, sizeof(*f));
   f->mod = mod;
   snprintf(url, sizeof(url), "%s/apiv11/Mod/%u/ProfilePage", sTest ? SHOP_TEST : SHOP_HOST, (unsigned)mod);
   int r = shop_ask(url, 0, 4u << 20, 0, &a);
   for (const char *v = r == 200 && a.p ? js_first(js_get(a.p, "_aFiles")) : NULL; v && f->count < SHOP_FILES; v = js_next(v)) {
      ShopFile *o = &f->file[f->count];
      char av[16];
      js_text(js_get(v, "_sAvResult"), av, sizeof(av));
      o->id = js_number(js_get(v, "_idRow"));
      o->size = js_number(js_get(v, "_nFilesize"));
      js_text(js_get(v, "_sFile"), o->name, sizeof(o->name));
      js_text(js_get(v, "_sMd5Checksum"), o->md5, sizeof(o->md5));
      size_t l = strlen(o->name);
      o->rar = l > 4 && has_word(o->name + l - 4, ".rar");
      if (o->id && !listed(kHideFiles, sizeof(kHideFiles) / 4, o->id) && strlen(o->md5) == 32 && (!av[0] || !strcmp(av, "clean"))) f->count++; else memset(o, 0, sizeof(*o));
   }
   free(a.p);
   f->state = r == 200 ? SHOP_OK : r < 0 ? SHOP_NO_NET : SHOP_FAILED;
   __sync_synchronize();
   sFilesNow = f;
}

// ---------------------------------------------------------------------------------------
// Pictures
// ---------------------------------------------------------------------------------------
#define SMALL 14
#define LARGE 3
static struct { char pic[40]; volatile int state; volatile uint32_t used; GX2Texture tex; } sShopPic[SMALL + LARGE]; // state: 1 there, -1 cannot be shown
static struct { char pic[40]; int large; uint32_t frame; } sPicWant[10];
static void pic_new(volatile int *state, const GX2Texture *t)
{
   if (*state != 2) return;
   GX2Invalidate(GX2_INVALIDATE_MODE_TEXTURE, t->surface.image, t->surface.imageSize);
   *state = 1;
}
struct GX2Texture *port_shop_picture(const char *pic, int large, uint32_t frame)
{
   sShopFrame = frame;
   if (!pic || !pic[0]) return NULL;
   for (int i = large ? SMALL : 0; i < (large ? SMALL + LARGE : SMALL); i++) if (sShopPic[i].state && !strcmp(sShopPic[i].pic, pic)) { sShopPic[i].used = frame; pic_new(&sShopPic[i].state, &sShopPic[i].tex); return sShopPic[i].state > 0 ? &sShopPic[i].tex : NULL; }
   if (!OSTryLockMutex(&sShopLock)) return NULL;
   int at = 0;
   for (int i = 0; i < 10; i++) {
      if (sPicWant[i].large == large && !strcmp(sPicWant[i].pic, pic)) { at = i; break; }
      if (sPicWant[i].frame < sPicWant[at].frame) at = i;
   }
   snprintf(sPicWant[at].pic, sizeof(sPicWant[at].pic), "%s", pic);
   sPicWant[at].large = large;
   sPicWant[at].frame = frame;
   OSUnlockMutex(&sShopLock);
   return NULL;
}
static int shop_pic_read(void) // 1: there was one to read
{
   char pic[40];
   int at = -1, large = 0, k, w = 0, h = 0;
   OSLockMutex(&sShopLock);
   for (int i = 0; i < 10; i++) if (sPicWant[i].pic[0] && sShopFrame - sPicWant[i].frame < 20 && (at < 0 || sPicWant[i].large > sPicWant[at].large)) at = i;
   if (at >= 0) { memcpy(pic, sPicWant[at].pic, sizeof(pic)); large = sPicWant[at].large; sPicWant[at].pic[0] = 0; sPicWant[at].frame = 0; }
   OSUnlockMutex(&sShopLock);
   if (at < 0) return 0;
   int from = large ? SMALL : 0, to = large ? SMALL + LARGE : SMALL;
   for (int i = from; i < to; i++) if (sShopPic[i].state && !strcmp(sShopPic[i].pic, pic)) return 1; // asked for while it was read
   for (int i = k = from; i < to; i++) if (sShopPic[i].used < sShopPic[k].used) k = i;
   char url[160];
   Got a;
   snprintf(url, sizeof(url), "%s%s-90_%s", sTest ? SHOP_TEST "/pic/" : SHOP_PICS, large ? "530" : "100", pic);
   int r = shop_ask(url, 0, 1u << 20, 0, &a);
   if (r == 404 && large) { // a few mods only have the small one
      free(a.p);
      snprintf(url, sizeof(url), "%s100-90_%s", sTest ? SHOP_TEST "/pic/" : SHOP_PICS, pic);
      r = shop_ask(url, 0, 1u << 20, 0, &a);
   }
   uint8_t *px = r == 200 && a.p ? jpeg_read((uint8_t *)a.p, (int)a.n, 540, &w, &h) : NULL;
   free(a.p);
   sShopPic[k].state = 0;
   __sync_synchronize();
   uint32_t was = sShopPic[k].used;
   while (was && sShopFrame - was < 8 && !port_closing) OSSleepTicks(OSMillisecondsToTicks(10)); // the GPU may still have it
   GX2Texture *t = &sShopPic[k].tex;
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
      if (m) {
         for (int y = 0; y < h; y++) memcpy(m + 4 * t->surface.pitch * (uint32_t)y, px + 4 * w * y, (size_t)(4 * w));
         DCFlushRange(m, t->surface.imageSize);
      }
      t->surface.image = m;
      free(px);
   }
   memcpy(sShopPic[k].pic, pic, sizeof(pic));
   sShopPic[k].used = sShopFrame;
   __sync_synchronize();
   sShopPic[k].state = t->surface.image ? 2 : -1; // 2: new, the renderer tells the GPU (only it may: from another thread, with the HOME Menu open, that crashed)
   return 1;
}

// ---------------------------------------------------------------------------------------
// A download becomes one or more packs
// ---------------------------------------------------------------------------------------
static void md5(const uint8_t *d, uint32_t n, char out[33])
{
   static const uint8_t turn[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
   static uint32_t k[64];
   uint32_t h[4] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476};
   if (!k[0]) for (int i = 0; i < 64; i++) k[i] = (uint32_t)(int64_t)floor(fabs(sin((double)(i + 1))) * 4294967296.0);
   for (uint32_t at = 0; at < n + 9; at += 64) {
      uint8_t b[64];
      const uint8_t *p = d + at;
      if (at + 64 > n) {
         memset(b, 0, 64);
         if (at < n) memcpy(b, d + at, n - at);
         if (at <= n) b[n - at] = 0x80;
         if (at + 64 >= n + 9) for (int i = 0; i < 5; i++) b[56 + i] = (uint8_t)((uint64_t)n * 8 >> 8 * i);
         p = b;
      }
      uint32_t a = h[0], x = h[1], y = h[2], z = h[3];
      for (uint32_t i = 0; i < 64; i++) {
         uint32_t f = i < 16 ? (x & y) | (~x & z) : i < 32 ? (x & z) | (y & ~z) : i < 48 ? x ^ y ^ z : y ^ (x | ~z), g = i < 16 ? i : i < 32 ? (5 * i + 1) & 15 : i < 48 ? (3 * i + 5) & 15 : 7 * i & 15, s = turn[i / 16][i & 3];
         f += a + k[i] + le32(p + 4 * g);
         a = z; z = y; y = x;
         x += f << s | f >> (32 - s);
      }
      h[0] += a; h[1] += x; h[2] += y; h[3] += z;
      if (!(at & 0x3FFFF)) ws_breathe();
   }
   for (int i = 0; i < 16; i++) snprintf(out + 2 * i, 3, "%02x", (unsigned)(h[i / 4] >> 8 * (i & 3) & 255));
}
static uint8_t *card_file(const char *name, uint32_t *size) { char path[200]; snprintf(path, sizeof(path), "%s/mods/hd/%s", port_data_root(), name); return ws_whole(fopen(path, "rb"), size); }
static int ws_level(const char *stem, uint32_t l, uint32_t *tag) // the level of this file name: "ju_b2_upanddown"
{
   for (unsigned i = 0; i < sizeof(kLevels) / sizeof(kLevels[0]); i++) {
      const char *n = ws_last(kLevels[i].path);
      if (strlen(n) == l + 4 && !strncmp(n, stem, l)) { *tag = kLevels[i].tag; return 1; }
   }
   return 0;
}
// Standees: a standees.hd as it is, or pictures with the names of the levels. 0: none in it, -1: the card is full
static int ws_boards(const WsFiles *in, uint32_t key, const char *path, const WsPack *about)
{
   static WsOut o;
   if (!out_begin(&o, path)) return -1;
   o.p.kind = WS_KIND_BOARDS; o.p.key = key; o.p.mod = about->mod; o.p.download = about->download; o.p.inside = about->inside;
   memcpy(o.p.name, about->name, sizeof(o.p.name)); memcpy(o.p.maker, about->maker, sizeof(o.p.maker));
   for (int i = 0; i < in->count; i++) {
      const WsFile *f = &in->file[i];
      WsHd hd;
      memset(&hd, 0, sizeof(hd));
      if (f->size > 40 && !memcmp(f->data, "RHD1", 4)) { // standees/maak.py: as many as it says, 32 bytes each
         uint32_t n = be32(f->data + 4);
         for (uint32_t k = 0; k < n && k < 512 && 8 + 32 * (k + 1) <= f->size && o.p.hds < 64; k++) {
            const uint8_t *e = f->data + 8 + 32 * k;
            uint32_t at = be32(e + 20), size = be32(e + 24);
            if (be32(e + 4) != 0x424F5244 || !size || at > f->size || size > f->size - at) continue;
            hd.hash[0] = be32(e); hd.hash[1] = 0x424F5244;
            hd.w = (uint16_t)(be32(e + 12) >> 16); hd.h = (uint16_t)be32(e + 12);
            hd.fmt = (uint16_t)(be32(e + 16) >> 16); hd.mips = (uint16_t)be32(e + 16);
            hd.offset = out_put(&o, f->data + at, size);
            hd.size = size;
            o.hd[o.p.hds++] = hd;
         }
         continue;
      }
      uint32_t tag, l = ws_stem(f->name);
      WsPic px;
      // a mod that has another picture for the game's own board: that one is for every level (tag 0)
      if (ws_is_pic(f) && (ws_level(f->name, l, &tag) || (l == 12 && !strncmp(f->name, "checkpoint_a", 12) && !(tag = 0))) && pic_open(&px, f->data, f->size)) {
         hd.hash[0] = tag; hd.hash[1] = 0x424F5244;
         hd.w = (uint16_t)px.w; hd.h = (uint16_t)px.h; hd.fmt = (uint16_t)px.fmt;
         out_hd(&o, &hd, &px);
         free(px.own);
      }
   }
   int many = (int)o.p.hds;
   return !out_end(&o) ? -1 : many;
}
static int free_number(int fam) // of a character, 0: none left
{
   for (int n = WS_FIRST; n <= WS_LAST; n++) {
      int used = 0;
      for (int i = 0; i < port_ws_count; i++) used |= port_ws_mine[i].kind == WS_KIND_SKIN && (int)port_ws_mine[i].fam == fam && (int)port_ws_mine[i].num == n;
      if (!used) return n;
   }
   return 0;
}
static int skins_there(void) { int n = 0; for (int i = 0; i < port_ws_count; i++) n += port_ws_mine[i].kind == WS_KIND_SKIN && !port_ws_mine[i].off; return n; }
static int mine_add(const char *tmp, const char *name) // the pack is complete: from now on it is on the card
{
   char path[200];
   WsPack p;
   ws_path(path, sizeof(path), name);
   FILE *f = fopen(tmp, "rb");
   int ok = f && pack_head(f, &p);
   if (f) fclose(f);
   if (!ok || port_ws_count >= WS_PACKS) { remove(tmp); return 0; }
   remove(path);
   if (rename(tmp, path)) { remove(tmp); return 0; }
   mine_from(&port_ws_mine[port_ws_count], &p, name);
   port_ws_mine[port_ws_count].fresh = 1;
   __sync_synchronize();
   port_ws_count++;
   port_shop.restart = 1;
   return 1;
}
static int job_do(void) // JOB_*
{
   const ShopMod *m = &sJobMod;
   const ShopFile *f = &sJobFile;
   char url[120], path[200], tmp[200], name[80], sum[33];
   Got a;
   if (f->rar) return JOB_RAR;
   if (f->size > FILE_MOST) return JOB_BIG;
   if (port_ws_count >= WS_PACKS) return JOB_FULL;
   snprintf(url, sizeof(url), "%s/dl/%u", sTest ? SHOP_TEST : SHOP_HOST, (unsigned)f->id);
   ws_say("%s (%u): %s, %u bytes", m->name, (unsigned)m->id, f->name, (unsigned)f->size);
   int r = shop_ask(url, f->size, f->size + 64, 1, &a);
   if (r != 200 || !a.p) { free(a.p); return r < 0 ? JOB_NO_NET : JOB_DAMAGED; }
   port_shop.job = JOB_BUILDING;
   md5((const uint8_t *)a.p, a.n, sum);
   for (int i = 0; i < 32; i++) if (sum[i] != (f->md5[i] >= 'A' && f->md5[i] <= 'F' ? f->md5[i] + 32 : f->md5[i])) { ws_say("not the file GameBanana says it is: %s and %s", sum, f->md5); free(a.p); return JOB_DAMAGED; }
   static WsFiles in;
   int how = ws_unpack((const uint8_t *)a.p, a.n, &in), made = 0, result = JOB_NOTHING;
   free(a.p);
   if (how != WS_OK) { ws_free(&in); return how == WS_RAR ? JOB_RAR : JOB_DAMAGED; }
   ws_path(path, sizeof(path), NULL);
   mkdir(path, 0777);
   WsPack about;
   memset(&about, 0, sizeof(about));
   about.mod = m->id; about.download = f->id;
   memcpy(about.name, m->name, sizeof(about.name));
   memcpy(about.maker, m->maker, sizeof(m->maker));
   uint32_t bn = 0, ln = 0;
   WsGroup g[8];
   int n = ws_groups(&in, g), named = 0;
   static WsFiles one;
   char who[40];
   if (!n) { while (named < 16 && ws_named(&in, named, &one, who, sizeof(who))) named++; n = named; }
   ws_say("%d files, %d characters", in.count, n);
   uint8_t *bones = n ? card_file("bones.bin", &bn) : NULL, *lobby = n ? card_file("lobby.bin", &ln) : NULL;
   if (n && (!bones || !lobby)) { ws_say("bones.bin or lobby.bin is not on the card"); result = JOB_PARTS; }
   for (int i = 0; bones && lobby && i < n && !port_closing; i++) {
      about.inside = (uint32_t)i;
      const WsFiles *from = &in;
      WsGroup *to = &g[named ? 0 : i];
      if (named) {
         from = &one;
         memset(about.name, 0, sizeof(about.name));
         if (!ws_named(&in, i, &one, who, sizeof(who)) || !ws_groups(&one, g)) continue;
         snprintf(about.name, sizeof(about.name), "%s - %.*s", who, (int)sizeof(about.name) - 5 - (int)strlen(who), m->name);
      }
      int num = free_number(to->fam);
      if (!num || skins_there() >= WS_CHARACTERS || port_ws_count >= WS_PACKS) { result = JOB_FULL; break; }
      char id[40];
      snprintf(id, sizeof(id), "%u.%d", (unsigned)f->id, i);
      snprintf(name, sizeof(name), "%u_%u_%d.skin", (unsigned)m->id, (unsigned)f->id, i);
      ws_path(tmp, sizeof(tmp), "making.tmp");
      if (!ws_skin(from, to, num, ws_hash(id, (uint32_t)strlen(id)) | 1, tmp, bones, bn, lobby, ln, &about)) { ws_say("character %d cannot be made", i); remove(tmp); if (result == JOB_NOTHING) result = JOB_CARD; continue; }
      port_shop.made = made + 1;
      if (mine_add(tmp, name)) made++; else result = JOB_CARD;
   }
   free(bones);
   free(lobby);
   if (!n) {
      snprintf(name, sizeof(name), "%u_%u_b.skin", (unsigned)m->id, (unsigned)f->id);
      ws_path(tmp, sizeof(tmp), "making.tmp");
      about.inside = 0;
      int k = ws_boards(&in, f->id | 1, tmp, &about);
      ws_say("%d standees", k);
      if (k > 0) { if (mine_add(tmp, name)) made = 1; else result = JOB_CARD; }
      else { remove(tmp); if (k < 0) result = JOB_CARD; }
   }
   ws_free(&in);
   port_shop.made = made;
   return made ? JOB_DONE : result;
}

int port_shop_hush(void) // the HOME Menu opens (port_paused is set already): how long it took to lie still, in ms, -1: it does not
{
   if (!sAwake) return 0;
   sHush = 1;
   int s = sSock;
   if (s >= 0) shutdown(s, SHUT_RDWR); // or it waits for the other side
   for (int i = 0; i < 160; i++) { if (!sAwake) return i * 5; OSSleepTicks(OSMillisecondsToTicks(5)); }
   return -1;
}
static int shop_main(int argc, const char **argv)
{
   (void)argc; (void)argv;
   if (!port_shop.list) list_last();
   while (!port_closing) {
      shop_hold();
      uint32_t mod = sWantFiles;
      if (!sWantList && !sWantJob && !mod && !sPicWant[0].pic[0]) OSSleepTicks(OSMillisecondsToTicks(30));
      if (!shop_connect()) {
         if (sWantJob) { sWantJob = 0; port_shop.job = JOB_NO_NET; }
         if (sWantList) { sWantList = 0; port_shop.state = SHOP_NO_NET; }
         OSSleepTicks(OSMillisecondsToTicks(500));
         continue;
      }
      if (sWantJob) { int r = job_do(); __sync_synchronize(); port_shop.job = r; sWantJob = 0; ws_say("done: %d, %d made", r, port_shop.made); continue; }
      if (mod) { files_read(mod); if (sWantFiles == mod) sWantFiles = 0; continue; }
      int read = shop_pic_read();
      if (sWantList) { if (!list_page()) sWantList = 0; }
      else if (!read) OSSleepTicks(OSMillisecondsToTicks(30));
   }
   return 0;
}
void port_shop_open(void)
{
   static int runs;
   static OSTime last;
   if (!runs) {
      OSInitMutex(&sShopLock);
      if (!OSCreateThread(&sShopThread, (OSThreadEntryPointFn)shop_main, 0, NULL, sShopStack + sizeof(sShopStack), sizeof(sShopStack), 28, OS_THREAD_ATTRIB_AFFINITY_CPU0)) return;
      runs = 1;
      OSSetThreadName(&sShopThread, "Rayman Workshop");
      OSResumeThread(&sShopThread);
   }
   if (port_shop.state == SHOP_BUSY || (port_shop.state == SHOP_OK && OSGetSystemTime() - last < (OSTime)OSSecondsToTicks(300))) return;
   last = OSGetSystemTime();
   port_shop.state = SHOP_BUSY;
   __sync_synchronize();
   sWantList = 1;
}
int port_shop_rows(int tab) { shop_watch(); const ShopList *l = port_shop.list; return tab == SHOP_MINE ? port_ws_count : l ? l->rows[tab] : 0; }
const ShopMod *port_shop_mod(int tab, int row)
{
   const ShopList *l = port_shop.list;
   return tab == SHOP_MINE || !l || row < 0 || row >= l->rows[tab] ? NULL : &l->mod[l->row[tab][row]];
}
const ShopFiles *port_shop_files(const ShopMod *m)
{
   const ShopFiles *f = sFilesNow;
   static OSTime failed;
   if (f && f->mod == m->id) {
      if (f->state == SHOP_OK) return f;
      if (!failed) failed = OSGetSystemTime();
      if (OSGetSystemTime() - failed < (OSTime)OSSecondsToTicks(5)) return f;
   }
   failed = 0;
   sWantFiles = m->id;
   return NULL;
}
int port_shop_have(uint32_t mod, uint32_t file) { for (int i = 0; i < port_ws_count; i++) if (port_ws_mine[i].mod == mod && (!file || port_ws_mine[i].download == file) && !port_ws_mine[i].off) return 1; return 0; }
void port_shop_get(const ShopMod *m, const ShopFile *f)
{
   if (sWantJob) return;
   int back = 0;
   for (int i = 0; i < port_ws_count; i++) if (port_ws_mine[i].download == f->id && port_ws_mine[i].off) { port_shop_toggle(i); back++; } // it is still there
   if (back) { port_shop.jobFile = f->id; port_shop.made = back; port_shop.job = JOB_DONE; return; }
   if (port_shop_have(m->id, f->id)) return;
   sJobMod = *m;
   sJobFile = *f;
   port_shop.jobFile = f->id;
   port_shop.got = port_shop.made = 0;
   port_shop.size = f->size;
   port_shop.job = JOB_LOADING;
   __sync_synchronize();
   sWantJob = 1;
}
// The game may be reading the pack: it goes at the next start. Until then it can be put back
void port_shop_toggle(int i)
{
   char path[200], name[90];
   if (i < 0 || i >= port_ws_count) return;
   snprintf(name, sizeof(name), "%.79s.off", port_ws_mine[i].path);
   ws_path(path, sizeof(path), name);
   if (port_ws_mine[i].off) { remove(path); port_ws_mine[i].off = 0; }
   else { FILE *f = fopen(path, "wb"); if (!f) return; fclose(f); port_ws_mine[i].off = 1; }
   int change = 0;
   for (int k = 0; k < port_ws_count; k++) change |= port_ws_mine[k].fresh != port_ws_mine[k].off;
   port_shop.restart = change;
}
