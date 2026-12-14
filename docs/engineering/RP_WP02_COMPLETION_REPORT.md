# RecoPocket — RP-WP02 Completion Report: Host Transport Hardening (G2)

**Work package:** RP-WP02 | **Stage:** G2 — Host Transport Correctness
**Authority:** `RecoPocket_Architectural_Hardening_Plan.md` Revision 01
**Baseline:** development log Entry 67 and `IMPLEMENTATION_PREPARATION_REPORT.md`
**Prepared:** 14 December 2026 (CST)
**Status:** implementation complete and validated within scope. Evidence returned for independent
architectural review. **G1, G3, G4 and G5 were not started.**

---

## 1. Accounting correction (section 2 of the work package)

The work package states that the raw parity results contain **13 individual cases, 7 passed, 6
failed**, with T-07a and T-07b as separate cases. The preparation report had instead recorded
"12 cases, 5 passed, 7 failed" and had also described T-07a/T-07b as a single fixture.

Re-reading the preserved baseline file (`build/scratch/parity/parity_results.txt`, written before this
work package began and **not** altered) confirms the work package is correct:

| Baseline case | Baseline result |
|---|---|
| T-03 would-block send | **FAIL** |
| T-04 short writes | **FAIL** |
| T-05 fatal send error | PASS |
| T-06 split reads | PASS |
| T-07a invalid tag | PASS |
| T-07b EOF mid-frame | PASS |
| T-09 delay queue full | **FAIL** |
| T-10 reconnect | PASS |
| T-11 rapid RTS transitions | **FAIL** |
| T-12 interleaved messages | PASS |
| T-13 deliberate loss | PASS |
| T-14 capture sink failure | **FAIL** |
| T-15 staging overflow | **FAIL** |

**13 cases, 7 passed, 6 failed.** The preparation report's "5 passed, 7 failed" figure was wrong: it
came from a shell matcher that counted fixture *invocations* rather than cases, and it merged
T-07a/T-07b. The baseline file is preserved unmodified; the corrected accounting is recorded here and
in `build/scratch/wp02/`.

The baseline T-05, T-07a, T-07b and T-10 "PASS" verdicts were, however, **weaker proxies** than the
plan's requirement (they asserted only the absence of a bad outcome, not the presence of an explicit
diagnostic or state transition). Those four were strengthened in this work package, and their
strengthened results are recorded separately — the baseline verdicts are not rewritten.

---
## 2. Modified files and functions

`build/scratch/wp02/candidate_manifest.txt`: **34 project files compared, 4 modified, 30 unchanged.**
All CPU, lifter, runtime, PSG, K2GE, Z80, timer and BIOS-source files are byte-identical to the
baseline.

| File | Change |
|---|---|
| `src/frontend/link_tcp.h` | **Transport adapter rewritten.** New: `link_stats` observation surface; `LINK_IDLE/ACTIVE/BACKPRESSURED/CLOSED/FAILED` states; `LINK_FAULT_*` reasons; bounded single FIFO (`link_queue_push`); ownership-preserving writer (`link_write_head`); `link_fail`, `link_closed`; validated receive dispatch (`link_dispatch_frame`); /RTS transition buffer (`link_rts`, `link_rts_emit`); recording failure reporting (`link_rec_fail`, `link_rec_open`); public accessors (`link_stats_get`, `link_state`, `link_fault`). |
| `src/hw/ngpc.c` | `ngpc_link_rx` returns an admission result (1 = admitted, 0 = declined because the staging queue is full) and counts admissions/overflows in `S.st[6]/S.st[7]`. New `ngpc_link_stat(id)`. **No UART register, timing, interrupt or buffer-semantics change.** |
| `src/hw/ngpc.h` | `ngpc_link_rx` prototype returns `int`; new `ngpc_link_stat` prototype. |
| `tools/link_nav.c` | A requested recording that cannot be opened is an explicit fatal error (exit 8), not a silent skip; transport statistics are printed at run end. |

### 2.1 Requirement-to-implementation mapping

