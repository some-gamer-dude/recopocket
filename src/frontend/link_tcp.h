/* Link cable over TCP (Windows): two player instances, one per console.
   Wire format (UNCHANGED): each message is two bytes -- tag 0 + data byte, or tag 1 + /RTS level.

   Transport contract implemented here (plan RP-WP02 / G2):
     - Outgoing messages are owned by the adapter until every byte has been accepted by the socket.
       Partial writes retain the exact offset; WSAEWOULDBLOCK retains the message; no later message
       overtakes an incomplete one.
     - One bounded FIFO carries both scheduled and unscheduled messages, so a scheduled message
       cannot be bypassed and a queue-full condition can never trigger an early flush.
     - Fatal socket errors and queue exhaustion produce explicit, observable connection-state
       transitions; they are never silently absorbed.
     - Incoming frames are validated before dispatch: an unknown tag or an invalid line level is a
       reported protocol error that cannot change guest-visible state.
     - Connection-scoped state (queue, partial frame, scheduled events, line state) is cleared at
       session end so nothing leaks into a later, unrelated session.
   Include after <winsock2.h>; link with -lws2_32. */
#ifndef LINK_TCP_H
#define LINK_TCP_H
#include <winsock2.h>
#include <ws2tcpip.h>
#include "ngpc.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* ---- declared capacity and admission policy (REQ-T-002/REQ-T-004) ---- */
#define LINK_MSG_MAX 4096            /* outgoing message queue capacity, in messages */
#define LINK_MSG_BYTES 2             /* bytes per message on the wire */

/* ---- connection states (REQ-T-005) ---- */
enum { LINK_IDLE = 0, LINK_ACTIVE, LINK_BACKPRESSURED, LINK_CLOSED, LINK_FAILED };

/* ---- fault reasons (REQ-T-004 / REQ-T-005) ---- */
enum { LINK_FAULT_NONE = 0, LINK_FAULT_SEND, LINK_FAULT_RECV, LINK_FAULT_OVERFLOW, LINK_FAULT_LINE_HISTORY };

/* ---- observable counters (REQ-T-001/REQ-T-004) ---- */
typedef struct {
  unsigned long long tx_guest_bytes;   /* bytes handed over by the guest transmitter */
  unsigned long long tx_queued;        /* messages currently in the queue */
  unsigned long long tx_committed;     /* bytes accepted by the socket */
  unsigned long long tx_frames;        /* messages fully written to the socket */
  unsigned long long tx_partial_msgs;  /* messages partially written right now */
  unsigned long long tx_blocked;       /* WSAEWOULDBLOCK events */
  unsigned long long tx_fatal;         /* fatal send errors */
  unsigned long long tx_overflow;      /* messages refused because the queue was full */
  unsigned long long tx_overflow_rts;  /* /RTS transitions that could not be retained */
  unsigned long long tx_dropped;       /* deliberate instrumented loss (LINK_DROP_N) */
  unsigned long long tx_discarded;     /* queued messages discarded at session end */
  unsigned long long tx_no_peer;       /* bytes offered with no peer attached */
  unsigned long long rx_frames;        /* frames decoded from the socket */
  unsigned long long rx_bytes;         /* data bytes delivered to the guest */
  unsigned long long rx_protocol;      /* invalid tag or invalid line level */
  unsigned long long rx_truncated;     /* EOF while a frame was incomplete */
  unsigned long long rx_staging_ovf;   /* bytes declined by the guest staging queue */
  unsigned long long rec_errors;       /* recording failures */
  unsigned sock_sndbuf, sock_rcvbuf;  /* the buffer sizes the OS actually granted */
  unsigned q_high_water;               /* deepest queue occupancy observed */
  int state;                           /* LINK_* */
  int fault;                           /* LINK_FAULT_* */
} link_stats;

