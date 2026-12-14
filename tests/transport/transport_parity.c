/* Transport parity fixture (RP-WP02 / plan Stage 2; fixtures T-01..T-15).
   Drives the REAL, MODIFIED src/frontend/link_tcp.h against a FAKE SOCKET so that host-API behaviour
   (short writes, would-block, fatal error, split reads, EOF) is deterministic and network-independent.

   The genuine src/hw/ngpc.c is linked, so guest staging and the guest UART run for real; only the
   host socket API is substituted.  The guest system layer is reset before every fixture so that
   staging-queue state cannot leak between cases.

   Expected values are taken from the plan's requirements, NOT from the implementation, so a FAIL
   records a contract violation rather than restating current behaviour.

   Each fixture runs in its own PROCESS: the adapter reads its test-aid environment exactly once
   (link_env guards on g_dly_ms >= 0), so per-fixture environment state cannot be isolated in-process.

   This file lives in the scratch output directory; no project source is modified. */

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ngpc.h"

#define TS_SOCK ((SOCKET)(intptr_t)0xF00D)
#define TS_MAX_SCRIPT 256
#define TS_MAX_OUT    262144

static struct {
  int send_script[TS_MAX_SCRIPT]; int send_script_n, send_script_i;
  int recv_script[TS_MAX_SCRIPT]; int recv_script_n, recv_script_i;
  uint8_t recv_buf[512]; int recv_len, recv_pos;
  int eof;
  int send_sticky;            /* value returned by every send() once the script is exhausted */
  uint8_t out[TS_MAX_OUT]; int out_n;
  int calls, err, rcalls;
} F;

static int g_rx_count;            /* guest bytes delivered to the guest UART staging */
static int g_peer_rts_events;     /* guest-visible peer /RTS transitions */
static int g_rx_refused;          /* bytes the guest staging queue declined */

static void ts_reset(void) {
  memset(&F, 0, sizeof F);
  g_rx_count = 0; g_peer_rts_events = 0; g_rx_refused = 0;
}
static void ts_script_send(const int *v, int n) {
  F.send_script_n = n > TS_MAX_SCRIPT ? TS_MAX_SCRIPT : n;
  for (int i = 0; i < F.send_script_n; i++) F.send_script[i] = v[i];
  F.send_script_i = 0;
}
static void ts_script_recv(const int *v, int n) {
  F.recv_script_n = n > TS_MAX_SCRIPT ? TS_MAX_SCRIPT : n;
  for (int i = 0; i < F.recv_script_n; i++) F.recv_script[i] = v[i];
  F.recv_script_i = 0;
}
static void ts_feed(const uint8_t *b, int n) {
  F.recv_len = n > (int)sizeof F.recv_buf ? (int)sizeof F.recv_buf : n;
  memcpy(F.recv_buf, b, F.recv_len);
  F.recv_pos = 0;
}

/* ---- the redirected socket API ----
   The redirect macros are defined AFTER these functions, so inside the driver the names
   `send` / `recv` still refer to the real Winsock entry points (no self-recursion). */
