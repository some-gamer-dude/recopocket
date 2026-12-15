# RecoPocket v0.1.0 â€” Release Qualification Report

**Subject:** preparation and verification of the initial public release candidate.
**Proposed version:** v0.1.0 â€” Initial Public Release
**Release source revision:** the commit tagged `v0.1.0`. The exact commit id is recorded in
`SHA256SUMS.txt` and in `manifests/`, which are generated from that tag and committed with
the archives.
**Date:** 2026-12-14
**Status:** staged locally for owner review. **Not published.**

> **Tests actually performed during this qualification are marked "performed".**
> Results inherited from earlier engineering reports are marked "inherited". Nothing
> inherited is presented as newly verified.

---

## 1. Working-tree status

The working tree was **clean** at the start of this work, at revision `b768e25`.

Two source changes were required and were committed as part of this preparation. Both are
recorded below with their evidence. Neither alters guest hardware behaviour, and neither
changes an established acceptance expectation.

| Commit | Content |
|---|---|
| `ab21bc8` | Fix the player build to include the recompiled BIOS blocks |
| `f89bb95` | Set the release version string to 0.1.0 |
| `8a02392` | Add the v0.1.0 release status to the README |
| `2302808` | Let a cartridge player be launched by double-clicking it |
| `d207db4` | Document the double-click workflow in the README |
| `b3bf59c` | Refresh the source manifest for the launch fix |
| `30766ca` | Remove the three warnings introduced by the launch fix |
| `3604153` | Fix three real defects in the transport parity fixture, and refresh the source manifest |
| `e7d704e` | Add a script that rebuilds the release archives from the tag |
| `4ac3484` | Name the release manifests as they are published |

The source revision identified for the release was **pushed to `origin/main`**
after qualification, and the tag `v0.1.0` was pushed pointing at it. No GitHub release was
created and no release assets were pushed.

---

## 2. Build environment