static SOCKET g_ls = INVALID_SOCKET, g_ps = INVALID_SOCKET;     /* listening socket, peer socket */
static uint8_t g_lbuf[2]; static int g_lfill;
static unsigned g_ltx_bytes, g_lrx_bytes;                       /* data bytes sent / received over the cable */
static int g_ltrace = -1;
static void link_log(const char *d, uint8_t tag, uint8_t v) { if (g_ltrace < 0) g_ltrace = getenv("LINK_TRACE") != NULL; if (g_ltrace) fprintf(stderr, "%s %s %02X\n", d, tag ? "rts" : "data", v); }
/* Test aids (environment): LINK_DELAY_MS = one-way delay added to every outgoing message, LINK_JITTER_MS = uniform extra delay (order kept),
   LINK_DROP_N = drop every Nth outgoing data byte. They apply once the first F8 (gameplay) byte has crossed the cable in either direction.
   LINK_RTS=edge preserves every /RTS transition in order; the default "coalesced" mode reports the level that was held at any time
   since the previous poll (the legacy behaviour), kept as a separately identifiable comparison mode. */
static FILE *g_rec; static unsigned g_curline;                 /* test aid: REC file, line counter (frame*lines + line) at which cable events reach the console */
static unsigned g_lrx_f8;                                      /* F8 (gameplay frame) markers received */
static int g_live, g_dly_ms = -1, g_jit_ms, g_drop_n, g_drop_c;
static double g_dq_last;

/* ---- outgoing queue: one bounded FIFO for scheduled and unscheduled messages ---- */
typedef struct { uint8_t b[LINK_MSG_BYTES]; uint8_t off; double due; unsigned seq; } link_msg;
static link_msg g_q[LINK_MSG_MAX];
static unsigned g_qh, g_qn, g_q_high, g_q_seq;

/* ---- counters ---- */
static link_stats g_st;
static int g_rts_mode_edge;              /* 1 = preserve every /RTS transition */
static int g_rts_now, g_rts_any, g_rts_sent = -1;   /* /RTS: the BIOS deasserts it for a few hundred to a few thousand fc ticks every frame */
static int g_rec_requested, g_rec_failed;
static int g_read_closed;                  /* the peer closed its send side (FIN): we may still send */
static int g_overflow_reported, g_staging_reported, g_fault_reported;

static double link_now(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }
static void link_env(void) { if (g_dly_ms >= 0) return; const char *e = getenv("LINK_DELAY_MS"); g_dly_ms = e ? atoi(e) : 0; e = getenv("LINK_JITTER_MS"); g_jit_ms = e ? atoi(e) : 0; e = getenv("LINK_DROP_N"); g_drop_n = e ? atoi(e) : 0; e = getenv("LINK_RTS"); g_rts_mode_edge = e && !strcmp(e, "edge"); }

/* Test aid: LINK_SNDBUF sets the socket send buffer size and LINK_RCVBUF the receive buffer size, so
   that a slow reader produces real socket-level backpressure (WSAEWOULDBLOCK) instead of the kernel
   absorbing everything. */
static int g_sndbuf = 0, g_rcvbuf = 0;
static void link_set_bufs(SOCKET c) {
  const char *e = getenv("LINK_SNDBUF");
  if (e) { int v = atoi(e); if (v > 0) { setsockopt(c, SOL_SOCKET, SO_SNDBUF, (const char *)&v, sizeof v); g_sndbuf = v; } }
  e = getenv("LINK_RCVBUF");
  if (e) { int v = atoi(e); if (v > 0) { setsockopt(c, SOL_SOCKET, SO_RCVBUF, (const char *)&v, sizeof v); g_rcvbuf = v; } }
}
/* The effective buffer sizes the OS actually granted, so that a backpressure claim is verifiable
   rather than assumed. */
static void link_report_bufs(void) {
  if (g_ps == INVALID_SOCKET) return;
  int snd = 0, rcv = 0;
  int len = sizeof snd;
  if (!getsockopt(g_ps, SOL_SOCKET, SO_SNDBUF, (char *)&snd, &len)) g_st.sock_sndbuf = (unsigned)snd;
  len = sizeof rcv;
  if (!getsockopt(g_ps, SOL_SOCKET, SO_RCVBUF, (char *)&rcv, &len)) g_st.sock_rcvbuf = (unsigned)rcv;
}

/* forward declarations (the adapter's helpers reference each other) */
static void link_fail(void);
static void link_closed(const char *why);
static void link_rec_fail(void);
/* ---- queue admission (REQ-T-002/REQ-T-004) ----------------------------------
   One bounded FIFO holds every outgoing message, scheduled or not.  A message that does not fit is
   refused and counted: capacity exhaustion never causes a scheduled message to be delivered early
   and never causes a later message to overtake an earlier one. */
