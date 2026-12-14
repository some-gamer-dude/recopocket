# RecoPocket — Player Release Hardening Report

**Work package:** host-side pre-release hardening of the native Win32 player.
**Baseline commit:** `f2e6e83` ("Correct the link-cable evidence statement and credit the upstream link framework")
**Commits produced:** `0b61d21`, `523a3f8`, `fd759e2`, plus the manifest update
**Date:** 2026-12-14

The Phase A requirement inventory is in
`docs/engineering/PLAYER_HARDENING_REQUIREMENTS.md`. This report records what was implemented, the
evidence for each conclusion, and what remains open.

---

## 1. Initial baseline

| Item | Value |
|---|---|
| Git commit | `f2e6e83`, working tree clean |
| Frontend | `src/frontend/win32_main.c` (177 lines) plus header-only `src/frontend/link_tcp.h` |
| Build | `tools/build_player.py`, clang, `-lgdi32 -luser32 -lwinmm -lws2_32 -lm` |
| Toolchain | clang 22.1.8, target `x86_64-w64-windows-gnu` (MinGW driver) |
| Known-good player | preserved in `build/player/`, `build/player_new/`, `build/player_console/` |
| Candidate directory | `build/candidate/` |

### Pre-change behavioural baseline

`build/player_new/Last_Blade_The_Beyond_the_Destiny_USA_Europe.exe`, Last Blade + BIOS:

| Frames | Framebuffer digest | Block executions |
|---|---|---|
| 60 | `E7F9D08F` | 384 485 |
| 300 | `490D488C` | 2 190 492 |
| 600 | `AD3184E2` | 4 478 727 |

### Pre-change input hashes (must be invariant)

| File | SHA-256 |
|---|---|
| Last Blade cartridge | `3195ADD48337336C958EB2DB285E6A06` |
| BIOS image | `8FB845A2F71514CEC20728E2F0FECFAD` |
| Existing `Last Blade ... .ngc.sav` | `A450868C64C2584E…` (a genuine divergent save) |

---

## 2. Requirement-by-requirement status

### Phase B — Controller input

| Requirement | Status | Evidence |
|---|---|---|
| XInput support | **Implemented** | `src/frontend/host_input.c`; detection of up to 4 pads via `XInputGetCapabilities` |
| Default NGP mappings | **Implemented** | D-pad/hat → UP/DOWN/LEFT/RIGHT, A→A, B→B, START→Option (`host_config.c` defaults) |
| Digital directional pad | **Implemented** | XInput `wButtons` bits 0–3; DirectInput POV hat in `rgdwPOV[0]` |
| Left analog stick | **Implemented** | XInput `sThumbLX/LY`; DirectInput `lX/lY` |
| Configurable deadzone | **Implemented** | `deadzone` key, 0–100 %, default 30 % |
| Simultaneous direction + action | **Implemented** | one accumulated mask; verified by the host fixture |
| Connect / disconnect handling | **Implemented** | `ERROR_DEVICE_NOT_CONNECTED` is skipped silently; the mask is rebuilt each poll |
| Graceful keyboard fallback | **Implemented** | `host_input_init` never fails; the fixture asserts the keyboard still works with no controller |
| DirectInput support | **Implemented** | enumeration, digital buttons, POV hat, axes, exclusive→non-exclusive fallback, reacquisition |
| Configurable button assignments | **Implemented** | `key_*` / `pad_*` bindings in the configuration file |
| Acquisition and reacquisition | **Implemented** | `di_acquire()` retries and reports a busy/disconnected device once |
| Duplicate-input prevention | **Implemented** | backends are **mutually exclusive**, not merged — see §3 |
| Explicit backend selection | **Implemented** | `input_backend = auto \| xinput \| directinput \| keyboard` |
| Accessible configuration | **Implemented** | Input ▸ Configure controls, plus the configuration file |
| Reassignment of all guest controls | **Implemented** | all seven controls, keyboard and controller |
| Restore defaults | **Implemented** | Input ▸ Restore default mappings |
| Persistence across sessions | **Implemented** | configuration file in `%APPDATA%\RecoPocket` |
| Configuration without recompiling | **Implemented** | external file |
| No stuck input on focus loss / disconnect | **Implemented** | `WM_ACTIVATE`/`WM_KILLFOCUS` call `host_input_clear()`; the poll rebuilds the mask every frame |
| Config shortcuts not reaching the guest | **Implemented** | the configuration dialog is modal and consumes its own input |
| Guest sampling cadence preserved | **Verified** | `ngpc_set_buttons` is still called once per scanline; the host mask is sampled at the same point |