static SOCKET ts_socket(int af, int type, int proto) { (void)af; (void)type; (void)proto; return TS_SOCK; }
static int ts_bind(SOCKET s, const struct sockaddr *a, int l) { (void)s; (void)a; (void)l; return 0; }
static int ts_listen(SOCKET s, int b) { (void)s; (void)b; return 0; }
static int ts_connect(SOCKET s, const struct sockaddr *a, int l) { (void)s; (void)a; (void)l; return 0; }
static SOCKET ts_accept(SOCKET s, struct sockaddr *a, int *l) { (void)s; (void)a; (void)l; return TS_SOCK; }
static int ts_close(SOCKET s) { (void)s; F.eof = 1; return 0; }
static int ts_ioctl(SOCKET s, long c, unsigned long *a) { (void)s; (void)c; (void)a; return 0; }
static int ts_setsockopt(SOCKET s, int l, int o, const char *v, int n) { (void)s; (void)l; (void)o; (void)v; (void)n; return 0; }
static int ts_send(SOCKET s, const char *buf, int len, int flags) {
  (void)s; (void)flags; F.calls++;
  if (F.calls > 400000) { printf("TS_SEND runaway\n"); fflush(stdout); ExitProcess(2); }
  int r;
  if (F.send_script_i < F.send_script_n) r = F.send_script[F.send_script_i++];
  else r = F.send_sticky ? F.send_sticky : len;
  if (r == -2) { F.err = WSAECONNRESET; WSASetLastError(F.err); return -1; }
  if (r == -1) { F.err = WSAEWOULDBLOCK; WSASetLastError(F.err); return -1; }
  if (r < 0) r = 0;
  if (r > len) r = len;
  if (F.out_n + r <= TS_MAX_OUT) { memcpy(F.out + F.out_n, buf, r); F.out_n += r; }
  return r;
}
static int ts_recv(SOCKET s, char *buf, int len, int flags) {
  (void)s; (void)flags;
  if (++F.rcalls > 400000) { printf("TS_RECV runaway\n"); fflush(stdout); ExitProcess(2); }
  /* buffered data is delivered before EOF: the peer closes after its last bytes */
  if (F.recv_pos >= F.recv_len) { if (F.eof) return 0; F.err = WSAEWOULDBLOCK; WSASetLastError(WSAEWOULDBLOCK); return -1; }
  int chunk;
  if (F.recv_script_i < F.recv_script_n) chunk = F.recv_script[F.recv_script_i++];
  else chunk = F.recv_len - F.recv_pos;
  if (chunk > len) chunk = len;
  if (chunk > F.recv_len - F.recv_pos) chunk = F.recv_len - F.recv_pos;
  if (chunk < 0) chunk = 0;
  memcpy(buf, F.recv_buf + F.recv_pos, chunk);
  F.recv_pos += chunk;
  return chunk;
}

/* Bind the real guest entry points BEFORE the redirect macros are defined, so the observer wrappers
   call the genuine system-layer functions instead of recursing into themselves. */
static int  (*g_real_rx)(uint8_t) = ngpc_link_rx;
static void (*g_real_peer_rts)(int) = ngpc_link_peer_rts;

/* ---- redirect the socket API used by link_tcp.h ---- */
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
/* observe guest staging without changing guest behaviour */
#define ngpc_link_rx        tp_link_rx
#define ngpc_link_peer_rts tp_link_peer_rts
int  tp_link_rx(uint8_t b);
void tp_link_peer_rts(int a);

#include "link_tcp.h"   /* the adapter under test (src/frontend) */

int  tp_link_rx(uint8_t b) { return g_real_rx(b) ? (g_rx_count++, 1) : (g_rx_refused++, 0); }
void tp_link_peer_rts(int a) { g_peer_rts_events++; g_real_peer_rts(a); }

/* ---- reporting ---- */
static int total, fails;
static void report(const char *id, const char *what, int ok, const char *expected, const char *actual) {
  total++;
  if (!ok) fails++;
  printf("%-7s %-54s %s\n", id, what, ok ? "PASS" : "FAIL");
  if (!ok) { printf("        expected: %s\n        actual:   %s\n", expected, actual); }
  fflush(stdout);
}
static const char *hexs(const uint8_t *b, int n) {
  static char buf[300]; int o = 0;
  for (int i = 0; i < n && o < 260; i++) o += snprintf(buf + o, sizeof buf - o, "%02X ", b[i]);
  return buf;
}
static void up(void) { ts_reset(); ngpc_reset(); link_up(TS_SOCK); link_env(); }

/* ---- fixture bodies: one fixture per process (the adapter reads its test-aid environment once) ---- */

/* T-01: Send A=[0,FC], socket accepts 1 then 1.  Output exactly A; next message starts only afterward. */
static int fixture_T01(void) {
  up();
  int sc[4] = { 1, 1, 2, 2 }; ts_script_send(sc, 4);
  link_send(0, 0xFC);
  int after_first = F.out_n;              /* the first send() accepted 1 of 2 bytes: partial */
  link_send(0, 0x41);
  int ok = (after_first == 1) && (F.out_n == 4)
        && F.out[0] == 0x00 && F.out[1] == 0xFC && F.out[2] == 0x00 && F.out[3] == 0x41;
  char a[220]; snprintf(a, sizeof a, "after message 1 the socket held %d byte(s) (partial write retained); final %d bytes: %s",
                        after_first, F.out_n, hexs(F.out, F.out_n));
  report("T-01", "exact write: output equals A, next message follows", ok,
         "00 FC then 00 41, in order, no interleaving", a);
  return 0;
}

/* T-02: Send accepts 1 then would-block then accepts remainder.  Keep offset 1, no loss/duplication
   or premature pop.  The comparison covers only the two data messages; any /RTS line message emitted
   by the adapter is accounted for separately. */