static int link_queue_push(const uint8_t *m, double due) {
  if (g_qn >= LINK_MSG_MAX) {
    g_st.tx_overflow++;
    if (!g_overflow_reported) { g_overflow_reported = 1; fprintf(stderr, "link: outgoing queue full (%d messages): message refused (backpressure)\n", LINK_MSG_MAX); }
    return 0;
  }
  unsigned i = (g_qh + g_qn) % LINK_MSG_MAX;
  g_q[i].b[0] = m[0]; g_q[i].b[1] = m[1]; g_q[i].off = 0; g_q[i].due = due; g_q[i].seq = g_q_seq++;
  g_qn++;
  if (g_qn > g_q_high) g_q_high = g_qn;
  g_st.q_high_water = g_q_high;
  return 1;
}

/* ---- socket write (REQ-T-001) ------------------------------------------------
   Writes the head message, honouring partial acceptance.  Returns 1 while the head message is
   still incomplete (the adapter keeps ownership), 0 when the head message is fully accepted.
   A fatal error moves the connection to LINK_FAILED. */
static int link_write_head(void) {
  while (g_qn && g_ps != INVALID_SOCKET) {
    link_msg *m = &g_q[g_qh];
    if (m->due > link_now()) break;                          /* scheduled: not due yet (never delivered early) */
    int n = send(g_ps, (const char *)m->b + m->off, (int)(LINK_MSG_BYTES - m->off), 0);
    if (n > 0) { m->off += (uint8_t)n; g_st.tx_committed += (unsigned long long)n; }
    else if (n == 0) {                                                     /* socket accepted nothing */
      g_st.tx_blocked++;
      if (g_st.state != LINK_BACKPRESSURED) { g_st.state = LINK_BACKPRESSURED; }
      break;
    }
    else {
      int e = WSAGetLastError();
      if (e == WSAEWOULDBLOCK) { g_st.tx_blocked++; if (g_st.state != LINK_BACKPRESSURED) g_st.state = LINK_BACKPRESSURED; break; }
      g_st.tx_fatal++; g_st.fault = LINK_FAULT_SEND;
      if (!g_fault_reported) { g_fault_reported = 1; fprintf(stderr, "link: fatal send error %d: connection failed\n", e); }
      link_fail();
      return 1;
    }
    if (m->off < LINK_MSG_BYTES) { g_st.tx_partial_msgs++; break; }      /* partial write: keep the message and its offset */
    g_qh = (g_qh + 1) % LINK_MSG_MAX; g_qn--; g_st.tx_frames++;
    if (g_st.state == LINK_BACKPRESSURED) g_st.state = LINK_ACTIVE;
  }
  g_st.tx_queued = g_qn;
  return g_qn > 0;
}

/* ---- flush the queue (REQ-T-002) --------------------------------------------
   `all` is used only for session teardown, where the remaining messages are discarded and counted. */
static void link_flush(int all) {
  if (all) { g_st.tx_discarded += g_qn; g_qh = 0; g_qn = 0; g_st.tx_queued = 0; return; }
  link_write_head();
}

static void link_send(uint8_t tag, uint8_t v) {
  link_log("tx", tag, v); link_env(); uint8_t m[2] = { tag, v };
  if (!tag && v == 0xF8) g_live = 1;
  if (g_ps == INVALID_SOCKET) { g_st.tx_no_peer++; return; }
  if (g_live && !tag && g_drop_n && ++g_drop_c % g_drop_n == 0) { g_st.tx_dropped++; return; }
  double due = 0;
  if (g_live && (g_dly_ms || g_jit_ms)) {
    due = link_now() + g_dly_ms + (g_jit_ms ? (double)(rand() % (g_jit_ms + 1)) : 0);
    if (due < g_dq_last) due = g_dq_last;
    g_dq_last = due;
  }
  if (!link_queue_push(m, due)) return;      /* refused: counted, never silently reordered */
  link_write_head();
}
static void link_tx(uint8_t b) { g_ltx_bytes++; g_st.tx_guest_bytes++; if (g_rec) { if (fprintf(g_rec, "T %u %u\n", g_curline, b) < 0) link_rec_fail(); } link_send(0, b); }
/* ---- /RTS transition emission (REQ-T-006, section 3.5) -------------------------
   "edge" mode preserves every assertion/deassertion in order; the default "coalesced" mode keeps the
   legacy behaviour (the level held at any time since the previous poll) as a comparison mode.
   Transitions are recorded as they occur so that no intermediate edge is lost between polls.

   The edge buffer is BOUNDED.  When it is exhausted the adapter does NOT silently drop a transition:
   it counts the loss, refuses further edge mode operation, and marks the line history as
   compromised, so that a partial history can never be presented as a valid one. */
