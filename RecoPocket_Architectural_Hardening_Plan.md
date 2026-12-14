# RecoPocket — Architectural Hardening & Hardware Conformance Plan

**Revision:** 01 | **Baseline:** repository as inspected through development log Entry 67  
**Date:** 13 December 2026 (CST)  
**Project owner and director:** Chris Kincaid  
**Document status:** proposed engineering requirements for owner approval; not an implementation authorization or a hardware-conformance certificate.

---

## 0. Executive directive

RecoPocket is a documentation-driven native recompilation framework for the Neo Geo Pocket/Color. Its purpose is not merely to launch cartridge software, emulate an approximation of a handheld, or show successful multiplayer screenshots. Its purpose is to execute original guest software through an independently understood architecture with defensible hardware semantics, reproducible native execution, and reliable link-cable behavior.

The immediate work is to harden the existing system, particularly **observability, UART/link transport, scheduling precision, regression integrity, and unresolved hardware provenance**. Do not throw away the working implementation. Preserve verified behavior, improve the quality of the evidence, and correct demonstrated defects systematically. A title-specific success must never conceal a framework-level defect.

**Priorities:**

1. Freeze the existing baseline and establish the provenance of results.
2. Repair the verification infrastructure so that it can actually detect hardware-state divergences.
3. Separate physical-console semantics from host transport behavior and test each in isolation.
4. Resolve documented UART behavior and timing against original material; distinguish confirmed hardware semantics from inferences.
5. Investigate Crush Roller using cycle-stamped first-divergence evidence, not trial-and-error compatibility patches.
6. Validate fresh linked gameplay across the previously working titles after any shared-subsystem change.
7. Expand conformance and compatibility systematically, without claiming unmeasured hardware parity.

**Do not interpret this plan as permission to modify the repository.** The owner authorizes implementation, scope changes, test campaigns, architectural replacements, and acceptance exceptions.

### 0.1 Normative language

- **MUST / MUST NOT**: proposed mandatory engineering requirements.
- **SHOULD / SHOULD NOT**: recommended default; deviations require documented justification.
- **MAY**: optional technique, not an obligation.
- A requirement becomes binding on implementation once accepted by the project owner.
- New test thresholds, schemas and interfaces below are proposed engineering gates, not previously ratified project policy or measured hardware specifications.

## 1. Baseline, evidence, and limitations of this plan

### 1.1 Sources actually inspected

Live Windows repository: `C:\Users\Carpool\Desktop\RecoPocket_Project`.

| Source | What was inspected |
|---|---|
| `logs/progress.md` | Recent entries through Entry 67, especially 50–67 (link investigation, validation, regression and known deviations). |
| `reports/RecoPocket_Reference_Guide.md` | Architecture, findings register F1–F22, verification results, open items. Some entries are older than current code. |
| `CMakeLists.txt` | Build targets and registered tests. |
| `src/hw/ngpc.c` | System-state declarations, UART, I/O handlers, reset, scheduler and digest. |
| `src/frontend/link_tcp.h` | Connection, framing, transport queue, nonblocking I/O, /RTS coalescing, delay/drop instrumentation. |
| `src/rt/rt_dispatch.c`, `src/recomp/lift.c` | Native block dispatch and emission/scheduling contract. |
| `tools/link_nav.c`, `tests/hw_test.c`, `src/frontend/win32_main.c` | Harness, replay, tests and presentation-loop sections relevant to connectivity. |
| `docs/` | Inventory of Toshiba CPU books, component datasheets, developer references and TI material; not a cover-to-cover document audit. |

References to source line numbers below describe the inspected baseline, not permanent identifiers. Locate by symbol when implementing. Entry 67 is a provenance anchor, not a source revision identity. No baseline binaries were rebuilt or run during this inspection. The root listing did not show a `.git` directory; do not assume version control or reproducibility from that listing alone.

**Primary-source limitation:** the supplied 220-page `docs/NGPC/TMP95C265F_TMP95CS64F_en_datasheet_030331.pdf` returned no searchable text from the inspected extraction methods. Its claimed section 3.9 UART timing behavior is reported in Entry 67, not independently verified by this inspection. Inspect the original page images before promoting that claim to independently verified status. Record PDF page and printed page separately.

### 1.2 Historical results — retain without overstating

| Measure | Reported result | Evidentiary boundary |
|---|---:|---|
| BIOS/cartridge hand-off | 116/116 images | Reaches cartridge code; not a full gameplay or commercial-compatibility claim. |
| CPU known-answer tests | 145/145 | Guide records document worked examples. Must preserve underlying vectors, not just count. |
| CPU state-count tests | 80/80 | Does not establish absolute hardware clock conversion. |
| CPU instruction execution checks | 11,871/11,871 | Existing reported result; not independently repeated. |
| Encoding table checks | 40,426, 0 mismatches | Guide; test assumptions must remain traceable. |
| ALU comparisons | 4,500,000 and 7,400,764 | Internal cross-checks, not independent silicon validation. |
| System translation comparison | 116/116; 1,511,436,911 native blocks | Shared hardware scheduling and incomplete digest. |
| Hardware unit checks | 227, 0 failures | Entry 67; tests of model behavior, not entire physical system. |
| K2GE / Z80 / PSG checks | 41 / 73 / 24 | Guide; no claim of exhaustive conformance. |

Baseline link results are **historical**, not confirmed against Entry 67 for every title:

| Title | Reported gameplay duration | Evidence |
|---|---:|---|
| Baseball Stars Color | 67.6 s | E54: 4,050 gameplay frames; E52: pair replay identity before UART change. |
| Bust-A-Move Pocket | 71.7 s | E56: ~4,300 gameplay frames. |
| Samurai Shodown! 2 | 85 s | E62/E66: ~5,100 gameplay frames; paired replay before UART change. |
| Match of the Millennium | 70 s | E62/E66: ~4,200 gameplay frames; paired replay before UART change. |
| Fatal Fury First Contact | 82 s | E63/E66: ~4,900 gameplay frames; shorter E67 regression. |
| King of Fighters R-2 | 83 s | E64/E66: ~5,000 gameplay frames; paired replay before UART change. |
| Gals' Fighters | 82 s | E65/E66: ~4,900 gameplay frames; shorter E67 regression. |
| Last Blade | Prior linked run and pair identity | E49: 4,000 total frames; do not infer 60 seconds of gameplay. |

E67 reports a 5,200-frame linked regression for Fatal Fury and Gals' Fighters. Total execution length is not connected gameplay duration. E66 pair identity used the previous UART timing and the current limited digest. Preserve these accomplishments as such. Do not retroactively label them hardware conformance or a complete post-change regression.

Placeholders: Biomotor Unitron and both Card Fighters Clash versions require in-game access (E55/E57); Pocket Tennis and other remaining titles need current classification. E67 Crush Roller fails handshake; no linked gameplay. The owner previously deferred latency sweeps: keep that policy unless explicitly revised. Basic transport integrity is a separate obligation from a latency-tolerance campaign.

### 1.3 Confirmed findings and investigation register

| ID | Classification | Baseline observation | Consequence / next evidence |
|---|---|---|---|
| RP-V01 | Confirmed verification gap | `ngpc_digest` (ngpc.c:686–692) omits UART queue/buffers/phase, additional timer state, ADC/RTC/watchdog state and PSG state. | Existing equality claims cover selected state only. Develop canonical subsystem state and adversarial omission tests. |
| RP-V02 | Confirmed validation boundary | `ngpc_run` (652–684) makes interpreter and native paths poll at shared block boundaries. | Translation equivalence cannot prove hardware timing. Separate independent timing oracle/test vectors. |
| RP-T01 | Confirmed transport robustness defect | `link_tcp.h:24–34`: nonblocking sends ignore return values; delayed queue pops regardless of delivered bytes. | Short writes, errors, backpressure may lose message bytes or destroy framing. Reproduce under controlled fake socket. Not yet tied to a specific game failure. |
| RP-T02 | Known transport deviation | `link_tcp.h:37–42`: asserted-any RTS coalesces within a polling interval. | May hide deassertion; measure line histories and determine semantics. |
| RP-T03 | Confirmed absence of overflow signal | `ngpc_link_rx` (ngpc.c:346) silently declines new bytes when 256-byte queue is full. | Host staging overflow is invisible; distinguish it from guest UART OERR. |
| RP-T04 | Candidate | Delayed queue full falls through to forced flush; normal send calls ignore progress. | Investigate delay ordering/reconnect/reset behavior separately; do not run latency sweeps as a default. |
| RP-U01 | Reported timing change, source corroborated | E67 sets TX interrupt immediately before stop-bit phase in current `sio_advance`; earlier model signaled at shifter load. | Verify primary pages and semantics; assess applicability to the actual NGPC variant. |
| RP-U02 | Confirmed modeled behavior; hardware undecided | SC0BUF write replaces pending TX byte unconditionally (ngpc.c:508–511). | Probe full-buffer writes and simultaneous interrupt/transfer. Incorrectness on silicon not yet established. |
| RP-U03 | Unverified inference | Current B1 bit 2 fixed zero (ngpc.c:492); E61 replaced RTS-based inference. | Do not call an official error flag absent authoritative evidence. Preserve B1 bit 0/1 BIOS power/battery tests. |
| RP-U04 | Confirmed implementation characteristic | RX processing uses a host queue plus fixed inter-byte gap; first queued byte can be consumed during the next hardware step without a modeled receive-start interval. | Specify whether transport event represents start or completion; compare against UART RX timing requirements. |
| RP-S01 | Timing discrepancy candidate | `sync_hw` converts accumulated CPU cycles using clock-gear register value observed at sync time; static block cycle charge is prepended in lift.c:296. | Gear transitions and MMIO access timing inside blocks may retroactively affect time. Prove with precise fixtures. |
| RP-C01 | Open compatibility failure | E61/E67 Crush Roller frames contain unexpected interleaved/duplicate bytes after handshake. | Isolate first causally incorrect byte/event; no guessed title-specific delay. |
| RP-D01 | Documentation drift | Reference guide describes older B1/serial status and older test counts; E67 newer. | Update reports only after evidence is reproduced; distinguish historical snapshots from current status. |