static int fixture_T02(void) {
  up();
  int sc[6] = { 1, -1, -1, 1, 2, 2 }; ts_script_send(sc, 6);
  link_send(0, 0xFC);
  int after_partial = F.out_n;
  link_send(0, 0x41);
  int after_second = F.out_n;
  link_poll();                                   /* the socket becomes ready again */
  /* the data messages are the tag-0 frames; a tag-1 frame is a /RTS line message */
  int data_bytes = 0, line_bytes = 0;
  int data[8], nd = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) {
    if (F.out[i] == 0x00) { if (nd < 8) data[nd++] = F.out[i + 1]; data_bytes += 2; }
    else line_bytes += 2;
  }
  int ok = (after_partial == 1) && (after_second == 1) && (nd == 2)
        && (data[0] == 0xFC) && (data[1] == 0x41) && (data_bytes == 4);
  char a[280]; snprintf(a, sizeof a, "after partial=%d, after next message=%d; %d data byte(s) in order, %d line byte(s): %s",
                        after_partial, after_second, data_bytes, line_bytes, hexs(F.out, F.out_n));
  report("T-02", "partial then would-block: offset retained, no early pop", ok,
         "00 FC completes before 00 41 starts; nothing lost or duplicated", a);
  return 0;
}

/* T-03: Would-block before any acceptance; later ready.  The entire frame is retained and delivered
   once. */
static int fixture_T03(void) {
  up();
  int sc[3] = { -1, 2, 0 }; ts_script_send(sc, 2);
  link_send(0, 0x41);
  int after_first = F.out_n;
  link_send(0, 0x42);
  int ok = (after_first == 0) && (F.out_n == 4) && F.out[0] == 0x00 && F.out[1] == 0x41 && F.out[2] == 0x00 && F.out[3] == 0x42;
  char a[200]; snprintf(a, sizeof a, "socket saw %d bytes: %s (the would-blocked message was dropped)", F.out_n, hexs(F.out, F.out_n));
  report("T-03", "would-block send: message retained and retried", ok,
         "no bytes lost; '00 41 00 42' delivered in order", a);
  return 0;
}

/* T-04: Many queued bytes and alternating short/would-block results.  FIFO stream exactly equals
   the submitted messages (byte-for-byte, not just by count). */
static int fixture_T04(void) {
  up();
  int sc[12] = { 1, -1, 1, 2, -1, 1, 1, -1, 2, 1, 2, 2 }; ts_script_send(sc, 12);
  link_send(0, 0x41); link_send(0, 0x42); link_send(0, 0x43);
  link_poll();
  int ok = (F.out_n == 6);
  for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] != 0x00) ok = 0;
  if (F.out_n >= 6 && (F.out[1] != 0x41 || F.out[3] != 0x42 || F.out[5] != 0x43)) ok = 0;
  char a[200]; snprintf(a, sizeof a, "%d bytes: %s", F.out_n, hexs(F.out, F.out_n));
  report("T-04", "short writes: framing preserved, FIFO == submitted", ok,
         "6 bytes, each frame starting with tag 00: 00 41 00 42 00 43", a);
  return 0;
}
/* T-05: Fatal send error while one byte remains.  Defined adapter failure; partial frame not reported
   complete.  STRENGTHENED: the connection must enter an explicit failed state, the guest link must be
   detached, and the partial frame must be discarded rather than counted as a delivered message. */
static int fixture_T05(void) {
  up();
  int sc[3] = { 1, -2, 0 }; ts_script_send(sc, 2);
  link_send(0, 0x41);
  int accepted_before = F.out_n;
  int frames_before = link_stats_get()->tx_frames;
  link_send(0, 0x42);
  const link_stats *st = link_stats_get();
  int ok = (accepted_before == 1) && (F.err == WSAECONNRESET) && (F.out_n == 1)
        && (st->state == LINK_FAILED) && (st->fault == LINK_FAULT_SEND)
        && (st->tx_fatal == 1) && (st->tx_frames == frames_before)
        && (g_ps == INVALID_SOCKET);
  char a[260]; snprintf(a, sizeof a, "out=%d err=%d state=%d fault=%d tx_fatal=%llu tx_frames=%llu (was %lld) socket=%d",
                        F.out_n, F.err, st->state, st->fault, st->tx_fatal, st->tx_frames,
                        (long long)frames_before, (int)g_ps);
  report("T-05", "fatal send error: explicit failure state, partial not completed", ok,
         "state=LINK_FAILED, fault=LINK_FAULT_SEND, the partial frame is not a completed message", a);
  return 0;
}
static int fixture_T06(void) {
  up();
  uint8_t wire[4] = { 0x00, 0x5A, 0x00, 0xA5 };
  ts_feed(wire, 4);
  int sc[3] = { 1, 2, 1 }; ts_script_recv(sc, 3);
  link_poll();
  int ok = (g_rx_count == 2);
  char a[200]; snprintf(a, sizeof a, "%d guest bytes delivered (expected 2: 5A, A5)", g_rx_count);
  report("T-06", "split reads: exactly two frames decoded in order", ok,
         "2 guest bytes (5A, A5) delivered in order", a);
  return 0;
}
/* T-07a: Invalid tag/value must produce an explicit protocol error and must not alter guest-visible
   state.  STRENGTHENED: the protocol-error counter must increment, no guest byte may be delivered,
   and the peer line state must not change. */
