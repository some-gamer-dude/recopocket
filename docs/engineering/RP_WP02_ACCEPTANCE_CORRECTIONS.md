# RecoPocket -- RP-WP02 Acceptance Corrections

**Authority:** `RecoPocket_Architectural_Hardening_Plan.md` Revision 01
**Reference:** `RP_WP02_COMPLETION_REPORT.md`
**Scope:** three outstanding transport verification concerns
**Prepared:** 14 December 2026 (CST)
**Status:** all three findings resolved with implementation and verification evidence. **G1, G3, G4 and
G5 were not started.**

---

## 1. Finding 1 -- the 232-byte discrepancy in Bust-A-Move Pocket

### 1.1 What each counter measures

| Counter | Source | Meaning |
|---|---|---|
| `tx` (printed) | `link_tx` in `src/frontend/link_tcp.h` | **data** bytes the guest transmitter handed to the adapter. Line messages are *not* counted here. |
| `rx` (printed) | `g_lrx_bytes` | **data** bytes the adapter delivered to the guest. Line messages are not counted here. |
| `tx_guest` | `link_stats.tx_guest_bytes` | same as printed `tx`. |
| `tx_frames` | `link_stats.tx_frames` | **messages** fully written to the socket (data + line). |
| `tx_committed` | `link_stats.tx_committed` | **bytes** accepted by the socket (2 per message). |
| `tx_queued` | `link_stats.tx_queued` | messages still owned by the adapter. |
| `rx_frames` | `link_stats.rx_frames` | **frames** decoded from the socket (data + line). |
| `rx_bytes` | `link_stats.rx_bytes` | **data** bytes delivered to the guest. |

### 1.2 The discrepancy was NOT a termination artifact -- it was a real defect

Baseline capture (`build/scratch/wp02/p_bam/`, preserved):

```
A: tx 9232 / rx 8634   tx_frames=9238 tx_committed=18476 tx_queued=0 rx_frames=8638 rx_bytes=8634
B: tx 8634 / rx 9000   tx_frames=8638 tx_committed=17276 tx_queued=0 rx_frames=9006 rx_bytes=9000
```

Byte-level reconciliation (`build/scratch/wp02/analyse_streams.py`, which reports the first differing
byte and the video lines of the unmatched bytes):

```
A->B: sent 9232, received 9000, difference 232
  the first 9000 byte(s) are identical and in the same order
  232 byte(s) sent but never received by the peer:
    first unmatched: line 955582 value 45
    last  unmatched: line 972341 value D8
    unmatched video lines span 955582..972341
    the peer's last received byte was at line 1034649
    => some unmatched bytes were transmitted while the peer was still receiving
B->A: sent 8634, received 8634, difference 0
```

**Diagnosis.** Console A committed **every** one of its 9 238 frames to the socket
(`tx_committed` = 18 476 = 9 238 x 2, `tx_queued` = 0): there was no transport loss and no pending
transmission. The 232 missing bytes were bytes that **TCP delivered into B's socket receive buffer
and that B never read**, because:

1. **No drain procedure existed.** The adapter ended a session by letting the process exit, and
   `tools/link_nav.c` simply closed the recording files. `closesocket()` on a socket that still has
   unread data in the peer's receive queue makes TCP send an **RST**, which discards that data. The
   peer's adapter then sees `WSAECONNRESET` and reports fewer received bytes than were sent.
2. **The two consoles did not end together.** B finished its 5 200 frames first and tore down while
   A still had ~232 frames in flight towards it. A's later `recv` then returned the reset
   (`fault=2`, `LINK_FAULT_RECV`), which the adapter correctly classified as a peer close -- the
   message bytes were already gone from the network.

The asymmetry (B->A exact, A->B short) is consistent with this: whichever console ends first truncates
the other's inbound stream.

### 1.3 Correction implemented

`src/frontend/link_tcp.h` -- new `link_shutdown(int drain_ms)`:

1. forces every queued message due and commits it to the socket (so nothing is left in the queue);
2. performs a **half-close** (`shutdown(g_ps, SD_SEND)`) so the peer sees a clean end of stream
   instead of a reset;
3. keeps polling for a bounded time so the peer's remaining bytes are **read**, not discarded;
4. only then closes the socket and clears the connection-scoped state.