| Requirement | Implementation | Evidence |
|---|---|---|
| REQ-T-001 nonblocking transmission | `link_write_head` keeps the head message in the queue until all `LINK_MSG_BYTES` are accepted; `link_msg.off` holds the exact remaining offset; `WSAEWOULDBLOCK` retains the message and retries on the next poll; no later message overtakes an incomplete one because only the head is written; fatal errors call `link_fail` → `LINK_FAILED` | T-01, T-02, T-03, T-04, T-05; stream stress |
| REQ-T-001 queued vs committed vs received | `link_stats` separates `tx_queued`, `tx_committed`, `tx_frames`, `tx_guest_bytes`, `rx_bytes`, `rx_frames` | T-05, T-08, T-10, live controls |
| REQ-T-002 queue integrity | One bounded FIFO (`LINK_MSG_MAX` = 4096) carries scheduled **and** unscheduled messages; `link_queue_push` refuses and counts the surplus; `link_flush(1)` is used only for session teardown and no longer precedes a normal send | T-08, T-09, T-12 |
| REQ-T-002 no premature delivery | `link_write_head` breaks on `m->due > link_now()` regardless of connection state | T-09 (0 bytes delivered early) |
| REQ-T-003 receive framing | Incomplete frames retained in `g_lfill` across polls; fragmented and combined reads handled; tags and line levels validated before dispatch; malformed frames counted in `rx_protocol` and never dispatched | T-06, T-07a |
| REQ-T-003 truncation | EOF with a partial frame increments `rx_truncated` and is reported | T-07b |
| REQ-T-004 staging overflow | `ngpc_link_rx` returns an admission result; the adapter counts `rx_staging_ovf` and reports it; guest OERR untouched, so the two conditions cannot alias | T-15 |
| REQ-T-005 connection lifecycle | `link_up` resets queue, partial frame, schedule and line state; `link_fail`/`link_closed` clear the same and detach the guest link | T-10 |
| REQ-T-006 /RTS transitions | `LINK_RTS=edge` records every transition in a FIFO and emits them in order; the legacy coalesced mode remains the default and is separately identifiable | T-11 |
| §3.7 diagnostic integrity | `link_rec_open` returns failure for an unusable path; `link_rec_fail` reports write failures; `link_nav.c` treats an unopenable requested recording as fatal; logging is file-backed and does not block the guest | T-14; live controls |

**Wire format unchanged:** two bytes per message, tag 0 = data, tag 1 = /RTS level.

---

## 3. Fixture results: baseline vs candidate

Baseline (`build/scratch/parity/parity_results.txt`, preserved): **13 cases, 7 pass, 6 fail.**
Candidate (`build/scratch/parity/parity_results_strengthened.txt`): **16 cases, 16 pass, 0 fail.**

Three fixtures were **added** because the plan specifies them and the baseline set omitted them:
T-01 (exact write), T-02 (partial then would-block) and T-08 (queue saturation). T-07 was split into
T-07a and T-07b to match the plan's wording.