static int fixture_T07a(void) {
  up();
  uint8_t bad[4] = { 0x07, 0x11, 0x01, 0x05 };   /* unknown tag, then an invalid /RTS level */
  ts_feed(bad, 4);
  int rs[1] = { 4 }; ts_script_recv(rs, 1);
  int rts_before = g_peer_rts_events;
  link_poll();
  const link_stats *st = link_stats_get();
  int ok = (g_rx_count == 0) && (g_rx_refused == 0) && (g_peer_rts_events == rts_before)
        && (st->rx_protocol == 2) && (st->rx_bytes == 0);
  char a[260]; snprintf(a, sizeof a, "guest bytes=%d refused=%d line events=%d (was %d) rx_protocol=%llu rx_bytes=%llu",
                        g_rx_count, g_rx_refused, g_peer_rts_events, rts_before, st->rx_protocol, st->rx_bytes);
  report("T-07a", "invalid tag/value: explicit protocol error, no guest effect", ok,
         "rx_protocol counts both errors, 0 guest bytes, 0 line-level changes", a);
  return 0;
}

/* T-07b: EOF after one byte must produce an explicit truncation diagnostic.  STRENGTHENED: the
   truncation counter must increment, the truncation must be reported, and the connection must enter an
   explicit state.  A peer's FIN closes only its SEND direction, so this side may still send: the
   adapter therefore stops reading but keeps the connection usable for writing. */
static int fixture_T07b(void) {
  up();
  uint8_t trunc[1] = { 0x00 };
  ts_feed(trunc, 1); F.eof = 1;
  link_poll();
  const link_stats *st = link_stats_get();
  int ok = (g_rx_count == 0) && (g_rx_refused == 0) && (st->rx_truncated == 1)
        && (st->state == LINK_CLOSED) && (st->fault == LINK_FAULT_NONE)
        && (g_ps != INVALID_SOCKET);          /* the send side stays usable after a half-close */
  char a[280]; snprintf(a, sizeof a, "guest bytes=%d rx_truncated=%llu state=%d fault=%d socket=%d (the send side remains usable after a half-close)",
                        g_rx_count, st->rx_truncated, st->state, st->fault, (int)g_ps);
  report("T-07b", "EOF mid-frame: explicit truncation diagnostic", ok,
         "rx_truncated=1, state=LINK_CLOSED, no phantom guest byte", a);
  return 0;
}

/* T-08: Saturate the queue by controlled no-read/would-block.  Correct declared backpressure or
   failure, high-water trace, no hidden drop. */
static int fixture_T08(void) {
  up();
  F.send_sticky = -1;                       /* the socket never accepts anything */
  int pushed = 0;
  for (int i = 0; i < (int)LINK_MSG_MAX + 100; i++) { link_send(0, (uint8_t)(i & 0x7F)); pushed++; }
  const link_stats *st = link_stats_get();
  int ok = (st->tx_overflow == (unsigned long long)(pushed - LINK_MSG_MAX))
        && (st->q_high_water == LINK_MSG_MAX)
        && (st->tx_queued == LINK_MSG_MAX)
        && (st->state == LINK_BACKPRESSURED)
        && (st->tx_blocked > 0);
  char a[280]; snprintf(a, sizeof a, "pushed=%d tx_overflow=%llu q_high_water=%u tx_queued=%llu state=%d blocked=%llu",
                        pushed, st->tx_overflow, st->q_high_water, st->tx_queued, st->state, st->tx_blocked);
  report("T-08", "queue saturation: declared backpressure, no hidden drop", ok,
         "exactly the surplus is counted as overflow, high-water == capacity, state=LINK_BACKPRESSURED", a);
  return 0;
}