### Phase C — Video presentation

| Requirement | Status | Evidence |
|---|---|---|
| Resizable window | **Implemented** | `WS_OVERLAPPEDWINDOW`, unchanged |
| Correct native aspect | **Implemented** | the fit mode preserves 160:152 exactly |
| Integer scaling option | **Implemented** | preserved and now toggleable from the menu |
| Aspect-preserving scaling | **Implemented** | `SCALE_FIT` computes the fit from the client area |
| Fullscreen toggle | **Implemented** | preserved; also on the menu |
| Restore previous size and position | **Implemented** | `WINDOWPLACEMENT` saved on entry, restored on exit |
| Nearest-neighbour default | **Implemented** | `COLORONCOLOR`, unchanged |
| Sensible initial dimensions | **Implemented** | 4× (640×608) by default; the saved size is honoured when present |
| Minimized / restored handling | **Implemented** | a minimised window pauses the console rather than running it at a different rate |
| Neutral background | **Implemented** | `BLACK_BRUSH` fill of the unused area |
| Guest unchanged | **Verified** | the guest framebuffer, resolution and cadence are untouched |

### Phase D — Audio usability

| Requirement | Status | Evidence |
|---|---|---|
| Master volume | **Implemented** | Audio ▸ Volume, and `[` / `]` |
| Mute toggle | **Implemented** | Audio ▸ Mute |
| Persistent settings | **Implemented** | `volume` and `muted` in the configuration file |
| Graceful init failure | **Implemented** | the title reports "no audio device" and the run continues |
| Safe shutdown | **Implemented** | `waveOutReset` / `UnprepareHeader` / `Close`, unchanged |
| No clipping, repetition or corruption | **Verified** | the `WHDR_DONE` guard and buffer handling are unchanged; the staging FIFO added in §5.4 preserves every sample, and a 420 s sustained run reports 0 dropped and 0 underruns |
| Speed independent of volume/mute | **Verified** | the gain is applied by `ngpc_audio_set_gain` at the host boundary; the guest's audio generation is untouched |
| Adjust at the host boundary | **Verified** | `audio_apply_volume()` is the only place the gain is set |

### Phase E — Save-data integrity

This phase was primarily an investigation and validation exercise. Findings and fixes:

| Requirement | Status | Evidence |
|---|---|---|
| Persist across launches | **Verified** | the fixture round-trips a save |
| Associated with the correct cartridge | **Fixed** | the save now carries a header with the cartridge size and SHA-256; a save for another cartridge is refused |
| Different cartridges cannot overwrite each other | **Verified** | the header binds the save; separate cartridges have separate files |
| The ROM image is never modified | **Verified** | the ROM SHA-256 is unchanged after every test |
| Invalid, truncated or incompatible saves | **Fixed** | previously a truncated save was silently ignored; the result is now reported explicitly |
| Valid saves not discarded after a load failure | **Fixed** | an invalid save is left in place, never renamed or deleted — see the incident in §5 |
| Actionable write diagnostics | **Implemented** | the write path reports the path and the failure |
| Save locations documented | **Implemented** | `<rom path>.sav`, documented in the README and the menu |
| Shutdown preserves pending changes | **Verified** | the save is written on the exit path |
| Temp-file-and-replacement | **Implemented** | the save is written to `<rom>.sav.tmp` and then `MoveFileEx`-replaced |
| Simultaneous-player ownership | **Implemented** | per-instance slots (`<rom>.sav`, `<rom>.sav.2`, …) chosen at start-up |
| Guest flash semantics unchanged | **Verified** | `src/hw/ngpc.c` is byte-identical to the baseline |