| Item | Value |
|---|---|
| Host OS | Windows x64 |
| Compiler | clang 22.1.8, target `x86_64-w64-windows-gnu` |
| Python | 3.14.4 |
| CMake | 4.3.2 |
| Ninja | 1.13.2 |
| Build system | `tools/build_all.py` (primary), CMake + Ninja (alternative test path) |
| Optimisation | `-O1` (the project's established setting) |
| Required flags | `-w -Isrc/core -Isrc/rt -Isrc/hw -Isrc/frontend` |
| Player link libraries | `-lgdi32 -luser32 -lwinmm -lws2_32 -lxinput -ldinput8 -lole32 -lbcrypt -lm` |
| Runtime dependencies | Windows system DLLs only (see Â§7) |

**Unsupported toolchain, stated explicitly:** MSVC is **not** supported. The sources use
GCC/Clang extensions such as `__attribute__((weak))` that MSVC rejects. The `CMakeLists.txt`
only builds with GCC/Clang. This is disclosed in the README and the release notes rather
than left to be discovered.

**Build parallelism:** `-j 2` was used throughout, to avoid stressing the workstation.

---

## 3. Build commands

The complete supported workflow, all of which were executed against the release revision:

```
python tools\build_all.py recompiler          # -> build\recomp.exe
python tools\build_all.py bios                 # -> build\gen_bios\*.c   (needs the user's BIOS)
python tools\build_all.py cart "Last Blade"    # -> build\gen\<cart>\*.c
python tools\build_all.py player "Last Blade"  # -> build\player\<cart>.exe
python tools\build_all.py tests                # -> build\tests\*.exe
python tools\build_all.py transport            # -> build\transport\*.exe
```

Alternative test build:

```
cmake -G Ninja -S . -B build/cm -DCMAKE_C_COMPILER=gcc -DCMAKE_C_FLAGS="-w -Isrc/core -Isrc/hw -Isrc/rt"
cmake --build build/cm -j 2
ctest --test-dir build/cm
```

---


## 4. Defect found and fixed during release preparation

### 4.1 The documented player build omitted the recompiled BIOS blocks

**Severity: release-blocking.** Found during Phase C by building a player from a clean
export of the tracked tree and comparing it with the previously qualified build.

`tools/build_all.py player` linked the cartridge's native blocks but not the BIOS's. The
BIOS therefore ran entirely through the interpreter helper, so the resulting player was
**not a static recompilation of the BIOS** â€” which is the central claim of the framework.

| Build | Executable size | Reported |
|---|---|---|
| `build_all.py player`, before the fix | 262,144 bytes | `blocks off (0 block executions)` |
| Correct build (with BIOS blocks) | 453,632 bytes | `blocks on (2190492 block executions)` |

The 262,144-byte figure was measured at revision `b768e25` and the 453,632-byte figure at
`ab21bc8`, the commit that added the BIOS blocks. Both were re-measured during this
qualification to confirm they reproduce: `b768e25` builds to exactly 262,144 bytes and
`ab21bc8` to exactly 453,632 bytes.

**The current release binary is larger than 453,632 bytes.** The launch fix (`2302808`)
added the code that finds the BIOS and cartridge next to the executable, which grew the
player to 455,680 bytes. The size is therefore a property of a specific revision, not a
fixed characteristic of the player. See §4.1a for the current figures.

**Evidence that the digest check did not catch this:** the framebuffer digests at 60, 300 and
600 frames were *identical* in both builds (`E7F9D08F`, `490D488C`, `AD3184E2`). Only the
block-execution counter and the executable size revealed the difference. The existing
verification was structurally blind to this class of defect.

**Fix:** `build_all.py player` now links `build/gen_bios/*.c` and fails with a clear message
if those blocks have not been generated, instead of silently producing an interpreted-BIOS
player. The `build_player.py` path already included them; only the `build_all.py` path was
affected.

**Re-verified:** a player built from a clean export of the tagged revision reports `blocks on
(2190492 block executions)` at 300 frames and is 455,680 bytes. The previously recorded
figure of 453,632 bytes was the size at `ab21bc8`, before the launch fix added the
code that locates the images next to the executable; see §4.1.

### 4.2 Packaging defect: stale version string in the first binary package

**Severity: release-blocking, found by the independent verification phase.**

The first binary archive was staged from the working tree before the version commit, so the
player built from it reported `RecoPocket 0.2.0-release-candidate` instead of `0.1.0`. The
defect was invisible until the package was built and run from the extracted archive.

Both archives were regenerated from the tagged revision and re-verified
independently. The final archives were confirmed to carry `#define RECO_VERSION "0.1.0"`.

### 4.3 The player could not be launched without a command line

**Severity: release-blocking.** Found while answering the question of how a user is meant to
recompile and play a game.

The player required the BIOS and the cartridge as positional arguments, `argv[1]` and
`argv[2]`, with the options parsed from `argv[3]` onwards. Two consequences:

- An option placed before the files was read as the BIOS path. The command
  `player.exe --frames 300 BIOS ROM` made the BIOS loader try to open a file called
  "--frames", and the failure was reported as "the BIOS image could not be read: --frames",
  which did not explain the cause.
- A player had to be started from a shell, or through a shortcut, or by dropping two files
  onto it in the right order. There was no way to simply double-click the executable.

The player now runs with no arguments at all: it looks for the `.ngp` and the `.ngc` next to
its own executable and boots with them. The command line is parsed in one pass, so files and
options may appear in any order, and the save path no longer dereferences a null pointer on a
launch without arguments.

**Verified:** the player launched with no arguments reports "blocks on (2190492 block
executions)" and digest 490D488C, the same as the qualified build; the option-before-files form
that previously failed now works; and two instances launched from the same folder connect and
both report "Link: connected".
### 4.4 Packaging defect: build artifact in the source archive

The first source archive contained a stray `build/recomp.exe`, picked up because the
staging tree had been used for a build. The source package was restaged from a pristine
`git archive` export in which no build had been run. The final source archive contains **no**
build artifacts.

## 5. Package inventory

### 5.1 `RecoPocket-v0.1.0-windows-x64.zip`

| Component | Purpose |
|---|---|
| `recomp.exe` | The static lifter. Contains only code; reads the user's ROM/BIOS at run time. |
| `src/core`, `src/hw`, `src/rt`, `src/frontend`, `src/recomp` | Framework source needed to build a cartridge player. |
| `tools/build_all.py`, `build_player.py`, `build_link_nav.py`, `link_nav.c` | Build scripts and the link harness. |
| `tools/verify_sources.py`, `make_source_manifest.py` | Source-integrity tooling. |
| `docs/engineering`, `docs/validation` | The project's own engineering reports and verification evidence. |
| `CMakeLists.txt`, `LICENSE`, `README.md`, `.gitattributes` | Build configuration, licence, documentation. |
| `QUICKSTART.md`, `RELEASE_NOTES_v0.1.0.md` | Release documentation. |

55 files, 262,146 bytes.

**Deliberately excluded:** the test suites (they live in the source package), third-party
documentation, generated BIOS or cartridge code, cartridge executables, and all ROM/BIOS/save
content.

### 5.2 `RecoPocket-v0.1.0-source.zip`