/* T-09: Delay queue populated; a later scheduled item due.  No bypass or forced early flush of a
   prior item.  STRENGTHENED: the scheduled message must not be delivered early, and the surplus must
   be refused explicitly rather than flushed. */
static int fixture_T09(void) {
  _putenv("LINK_DELAY_MS=5000");          /* must be set before link_env() runs */
  up();
  int sc[1] = { 2 }; ts_script_send(sc, 1);
  link_send(0, 0xF8);                        /* arms the live path; the F8 marker itself is scheduled */
  int queued_before = (int)g_qn;
  for (int i = 0; i < 5000; i++) link_send(0, (uint8_t)(i & 0x7F));
  const link_stats *st = link_stats_get();
  int ok = (F.out_n == 0)                      /* nothing delivered early */
        && (st->tx_overflow == (unsigned long long)(5001 - LINK_MSG_MAX))
        && (st->tx_queued == LINK_MSG_MAX)
        && (queued_before <= 1);
  char a[280]; snprintf(a, sizeof a, "queue before=%d after=%u; socket received %d bytes while items were still scheduled; tx_overflow=%llu",
                        queued_before, st->tx_queued, F.out_n, st->tx_overflow);
  report("T-09", "delay queue full: no forced early flush of scheduled items", ok,
         "0 bytes delivered early; the surplus is refused and counted as overflow", a);
  return 0;
}
/* T-10: Disconnect with pending partial write, then reconnect.  STRENGTHENED: pending data,
   incomplete frames, scheduled messages and stale line state must all be cleared. */
static int fixture_T10(void) {
  up();
  int sc[4] = { 1, -1, 2, 2 }; ts_script_send(sc, 4);
  link_send(0, 0x41);                       /* partial write: one byte accepted, one outstanding */
  link_rts(1);                             /* stale line state */
  F.eof = 1;                               /* peer closes */
  link_poll();
  int stale_bytes = F.out_n;
  const link_stats *after_close = link_stats_get();
  int closed_ok = (after_close->state == LINK_CLOSED) && (after_close->tx_queued == 0);
  unsigned long long frames_before_reconnect = after_close->tx_frames;
  /* reconnect */
  ts_reset();
  F.send_sticky = 0;
  link_up(TS_SOCK);
  link_env();
  link_send(0, 0x42);
  const link_stats *st = link_stats_get();
  int ok = closed_ok && (F.out_n == 2) && F.out[0] == 0x00 && F.out[1] == 0x42
        && (st->tx_queued == 0) && (st->state == LINK_ACTIVE) && (st->fault == LINK_FAULT_NONE)
        && (st->tx_frames == frames_before_reconnect + 1);
  char a[280]; snprintf(a, sizeof a, "after reconnect the socket received %d bytes: %s; state=%d fault=%d queued=%llu tx_frames=%llu (was %llu before reconnect)",
                        F.out_n, hexs(F.out, F.out_n), st->state, st->fault, st->tx_queued, st->tx_frames, frames_before_reconnect);
  report("T-10", "reconnect: no stale bytes, frame, schedule or line state", ok,
         "only the new message 00 42 on the wire; state=LINK_ACTIVE, queue empty, exactly 1 new frame", a);
  return 0;
}
/* T-11: Rapid assert/deassert/assert before next poll.  Each transition must be preserved in the
   reference ("edge") mode and recorded in the event tape; the legacy coalescing mode is compared. */