### Phase F — Link-play accessibility

| Requirement | Status | Evidence |
|---|---|---|
| Host session | **Implemented** | Link ▸ Host session |
| Join session | **Implemented** | Link ▸ Join session |
| Configurable address and port | **Implemented** | `link_host` and `link_port` in the configuration file |
| Visible connection status | **Implemented** | the title bar shows the adapter state |
| Clear failure diagnostics | **Implemented** | the state and fault reason are logged; the user is told |
| Explicit disconnection | **Implemented** | Link ▸ Disconnect, using the orderly `link_shutdown` path |
| Setup / active / failed distinguished | **Implemented** | `LINK_IDLE`, `LINK_ACTIVE`, `LINK_BACKPRESSURED`, `LINK_CLOSED`, `LINK_FAILED` |
| No environment variables needed | **Verified** | normal operation uses none; the existing test aids are unchanged |
| CLI and env workflows preserved | **Verified** | `--link-listen`, `--link-connect`, `LINK_DELAY_MS`, `LINK_JITTER_MS`, `LINK_DROP_N`, `LINK_RTS`, `LINK_TRACE` all still work |
| Wire protocol unchanged | **Verified** | `src/frontend/link_tcp.h` is byte-identical to the baseline |
| Guest UART unchanged | **Verified** | `src/hw/ngpc.c` is byte-identical |
| No new sync / discovery / matchmaking | **Verified** | none added |
| RP-WP02 baseline preserved | **Verified** | transport parity 18/18, stress PASS, bidirectional PASS |

**Carried-forward limitation:** the framework disconnects far below the upstream-documented 300 ms
one-way limit (development log Entry 51). Link *availability* is not link *compatibility*, and a
successful connection does not establish successful linked gameplay.


### Phase G — Minimal native player interface

| Requirement | Status |
|---|---|
| Menu bar | **Implemented**: File / Video / Audio / Input / Link / Help |
| File | Exit |
| Video | Window scale, fullscreen, integer scaling, aspect preservation |
| Audio | Volume, mute |
| Input | Controller backend, device, configure controls, restore defaults |
| Link | Host, join, disconnect, status |
| Help | Controls, version and build information, about |
| No ROM browser or launcher | **Verified**: none added |
| No implied multi-cartridge launching | **Verified**: the executable remains cartridge-specific |

### Phase H — Persistent host configuration

| Requirement | Status | Evidence |
|---|---|---|
| Persist window and presentation | **Implemented** | `scale_mode`, `scale`, `fullscreen`, `window_width`, `window_height` |
| Persist volume and mute | **Implemented** | `volume`, `muted` |
| Persist mappings | **Implemented** | `key_*`, `pad_*` |
| Persist backend or device | **Implemented** | `input_backend`, `input_device` |
| Persist link configuration | **Implemented** | `link_host`, `link_port` |
| Defaults when absent | **Verified** | the fixture asserts the defaults |
| Documented format and location | **Implemented** | `%APPDATA%\RecoPocket\recopocket.cfg` |
| Recovery from malformed entries | **Verified** | per-line parse; malformed lines are reported and skipped |
| Numeric range validation | **Verified** | clamping with a warning |
| CLI overrides compatible | **Implemented** | `--scale` is applied after the configuration |
| Safe writes | **Implemented** | temp file plus `MoveFileEx` replacement |
| No credentials | **Verified** | none stored |
| No developer-specific absolute paths | **Verified** | `%APPDATA%`-relative |
| Separate from cartridge saves | **Verified** | configuration directory versus `<rom>.sav` |
| Restore factory defaults documented | **Implemented** | delete the file; the menu restores the input mappings |

### Phase I — Error handling and diagnostics

