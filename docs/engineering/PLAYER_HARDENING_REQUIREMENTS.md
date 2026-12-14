# RecoPocket — Player Release Hardening: Requirement Inventory

**Work package:** host-side pre-release hardening of the native Win32 player.
**Baseline commit:** `f2e6e83` ("Correct the link-cable evidence statement and credit the upstream
link framework").
**Date:** 2026-12-14

This is the Phase A requirement-to-implementation inventory. It records what the frontend already
does, what is missing, and the proposed host-side change for each area. Nothing here changes guest
hardware semantics; every item is host-side.

---

## 1. Baseline state

| Item | Value |
|---|---|
| Git commit | `f2e6e83` |
| Working tree | clean |
| Frontend | `src/frontend/win32_main.c`, 177 lines, plus header-only `src/frontend/link_tcp.h` (26 728 bytes) |
| Build | `tools/build_player.py` (clang, `-lgdi32 -luser32 -lwinmm -lws2_32 -lm`) |
| Toolchain | clang 22.1.8, target `x86_64-w64-windows-gnu` (MinGW driver) |
| Known-good player preserved | `build/player/`, `build/player_new/`, `build/player_console/` |
| Candidate build directory | `build/candidate/` |

### Pre-change behavioural baseline (for invariance comparison)

`build/player_new/Last_Blade_The_Beyond_the_Destiny_USA_Europe.exe`, Last Blade + BIOS:

| Frames | Framebuffer digest | Block executions |
|---|---|---|
| 60 | `E7F9D08F` | 384 485 |
| 300 | `490D488C` | 2 190 492 |
| 600 | `AD3184E2` | 4 478 727 |

### Pre-change input hashes (must be invariant)

| File | SHA-256 (first 32 hex) |
|---|---|
| Last Blade cartridge | `3195ADD48337336C958EB2DB285E6A06` |
| BIOS image | `8FB845A2F71514CEC20728E2F0FECFAD` |
| Existing `Last Blade ... .ngc.sav` | `A450868C64C2584E...` (2 097 152 bytes, **divergent from the ROM**, i.e. a real save) |

The existing `.sav` is a genuine divergent save and must survive this work package untouched.

---

## 2. Requirement-to-implementation inventory

Legend: **OK** = already satisfied · **GAP** = deficient · **PARTIAL** = partially satisfied.

### 2.1 Phase B — Controller input

| # | Requirement | State | Existing evidence | Proposed change |
|---|---|---|---|---|
| B1 | XInput support | **GAP** | none; `win32_main.c` handles only `WM_KEYDOWN` | New `src/frontend/host_input.c`: XInput poll, automatic detection of up to 4 pads |
| B2 | Default NGP mapping | **GAP** | none | D-pad/hat → UP/DOWN/LEFT/RIGHT; `A`→BTN_A, `B`→BTN_B, `START`→BTN_OPTION |
| B3 | Digital d-pad | **GAP** | none | XInput `wButtons` D-pad + DirectInput POV hat |
| B4 | Left analog stick | **GAP** | none | XInput `sThumbLX/LY` with deadzone |
| B5 | Configurable deadzone | **GAP** | none | `deadzone` config key, 0–100 %, default 30 % |
| B6 | Simultaneous dir+button | **GAP** | n/a | single accumulated bitmask per frame |
| B7 | Connect/disconnect handling | **GAP** | n/a | detect transition, clear that pad's state |
| B8 | Keyboard fallback | **OK** | `key_bit()` at `win32_main.c:36` | keep; merge into the same mask |
| B9 | No failure without controller | **GAP** | n/a | `XInputGetState` failure is non-fatal |
| B10 | DirectInput support | **GAP** | none | `src/frontend/host_input.c`: `DirectInput8Create`, device enumeration, digital buttons, POV hat, axes |
| B11 | Configurable button assignments | **GAP** | none | config file mapping table |
| B12 | Device acquisition/reacquisition | **GAP** | n/a | re-enumerate on device-change notification; reacquire after unacquired |
| B13 | Duplicate-input prevention | **GAP** | n/a | **mutually exclusive backends** — when a DirectInput device is bound, its XInput slot is excluded (see 2.1.1) |
| B14 | Explicit backend selection | **GAP** | n/a | `input.backend` config key: `auto` / `xinput` / `directinput` / `keyboard` |
| B15 | Accessible configuration | **GAP** | none | in-app **Configure controls** dialog + `recopocket.cfg` |
| B16 | Reassign all guest controls | **GAP** | none | 7 guest buttons × per-source binding |

### 2.2 Phase C — Video presentation

| # | Requirement | State | Existing evidence | Proposed change |
|---|---|---|---|---|
| C1 | Resizable window | **OK** | `WS_OVERLAPPEDWINDOW` | keep |
| C2 | Correct native aspect | **PARTIAL** | integer scale only (`paint()`, `win32_main.c:65`) | add aspect-preserving fractional scale |
| C3 | Integer scaling option | **OK** | integer scale is the only mode | keep as a toggleable option |
| C4 | Aspect-preserving scaling | **GAP** | n/a | fit-to-window mode preserving 160:152 |
| C5 | Fullscreen toggle | **PARTIAL** | `toggle_fullscreen()` restores via `WINDOWPLACEMENT` | keep; add menu item |
| C6 | Restore previous size/position | **OK** | `WINDOWPLACEMENT wp` saved on entry | keep |
| C7 | Nearest-neighbour default | **OK** | `COLORONCOLOR` | keep |
| C8 | Sensible initial dimensions | **OK** | `W * g_scale` = 640×608 | keep; honour saved size |
| C9 | Minimized/restored handling | **GAP** | n/a | skip painting while minimized; do not advance the guest while minimized |
| C10 | Neutral background | **OK** | `BLACK_BRUSH` fill | keep |
| C11 | No guest changes | **OK** | — | host-only; guest framebuffer untouched |

### 2.3 Phase D — Audio usability

| # | Requirement | State | Existing evidence | Proposed change |
|---|---|---|---|---|
| D1 | Master volume | **PARTIAL** | `[`/`]` step `g_vol_step`; `ngpc_audio_set_gain` | add slider in menu + persisted value |
| D2 | Mute toggle | **GAP** | n/a | menu toggle + persisted value; gain 0 |
| D3 | Persistent settings | **GAP** | n/a | config file |
| D4 | Graceful init failure | **OK** | `audio_open()` returns 0; title becomes "no audio device" | keep; add explicit diagnostic |
| D5 | Safe shutdown | **OK** | `waveOutReset`/`UnprepareHeader`/`Close` | keep |
| D6 | No clipping/repeat/corruption | **OK** | `WHDR_DONE` guards | keep; verify |
| D7 | Speed independent of volume/mute | **OK** | gain applied in host layer only | keep |
| D8 | Adjust at host boundary | **OK** | `ngpc_audio_set_gain` is a host-side multiply | keep |

### 2.4 Phase E — Save-data integrity

| # | Requirement | State | Existing evidence | Proposed change |
|---|---|---|---|---|
| E1 | Persist across launches | **OK** | `.sav` written at exit, loaded at start | keep |
| E2 | Correct cartridge identity | **PARTIAL** | `.sav` is named from the ROM path, but **nothing inside validates that the save belongs to this cartridge** | add a save header with ROM hash + size; reject mismatches |
| E3 | Cartridge isolation | **PARTIAL** | per-ROM filename gives path isolation | keep; header makes it explicit |
| E4 | ROM never modified | **OK** | `save_flash` writes `<rom>.sav` only | keep; assert ROM hash invariance |
| E5 | Invalid/truncated saves handled | **GAP** | `if (sv && ns == nr) memcpy(...)` — a truncated file is silently ignored; an oversized one is ignored; **neither is reported** | explicit diagnostic; never silently discard |
| E6 | Valid saves not discarded after load failure | **GAP** | a bad save is ignored but the next exit overwrites it | quarantine the bad file, keep it on disk |
| E7 | Actionable write diagnostics | **GAP** | `if (f) { fwrite... }` — write failure is silent | report write failure with path and errno |
| E8 | Save locations documented | **GAP** | not documented | document `<rom path>.sav` |
| E9 | Shutdown preserves pending changes | **OK** | `save_flash` called on the exit path | keep |
| E10 | Temp-file-and-replace | **GAP** | direct `fopen(p,"wb")` truncates the live save first | write to `<rom>.sav.tmp`, then `MoveFileEx` replace; the previous valid save survives a failed write |
| E11 | Simultaneous-player ownership | **GAP** | two players on one ROM write the same `.sav` — the second silently overwrites the first | per-instance slot suffix (`<rom>.sav` for the first, `.sav.2`, `.sav.3` …) with explicit ownership, so link sessions cannot clobber each other |
| E12 | Guest flash semantics unchanged | **OK** | — | host-side persistence only |

**Scope note (out of scope, documented):** the guest flash model itself is not touched. If any
observation implicates guest flash emulation rather than host persistence, it is recorded
separately as required by the work package.

### 2.5 Phase F — Link-play accessibility

| # | Requirement | State | Existing evidence | Proposed change |
|---|---|---|---|---|
| F1 | Host session | **GAP** | CLI only: `--link-listen` | menu item |
| F2 | Join session | **GAP** | CLI only: `--link-connect` | menu item |
| F3 | Configurable address/port | **GAP** | CLI arg parsed by `link_start` | config keys + menu prompt |
| F4 | Visible connection status | **GAP** | `link_state()` exists but is never surfaced | status line in the window title/menu |
| F5 | Clear failure diagnostics | **PARTIAL** | "link setup failed" only | report the actual state/fault reason |
| F6 | Explicit disconnection | **GAP** | n/a | menu item + state transition |
| F7 | Distinguish setup/active/failed | **GAP** | n/a | surface `LINK_IDLE/ACTIVE/BACKPRESSURED/CLOSED/FAILED` |
| F8 | No env vars needed | **PARTIAL** | `LINK_DELAY_MS` etc. are test aids, not required for normal use | normal operation needs none |
| F9 | Preserve CLI/env workflows | **OK** | present | keep all of them |
| F10 | Wire protocol unchanged | **OK** | `link_tcp.h` untouched | **untouched** |

### 2.6 Phase G — Minimal native player interface

| # | Requirement | State | Proposed change |
|---|---|---|---|
| G1 | Menu bar | **GAP** | `HMENU` with File / Video / Audio / Input / Link / Help |
| G2 | File | **GAP** | Exit |
| G3 | Video | **GAP** | scale, fullscreen, integer scaling, aspect preservation |
| G4 | Audio | **GAP** | volume, mute |
| G5 | Input | **GAP** | controller selection, configure controls, restore defaults |
| G6 | Link | **GAP** | host, join, disconnect, status |
| G7 | Help | **GAP** | controls, version/build info, project info |
| G8 | No ROM browser / launcher | **OK** | **not** added — the per-cartridge native player model is preserved |
| G9 | No implied multi-cartridge launching | **OK** | the executable remains cartridge-specific |

### 2.7 Phase H — Persistent host configuration

| # | Requirement | State | Proposed change |
|---|---|---|---|
| H1 | Persist window/presentation | **GAP** | config keys |
| H2 | Persist volume/mute | **GAP** | config keys |
| H3 | Persist mappings | **GAP** | config keys |
| H4 | Persist backend/device | **GAP** | config key |
| H5 | Persist link config | **GAP** | config keys (non-sensitive) |
| H6 | Defaults when absent | **GAP** | built-in defaults |
| H7 | Documented format/location | **GAP** | `%APPDATA%\RecoPocket\recopocket.cfg` |
| H8 | Recover from malformed entries | **GAP** | per-line parse, warn, keep defaults |
| H9 | Validate numeric ranges | **GAP** | clamp + warn |
| H10 | CLI overrides compatible | **GAP** | CLI applied after config |
| H11 | Safe writes | **GAP** | temp file + atomic replace |
| H12 | No credentials | **OK** | none stored |
| H13 | No developer-specific absolute paths | **OK** | `%APPDATA%`-relative |
| H14 | Separate from cartridge saves | **OK** | config dir vs `<rom>.sav` |
| H15 | Document restoring defaults | **GAP** | menu action + docs |

### 2.8 Phase I — Error handling and diagnostics

| # | Requirement | State | Proposed change |
|---|---|---|---|
| I1 | Missing local inputs | **PARTIAL** | "cannot read BIOS or ROM" — names neither | name the file and the path |
| I2 | Invalid cartridge | **GAP** | n/a | size/format check with a clear message |
| I3 | Missing generated build deps | **PARTIAL** | silently falls back to the interpreter | say so explicitly |
| I4 | Invalid configuration | **GAP** | n/a | warn with the offending key |
| I5 | Controller init failure | **GAP** | n/a | non-fatal, report once |
| I6 | Audio init failure | **OK** | title changes | keep + report |
| I7 | Save read/write failure | **GAP** | silent | explicit diagnostics |
| I8 | Connection failure | **PARTIAL** | "link setup failed" | state + fault reason |
| I9 | Unsupported runtime options | **GAP** | unknown options are ignored | reject with a message |
| I10 | Do not suppress errors | **OK** | — | keep |
| I11 | Technical detail in logs, concise to user | **GAP** | n/a | user message + detail in the log file |
| I12 | No repeated error spam | **GAP** | n/a | latch reported conditions |
| I13 | Clean shutdown after partial init failure | **PARTIAL** | early `return` paths skip `timeEndPeriod`/audio close | single cleanup path |

---

## 3. Architectural boundary assessment

| Boundary | Status |
|---|---|
| Guest CPU semantics | **untouched** — `src/core/` not modified |
| Lifter / native emission | **untouched** — `src/recomp/lift.c` not modified |
| Guest hardware registers | **untouched** — `src/hw/` not modified |
| Interrupts / DMA / timers / scheduling | **untouched** |
| K2GE rendering | **untouched** — `src/hw/k2ge.c` not modified |
| PSG / Z80 sound generation | **untouched** — `src/hw/psg.c`, `src/hw/z80.c` not modified |
| Guest UART behaviour | **untouched** |
| Link wire protocol | **untouched** — `src/frontend/link_tcp.h` not modified |
| Cartridge flash-memory semantics | **untouched** — host persistence only |
| Game-specific modifications | none |
| Frontend architecture | **preserved** — the existing Win32 + `StretchDIBits` + `waveOut` design is retained; no new framework, renderer or third-party dependency |

All new code is host-side and lives under `src/frontend/`. New host dependencies are limited to
system libraries already present in the Windows SDK: `xinput`, `dinput8`, `ole32`.

---

## 4. Out-of-scope items deliberately not implemented

* Save states, rewind, rollback.
* Widescreen / ultrawide, shaders, post-processing.
* A ROM library browser or generic launcher.
* Discovery, matchmaking, or any new synchronisation mechanism.
* Any guest hardware or architectural change.

| F11 | Guest UART unchanged | **OK** | — | untouched |
| F12 | No new sync/discovery/matchmaking | **OK** | — | none added |
| F13 | RP-WP02 baseline preserved | **OK** | 18/18 | re-run unchanged |
| F14 | Status reflects adapter state | **GAP** | n/a | read `link_state()`/`link_fault()`/`link_stats_get()` |

**Known limitation carried forward:** the framework disconnects far below the upstream-documented
300 ms one-way limit (development log Entry 51). Link *availability* is not link *compatibility*.

| B17 | Restore defaults | **GAP** | none | menu action + config key |
| B18 | Persist across sessions | **GAP** | none | config file in `%APPDATA%\RecoPocket` |
| B19 | Config without recompiling | **GAP** | none | external config file |
| B20 | No stuck input on focus loss | **PARTIAL** | `WM_KILLFOCUS` clears `g_keys` | extend to all sources incl. controller |
| B21 | Config shortcuts not reaching guest | **GAP** | n/a | dialog is modal and consumes keys |
| B22 | Preserve guest sampling cadence | **OK** | `ngpc_set_buttons` called per scanline at `win32_main.c:123` | **unchanged** — the host mask is sampled at the same point |
| B23 | One input-state interface | **GAP** | none | `host_input_poll()` returns one `uint8_t` mask + power flag |

#### 2.1.1 Duplicate-input policy

A pad exposed through both interfaces (XInput and DirectInput) would otherwise drive the guest
twice. The policy is therefore **backend exclusivity**, not merging:

* `auto` — use XInput if any XInput pad is present, else DirectInput, else keyboard.
* If a DirectInput device is explicitly bound, the matching XInput slot is **suppressed**.
* This satisfies "provide explicit device or backend selection rather than combining duplicate
  input sources".