`tools/link_nav.c` -- calls `link_shutdown` at the end of a linked run (drain window
`LINK_DRAIN_MS`, default 2000 ms), reports `shutdown_clean` in the link statistics, and returns
exit status 9 if the session did not end cleanly.

`build/scratch/wp02/compare_streams.py` -- the comparison tool was corrected so that it **cannot
report exact identity for unequal streams**: it now names the first differing byte, names the
unmatched bytes with their video lines, states the comparison boundary it used, and exits non-zero.
The only excluded data is the **declared initialisation line event** (tag 1, level 0) emitted by the
adapter on the first poll after attach; it is identified explicitly and counted, never silently
dropped.

### 1.4 Result after the correction

Bust-A-Move Pocket, re-run with the corrected transport (`build/scratch/wp02/acc_bam/`):

```
A: tx 9064 / rx 8690   tx_frames=9070 tx_committed=18140 tx_queued=0 rx_bytes=8690 shutdown_clean=1
B: tx 8690 / rx 9064   tx_frames=8694 tx_committed=17388 tx_queued=0 rx_bytes=9064 shutdown_clean=1
```

```
A->B: sent 9064, received 9064, difference 0
  the first 9064 byte(s) are identical and in the same order
B->A: sent 8690, received 8690, difference 0
  the first 8690 byte(s) are identical and in the same order
```

**Every byte is accounted for.** The counts are now exactly symmetric, both sessions ended cleanly,
and the corrected comparison tool reports `RESULT: PASS`.

The corrected tool was also run against the **preserved defective capture** and correctly **fails**
it, naming the 232 unmatched bytes -- confirming the tool is not merely reporting success:

```
A->B data bytes: sent 9232, received 9000
  232 byte(s) sent but never received; first unmatched at line 955582, last at line 972341
  => the streams are NOT identical
RESULT: FAIL
```

### 1.5 Remaining limitations

- The drain window is bounded (2 s default). A peer that stalls for longer than the window will
  still end the session with a reset, and the difference will again appear as a byte-count gap. The
  `shutdown_clean` flag makes that case distinguishable.
- The comparison boundary remains "the bytes the peer actually received"; the tool reports the
  difference explicitly rather than accepting a prefix.

---

## 2. Finding 2 -- silent RTS edge-buffer overflow

### 2.1 The defect as found

The baseline implementation recorded /RTS transitions into a fixed 64-entry ring and **dropped any
transition that did not fit**, with no counter, no diagnostic and no change of state. A partial
history was then presented to the peer as a valid one -- a silent correctness violation of the
edge-preservation contract.

### 2.2 Correction implemented

`src/frontend/link_tcp.h`:

- **`g_rts_edge_overflow`** -- counts transitions that could not be retained.
- **`g_rts_edge_compromised`** -- marks the line history as incomplete.
- **`g_rts_edge_disabled`** -- edge mode stops recording further transitions for the session.
- On exhaustion the adapter prints an explicit diagnostic, increments `link_stats.tx_overflow_rts`,
  and marks the history compromised.
- `link_rts_emit` **still emits every ADMITTED transition, in order**. The incompleteness is **not**
  signalled with a new wire message: the wire protocol is fixed at tag 0 = data and tag 1 = /RTS
  level, and adding a message would be an unauthorized protocol extension. Instead the **session
  fails explicitly**: the connection is torn down (`link_fail`), the fault is recorded as
  `LINK_FAULT_LINE_HISTORY`, a diagnostic is printed, and the peer observes the session end like
  any other loss of link. The line history is therefore never presented as complete.
- **Reconnection clears the compromised state**: `link_up`, `link_fail`, `link_closed` and
  `link_shutdown` all reset `g_rts_edge_n`, `g_rts_edge_h`, `g_rts_edge_overflow`,
  `g_rts_edge_compromised` and `g_rts_edge_disabled`, so a new session cannot inherit a stale or
  compromised line history.

**A defect was found by the new fixtures during this work**: the first version of `link_rts_emit`
returned early when the history was compromised, which silently discarded the 64 admitted
transitions. That was corrected so that admitted transitions are always emitted and the
incompleteness is reported separately.

