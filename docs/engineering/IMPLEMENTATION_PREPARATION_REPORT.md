# RecoPocket -- Implementation & Parity-Test Preparation Report

**Prepared:** 14 December 2026 (CST)
**Plan under execution:** `RecoPocket_Architectural_Hardening_Plan.md` (Revision 01)
**Baseline anchor:** development log Entry 67
**Status:** G0 baseline frozen; G2 transport parity fixture built and run; no project source modified.

---

## 1. Scope of this document

This records what was **verified** against the live repository while preparing the implementation and
parity-testing campaign. It is a preparation and evidence record, not an implementation authorisation
and not a hardware-conformance certificate.

Per the plan's development rules (R-05) and section 10.4 vocabulary, every statement below carries a
status. No source file in `src/`, `tests/`, `tools/` or `CMakeLists.txt` was modified: all SHA-256
hashes of project sources are unchanged from the pre-existing state (re-verified at the end of this work).

---

## 2. G0 -- Baseline frozen and reproduced

### 2.1 Repository facts verified

| Item | Plan's claim | Verified observation | Status |
|---|---|---|---|
| Version control | Root listing did not show `.git` | `git status` -> `fatal: not a git repository`; no `.git` present | CONFIRMED |
| CMake functional? | "CMake currently exposes unit targets ... verify, do not declare CMake functional merely because the file exists" | Default generator (MSVC) **fails**: `m.lib` not found, `__attribute__((weak))` unsupported, `rom_nblocks` undeclared (the weak-symbol pattern in `win32_main.c`/`link_nav.c` is GCC/Clang-specific) | CONFIRMED -- CMake is **not** usable as-is |
| CMake with Ninja+gcc | Entry 5 recorded "configured with Ninja and gcc, all targets built ... ctest 9/9" | Reproduced exactly: `cmake -G Ninja -DCMAKE_C_COMPILER=gcc` configures, builds all 43 targets, `ctest` = **9/9 passed** | CONFIRMED |
| Real build path | Guide states direct clang builds were used | `tools/build_player.py` invokes `clang -O1 -w -Isrc/core -Isrc/rt -Isrc/hw`; toolchain is `clang 22.1.8` (x86_64-w64-windows-gnu) | CONFIRMED |
| Toolchain | -- | clang 22.1.8, CMake 4.3.2, Ninja 1.13.2, Python 3.14.4 | RECORDED |
| Cartridge census | 116 images | `roms/Neo Geo Pocket Color` contains **116** `.ngc` files; one BIOS image (65 536 B) | CONFIRMED |

### 2.2 Unit-test matrix (fresh build, not stale EXEs)

All ten test binaries were rebuilt from source with clang into `build/scratch/g0/` and run with exit
status captured. Every count **matches the historical figures** quoted in the plan:

| Test | Exit | Result | Plan's historical figure |
|---|---:|---|---|
| `kat` | 0 | 145/145 checks passed | 145/145 PASS |
| `cyc` | 0 | 80/80 state counts match | 80/80 PASS |
| `alu_xcheck` | 0 | 4 500 000 checks, 0 mismatches | 4 500 000 PASS |
| `alu_xcheck2` | 0 | 7 400 764 checks, 0 mismatches | 7 400 764 PASS |
| `exec2` | 0 | 11 871/11 871 exec checks passed | 11 871/11 871 PASS |
| `dref` | 0 | decoder reference output produced | n/a (tool) |
| `hw_test` | 0 | 227 checks, 0 failures | 227, 0 failures PASS |
| `k2ge_test` | 0 | 41 checks, 0 failures | 41 PASS |
| `z80_test` | 0 | 73 checks, 0 failures | 73 PASS |
| `psg_test` | 0 | 24 checks, 0 failures | 24 PASS |

`ctest` on the Ninja+gcc build: **9/9 passed**.

Note on build shape: `z80_test` must **not** be linked with `src/hw/z80.c` -- the test supplies its own
bus stubs (`z80_bus_r8/w8/in/out`), so linking both produces duplicate symbols. `alu_xcheck`/`alu_xcheck2`
need the full `hw` set (they reference `bus_r8`/`bus_w16`/`bus_w32`), not the core set alone. These are
build-shape facts, not test failures.

### 2.3 Live link control re-established

`tools/link_nav.c` was rebuilt and a two-console TCP pair was run against the historically working
control (Last Blade, 4 000 frames, `PACE=1`):

```
console A: tx 402 / rx 428
console B: tx 428 / rx 402
```

Symmetric and exact: every byte A transmitted was received by B and vice versa, with **no host-side
byte loss**. This confirms the harness and the working linked-game path are intact and usable as the
control baseline for any future change (plan section 10.3 step 4).

### 2.4 Baseline manifest