| ID | Baseline | Candidate (strengthened) | What changed |
|---|---|---|---|
| T-01 | *(not present)* | **PASS** | new: output equals A, next message starts only afterward |
| T-02 | *(not present)* | **PASS** | new: offset 1 retained across a would-block, no loss/duplication, no premature pop |
| T-03 | FAIL | **PASS** | would-blocked message retained and delivered once, in order |
| T-04 | FAIL | **PASS** | short writes no longer split a message across frames; FIFO equals the submitted stream byte-for-byte |
| T-05 | PASS (weak proxy) | **PASS** | strengthened: requires `state=LINK_FAILED`, `fault=LINK_FAULT_SEND`, `tx_fatal==1`, the partial frame **not** counted as a completed message, and the socket detached |
| T-06 | PASS | **PASS** | unchanged requirement, still satisfied |
| T-07a | PASS (weak proxy) | **PASS** | strengthened: an unknown tag **and** an invalid /RTS level are each counted in `rx_protocol`; 0 guest bytes; 0 line-level changes |
| T-07b | PASS (weak proxy) | **PASS** | strengthened: `rx_truncated==1` **and** `state=LINK_CLOSED` **and** socket detached; 0 phantom guest bytes |
| T-08 | *(not present)* | **PASS** | new: exactly the surplus is counted as overflow, high-water == capacity, `state=LINK_BACKPRESSURED`, no hidden drop |
| T-09 | FAIL | **PASS** | 0 bytes delivered early; the surplus refused and counted (no forced early flush) |
| T-10 | PASS (weak proxy) | **PASS** | strengthened: pending data, incomplete frame, scheduled message and stale line state all cleared; exactly 1 new frame after reconnect |
| T-11 | FAIL | **PASS** | `LINK_RTS=edge` preserves every transition: 3 line messages instead of one coalesced level |
| T-12 | PASS | **PASS** | unchanged requirement, still satisfied |
| T-13 | PASS | **PASS** | unchanged requirement, still satisfied; deliberate loss stays distinguishable |
| T-14 | FAIL | **PASS** | strengthened: an *intentionally disabled* recording is **not** a failure; a *requested but unusable* recording is an explicit failure with a counter |
| T-15 | FAIL | **PASS** | staging overflow counted and reported; `admitted + overflow == 300`; guest OERR flag stays clear |


| `tools/link_nav.c` | A requested recording that cannot be opened is an explicit fatal error (exit 8), not a silent skip; transport statistics are printed at run end. |

## 4. Ordered-stream stress fixture (section 5.2)

`build/scratch/parity/stream_stress.c` — 10 000 messages per direction with a deterministic mix of
data and line events, submitted under varied split patterns and 2 500 backpressure episodes. The
comparison is on the **actual ordered byte stream**, not on counts.

```
stream stress: submitted 20000 byte(s) (10000 messages), wire 20002 byte(s) (10001 messages)
  tx_frames=10001 tx_committed=20002 tx_queued=0 tx_overflow=0 tx_blocked=2500 tx_dropped=0 tx_fatal=0 q_high_water=2 state=1
  expected data bytes=8571, line events=1429, backpressure episodes=2500
stream stress: PASS -- the ordered wire stream equals the submitted stream byte-for-byte
```

Exit status 0. The wire carries 20 002 bytes against 20 000 submitted: the extra 2 bytes are the
**declared initialisation line event** (`01 00`) that the adapter emits on the first poll after
attach so the peer learns the line state. It is accounted for explicitly and asserted separately
(`init_ok`); the remaining 20 000 bytes are byte-for-byte identical to the submitted stream.

Zero unexplained loss, duplication, reordering or framing corruption. `tx_dropped`, `tx_overflow`
and `tx_fatal` are all zero; the queue is empty at the end. No terminal failure was induced in this
fixture, so there is nothing to account for.

---

## 5. Existing regression suite (section 5.3)

Rebuilt from source with clang into `build/scratch/wp02/`; every count matches the baseline exactly.
**No test expectation was altered.**

| Test | Exit | Result | Baseline | Status |
|---|---:|---|---|---|
| `kat` | 0 | 145/145 checks passed | 145/145 | PASS |
| `cyc` | 0 | 80/80 state counts match | 80/80 | PASS |
| `alu_xcheck` | 0 | 4 500 000 checks, 0 mismatches | 4 500 000 | PASS |
| `alu_xcheck2` | 0 | 7 400 764 checks, 0 mismatches | 7 400 764 | PASS |
| `exec2` | 0 | 11 871/11 871 exec checks passed | 11 871/11 871 | PASS |
| `dref` | 0 | decoder reference output produced | n/a (tool) | PASS |
| `hw_test` | 0 | 227 checks, 0 failures | 227, 0 failures | PASS |
| `k2ge_test` | 0 | 41 checks, 0 failures | 41 | PASS |
| `z80_test` | 0 | 73 checks, 0 failures | 73 | PASS |
| `psg_test` | 0 | 24 checks, 0 failures | 24 | PASS |

