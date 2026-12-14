# RecoPocket
<img width="2172" height="724" alt="BANNER" src="https://github.com/user-attachments/assets/d466d96b-acbb-4ba4-b71a-8b7b5d97ab3c" />

RecoPocket is a static recompilation framework for the Neo Geo Pocket Color.

The framework re-implements the TLCS-900/H CPU and the NGPC system layer (interrupt controller, timers,
micro DMA, watchdog, RTC, A/D, video timing, K2GE graphics, T6W28/PSG sound and the Z80 sound CPU) from
their documentation, and recompiles cartridge software to native code through a static lifter.

**Current release:** v0.1.0 — initial public release. The release notes and the quick-start
guide ship inside the release archives; the build-and-launch procedure they describe is the
one in "Build" and "Running the native player" below.

---

## Scope

| Area | State |
|---|---|
| TLCS-900/H core, decoder, disassembler, interpreter | Implemented; 145 known-answer vectors, 80 state-count checks, 11 871 execution checks |
| Static lifter and native block emitter | Implemented; produces one C function per basic block |
| System layer (IRQ, timers, DMA, watchdog, RTC, A/D, video, K2GE, PSG, Z80) | Implemented; model behaviour covered by the hardware test suite |
| Native player (Windows, Win32 + waveOut) | Implemented; recompiled cartridges run; a cartridge-specific player runs by double-clicking it, with the BIOS and cartridge image beside it |
| Keyboard, XInput and DirectInput input | Implemented; all sources resolve to one guest button mask; the backends are mutually exclusive |
| Menu, video presentation, audio controls, persistent configuration | Implemented; see "Using the player" |
| Cartridge save persistence | Implemented; the save is bound to its cartridge and replaced atomically |
| Link transport (TCP cable between two instances) | Hardened in RP-WP02; 18/18 transport fixtures pass; ordered streams verified bidirectionally under real socket backpressure |
| Link cable electrical and protocol facts | Inherited from published physical capture; see "Link cable evidence" |
| Hardware conformance of the RecoPocket model itself | **Not established.** See "Known limitations". |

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

No game content is stored in this repository. The **build** scripts expect your own images
here:

```
roms/BIOS/[BIOS] SNK Neo Geo Pocket (Japan, Europe) (En,Ja).ngp
roms/Neo Geo Pocket Color/<cartridge>.ngc
```

The scripts glob those two directories and match cartridges by name.

The **player** has no such requirement. It does not care about this layout, or about any
layout: once it has been built, put the player executable, the BIOS image and the cartridge
image in one folder, under any names you like, and double-click the executable.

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

### From source to a playable game

The complete path, for one cartridge:

```bash
python tools/build_all.py recompiler                 # build the lifter
python tools/build_all.py bios                        # lift your BIOS to native code
python tools/build_all.py cart "Last Blade"           # lift your cartridge to native code
python tools/build_all.py player "Last Blade"         # link it into a player
```

The last step produces `build/player/<cartridge>.exe`. **Copy that executable, your BIOS image
and your cartridge image into one folder and double-click the executable.** That is the
whole workflow: the player finds the two images beside itself and starts the game.

To play a different cartridge, repeat steps 4 and 5 for it. Each cartridge needs its own
player executable.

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

A recompiled player is **cartridge-specific**: it contains the native code for one cartridge,
so it is built once per cartridge. Once built, it is a self-contained player.

### The normal way: double-click it

Put these three files in the same folder:

| File | What it is |
|---|---|
| `<cartridge>.exe` | the player you built for this cartridge |
| your BIOS image (`.ngp`) | the console firmware |
| your cartridge image (`.ngc`) | the game |

Then **double-click the player**. With no arguments it looks for the `.ngp` and the `.ngc`
**in the folder it is sitting in** and boots with them. Nothing else is required — no
shortcut, no command line, no particular folder layout.

The file names do not matter. The player identifies the images by their extension and reads
their contents; the BIOS file may be called anything at all. The only thing that matters is
that the BIOS is a real BIOS image and the cartridge is the game the player was built for.

The save file is written **next to the cartridge image**, so keep the three files together
and the save stays with them.

### The command line

The BIOS and cartridge may also be given explicitly, in any order relative to the options:

```bash
build/player/<cartridge>.exe "roms/BIOS/<bios>.ngp" "roms/Neo Geo Pocket Color/<cartridge>.ngc"
```

Options may appear before, between or after the file arguments; the order does not matter:

```bash
build/player/<cartridge>.exe --frames 300 "roms/BIOS/<bios>.ngp" "roms/Neo Geo Pocket Color/<cartridge>.ngc"
```