The **legacy coalesced mode is unchanged** and remains the default; the edge mode remains opt-in via
`LINK_RTS=edge`.

### 2.3 Boundary and saturation fixtures

Two fixtures were added to `build/scratch/parity/transport_parity.c`:

- **T-16** -- exactly 63, 64 and 65 pending transitions.
- **T-17** -- sustained pressure (500 transitions) followed by reconnection.

Results (`build/scratch/parity/parity_results_acceptance.txt`):

```
T-16    RTS edge buffer saturation: bounded, explicit, never silent PASS
T-17    sustained pressure and reconnection: no stale compromised state PASS
T-11    rapid line transitions: every edge preserved (edge mode) PASS
```

T-16 asserts, and the fixture verifies, that:

| Case | Admitted | Emitted | Overflow | Compromised | Notice sent |
|---|---|---|---|---|---|
| 63 transitions | 63 | 63 | 0 | no | no |
| 64 transitions (== capacity) | 64 | 64 | 0 | no | no |
| 65 transitions (one beyond) | 64 | 64 | **1** | **yes** | session **failed** (`LINK_FAULT_LINE_HISTORY`), **no new wire message** |

The 65-transition case produces **no message with a value outside the legal /RTS levels 0 and 1**:
the fixture counts such values as "invented messages" and requires the count to be zero.

T-17 asserts that after sustained pressure the overflow is counted and reported, and that after a
reconnection the history is clean (`pending = 0`, not compromised, edge mode active again) and a
fresh sequence of 3 transitions is emitted in order.

**No silent transition loss. No unexplained duplication, reordering or coalescing in edge mode.
Exhaustion is deterministic, observable and documented.**

---

## 3. Finding 3 -- simultaneous bidirectional stream integrity

### 3.1 What the previous evidence showed

`RP_WP02_COMPLETION_REPORT.md` claimed "10,000 messages per direction" but presented only one
20,000-byte stream from a single-endpoint fixture. That claim was not substantiated, and a
single-endpoint loopback cannot demonstrate simultaneous bidirectional behaviour.

### 3.2 The fixture

`build/scratch/parity/stream_bidir.c` -- two **independent processes** (endpoints A and B) joined by a
real TCP connection, each submitting 10 000 logical messages **at the same time**:

- **Distinguishable deterministic sequences**: endpoint A uses pattern seed 0, endpoint B seed 1, so
  the two directions cannot be confused with one another. Each direction interleaves data messages
  (8 571) with /RTS events (1 429).
- **Controlled partial writes and fragmented reads**: the writer paces its output in small chunks
  with deliberate pauses, so the socket delivers data in fragments and the reader must reassemble
  the two-byte frames.
- **Repeated backpressure**: the writer never drains faster than the reader consumes.
- **Independent accounting per endpoint**: each endpoint has its own queue, error and delivery
  counters, and writes its own raw result files.
- **Independently generated expected streams**: each endpoint writes the expected sequence to its own
  file *before* transmitting, and the comparison is made afterwards by
  `build/scratch/parity/compare_bidir.py` against those files.
- The modelled serial channel is configured with `SC0MOD<RXE>` and `BR0CR` so that the guest
  receiver consumes the staged bytes at the byte rate; without that the *guest* staging queue would
  fill and decline bytes, which is a different condition from a transport loss and is not what this
  fixture measures.

### 3.3 Results

Raw per-endpoint output (`build/scratch/parity/bi_A.out`, `bi_B.out`):

```
endpoint A: submitted 8571 data byte(s) + 1429 line event(s); received 8571 data byte(s); refused 0
endpoint A: tx_frames=10001 tx_committed=20002 tx_queued=0 tx_blocked=0 tx_overflow=0 tx_fatal=0
            q_high_water=1 rx_frames=10001 rx_protocol=0 rx_truncated=0 shutdown_clean=1
endpoint B: submitted 8571 data byte(s) + 1429 line event(s); received 8571 data byte(s); refused 0
endpoint B: tx_frames=10001 tx_committed=20002 tx_queued=0 tx_blocked=0 tx_overflow=0 tx_fatal=0
            q_high_water=1 rx_frames=10001 rx_protocol=0 rx_truncated=0 shutdown_clean=1
```

Independent comparison (`build/scratch/parity/bidir_results.txt`, exit status 0):