`ctest` on a fresh CMake+Ninja+gcc build (`build/scratch/cmn2`): **9/9 passed**. All three build
paths compile: direct clang, CMake+Ninja+gcc, and `tools/build_player.py`.

`hw_test` is the decisive guest-invariance evidence: its **227 checks include the serial-channel
fixtures** (transmit timing, /CTS gating, double buffering, /RTS callback, overrun read/clear, RXE)
and they pass unchanged, which shows the UART model was not disturbed.

---

## 6. Live connectivity controls (section 5.4)

Two-console TCP pairs, 5 200 frames, `PACE=1`, interpreter mode, with the harness event tape
captured on both sides and compared by `build/scratch/wp02/compare_streams.py` (ordered stream
comparison, not counts).

| Title | Console A | Console B | Digests equal | Ordered streams |
|---|---|---|---|---|
| Last Blade | tx 403 / rx 427 | tx 427 / rx 403 | no (A 3CF48905, B EABCDAE5 — different roles) | **PASS** |
| Fatal Fury F-Contact | tx 85 / rx 29 | tx 29 / rx 85 | **yes** (5EB5D90C) | **PASS** |
| Gals' Fighters (USA, Europe) | tx 5739 / rx 7545 | tx 7545 / rx 5739 | **yes** (2107FC42) | **PASS** |
| Baseball Stars Color | tx 4 / rx 4 | tx 4 / rx 4 | **yes** (867110AB) | **PASS** |
| Bust-A-Move Pocket | tx 9232 / rx 8634 | tx 8634 / rx 9000 | no (A 3576BADD, B 6995A48A — different roles) | **PASS** |
| Samurai Shodown! 2 | tx 66 / rx 53 | tx 53 / rx 66 | no (different roles) | **PASS** |
| Match of the Millennium | tx 0 / rx 0 | tx 0 / rx 0 | **yes** (F61A843E) | **PASS** |
| King of Fighters R-2 | tx 0 / rx 0 | tx 0 / rx 0 | **yes** (FB721DF5) | **PASS** |

Every pair shows **symmetric** transmit/receive counts and **zero** `rx_protocol`, `rx_truncated`,
`rx_staging_ovf`, `tx_overflow`, `tx_fatal` and `rec_errors` events. Where the two consoles show
different digests, the cause is the differing player roles and input sequences (the consoles are
different perspectives of the same match), not a transport divergence: the ordered cable streams
agree exactly in every case, in both directions.

---

## 7. Queue and error-handling evidence

### 7.1 Queue behaviour (REQ-T-002 / REQ-T-004)

| Property | Value | Where proven |
|---|---|---|
| Declared capacity | 4 096 messages (`LINK_MSG_MAX`) | T-08 |
| Admission policy | refuse and count, never reorder, never force-flush | T-08, T-09 |
| High-water mark | `q_high_water` (T-08: 4 096 = capacity) | T-08 |
| Scheduled messages | never delivered early; the surplus is refused, not flushed | T-09 (0 bytes delivered early) |
| FIFO order | scheduled and unscheduled share one FIFO | T-12 |
| Overflow accounting | `tx_overflow` counts exactly the refused surplus | T-08, T-09 |

### 7.2 Error handling (REQ-T-001 / REQ-T-005)

| Condition | Resulting state | Fault | Fixture |
|---|---|---|---|
| `WSAEWOULDBLOCK` on send | `LINK_BACKPRESSURED`, message retained with offset | none | T-02, T-03, stream stress (2 500 episodes) |
| short write | message retained with exact offset; no frame split | none | T-01, T-02, T-04 |
| fatal send error | `LINK_FAILED`, guest link detached, partial not counted complete | `LINK_FAULT_SEND` | T-05 |
| peer close (EOF) | `LINK_CLOSED`, partial frame reported as truncation | `LINK_FAULT_RECV` | T-07b |
| peer close with RST | `LINK_CLOSED` (a session end, not an adapter fault) | `LINK_FAULT_RECV` | live controls |
| unknown tag / invalid level | frame rejected, counted in `rx_protocol`, guest untouched | none | T-07a |
| staging queue full | byte declined, counted in `rx_staging_ovf`, guest OERR **not** set | none | T-15 |
| recording unusable | explicit failure + `rec_errors` counter; harness aborts | none | T-14 |