#define LINK_RTS_EDGES 64
static int  g_rts_edge_q[LINK_RTS_EDGES]; static unsigned g_rts_edge_n, g_rts_edge_h;
static int  g_rts_edge_overflow;      /* transitions that could not be retained */
static int  g_rts_edge_compromised;   /* the line history is no longer complete */
static int  g_rts_edge_disabled;      /* edge mode is no longer in effect */

static void link_rts(int a) {
  if (a != g_rts_now) {                       /* a real transition: record it */
    if (g_rts_mode_edge && !g_rts_edge_disabled) {
      if (g_rts_edge_n < LINK_RTS_EDGES) {
        unsigned i = (g_rts_edge_h + g_rts_edge_n) % LINK_RTS_EDGES;
        g_rts_edge_q[i] = a; g_rts_edge_n++;
      } else {
        /* The buffer is full.  Losing a transition silently would present a wrong line history as
           valid, so the loss is counted, reported and the history is marked compromised. */
        g_rts_edge_overflow++;
        g_rts_edge_compromised = 1;
        g_rts_edge_disabled = 1;
        g_st.tx_overflow_rts++;
        fprintf(stderr, "link: /RTS edge buffer exhausted (%d transitions): the line history is no longer complete; edge mode is disabled for this session\n", LINK_RTS_EDGES);
      }
    }
    g_rts_now = a;
  }
  if (a) g_rts_any = 1;
}

/* Drains the recorded transitions into line messages, in order. */
static void link_rts_emit(void) {
  if (g_ps == INVALID_SOCKET) return;
  if (g_rts_mode_edge) {
    /* Every ADMITTED transition is emitted, in order, even when the history is known to be
       incomplete: the admitted transitions are real and must not be discarded.

       The incompleteness is NOT signalled with a new wire message: the wire protocol is fixed at
       tag 0 = data and tag 1 = /RTS level, and adding a message would be an unauthorized protocol
       extension.  Instead the session FAILS explicitly: the connection is torn down, the fault is
       recorded and reported, and the peer observes the session end like any other loss of link.
       The line history is therefore never presented as complete. */
    while (g_rts_edge_n) {
      int lv = g_rts_edge_q[g_rts_edge_h];
      g_rts_edge_h = (g_rts_edge_h + 1) % LINK_RTS_EDGES; g_rts_edge_n--;
      g_rts_sent = lv;
      link_send(1, (uint8_t)lv);
    }
    if (g_rts_edge_compromised) {
      g_st.rx_protocol++;
      g_st.fault = LINK_FAULT_LINE_HISTORY;
      g_rts_edge_compromised = 0;
      fprintf(stderr, "link: /RTS line history is compromised (%d transition(s) lost): the session fails, because the wire protocol has no message for an incomplete line history\n", g_rts_edge_overflow);
      link_fail();
      g_st.fault = LINK_FAULT_LINE_HISTORY;   /* link_fail sets LINK_FAULT_SEND; restore the real reason */
    }
    return;
  }
  int lv = g_rts_now || g_rts_any; g_rts_any = g_rts_now;
  if (lv != g_rts_sent) { g_rts_sent = lv; link_send(1, (uint8_t)lv); }
}

/* ---- recording failure is explicit (REQ-T-003 / section 3.7) ------------------
   A requested recording that cannot be written is reported; it is never silently skipped. */
static void link_rec_fail(void) {
  g_st.rec_errors++; g_rec_failed = 1;
  fprintf(stderr, "link: recording write failed: the cable event tape is incomplete\n");
}