Other outstanding hardware questions in the guide: F5/F6 prescaler and intended timer-3/Z80 cadence; F7 clock gear; F9 Pusher Program; F15 sprite chaining; F16 window edge; F17 Character Over; F18–21 raster and TI0; F22 PSG assumptions; F2 CB81 coverage/silicon behavior; flash and register policies. These are a backlog, not a license to change them during UART troubleshooting.

## 2. Non-negotiable development rules

### R-01 — Primary documentation and provenance

Original manufacturer material and documented observations of physical hardware are the authorities on hardware behavior. Use the relevant Toshiba manuals, original console documentation when available, and component documentation within their proven applicability. A generic Toshiba variant is not automatically identical to the console integration. A manufacturer's CPU instruction table and an unofficial console wiki are not interchangeable.

BIOS and cartridge disassembly establish how specific software uses the machine. They constrain possible hardware behavior; they do not exhaustively prove the hardware's implementation. Community reverse-engineering material is valuable but must be labeled by source and certainty. Existing emulator and recompiler source may be consulted only as a cross-check under the owner's rules; do not transplant its behavior, tables or assumptions as implementation authority.

No invented register meaning, timing constant, return value, default latch state, or edge convention. If the evidence does not resolve a behavior, preserve an explicit provisional model or leave it unsupported, as directed.

### R-02 — Read, then represent, then implement

Before modifying a subsystem:

1. Inventory all relevant original document revisions, part numbers, pages, timing charts and errata.
2. Read the applicable manual in full, including front matter, terminology, electrical/timing conventions, mode diagrams, and footnotes. A search hit or OCR excerpt is not sufficient.
3. Record the page image for critical numeric or bitfield claims and confirm OCR against it.
4. Derive a state transition table, timing/event table, reset table, register-mask table and known-answer fixtures as applicable.
5. Walk the existing implementation against each requirement. Classify matches, deviations, assumptions and conflicts.
6. Obtain an implementation scope decision; patch the smallest coherent unit.
7. Verify with independently calculated expected results, then differential checks and actual guest behavior.

Do not let a context window serve as the sole repository of engineering knowledge. Persist traceable findings in a reviewed project-controlled evidence ledger. Resume by reading that ledger and the relevant primary pages, not by guessing from a chat summary.

### R-03 — Evidence taxonomy

Every nontrivial hardware or correctness claim MUST carry one or more provenance labels:

| Label | Meaning |
|---|---|
| DOC | Original manufacturer document; verified page, part/revision and applicability. |
| PHY | Physical hardware experiment; repeatable method, setup, capture and uncertainty. |
| SW | Observed BIOS/cartridge behavior with exact image identity and trace. |
| RE | Attributed community analysis or reverse engineering; distinguish its own physical evidence from inference. |
| REF | Comparison with a reference emulator/recompiler; not primary authority. |
| DER | Derivation from identified inputs, equation, units and assumptions. |
| MODEL | Intentional provisional/accommodation behavior; not certified as hardware. |
| OPEN | Conflicting, insufficient, unread, or unresolved evidence. |

Record requirement ID, subsystem, source path and checksum, document edition, printed/PDF page, section/figure/table, register/instruction, verbatim value (where appropriate), interpreted behavior, applicable device, counterevidence, derivation, implementation symbol, fixture ID, current result, and owner-approved exception if necessary. A manual conflict is not resolved by picking the one that boots more games. Software observations and compatibility are constraints; physical measurement or more applicable evidence may resolve them.

### R-04 — No proxy success in place of acceptance

Do not mark a task complete because code compiles, a ROM boots, a menu becomes reachable, a link identity is exchanged, a screenshot looks plausible, a count of tests passes, or two internally related implementations agree. All are distinct observations. Only the applicable gate can be declared passed.

Failure is an investigation input. Do not stop at an intermediate event if authorized to complete the agreed work; stop at a scope boundary, unsafe/unknown operation, missing authoritative input, or owner-prescribed checkpoint. State the obstacle precisely and request the necessary decision.

### R-05 — Scope, ownership, and change discipline

- Owner: Chris Kincaid conceived, directs and owns the project; agent assistance does not confer project authorship or decision authority.
- Protect original devlogs and provenance statements; append evidence, do not rewrite history.
- No title code patches, BIOS bypasses, synthetic multiplayer input mirroring, protocol shortcuts, hidden timing overrides, per-title special treatment, or fallback increases to make a report go green.
- No new external dependencies, code donor imports, blanket rewrites, new compatibility policy, or changes to ROM images without owner authorization.
- Preserve existing controls, behavior and working binaries until changes pass review. Use approved worktrees/snapshots and a test scratch output directory; do not overwrite raw capture, original ROM or save data.
- One causal variable per isolated experiment. If a fix consists of logically inseparable changes, explain the coupled invariant and test the group.
- Record every altered file, exact function, rationale, before/after status, test configuration and rollback procedure.
- Build parallelism default: at most two workers unless specifically authorized otherwise. Protect other active project/agent processes; never terminate unrelated work.
- Never edit hardware documents or tests to silence legitimate discrepancies. Test changes require a documented requirement and independent expected result.
- No unauthorized repository access beyond the project scope. No public upload or distribution of source, ROMs or BIOS content.

## 3. Target architecture and dependency boundaries

Preserve the present native translation strategy. The target is a precise execution and observation contract, not a demand for an immediate rewrite.

```text
          ROM / BIOS identity + immutable code bytes
                              |
              TLCS-900/H decode and ISA semantics
                    |                   |
              interpreter         static lifter
                    |              native blocks
                    +--------+----------+
                             |
                  guest execution contract
           register state, exact bus accesses, cycle offsets
                             |
                  deterministic system scheduler
                             |
          +--------+---------+----------+----------+
          |        |         |          |          |
       interrupt  timer    video       Z80        UART
       / microDMA / RTC    K2GE      PSG/DAC      ch.0
          |        |         |          |          |
          +--------+---------+----------+          |
                 canonical emulated state          |
                                           cable interface
                                      guest line/byte semantics
                                                  |
                                      transport adapter (TCP)
                                      ordered delivery, framing,
                                        backpressure, disconnect
                                                  |
                                             remote console

     Presentation and test harness consume observations; neither
     owns guest timing or may manufacture a successful link result.
```

| Boundary | Required contract | Forbidden leakage |
|---|---|---|
| ISA → execution | Documented instruction effects, cycles, access size/order and exception semantics; register/bus state explicit. | Host network, display, guest-title policy. |
| Lifter → runtime | Guest block identity, exact code source, entry/exit PC, execution cost and event boundaries. Unknown code only via declared fallback. | Silently treating mutable guest code as immutable generated code. |
| Runtime → scheduler | Time unit explicit, deterministic advancement, event ordering and IRQ acceptance defined; bus synchronization at meaningful boundaries. | Host wall-clock or socket readiness determines guest CPU state. |
| Scheduler → peripherals | Advance each domain by declared rational timing; process events causally, never twice, and retain phase. | Calling hardware only at arbitrary convenient block boundaries while claiming hardware-accurate timing. |
| UART → cable | Well-defined byte event (start vs completion), line assertion/polarity, connection transitions and timestamps. | TCP behavior substituted for UART registers or interrupt rules. |
| Cable → TCP | Ordered, lossless application framing absent declared faults; queue and error reporting. | Rewriting, suppressing, synthesizing, interpreting game protocol. |
| Frontend/harness → runtime | Inputs, pacing, presentation, explicit test stimuli; deterministic observation and recording. | Blocking guest progress on logs; hiding dropped messages; guessing player roles. |
| Verification | Canonical state, event traces, source hashes, deterministic stimuli and expectations. | Raw pointer/padding hashes, silently changed test criteria, test-only hacks in normal paths. |

**Clock vocabulary:** reserve separate names for oscillator frequency, CPU state frequency, system/scheduler ticks, prescaler input, Z80 T-states, UART bit period, scanline position and host monotonic time. Existing names such as `fc` / `FC_HZ` are model identifiers and are not proof of physical oscillator frequency. Never compare host milliseconds directly to emulated ticks without an explicit conversion and caveat.

**Target scheduling principle:** advance time causally between documented observable boundaries. Do not require one-instruction interpretation for all execution; a block may remain native if its timing and side effects are exact at required boundaries. Never optimize across a side effect, timing event, interrupt opportunity, clock change or mutable-code boundary without proof.

## 4. Stage 0 — Freeze and reproduce the baseline (G0)

**Objective:** establish a repeatable pre-change state and a trustworthy run manifest.