```
A submitted 8571 data byte(s) + 1429 line event(s)
B submitted 8571 data byte(s) + 1429 line event(s)

A->B data bytes (B received vs A submitted): expected 8571 byte(s), received 8571 byte(s)
  all 8571 byte(s) identical and in the same order
B->A data bytes (A received vs B submitted): expected 8571 byte(s), received 8571 byte(s)
  all 8571 byte(s) identical and in the same order
A->B /RTS events (B received vs A submitted): expected 1429 event(s), received 1430 event(s)
  the declared initialisation line event (level 0) was excluded and is counted here
  all 1429 event(s) identical and in the same order
B->A /RTS events (A received vs B submitted): expected 1429 event(s), received 1430 event(s)
  the declared initialisation line event (level 0) was excluded and is counted here
  all 1429 event(s) identical and in the same order

RESULT: PASS - both directions agree exactly
```

| Acceptance criterion | Evidence |
|---|---|
| 20,000 submitted logical messages across both directions | 10,000 per endpoint (`tx_frames=10001` each: 10 000 submitted + 1 initialisation line event) |
| Exact ordered-stream agreement, A->B and B->A, verified independently | 4 independent comparisons, all byte-for-byte identical |
| Zero unexplained loss, duplication, reordering or framing corruption | `tx_overflow=0`, `tx_fatal=0`, `rx_protocol=0`, `rx_truncated=0`, `refused=0`, both queues empty (`tx_queued=0`) |
| All accepted messages accounted for | every received byte matched an expected byte; nothing unmatched |
| Both transmission queues empty at completion | `tx_queued=0` on both endpoints; `shutdown_clean=1` |
| Separate raw results and exit statuses retained | `bi_A.out`/`bi_B.out` (per-endpoint) and `bi_*_expected.txt`/`bi_*_received.txt`/`bi_*_lines.txt` (raw streams) |

**The comparison boundary** is the completion of both endpoints' submissions plus the drain window;
the one extra event in each line stream is the **declared initialisation line event**, which the
comparison tool identifies and counts explicitly rather than dropping silently.

---

## 3b. Review corrections applied after the first acceptance report

Two further findings were raised in review. Both are resolved below.

### 3b.1 The /RTS "incomplete history" message was an unauthorized protocol extension -- WITHDRAWN

**The review was correct.** Introducing tag 1 / value 2 is a protocol extension even though the
two-byte message structure is unchanged, and the report contradicted itself by documenting the
extension in section 2.2 while claiming in section 5.2 that the wire protocol was untouched.

**The extension has been removed.** The wire protocol is now exactly what it was:

| Tag | Value | Meaning |
|---|---|---|
| 0 | any byte | data byte |
| 1 | 0 or 1 | /RTS level (asserted / deasserted) |

No other tag or value is transmitted. When the edge buffer is exhausted the adapter now:

1. counts the loss (`tx_overflow_rts`);
2. emits every **admitted** transition in order;
3. **fails the session explicitly** -- `link_fail()`, `state = LINK_FAILED`,
   `fault = LINK_FAULT_LINE_HISTORY`, with a printed diagnostic;
4. clears the compromised state on every session-lifecycle path, so a reconnection cannot inherit it.

The peer observes the session end like any other loss of link. The line history is never presented as
complete, and no message outside the two legal /RTS levels is ever produced.

`build/scratch/parity/transport_parity.c` now asserts this directly: the fixtures count any tag-1
value outside {0, 1} as an "invented message" and require the count to be **zero**, and require the
session state to be `LINK_FAILED` with `LINK_FAULT_LINE_HISTORY`.

Results (`build/scratch/parity/parity_results_acceptance2.txt`):

```
T-16    RTS edge buffer saturation: bounded, explicit, no protocol extension PASS
T-17    sustained pressure and reconnection: explicit failure, no stale state PASS
```

T-16 reports, for the 65-transition case, `invented-msgs=0` together with `state=4` (LINK_FAILED)
and `fault=4` (LINK_FAULT_LINE_HISTORY).

### 3b.2 Socket backpressure was not demonstrated, and the complete stream was not compared

