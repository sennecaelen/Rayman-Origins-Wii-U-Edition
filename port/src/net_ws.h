// WebSocket for online co-op (net.c): the same packets as over UDP, each as one binary message, through an ordinary web
// address. "ws://", not "wss://": the console's own TLS does not get along with today's web servers.
#include <errno.h>
#include <fcntl.h>
#include <netinet/tcp.h>
#include <sys/select.h>

static int sWs;              // the server is a web address
static char sWsPath[40];     // before /room/ABCD
static int sWsSock = -1;
static uint8_t sWsOut[4096], sWsIn[4096];
static int sWsOutLen, sWsInLen;
static uint32_t sWsMask, sWsDropped;

static void ws_close(const char *why)
{
   if (sWsSock < 0) return;
   close(sWsSock);
   sWsSock = -1;
   sWsOutLen = sWsInLen = 0;
   WHBLogPrintf("[net] connection closed: %s", why);
}

static void ws_flush(void)
{
   if (sWsSock < 0 || !sWsOutLen) return;
   int n = send(sWsSock, sWsOut, sWsOutLen, MSG_DONTWAIT);
   if (n > 0) memmove(sWsOut, sWsOut + n, sWsOutLen -= n);
   else if (n < 0 && errno != EWOULDBLOCK && errno != EAGAIN) ws_close("can't send");
}

// One message. When the line is stuck it is left out: a later one holds all that the other does not have yet.
static void ws_frame(int op, const uint8_t *p, int n)
{
   ws_flush();
   if (sWsSock < 0) return;
   if (sWsOutLen + n + 8 > (int)sizeof(sWsOut) || (sWsOutLen > 1400 && op == 2)) { sWsDropped++; return; }
   uint8_t *o = sWsOut + sWsOutLen, mask[4];
   *o++ = 0x80 | op;
   if (n < 126) *o++ = 0x80 | n;
   else { *o++ = 0x80 | 126; *o++ = n >> 8; *o++ = n & 255; }
   sWsMask = sWsMask * 1664525u + 1013904223u;
   put32(mask, sWsMask);
   memcpy(o, mask, 4); o += 4;
   for (int i = 0; i < n; i++) *o++ = p[i] ^ mask[i & 3];
   sWsOutLen = o - sWsOut;
   ws_flush();
}

// The next message, or 0. Answers pings; a text or broken-up message is not for us.
static int ws_get(uint8_t *out, int max)
{
   for (;;) {
      if (sWsSock < 0) return 0;
      if (sWsInLen >= 2) {
         int op = sWsIn[0] & 15, n = sWsIn[1] & 127, h = 2;
         if (n == 126) { h = 4; n = sWsInLen >= 4 ? sWsIn[2] << 8 | sWsIn[3] : 0; }
         if ((sWsIn[1] & 0x80) || (sWsIn[1] & 127) == 127 || h + n > (int)sizeof(sWsIn)) { ws_close("not understood"); return 0; }
         if (sWsInLen >= h && sWsInLen >= h + n) {
            int whole = sWsIn[0] >> 7, got = 0;
            if (op == 8) { ws_close("by the server"); return 0; }
            if (op == 9 && n < 126) ws_frame(10, sWsIn + h, n);
            if (op == 2 && whole && n <= max) { memcpy(out, sWsIn + h, n); got = n; }
            memmove(sWsIn, sWsIn + h + n, sWsInLen -= h + n);
            if (got) return got;
            continue;
         }
      }
      int n = recv(sWsSock, sWsIn + sWsInLen, sizeof(sWsIn) - sWsInLen, MSG_DONTWAIT);
      if (n > 0) { sWsInLen += n; continue; }
      if (n == 0) ws_close("by the other side");
      else if (errno != EWOULDBLOCK && errno != EAGAIN) ws_close("can't receive");
      return 0;
   }
}

static int ws_wait(int sock, int writing, int ms)
{
   for (; ms > 0 && !port_closing && sInRoom; ms -= 50) {
      fd_set s;
      struct timeval t = {0, 50000};
      FD_ZERO(&s);
      FD_SET(sock, &s);
      if (select(sock + 1, writing ? NULL : &s, writing ? &s : NULL, NULL, &t) > 0) return 1;
   }
   return 0;
}

static int ws_open(void)
{
   int one = 1, sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP), n = 0;
   if (sock < 0) return 0;
   setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one)); // each frame goes at once
   fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
   int r = connect(sock, (struct sockaddr *)&sServer, sizeof(sServer));
   if (r < 0 && errno != EINPROGRESS && errno != EWOULDBLOCK) { WHBLogPrintf("[net] no connection: %d", errno); close(sock); return 0; }
   int e = 0;
   socklen_t len = sizeof(e);
   if (!ws_wait(sock, 1, 6000) || (getsockopt(sock, SOL_SOCKET, SO_ERROR, &e, &len) == 0 && e)) { WHBLogPrintf("[net] no connection (%d)", e); close(sock); return 0; }
   static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
   char key[25], room[7], text[420];
   sWsMask = sToken ^ (uint32_t)OSGetTime();
   for (int i = 0; i < 24; i++) { sWsMask = sWsMask * 1664525u + 1013904223u; key[i] = abc[sWsMask >> 26]; }
   key[21] = 'A'; key[22] = key[23] = '='; key[24] = 0; // 16 bytes
   memcpy(room, sRoom, 6);
   room[6] = 0;
   room[strcspn(room, " ")] = 0;
   int want = snprintf(text, sizeof(text), "GET %s/room/%s HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                       "Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nUser-Agent: Wii-U-Edition\r\n\r\n", sWsPath, room, sHost, key);
   if (send(sock, text, want, 0) != want) { close(sock); return 0; }
   char *end = NULL;
   while (n < (int)sizeof(sWsIn) - 1 && !end && ws_wait(sock, 0, 6000)) {
      r = recv(sock, sWsIn + n, sizeof(sWsIn) - 1 - n, MSG_DONTWAIT);
      if (r <= 0) break;
      sWsIn[n += r] = 0;
      end = strstr((char *)sWsIn, "\r\n\r\n");
   }
   if (!end || strncmp((char *)sWsIn, "HTTP/1.1 101", 12)) { // 301: the site sends http on to https
      WHBLogPrintf("[net] the server says: %.*s", n ? (int)strcspn((char *)sWsIn, "\r\n") : 7, n ? (char *)sWsIn : "nothing");
      close(sock);
      return 0;
   }
   end += 4;
   sWsInLen = n - (int)(end - (char *)sWsIn);
   memmove(sWsIn, end, sWsInLen);
   sWsOutLen = 0;
   sWsSock = sock;
   WHBLogPrintf("[net] connected to ws://%s:%d%s/room/%s", sHost, sPort, sWsPath, room);
   return 1;
}