1. Find the canonical working directory, actual build procedure, toolchain executable/version, flags, architecture, generated source inputs, and build dependency graph. Inspect `tools/build_player.py` and existing scripts before assuming CMake is used. CMake currently exposes unit targets and frontend/harness, but the guide states direct clang builds were used; verify, do not declare CMake functional merely because the file exists.
2. Record SHA-256 for all relevant sources, generated sources, compiler binaries/version identity, BIOS and cartridge images, build outputs, tool scripts, and input/replay scripts. Hash only required inputs, not unrelated proprietary content. Store artifacts locally under owner-approved paths.
3. Identify whether the directory is version-controlled. Use an approved commit/worktree or immutable baseline manifest/snapshot. Preserve untracked documentation and existing binaries. Do not initialize version control or alter files without authorization.
4. Record initial guest state, ROM catalogue/revision, startup power/reset sequence, saved flash/RTC state, keyboard/button stimulus, transport mode, peer startup ordering, network conditions, execution mode, frame/step limit, and logging settings.
5. Run existing independent unit tests on a fresh build, not just stale EXEs: kat, cyc, alu_xcheck, alu_xcheck2, exec2, hw_test, k2ge_test, z80_test, psg_test; inspect dref and additional tools for expected use. Compare to previous counts, investigate discrepancies, and archive raw output/exit status.
6. Reproduce one previously linked control (e.g. Fatal Fury), one complex control (e.g. Gals' Fighters), and one failing case (Crush Roller) using current revision. Run no-donor reference checks only as separately labeled comparisons.
7. Capture all failures, including harness setup/timeout/process failures. A run that never reaches the intended mode is INCONCLUSIVE for link gameplay, not a proven link failure. A missing trace is not a pass.

**G0 exit:** baseline manifest provisioned, reproducible build identified, test matrix results attributable to exact revisions, controls and failing trace captured or blockers explicitly logged. No source changes needed to claim G0 if baseline already exists; never manufacture the result.

---

## 5. Stage 1 — Verification infrastructure (G1)

### 5.1 Canonical state and equality

**REQ-V-001:** Define a versioned, canonical, endian-explicit serialization of all mutable emulated state that determines future behavior. Do not hash entire C structs as memory blobs: padding, pointer values, compiler ABI, platform endianness and uninitialized bytes are not meaningful machine state.

The inventory must cover at minimum:

| Category | Required state |
|---|---|
| TLCS-900/H | PC, all banks/registers, SR/flags, stack, halt/exception state, instruction/cycle state and mutable control registers; independently verify actual struct fields. |
| Memory | Work RAM, shared RAM, VRAM, internal I/O, mutable flash content and command state; immutable BIOS/ROM identified by hash. |
| Scheduler | Total emulated time, per-domain phase, remaining budget, pending events, timing/clock gear, scheduler ordering metadata necessary to reproduce transitions. |
| IRQ / DMA | Requests, priority, pending NMI/watchdog, DMA registers, vectors, counts, activation/completion/timing. |
| Timers | Prescaler phase, compare values, up counters, 8/16-bit counters, capture and double buffers, flip-flops, pending matches and latches. |
| Serial | TX/RX buffers and fullness, current TX shifter/phase, pending interrupt, RX event queue in logical order, gap/phase, error flags, peer line state, connection state insofar as guest-visible. |
| Z80 | Registers, interrupt/NMI state, enable and residual budget, comm latch, shared memory and guest-visible audio port state. |
| PSG/DAC | Tone/noise counters/phases, attenuation, stereo latches, noise LFSR and DAC state; resampler/filter phase if relevant to deterministic audio. |
| Reset/power/RTC/ADC | Guest-visible inputs and latches, watchdog countdown, time and calendar phase, ADC conversion/result/remaining time, flash mode, power and reset state. |
| Video | State that controls future pixel/status output, line/phase, latches; framebuffer as independent output digest. |

Distinguish state domains:

- **Machine semantic state**: required for interpreter/native and replay equivalence.
- **Output state**: framebuffer and canonical audio samples; compare separately with declared cadence and representation.
- **Host adapter state**: wire queue, socket state, incomplete frame, host fault events; separate from guest digest, but included in adapter replay where meaningful.
- **Diagnostics-only**: profiling counters, logger internals, pointers, host time, block execution statistics; exclude from machine equality unless demonstrably guest-visible.

Do not compare host queue memory layout or unused ring slots; compare logical pending contents/order and relevant cursors. Do not make live network events deterministic by erasing them from the input tape. Include actual cable event delivery data. If RTC depends on host time, capture time-origin input explicitly. If float audio varies between compilers, define a canonical output policy and justify tolerance by evidence; never apply a tolerance to integer guest state or wire bytes.

**REQ-V-002:** Emit per-subsystem hashes and overall digest using a documented algorithm, with canonical state snapshot/diff on first mismatch. Hash is an acceleration tool, not mathematical proof of equality. For a strict identity test, compare canonical bytes or fieldwise state at defined checkpoints; a matching 32-bit hash is not proof of complete identity. Use a collision-resistant digest for manifests and retained evidence; use a fast diagnostic hash as an optional first-pass filter.

**REQ-V-003:** Provide a schema ID and explicit exclusions list. Any new mutable guest-authoritative field must be added to state inventory and reviewed. Version mismatch is an error, not a comparison pass.

**REQ-V-004:** Each inventoried field must have a sensitivity test: perturb a meaningful value independently and assert that the appropriate state comparison detects it; prove diagnostics-only fields do not cause false divergence. Special cases: pending UART byte with identical RAM, different peer RTS, different TX countdown, ADC conversion in flight, timer buffer before latch, different flash command mode and PSG phase. Older `ngpc_digest` should remain labeled legacy/partial until replacement evidence is recorded.

### 5.2 Deterministic trace contract

A minimal event record should include:

```text
schema_id, run_id, console_id, monotonic_event_seq,
emulated_tick, CPU_state_count, frame, scanline, subline_phase,
guest_pc, executing_mode, event_kind, address, access_width,
old_value/new_value (when observable), queue_depth, cause_id,
host_monotonic_timestamp (diagnostic only)
```

Capture at least the following event kinds, with a shared ordering convention:

- CPU instruction/guest block entry/exit, relevant MMIO read/write, IRQ request and acceptance; DMA request/transfer/completion.
- SC0BUF read/write, UART shift start, TX-buffer release, TX IRQ request, stop-bit start, TX completion, RX arrival and IRQ request, receiver overflow/error/clear, RX enable/mode changes.
- Local RTS level changes, CTS changes at the receiver, cable connect/disconnect, queue insertion/dequeue, host send-requested bytes vs send-committed bytes, receive chunks vs parsed messages.
- Host backpressure, partial I/O, staging overflow, fault injection, log drop and pacing stall.
- Guest input, startup seed, navigation stage, end result, semantic digest and output checkpoint.
- Gear change, timer/scanline boundaries and other relevant events when chasing scheduling problems.

**Trace requirements:** preserve chronological ordering within a console, define how simultaneous events are ordered, attach causal sequence IDs rather than trying to synchronize wall clocks, and never sort events by wall time to fabricate an emulated order. On a real two-console run, one console's tick zero may differ from the other's; compare local sequence and corresponding cross-wire events rather than assuming common clock phase. Store raw logs plus derived analyses. Integrity-check record sequence and truncation. Redact only genuinely private local metadata when sharing; keep original local evidence.

Logging must not stall the guest or peer. E52 already records a six-second stdout/stderr pipe blockage. Use bounded asynchronous/ring capture or file-backed logs, check drain throughput, and disclose dropped records. An overflowing trace invalidates forensic completeness but must not silently alter guest behavior. Instrument only necessary events for wide runs; narrow full instruction tracing around first divergence. Compare instrumented vs uninstrumented runs to detect observer effects.

### 5.3 Replay and comparison matrix

Each mode needs an explicit claim:

| Pair | What it establishes | What it does not establish |
|---|---|---|
| Live native vs replay native | One machine reproduces recorded external input and cable delivery | All network behavior is deterministic or hardware accurate |
| Replay native vs replay interpreter | Translation equivalence under controlled events | Hardware fidelity; both may share incorrect model |
| Interpreter vs independently specified timing fixture | Machine transitions against document-derived expectations | Everything outside fixture coverage |
| Native vs independently specified timing fixture | Native execution preserves required timing and semantics | Exhaustive instruction/whole-library parity |
| Paired live sessions under same deterministic virtual cable | Repeatable exchange and guest progression | Physical hardware equivalence |
| Model vs PHY | Specific documented physical observations within stated uncertainty | Unmeasured silicon behaviors |

Replay tape must specify event meaning, tick or declared quantization, stable sequence for events with equal time, inputs/RTC/reset state, exact ROM and executable revisions, termination boundary and model timing configuration. The current `link_nav.c` records RX events as line indices and injects events before the corresponding line in replay; preserve that compatibility mode as a **line-quantized replay**, not a cycle-accurate one. Any new subline replay mode requires a recording and delivery contract plus boundary tests. Replaying a lossy event tape cannot prove the unrecorded information.

Assess transmitted streams with explicit start/end boundaries. Entry 66 reports a live-stream prefix of replay with 0–3 extra bytes in the last frame. Do not silently accept prefixes as exact equality. Establish a common termination/drain point or prove and label the suffix as outside the agreed comparison boundary. Compare a console to its own replay, not A's entire state to B's; their roles and legitimate inputs differ.

**G1 exit:** complete inventory; sensitivity checks; canonical digest and semantic snapshot tests; deterministic replay scope documented; established controls reproduce with meaningful event and state comparisons. Rerun original equivalence baselines after changes. Reports must state the digest version and exact comparison scope.

## 6. Stage 2 — Host transport correctness (G2)

This stage is largely independent of the Toshiba ambiguity. Fix the transport's software contract first without changing guest UART behavior or selecting game-specific timing.

### 6.1 Frame and lifecycle contract

Existing cable messages are two bytes: tag 0 + data, tag 1 + line level. Preserve the external protocol unless the owner explicitly authorizes a revision. A TCP byte stream is not a message stream. One read may contain part of a message, one message or several. One write may accept zero, one or both bytes, or report failure. Network ordering does not excuse application-level loss.

**REQ-T-001:** Represent each outgoing message by immutable bytes, sequence and send offset. The queue owns the data until every byte is accepted by the socket. On partial progress retain offset; on WSAEWOULDBLOCK retain message and retry only when allowed by the adapter's polling/readiness policy. On disconnect/fatal error, enter a defined lifecycle state and emit an explicit diagnostic. Do not retry a fatal socket forever. No subsequent frame may overtake a partial earlier frame. Log queued vs committed vs peer-observed delivery separately.

**REQ-T-002:** Delay queue and send queue must have explicit order/capacity semantics. A scheduled message must never bypass earlier uncommitted bytes simply because its delay expired, or because queue capacity was reached. Delayed test injection may intentionally change arrival time, but must never silently flush future messages early. The existing `link_flush(1)` fallback and unchecked `send` calls are audit targets.

**REQ-T-003:** Receiving must preserve incomplete-frame state across reads, consume exact messages in order, validate tags and RTS values, and define an error for malformed frames instead of interpreting every nonzero tag as a legitimate RTS. EOF with half a message is a truncated stream, not a complete frame. Receiver logs must distinguish byte arrival, application frame parse, guest staging insertion and guest-visible RX.

**REQ-T-004:** Do not let queue exhaustion become invisible. For host TX queue, host RX staging, and any intentional fault queue: document capacity, high-water marks, admission policy, backpressure and terminal failure. Never conflate staging overflow with UART receiver overrun. A transport overflow may be surfaced as an adapter failure/disconnect if explicitly specified; it must not be hidden as guest OERR or silently drop bytes. No unbounded queues that can consume all memory.

**REQ-T-005:** Define connect, listen, peer attached, reconnect, shutdown, cable pulled and adapter error. On session change, reset or drain partial frame, pending scheduled events, counters, line state and connection-scoped injection state according to approved policy. Old queued bytes or sticky RTS state cannot leak into a new unrelated connection. Preserve actual guest UART hardware semantics on disconnect; the host must not reset the console or manufacture events without an explicit reason.

**REQ-T-006:** Transport should preserve line transitions and byte event order in the adapter contract. Represent actual local assertion/deassertion, not asserted-any conflation. Do not assume transmitting every edge over TCP alone gives physical timing accuracy: both the local event time and remote delivery/quantization must be specified. Establish an uncoalesced reference mode and compare current coalesced behavior; change default only after proving a correct contract and regressions. Record disconnect/initial-line convention explicitly. Do not import another emulator's line behavior solely because it passes one title.

### 6.2 Fault-injection unit tests (not the deferred latency campaign)

Implement against an abstract/fake socket or equivalent isolated adapter fixture. Simulated send results below are host API behavior, not wire timing. Verify output bytes, send offsets, queue contents, state transitions and diagnostic counts after each call.

| ID | Stimulus | Required result |
|---|---|---|
| T-01 | Send A=[0,FC], socket accepts 1 then 1 | Output exactly A; next message starts only afterward. |
| T-02 | Send accepts 1 then would-block then accepts remainder | Keep offset 1, no loss/duplication or premature pop. |
| T-03 | Would-block before any acceptance; later ready | Entire frame retained and delivered once. |
| T-04 | Many queued bytes and alternating short/would-block results | FIFO stream exactly equals submitted messages. |
| T-05 | Fatal send error while one byte remains | Defined adapter failure; partial frame not reported complete. |
| T-06 | Receive [tag], then [value,tag], then [value] | Exactly two decoded frames; correct types and ordering. |
| T-07 | Invalid tag/value; EOF after one byte | Explicit protocol/truncation fault, no phantom guest byte. |
| T-08 | Saturate queue by controlled no-read or would-block | Correct declared backpressure/failure, high-water trace, no hidden drop. |
| T-09 | Delay queue populated; later scheduled item due | No bypass or forced early flush of prior item. |
| T-10 | Disconnect with pending partial write then reconnect | No stale bytes, stale fault state, or stale RTS from old session. |
| T-11 | Rapid assert/deassert/assert before next poll | Each transition preserved in reference mode and event tape; compare legacy coalescing. |
| T-12 | Interleave line and data messages; simultaneous bidirectional stream | Stable per-direction ordering; no type misalignment; no game-specific decoding. |
| T-13 | Intentionally drop message through fault instrumentation | Only documented deliberate loss; distinguish from transport error; normal mode never drops. |
| T-14 | Instrumentation blocked or capture sink unavailable | Explicit trace failure; no silent console stall or false link result. |

Repeat with a real local TCP loopback smoke run plus controlled stalled receiver where practical. Artificial backpressure test is a functional correctness test, not a latency sensitivity study. Record host send completion vs remote received stream separately.

Proposed integration gate: deterministic numbered sequence of mixed data and line messages across complete sessions, at least 10,000 logical messages each direction under varied split patterns and backpressure, exact stream identity (or exact declared terminal failure). This count is a proposed host stress fixture, not a physical-link specification. Require all fault-injection fixtures to pass; regression against the known-good titles before changing UART modeling.

**G2 exit:** no unaccounted message loss, duplication, reordering, invalid tag handling, partial frame corruption or session leakage in the controlled suite; every failure explicit; prior known-good link controls remain viable. No claim that G2 fixes Crush Roller until trace confirms it.

## 7. Stage 3 — UART and link hardware conformance (G3)

### 7.1 Documentation deliverables

Read from the supplied Toshiba CPU/peripheral references; specifically confirm the applicable part/variant of the SC0 UART, data direction, buffering, interrupt-controller behavior and baud generator. Review `docs/TOSHIBA/TMP95C061BDFG_datasheet_en_20110126.pdf`, `docs/NGPC/TMP95C265F_TMP95CS64F_en_datasheet_030331.pdf`, relevant TLCS-900/H CPU books and the local developer reference. Verify the actual console configuration/variant before inheriting a generic timing rule. The E67 claim concerning section 3.9 must be checked against page image; record figure, signal labels and exact event relationship, including whether it is TX buffer transfer, IRQ request or CPU ISR entry. Inspect the cable documentation as a separate source; E51 documents a 25-page read and comparison, but this plan has not independently re-read the original.

Create a table for each used SFR:

| Register | Candidate subject | Required research |
|---|---|---|
| 0x50 SC0BUF | TX write / RX read | Buffer capacity, shifter transfer, full-buffer writes, status interaction, read semantics and reset. |
| 0x51 SC0CR | Error flags and control | OERR/FERR/PERR definitions, masks, sticky/clear conditions, receive mode status. |
| 0x52 SC0MOD | RX enable, CTSE, serial mode | Bit meanings, reset, mode transition, gate phase, clock source. |
| 0x53 BR0CR | Baud timing | Divisors, reload semantics, zero meaning, clock domains, mid-byte changes. |
| 0xB1 | Console-specific status | Separate BIOS-confirmed power/battery semantics from inferred bit 2; establish physical meaning if possible. |
| 0xB2 | Console-specific cable lines | Direction, polarity, local output vs peer input/read-back; cross-wire behavior. |
| 0x77 / interrupt vectors | RX0 and TX0 pending/priority | Request edge and clearing, interrupt acceptance separately from request, interaction with mask/priority and microDMA. |

The register identifiers above reflect the current model and logs, not independent certification for every bit. For every table cell specify DOC/PHY/SW/RE/REF/DER/MODEL/OPEN. Never certify a guessed behavior on the strength of a matching test written from the implementation.

### 7.2 Specify the serial state machine

Derive TX and RX state diagrams and event tables, including idle, waiting for CTS, pending buffer, shift in flight, stop bit, completion, receive enable, receive register occupied, overrun, line transition, reset and disconnect. For each state: event, guard, old state, next state, observable register change, pending IRQ transition, timing and condition priority. Include simultaneous events: buffer write on shift release boundary, CTS transition exactly at start, transmit completion and next character, RX read coincident with receive completion, interrupt mask changes. If the documents leave event ordering unspecified, test physical hardware or record approved provisional arbitration. Do not state that one ordering is universal merely because C code happens to choose it.

The present code implements a 10-bit byte period based on BR0CR; BR0CR=05 yields 3,200 modeled ticks. At a provisional 6,144,000 tick/s this is 520.833 microseconds, nominally 19200 8N1. That arithmetic is a model consistency check, not independent verification of oscillator frequency or of raw baud-register divisors.

In `sio_advance` the current IRQ is requested with one bit period remaining in the shift register; the socket send callback occurs at shift completion. Ensure the fixture distinguishes both exact event ticks and the later CPU ISR acceptance. Existing `hw_test.c:289–311` exercises basic gating, timing, double buffering, RTS callback, overrun read/clear and RXE. Extend—not discard—these tests. Their current assertions verify selected behaviors on the model using `ngpc_advance_fc`; they do not exercise actual CPU MMIO scheduling or host transport.

### 7.3 UART fixture matrix

| ID | Fixture | Required observable evidence |
|---|---|---|
| U-01 | Reset and power cycle every relevant SFR | Masks/defaults per applicable documentation, zero orphaned internal state. |
| U-02 | Idle Tx, write SC0BUF with CTS permissive | Buffer/shifter transitions, precise start, TX request and completion ticks. |
| U-03 | CTS blocks start, then changes | No illegal start; asserted convention and documented release timing. |
| U-04 | CTS changes during frame and at exact boundary | Documented effect on current vs following frame; distinguish from adapter edge delay. |
| U-05 | Two writes with TX active | Pending buffer and in-flight byte independently observable. |
| U-06 | Third write while pending buffer full | Establish documented behavior: replacement, rejection or otherwise; never assume. Test both exact boundary and adjacent ticks. |
| U-07 | Back-to-back frame completion/start; IRQ masked then unmasked | Request vs CPU acceptance separate, no double IRQ or lost pending event beyond specified behavior. |
| U-08 | Receive bytes with exact valid arrival cadence | Correct buffer data, RX IRQ behavior and timing. |
| U-09 | RXE disabled mid-byte / enabled before completion | Observe applicable hardware rule, not guessed whole-byte gate. |
| U-10 | Two receives without intervening read | Exact overrun flag, which byte is retained, clearing rules; derive from documents. |
| U-11 | Concurrent SC0BUF read/error read/arrival | Correct ordering and read side effects. |
| U-12 | Each implemented BR0CR clock/divider selection | Independently derived period; invalid/reserved cases explicitly classified. |
| U-13 | BR0CR/mode changes in flight | Defined application timing or marked open if unestablished. |
| U-14 | Cable connect/disconnect/RTS release | Host event separated from guest SFR, reset behavior proved. |
| U-15 | Same timeline advanced in one large step vs partitions | Equivalent causal events and semantic state when external inputs occur at same ticks. |
| U-16 | Same test with two independent instances on in-memory virtual cable | Both directions, CTS propagation and stable replay/byte history. |
| U-17 | Actual CPU code exercises SFRs under interpreter and native execution | At documented bus/cycle boundaries, same transitions; distinguish scheduler artifact. |
| U-18 | BIOS debounce and port B1 bit0/1 regression with serial activity | Power and battery semantics preserved; bit2 separately qualified. |

Use explicit expected values/times derived from the evidence table. Mark cases with unresolved primary requirements as OPEN, not PASS. Experiments may compare candidate behaviors under a diagnostic switch solely to obtain evidence; no unsourced mode becomes default silently.

### 7.4 Virtual cable and physical verification boundaries

A deterministic two-machine cable fixture is preferable before TCP debugging: free of host send and receive fragmentation, wall-clock scheduling, pacing and delay injection. Establish an explicit event-delivery model with independently seeded machine clocks, queue and line transitions; preserve actual guest handshake decisions. Test offsets and ordering deterministically. It is a model validation environment, not a physical cable oracle.

If physical NGP/NGPC hardware, safe instrumentation and appropriate software are available and approved, measure the ambiguous assumptions directly (line polarity, UART interrupt phase as observable by software, baud, CTS behavior, receiver full semantics, port B1 and clock relationships). Define signal access, instruments, time resolution, software identity, observation method, sample count and limitations. Do not claim PHY results without an actual hardware capture. If the hardware or original document is unavailable, document the blocked requirement and ask the owner whether to retain the existing provisional model.

**G3 exit:** no unresolved *claimed-as-verified* UART behavior; document-supported fixtures pass, open behaviors explicitly qualified, virtual cable tests repeat, TCP adapter G2 passes independently, and all affected regression cases show no unauthorized behavior changes. Promoting a provisional register or timing behavior requires owner approval and appropriate evidence.

## 8. Stage 4 — Scheduler and native execution accuracy (G4)

### 8.1 Why this matters

At present `ngpc_run` uses a native basic block if present, or steps the interpreter until the same block boundary if registered blocks are available. `sync_hw` advances hardware from accumulated cycles and reads the current gear when converting that delta. The lifter prepends static cycle charge to generated blocks. This is sufficient to explain why the two paths may agree even when an MMIO access's position within the block is not represented. It does not by itself prove the occurrence or magnitude of a timing fault.

Do not start by converting the entire recompiler into an interpreter. First establish timing contracts and investigate actual failures. A native framework can handle events at well-defined points while preserving native execution.

### 8.2 Execution invariants

**REQ-S-001:** Every guest instruction consumes documented base states plus event-dependent penalties; conditional branches, memory/bus waits, interrupts, DMA and halt timing separately accounted for. Distinguish relative CPU states from absolute elapsed time. A clock-gear write affects time from its documented effective instant forward, not time already elapsed.

**REQ-S-002:** All guest-visible MMIO reads and writes observe hardware at the applicable time, with byte order, width, side effects and latch rules determined by the documented bus/interface. If exact intra-instruction bus phase is not known, mark it as unresolved, specify the current instruction-boundary approximation, and do not claim finer accuracy. A long block may not move a register access earlier or later simply for convenience.

**REQ-S-003:** Scheduler must be monotonic and causally ordered. When events share a timestamp, apply documented priority or mark explicit provisional tie-break. No independent peripheral call should advance another domain twice. Use integer/rational accumulators for fractional clock relationships, with residual phase retained across steps and serialization. Do not truncate accumulated cycles each block. Guard overflow and negative budget handling.

**REQ-S-004:** Interrupt request time, arbitration, mask/IFF comparison, CPU acceptance, stack/vector effects, DMA interception and return timing are distinct. Verify each against documents; a later CPU service event is not the same as peripheral request time. Interrupt must not be indefinitely postponed by a translated block. No claimed cycle accuracy if interrupt opportunities remain coarsely sampled.

**REQ-S-005:** Native code cache/dispatch entries apply only to the correct immutable source identity and eligible address region; mutable/RAM code and dynamic control transfers retain transparent interpreter fallback until a correct invalidation/generation solution is approved. Record fallback count and reasons, not merely lifted block count. Guest writes to flash-backed executable bytes must not cause stale native code execution.

### 8.3 Strategy options (evaluate, do not implement all)

| Option | Idea | Tradeoff |
|---|---|---|
| A — Timing-aware safepoints | Split/terminate blocks at sensitive MMIO, control/clock writes and required IRQ/event boundaries; advance per instruction where necessary. | Least invasive; may increase dispatch cost. Must prove complete boundary coverage. |
| B — Event-budgeted native blocks | Native blocks receive budget or have event guards and emit cumulative progress; synchronize bus accesses and side exits. | More precise and efficient when proven; more emitter/runtime complexity. |
| C — Reference scheduler mode | Independent instruction-granular/event-driven reference path, document-derived fixtures, then compare optimized path. | Strong diagnostic isolation; slower; not a replacement for native production execution. |

Suggested approach: implement C as a diagnostic contract when needed; measure A for sensitive operations; choose B only if precision/performance data warrants it and owner approves. Keep generated code auditable. Do not share the exact same timing implementation between reference and optimized path if it defeats the purpose of independent validation; shared documented constants are acceptable with independent expected vectors.

### 8.4 Timing tests and acceptance

- S-01: known instruction sequence whose accumulated states and observable changes are independently calculable.
- S-02: timer match before, equal to and after a guest MMIO read/write; verify event order, sampled register and IRQ request.
- S-03: gear write between instructions; compare elapsed tick delta for operations before/after write against separate derivation.
- S-04: UART TX request in middle of long native block; check allowed acceptance boundary, IRQ state and event timestamp.
- S-05: same timed program with differing basic block partition and identical inputs; results must not depend on compiler partition (except explicitly compared legacy mode).
- S-06: same advance duration with varying call budgets and partitioning, including instruction overshoot; verify residual phase/time, no duplicate or missed event. Compare at equivalent semantic boundaries, not arbitrary last-call endpoints.
- S-07: HALT, pending NMI/IRQ, timer expiry, DMA activity and Z80 signal interactions; prove deterministic ordering.
- S-08: native helper instructions, indirect jumps, RAM code and flash writes; compare state/cycles and stale-block behavior.
- S-09: video boundary and register-write timing, including a write near TI0/HBlank; use the separate evidence register for unresolved scanline sample phase.
- S-10: long run with noninteger ratios, verify residuals and drift against rational arithmetic; do not infer physical clock value from a self-consistent counter.

Change compiler or optimizer flags only as a deliberate variable; compare generated C, disassembly/trace where relevant and exact code identity. Profile performance after correctness: native block coverage, fallback rate, CPU time, frame pacing and peripheral advancement overhead. Performance must not justify reintroducing unquantified timing errors. Obtain owner decision on performance tolerances rather than inventing a target.

**G4 exit:** independently derived scheduling fixtures pass in reference and native paths; event order invariant to permitted partitioning; known game regressions pass; remaining hardware timing approximations and source applicability documented. If an unresolved physical timing assumption still governs a feature, do not certify its hardware parity.

---

## 9. Stage 5 — Crush Roller forensic investigation (G5)

### 9.1 Known evidence—not a root-cause declaration

- E58: with B1 bit 2 held high, the cartridge repeatedly restarted/polled; changing it to follow peer RTS allowed framed exchange to begin.
- E61: B1 bit 2 fixed zero, but failure remained. The log reports host A and guest B, with framed 0B/0C traffic, W0/W1 payloads and I/A/N-type messages. Observed malformed sequence `0C 00 00 01 41 B1` in place of the expected acknowledgement `0C 00 01 41 B1`; cartridge writes a 00 from PC 0x20869E during an acknowledgement; checksum failure leads to NAK. Handler at 0x208D6E reportedly accumulates the checksum. These are trace-derived observations for the tested image, not a universal link protocol specification.
- E67: after TX IRQ request timing changed, traffic increased markedly (693/1,347 bytes vs 21/68 previously), with repeated acknowledgement and interleaving/duplication still present. Neither console pair reached linked gameplay.
- Host harness problems have previously mimicked a hardware link fault. A successful handshake with different timing cannot certify the model either.

Do not advance both B1 and UART timing simultaneously, substitute a different game, disable checksum rejection, repair the wire packet, force a role, or skip the failed protocol state. The existing title generates its own traffic; the framework must reproduce hardware conditions, not help it win the handshake.

### 9.2 Reproduction protocol

1. Pin cartridge revision/catalogue, BIOS identity, binary/source hashes, flash snapshot, power/reset and deterministic inputs. Preserve E61/E67 failed captures when available. Confirm the saved result corresponds to the exact tested ROM, not a variant.
2. On both consoles record menu state and start-selection times. Use existing pixel-triggered navigation for reliability, retaining raw per-frame buttons and snapshots; do not classify a navigation failure as a cable fault. Confirm independently that both reach the title's intended two-player path.
3. Reproduce with a previously known selection offset and then repeat without changes. Record whether first invalid packet and guest-PC sequence are stable. If not, compare local frame/line origin, pacing, host receive delivery, RTS/CTS history, role arbitration and uninitialized state. Avoid repeatedly changing offsets to hunt a lucky pass.
4. Perform a clean local virtual-cable test after G2/G3 fixtures establish a contract. Compare TCP vs virtual with equivalent input/event conditions. If failure is TCP-only, isolate adapter; if both fail, investigate UART/scheduler/guest assumptions. If outcomes differ solely due to timing, determine exactly which delivery or device event differs; do not infer root cause from outcome alone.
5. Capture an event window beginning before the successful W0/W1 exchange and ending after first malformed packet/NAK; include both console traces, register values, pending UART state, line transitions, guest PCs, and wire queues. Expand only as needed.

### 9.3 Trace ladder: follow the byte across every boundary

For every relevant outgoing byte, compare these observations in order:

| Layer | Exact observation | If first mismatch appears here |
|---|---|---|
| Guest code | SC0BUF instruction PC, opcode, value, intended software state, caller, IRQ entry/exit | Examine instruction semantics/interrupt scheduling, cartridge path, ROM identity; no title patch. |
| UART write | Accepted/overwritten/pending byte, buffer fullness, shifter phase, IO mode | Verify hardware buffer-write rule with primary document and fixture U-06. |
| UART shifter | Actual shift-start and completion value/time, CTS level, TX IRQ request/accept times | Test bit timing, buffer-transfer boundary, CTS gating, IRQ timing and scheduler. |
| Cable adapter enqueue | Logical data/line event, sequence/time, queue depth | Validate no unexpected event generation or omission. |
| Socket send | Requested bytes, accepted byte count, retained offset, failures | G2 framing/backpressure; TCP does not guarantee a discarded application write. |
| Remote socket receive | Ordered raw bytes and partial-read boundaries | Distinguish application stream loss from parser or guest timing. |
| Remote parser | Exact tag/value and logical event sequence | Check truncation, invalid tags, short read and framing. |
| Remote staging | Queue admission, logical order, overflow and phase | Verify queue policy, no silent drop; distinguish staging from receiver register. |
| Remote UART | RX arrival, status, register occupancy, IRQ request/accept | Inspect RX gate/overrun and timing semantics. |
| Remote guest | SC0BUF read value and PC, checksum accumulation, state and NAK | Compare actual read sequence to transmitted sequence and documented device behavior. |

Use paired trace identifiers that survive transport recording, or bytestream indices correlated with logical events, rather than matching host timestamps alone. First divergence is the earliest observation that violates an independently established contract—not simply the first event different from a desired playthrough.

### 9.4 Decision tree for the unexpected 00 / duplicated 0B

```text
Unexpected byte observed by receiving guest
  |
  +-- Was that byte emitted by the peer guest via SC0BUF?
  |      No -> locate insertion in UART/adapter/record-replay/receiver
  |      Yes
  |       |
  |       +-- Was its observed write order correct for the actual guest program?
  |       |     No -> CPU semantics, IRQ acceptance, scheduling, invalid state
  |       |     Yes / uncertain
  |       |
  |       +-- Does the documented hardware accept/reject/overwrite this write
  |       |   given the exact pending buffer and shifter state?
  |       |     Unknown -> document or physical probe; no assumption
  |       |     Known -> compare with modeled state transition
  |       |
  |       +-- Is the shifter's resulting byte sequence and phase correct?
  |             No -> isolated UART or scheduler fixture
  |             Yes -> trace the cable path
  |
  +-- Does TX-completion stream == parsed RX stream?
  |      No -> transport framing, queue, disconnect, RTS or host loss
  |      Yes
  |
  +-- Does parsed RX stream become the correct guest register reads?
  |      No -> staging/arrival, RXE, overrun, IRQ, scheduler
  |      Yes
  |
  +-- Does guest follow its real protocol state and checksum?
         No -> isolate guest execution/state/semantics; authenticate ROM
         Yes -> current trace may be accurate; need physical/comparative
                independent evidence to determine why handshake fails.
```

### 9.5 Hypothesis discipline

| Hypothesis | Discriminating experiment | Predicted evidence if supported | Do not do |
|---|---|---|---|
| TX pending byte replacement | Construct U-06 with exact relative writes and interrupt timing; compare DOC/PHY | Defined full-buffer semantics contradict model transition | Add arbitrary FIFO depth |
| Late/early TX IRQ | Map manual timing figure to shift/stop-bit events, trace request vs acceptance | Request timestamp or CPU-service opportunity differs from requirement | Guess a delay until a title passes |
| CTS/RTS coalescing | Compare raw transitions and delivered history using controlled reference cable and TCP | First missing transition correlates with wrong shifter-start eligibility | Force CTS high universally |
| RX staging overrun or early delivery | Log admission, receive register state and CPU read times; use U-08/10/11 | First receiver-side discrepancy with unchanged wire bytes | Clear OERR or increase queue invisibly |
| Transport parser/loss | Run G2 fixtures and compare byte streams | First mismatch before receiver UART | Repair bad packets or blame game |
| Block-boundary timing | Compare reference timing fixture, interpreter with original boundaries, and independent timing-safe native path | Different access/IRQ event at first divergent block | Treat matching interpreter/native legacy hashes as acquittal |
| Guest code naturally races | Require same behavior on real hardware, or applicable document and precise trace; characterize role offsets | Observed hardware follows same overlapping writes | Patch guest or declare silicon bug unproven |
| Incorrect replay data | Validate tape and compare record vs delivered events including boundaries | Divergence only with missing/quantized event | Call replay exact if data unavailable |
| B1 status semantics | Keep power/battery fixtures, trace actual polling; find authoritative evidence | Wrong status is the earliest causal difference | Repeatedly change bit2 by title |
| Harness timing/log blockage | Compare file-backed and quiet run with pacing/stall instrumentation | Console blocked/late before protocol failure | Classify host stall as hardware defect |

For each experiment use a hypothesis ID, one changed factor, explicit prediction and rejection condition. Record outcome even if negative. If virtual-cable and TCP outcomes differ, that is a useful localization result, not a passing hardware test. If no hypothesis is supported, widen trace around first divergent event and identify the missing observation. Never loop through random changes.

### 9.6 Repair and acceptance

Once a specific violated contract is identified, add the smallest isolated failing regression fixture first where feasible. Patch the authoritative subsystem—transport, UART, scheduling, or harness—not a game branch. Re-run the fixture, negative controls, and original failure conditions with no special compatibility switch. Inspect actual two-console mode, independent input/response evidence and ongoing traffic.

**G5 proposed closure:** correct handshake and linked gameplay for at least the owner's existing 60-second criterion; normal teardown or documented end-of-test boundary; paired input/event replay and updated canonical-state comparison on each console; no unexplained transport losses, framing errors, persistent unintended overruns or protocol error. Run at least three independent cold-start reproductions (proposed repeatability gate) with documented valid role-entry conditions, including representative non-identical player inputs. Rerun all previously passing linked titles before closing a shared subsystem fix. If primary semantics are not known, record compatibility improvement separately from hardware conformance; the owner may decide to hold rather than accept an unproven correction.

## 10. Regression campaign and acceptance gates (G6)

### 10.1 Required test layers

| Layer | Pass condition | Scope / trigger |
|---|---|---|
| Build | Fresh executable and generated blocks attributable to manifest; no unexpected warnings/errors, test exits inspected | Every implementation change |
| CPU | Known answers, state/cycle tests, execution, encoding and ALU checks | Any ISA/translation/runtime change; baseline on other stages |
| Hardware | UART, timers, IRQ/DMA, z80, K2GE, PSG/DAC tests; new isolated fixtures | Affected module plus shared dependencies |
| Transport | Fake socket negative and positive cases, loopback exact sequence | Any transport/harness change |
| Determinism | Canonical state, event and output comparisons under identical tape; first divergence explained | Any core, timing, link or state schema change |
| Cartridge census | All 116 images under identical defined startup conditions; not a claim of whole-game pass | Shared core/hardware/scheduler change before integration |
| Linked gameplay | Each applicable known-good pair independently meets the 60-second gameplay requirement again | Any guest or host link-affecting change |
| Extended compatibility | Next titles tested according to approved order and menu-access policy | After regression baseline restored |
| Physical conformance | DOC/PHY evidence matrix per subsystem | Independently tracked; not inferred from compatibility |

Where the current project tooling cannot run a layer, report BLOCKED with reason and scope. Do not mark SKIPPED as PASS. The latest UART revision has incomplete revalidation; close that gap before expanding the public/current list.

### 10.2 Link run procedure

1. Use the title's actual two-player mode. Confirm each peer's role, player/side selections, synchronized stage or mode, and entry into active gameplay; exclude BIOS/menu idle, character select, and waiting screens.
2. Record per-console wall-clock and emulated ticks/frames at gameplay start/end. Existing criterion is approximately 3,600 gameplay frames at provisional 59.95 Hz for 60 seconds; derive exact threshold from active timing and count interval, not frame timestamps before play. With independent consoles record both durations and use the shorter connected gameplay interval. Do not count paused/idle/disconnected periods as gameplay. Report host elapsed duration as well; a sped-up run's simulated seconds are not automatically 60 wall-clock seconds of sustained connection.
3. Provide distinct player input sequences that influence the peer as expected, when applicable; avoid identical idle inputs that mask desynchronization. Capture observed changes and cross-check game-specific invariants (shared timer, state transition, remote input effects, match result). Equal framebuffer hashes are not universal requirements because perspectives/UI can differ.
4. Capture bidirectional traffic through active play, including final segment; verify no error or disconnect and no unexplained queue loss. A game with sparse/event-driven traffic must be judged by documented protocol, not a universal bytes-per-second target.
5. Retain screenshots at title/selection, gameplay entry, representative intermediate points, end, and teardown where available. Screenshots support—not replace—raw event and state evidence.
6. Record replay of both consoles independently under the canonical digest schema, matching exact event order and comparison boundary. For strict identity compare full canonical state at checkpoints; preserve first-difference dump on failure.
7. Run the owner-approved repeatability matrix. Suggested minimum three cold starts for an integration-critical newly fixed title; do not silently elevate this proposed threshold to previously established historical policy.

Use project's current access rule: a title that does not expose multiplayer from title/main menu is a placeholder for later approved save/progression testing, not a failure. Do not alter save files or inject unlock state without owner permission.

### 10.3 Revalidate in this order

| Order | Title(s) | Purpose |
|---|---|---|
| 1 | Fatal Fury First Contact, Gals' Fighters | E67 post-change controls; restore full-duration proof. |
| 2 | Baseball Stars Color, Bust-A-Move Pocket | Earlier verified non-fighting data exchange; exercise different modes. |
| 3 | Samurai Shodown! 2, MOTM, KOF R-2 | Restore five-fighter matrix including these shared-protocol cases; pair identity under new schema. |
| 4 | Last Blade | Earlier replay and link history; obtain genuine 60-second gameplay proof if not already available. |
| 5 | Crush Roller | Close the targeted failure with G5 criteria, not handshake-only. |
| 6 | Pocket Tennis and remaining listed games/variants | Approved incremental expansion; preserve placeholders. |

The owner can reorder this matrix, especially to prioritize one fault reproduction. Controls must still cover both successful and failing behaviors before interpreting changes. The no-latency-sweep decision remains in force. Delay/jitter/load/loss tolerance is a separate future campaign requiring explicit scope and independently defined acceptance; do not infer broad online reliability from loopback results.

### 10.4 Test status vocabulary

| Status | Meaning |
|---|---|
| PASS | All named gate predicates met on named revision and artifact evidence retained. |
| FAIL | Reproducible violation of a named requirement; record first divergence. |
| REGRESSION | A previous pass under equivalent conditions becomes fail. |
| INCONCLUSIVE | Navigation, harness, evidence, environmental or non-equivalent conditions prevent a conclusion. |
| BLOCKED | Missing required document, hardware, access, authority, fixture or prerequisite. |
| PLACEHOLDER | Deliberately excluded by current title-entry or scope policy. |
| OPEN | Behavior not established; may also be compatibility-successful. |
| HISTORICAL PASS | Verified on prior manifest; hasn't been repeated on current one. |

**Requirement of release-quality claims:** no unresolved failure hidden, no newly introduced regression, all current scope gates supported by artifact IDs, all material hardware assumptions visible. A provisional model is never labeled exact simply because all tested titles work.

## 11. Broader outstanding hardware objectives (after link stabilization)

These are separate work packages. Do not mix unrelated adjustments into the Crush Roller patch.

### P1 — Clock tree, prescaler, timer and Z80 cadence

- Reconcile guide sections 4/7 and F5/F6/F7 using original clock-domain diagrams, component variants and console oscillator evidence. Existing model uses 6.144 MHz scheduler-state rate and 384 kHz prescaler assumption; generic Toshiba datasheet relation reportedly defines one state as 2/fc. Do not conflate `fc` symbol from a datasheet with model's constant.
- Guide F6: at 20.83 microseconds per phiT1, six timer ticks yield ~125 microseconds (8 kHz), and 98 ticks yield ~2.04 milliseconds (~490 Hz). The developer reference's simultaneous ~7,800 IRQ/s claim conflicts with that division; current Faselei! execution observations constrain candidate timings but do not establish hardware crystal or intended timer 3 frequency.
- Test Faselei! Japanese/European builds, timer-2 DAC service, timer-3 Z80 interrupts, relative timing, watchdog count and long-running cadence. Record service time vs peripheral event rate independently.
- Audit gear transitions and all domains affected by actual clock changes. Preserve rational remainder; test drift, phase reset and mode switching. Seek physical measurement or authoritative console evidence.
- Acceptance: independently supported clock relation, correctly applied timing conversions and document-derived timer tests; compatibility controls stay working. Keep conflicts explicitly OPEN if authority is unavailable.

### P2 — K2GE and raster

- F15 sprite-chain placement discrepancy: document text vs observed cartridge layout; verify physical sprites/priority/chain semantics, no arbitrary interpretation.
- F16 window edge convention: current half-open width/height, ambiguous 159/151 wording. Test full screen, zero width/height, clipping and partial windows with documented evidence.
- F17 Character Over: threshold, assertion/clear timing, relationship to scanline sprite overlap and VRAM access remains unknown. Do not invent threshold from maximum seen in ROM logs.
- F18–21 TI0 phase/width, readback 0x8008 range, sampling point for mid-frame register writes and DMA updates: derive timing diagrams and compare controlled before/after-boundary writes. Verify monochrome/color behavior separately.
- F10/F14 priority and offset rules: retain DEVREF/SW/REF distinction; obtain primary or physical evidence. Existing unit checks and screenshots are insufficient for exact graphics parity.
- Acceptance: independently specified pixel/status fixtures with visible bounds, ordering, latch timings and raw expected frame evidence. For unsupported behavior report OPEN, not silently zero forever as presumed architecture.

### P3 — CPU edge cases and native coverage

- F2 CB81 pattern: distinguish byte occurrences, decoded reachable instruction, actual execution and possible silicon issue. Expand documented operand boundary cases; retain coverage of unexercised reachable addresses rather than claiming their behavior.
- Audit exception/illegal opcode, divide-by-zero, flags marked undefined, LDC and RETD against actual applicable manuals and hardware observations. Do not convert undefined into false normative claims.
- Audit interpreter fallback and mutable RAM/flash code. Report reached native blocks, dynamic missing targets, helper calls, interpreter instructions and reasons by title, not only static reachability or native block count.
- Acceptance: correct semantics and declared unsupported/unknown cases; reproducible translation equivalence with exact state scope. No unsafe fallback bypass or forced translation of data.

### P4 — System and persistence

- Pusher Program F9: first establish intended companion/link behavior from game/BIOS evidence, then trace watchdog expiries and power-off. Isolate whether absent peer, invalid hardware timing, expected application behavior or another failure. Do not treat a generic watchdog extension as a fix.
- Neo Turf Masters Beta F8: guide attributes stack corruption to a differing RETD byte and notes suspected dump integrity issue. Keep the existing owner decision; do not modify the ROM. Reopen only with independently verified image identity/evidence.
- Watchdog WDMOD reset timing, ADC/RTC semantics, power/debounce, flash command masks and persistence: derive register and state tables, validate read/write/erase effects with synthetic scratch data; preserve user saves and original ROM images. Existing reference guide statements differ in age; inspect actual implementation before assigning outstanding status.
- Acceptance: independently justified reset/state and persistence semantics, reproducible boot/behavior, lossless save handling where supported; no modification of original assets.

### P5 — Audio

- Audit primary SN/Toshiba/component documentation and actual NGPC sound topology against F22. Distinguish generic SN76489AN from actual T6W28 integration and console stereo wiring. Confirm tone/noise dividers, attenuation, LFSR, latch semantics, DAC centering, Z80 cadence and output resampling.
- Use document-derived register fixtures and audio sample/period checks, capture waveform spectra and clipping/DC metrics; compare output at controlled time bases. Listening is valuable but not a substitute for timing or waveform evidence; numerical similarity to an emulator alone is not conformance.
- Keep host mixing/filtering presentation choices separate from guest sound generator state and reports.
- Acceptance: known-answer tone/noise/DAC and scheduling fixtures; clearly marked uncertain analog/rendering assumptions.

## 12. General troubleshooting protocol (mandatory for authorized implementation)

### 12.1 Investigation loop

1. **State the broken requirement** precisely, plus expected and actual observation. If no requirement exists yet, open a documentation task; do not assert a hardware bug.
2. **Pin the run:** manifest, binary hash, game revision, mode, environment, configuration, input tape, peer state and output files.
3. **Reproduce** the unchanged case first. If nondeterministic, quantify run outcomes and compare first divergence, not final screen alone.
4. **Classify** into ISA/translation, scheduler, peripheral, transport, harness, ROM/data integrity, or unknown. Multiple suspected layers remain hypotheses until isolated.
5. **Find first divergence** using coarse checkpoints, then binary-search frame/tick region and narrow trace; compare actual events and causal transitions.
6. **Reduce** into the smallest independent fixture using real requirement and input constraints. Preserve original gameplay reproduction too.
7. **Form hypothesis and prediction.** Specify evidence that would reject it. Change one coherent subsystem/variable.
8. **Read source authority.** Check exact device/page diagram and conflicts before modeling hardware; for generic host software, verify its contract.
9. **Implement** smallest coherent correction with a named regression. Prefer direct, reviewable semantics over new layers of workaround.
10. **Rebuild and inspect actual exit/results.** Do not claim success because compilation started or file changed. Use fresh binary identity.
11. **Run isolated test, negative controls and integration reproduction.** Check native code remains native and no fallback/statistics distort the result.
12. **Compare all affected controls.** Preserve evidence of failures, revert/rework if regression cannot be justified through owner-approved change.
13. **Record** findings, source references, changes, tests, open uncertainty and next investigation. Do not rewrite a previous failed hypothesis as if it had never existed.
14. **Repeat** while within the authorized task and available evidence until gates pass or a genuine blocker emerges. Report bounded progress and concrete next action, not an endless repository patrol.

### 12.2 Diagnostic triage matrix

| Symptom | First checks | Discriminating test | Escalation |
|---|---|---|---|
| Both terminate with LINK ERROR | Confirm actual two-player mode; trace stdout/file blockage, connection state, raw stream | Quiet/file-backed reproduction with exact event traces | Adapter and UART if no host stall |
| One peer never moves past menu | Navigation script and role cues; start timing; connection flags | Input tape + snapshots; native & interpreter same inputs | BIOS/guest state if navigation valid |
| Raw stream missing one byte or tag/value desync | Nonblocking send progress, queue depth and incomplete write/recv | Fake socket returns 1/WOULDBLOCK/1 | G2, independent of game code |
| Unexpected checksum reject | Guest write vs shifter vs parser vs receiver read | Byte trace ladder in §9 | Earliest violating layer |
| Works only with stagger | Actual role arbitration and readiness, CTS/RTS edges | Deterministic offsets, compare where state differs | Game protocol timing vs model; no forced role |
| Data flowing but both fight CPU | Opponent selection and gameplay-specific remote input response | Independently differing input, verify game state and traffic in match | Inconclusive until true peer play proven |
| Replay passes but different live results | Tape quantization and missing cable/host events, partial digest | Canonical fieldwise state and delivery comparison | V01/V02; no claim of full identity |
| Same interrupt trace but timing differs | Request versus acceptance, scheduler boundary, gear | Independent reference scheduler fixture | G4; not CPU opcode guessing |
| Audio sounds wrong after timer fix | Timer cadence, Z80 interrupt service and PSG writes | Document-derived tone/cadence and waveform tests | P1/P5 |
| Renderer glitch after timing change | MMIO write phase, scanline sampling, HBlank/TI0 | Boundary fixture before and after event | P2 |
| New watchdog expiries | IRQ storm, timer config, PC at handler, event cadence | Trace request/accept/return under documented timers | P1/P4; don't relax watchdog arbitrarily |
| Test reports PASS despite missing input/trace | Manifest, file sizes, schema validity, expected sample counts | Deliberately truncate tape and require failure | Harness defect |
| Longer build, no game progress | Build output, stale executable, native block registration and dispatch/fallback stats | Hash freshly built binary; inspect actual run result | Fix build provenance before debugging hardware |
| Performance drops after precision fix | Native block/safepoint counts, host pacing, logging overhead | Profile instrumented vs uninstrumented same tape | Optimize proven-hot regions without compromising semantics |

### 12.3 Experiment record template

```yaml
id: RP-EXP-###
status: OPEN
requirement_ids: []
baseline_manifest: ""
candidate_manifest: ""
affected_titles: []
evidence_source_ids: []
hypothesis: ""
expected_observation: ""
reject_if: ""
single_changed_factor: ""
control_run_ids: []
stimulus_and_environment: ""
execution_mode: ""
trace_schema_and_scope: ""
first_divergence:
  console: ""
  tick: null
  frame: null
  scanline: null
  pc: ""
  event: ""
  expected: ""
  actual: ""
result: ""
artifacts:
  raw_logs: []
  canonical_state: []
  screenshots: []
  build_and_test_output: []
limitations: []
regression_status: []
owner_decision_required: false
next_action: ""
```

### 12.4 Per-run manifest minimum

```text
run_id / baseline_id / source and generated-source hashes
compiler and flags / build output identity / unit test configuration
BIOS hash / cartridge hash, catalogue, revision / flash initial state hash
execution mode / block and helper registration / scheduling version
hardware evidence/model revision and clock assumptions
canonical-state schema / trace schema / event delivery granularity
adapter revision / peer revision / connection settings
input tape / start and role timing / reset and RTC seed
pacing / host adapter fault configuration / logging configuration
total execution and verified gameplay interval, on both peers
raw and parsed TX/RX stream IDs / terminal state / error counters
digest and snapshot comparisons / output artifacts / exit code
named requirements and statuses / exclusions / open uncertainty
```

Suggested storage under an owner-approved project location: versioned requirement/evidence ledger, run manifests, raw traces, summarized analysis and test fixtures. Use unique run IDs and immutable raw evidence. Do not use this proposal to create folders or alter the project without authorization. Generated artefacts need not be committed into source control if an immutable manifest and approved archival location exist.

## 13. Implementation sequencing and change control

| Phase | Deliverable | Dependency | Owner checkpoint |
|---|---|---|---|
| G0 | Reproducible baseline and test scope | None | Agree baseline, confirm writable scope |
| G1 | Exact observability and replay contract | G0 | Approve state exclusions and comparison policy |
| G2 | Transport integrity, explicit loss/error/backpressure | G0–G1 | Approve protocol-preserving adapter contract |
| G3 | Documentation-backed UART transitions and fixtures | G0–G2; DOC review may start earlier | Resolve or retain explicit provisional semantics |
| G4 | Timing-aware execution contract and fixes | G1; affected G3 requirements | Approve native strategy and performance tradeoff |
| G5 | Crush Roller first-divergence diagnosis and evidence-based repair | G1–G4 as relevant; reproduction early | Review root cause before default behavior changes |
| G6 | Fresh 60-second linked matrix and compatibility reporting | Passing affected gates | Approve current claims and expand next titles |
| Backlog | Clock, K2GE, CPU edge cases, system and audio | Separate ordered scopes | Owner prioritizes |

These are dependency gates, not a rigid calendar. A deterministic adapter bug may be diagnosed before full hardware conformance; a scheduler fixture may be necessary to verify a UART hypothesis; such dependencies should drive ordering. Never postpone a safety/correctness issue just because stage numbering suggests otherwise. Conversely, do not expand into unrelated hardware work if a contained defect can be resolved with established evidence.

### 13.1 Definition of done for a change

- Exact requirement and applicable authority traceable.
- Baseline and changed manifest retained; source edits scoped and reviewed.
- Independently derived fixture fails before and passes after where feasible; when not feasible document why.
- Negative tests ensure the fix doesn't simply suppress symptoms.
- Actual requested behavior demonstrated, not just compilation or progress status.
- Relevant prior gates and regression cases passed on current revision; any incomplete evidence explicitly listed.
- Native execution remains valid; performance/fallback changes measured and explained.
- New state fields captured; logs reproducible; docs updated without erasing historical context.
- No unsupported claim of hardware parity, no silent approximation, no loss of original data.
- Owner receives evidence and decides whether change becomes accepted project baseline.

### 13.2 Stop/hold conditions

Hold implementation and request direction when: authoritative evidence is missing and alternatives would materially change emulated behavior; project ownership/scope is unclear; a required physical experiment is unavailable or not authorized; the only candidate fix requires a game-specific workaround, protocol-breaking change, source donor or large architectural replacement; regression contradicts accepted behavior and cannot be explained; or a destructive operation would be necessary. Clearly separate a blocker from an intermediate milestone. A failed test alone is **not** a valid reason to cease an authorized investigation.

### 13.3 First recommended work package for owner approval

**RP-WP01: Baseline and verification hardening (G0/G1), with transport fault reproduction (G2).**

- Freeze Entry 67 source and builds; locate current executable identities and prior raw evidence.
- Establish canonical machine-state inventory and explicit trace schema.
- Reproduce and test the ignored nonblocking-send result and silent staging overflow using isolated fixtures.
- Preserve working wire format and current guest behavior until independent tests and evidence permit changes.
- Baseline both current successful fighting-game controls and Crush Roller failure.
- Return concrete, reviewable results with source references and first divergences. Choose the next authorized repair from evidence.

This is the lowest-risk starting point because it improves diagnostic trust, addresses a confirmed implementation defect without relying on an ambiguous console register, and avoids disturbing the current guest model before its hardware requirements have been established.

---

## 14. Closing statement

RecoPocket's standard is **hardware understanding first, implementation second, evidence continuously**. The interpreter is a verification instrument and execution fallback, not an oracle. Native equivalence establishes translation consistency only to the degree measured. A successful link session is real progress, not permission to declare every part of the underlying model accurate.

The engineering objective is a framework capable of explaining *why* it works, identifying precisely where it fails, and demonstrating that a correction improves the system rather than merely pleasing one cartridge.

This plan was prepared following a read-only source inspection. No code, project documents, ROMs, tests, build outputs or running processes were modified. Original manufacturer manuals still require full page-level inspection; all hardware conclusions currently classified as reported, inferred, provisional or open remain so.