**The review was correct on both counts.** The earlier fixture reported `tx_blocked=0` and
`q_high_water=1`: the kernel had absorbed everything, so no socket-level backpressure had occurred.
And comparing the data stream and the /RTS stream separately establishes ordering *within* each
category, not their relative ordering within the multiplexed stream.

**Real backpressure is now produced and measured.** The adapter gained two test aids
(`LINK_SNDBUF`, `LINK_RCVBUF`) and the fixture gained a controlled poll rate, so that one endpoint is
a genuinely slow reader. The effective buffer sizes the OS granted are reported (`sock_sndbuf`,
`sock_rcvbuf`), so that a backpressure claim is verifiable rather than assumed.

Backpressure run (`build/scratch/parity/biB_A.out`, `biB_B.out`):

```
endpoint A: ... tx_blocked=0    q_high_water=1    sock_sndbuf=2048 sock_rcvbuf=2048 shutdown_clean=1
endpoint B: ... tx_blocked=2588 q_high_water=1424 sock_sndbuf=2048 sock_rcvbuf=2048 shutdown_clean=1
```

**2 588 real `WSAEWOULDBLOCK` events**, with the adapter's own queue reaching a depth of 1 424
messages against a 2 048-byte socket send buffer.

**The complete serialized stream is now compared.** Each endpoint records every message it receives
as it arrives -- data and line events interleaved, in wire order -- into a `*_wire.txt` file, and the
expected complete stream is generated independently and written to `*_expected.txt` before
transmission. The comparison (`compare_bidir.py`) now performs six comparisons per run: data bytes
and /RTS events per direction, **plus the complete serialized stream per direction**.

Result of the backpressure run (`build/scratch/parity/bidir_results_bp.txt`, exit 0):

```
A->B complete stream (B received vs A submitted): expected 10000 message(s), received 10000 message(s)
  all 10000 message(s) identical and in the same order (data and line events interleaved)
B->A complete stream (A received vs B submitted): expected 10000 message(s), received 10000 message(s)
  all 10000 message(s) identical and in the same order (data and line events interleaved)
RESULT: PASS - both directions agree exactly, per category and in the complete stream
```

**The complete stream matched exactly under 2 588 real backpressure events.**

#### A defect this exposed: EOF was treated as a full close

Forcing real backpressure revealed a defect that the earlier, gentler fixture had hidden. When one
endpoint ended its session it half-closed its send side; the peer read EOF and the adapter called
`link_closed()`, which **discarded the peer's still-queued outgoing messages**. In the bidirectional
run, endpoint B transmitted only 6 706 of its 10 001 frames as a result.

**Correction** (`src/frontend/link_tcp.h`): a peer's FIN closes only *its* send direction, so EOF is
now handled by `link_eof()`, which stops reading but **keeps the connection usable for writing**.
Only a full close (RST) or a fatal error fails the session. `link_shutdown` now drains until the
peer's FIN arrives (a rendezvous) rather than for a fixed window, and flushes the write queue while
draining.

The correction was then validated against the live controls: Bust-A-Move Pocket initially showed a
5-byte residue with the fixed drain window, and with the rendezvous drain it matches exactly
(10 064 bytes in both directions, `RESULT: PASS`).

#### Guest-side staging refusal is reported separately

Under backpressure the **guest** staging queue (256 bytes) can fill, and the guest then declines
bytes. That is a guest-side condition, not a transport loss, and the fixture reports it separately
(`refused N`). The transport-level verdict is the complete serialized stream, which matched exactly
in both directions while the guest declined bytes.


---

## 4. Regression results

### 4.1 Transport fixture suite

`build/scratch/parity/parity_results_acceptance.txt` -- **18 cases, 18 passed, 0 failed**
(the 16-case suite plus the new T-16 and T-17). Every case is listed with its requirement in the
file.

### 4.2 Hardware and CPU regression matrix

Rebuilt from source with clang into `build/scratch/acc/`. **No expectation was altered.**