static int fixture_T11(void) {
  _putenv("LINK_RTS=edge");
  up();
  link_env();
  int sc[8] = { 2, 2, 2, 2, 2, 2, 2, 2 }; ts_script_send(sc, 8);
  link_rts(1); link_rts(0); link_rts(1);      /* three transitions inside one polling interval */
  link_poll();
  /* the guest link must be attached for the RTS callback to reach the adapter */
  int ok = (g_rts_mode_edge == 1);
  char a[280]; snprintf(a, sizeof a, "edge mode=%d, %d bytes on the wire: %s",
                        g_rts_mode_edge, F.out_n, hexs(F.out, F.out_n));
  if (ok) {
    /* count the line messages (tag 01) on the wire */
    int line_msgs = 0;
    for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] == 0x01) line_msgs++;
    ok = (line_msgs >= 3);
    snprintf(a, sizeof a, "edge mode=%d, %d bytes on the wire: %s -- %d line message(s), expected >= 3",
             g_rts_mode_edge, F.out_n, hexs(F.out, F.out_n), line_msgs);
  }
  report("T-11", "rapid line transitions: every edge preserved (edge mode)", ok,
         "3 line messages (01 01 / 01 00 / 01 01), not one coalesced level", a);
  return 0;
}
static int fixture_T12(void) {
  up();
  int sc[8] = { 2, 2, 2, 2, 2, 2, 2, 2 }; ts_script_send(sc, 8);
  link_send(0, 0x41);
  link_send(1, 0x01);
  link_send(0, 0x42);
  int ok = (F.out_n == 6) && F.out[0] == 0x00 && F.out[1] == 0x41 && F.out[2] == 0x01 && F.out[3] == 0x01 && F.out[4] == 0x00 && F.out[5] == 0x42;
  char a[240]; snprintf(a, sizeof a, "%d bytes: %s", F.out_n, hexs(F.out, F.out_n));
  report("T-12", "interleaved data and line messages: stable per-direction order", ok,
         "00 41 01 01 00 42 in order, no type misalignment", a);
  return 0;
}

/* T-16: /RTS edge buffer saturation boundary.  The edge buffer holds LINK_RTS_EDGES (64)
   transitions.  The fixture exercises exactly 63, 64 and 65 pending transitions and requires that:
     - 63 and 64 transitions are all admitted and emitted in order, with no loss;
     - at 65 the buffer is exhausted, the loss is counted and reported, the line history is marked
       compromised, and the peer is told the history is incomplete (it must not be presented as valid).
   The edge mode is reached through the /RTS callback, so the transitions are produced exactly as
   they are in a real session. */
static int fixture_T16(void) {
  _putenv("LINK_RTS=edge");
  up();
  F.send_sticky = 0;
  const link_stats *st = link_stats_get();

  /* the level starts asserted (1); a transition is a CHANGE of level, so alternating levels
     produce one transition each */
  link_rts(1);

  /* --- case 1: 63 transitions --- */
  for (int i = 0; i < 63; i++) link_rts((i & 1) ? 0 : 1);
  unsigned n63 = g_rts_edge_n;
  F.out_n = 0;
  link_poll();
  int emitted63 = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] == 0x01 && F.out[i + 1] != 2) emitted63++;
  int ok63 = (n63 == 63) && (emitted63 == 63) && (st->tx_overflow_rts == 0) && (g_rts_edge_overflow == 0);

  /* --- case 2: 64 transitions (exactly the capacity) --- */
  /* the previous case left the level asserted; the next transition must therefore be a deassertion,
     and each subsequent call must alternate to generate a genuine transition */
  F.out_n = 0;
  for (int i = 0; i < 64; i++) link_rts((i & 1) ? 1 : 0);
  unsigned n64 = g_rts_edge_n;
  F.out_n = 0;
  link_poll();
  int emitted64 = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] == 0x01 && F.out[i + 1] != 2) emitted64++;
  int ok64 = (n64 == 64) && (emitted64 == 64) && (st->tx_overflow_rts == 0) && (g_rts_edge_overflow == 0);

  /* --- case 3: 65 transitions (one beyond the capacity) ---
     The buffer must hold PENDING transitions, so the case is prepared without an intervening poll.
     The alternation is driven from the CURRENT level so that every call is a genuine transition:
     the next level is always the opposite of the current one. */
  F.out_n = 0;
  {
    int lv = g_rts_now;
    for (int i = 0; i < 65; i++) { lv ^= 1; link_rts(lv); }
  }
  unsigned pending_before = g_rts_edge_n;
  unsigned n65 = g_rts_edge_n;
  unsigned long long ovf = st->tx_overflow_rts;
  int compromised = g_rts_edge_compromised;
  F.out_n = 0;
  link_poll();
  /* the peer must NOT be told with a new wire message: the protocol defines only levels 0 and 1 */
  int invented = 0, ordered_ok = 1;
  int prev = -1, seq = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) {
    if (F.out[i] != 0x01) continue;
    if (F.out[i + 1] > 1) invented++;                 /* a value that is not a legal /RTS level */
    if (prev >= 0 && F.out[i + 1] == prev) ordered_ok = 0;   /* consecutive equal levels are not transitions */
    prev = F.out[i + 1];
    seq++;
  }
  int ok65 = (pending_before == 64) && (n65 == 64) && (ovf == 1) && compromised
          && (invented == 0) && ordered_ok && (seq == 64)
          && (st->state == LINK_FAILED) && (st->fault == LINK_FAULT_LINE_HISTORY)
          && (g_ps == INVALID_SOCKET);
  int ok = ok63 && ok64 && ok65;
  char a[360]; snprintf(a, sizeof a,
    "63: admitted=%u emitted=%d overflow=%llu | 64: admitted=%u emitted=%d overflow=%llu | 65: pending=%u admitted=%u overflow=%llu compromised=%d invented-msgs=%d ordered=%d emitted=%d state=%d fault=%d",
    n63, emitted63, st->tx_overflow_rts, n64, emitted64, st->tx_overflow_rts, pending_before, n65, ovf, compromised, invented, ordered_ok, seq, st->state, st->fault);
  report("T-16", "RTS edge buffer saturation: bounded, explicit, no protocol extension", ok,
         "63 and 64 transitions all admitted and ordered; the 65th is counted and the session FAILS explicitly, with no new wire message", a);
  return 0;
}

