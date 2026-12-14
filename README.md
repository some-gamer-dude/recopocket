# RecoPocket

RecoPocket is a recompilation framework for the Neo Geo Pocket Color that is backed by extensive
research, hard documentation, and a high quality project standard. The project does not use an
emulator as a black box oracle, but rather documentation and hardware schematics as infrastructure.

RecoPocket re-implements the TLCS-900/H CPU and the NGPC system layer (interrupt controller, timers,
micro DMA, watchdog, RTC, A/D, video timing, K2GE graphics, T6W28/PSG sound and the Z80 sound CPU) from
their documentation, and recompiles cartridge software to native code through a static lifter.

**Project ownership and authorship:** the project was conceived, directed and is owned by
Christian Kincaid. Agent assistance does not confer project authorship or decision authority.

---

## Scope

| Area | State |
|---|---|
| TLCS-900/H core, decoder, disassembler, interpreter | Implemented; 145 known-answer vectors, 80 state-count checks, 11 871 execution checks |
| Static lifter and native block emitter | Implemented; produces one C function per basic block |
| System layer (IRQ, timers, DMA, watchdog, RTC, A/D, video, K2GE, PSG, Z80) | Implemented; model behaviour covered by the hardware test suite |
| Native player (Windows, Win32 + waveOut) | Implemented; recompiled cartridges run |
| Link transport (TCP cable between two instances) | Hardened in RP-WP02; 18/18 transport fixtures pass; ordered streams verified bidirectionally under real socket backpressure |
| Hardware conformance | **Not established.** See "Known limitations". |

---

## Requirements

* Windows (the player, harness and build scripts were developed and verified on Windows x64).
* **clang** with the GNU MinGW driver (`clang --version` -> 22.1.8, `x86_64-w64-windows-gnu`).
  MSVC is **not** supported: the sources use GCC/Clang extensions such as `__attribute__((weak))`
  that the MSVC C compiler rejects. The `CMakeLists.txt` therefore only builds with GCC/Clang.
* **Python 3.8+** for the build and analysis scripts.
* **Ninja** and **CMake 3.20+** are optional; they provide an alternative test build path.
* Your own **BIOS image** and **cartridge images** (see "User-supplied inputs"). None are included.

---

## User-supplied inputs

No game content is stored in this repository. Place your own images where the scripts expect them:

```
roms/BIOS/[BIOS] SNK Neo Geo Pocket (Japan, Europe) (En,Ja).ngp
roms/Neo Geo Pocket Color/<cartridge>.ngc
```


---

## Build

All build outputs land in `build/`, which is not tracked by Git. `tools/build_all.py` reproduces every
artefact from tracked source:

```bash
# 1. the standalone recompiler (lifter + emitter)
python tools/build_all.py recompiler          # -> build/recomp.exe

# 2. the BIOS native blocks, from your own BIOS image
python tools/build_all.py bios                 # -> build/gen_bios/*.c

# 3. the unit-test binaries
python tools/build_all.py tests                # -> build/tests/*.exe

# 4. the link-transport fixtures and the link harness
python tools/build_all.py transport            # -> build/transport/*.exe

# 5. a native player for one of your cartridges
python tools/build_all.py player "Last Blade"  # -> build/player/<cartridge>.exe
```

Steps 1 and 2 are required before step 5. Step 2 regenerates the BIOS blocks; step 5 regenerates the
cartridge's own blocks.

**Alternative test build (CMake + Ninja + GCC):**

```bash
cmake -G Ninja -S . -B build/cm -DCMAKE_C_COMPILER=gcc -DCMAKE_C_FLAGS="-w -Isrc/core -Isrc/hw -Isrc/rt"
cmake --build build/cm -j 2
cd build/cm && ctest
```

The default CMake generator (MSVC) does not build this project; use Ninja with GCC or Clang.

### Regenerating the BIOS blocks

The BIOS is lifted from the interrupt-vector region and seeded from the vector table:

```bash
build/recomp.exe -o build/gen_bios -t bios -bios <bios image> -region FF0000-1000000 -vectors
```

This reproduces the committed baseline byte for byte on the verified toolchain.

---

## Running the native player

```bash
build/player/<cartridge>.exe "roms/BIOS/<bios>.ngp" "roms/Neo Geo Pocket Color/<cartridge>.ngc"
```

Options: `--scale N`, `--frames N` (headless smoke run), `--interp` (interpreter instead of native
blocks), `--hz N`, `--run-seconds N`, `--link-listen PORT` / `--link-connect HOST:PORT`,
`--buttons <script>` (replay a button script from a file), `--flash-selftest` (test aid for the
save path).

Keys: arrows = D-pad, `Z` = A, `X` = B, `Enter` = Option, `P` = power button (auto-pressed at
start), `Esc` = quit, `F5` = reset, `F11` = fullscreen, `[` / `]` = volume.

The player writes a `.sav` next to the cartridge image on exit, but only if the cartridge's flash

---

## Running the tests

```bash
# unit tests (each prints a count; all must report 0 failures)
cd build/tests
./kat.exe ./cyc.exe ./alu_xcheck.exe ./alu_xcheck2.exe ./exec2.exe ./hw_test.exe ./k2ge_test.exe ./z80_test.exe ./psg_test.exe
```

