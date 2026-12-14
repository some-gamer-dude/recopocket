/* Simultaneous bidirectional ordered-stream stress fixture.
   Two independent processes (endpoints A and B) are joined by a real TCP connection.  Each endpoint
   submits 10 000 logical messages while the other is doing the same, so both directions run
   simultaneously.  The sequences are distinguishable and deterministic, and each direction mixes
   data messages with /RTS events.

   Partial writes, fragmented reads and repeated backpressure are produced by a paced writer: the
   endpoint writes in small chunks with deliberate pauses, so the socket delivers the data in
   fragments and the reader must reassemble the two-byte frames.

   Each endpoint writes its OWN raw result file (the ordered stream it received, with its queue,
   error and delivery accounting), and the comparison against the independently generated expected
   stream is done afterwards by compare_bidir.py.

   Usage: stream_bidir.exe a|b PORT OUT_PREFIX
*/
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "ngpc.h"

#define N_MSG 10000

static int g_rx_count, g_rx_refused;
static uint8_t g_rxbuf[N_MSG * 2]; static int g_rx_n;
static FILE *g_out;

static int  (*g_real_rx)(uint8_t) = ngpc_link_rx;
static void (*g_real_peer_rts)(int) = ngpc_link_peer_rts;

/* the /RTS levels the peer delivered, in order */
static uint8_t g_linebuf[N_MSG]; static int g_line_n;
/* the COMPLETE serialized stream as it arrived, in order: every message, data and line alike, in the
   order it was received.  This is what establishes the RELATIVE ordering of the two categories
   within the multiplexed stream, which separate per-category comparisons cannot show. */
static uint8_t g_wirebuf[N_MSG * 2 * 2]; static int g_wire_n;

#define ngpc_link_rx        tp_link_rx
#define ngpc_link_peer_rts tp_link_peer_rts
int  tp_link_rx(uint8_t b);
void tp_link_peer_rts(int a);

#include "link_tcp.h"

int  tp_link_rx(uint8_t b) {
  int r = g_real_rx(b);
  if (r) { g_rx_count++; if (g_rx_n < (int)sizeof g_rxbuf) g_rxbuf[g_rx_n++] = b; }
  else g_rx_refused++;
  /* record the complete serialized stream: tag 0 followed by the value */
  if (g_wire_n + 2 <= (int)sizeof g_wirebuf) { g_wirebuf[g_wire_n++] = 0x00; g_wirebuf[g_wire_n++] = b; }
  return r;
}
void tp_link_peer_rts(int a) {
  if (g_line_n < (int)sizeof g_linebuf) g_linebuf[g_line_n++] = (uint8_t)a;
  /* the complete serialized stream: tag 1 followed by the level */
  if (g_wire_n + 2 <= (int)sizeof g_wirebuf) { g_wirebuf[g_wire_n++] = 0x01; g_wirebuf[g_wire_n++] = (uint8_t)a; }
  g_real_peer_rts(a);
}

/* The deterministic sequence for this endpoint: data messages and /RTS events, interleaved.
   Endpoint A uses the pattern seed 0, endpoint B uses seed 1, so the two directions are
   distinguishable from one another.  The COMPLETE serialized stream is built as well: every message
   as tag+value, in the order it is submitted.  That is what the received stream must match. */
static void build_expected(int seed, uint8_t *expected, int *n_data, uint8_t *expected_line, int *n_line,
                           uint8_t *expected_wire, int *n_wire) {
  int nd = 0, nl = 0, nw = 0;
  for (int i = 0; i < N_MSG; i++) {
    if (((i + seed) % 7) == 3) {                     /* a /RTS line event */
      uint8_t lv = (uint8_t)(((i + seed) / 7) & 1);
      expected_line[nl++] = lv;
      expected_wire[nw++] = 0x01; expected_wire[nw++] = lv;
    } else {                                          /* a data message */
      uint8_t v = (uint8_t)((i * 7 + seed * 31) & 0xFF);
      expected[nd++] = v;
      expected_wire[nw++] = 0x00; expected_wire[nw++] = v;
    }
  }
  *n_data = nd; *n_line = nl; *n_wire = nw;
}