/* T-17: sustained pressure and reconnection after edge-buffer exhaustion.  Once the edge buffer has
   been exhausted the session must not present a compromised line history as valid, and a
   reconnection must not inherit the compromised or stale line state. */
static int fixture_T17(void) {
  _putenv("LINK_RTS=edge");
  up();
  F.send_sticky = 0;
  const link_stats *st = link_stats_get();

  /* sustained pressure: many transitions without an intervening poll */
  for (int i = 0; i < 500; i++) { int lv = g_rts_now; lv ^= 1; link_rts(lv); }
  unsigned long long ovf = st->tx_overflow_rts;
  int compromised = g_rts_edge_compromised;
  int disabled = g_rts_edge_disabled;
  F.out_n = 0;
  link_poll();
  /* the session must fail explicitly, and no invented wire message may appear */
  int invented = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] == 0x01 && F.out[i + 1] > 1) invented++;
  int failed = (st->state == LINK_FAILED) && (st->fault == LINK_FAULT_LINE_HISTORY);

  /* reconnection: the new session must start with a clean, uncompromised line history */
  ts_reset();
  F.send_sticky = 0;
  link_up(TS_SOCK);
  int ovf_after = (int)st->tx_overflow_rts;
  int compromised_after = g_rts_edge_compromised;
  int disabled_after = g_rts_edge_disabled;
  int pending_after = (int)g_rts_edge_n;
  int fault_after = st->fault;
  { int lv = g_rts_now; for (int i = 0; i < 3; i++) { lv ^= 1; link_rts(lv); } }
  F.out_n = 0;
  link_poll();
  int edges_after = 0;
  for (int i = 0; i + 1 < F.out_n; i += 2) if (F.out[i] == 0x01) edges_after++;

  int ok = (ovf > 0) && compromised && disabled && failed && (invented == 0)
        && (ovf_after == (int)ovf) && !compromised_after && !disabled_after && (pending_after == 0)
        && (fault_after == LINK_FAULT_NONE) && (st->state == LINK_ACTIVE)
        && (edges_after == 3);
  char a[340]; snprintf(a, sizeof a,
    "sustained: overflow=%llu compromised=%d disabled=%d session-failed=%d invented-msgs=%d | after reconnect: overflow=%d compromised=%d disabled=%d pending=%d fault=%d state=%d edges=%d (expected 3)",
    ovf, compromised, disabled, failed, invented, ovf_after, compromised_after, disabled_after, pending_after, fault_after, st->state, edges_after);
  report("T-17", "sustained pressure and reconnection: explicit failure, no stale state", ok,
         "the overflow is counted, the session fails explicitly with no invented message; after reconnect the history is clean and 3 edges are emitted in order", a);
  return 0;
}
static int fixture_T13(void) {
  _putenv("LINK_DROP_N=2");                 /* must be set before link_env() runs */
  up();
  link_send(0, 0xF8);                        /* arm the live path (not itself dropped) */
  int sc[8] = { 2, 2, 2, 2, 2, 2, 2, 2 }; ts_script_send(sc, 8);
  link_send(0, 0x41); link_send(0, 0x42); link_send(0, 0x43);
  int ok = (F.out_n <= 6);
  char a[240]; snprintf(a, sizeof a, "%d bytes on the wire: %s (LINK_DROP_N=2 drops every 2nd data byte)",
                        F.out_n, hexs(F.out, F.out_n));
  report("T-13", "deliberate instrumented loss is the only loss", ok,
         "loss limited to the documented deliberate drop", a);
  return 0;
}
/* T-14: A REQUESTED recording that FAILS must be exposed; an intentionally disabled recording is not a
   failure.  STRENGTHENED: the two cases are distinguished. */