| Test | Established result |
|---|---|
| `kat` | 145/145 known-answer checks |
| `cyc` | 80/80 state counts |
| `alu_xcheck` | 4 500 000 checks, 0 mismatches |
| `alu_xcheck2` | 7 400 764 checks, 0 mismatches |
| `exec2` | 11 871/11 871 execution checks |
| `hw_test` | **227 checks, 0 failures** (system layer, including the serial channel) |
| `k2ge_test` | 41 checks, 0 failures |
| `z80_test` | 73 checks, 0 failures |
| `psg_test` | 24 checks, 0 failures |

`ctest` runs the nine registered tests and must report 9/9.

**Link-transport tests** (plan Stage 2 / RP-WP02):

```bash
python tools/build_all.py transport
powershell -NoProfile -ExecutionPolicy Bypass -File tests/transport/run_parity.ps1
```

17 fixtures (18 cases) must report `18 passed, 0 failed`. The fixtures live in `tests/transport/`;
each runs in its own process because the adapter reads its test-aid environment once.

Two stress fixtures accompany them:

* `stream_stress.exe` — 10 000 messages through a fake socket, comparing the **ordered wire stream**
  byte for byte.
* `stream_bidir.exe` — two independent processes over real TCP, each submitting 10 000 messages
  simultaneously; `tests/transport/compare_bidir.py` compares the per-category streams **and the
  complete multiplexed stream** in both directions.

---

## Link transport status

The host transport was hardened under work package RP-WP02. Verified properties:

* Outgoing messages stay owned by the adapter until every byte is accepted; partial writes retain the
  exact offset, `WSAEWOULDBLOCK` retains the message, and no later message overtakes an incomplete one.
* One bounded FIFO carries scheduled and unscheduled messages; capacity exhaustion is counted and
  reported, never silently flushed early.
* Fatal socket errors and peer disconnects produce explicit connection-state transitions.
* A peer's FIN is treated as a **half-close**: the adapter stops reading but keeps the connection
  usable for writing. Sessions end with an orderly drain-and-half-close so no bytes are discarded.
* Incoming frames are validated before dispatch; an unknown tag or an invalid `/RTS` level is a
  reported protocol error that cannot alter guest-visible state.
* `/RTS` transitions are preserved in order in `edge` mode. The edge buffer is bounded: when it is
  exhausted the loss is counted, the **session fails explicitly** with

---

## Known limitations

* **Hardware conformance is not established.** The UART timing reading (INTTX0 requested immediately
  before the stop bit) is *reported* from the TMP95C265 datasheet but has not been verified against a
  page image. The clock-tree/prescaler question (F5/F6) remains **OPEN**: the developer reference
  contradicts itself about the timer-3 rate. Port `0xB1` bit 2 is an **inference**, not a documented
  flag. See `RecoPocket_Architectural_Hardening_Plan.md` sections 1.3 and 11.
* **No claim of complete library compatibility.** The 116-image census reaches cartridge code; it is
  not a whole-game or commercial-compatibility claim.
* **No claim of 60-second linked gameplay acceptance.** The harness does not yet distinguish gameplay
  frames from total frames, so the plan's ~3 600 *gameplay*-frame criterion has not been measured
  independently.
* Two titles (`Match of the Millennium`, `King of Fighters R-2`) have historically linked, but their
  navigation scripts are not stored in the repository, so those runs are **INCONCLUSIVE** rather than
  passes.
* `Crush Roller` does not complete its handshake; the cause is **OPEN** and is not a transport
  finding.
* The transport is verified on loopback TCP only. No physical-cable timing measurement exists.
* The guest staging queue is 256 bytes; under heavy backpressure the **guest** declines bytes. That is
  a guest-side limit and is reported separately from transport loss.
* The `/RTS` edge buffer holds 64 transitions; exhaustion is explicit, not silent, but a real
  session with more than 64 pending transitions will fail.

---

## Documentation

| Document | Contents |
|---|---|
| `RecoPocket_Architectural_Hardening_Plan.md` | The governing plan: baseline, findings register, stage gates G0-G6, hardware work packages |
| `logs/progress.md` | The development history, Entry 1 to 67. Historical entries are preserved as written, including superseded findings |
| `docs/engineering/RecoPocket_Reference_Guide.md` | Architecture reference: memory map, CPU core, lifter, timers, video, audio, findings register F1-F22 |
| `docs/engineering/IMPLEMENTATION_PREPARATION_REPORT.md` | Baseline freeze and transport audit that preceded RP-WP02 |
| `docs/engineering/RP_WP02_COMPLETION_REPORT.md` | The RP-WP02 transport hardening implementation |
| `docs/engineering/RP_WP02_ACCEPTANCE_CORRECTIONS.md` | The acceptance corrections, including the 232-byte reconciliation and the bidirectional stress evidence |
| `docs/engineering/REPOSITORY_INITIALIZATION_REPORT.md` | How this baseline was established and verified |
| `docs/validation/` | Recorded manifests and fixture results (baseline, preflight, parity, stress) |

Third-party reference material (manufacturer datasheets, the community developer reference, the NGPC
Dev Wiki capture) is **not** tracked here; see "User-supplied inputs" and the plan's section 13.

---

## License

See `LICENSE`. It was authored by the project owner before this repository was initialised; it has
not been altered here.

  `LINK_FAULT_LINE_HISTORY`, and no message outside the two legal `/RTS` levels is ever transmitted.
  The legacy coalesced mode remains the default.

The wire protocol is unchanged: two bytes per message, tag 0 = data byte, tag 1 = `/RTS` level.

actually changed.

The scripts glob those two directories and match cartridges by name.