Options: `--scale N`, `--frames N` (headless smoke run), `--interp` (interpreter instead of native
blocks), `--hz N`, `--run-seconds N`, `--link-listen PORT` / `--link-connect HOST:PORT`,
`--buttons <script>` (replay a button script from a file), `--flash-selftest` (test aid for the
save path).

Keys: arrows = D-pad, `Z` = A, `X` = B, `Enter` = Option, `P` = power button (auto-pressed at
start), `Esc` = quit, `F5` = reset, `F11` = fullscreen, `[` / `]` = volume.

The player writes a `.sav` next to the cartridge image on exit, but only if the cartridge's flash
actually changed.

**Frame pacing.** The host paces the guest at the guest's *own* frame rate,
`FC_HZ / (LINE_FC * LINES_TOTAL)` = 59.95023662 Hz, not a flat 60 Hz. The guest produces
exactly 48 000 audio frames per second, one frame per 128 fc ticks, so pacing any faster
makes the guest generate audio faster than the sound device consumes it. The surplus
accumulates in the PSG ring until the host has to discard a burst of samples, which is
audible as a periodic hitch. `--hz N` overrides the rate for experiments; the default is
the guest's own rate.

---

## Using the player

Double-click the player in the folder holding the BIOS and the cartridge, or launch it from
a shell:

```bash
build/player/<cartridge>.exe "roms/BIOS/<bios>.ngp" "roms/Neo Geo Pocket Color/<cartridge>.ngc"
```

Everything else has a sensible default. On the first run the player creates a configuration file
and you do not need to touch it.

### The menu bar

| Menu | What it offers |
|---|---|
| **File** | Exit |
| **Video** | Window scale (1×–6×), Fullscreen (F11), Integer scaling, Aspect-ratio preservation |
| **Audio** | Volume (0–100 %), Mute |
| **Input** | Controller backend (Automatic / XInput / DirectInput / Keyboard only), Configure controls, Restore default mappings |
| **Link** | Host session, Join session, Disconnect — the connection state is shown in the title bar |
| **Help** | Controls, Version and build information, About |

The window title always shows the current link state: `idle`, `connected`,
`connected (backpressured)`, `closed` or `failed`.

### Controls

| Input | Action |
|---|---|
| Arrow keys | D-pad |
| `Z` | A button |
| `X` | B button |
| `Enter` | Option |
| `P` | Power button (held automatically for the first 40 frames) |
| `F5` | Reset the console |
| `F11` | Fullscreen |
| `[` / `]` | Volume down / up |
| `Esc` | Quit |

**Controllers.** XInput and DirectInput pads are detected automatically. The D-pad or the left
analog stick moves the D-pad; `A` maps to the A button, `B` to the B button, and `START` to Option.
The keyboard always works, whether or not a controller is present.

To avoid a controller driving the guest twice when it is exposed through both interfaces, the
backends are **mutually exclusive** rather than combined: *Automatic* prefers XInput, then
DirectInput, then the keyboard. Choosing a backend explicitly disables the others.

### Configuration

The player reads and writes:

```
%APPDATA%\RecoPocket\recopocket.cfg
```

It is a plain `key = value` file. The player creates it on exit, and reads it on the next launch.
**Delete the file to restore factory defaults.** Malformed entries are reported and skipped; the
affected setting keeps its default, and the rest of the file is still applied.

| Key | Meaning |
|---|---|
| `scale_mode` | `0` = integer scaling, `1` = aspect-ratio preservation |
| `scale` | integer scale factor, 1–16 |
| `fullscreen` | 0 or 1 |
| `window_width`, `window_height` | saved window size; `0` = use the default |
| `volume` | 0–100 |
| `muted` | 0 or 1 |
| `input_backend` | `auto`, `xinput`, `directinput` or `keyboard` |
| `deadzone` | analog deadzone, 0–100 % |
| `input_device` | device index, `-1` = the first available |
| `key_up`, `key_down`, `key_left`, `key_right`, `key_a`, `key_b`, `key_option` | keyboard bindings, as a virtual-key code |
| `pad_up`, `pad_down`, … | controller bindings, as a button index |
| `link_host`, `link_port` | address and port used by the link menu |

A binding may carry an explicit source, for example `key_a = kbd:90` or `pad_up = dinput:0`.
The XInput binding index is the button bit position (`A`=12, `B`=13, `X`=14, `START`=7, D-pad=0–3);
the DirectInput binding index is the 0-based button offset.

### Save data

A cartridge's save is written next to the cartridge image:

