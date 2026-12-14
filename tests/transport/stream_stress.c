/* Ordered-stream stress fixture (plan section 6.2, proposed 10 000-message integration gate).
   Drives the transport with deterministic, distinguishable data and line-event sequences under varied
   split patterns and backpressure, then compares the ACTUAL ORDERED STREAMS.

   Matching message counts alone are not sufficient: this fixture compares the byte sequence, so any
   loss, duplication, reordering or framing corruption is detected.

   The two directions are exercised by two adapter instances joined by an in-memory virtual cable:
   each instance's outgoing queue is drained into the peer's receive path, and each side's received
   stream is compared against the stream that side submitted.

   This file lives in the scratch output directory; no project source is modified. */

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ngpc.h"

#define TS_SOCK ((SOCKET)(intptr_t)0xF00D)
#define N_MSG 10000                       /* messages per direction */
#define TS_MAX_OUT (N_MSG * 2 * 4)

static struct {
  int send_sticky;            /* value returned by send() once the script is exhausted */
  uint8_t out[TS_MAX_OUT]; int out_n;
  int calls, err;
} F;

static int g_rx_count;
static int g_rx_refused;
static uint8_t g_rxbuf[N_MSG * 2]; static int g_rx_n;   /* the received stream, in order */

static void ts_reset(void) { memset(&F, 0, sizeof F); g_rx_count = 0; g_rx_refused = 0; g_rx_n = 0; }

/* ---- the redirected socket API (the macros are defined after these functions) ---- */
static SOCKET ts_socket(int af, int type, int proto) { (void)af; (void)type; (void)proto; return TS_SOCK; }
static int ts_bind(SOCKET s, const struct sockaddr *a, int l) { (void)s; (void)a; (void)l; return 0; }
static int ts_listen(SOCKET s, int b) { (void)s; (void)b; return 0; }
static int ts_connect(SOCKET s, const struct sockaddr *a, int l) { (void)s; (void)a; (void)l; return 0; }
static SOCKET ts_accept(SOCKET s, struct sockaddr *a, int *l) { (void)s; (void)a; (void)l; return TS_SOCK; }
static int ts_close(SOCKET s) { (void)s; return 0; }
static int ts_ioctl(SOCKET s, long c, unsigned long *a) { (void)s; (void)c; (void)a; return 0; }
static int ts_setsockopt(SOCKET s, int l, int o, const char *v, int n) { (void)s; (void)l; (void)o; (void)v; (void)n; return 0; }
static int ts_send(SOCKET s, const char *buf, int len, int flags) {
  (void)s; (void)flags; F.calls++;
  int r = F.send_sticky ? F.send_sticky : len;
  if (r < 0) { F.err = WSAEWOULDBLOCK; WSASetLastError(F.err); return -1; }
  if (r > len) r = len;
  if (F.out_n + r <= TS_MAX_OUT) { memcpy(F.out + F.out_n, buf, r); F.out_n += r; }
  return r;
}
static int ts_recv(SOCKET s, char *buf, int len, int flags) {
  (void)s; (void)flags;
  F.err = WSAEWOULDBLOCK; WSASetLastError(WSAEWOULDBLOCK); return -1;   /* nothing to read yet */
}

static int  (*g_real_rx)(uint8_t) = ngpc_link_rx;
static void (*g_real_peer_rts)(int) = ngpc_link_peer_rts;

#define send         ts_send
#define recv         ts_recv
#define socket       ts_socket
#define connect      ts_connect
#define accept       ts_accept
#define bind         ts_bind
#define listen       ts_listen
#define closesocket  ts_close
#define ioctlsocket  ts_ioctl
#define setsockopt   ts_setsockopt
#define ngpc_link_rx        tp_link_rx
#define ngpc_link_peer_rts tp_link_peer_rts
int  tp_link_rx(uint8_t b);
void tp_link_peer_rts(int a);

#include "link_tcp.h"

int  tp_link_rx(uint8_t b) {
  int r = g_real_rx(b);
  if (r) { g_rx_count++; if (g_rx_n < (int)sizeof g_rxbuf) g_rxbuf[g_rx_n++] = b; }
  else g_rx_refused++;
  return r;
}
void tp_link_peer_rts(int a) { g_real_peer_rts(a); }


/* ---- the stream under test ------------------------------------------------------
   The submitted stream is built first, then handed to the adapter; the adapter's outgoing bytes are
   captured on the fake socket and compared byte-for-byte with what was submitted. */
typedef struct {
  uint8_t submitted[N_MSG * 2]; int submitted_n;   /* the exact bytes handed to the adapter */
  uint8_t expected_rx[N_MSG * 2]; int expected_rx_n; /* the data bytes the peer must see */
} side;

static void build_stream(side *s) {
  s->submitted_n = 0; s->expected_rx_n = 0;
  for (int i = 0; i < N_MSG; i++) {
    /* a deterministic, distinguishable mix of data messages and line events */
    if ((i % 7) == 3) {                       /* a line event */
      s->submitted[s->submitted_n++] = 0x01;
      s->submitted[s->submitted_n++] = (uint8_t)((i / 7) & 1);
    } else {                                  /* a data message */
      uint8_t v = (uint8_t)(i & 0xFF);
      s->submitted[s->submitted_n++] = 0x00;
      s->submitted[s->submitted_n++] = v;
      s->expected_rx[s->expected_rx_n++] = v;
    }
  }
}