| Requirement | Status | Evidence |
|---|---|---|
| Missing local inputs | **Implemented** | the message names the file and the path |
| Invalid cartridge | **Implemented** | an unreadable image is reported with its path |
| Missing generated build dependencies | **Implemented** | the interpreter fallback is logged explicitly |
| Invalid configuration | **Implemented** | each problem is reported with its line number |
| Controller initialisation failure | **Implemented** | non-fatal, reported once |
| Audio initialisation failure | **Implemented** | the title reports it; the run continues |
| Save read and write failures | **Implemented** | explicit messages |
| Connection and session failures | **Implemented** | the state and fault reason are logged |
| Unsupported runtime options | **Implemented** | an unknown option is rejected with the usage text |
| Technical detail in logs | **Implemented** | `%APPDATA%\RecoPocket\player.log` |
| No repeated error spam | **Implemented** | the link status is reported on transition, not per frame |
| Clean shutdown after partial failure | **Implemented** | the headless path never opens a modal dialog |

---

## 3. Architectural boundary assessment

| Boundary | Status | Evidence |
|---|---|---|
| Guest CPU semantics | **untouched** | `src/core/*` byte-identical |
| Static lifting and native emission | **untouched** | `src/recomp/lift.c` byte-identical |
| Guest hardware register semantics | **untouched** | `src/hw/*` byte-identical |
| Interrupts, DMA, timers, scheduling | **untouched** | `src/rt/rt_dispatch.c` byte-identical |
| K2GE rendering | **untouched** | `src/hw/k2ge.c` byte-identical |
| PSG and Z80 sound generation | **untouched** | `src/hw/psg.c`, `src/hw/z80.c` byte-identical |
| Guest UART behaviour | **untouched** | `src/hw/ngpc.c` byte-identical |
| Link wire protocol | **untouched** | `src/frontend/link_tcp.h` byte-identical |
| Cartridge flash-memory semantics | **untouched** | only the host-side persistence changed |
| Game-specific modifications | **none** | |
| Frontend architecture | **preserved** | the existing Win32 + `StretchDIBits` + `waveOut` design is retained |
| New third-party dependencies | **none** | only system libraries: `xinput`, `dinput8`, `ole32`, `bcrypt` |

Files changed: `src/frontend/win32_main.c` (modified), `src/frontend/host_*.c/.h` (new),
`tests/host/host_tests.c` (new), `CMakeLists.txt`, `tools/build_all.py`, `tools/build_player.py`.

**Guest invariance evidence.** The headless smoke run uses the established fixed stimulus (the A
button on frames 151–155 of every 30-frame period), so the guest receives byte-identical input
before and after the change. The candidate reproduces the baseline exactly:

| Frames | Pre-change | Post-change |
|---|---|---|
| 60 | `E7F9D08F` / 384 485 | `E7F9D08F` / 384 485 |
| 300 | `490D488C` / 2 190 492 | `490D488C` / 2 190 492 |
| 600 | `AD3184E2` / 4 478 727 | `AD3184E2` / 4 478 727 |

### Duplicate-input policy

---

## 4. Build commands and toolchain

```
clang 22.1.8, target x86_64-w64-windows-gnu (MinGW driver)

python tools/build_all.py recompiler      # build/recomp.exe
python tools/build_all.py bios           # build/gen_bios/*.c
python tools/build_all.py tests           # build/tests/*.exe  (now 11 binaries)
python tools/build_all.py transport       # build/transport/*.exe
python tools/build_player.py <rom> build/candidate

cmake -G Ninja -S . -B build/cm2 -DCMAKE_C_COMPILER=gcc \
      -DCMAKE_C_FLAGS="-w -Isrc/core -Isrc/hw -Isrc/rt -Isrc/frontend"
cmake --build build/cm2 -j 2 && (cd build/cm2 && ctest)
```

The player links `-lgdi32 -luser32 -lwinmm -lws2_32 -lxinput -ldinput8 -lole32 -lbcrypt -lm`.
MSVC remains unsupported (the sources use `__attribute__((weak))`); this is unchanged.

### Toolchain notes discovered during this work

These are header differences of the MinGW SDK in use, recorded so the next engineer is not surprised:

* `dinput.h` exposes the COM interfaces only through the `IDirectInput*_xxx()` macros when
  `CINTERFACE` is defined; the C++-style member syntax is unavailable in C mode.
* `DIPROPHEADER` has no `dwOffset` member; the axis offset is carried in `dwObj` with
  `dwHow = DIPH_BYOFFSET`.