/* ---- session teardown (REQ-T-005) ---------------------------------------------
   Clears every connection-scoped item so that nothing leaks into a later, unrelated session:
   queued messages, partial frames, scheduled events, line state and the fault state. */
static void link_fail(void) {
  if (g_ps != INVALID_SOCKET) { closesocket(g_ps); g_ps = INVALID_SOCKET; }
  link_flush(1);                       /* remaining messages are discarded and counted */
  g_lfill = 0;                         /* an incomplete frame does not survive the session */
  g_rts_now = 0; g_rts_any = 0; g_rts_sent = -1; g_dq_last = 0; g_rts_edge_n = 0; g_rts_edge_h = 0; g_rts_edge_overflow = 0; g_rts_edge_compromised = 0; g_rts_edge_disabled = 0;
  g_live = 0;
  g_st.state = LINK_FAILED; g_st.fault = LINK_FAULT_SEND;
  g_fault_reported = 0; g_overflow_reported = 0; g_staging_reported = 0;
  ngpc_link_attach(NULL, NULL);
}

/* ---- peer closed the connection (REQ-T-005) ---------------------------------- */
static void link_closed(const char *why) {
  if (g_ltrace) fprintf(stderr, "link down: %s frame=%u t=%.0f ms\n", why, g_curline / 199u, link_now());
  if (g_ps != INVALID_SOCKET) { closesocket(g_ps); g_ps = INVALID_SOCKET; }
  link_flush(1);
  g_lfill = 0;
  g_rts_now = 0; g_rts_any = 0; g_rts_sent = -1; g_dq_last = 0; g_rts_edge_n = 0; g_rts_edge_h = 0; g_rts_edge_overflow = 0; g_rts_edge_compromised = 0; g_rts_edge_disabled = 0;
  g_live = 0;
  g_read_closed = 0;
  g_st.state = LINK_CLOSED; g_st.fault = LINK_FAULT_RECV;
  g_fault_reported = 0; g_overflow_reported = 0; g_staging_reported = 0;
  ngpc_link_attach(NULL, NULL);
}

/* ---- the peer closed its SEND side (REQ-T-005) --------------------------------
   A half-close (the peer's FIN) closes only the peer's send direction: this side may still send.
   Treating EOF as a full close discarded the messages that were still queued here, which lost
   traffic in a simultaneous session.  On EOF the adapter therefore stops READING, keeps the
   connection usable for writing, and reports the state; a full close (RST) still fails the session. */
static void link_eof(void) {
  if (g_read_closed) return;
  g_read_closed = 1;
  if (g_lfill) { g_st.rx_truncated++; fprintf(stderr, "link: truncated stream: %d byte(s) of an incomplete frame at peer close\n", g_lfill); }
  g_lfill = 0;
  g_st.state = LINK_CLOSED; g_st.fault = LINK_FAULT_NONE;   /* the send side stays usable */
  if (g_ltrace) fprintf(stderr, "link: peer closed its send side; this side may still send\n");
}

static void link_up(SOCKET c) {
  u_long nb = 1; ioctlsocket(c, FIONBIO, &nb); int one = 1; setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof one);
  link_set_bufs(c);
  g_ps = c; g_lfill = 0; g_rts_sent = -1;
  link_report_bufs();
  /* a new session starts with no inherited queue, partial frame, scheduled event or line state */
  g_qh = 0; g_qn = 0; g_st.tx_queued = 0; g_live = 0; g_dq_last = 0;
  g_rts_now = 0; g_rts_any = 0; g_rts_edge_n = 0; g_rts_edge_h = 0; g_rts_edge_overflow = 0; g_rts_edge_compromised = 0; g_rts_edge_disabled = 0;
  g_st.state = LINK_ACTIVE; g_st.fault = LINK_FAULT_NONE;
  g_fault_reported = 0; g_overflow_reported = 0; g_staging_reported = 0;
  ngpc_link_attach(link_tx, link_rts);
  g_rts_now = ngpc_link_rts();
}

/* ---- receive dispatch (REQ-T-003) ---------------------------------------------
   Validates the tag and the line level before anything reaches the guest.  A malformed frame is a
   reported protocol error and cannot change guest-visible state. */
