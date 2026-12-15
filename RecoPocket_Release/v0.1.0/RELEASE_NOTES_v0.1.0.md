# RecoPocket v0.1.0 â€” Initial Public Release

## Release overview

RecoPocket is a **static recompilation framework** for the Neo Geo Pocket Color. Rather than
emulating the console's hardware at runtime, it re-implements the TLCS-900/H CPU and the NGPC
system layer in portable C, then translates cartridge software into native code through a static
lifter. The result is a cartridge-specific native executable that runs the original game logic
as compiled machine code.

This is the project's initial public release.

**Project ownership and authorship:** the project was conceived, directed and is owned by
Christian Kincaid. Agent assistance does not confer project authorship or decision authority.

RecoPocket is distributed under the MIT License; see `LICENSE`.

---

## What this release provides

### Two distributions

| Package | Contents |
|---|---|
| `RecoPocket-v0.1.0-windows-x64.zip` | The static lifter (`recomp.exe`), the framework source, the build scripts, and the project documentation â€” everything needed to generate native code and build a cartridge player. |
| `RecoPocket-v0.1.0-source.zip` | The complete tracked source tree: CPU, hardware, runtime, frontend, lifter, build configuration, unit tests, hardware/audio/link verification fixtures, and the engineering reports. |

**Neither package contains cartridge or BIOS content.** You must supply your own legally
acquired images. See *Distribution requirements* below.

### The supported workflow

RecoPocket is not a universal ROM loader. There is no single executable that runs any
cartridge. The supported workflow is:

```
your BIOS image ----> recomp.exe ----> build/gen_bios/*.c --+
                                                             +--> clang --> <cartridge>.exe
your cartridge ---> recomp.exe ----> build/gen/<cart>/*.c --+
```

Every cartridge gets its own executable, compiled from your own image. See `QUICKSTART.md`
for the tested procedure.

---

## Current capabilities

### TLCS-900/H CPU

The CPU core is implemented in C, together with a decoder, a disassembler and an interpreter.
The instruction set is verified by a known-answer suite and by differential cross-checks
against an independent model of the ALU.

### Static lifter and native block emitter

`src/recomp/lift.c` discovers basic blocks in a ROM or BIOS image and emits one C function per
block. The lifted code is compiled into the player executable and dispatched at run time.

### Guest hardware

The NGPC system layer is implemented from the vendor and community documentation: interrupt
controller, timers, micro DMA, watchdog, real-time clock, analogue-to-digital converter, video
timing, K2GE graphics, T6W28/PSG sound and the Z80 sound CPU.

### Native player

A Win32 player with waveOut audio, scalable presentation, a menu bar, and persistent
configuration. It runs the recompiled cartridge at the guest's own frame rate.

### Controller support

Keyboard, XInput and DirectInput all resolve to a single guest button mask. XInput has been
verified against physical hardware; see *Known limitations*.

### Link transport

A TCP link cable between two instances, hardened in RP-WP02, with ordered-stream verification
under real socket backpressure in both directions.

### Verification infrastructure

Eleven registered CTest targets, an independent source-manifest verifier, a transport parity
fixture, and hardware, controller and audio verification fixtures.

---


## Engineering highlights

- **TLCS-900/H implementation** â€” 145 known-answer vectors, 80 state-count checks and 11,871
  execution checks pass.
- **Native static recompilation** â€” the lifter emits native C for BIOS and cartridge blocks;
  the release player executes millions of native blocks per minute of gameplay.
- **Guest hardware** â€” 227 hardware-model checks pass, covering the system layer including the
  serial channel.
- **Arithmetic cross-checking** â€” 4,500,000 and 7,400,764 cross-checked ALU comparisons with
  zero mismatches.
- **Graphics and sound** â€” K2GE (41 checks), Z80 (73 checks) and PSG (24 checks) suites pass.
- **Audio pacing** â€” a sustained-playback defect in which the host paced the guest slightly
  faster than the guest ran, producing periodic audible hitches, was diagnosed, fixed and locked
  behind a new invariant test.
- **Player hardening** â€” configuration persistence, save integrity and atomic replacement,
  cartridge-bound saves, and a menu that reflects host state.
- **Link transport** â€” 18 transport fixtures and bidirectional 10,000-message stream tests pass.

---

## Verification summary

All results below were reproduced against the release revision tagged `v0.1.0`.

| Suite | Result |
|---|---|
| `kat` (known-answer vectors) | 145/145 |
| `cyc` (state counts) | 80/80 |
| `exec2` (execution) | 11,871/11,871 |
| `alu_xcheck` | 4,500,000 checks, 0 mismatches |
| `alu_xcheck2` | 7,400,764 checks, 0 mismatches |
| `hw_test` (hardware model) | 227 checks, 0 failures |
| `k2ge_test` | 41 checks, 0 failures |
| `z80_test` | 73 checks, 0 failures |
| `psg_test` | 24 checks, 0 failures |
| `host_tests` (configuration, save, input) | 119 checks, 0 failures |
| `audio_pacing_test` | 10/10 |
| **CTest total** | **11/11** |
| Transport parity fixtures | 18/18 |
| Bidirectional 10,000-message streams | PASS |