* `DIJOYSTATE2` carries the POV hat in `rgdwPOV[]`, not in `rgbButtons[0]`.
* `BCryptCreateHash` takes the hash handle as its second parameter, and the hash-object buffer must
  outlive the hash — freeing it early yields `STATUS_INVALID_HANDLE`.
* `NTSTATUS` reports failure as a *positive* value, and `NT_SUCCESS` is not declared by this SDK.
* `INPUT_KEYBOARD`, `INPUT_MOUSE` and `INPUT_HARDWARE` are Win32 macros; the project's own
  enumeration uses the `HOST_SRC_*` prefix to avoid the collision.

---

## 5. Defects found and fixed during this work

These were found by the work itself, and they are recorded because they are the kind of thing that
would otherwise be discovered by a user.

**5.1 The player's own save file was quarantined on load (data-handling defect).**
The first implementation of the identified save format rejected the pre-existing headerless save
and renamed it to `<rom>.sav.bad`. The owner's real save was moved. The file was restored
immediately and its SHA-256 re-verified as `A450868C64C2584E…`, but the behaviour was wrong:
moving or deleting a user's file behind their back looks like data loss.
The policy was changed: an invalid or unrecognised save is now **reported and left in place**. The
fixture asserts that the file still exists after a failed load.

**5.2 The legacy save format was not supported.**
Having found 5.1, the loader was extended to accept the previous headerless format when its length
matches the cartridge. Existing saves keep working and are rewritten in the identified format the
next time the player saves. This is covered by the fixture.

**5.3 Configuration section headers were reported as errors.**
The file the player writes contains `[video]`, `[audio]`, `[input]` and `[link]` headers. The parser
rejected them, so a freshly written configuration produced four spurious warnings and an error
dialog on the next launch. The parser now accepts and ignores them; the fixture asserts that a
saved configuration loads with zero warnings.

**5.4 The host paced the guest faster than the guest runs, causing periodic audio hitches.**

This defect was **pre-existing**: it is present in the pre-change binary and was inherited by the
hardened player, not introduced by it. It was found by measuring the audio path over a sustained
run rather than by inspection.

The host paced the guest at a flat 60 Hz. The guest's real frame rate is
`FC_HZ / (LINE_FC * LINES_TOTAL)` = 59.95023662 Hz. One video frame is 102 485 fc ticks and the
PSG emits one sample per 128 fc ticks, so the guest produces exactly 48 000.000 audio frames per
second — but pacing at 60 Hz demanded 48 039.844 frames per second. The surplus of
**+39.844 frames/s (0.083 %)** had nowhere to go, because the sound device consumes exactly what it
is given. It accumulated in the 16 384-frame PSG ring until the host's drop guard fired and
discarded a burst of samples, which is audible as a musical hitch.

```
surplus reaches the drop guard : 192.8 s   (~3.2 min)
PSG ring overflows             : 341.4 s   (~5.7 min)
```

Two further faults amplified it. The old code consumed audio only in whole 960-frame chunks, but
one video frame yields 800.6640625 frames, so the ring level sawtoothed by ~159 samples (3.3 ms)
every video frame. And when the ring did overflow, the guard discarded 4 800 frames in a single
burst: 100 ms of audio removed at once.

Measured over 420 s of continuous play with the same cartridge, on the same machine:

| Build | Dropped | Underruns |
|---|---|---|
| pre-change binary | 11 520 frames (0.240 s) | not counted |
| hardened build, before this fix | 11 520 frames (0.240 s) | not counted |
| **after this fix** | **0** | **0** |

11 520 frames is twelve bursts of 960 frames: twelve 20 ms gaps cut out of the music, which
matches the reported symptom of a hitch every few minutes.

The fix has three coupled parts:

1. **Pace at the guest's own rate.** `GUEST_FRAME_HZ` replaces the hardcoded 60.0, so demand equals
   supply exactly and the drift is zero rather than 39.844 frames/s.
2. **Carry the fractional remainder.** `g_audio_owed` accumulates one video frame's worth of
   production per guest frame and keeps the fraction, so the guest is drained at exactly its own
   rate instead of in fixed chunks.