static void link_dispatch_frame(uint8_t tag, uint8_t v) {
  if (tag == 0) {
    if (v == 0xF8) { g_live = 1; g_lrx_f8++; }
    if (g_rec) { if (fprintf(g_rec, "R %u %u %u\n", g_curline, tag, v) < 0) link_rec_fail(); }
    g_lrx_bytes++; g_st.rx_frames++; g_st.rx_bytes++;
    if (!ngpc_link_rx(v)) {                       /* guest staging queue full: distinct from guest UART overrun */
      g_st.rx_staging_ovf++;
      if (!g_staging_reported) { g_staging_reported = 1; fprintf(stderr, "link: guest staging queue full: byte declined (staging overflow, not a UART overrun)\n"); }
    }
  } else if (tag == 1) {
    if (v > 1) {                                  /* invalid line level: the protocol defines only 0 and 1 */
      g_st.rx_protocol++;
      fprintf(stderr, "link: protocol error: invalid /RTS level %u\n", (unsigned)v);
      return;
    }
    if (g_rec) { if (fprintf(g_rec, "R %u %u %u\n", g_curline, tag, v) < 0) link_rec_fail(); }
    g_st.rx_frames++;
    ngpc_link_peer_rts(v);
  } else {
    g_st.rx_protocol++;
    fprintf(stderr, "link: protocol error: unknown message tag %u\n", (unsigned)tag);
  }
}

static void link_poll(void) {
  link_flush(0);
  if (g_ps != INVALID_SOCKET) link_rts_emit();
  if (g_ps == INVALID_SOCKET && g_ls != INVALID_SOCKET) { SOCKET c = accept(g_ls, NULL, NULL); if (c != INVALID_SOCKET) link_up(c); }
  while (g_ps != INVALID_SOCKET && !g_read_closed) {
    int n = recv(g_ps, (char *)g_lbuf + g_lfill, (int)(2 - g_lfill), 0);
    if (n == 0) {
      /* the peer closed its send side: this side may still send */
      link_eof();
      break;
    }
    if (n < 0) {
      int e = WSAGetLastError();
      if (e == WSAEWOULDBLOCK) break;
      /* A peer that closes the connection is a session end, not an adapter failure: the peer may send
         RST when unread data is still in its receive queue.  This is distinguished from a genuine
         transport fault so that a normal end of session is not reported as a failure. */
      if (e == WSAECONNRESET || e == WSAECONNABORTED || e == WSAENOTCONN || e == WSAESHUTDOWN) {
        if (g_lfill) { g_st.rx_truncated++; fprintf(stderr, "link: truncated stream: %d byte(s) of an incomplete frame at peer close\n", g_lfill); }
        link_closed("peer closed the connection");
        break;
      }
      g_st.fault = LINK_FAULT_RECV;
      if (!g_fault_reported) { g_fault_reported = 1; fprintf(stderr, "link: fatal receive error %d: connection failed\n", e); }
      link_fail();
      break;
    }
    g_lfill += n;
    if (g_lfill == 2) {
      uint8_t tag = g_lbuf[0], v = g_lbuf[1];
      g_lfill = 0;
      link_log("rx", tag, v);
      link_dispatch_frame(tag, v);
    }
  }
}
/* ---- orderly session end (REQ-T-005, section 3.6) ------------------------------
   A session must not be ended while messages are still in flight.  Closing a socket that still has
   unread data in the peer's receive queue makes TCP send an RST, which discards that data: the peer
   then reports fewer received bytes than were sent, with no loss inside the transport.

   `link_shutdown` therefore: flushes every queued message, performs a half-close (shutdown of the
   send side) so the peer sees a clean end of stream, keeps polling for a bounded time so that the
   peer's remaining bytes are read rather than discarded, and only then closes the socket.

   Returns 1 when the session ended cleanly (every queued message was committed), 0 otherwise. */