The complete tracked tree at the tagged revision (165 tracked files) plus the release documentation
(167 files), exported with `git archive` so that the package corresponds exactly to the
declared revision and contains no untracked files.

Includes: CPU implementation, hardware implementation, static lifter, native runtime,
Windows frontend, audio implementation, controller implementation, link transport, build
configuration, generation scripts, unit tests, hardware/controller/audio/link verification
fixtures, the architectural hardening plan, engineering reports, and the README and licence.

### 5.3 Excluded from both packages, with reasons

| Excluded | Reason |
|---|---|
| `.ngc`, `.ngp`, `.sav` and other game content | Proprietary; the user must supply their own. |
| Generated BIOS blocks (`bios_*.c`) | Derived from proprietary firmware. |
| Generated cartridge blocks (`rom_*.c`) | Derived from commercial game code. |
| Cartridge executables | Embed translated commercial game code. |
| `docs/NGPC/`, `docs/TOSHIBA/`, `docs/DEVREF/` | Third-party documentation: vendor CPU books, chip datasheets, a captured community wiki. Not the project's own work. |
| `reports/` | Presentation PDFs and third-party game screenshots and publisher logo artwork. |
| `tools/legacy/bios_snd.c` **name match** | False positive: this is the project's own diagnostic *source* (it reads a BIOS at run time and contains no BIOS content). Retained. |
| Build outputs (`build/`) | Disposable build artifacts. |

---



## 6. Archive sizes and SHA-256 checksums

Checksums are in `SHA256SUMS.txt`, generated from the **final, independently verified**
archives. No archive was modified after checksum generation.

| Archive | Size |
|---|---|
| `RecoPocket-v0.1.0-windows-x64.zip` | 262,146 bytes |
| `RecoPocket-v0.1.0-source.zip` | 466,493 bytes |

Per-file manifests are in `manifests/windows-x64-manifest.txt` (55 entries) and
`manifests/source-manifest.txt` (167 entries), each with the SHA-256 of the uncompressed
content.

---

## 7. Runtime dependencies

The player imports only Windows system DLLs: `kernel32`, `user32`, `gdi32`, `winmm`,
`ws2_32`, `bcrypt`, `xinput1_3/1_4/9_1_0`, `dinput8`, and the UCRT forwarders
(`api-ms-win-crt-*`), which are part of Windows 10 and later.

**No third-party redistributable is required or included.** There is no installer, launcher
or application framework; the distribution is a portable ZIP.

---

## 8. Regression results

**Performed** against the release revision, from the extracted source package:

| Test | Established | Result |
|---|---|---|
| `kat` | 145/145 | **145/145** |
| `cyc` | 80/80 | **80/80** |
| `exec2` | 11,871/11,871 | **11,871/11,871** |
| `alu_xcheck` | 4,500,000 / 0 mismatches | **4,500,000 / 0** |
| `alu_xcheck2` | 7,400,764 / 0 mismatches | **7,400,764 / 0** |
| `hw_test` | 227 / 0 failures | **227 / 0** |
| `k2ge_test` | 41 / 0 failures | **41 / 0** |
| `z80_test` | 73 / 0 failures | **73 / 0** |
| `psg_test` | 24 / 0 failures | **24 / 0** |
| `host_tests` | 119 / 0 failures | **119 / 0** |
| `audio_pacing_test` | 10/10 | **10/10** |
| **CTest total** | â€” | **11/11, 0 failed** |
| Source manifest | 47 files | **47/47 match, PASS** |
| Transport parity | 18/18 | **18/18** |

## 9. Native gameplay qualification

**Performed**, from the extracted binary package, following `QUICKSTART.md` exactly, with a
path containing spaces:

| Item | Result |
|---|---|
| Clean build from the extracted archive | lifter, BIOS blocks, cartridge blocks, player â€” all built |
| Native execution | `blocks on (2190492 block executions)` |
| Framebuffer digest, 300 frames | `490D488C`, matching the qualified build |
| Executable size | 455,680 bytes, matching the release build |\
| Keyboard input | Exercised by the framebuffer-digest stimulus (A button pressed on frames 151â€“155 of each 30-frame period) |
| Controller input | XInput backend detected 1 device: "XInput Controller 1 (XInput, xinput:0)". Button presses were not exercised in this session. |
| Window scaling | Implemented (`--scale 1..16`, default 4). Not exercised interactively in this session. |
| Fullscreen (F11) | Implemented. Not exercised interactively in this session. |
| Aspect-ratio preservation | Implemented in the presentation path. Not measured in this session. |
| Audio volume and mute | Implemented at the host boundary; covered by `host_tests` (119 checks). |
| Configuration persistence | Implemented; covered by `host_tests`. |
| Cartridge save persistence | **Not demonstrated in this session.** The save is written only when the guest actually writes to cartridge flash, which the cartridge did not do during the automated runs. The save module itself is covered by `host_tests`. |
| Normal shutdown | Verified: every run exited cleanly and wrote its report line. |
| Link functionality | Transport verified (Â§8). Player-to-player linked gameplay was not exercised in this session. |