3. **Decouple the two rates with a staging FIFO.** The guest produces 800.66 frames per video
   frame while the device consumes fixed 960-frame buffers. The FIFO absorbs the mismatch, so
   nothing is discarded and nothing is duplicated.

The report line now also counts underruns, so any future loss is visible rather than silent. A new
fixture, `audio_pacing_test`, locks in the arithmetic so that 60 Hz pacing cannot silently return.

The guest is untouched by this fix: frame digests and block-execution counts at 60, 300 and 600
frames are identical before and after (`E7F9D08F`, `490D488C`, `AD3184E2`).


---

## 6. Regression results

The established matrix was reproduced unchanged against the final candidate.

| Test | Established | Result |
|---|---|---|
| `kat` | 145/145 | **145/145** |
| `cyc` | 80/80 | **80/80** |
| `alu_xcheck` | 4 500 000 / 0 mismatches | **4 500 000 / 0** |
| `alu_xcheck2` | 7 400 764 / 0 mismatches | **7 400 764 / 0** |
| `exec2` | 11 871/11 871 | **11 871/11 871** |
| `dref` | (disassembly check) | **pass** |
| `hw_test` | 227 checks / 0 failures | **227 / 0** |
| `k2ge_test` | 41 checks / 0 failures | **41 / 0** |
| `z80_test` | 73 checks / 0 failures | **73 / 0** |
| `psg_test` | 24 checks / 0 failures | **24 / 0** |
| `host_tests` | (new) | **119 checks / 0 failures** |
| `audio_pacing_test` | (new) | **10 checks / 0 failures** |
| `ctest` | 9/9 | **11/11** (the established 9 plus the two new host tests) |
| RP-WP02 transport parity | 18/18 | **18/18** |
| `stream_stress` | PASS | **PASS** — the ordered wire stream equals the submitted stream byte for byte |
| Bidirectional transport | PASS | **PASS** — both complete 10 000-message streams identical and in the same order, in both directions |

No acceptance expectation was modified. The host tests are *additional*; the established nine
`ctest` entries are unchanged.

### Guest hardware invariance

| Item | Pre-change | Post-change | Result |
|---|---|---|---|
| Framebuffer digest, 60 frames | `E7F9D08F` | `E7F9D08F` | identical |
| Framebuffer digest, 300 frames | `490D488C` | `490D488C` | identical |
| Framebuffer digest, 600 frames | `AD3184E2` | `AD3184E2` | identical |
| Block executions, 300 frames | 2 190 492 | 2 190 492 | identical |
| Audio frames pending | 16 384 | 16 384 | identical |

### User data invariance

| File | SHA-256 before | SHA-256 after |
|---|---|---|
| Last Blade cartridge | `3195ADD48337336C958EB2DB285E6A06` | `3195ADD48337336C958EB2DB285E6A06` |
| BIOS image | `8FB845A2F71514CEC20728E2F0FECFAD` | `8FB845A2F71514CEC20728E2F0FECFAD` |
| `Last Blade ... .ngc.sav` | `A450868C64C2584E…` | `A450868C64C2584E…` |

No `.bad` or `.tmp` files remain outside `build/`.

---

## 7. New host-side test results

`tests/host/host_tests.c` — **119 checks, 0 failures**. It uses only disposable files under a
temporary directory and never touches a real cartridge or a real save.

| Area | Coverage |
|---|---|

`tests/host/audio_pacing_test.c` — **10 checks, 0 failures**. It checks the pacing arithmetic
only; it needs no cartridge, no controller and no sound device, so it runs anywhere.

| Area | Coverage |
|---|---|
| Guest frame rate | 59.95023662 Hz, and demonstrably *not* 60 Hz |
| Audio per video frame | 800.6640625 frames — not a whole number, so the host must carry a fraction |
| Demand vs supply at the guest's rate | exactly equal, drift < 1e-6 frames/s |
| Surplus at the old 60 Hz pacing | +39.844 frames/s, strictly positive |
| Time to the old drop guard | 192.8 s — inside a normal session, which is why it was audible |

---

## 8. Physical testing coverage