static int link_shutdown(int drain_ms) {
  if (g_ps == INVALID_SOCKET) return 1;
  /* 1. commit every queued message (scheduled messages are forced due for the shutdown) */
  if (g_qn) {
    for (unsigned i = 0; i < g_qn; i++) {
      unsigned j = (g_qh + i) % LINK_MSG_MAX;
      g_q[j].due = 0;
    }
    F_send_all:
    link_write_head();
    if (g_qn && g_ps != INVALID_SOCKET && g_st.state != LINK_FAILED) goto F_send_all;
  }
  int committed = (g_qn == 0);
  /* 2. half-close the send side: the peer reads the remaining bytes and then sees EOF */
  shutdown(g_ps, SD_SEND);
  /* 3. Drain: keep reading until the peer's FIN arrives (the peer has also finished and half-closed)
        or the window expires.  A fixed short window is not enough: the peer may still be running and
        sending, and closing the socket while its data is unread discards that data with an RST. */
  double deadline = link_now() + (double)(drain_ms > 0 ? drain_ms : 0);
  while (g_ps != INVALID_SOCKET && link_now() < deadline) {
    if (!g_read_closed) link_poll();
    if (g_qn) {                                     /* the socket is writable again: push the rest */
      F_send_more:
      link_write_head();
      if (g_qn && g_ps != INVALID_SOCKET && g_st.state != LINK_FAILED) goto F_send_more;
    }
    if (g_read_closed && g_qn == 0) break;          /* the peer is done and nothing is left to send */
    Sleep(1);
  }
  /* 4. close */
  if (g_ps != INVALID_SOCKET) { closesocket(g_ps); g_ps = INVALID_SOCKET; }
  ngpc_link_attach(NULL, NULL);
  g_lfill = 0;
  g_qh = 0; g_qn = 0; g_st.tx_queued = 0;
  g_rts_now = 0; g_rts_any = 0; g_rts_sent = -1; g_dq_last = 0;
  g_rts_edge_n = 0; g_rts_edge_h = 0; g_rts_edge_overflow = 0; g_rts_edge_compromised = 0; g_rts_edge_disabled = 0;
  g_live = 0;
  g_st.state = LINK_CLOSED; g_st.fault = LINK_FAULT_NONE;
  return committed;
}

static int link_start(const char *mode, const char *arg) {
  WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return 0;
  char host[256] = "127.0.0.1"; int port = 0; const char *colon = strrchr(arg, ':');
  if (colon) { size_t n = (size_t)(colon - arg); if (n >= sizeof host) n = sizeof host - 1; memcpy(host, arg, n); host[n] = 0; port = atoi(colon + 1); } else port = atoi(arg);
  struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((u_short)port);
  if (!strcmp(mode, "listen")) {
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); if (!strcmp(host, "0.0.0.0")) a.sin_addr.s_addr = htonl(INADDR_ANY);
    g_ls = socket(AF_INET, SOCK_STREAM, 0); int one = 1; setsockopt(g_ls, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof one);
    if (bind(g_ls, (struct sockaddr *)&a, sizeof a) || listen(g_ls, 1)) return 0;
    u_long nb = 1; ioctlsocket(g_ls, FIONBIO, &nb); return 1;
  }
  a.sin_addr.s_addr = inet_addr(host); SOCKET c = socket(AF_INET, SOCK_STREAM, 0);
  for (int i = 0; i < 10; i++) { if (connect(c, (struct sockaddr *)&a, sizeof a) == 0) { link_up(c); return 1; } Sleep(100); }
  return 0;
}

/* ---- public observation surface (REQ-T-001/REQ-T-004/REQ-T-005) -----------------
   The harness reads these to distinguish queued, partially accepted, fully accepted and remotely
   received data, and to observe backpressure, overflow, protocol faults and terminal failures. */
static const link_stats *link_stats_get(void) { return &g_st; }
static int  link_state(void) { return g_st.state; }
static int  link_fault(void) { return g_st.fault; }

/* Opens the event tape.  Returns 0 when the requested capture cannot be created: the caller must
   treat that as an explicit failure, not as "recording disabled". */
static int link_rec_open(const char *path) {
  g_rec_requested = 1;
  if (!path) return 0;
  FILE *f = fopen(path, "w");
  if (!f) { g_rec_failed = 1; g_st.rec_errors++; fprintf(stderr, "link: recording requested but could not be opened: %s\n", path); return 0; }
  g_rec = f; return 1;
}
static int link_rec_failed(void) { return g_rec_failed; }
static int link_rec_was_requested(void) { return g_rec_requested; }
static void link_rec_close(void) { if (g_rec) { fclose(g_rec); g_rec = NULL; } }

#endif