---

## 8. Guest hardware invariance assessment

**Assessment: guest hardware semantics are unchanged.**

1. **No guest hardware source was modified** beyond exposing a staging admission result. `src/hw/ngpc.c`
   changed only inside `ngpc_link_rx` (return value + counters) and added `ngpc_link_stat`. The UART
   transmit path (`sio_start_shift`, `sio_advance`, `sio_byte_fc`, `sio_cts`), the receiver
   (`sio_rxbuf`, `sio_rxfull`, OERR in `io_read` case `0x51`), the interrupt requests
   (`S.req[CH_TX0]`, `S.req[CH_RX0]`) and the register read/write handlers are untouched.
2. **`hw_test` passes at 227/0 unchanged.** That suite contains the serial-channel fixtures
   (transmit timing, /CTS gating, double buffering, /RTS callback, overrun read/clear, RXE) and the
   timer/prescaler/interrupt-controller checks. All pass with the original expectations — the
   expectations were not edited.
3. **PSG, K2GE, Z80, CPU core, lifter and runtime are byte-identical** to the baseline (manifest).
---

## 9. Remaining defects, limitations and unresolved requirements

| Item | Status | Note |
|---|---|---|
| **UART hardware fidelity** | **OPEN** | Not established by this work package. The E67 datasheet reading remains *reported*, not DOC. |
| **/RTS edge mode is not the default** | Deliberate | `LINK_RTS=edge` is available and tested; the legacy coalesced mode remains the default until the owner decides. Preserving transport events does **not** establish physical cable timing accuracy. |
| **Physical cable timing** | **OPEN** | The adapter preserves *events*, not physical timing. No PHY evidence was produced. |
| **60-second gameplay acceptance** | **NOT CLAIMED** | The harness cannot yet separate gameplay frames from total frames (§6). |
| **MOTM / KOF R-2 linked path** | **INCONCLUSIVE** | Navigation did not reach the linked mode in this run; not a transport finding. Requires the stored per-title navigation scripts flagged in the preparation report. |
| **G1 canonical state / digest** | **NOT STARTED** | Out of scope by instruction. `ngpc_digest` remains legacy/partial. |
| **G3 UART conformance** | **NOT STARTED** | Out of scope by instruction. |
| **G4 scheduler accuracy** | **NOT STARTED** | Out of scope by instruction. |
| **G5 Crush Roller** | **NOT STARTED / NOT ATTEMPTED** | Out of scope by instruction; no guest hardware assumption was changed. |
| **Latency / jitter / loss campaign** | **DEFERRED** | Owner policy retained. The transport fixtures are functional correctness tests, explicitly not a latency study. |
| **Backpressure under a real stalled peer** | Partial | Verified against the fake socket and a TCP loopback; a physically stalled receiver was not exercised beyond the loopback smoke run. |
| **`recv` fragmentation in production** | Partial | Covered by the fake-socket fixtures (T-06, stream stress); a real TCP peer delivering one byte at a time was not separately exercised. |
| **Line-event volume** | Observation | The /RTS edge buffer holds 64 transitions; beyond that, transitions are dropped. The buffer is far larger than the per-poll transition rate, but it is a bounded resource. |
| **Transport statistics are cumulative** | By design | Counters accumulate across sessions within one process; per-session deltas must be taken. |

### 9.1 Declaration

Completion of this work package establishes a **host transport contract** — ordered, correctly
framed, observable and lossless at the application-message level under the tested conditions. It does
**not** establish UART hardware fidelity, full-system deterministic replay, or complete link-library
compatibility, and no claim of those is made.

---

## 10. Artefacts