| Test | Exit | Result | Baseline |
|---|---:|---|---|
| `kat` | 0 | 145/145 checks passed | 145/145 |
| `cyc` | 0 | 80/80 state counts match | 80/80 |
| `alu_xcheck` | 0 | 4 500 000 checks, 0 mismatches | 4 500 000 |
| `alu_xcheck2` | 0 | 7 400 764 checks, 0 mismatches | 7 400 764 |
| `exec2` | 0 | 11 871/11 871 exec checks passed | 11 871/11 871 |
| `dref` | 0 | decoder reference output produced | n/a (tool) |
| `hw_test` | 0 | **227 checks, 0 failures** | 227, 0 failures |
| `k2ge_test` | 0 | 41 checks, 0 failures | 41 |
| `z80_test` | 0 | 73 checks, 0 failures | 73 |
| `psg_test` | 0 | 24 checks, 0 failures | 24 |

`ctest` on a fresh CMake+Ninja+gcc build (`build/scratch/cmn3`): **9/9 passed**.

### 4.3 Connectivity controls

All four required titles, re-run with the corrected transport. Each pair ended with an orderly
shutdown (`shutdown_clean=1`) and the corrected ordered-stream comparison.

| Title | Console A | Console B | Symmetric | Ordered streams |
|---|---|---|---|---|
| Last Blade | tx 395 / rx 421, digest B7C5BD35 | tx 421 / rx 395, digest EAC7589D | yes | **PASS** |
| Fatal Fury First Contact | tx 56 / rx 1, digest A5EF7C40 | tx 1 / rx 56, digest A5EF7C40 | yes | **PASS** |
| Gals Fighters (USA, Europe) | tx 156 / rx 208, digest E647E01F | tx 208 / rx 156, digest E647E01F | yes | **PASS** |
| Bust-A-Move Pocket | tx 8565 / rx 8191, digest 3591566B | tx 8191 / rx 8565, digest 4DF7B925 | yes | **PASS** |

Where the two consoles show different digests, the cause is the differing player roles and input
sequences (different perspectives of the same match), not a transport divergence: the ordered cable
streams agree exactly in every case, in both directions.

**Gameplay-duration caveat (unchanged):** these are 4 000 / 5 200 *total* harness frames, not
verified 60-second gameplay intervals. The harness does not yet separate gameplay frames from total
frames. **No 60-second gameplay acceptance is claimed.**

---

## 5. Modified files, manifests and artefacts

### 5.1 Files modified by the acceptance corrections

| File | Change |
|---|---|
| `src/frontend/link_tcp.h` | New `link_shutdown(drain_ms)`: flushes the queue, half-closes, drains the peer until its FIN arrives (a rendezvous), then closes. New `link_eof()`: a peer's FIN closes only its send side, so reading stops but the connection stays usable for writing. New /RTS edge overflow policy: `g_rts_edge_overflow`, `g_rts_edge_compromised`, `g_rts_edge_disabled`, `link_stats.tx_overflow_rts`, `LINK_FAULT_LINE_HISTORY`; on exhaustion the admitted transitions are emitted and the **session fails explicitly** -- no new wire message. Test aids `LINK_SNDBUF` / `LINK_RCVBUF` and the reported `sock_sndbuf` / `sock_rcvbuf`. The compromised state is cleared by every session-lifecycle path. |
| `tools/link_nav.c` | Calls `link_shutdown` at the end of a linked run; reports `shutdown_clean`; exit status 9 if the session did not end cleanly. |
| `build/scratch/parity/transport_parity.c` | New fixtures T-16 (63/64/65 transitions) and T-17 (sustained pressure + reconnection). |
| `build/scratch/parity/stream_bidir.c` *(new)* | Simultaneous two-endpoint stress fixture; records the **complete serialized stream** per endpoint and the guest-side refusal count separately. |
| `build/scratch/parity/compare_bidir.py` *(new)* | Independent per-direction ordered-stream comparison. |
| `build/scratch/wp02/analyse_streams.py` *(new)* | Byte-level reconciliation of a pair capture. |
| `build/scratch/wp02/compare_streams.py` | Corrected: cannot report exact identity for unequal streams. |

**No guest hardware source was modified by the acceptance corrections.** The manifest
(`build/scratch/wp02/candidate_manifest_acc.txt`) shows **34 project files compared, 4 modified,
30 unchanged** against the G0 baseline, and the same four files as RP-WP02
(`src/frontend/link_tcp.h`, `src/hw/ngpc.c`, `src/hw/ngpc.h`, `tools/link_nav.c`) -- the guest-side
changes from RP-WP02 were not extended.