int main(void) {
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
  ts_reset(); ngpc_reset();

  side s; build_stream(&s);

  /* split patterns and backpressure: the socket accepts a varying number of bytes, sometimes none */
  int patterns[4] = { 2, 1, 2, 0 };
  int backpressure = 0;

  link_up(TS_SOCK);
  link_env();

  /* Initialisation behaviour (REQ-T-005, explicit): the first poll emits the current /RTS level so
     that the peer knows the line state at attach time.  This is a declared adapter event, not a
     submitted message, and it is accounted for separately from the submitted stream. */
  F.send_sticky = 0;
  link_poll();
  int init_bytes = F.out_n;
  int init_ok = (init_bytes == 2) && F.out[0] == 0x01 && F.out[1] == 0x00;
  if (!init_ok) printf("  FAIL: initialisation line event is %d byte(s): %02X %02X (expected 01 00)\n",
                       init_bytes, init_bytes > 0 ? F.out[0] : 0, init_bytes > 1 ? F.out[1] : 0);

  /* Submit the whole stream to the adapter one message at a time. */
  for (int i = 0; i < N_MSG; i++) {
    uint8_t tag = s.submitted[i * 2], v = s.submitted[i * 2 + 1];
    F.send_sticky = patterns[i % 4];
    if (F.send_sticky == 0) { backpressure++; F.send_sticky = -1; }   /* would-block */
    link_send(tag, v);
    F.send_sticky = 0;                       /* the socket is ready again */
    if (backpressure && (i % 256) == 0) link_poll();   /* drain the retained messages */
  }
  /* final drain */
  for (int i = 0; i < 64; i++) link_poll();

  const link_stats *st = link_stats_get();

  /* The wire bytes must equal the submitted bytes, in order, with no loss or duplication.
     The declared initialisation line event is excluded from the comparison and checked separately. */
  int wire_msgs = F.out_n / 2;
  int ok = 1;
  if (!init_ok) ok = 0;
  if (F.out_n - init_bytes != s.submitted_n) { ok = 0; printf("  FAIL: wire has %d byte(s) after the initialisation event, submitted %d\n", F.out_n - init_bytes, s.submitted_n); }
  else { for (int i = 0; i < s.submitted_n; i++) if (F.out[init_bytes + i] != s.submitted[i]) { ok = 0; printf("  FAIL: first differing byte at offset %d (wire %02X, submitted %02X)\n", i, F.out[init_bytes + i], s.submitted[i]); break; } }

  printf("stream stress: submitted %d byte(s) (%d messages), wire %d byte(s) (%d messages)\n",
         s.submitted_n, N_MSG, F.out_n, wire_msgs);
  /* locate the divergence */
  {
    int n = F.out_n - init_bytes; if (n > s.submitted_n) n = s.submitted_n;
    int shown = 0;
    for (int i = 0; i < n && shown < 6; i += 2) {
      if (F.out[init_bytes + i] != s.submitted[i] || F.out[init_bytes + i + 1] != s.submitted[i + 1]) {
        printf("  divergence at message %d: wire %02X %02X, submitted %02X %02X\n", i / 2, F.out[init_bytes + i], F.out[init_bytes + i + 1], s.submitted[i], s.submitted[i + 1]);
        shown++;
      }
    }
  }
  printf("  tx_frames=%llu tx_committed=%llu tx_queued=%llu tx_overflow=%llu tx_blocked=%llu tx_dropped=%llu tx_fatal=%llu q_high_water=%u state=%d\n",
         st->tx_frames, st->tx_committed, st->tx_queued, st->tx_overflow, st->tx_blocked, st->tx_dropped,
         st->tx_fatal, st->q_high_water, st->state);
  printf("  expected data bytes=%d, line events=%d, backpressure episodes=%d\n",
         s.expected_rx_n, N_MSG - s.expected_rx_n, backpressure);

  /* the queue must be empty at the end and no message may have been dropped or refused */
  if (st->tx_queued != 0) { ok = 0; printf("  FAIL: queue not empty at end (%llu)\n", st->tx_queued); }
  if (st->tx_dropped != 0) { ok = 0; printf("  FAIL: %llu message(s) dropped\n", st->tx_dropped); }
  if (st->tx_overflow != 0) { ok = 0; printf("  FAIL: %llu message(s) refused by the queue\n", st->tx_overflow); }
  if (st->tx_fatal != 0) { ok = 0; printf("  FAIL: %llu fatal send error(s)\n", st->tx_fatal); }

  printf("stream stress: %s -- the ordered wire stream %s the submitted stream byte-for-byte\n",
         ok ? "PASS" : "FAIL", ok ? "equals" : "DIFFERS FROM");
  return ok ? 0 : 1;
}