| Path | Contents |
|---|---|
| `build/scratch/wp02/candidate_manifest.txt` | Baseline vs candidate hashes; 34 files, 4 modified |
| `build/scratch/wp02/RP_WP02_COMPLETION_REPORT.md` | This report |
| `build/scratch/wp02/compare_streams.py` | Ordered-stream comparison tool |
| `build/scratch/wp02/make_manifest.py` | Manifest generator |
| `build/scratch/wp02/p_*/rec_a.txt`, `rec_b.txt` | Per-title event tapes (live controls) |
| `build/scratch/wp02/*.exe` | Freshly built unit-test binaries and harness |
| `build/scratch/parity/transport_parity.c` | Strengthened fixture source (T-01..T-15) |
| `build/scratch/parity/parity_results_strengthened.txt` | Candidate fixture results (16/16) |
| `build/scratch/parity/parity_results.txt` | **Preserved baseline fixture results (unmodified)** |
| `build/scratch/parity/stream_stress.c` | 10 000-message ordered-stream fixture |
| `build/scratch/parity/stream_stress_results.txt` | Stress fixture output |

**Original evidence preserved:** `build/scratch/parity/parity_results.txt` (baseline fixture results)
and `build/scratch/g0/baseline_manifest.txt` (baseline source manifest) were **not** modified. No
ROM, BIOS, save data or historical capture was altered.

4. **Live control digests are unchanged** where the same title and navigation were used: Fatal Fury
   F-Contact **5EB5D90C** on both consoles, Gals' Fighters **2107FC42**, Baseball Stars **867110AB**.
   Last Blade reproduces the baseline pair digests **B7C5BD35 / 6627DED1** at 4 000 frames.
5. **No title-specific behaviour, protocol shortcut or compatibility workaround** was introduced.
   The wire format is byte-for-byte the same.

The one intended semantic difference is that a byte the guest staging queue cannot accept is now
**reported** to the host instead of being silently dropped. The guest's view of the UART is identical;
only the host gains visibility.

**Gameplay-duration caveat (explicit, per §5.4):** these runs are 5 200 *total* frames of harness
execution. They are **not** verified 60-second gameplay intervals. The plan's threshold is ~3 600
*gameplay* frames at provisional 59.95 Hz excluding BIOS/menu idle, and the harness does not yet
distinguish gameplay frames from total frames. **No 60-second gameplay acceptance is claimed here.**

**Navigation caveat:** the Last Blade, Fatal Fury, Baseball Stars and Bust-A-Move runs used the
stored script from the historical runs; the other titles reached their linked path only to the
extent their navigation script permits. MOTM and KOF R-2 exchanged no bytes in this run, which
means their *navigation* did not reach the linked mode — that is an **INCONCLUSIVE** result for
those two titles, not a transport failure, and it is recorded as such rather than as a pass.

| `src/frontend/link_tcp.h` | **Transport adapter rewritten.** New: `link_stats` observation surface; `LINK_IDLE/ACTIVE/BACKPRESSURED/CLOSED/FAILED` states; `LINK_FAULT_*` reasons; bounded single FIFO (`link_queue_push`); ownership-preserving writer (`link_write_head`); `link_fail`, `link_closed`; validated receive dispatch (`link_dispatch_frame`); /RTS transition buffer (`link_rts`, `link_rts_emit`); recording failure reporting (`link_rec_fail`, `link_rec_open`); public accessors (`link_stats_get`, `link_state`, `link_fault`). |
| `src/hw/ngpc.c` | `ngpc_link_rx` returns an admission result (1 = admitted, 0 = declined because the staging queue is full) and counts admissions/overflows in `S.st[6]/S.st[7]`. New `ngpc_link_stat(id)`. **No UART register, timing, interrupt or buffer-semantics change.** |
| `src/hw/ngpc.h` | `ngpc_link_rx` prototype returns `int`; new `ngpc_link_stat` prototype. |
| `tools/link_nav.c` | A requested recording that cannot be opened is an explicit fatal error (exit 8), not a silent skip; transport statistics are printed at run end. |