`build/scratch/g0/baseline_manifest.txt` records: toolchain identity, SHA-256 of 34 project sources,
the generated BIOS sources (`build/gen_bios/*.c`), the BIOS image, selected cartridge images, the
full unit-test matrix with exit codes, the ctest result, the live link control result, and the
transport parity result. This is the artefact that later manifests must cite.

---

## 3. Plan findings verified at their exact source sites

Every register in the plan's section 1.3 findings register was re-located in the current source. All
line references in the plan still resolve.

| ID | Site (verified) | Observation | Status |
|---|---|---|---|
| RP-V01 | `src/hw/ngpc.c` `ngpc_digest()` | `MIX` list covers `cpu, ram, z80ram, vram, io, req, lvl, cnt, z80, z80_comm, fc, line, lfc, pre`. **No** UART queue/shifter/phase, no timers beyond `cnt`, no ADC/RTC/watchdog, no PSG, no framebuffer, no flash. Confirmed omission. | CONFIRMED |
| RP-V02 | `src/hw/ngpc.c` `ngpc_run()` | `sync_hw()` + `ngpc_irq_poll()` are polled at shared block boundaries in both interpreter and native paths. Confirmed. | CONFIRMED |
| RP-T01 | `src/frontend/link_tcp.h:24,34` | `link_flush` and `link_send` call `send(...)` and **discard the return value**; the delay queue pops the entry regardless of delivered bytes. Confirmed. | CONFIRMED (see section 4) |
| RP-T02 | `src/frontend/link_tcp.h:37-42` | `g_rts_any` latches "asserted at any time since the last poll" and is sent as a single coalesced level. Confirmed. | CONFIRMED (see section 4) |
| RP-T03 | `src/hw/ngpc.c` `ngpc_link_rx()` | `if (S.sio_qn < sizeof S.sio_q) { ... }` -- a full 256-byte staging queue **silently declines** the new byte. Confirmed. | CONFIRMED (see section 4) |
| RP-U02 | `src/hw/ngpc.c` `io_write()` case `0x50` | `S.sio_txbuf = v; S.sio_txfull = 1;` -- the pending TX byte is replaced unconditionally. Confirmed. | CONFIRMED |
| RP-U03 | `src/hw/ngpc.c` `io_read()` case `0xB1` | `(S.power ? 0 : 1) | 2` -- bit 2 is hard-wired 0. Confirmed. | CONFIRMED |
| RP-U01 | `src/hw/ngpc.c` `sio_advance()` | TX interrupt is requested when one bit period remains in the shifter (`S.sio_shleft - stopbit`), matching E67's datasheet reading. Confirmed in source; **document pages still unread** (see section 5). | SOURCE-CORROBORATED / DOC OPEN |
| RP-S01 | `src/hw/ngpc.c` `sync_hw()` + `src/recomp/lift.c` | `sync_hw` uses `IO(0x80) & 7` (gear) observed at sync time for the whole accumulated delta; the lifter prepends a static cycle charge. Confirmed. | CONFIRMED |
| RP-D01 | `reports/RecoPocket_Reference_Guide.md` | Section 12 still reports the older B1/serial-status wording and older test counts (e.g. 186/186 hw_test vs today's 227). Drift confirmed. | CONFIRMED |

---

## 4. G2 -- Transport parity fixture (built and executed)

### 4.1 What was built

`build/scratch/parity/transport_parity.c` -- a fixture that drives the **real, unmodified**
`src/frontend/link_tcp.h` against a **fake socket** implementing Winsock semantics (short writes,
`WSAEWOULDBLOCK`, fatal error, split reads, EOF). The genuine `src/hw/ngpc.c` is linked, so guest
staging (`ngpc_link_rx`) and the guest UART run for real; only the host socket API is substituted.

Design notes that matter for the campaign:

- Expected values are taken from the **plan's requirements**, not from the current implementation, so a
  FAIL records a contract violation rather than merely restating current behaviour.
- Each fixture runs in its **own process**: the adapter reads its test-aid environment exactly once
  (`link_env()` guards on `g_dly_ms >= 0`), so per-fixture environment state cannot be isolated inside
  a single process. The T-09/T-13 delay and drop fixtures depend on this.
- The fake socket must be defined **before** the redirect macros, and the genuine guest entry points
  must be bound **before** the `ngpc_link_rx` macro, otherwise the observer wrappers recurse into
  themselves. Both traps are handled in the fixture and are worth remembering for future fixtures.

Runner: `build/scratch/parity/run_parity.ps1`. Results: `build/scratch/parity/parity_results.txt`.

### 4.2 Result: 5 passed, 7 failed of 12

| ID | Fixture | Result | Finding |
|---|---|---|---|
| T-03 | would-block send: message retained and retried | **FAIL** | `send()` returning `WSAEWOULDBLOCK` loses the message outright: the socket saw only `00 42`; `00 41` never reached the wire and was never queued. **RP-T01 confirmed as an actual loss path.** |
| T-04 | short writes: framing preserved, FIFO == submitted | **FAIL** | Scripted short writes produced `00 00` on the wire -- the second byte of a message was written as a *new* frame's tag. Application framing is destroyed by short writes. **RP-T01 confirmed as a framing defect.** |
| T-05 | fatal send error: defined failure, no false completion | PASS | The partial frame is not reported as complete. (Strengthened to also require the partial byte not be counted as delivered.) |
| T-06 | split reads: exactly two frames decoded in order | PASS | Incomplete frame state is preserved across reads; 2 guest bytes delivered in order. |
| T-07a | invalid tag: explicit fault, no phantom guest byte | PASS | A non-zero tag is not interpreted as data. (The *absence of an explicit diagnostic* is a separate REQ-T-003 gap, recorded below.) |
| T-07b | EOF mid-frame: truncation reported, no phantom byte | PASS | A half message at EOF yields no guest byte. |
| T-09 | delay queue full: no forced early flush of scheduled items | **FAIL** | With a 5 000 ms delay armed, 5 000 messages were queued and the socket still received **8 194 bytes** -- the queue overflowed past its 4 096-entry capacity and the overflow path fell through to an immediate send, bypassing every scheduled item. **RP-T04 confirmed: capacity overrun silently degrades into an early flush.** |
| T-10 | reconnect: no stale bytes, stale fault state or stale RTS | PASS | After a close and reconnect only the new message appears on the wire. |
| T-11 | rapid line transitions: each edge preserved (reference mode) | **FAIL** | `assert -> deassert -> assert` between polls produced a single `01 01` message. The intermediate deassertion is invisible to the peer. **RP-T02 confirmed: line history is lost.** |
| T-12 | interleaved data and line messages: stable per-direction order | PASS | `00 41 01 01 00 42` delivered in order, no type misalignment. |
| T-13 | deliberate instrumented loss is the only loss | PASS | Loss confined to the documented `LINK_DROP_N` injection. |
| T-14 | capture sink unavailable: explicit trace failure, no stall | **FAIL** | The adapter has **no trace-failure signal**: when the REC sink is unavailable the recording is silently skipped, with no diagnostic and no stall. REQ-T-003/T-14 gap. |
| T-15 | host RX staging overflow: observable, distinct from guest OERR | **FAIL** | 300 bytes offered to the 256-byte guest staging queue: the surplus is silently declined, the guest OERR flag stays 0, and no host-side overflow counter or diagnostic exists. **RP-T03 confirmed: staging overflow is invisible.** |

### 4.3 What this changes for the plan

The plan classified RP-T01/T03/T04 as "audit targets" and predicted the transport could lose message
bytes or destroy framing. The fixture shows all three consequences are real and reproducible in
isolation, and adds two further gaps (T-14 trace-failure signalling, T-11 line-edge loss) that the
plan's own section 6.1 requirements imply but whose severity is now measured.

**No link-game failure has been attributed to these defects.** The live control above shows the
working path is byte-exact in the absence of injected faults. The defects are confirmed *robustness*
gaps in the host adapter, exactly as the plan scoped them ("not yet tied to a specific game failure").

Because the transport is independent of the Toshiba UART ambiguity (section 6: "largely independent"),
the G2 work can proceed without resolving the UART documentation question.

---

## 5. Documentation and evidence status (unchanged by this work)

The plan's primary-source limitation stands and was **not** resolved here:

- `docs/NGPC/TMP95C265F_TMP95CS64F_en_datasheet_030331.pdf` (10 632 183 B) was not page-audited in
  this pass. The E67 claim ("INTTX0 is generated immediately before the stop bit is sent", section 3.9)
  remains **reported**, corroborated by the source change but not independently verified against a page
  image. PDF page and printed page must be recorded separately when it is.
- `docs/TOSHIBA/TMP95C061BDFG_datasheet_en_20110126.pdf` (10 091 174 B, the part the model's SFR
  tables follow) and the EN/JA CPU books remain the applicable primary sources for G3.
- The `docs/DEVREF/` material is a **secondary** developer reference, and the plan's F5/F6 conflict
  (T1 = 20.83 us vs "about 7 800 IRQ/s") is still **OPEN**.

Nothing in this pass upgrades a `MODEL`, `RE` or `OPEN` classification to `DOC` or `PHY`.

---

## 6. Readiness for implementation and parity testing

### 6.1 Ready now

| Item | State |
|---|---|
| Reproducible build (clang 22.1.8) | Established; commands recorded in section 2 and the manifest |
| Reproducible test matrix | 10 binaries + ctest 9/9, all counts matching the historical record |
| Baseline manifest | `build/scratch/g0/baseline_manifest.txt` |
| Live two-console link control | Last Blade pair, byte-exact both directions |
| Transport parity fixture (G2) | Built and executed; 7 confirmed contract violations |
| Census tooling | `tools/mode_cmp_all.py`, `tools/lift_all.py`, `build/recomp.exe` all present and runnable |
| Crush Roller cartridge | Present and liftable (61 blocks, 144 instructions, 136 native, 8 helper, 0 undefined) |

### 6.2 Blocked / requires a decision

| Item | Blocker | Note |
|---|---|---|
| G3 UART conformance | No authoritative page-level reading has been performed | The plan requires full-manual reading, page images for numeric/bitfield claims, and PDF-vs-printed page recording. Cannot be marked verified from the current source alone. |
| B1 bit 2 semantics | E61 result (bit 2 fixed 0) left the failure in place | Remains an **inference**; the plan forbids calling it an official error flag without authority. |
| Crush Roller navigation script | The REACT navigation scripts live in `logs/progress.md` narrative and ad-hoc shell files, not as a stored, versioned fixture | A reproducible navigation script must be captured before section 10.3 step 5 can run. Recommend storing one per title in the scratch output directory. |
| 60-second linked gameplay proof | The plan's threshold is ~3 600 gameplay frames at provisional 59.95 Hz, excluding BIOS/menu idle | A measurement harness that distinguishes *gameplay* frames from total frames does not yet exist; `link_nav.c` reports total frames and `tx/rx` counts only. |
| Physical (PHY) evidence | No NGP/NGPC hardware, no instrumentation, no owner authorisation | Remains **BLOCKED**, as the plan states. |
| Latency / jitter / loss campaign | Owner deferred (plan section 10.3) | Not run. The transport fixtures above are functional correctness tests, explicitly not a latency study. |

### 6.3 Recommended next authorised steps

Consistent with the plan's section 13.3 first work package (RP-WP01) and the G0 -> G1 -> G2 ordering:

1. **G2** -- implement the REQ-T-001..T-006 adapter contract against the existing fixtures: retain
   uncommitted bytes on partial write, retry on `WSAEWOULDBLOCK` without dropping, bound the delay
   queue with an explicit capacity/backpressure policy instead of the silent overflow -> early-flush
   fall-through, expose an explicit staging-overflow counter distinct from guest OERR, preserve each
   line edge, and raise an explicit trace-failure diagnostic. Re-run `run_parity.ps1` to green
   **before** touching any guest UART behaviour.
2. **G1** -- build the canonical, versioned state inventory and digest (REQ-V-001..V-004) with the
   sensitivity tests, keeping `ngpc_digest` labelled legacy/partial until the replacement evidence is
   recorded.
3. **G3** -- page-level reading of the Toshiba UART material, with PDF and printed page recorded
   separately, and a derived state-transition table; extend (not discard) `hw_test.c`'s existing
   UART assertions.
4. **G5** -- only after 2 and 3: reproduce Crush Roller with a stored navigation fixture and capture
   the first causally incorrect byte through the plan's section 9.3 trace ladder.

---

## 7. Artefacts produced

All new artefacts live under the scratch output directory; no project source, ROM, BIOS, save data or
original capture was modified.

| Path | Contents |
|---|---|
| `build/scratch/g0/` | Fresh unit-test binaries; `baseline_manifest.txt` |
| `build/scratch/g0/pair/` | Live link control run output (console A / console B) |
| `build/scratch/parity/transport_parity.c` | G2 fake-socket parity fixture (source) |
| `build/scratch/parity/transport_parity.exe` | Compiled fixture |
| `build/scratch/parity/run_parity.ps1` | Per-process fixture runner |
| `build/scratch/parity/parity_results.txt` | Recorded fixture results (5 pass / 7 fail) |
| `build/scratch/parity/IMPLEMENTATION_PREPARATION_REPORT.md` | This document |
| `build/scratch/cmn/` | CMake+Ninja+gcc build used for the ctest 9/9 verification |
| `build/scratch/cm/` | Default (MSVC) CMake attempt -- retained as the evidence that it fails |

---

## 8. Status of the plan's acceptance gates

| Gate | Status | Basis |
|---|---|---|
| G0 | **PASS** | Baseline manifest, reproducible build, test matrix attributable to exact revisions, live control captured |
| G1 | **NOT STARTED** | Canonical state/digest work not begun |
| G2 | **FAIL** | 7 of 12 transport fixtures violate the stated contract (section 4.2) |
| G3 | **BLOCKED** | Authoritative page-level reading not performed |
| G4 | **NOT STARTED** | -- |
| G5 | **BLOCKED** | Depends on G2/G3; navigation fixture not yet stored |
| G6 | **NOT STARTED** | Depends on G2/G5 |