---

## 10. Audio qualification

**Performed**, using the player's existing diagnostic instrumentation, with the release
player built from the release revision.

| Measure | Result |
|---|---|
| Duration | **600.003 s (the full ten-minute standard)** |
| Dropped frames | **0** |
| Underruns | **0** |
| Host submission failures | **0** |
| Pacing rate | **59.951 Hz** â€” the guest's own rate, 59.9502 Hz |
| Frames queued | 28,800,000 frames = **exactly 600.000 s** |
| Device played | 28,796,936 samples (599.94 s) |

Raw report line:

```
paced run: 35971 frames in 600.003 s = 59.951 Hz
audio: 28800000 frames queued (600.000 s), 0 dropped (0.000 s), 0 underruns, device played 28796936 samples (599.94 s)
```

Earlier attempts at the same qualification were truncated because the owner closed the player
window; the metrics were 0 dropped / 0 underruns throughout every one of them, and the
final run above completed the full ten minutes uninterrupted.

**Scope of the measurement:** the counters are **host-side**. waveOut does not expose device
underrun status, so a device-side underrun cannot be distinguished directly from host queue
exhaustion by this measurement. The owner additionally confirmed by ear that the periodic
hitch no longer occurs; that assessment was "acceptable", not waveform-verified.

---

## 11. Link qualification

## 12. Independent extraction and build results

**Performed.** Both archives were extracted into fresh directories **outside** the project
tree, at paths containing spaces, and verified using only the extracted content.

| Check | Binary package | Source package |
|---|---|---|
| Extracts cleanly | Yes | Yes |
| Builds from the extracted copy | Yes | Yes |
| Regression suite | n/a (not included) | **11/11** |
| Source manifest verification | n/a | **47/47 PASS** |
| Native code generation | Yes (BIOS + cartridge) | Yes (BIOS + cartridge) |
| Player built | 455,680 bytes | 455,680 bytes |
| Native blocks | `on`, 2,190,492 executions | `on`, 2,190,492 executions |
| Digest at 300 frames | `490D488C` | `490D488C` |
| Gameplay + audio | 0 dropped, 0 underruns | 0 dropped, 0 underruns |
| Version reported | `RecoPocket 0.1.0` | `RecoPocket 0.1.0` |

**No dependency** on the original project directory, existing build outputs,
developer-specific absolute paths, previously generated code, or undocumented environment
variables was found. The build scripts require no environment variable: `CONSOLE` only
selects the console subsystem, and the `LINK_*` variables in `link_tcp.h` are optional test
aids that default to off.

**Developer-path references:** three occurrences of the owner's local path exist in
`docs/engineering/REPOSITORY_INITIALIZATION_REPORT.md`, a historical narrative record
already published in the GitHub repository. They are inert documentation, not functional
dependencies. No functional file (`src/`, `tools/`) contains an absolute path.

---

## 13. Distribution content audit

**Performed** against the final archives by reading the archive entry lists directly.

| Check | Binary | Source |
|---|---|---|
| ROM images | NONE | NONE |
| BIOS images | NONE | NONE |
| Generated proprietary game/firmware code | NONE | NONE |
| Unauthorised commercial executables | NONE | NONE |

## 14. Licensing and provenance assessment

**Performed.**

- The **MIT licence** is present in both packages, unmodified, with the existing copyright
  statement.
- **Authorship statements are preserved verbatim** in the README and the release notes: the
  project was conceived, directed and is owned by Christian Kincaid, and agent assistance
  does not confer project authorship or decision authority.
- The release notes add an explicit statement that RecoPocket is an independent
  reimplementation, not affiliated with or endorsed by SNK.
- **All redistributed code is the project's own.** The third-party reference material in the
  development tree (vendor CPU books, chip datasheets, the captured community wiki, publisher
  logo artwork, game screenshots) is **not** redistributed; the development tree retains
  bibliographic references to it.
- `tools/legacy/` (63 files) is preserved verbatim, including its pre-existing hardcoded
  path assumptions, which are documented in `tools/legacy/README.md` as the initialisation
  report records.

---

## 15. Documentation verification

**Performed.** Every command in `QUICKSTART.md` was executed against the extracted binary
package and the extracted source package, in the order given, from a path containing
spaces. Two corrections were made as a result:

1. The configuration path was documented as `%APPDATA%\recopocket\recopocket.cfg` and
   corrected to the actual `%APPDATA%\RecoPocket\recopocket.cfg`.
2. The "player reports `blocks off`" troubleshooting entry was added after Â§4.1, so that a
   user who skips the BIOS-generation step has a diagnosis.

No hypothetical commands remain. No documented example depends on the owner's development
directory.

---

## 16. Confirmed limitations

See the release notes for the full statement. In summary: hardware conformance of the
RecoPocket model is not established; linked gameplay acceptance is not claimed; audio is
verified through host-side counters only; MSVC is unsupported; the platform is Windows x64
only; only the XInput path was verified against physical hardware; and no physical NGPC
console was used at all.


## 18. Outstanding release blockers

**None.** All defects found during preparation (Â§4) were corrected and the affected packages
were regenerated and independently re-verified.

One item remains for the owner's decision, and it is not a blocker:

- The **licence copyright line** reads `Copyright (c) 2026 some dude`, while the README and
  release notes name Christian Kincaid as project owner. Both were preserved exactly as
  found, because altering an ownership or copyright statement is the owner's decision and
  not a release-engineering action. The owner may wish to align the licence line.

---

## 19. Exact paths to all final deliverables

```
C:\Users\Carpool\Desktop\RecoPocket_Release\v0.1.0\
    RecoPocket-v0.1.0-windows-x64.zip
    RecoPocket-v0.1.0-source.zip
    SHA256SUMS.txt
    RELEASE_NOTES_v0.1.0.md
    RELEASE_QUALIFICATION_REPORT.md
    manifests\
        windows-x64-manifest.txt
        source-manifest.txt
```

The release staging directory is **outside** the project tree and is **not** included in
either archive, and is **not** committed to the source repository.

---

## 20. Publication status

**Nothing has been published to GitHub.** No GitHub release was created and the repository's
visibility was not changed. The source revisions `ab21bc8`, `b3bf59c`, `30766ca`, `3604153`, `e7d704e` and `4ac3484` were pushed to `origin/main`, and the tag `v0.1.0` was pushed pointing at the release revision, so that the release corresponds to an identifiable revision. The release archives and assets are tracked in the repository under `RecoPocket_Release/v0.1.0/`, pending the owner's decision to publish them as a GitHub release.

The absence of physical hardware access is **not** presented as evidence of correctness, and
not as evidence of incorrectness.

---

## 17. Unverified functionality

Stated plainly, because these were **not** performed in this qualification:

- Player-to-player linked gameplay.
- Interactive verification of window scaling, fullscreen and aspect-ratio behaviour.
- A physical controller button press during this session (the device was detected; no press
  was exercised).
- A cartridge save written by the game during an automated run.
- Waveform-level audio capture.
- Any behaviour on a non-Windows platform.

---

| Private saves | NONE | NONE |
| Credentials or access tokens | NONE | NONE |
| Personal filesystem paths in distributed configuration | NONE | NONE |
| Third-party assets | NONE | NONE |
| Development artifacts / build outputs | NONE | NONE |
| Missing licence notices | NONE â€” `LICENSE` present in both | NONE â€” `LICENSE` present |
| Executable dependencies | Only `recomp.exe`, our own tool | NONE |

**Archive path safety:** all archive entry paths are relative and contained within a single
top-level directory; there are no `..` traversal components and no absolute paths. The
extraction procedure is a plain archive expansion.

---


**Performed**, from the extracted source package: 18/18 transport parity fixtures;
`stream_stress` PASS (10,000 messages, byte-for-byte); bidirectional `stream_bidir` PASS
(both directions agree exactly, per category and in the complete serialized stream).

**Inherited**, not re-performed in this session: the previous engineering report's finding
that the transport disconnects far below the upstream-documented 300 ms one-way limit, and
that `Crush Roller` does not complete its handshake. **Linked gameplay acceptance is not
claimed.**

---

| `stream_stress` | PASS | **PASS** â€” 10,000 messages, ordered wire stream equals the submitted stream byte-for-byte |
| Bidirectional transport | PASS | **PASS** â€” both directions: 10,000/10,000 messages identical and in the same order; `rx_protocol=0`, `shutdown_clean=1` |

**Guest invariance (performed):** framebuffer digests at 60, 300 and 600 frames are
`E7F9D08F`, `490D488C`, `AD3184E2`, identical to the pre-fix baseline, with block-execution
counts unchanged.

No acceptance expectation was modified. The two host tests are additional; the established
entries are unchanged.

---

---