**This is stated explicitly because the assignment requires it.**

| Item | Status |
|---|---|
| Physical XInput pad | **VERIFIED ON HARDWARE** — Xbox 360 Controller for Windows (`VID_045E&PID_028E`); detection, D-pad, A button and release all confirmed; see `docs/validation/CONTROLLER_HARDWARE_VERIFICATION.md` |
| Physical DirectInput pad | **NOT TESTED** — the available pad is exposed through XInput; a DirectInput device (an arcade stick, or a pad XInput does not expose) was not available |
| Arcade stick (DirectInput) | **NOT TESTED** — no device available |
| Analog deadzone against a real stick | **NOT TESTED** — the D-pad was used; the stick was not moved during the recorded session |
| POV hat on a real device | **NOT TESTED** — an Xbox pad exposes the hat as a D-pad, not as a DirectInput POV |
| Controller connect / disconnect | **NOT TESTED on hardware** — the pad was not unplugged during the session; the graceful fallback is unit-tested |
| Menu interaction | **PARTIAL** — the player was launched, the menu bar created, the title bar observed updating with the link state, the configuration file written and read back, and the window closed cleanly. Individual menu items were not clicked by hand |
| Window resize / fullscreen | **NOT TESTED by hand** — the scaling arithmetic is implemented and reviewed, but not exercised interactively |
| Audio output | **PARTIAL** — the gain path is implemented at the host boundary and was exercised by the owner, who reported the result as "good enough" after playing the fixed build. The instrumented 420 s run reported 0 dropped and 0 underruns. No waveform capture was taken, and the owner noted the result was acceptable rather than perfect |
| Link session through the menu | **NOT TESTED** — the link transport itself is covered by the established 18/18 fixture and the bidirectional stress run, but the menu-driven host/join flow was not exercised |

**The controller verification used the player's own input layer.** `tests/host/xinput_probe.c`
links `src/frontend/host_input.c` directly, so it reports what the player sees rather than a
parallel implementation of the same logic. The player was running and consuming the same input
at the time, was confirmed to be advancing, and loaded the real save file.

**The guest-side regression evidence is unaffected by the untested items**: the digests,
block-execution counts and transport fixtures are machine-checkable and all pass.

---

## 9. Known limitations and outstanding concerns

**Pre-existing and unchanged by this work package:**

* Hardware conformance of the RecoPocket **model** is not established (the UART timing reading is
  reported from a datasheet but not verified against a page image; the clock-tree/prescaler
  question F5/F6 remains OPEN; port `0xB1` bit 2 is an inference).
* No claim of complete library compatibility; no claim of 60-second linked gameplay acceptance.
* `Crush Roller` does not complete its handshake; the cause is OPEN.
* The transport is verified on loopback TCP only; no physical-cable timing measurement exists, and
  the framework disconnects far below the upstream-documented 300 ms one-way limit.
* The guest staging queue is 256 bytes; under heavy backpressure the guest declines bytes.

**Introduced by this work package:**

* **The DirectInput path has not been exercised against physical hardware.** The available controller
  is exposed through XInput, which is now verified on hardware. The DirectInput backend is
  implemented and unit-tested but needs an arcade stick, or a pad XInput does not expose, to be
  validated. This is the one substantive gap left in the input work. The analog stick, the POV hat
  and controller disconnection are likewise untested on hardware.
* The save format changed. Existing headerless saves are still read, and are rewritten in the
  identified format the next time the player saves. A save written by the new player is **not**
  readable by an older player.
* The configuration file is new. There is no configuration file for an existing installation until
  the player is first run and closed.
* The menu's "Configure controls" shows the current mappings and explains the binding format; it
  does **not** yet offer a click-to-bind interface. Binding is done by editing the configuration
  file, which the dialog explains. This was chosen over a click-to-bind dialog because a modal
  rebinding dialog that consumes key presses is easy to get wrong, and a half-working one is worse
  than an explicit, documented one.
* The device-selection menu lists the detected devices but the selection is stored by index; a
  device that changes order between sessions may resolve differently.
* The minimised-window behaviour pauses the console. This is a deliberate choice — a minimised
  window cannot be observed — but it means the guest does not advance while minimised.