```
<rom path>.sav
```

Because the save belongs to the cartridge image and not to the player, it follows the image
wherever you put it. If you keep the player, the BIOS and the cartridge in one folder, the
save stays with them and is found on the next launch.

The ROM image itself is **never** modified. The save file carries a small header identifying the
cartridge it belongs to (its size and SHA-256), so a save from a different cartridge is refused
rather than applied. The file is written to a temporary file and then renamed over the live save,
so a failed or interrupted write leaves the previous valid save intact.

Two instances playing the same cartridge take **separate save slots** (`<rom>.sav`, `<rom>.sav.2`, …)
so that they cannot overwrite one another's progress. Use `--save-slot N` to choose a slot
explicitly.

Saves written by earlier versions of the player (a bare copy of the cartridge image) are still
accepted, and are rewritten in the current format the next time the player saves.

### Link play

Use **Link ▸ Host session** on one instance and **Link ▸ Join session** on the other. The address
and port come from `link_host` and `link_port` in the configuration file. The title bar shows the
live connection state.

Two instances of the player can be started the same way as one: double-click each copy, or
run each with its own `--link-listen` / `--link-connect` argument:

```bash
build/player/<cartridge>.exe --link-listen 4444
build/player/<cartridge>.exe --link-connect 127.0.0.1:4444
```

Both forms are equivalent. With the link options alone, the player still finds its BIOS and
cartridge image beside its own executable, so each instance needs its own folder holding the
player, the BIOS and the cartridge.

The test aids `LINK_DELAY_MS`, `LINK_JITTER_MS`, `LINK_DROP_N`, `LINK_RTS` and `LINK_TRACE` are
unchanged.

**A successful connection does not establish successful linked gameplay.** Link *availability* is
not link *compatibility*; see the "Known limitations" section below.

### Diagnostics

Problems are reported with a short message, and the technical detail is written to:

```
%APPDATA%\RecoPocket\player.log
```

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
| `host_tests` | **119 checks, 0 failures** (configuration, save persistence, input mapping) |
| `audio_pacing_test` | 10/10 checks (host paces the guest at the guest's own frame rate) |

`ctest` runs the eleven registered tests and must report 11/11.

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
  `LINK_FAULT_LINE_HISTORY`, and no message outside the two legal `/RTS` levels is ever transmitted.
  The legacy coalesced mode remains the default.

The wire protocol is unchanged: two bytes per message, tag 0 = data byte, tag 1 = `/RTS` level.

---

## Link cable evidence

The link cable's electrical and protocol facts are **not** derived from this project's own model.
They are inherited from the published reverse-engineering work of **Caio Luders**
(<https://github.com/caioluders/ngp-link>, <https://lude.rs/ngp-link>), which the project credits as
its *network/serial link engineering framework* and whose documentation was audited line by line
against this framework in the development log (Entry 51) and in
`docs/engineering/RecoPocket_Reference_Guide.md`.

That upstream work established the cable by **three independent methods that agree**: static
disassembly of the cartridge link state machine, dynamic execution of the real ROM, and a
**physical logic-analyser capture of two real consoles**.

Facts this project takes from that physical capture (evidence grade **PHY**):

| Fact | Value |
|---|---|
| Line format | 19200 8N1, 8 data bits, no parity, 1 stop bit, LSB-first, idle-high, non-inverted, 3.3 V CMOS |
| Wiring | passive 5-contact null-modem crossover; `GND` straight through the centre pin (3); `TXD0`↔`RXD0` (1↔2); `/RTS0`↔`/CTS0` (4↔5) |
| Gameplay cadence | 33.39 ms per input exchange (~30 Hz), measured wall-clock |
| Role arbitration | whichever endpoint gets `FC` onto the wire first becomes P1 (requester); the peer answers `FD` and becomes P2 (responder) |
| Controller bitmap | `01` Up, `02` Down, `04` Left, `08` Right, `10` A, `20` B, `40` Option |

The model's byte time agrees with the measured line: `BR0CR` = 5 gives 3 200 modelled ticks =
520.8 µs at the provisional 6.144 MHz clock, i.e. nominally 19200 8N1. Note this is a **model
consistency check**, not independent verification of the oscillator frequency or of the raw baud
divisors; the project grades it as such.

Facts this project takes from upstream's **emulator-measured** behaviour (not physical capture):

| Behaviour | Value |
|---|---|
| One-way delay → cadence | 0 ms → ~30 Hz; 17 ms → 20 Hz; 33 ms → 12 Hz; 50 ms → 8.6 Hz; 100 ms → 4.6 Hz; 150 ms → 3.2 Hz |
| Disconnect threshold | ~300 ms one-way (~600 ms RTT); the link degrades to slow motion, never desyncs |

**What was *not* physically captured upstream**, and therefore remains open here: a clean
`/RTS`(0xB2) + `/CTS` capture on the flow-control lines, and the mapping of the documented tick
constants (15/30/60/150) onto wall-clock time. RecoPocket's own `/RTS` handling is also a known
deviation from the upstream model — see "Known limitations".

---

## Known limitations

* **Hardware conformance of the RecoPocket model is not established.** The UART timing reading
  (INTTX0 requested immediately before the stop bit) is *reported* from the TMP95C265 datasheet but has
  not been verified against a page image. The clock-tree/prescaler question (F5/F6) remains **OPEN**:
  the developer reference contradicts itself about the timer-3 rate. Port `0xB1` bit 2 is an
  **inference**, not a documented flag. See `RecoPocket_Architectural_Hardening_Plan.md` sections 1.3
  and 11. Note that the *cable* facts above rest on upstream's physical capture; it is the fidelity
  of this project's **model** of the console that is unestablished, not the cable's characteristics.
* **No claim of complete library compatibility.** The 116-image census reaches cartridge code; it is
  not a whole-game or commercial-compatibility claim.
* **No claim of 60-second linked gameplay acceptance.** The harness does not yet distinguish gameplay
  frames from total frames, so the plan's ~3 600 *gameplay*-frame criterion has not been measured
  independently.
* Two titles (`Match of the Millennium`, `King of Fighters R-2`) have historically linked, but their
  navigation scripts are not stored in the repository, so those runs are **INCONCLUSIVE** rather than
  passes. Upstream classifies both as "own-ISR" games that drive `SC0BUF` directly rather than
  through the BIOS COM services; this framework runs the cartridge's own code unchanged, but has not
  reproduced their linked gameplay.
* `Crush Roller` does not complete its handshake; the cause is **OPEN** and is not a transport
  finding. Cross-reference: upstream's static link-code scan classifies Crush Roller among the
  **non-link titles** (it has no link code), which would make the observed traffic something other
  than a handshake failure. That is a lead for the open item, not a resolution — the project's own
  evidence still shows bytes exchanged (Entries 58, 61, 67), and the cause remains unisolated.
* **RecoPocket has taken no physical-cable measurement of its own.** The link cable has been measured
  physically by upstream (see "Link cable evidence"); this project has not repeated that measurement
  against its own model. Its own transport is verified over loopback TCP only, and no latency,
  jitter or loss tolerance sweep has been run — the owner deferred that campaign, and the plan
  forbids inferring broad online reliability from loopback results.
* **The `/RTS` model deviates from upstream.** Upstream signals every `/RTS` edge; this framework
  reports `/RTS` as asserted if it was asserted at any time since the last poll (one poll per 16
  video lines, 1.34 ms), so deassertions shorter than that are not seen by the peer. The effect on
  games is not measured. This is the one recorded deviation from the cable's real behaviour that the
  project itself owns.
* The guest staging queue is 256 bytes; under heavy backpressure the **guest** declines bytes. That is
  a guest-side limit and is reported separately from transport loss.
* The `/RTS` edge buffer holds 64 transitions; exhaustion is explicit, not silent, but a real
  session with more than 64 pending transitions will fail.
* **XInput controllers are verified on real hardware; the DirectInput path is not.** An Xbox 360
  Controller for Windows was used to confirm detection, the D-pad, the A button and clean release.
  The DirectInput backend is implemented and unit-tested but needs an arcade stick, or a pad XInput
  does not expose, to be validated. The analog stick, the POV hat and controller disconnection are
  likewise untested on hardware. See
  `docs/validation/CONTROLLER_HARDWARE_VERIFICATION.md`.
* **The control-rebinding dialog shows the current mappings and the binding format; it does not yet
  offer a click-to-bind interface.** Bindings are edited in the configuration file.

---

## Documentation

| Document | Contents |
|---|---|
| `RecoPocket_Architectural_Hardening_Plan.md` | The governing plan: baseline, findings register, stage gates G0-G6, hardware work packages |
| `logs/progress.md` | The development history, Entry 1 to 67. Historical entries are preserved as written, including superseded findings. Entry 51 is the audit of the upstream link-cable documentation against this framework |
| `docs/engineering/RecoPocket_Reference_Guide.md` | Architecture reference: memory map, CPU core, lifter, timers, video, audio, findings register F1-F22 |
| `docs/engineering/IMPLEMENTATION_PREPARATION_REPORT.md` | Baseline freeze and transport audit that preceded RP-WP02 |
| `docs/engineering/RP_WP02_COMPLETION_REPORT.md` | The RP-WP02 transport hardening implementation |
| `docs/engineering/RP_WP02_ACCEPTANCE_CORRECTIONS.md` | The acceptance corrections, including the 232-byte reconciliation and the bidirectional stress evidence |
| `docs/engineering/REPOSITORY_INITIALIZATION_REPORT.md` | How this baseline was established and verified |
| `docs/engineering/PLAYER_HARDENING_REQUIREMENTS.md` | The requirement inventory for the player hardening work: what already existed, what was deficient, what changed |
| `docs/engineering/PLAYER_RELEASE_HARDENING_REPORT.md` | The player hardening report: implementation status, evidence, regression results and the physical testing coverage |
| `docs/validation/` | Recorded manifests and fixture results (baseline, preflight, parity, stress) |

Third-party reference material (manufacturer datasheets, the community developer reference, the NGPC
Dev Wiki capture, and the upstream link-cable documentation) is **not** tracked here; see
"User-supplied inputs" and the plan's section 13. The upstream link-cable documentation is cited
inline above because the cable facts it establishes are load-bearing for this project.

---

## Credits
* **Creator/Project Director/Researcher/Gamer:** Chris Kincaid 
* **General Code Implementation & Troubleshooting:** Claude Sonnet 5.5, MiniMax-m3.1
* **Network/serial link engineering framework:** Caio Luders — <https://github.com/caioluders/ngp-link>
  (<https://lude.rs/ngp-link>). The link cable's electrical characteristics, protocol, and physical
  capture are his work; this project implements the console side and inherits those facts.
* **Differential testing:** ares — <https://github.com/ares-emulator/ares>.
* **TLCS-900/H and NGPC community documentation:** the NGPC Dev Wiki and the community developer
  reference, as cited in the architectural plan.

---

## License

MIT License

Copyright (c) 2026 Chris Kincaid

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

---

Well, I guess I better say something in light of all this AI user-facing stuff.

I'm just a guy who really loves video games. 

One of the video game consoles I happen to really dig is the Neo Geo Pocket. 
You may find it humorous (maybe infuriating) to know that I've never owned one. 
I can't even diff my framework against real hardware; no way to afford that. 
400MB of old, crusty documentation, fan reverse engineering efforts, and general common sense fuel the project's momentum.
I always wanted an NGP, but they weren't popular or plentiful where I come from. 
The games are what got me-- especially CARD FIGHTERS CLASH. 
The potency of its incredibly economical battle design influences my own projects to this very day. 
Not to mention the sheer quality of the rest of the library in general. 
Every game, regardless of my relationship with it, gets treated with special care-- not to worry.
It's truly a fantastic console, and I'm honored to be able to share this work with others.
May its hardware and software be appreciated for generations to come.

---

さて、昨今のAIをめぐるさまざまな議論を踏まえて、僕からも少しお話ししておこうと思います。

僕はただ、ゲームが大好きな一人の人間です。

そんな僕が特に気に入っているゲーム機の一つが、ネオジオポケットです。

笑われるかもしれませんし、もしかすると怒られるかもしれませんが、実は僕、一度もネオジオポケットを所有したことがありません。

実機を購入する経済的な余裕もないため、自分のフレームワークと実機の動作を比較検証することすらできません。

400MBにも及ぶ古くて埃をかぶった技術資料、ファンの方々によるリバースエンジニアリングの成果、そしてごく基本的な常識が、このプロジェクトを前に進める原動力となっています。

昔からネオジオポケットが欲しかったのですが、僕の住んでいた地域ではあまり普及しておらず、手に入れる機会もなかなかありませんでした。

僕が惹かれたのは、何よりもそのゲームたちです。特に『カードファイターズクラッシュ』には強く惹かれました。

無駄を極限まで削ぎ落としながらも、非常に奥深い対戦システム。そのゲームデザインは、今でも僕自身の作品に影響を与え続けています。

もちろん、その他のタイトルも含め、ゲームライブラリ全体の質の高さは言うまでもありません。

僕個人の思い入れの有無にかかわらず、すべてのタイトルを一つひとつ大切に、丁寧に扱っていきますので、どうかご安心ください。

本当に素晴らしいゲーム機です。そして、この取り組みを皆さんと共有できることを光栄に思います。

ネオジオポケットというハードウェアと、その素晴らしいゲームたちが、これからも世代を超えて愛され続けますように。