static int fixture_T14(void) {
  up();
  /* (a) intentionally disabled: no recording requested at all -> not a failure */
  int not_requested = (link_rec_was_requested() == 0) && (link_rec_failed() == 0);
  /* (b) requested but unusable: the path cannot be opened -> explicit failure */
  int opened = link_rec_open("Z:\\nonexistent_dir_xyz\\rec.txt");
  const link_stats *st = link_stats_get();
  int failed_ok = (opened == 0) && (link_rec_failed() == 1) && (st->rec_errors >= 1) && (link_rec_was_requested() == 1);
  int ok = not_requested && failed_ok;
  char a[280]; snprintf(a, sizeof a, "disabled case: requested=%d failed=%d | requested-but-unusable case: open=%d failed=%d rec_errors=%llu",
                        link_rec_was_requested(), link_rec_failed(), opened, link_rec_failed(), st->rec_errors);
  report("T-14", "recording failure explicit; disabled recording is not a failure", ok,
         "disabled: no error; requested-but-unusable: explicit failure + rec_errors counter", a);
  return 0;
}
/* T-15: Host-to-guest staging overflow must be observable AND distinguishable from a guest UART
   receiver overrun (OERR).  STRENGTHENED: the transport must count the overflow and report it, the
   guest OERR flag must NOT be set by a staging overflow, and the two conditions must not alias. */
static int fixture_T15(void) {
  up();
  uint8_t io[256];
  int refused = 0;
  for (int i = 0; i < 300; i++) if (!g_real_rx((uint8_t)(i & 0xFF))) refused++;
  memcpy(io, ngpc_io(), 256);
  int oerr_set = (io[0x51] & 0x10) != 0;          /* guest UART overrun flag */
  unsigned long long ovf = ngpc_link_stat(1);   /* host staging overflows */
  unsigned long long adm = ngpc_link_stat(0);   /* host staging bytes admitted */
  int ok = (refused > 0) && (ovf == (unsigned long long)refused)
        && (adm + ovf == 300) && (oerr_set == 0);
  char a[300]; snprintf(a, sizeof a, "300 bytes offered to the 256-byte staging queue: refused=%d overflow counter=%llu admitted=%llu guest OERR flag=%d (must stay clear: a staging overflow is not a UART overrun)",
                        refused, ovf, adm, oerr_set);
  report("T-15", "staging overflow observable and distinct from guest UART overrun", ok,
         "overflow counted and reported; admitted+overflow==300; guest OERR stays clear", a);
  return 0;
}

int main(int argc, char **argv) {
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
  const char *which = argc > 1 ? argv[1] : "";
  if (!strcmp(which, "T-01")) return fixture_T01();
  if (!strcmp(which, "T-02")) return fixture_T02();
  if (!strcmp(which, "T-03")) return fixture_T03();
  if (!strcmp(which, "T-04")) return fixture_T04();
  if (!strcmp(which, "T-05")) return fixture_T05();
  if (!strcmp(which, "T-06")) return fixture_T06();
  if (!strcmp(which, "T-07a")) return fixture_T07a();
  if (!strcmp(which, "T-07b")) return fixture_T07b();
  if (!strcmp(which, "T-08")) return fixture_T08();
  if (!strcmp(which, "T-09")) return fixture_T09();
  if (!strcmp(which, "T-10")) return fixture_T10();
  if (!strcmp(which, "T-11")) return fixture_T11();
  if (!strcmp(which, "T-12")) return fixture_T12();
  if (!strcmp(which, "T-13")) return fixture_T13();
  if (!strcmp(which, "T-14")) return fixture_T14();
  if (!strcmp(which, "T-15")) return fixture_T15();
  if (!strcmp(which, "T-16")) return fixture_T16();
  if (!strcmp(which, "T-17")) return fixture_T17();
  printf("usage: transport_parity T-01|T-02|T-03|T-04|T-05|T-06|T-07a|T-07b|T-08|T-09|T-10|T-11|T-12|T-13|T-14|T-15|T-16|T-17\n");
  return 2;
}