**Audio qualification.** A full 600-second sustained run of the release player reported **0
dropped frames and 0 underruns**, queued exactly 600.000 s of audio, and paced at 59.951 Hz
â€” the guest's own frame rate. The drop guard that previously fired roughly every three
minutes no longer triggers.

**Guest invariance.** Framebuffer digests at 60, 300 and 600 frames are identical before and
after the audio fix (`E7F9D08F`, `490D488C`, `AD3184E2`), and the block-execution counts are
unchanged.

---


## Known limitations

These are real and unresolved. They are stated plainly rather than minimised.

### Hardware fidelity

**Hardware conformance of the RecoPocket model itself is not established.** The framework
implements the guest hardware from documentation, and that implementation is verified against
the documentation and by model-level tests â€” but the *physical console* has not been
electromagnetically or behaviourally compared against RecoPocket. The UART timing reading is
reported from a datasheet rather than verified against a page image, and the clock-tree and
prescaler question remains open. A register behaviour may differ from real hardware in ways
this test suite cannot detect.

### Guest scheduling

The host paces the guest at the guest's own frame rate, 59.95023662 Hz, computed from the
documented clock. This is not a claim of cycle-exact host synchronisation.

### Link timing and compatibility

The transport is verified on loopback TCP only. No physical-cable timing measurement exists.
The framework disconnects far below the upstream-documented 300 ms one-way limit. **Linked
gameplay acceptance is not claimed** â€” `Crush Roller` does not complete its handshake, and the
cause is open.

### Audio verification

Audio is verified through **host-side** counters: samples dropped by the host, and underruns
counted when the guest has not yet produced enough. The waveOut device does not expose its own
hardware underrun status, so a device-side underrun cannot be distinguished directly from host
queue exhaustion by this measurement alone. Both host-side counters are zero over a
600-second run. The owner additionally confirmed by ear that the pacing hitch no longer occurs;
that assessment was "acceptable", not a waveform-verified result.

### Unsupported toolchains

**MSVC is not supported.** The sources use GCC/Clang extensions such as
`__attribute__((weak))` that the MSVC C compiler rejects. Use clang with the GNU MinGW driver,
or GCC.

### Platform support

**Windows x64 only.** The player, the build scripts and the test suites were developed and
verified on Windows x64. No Linux, macOS or console port is provided, and the Windows-specific
host code (waveOut, Win32, XInput, DirectInput) is not abstracted for other platforms.

### Physical controller testing coverage

Only the **XInput** path was verified against physical hardware (an Xbox 360 Controller for
Windows, `VID_045E&PID_028E`): detection, D-pad, A button and release were all confirmed.
The **DirectInput** backend is implemented and unit-tested but was **not** exercised against
physical hardware â€” no arcade stick, and no pad that XInput does not expose, was available.
The analog stick, the POV hat, and controller disconnect/reconnect were likewise not tested on
hardware.

### Physical hardware validation

Beyond the controller above, **no physical NGPC hardware was used** during this release
qualification. The absence of hardware access is not evidence that the implementation is
correct, and it is not evidence that it is incorrect.

### Other open items

- No claim of complete library compatibility.
- The configuration file offers binding editing rather than a click-to-bind dialog.
- The device-selection menu stores a device by index, so a device that changes order between
  sessions may resolve differently.
- The player pauses the guest while the window is minimised.
- `ngpc_digest` remains labelled legacy/partial.

---

## Getting started

1. Install **clang with the GNU MinGW driver** and **Python 3.8+**.
2. Extract `RecoPocket-v0.1.0-windows-x64.zip`.
3. Put your BIOS image in `roms\BIOS\` and your cartridge image in
   `roms\Neo Geo Pocket Color\`.
4. Follow `QUICKSTART.md` â€” every command in it was tested against this package.

**Playing a game.** Recompile the cartridge into a player, then put the player, the BIOS and
the cartridge in one folder and **double-click the player**. It finds the two images next to
itself and starts the game - no shortcut, no command line, no fixed folder layout. The file
names do not matter, and the save file is written next to the cartridge image.

```
python tools\build_all.py recompiler
python tools\build_all.py bios
python tools\build_all.py cart "Last Blade"
python tools\build_all.py player "Last Blade"
```

The full source is in `RecoPocket-v0.1.0-source.zip` if you want to read, modify or
rebuild the framework itself.

---

## Distribution requirements

**Users must provide their own legally acquired cartridge and BIOS images.** No cartridge or
BIOS content is included in either distribution, and neither is any generated code derived
from them.

The framework redistributes only its own source and its own tools. Third-party documentation
held in the development directory (vendor CPU books, chip datasheets, a captured community
wiki) is the property of its respective owners and is **not** redistributed; the
development tree contains bibliographic references to it instead.

---

## Attribution

**Project ownership and authorship:** the project was conceived, directed and is owned by
Christian Kincaid. Agent assistance does not confer project authorship or decision authority.

RecoPocket is released under the MIT License. The Neo Geo Pocket Color is a product of SNK.
RecoPocket is an independent reimplementation and is not affiliated with, endorsed by, or
sponsored by SNK or any other party. The framework is built from published documentation
about the console's hardware.

See `LICENSE` for the full licence text.