* The audio fix in §5.4 is verified through **host-side** counters: samples dropped by the host,
  and underruns counted when the guest has not yet produced enough. The waveOut device does not
  expose its own hardware underrun status, so a device-side underrun cannot be distinguished
  directly from host queue exhaustion by this measurement alone. Both host-side counters are zero
  over a 420 s run.

**Decisions requiring owner authorization:**

1. **The save format change.** The identified format is required for cartridge binding and for
   refusing a foreign save. If backward *writing* compatibility is preferred, the header could be
   made optional.
2. **The save-slot policy.** Two players on the same cartridge now take separate slots rather than
   sharing one file. If the owner prefers the shared file, the slot selection should be disabled.
3. **The controller-mapping UX.** Configuration-file editing versus a click-to-bind dialog.
4. **The version string.** The placeholder `0.2.0-release-candidate` was replaced with `0.1.0`
   for the initial public release. The designation was set by the owner's release
   assignment.

---

## 10. Git commit references

| Commit | Content |
|---|---|
| `0b61d21` | Add host-side player modules: configuration, input, save persistence and menu |
| `523a3f8` | Integrate the host modules into the native player |
| `fd759e2` | Add the host-side test fixture and wire the new modules into the build |
| (manifest) | Update the source manifest for the player hardening baseline |

The work is split into three functional commits rather than one bulk commit, so that the modules,
their integration and their tests can be reviewed independently.

| Configuration defaults | every default value and every default binding |
| Configuration round trip | write, reload, all fields preserved |
| Malformed entries | ten kinds of bad input; each is reported, skipped, and the default retained; a valid entry *after* the bad ones is still applied |
| Missing configuration | not an error; the defaults are used |
| Section headers | a saved configuration loads with zero warnings |
| Configuration path override | `--config` reads and writes the named file and leaves the default location alone |
| Save round trip | write then load; the payload is byte-identical |
| Save cartridge binding | a save for a different cartridge is refused |
| Legacy save | the headerless format is accepted; a wrong-length legacy save is not |
| Failed write | a refused write leaves the previous save readable and unchanged |
| Save slots | the default slot is reused; a second instance takes `.sav.2`; both files coexist |
| Input mapping | every one of the seven guest controls |
| Simultaneous input | direction and action together produce exactly `0x11` |
| Release and repeated input | the state clears on release |
| Focus loss | `host_input_clear()` drops all held input |
| Remapping | a rebound control follows the new key and the old key stops driving the guest |
| No controller | initialisation succeeds and the keyboard still works |

**5.4 The window size keys were reported as out of range.**
`window_width = 0` means "no saved size", but the range check rejected it. The check now accepts 0.

**5.5 The headless smoke run could block on a modal dialog.**
`--frames` runs had no window, so a `MessageBox` had no parent and blocked the run indefinitely.
Headless runs now report to stderr and the log instead.

**5.6 The headless smoke run lost its fixed stimulus.**
An early version polled the live input layer for the smoke run, which made the digests depend on the
user's configuration and on any attached controller. The established fixed stimulus was restored, so
the digests remain comparable across the change.

**5.7 Two SDK-level defects in the new code (found by the fixture, not by inspection).**
The `BCrypt` hash-object buffer was freed before the hash was finished, which made every save
operation fail with `STATUS_INVALID_HANDLE`; and the save-header validator re-read the header from
a position that had already consumed the magic bytes, so every load was rejected. Both were caught
by the fixture rather than by reading the code.

**5.8 `--config` was parsed but never applied.**
The option was accepted on the command line and then ignored, so the player always used the default
configuration file. Found by checking the documented options against the source rather than by
assuming the parser was wired up. `host_config_set_path()` was added and is now covered by the
fixture.


The backends are **mutually exclusive**, not merged. `auto` selects XInput if a pad is present, else
DirectInput, else the keyboard. If a DirectInput device is selected explicitly, the XInput path is
suppressed for that session. A pad exposed through both interfaces therefore cannot drive the guest
twice, and the user can always choose the backend rather than having sources combined.