int main(int argc, char **argv) {
  if (argc < 4) { printf("usage: stream_bidir a|b PORT OUT_PREFIX\n"); return 2; }
  int isA = argv[1][0] == 'a';
  int port = atoi(argv[2]);
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
  ngpc_reset();
  link_env();

  if (!link_start(isA ? "listen" : "connect", argv[2])) { fprintf(stderr, "link setup failed\n"); return 5; }
  for (int i = 0; i < 600 && g_ps == INVALID_SOCKET; i++) { link_poll(); Sleep(10); }
  if (g_ps == INVALID_SOCKET) { fprintf(stderr, "no peer\n"); return 6; }

  /* To produce REAL socket-level backpressure one endpoint must be a slow reader: it delays its
     first read, so that the peer's socket send buffer fills and the peer's send() returns
     WSAEWOULDBLOCK.  LINK_RCV_DELAY_MS sets that delay on the receiving side only. */
  { const char *e = getenv("LINK_RCV_DELAY_MS"); if (e && !isA) { int d = atoi(e); if (d > 0) { Sleep(d); } } }

  /* configure the modelled serial channel so that the receiver is enabled and consumes the staged
     bytes at the byte rate: SC0MOD<RXE> = 1 (bit 5), 8-bit UART, and BR0CR = 5 (19200 baud). */
  bus_w8(0x53, 0x05);
  bus_w8(0x52, 0x29);

  char path[512];
  snprintf(path, sizeof path, "%s_%s_expected.txt", argv[3], isA ? "A" : "B");
  uint8_t expected[N_MSG * 2], expected_line[N_MSG], expected_wire[N_MSG * 4];
  int n_data = 0, n_line = 0, n_wire = 0;
  build_expected(isA ? 0 : 1, expected, &n_data, expected_line, &n_line, expected_wire, &n_wire);
  { FILE *f = fopen(path, "w");
    if (f) { for (int i = 0; i < n_data; i++) fprintf(f, "%02X\n", expected[i]);
              for (int i = 0; i < n_line; i++) fprintf(f, "L%02X\n", expected_line[i]);
              /* the complete serialized stream, in submission order */
              for (int i = 0; i + 1 < n_wire; i += 2) fprintf(f, "W%02X%02X\n", expected_wire[i], expected_wire[i + 1]);
              fclose(f); } }

  /* the initialisation line event that the adapter emits on the first poll */
  link_poll();

  /* submit the whole sequence, pacing the writes so that partial writes, fragmented reads and
     repeated backpressure occur naturally.

     The guest UART drains its staging queue at the byte rate of the modelled line (one byte per
     byte-time), so the endpoint also advances guest time as it goes: without that the staging queue
     fills and the bytes would be declined by the GUEST, which is a different condition from a
     transport loss and is not what this fixture measures.

     The socket send buffer is kept small (LINK_SNDBUF) and the reader only consumes a bounded number
     of bytes per poll, so the writer meets REAL socket-level backpressure (WSAEWOULDBLOCK) rather
     than having the kernel absorb everything. */
  int sent_data = 0, sent_line = 0;
  int prev_rx = g_rx_count;
  /* The receiving side polls at a controlled rate; the writer polls often.  A writer that outruns the
     reader fills its socket send buffer and meets REAL socket-level backpressure (WSAEWOULDBLOCK),
     while both endpoints drain their guest staging queue exactly, so that the guest never becomes
     the limiting factor (a staging refusal is a different, separately reported condition). */
  const char *pi = getenv("LINK_POLL_EVERY");
  int poll_every = pi ? atoi(pi) : 1;
  const char *rd = getenv("LINK_READER_SLOW_MS");
  int reader_slow = rd ? atoi(rd) : 0;
  for (int i = 0; i < N_MSG; i++) {
    if (((i + (isA ? 0 : 1)) % 7) == 3) {
      link_send(1, expected_line[sent_line++]);
    } else {
      link_send(0, expected[sent_data++]);
    }
    /* poll the socket at the configured rate: a reader that polls rarely leaves the peer's socket
       send buffer full, which is where real socket-level backpressure appears */
    if (poll_every > 0 && (i % poll_every) == 0) link_poll();
    if (reader_slow > 0 && (i % 1000) == 0) Sleep(reader_slow);
    /* drain the guest staging queue exactly: the guest consumes one staged byte per byte-time */
    { int delta = g_rx_count - prev_rx; prev_rx = g_rx_count; ngpc_advance_fc(3200u * (unsigned)(delta + 1)); }
  }
  /* drain: poll and advance guest time until the peer has delivered everything it will deliver */
  for (int i = 0; i < 4000; i++) { link_poll(); ngpc_advance_fc(3200); if (g_rx_n >= n_data) break; if ((i & 63) == 0) Sleep(1); }
  int clean = link_shutdown(2000);

  const link_stats *st = link_stats_get();
  snprintf(path, sizeof path, "%s_%s_received.txt", argv[3], isA ? "A" : "B");
  { FILE *f = fopen(path, "w");
    if (f) { for (int i = 0; i < g_rx_n; i++) fprintf(f, "%02X\n", g_rxbuf[i]); fclose(f); } }
  snprintf(path, sizeof path, "%s_%s_lines.txt", argv[3], isA ? "A" : "B");
  { FILE *f = fopen(path, "w");
    if (f) { for (int i = 0; i < g_line_n; i++) fprintf(f, "L%02X\n", g_linebuf[i]); fclose(f); } }
  snprintf(path, sizeof path, "%s_%s_wire.txt", argv[3], isA ? "A" : "B");
  { FILE *f = fopen(path, "w");
    if (f) { for (int i = 0; i + 1 < g_wire_n; i += 2) fprintf(f, "W%02X%02X\n", g_wirebuf[i], g_wirebuf[i + 1]); fclose(f); } }
  snprintf(path, sizeof path, "%s_%s_counts.txt", argv[3], isA ? "A" : "B");
  { FILE *f = fopen(path, "w");
    if (f) { fprintf(f, "received %d\nrefused %d\n", g_rx_count, g_rx_refused); fclose(f); } }

  printf("endpoint %s: submitted %d data byte(s) + %d line event(s); received %d data byte(s); refused %d\n",
         isA ? "A" : "B", n_data, n_line, g_rx_count, g_rx_refused);
  printf("endpoint %s: tx_frames=%llu tx_committed=%llu tx_queued=%llu tx_blocked=%llu tx_overflow=%llu tx_fatal=%llu q_high_water=%u rx_frames=%llu rx_protocol=%llu rx_truncated=%llu sock_sndbuf=%u sock_rcvbuf=%u shutdown_clean=%d\n",
         isA ? "A" : "B", st->tx_frames, st->tx_committed, st->tx_queued, st->tx_blocked, st->tx_overflow,
         st->tx_fatal, st->q_high_water, st->rx_frames, st->rx_protocol, st->rx_truncated,
         st->sock_sndbuf, st->sock_rcvbuf, clean);
  return clean ? 0 : 9;
}