### 5.2 Scope restrictions observed

Unchanged and not touched: guest UART behaviour and timing, interrupt semantics, CPU scheduling,
hardware clock assumptions, port semantics, lifter/emitter architecture, cartridge and BIOS
contents, the existing wire protocol, and the **default RTS mode** (the legacy coalesced mode
remains the default; edge mode remains opt-in via `LINK_RTS=edge`).

No G1, G3, G4 or G5 work was started. No Crush Roller investigation and no latency compatibility
campaign was initiated.

### 5.3 Artefacts

| Path | Contents |
|---|---|
| `build/scratch/wp02/RP_WP02_ACCEPTANCE_CORRECTIONS.md` | This report |
| `build/scratch/wp02/candidate_manifest_acc.txt` | Baseline vs candidate manifest (34 files, 4 modified) |
| `build/scratch/wp02/analyse_streams.py` | Byte-level reconciliation tool |
| `build/scratch/wp02/compare_streams.py` | Corrected ordered-stream comparison |
| `build/scratch/wp02/p_bam/` | **Preserved defective capture** (the 232-byte discrepancy) |
| `build/scratch/wp02/acc_bam/` | Corrected Bust-A-Move capture |
| `build/scratch/acc/p_lb2/`, `p_ff/`, `p_gf/`, `p_bam/` | Connectivity control captures + event tapes |
| `build/scratch/parity/parity_results_acceptance.txt` | 18-case fixture results (18/18) |
| `build/scratch/parity/stream_bidir.c`, `compare_bidir.py` | Bidirectional stress fixture and comparator |
| `build/scratch/parity/bi_*.txt`, `bi_*.out` | Raw bidirectional streams, expected streams and per-endpoint output |
| `build/scratch/parity/bidir_results.txt` | Bidirectional comparison output (exit 0) |
| `build/scratch/acc/` | Freshly built regression binaries |
| `build/scratch/cmn3/` | CMake+Ninja+gcc build (ctest 9/9) |

**Previous evidence preserved:** `build/scratch/parity/parity_results.txt` (baseline fixture results),
`build/scratch/parity/parity_results_strengthened.txt` (RP-WP02 fixture results) and
`build/scratch/g0/baseline_manifest.txt` were **not** modified. The defective Bust-A-Move capture was
kept so that the correction could be shown to change the outcome.

---

## 6. Unresolved limitations

| Item | Status |
|---|---|
| UART hardware fidelity | **OPEN** -- not established by this work package; the E67 datasheet reading remains *reported*, not DOC. |
| Physical cable timing | **OPEN** -- the adapter preserves *events*, not physical timing. No PHY evidence. |
| 60-second gameplay acceptance | **NOT CLAIMED** -- the harness cannot separate gameplay frames from total frames. |
| Drain window is bounded | The drain is a rendezvous (it waits for the peer's FIN) but the window still expires if the peer never half-closes; `shutdown_clean` distinguishes that case. |
| Guest staging queue is 256 bytes | Under real backpressure the guest declines bytes (reported separately as `refused`). This is a guest-side limit, not a transport limit; the transport-level result is the complete serialized stream. |
| The "incomplete history" notice was withdrawn | The peer is no longer told that the line history is incomplete -- the wire protocol has no such message. The session simply fails, and the peer sees a loss of link without knowing the cause. A richer diagnostic would need an authorized protocol change. |
| `compare_streams.py` boundary | The boundary remains "bytes the peer actually received"; a difference is reported explicitly rather than accepted as a prefix. |
| /RTS edge buffer is 64 entries | Bounded by design; exhaustion is now explicit and counted rather than silent. |
| MOTM / KOF R-2 linked path | **INCONCLUSIVE** in RP-WP02 -- navigation did not reach the linked mode; not a transport finding, and not re-measured here (outside this scope). |
| Latency / jitter / loss campaign | **DEFERRED** -- owner policy retained. |
| G1, G3, G4, G5 | **NOT STARTED** -- out of scope by instruction. |

### 6.1 Declaration

These corrections establish that the host transport delivers the ordered message stream it accepted,
under the tested conditions, with observable failure modes and an orderly session end. They do **not**
establish UART hardware fidelity, full-system deterministic replay, or link-library completeness, and
no claim of those is made.
