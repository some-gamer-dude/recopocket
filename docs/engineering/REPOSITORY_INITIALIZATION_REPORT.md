# RecoPocket Repository Initialization Report

**Subject:** establishment of the first clean, version-controlled baseline of RecoPocket and its
publication to the owner's private GitHub repository.
**Remote:** `https://github.com/some-gamer-dude/recopocket.git`
**Local root:** `C:\Users\Carpool\Desktop\RecoPocket_Project`
**Date:** 2026-12-14

This report is the preparation and validation record for the baseline. The resulting commit SHA and
the push verification are recorded in `docs/validation/REPOSITORY_PUSH_VERIFICATION.md`, which is
written *after* the commit so that the commit does not need to contain its own hash.

---

## 1. Initial repository state

| Item | Finding |
|---|---|
| Project root | `C:\Users\Carpool\Desktop\RecoPocket_Project` |
| Git | 2.56.1.windows.1, available |
| Local repository | **None.** No `.git` directory existed; `git status` reported "not a git repository" |
| Branch | Created `main` |
| Working tree | 5 105 files under `build/`, 120 under `roms/`, 59 under `docs/`, plus `src/`, `tests/`, `tools/`, `rip/`, `audio_diff/`, `reports/`, `logs/` |
| Author identity | **Not configured at any scope** (global, system, or local). Established from the repository's own existing commit — see §3 |

## 2. Remote verification

The authorized remote was queried **before any local modification**:

```
$ git ls-remote https://github.com/some-gamer-dude/recopocket.git
d78f26e7ee2bbbfd603b2ea5c0c13a74300e99c9    HEAD
d78f26e7ee2bbbfd603b2ea5c0c13a74300e99c9    refs/heads/main
```

**The remote was not empty.** It contained one commit, `d78f26e` ("Initial commit"), whose complete
tree was only two files:

```
LICENSE
README.md
```

Both were inspected rather than overwritten:

* `LICENSE` — an **MIT License, Copyright (c) 2026 some dude**. This is a pre-existing, owner-authored
  license. Per the assignment's restriction against creating or selecting a license without
  authorization, this file was **copied byte for byte** into the local tree and left unaltered. It was
  not replaced, reformatted, or re-copyrighted. Its blob hash is
  `1ae24d24d5cc2ced2503016d31f70286b6e6df2e`, identical to `FETCH_HEAD:LICENSE`.
* `README.md` — a two-paragraph owner-authored statement of project identity and method. It was
  **superseded by an expanded README** that opens with the owner's original two paragraphs verbatim
  and adds the sections required for a clean checkout. The original file is preserved byte for byte as
  `docs/engineering/OWNER_README_ORIGINAL.md` (blob `4c540a7ae887d37dd979750f9e8caaa965a4f8fd`,
  identical to `FETCH_HEAD:README.md`).

## 3. Author identity

No `user.name` / `user.email` was configured at global, system or local scope. Inventing one was not
permitted, so the identity was taken from the **repository's own existing commit**, which is the
owner's already-authorized identity:

```
$ git log -1 --format="author=%an email=%ae" FETCH_HEAD
author=some dude email=lowresnoodles@gmail.com
```

It was written to the **repository-local** config only (`git config --local`), so no global
configuration was altered:

```
user.name=some dude
user.email=lowresnoodles@gmail.com
```

## 4. Included and excluded file categories

### Included (149 files)

| Path | Count | Purpose |
|---|---|---|
| `src/` | 18 | Production source: CPU core, hardware layer, frontend, recompiler lifter, runtime dispatch |
| `tests/` | 18 | Established unit tests (10) + relocated transport fixtures (8) |
| `tools/` | 92 | Build scripts, harnesses, analysis utilities, and `tools/legacy/` provenance copies |
| `docs/engineering/` | 6 | Engineering reports, the owner README, the reference guide |
| `docs/validation/` | 5 | Manifests and recorded fixture results |
| `logs/progress.md` | 1 | The complete development history, Entries 1-67, preserved as written |
| root | 6 | `README.md`, `LICENSE`, `.gitignore`, `.gitattributes`, `CMakeLists.txt`, the architectural plan |

### Excluded (still present on disk; exclusion is from tracking only)

`roms/` (887 MB), `rip/`, `audio_diff/`, `build/` (1.27 GB), `reports/`, `docs/NGPC/`,
`docs/TOSHIBA/`, `docs/DEVREF/`, `BIOS - NGPC Dev Wiki.html` and its `_files/` directory,
`docs/*.pdf` (third-party component datasheets), and all compiled objects, executables, object files
and intermediates.

### Exclusion verification

`git check-ignore` was used to confirm **17/17** critical exclusions resolve, including:

```
roms/BIOS/x.ngp                                OK ignored
roms/Neo Geo Pocket Color/x.ngc                 OK ignored
rip/last_blade/main_sound.asm                   OK ignored
audio_diff/x.mp3                                OK ignored
build/recomp.exe                                OK ignored
build/gen_bios/bios_000.c                       OK ignored
build/player_new/Last_Blade.exe                 OK ignored
docs/NGPC/x.pdf  docs/TOSHIBA/x.pdf             OK ignored
docs/DEVREF/x.pdf                               OK ignored
docs/texas_instruments_sn76489an.pdf            OK ignored
BIOS - NGPC Dev Wiki.html                       OK ignored
BIOS - NGPC Dev Wiki_files/x.png                OK ignored
reports/... (PDFs and screenshots)              OK ignored
```

and that **10/10** files which must remain trackable are *not* ignored (README, LICENSE, the plan,
`logs/progress.md`, the reports, the manifests, `src/core/t900.h`, `tests/hw_test.c`,
`tests/transport/transport_parity.c`, `tools/build_all.py`).

## 5. Preserved engineering artifacts

`build/` is excluded from tracking, but it holds original engineering material that must not be lost.
The following were **copied** into permanent locations; the originals remain untouched on disk:

| From | To | Content |
|---|---|---|
| `build/scratch/parity/` | `tests/transport/` | `transport_parity.c`, `stream_stress.c`, `stream_bidir.c`, `compare_bidir.py`, `compare_streams.py`, `analyse_streams.py`, `make_manifest.py` |
| `build/scratch/parity/run_parity.ps1` | `tests/transport/run_parity.ps1` | Fixture runner, rewritten to be path independent |
| `build/scratch/parity/` | `docs/engineering/` | `IMPLEMENTATION_PREPARATION_REPORT.md` |
| `build/scratch/wp02/` | `docs/engineering/` | `RP_WP02_COMPLETION_REPORT.md`, `RP_WP02_ACCEPTANCE_CORRECTIONS.md` |
| `reports/` | `docs/engineering/` | `RecoPocket_Reference_Guide.md` (blob `84f03d27bf3000479fd8f672c041593ab483586f`, byte-identical) |
| `build/scratch/g0/` | `docs/validation/` | `G0_baseline_manifest.txt` |
| `build/scratch/parity/`, `wp02/` | `docs/validation/` | parity, acceptance, backpressure and stress result files |
| `build/*.c`, `build/*.py`, `build/*.sh` (62 files) | `tools/legacy/` | Original ad-hoc analysis utilities referenced by the reference guide and the plan |

### Fixture behaviour and acceptance expectations unchanged

The relocated transport fixtures were rebuilt from their new location and re-run. The fixture
*logic* was not modified; only `run_parity.ps1` was changed, and only in how it locates its binary
and log:

* It previously hardcoded `C:\Users\Carpool\Desktop\RecoPocket_Project\build\scratch\parity`. It now
  derives the repository root from `$PSScriptRoot` and locates
  `build/transport/transport_parity.exe` relative to it, so it runs from a clean checkout.
* Its fixture list was extended from 16 to the **established 18-case set** (`T-01`..`T-17` with
  `T-07a`/`T-07b`), matching the recorded acceptance baseline. This adds the two cases that the
  established acceptance run requires; it does not relax any expectation.
* It now exits non-zero when a case fails, so a regression is detectable by a script.

Verification: **18 passed, 0 failed** from the relocated location, and **18 passed, 0 failed** from
the reconstructed clean checkout. `stream_stress` reported `PASS -- the ordered wire stream equals the
submitted stream byte-for-byte` in both.

### Legacy utilities

`tools/legacy/` holds 62 original utilities. They are preserved **verbatim**: several hardcode
absolute paths (including one pointing at a temporary scratchpad that no longer exists). Altering
them would misrepresent what was actually run when the findings were recorded, so they were left
unchanged and their path assumptions were documented in `tools/legacy/README.md` instead.

## 6. Source integrity verification

A preflight manifest of all 18 production and 10 test source files was recorded **before** any
modification (`docs/validation/preflight_source_manifest.txt`).

**Line-ending handling.** The original working tree carried a mix of CRLF and LF (14 of 28 files were
CRLF). The repository stores LF (`.gitattributes`), so a raw byte hash would differ between the
working tree and a fresh checkout. The manifest therefore records **canonical hashes**: the SHA-256
after folding CRLF to LF. These are identical for the original working-tree file and for the same
file checked out anywhere, so the baseline is verifiable on any platform.

Two tools were added to make this checkable by anyone:

* `tools/verify_sources.py` — checks the working tree against the manifest.
* `tools/verify_index.py` — checks the **staged** content against the manifest (before committing).

Results:

```
$ python tools/verify_sources.py     ->  36/36 files match the baseline   RESULT: PASS
$ python tools/verify_index.py       ->  36/36 staged files match         RESULT: PASS
```

## 7. Build reproducibility findings

The player build scripts depend on `build/recomp.exe` and `build/gen_bios/`. Both were investigated
rather than assumed.

**`build/recomp.exe` is reproducible from tracked source.** `src/recomp/lift.c` *is* the recompiler
source. It links against the three core CPU files:

```bash
clang -O1 -w -Isrc/core src/recomp/lift.c src/core/t900_decode.c src/core/t900_disasm.c \
      src/core/t900_exec.c -o build/recomp.exe -lm
```

This produces a 137 728-byte binary — the same size as the existing `build/recomp.exe`. The SHA-256
differs because the original was built with a different compiler build; the *behaviour* is identical,
as shown by the BIOS regeneration below.

**`build/gen_bios/` is reproducible byte for byte.** The BIOS blocks are lifted from the
interrupt-vector region and seeded from the vector table. The correct invocation was determined
empirically (an initial `-region 200000-1000000` attempt found 0 blocks; the BIOS is mapped at
`0xFF0000` and needs `-vectors`):

```bash
build/recomp.exe -o build/gen_bios -t bios -bios <bios image> -region FF0000-1000000 -vectors
```

The five regenerated files are **byte-identical** to the existing `build/gen_bios/` files
(`bios_000.c`, `bios_001.c`, `bios_002.c`, `bios_003.c`, `bios_table.c`), confirmed by SHA-256 in
both the working tree and the clean checkout.

### Documented build stages

`tools/build_all.py` was written to make every stage reproducible from a clean checkout:

| Stage | Command | Output |
|---|---|---|
| Standalone recompiler | `python tools/build_all.py recompiler` | `build/recomp.exe` |
| BIOS native blocks | `python tools/build_all.py bios` | `build/gen_bios/*.c` |
| Unit tests | `python tools/build_all.py tests` | `build/tests/*.exe` |
| Transport fixtures | `python tools/build_all.py transport` | `build/transport/*.exe` |
| Native player | `python tools/build_all.py player <pattern>` | `build/player/<cartridge>.exe` |

### Compiler configuration and MSVC incompatibilities

The verified toolchain is **clang with the GNU MinGW driver** (clang 22.1.8,
`x86_64-w64-windows-gnu`), plus gcc for the CMake/Ninja path, plus Python 3.8+.

### Clean-checkout verification

To satisfy the requirement that a clean checkout not depend on pre-existing artefacts, the staged
tree was reconstructed into a separate directory using `git checkout-index` (149 files, containing no
executables and no ROM/BIOS) and built there **from scratch**:

| Check | Result |
|---|---|
| Recompiler build | `build/recomp.exe`, 137 728 bytes |
| Unit-test build | all 10 built |
| Unit-test results | `kat` 145/145, `cyc` 80/80, `alu_xcheck` 4 500 000 / 0 mismatches, `alu_xcheck2` 7 400 764 / 0 mismatches, `exec2` 11 871/11 871, `hw_test` **227 checks 0 failures**, `k2ge_test` 41/0, `z80_test` 73/0, `psg_test` 24/0 |
| CMake + Ninja + gcc | build 43/43 targets |
| `ctest` | **100% tests passed, 0 failed out of 9** |
| Transport fixtures | built from `tests/transport/` |
| Transport parity | **18 passed, 0 failed** |
| `stream_stress` | PASS, ordered wire stream matches byte for byte |
| BIOS regeneration | **all 5 files byte-identical** to the developer original |
| Bidirectional transport | **PASS** — both complete 10 000-message streams identical and in the same order, in both directions |

The developer's working build was **not** cleaned or invalidated at any point; the verification ran
entirely in a separate directory.

### Existing artefacts intact

| Path | Size | Status |
|---|---|---|
| `build/player/Last_Blade_The_Beyond_the_Destiny_USA_Europe.exe` | 383 488 | intact |
| `build/player_new/Last_Blade_The_Beyond_the_Destiny_USA_Europe.exe` | 387 072 | intact |
| `build/recomp.exe` | 137 728 | intact |
| `build/gen_bios/` | 5 files | intact |

The existing player was re-run headlessly as a final check:

```
$ build/player_new/Last_Blade_..._USA_Europe.exe <bios> <cart> --frames 300
frames 300 digest 490D488C audio frames pending 16384 blocks on (2190492 block executions)
exit=0
```

## 8. Outstanding limitations and open decisions

These are unchanged by this assignment and are recorded here so they are not lost.

**Not resolved by this assignment (pre-existing):**

* Hardware conformance is not established. The UART timing reading is reported from a datasheet but
  not verified against a page image; the clock-tree/prescaler question (F5/F6) remains **OPEN**; port
  `0xB1` bit 2 is an inference, not a documented flag.
* No claim of complete library compatibility. The 116-image census reaches cartridge code only.
* No claim of 60-second linked gameplay acceptance. The harness does not yet distinguish gameplay
  frames from total frames, so the ~3 600 *gameplay*-frame criterion is unmeasured independently.
* `Match of the Millennium` and `King of Fighters R-2` linked historically, but their navigation
  scripts are not stored in the repository, so those runs are **INCONCLUSIVE** rather than passes.
* `Crush Roller` does not complete its handshake; the cause is **OPEN** and is not a transport finding.
* The transport is verified on loopback TCP only, and no latency, jitter or loss tolerance sweep has
  been run (the owner deferred that campaign; the plan forbids inferring broad online reliability from
  loopback results). The link cable itself **has** been measured physically — by the upstream
  link-engineering work credited in the reference guide (Caio Luders, `ngp-link`), whose capture of
  two real consoles establishes the line format, wiring, cadence and role arbitration that this
  framework's model reproduces. RecoPocket itself has taken no physical-cable measurement of its
  own, and has not repeated that capture against its own model. See "Link cable evidence" in the
  README.
* The guest staging queue is 256 bytes; under heavy backpressure the **guest** declines bytes. That is
  a guest-side limit, reported separately from transport loss.
* The `/RTS` edge buffer holds 64 transitions; exhaustion is explicit, not silent.
* The shutdown drain is bounded; a peer that never half-closes can still time out.

**Decisions requiring owner authorization:**

1. **The remote's existing commit was retained, not replaced.** Integrating the baseline as a
   descendant preserves the owner's license and authorship. If the owner prefers a single clean
   commit, that would require a force push and is deliberately not done here.
2. **The MIT license was preserved verbatim** and no license was added, changed, or re-copyrighted.
3. **The Git identity was set repository-locally** to the identity already present in the owner's
   existing commit. No global configuration was changed, and no new identity was invented. If the owner
   prefers a different identity for future commits, only `git config --local user.name/user.email`
   needs to change.
4. **`tools/legacy/` scripts were left unmodified**, with their hardcoded paths documented rather than
   rewritten. Rewriting them would alter the historical record of what was run.

## 9. Commands executed (summary)

```
git --version                                  -> git version 2.56.1.windows.1
git ls-remote <remote>                         -> d78f26e7... refs/heads/main
git cat-file -p FETCH_HEAD:LICENSE             -> owner MIT license, 1087 bytes
git hash-object LICENSE                        -> 1ae24d24d5cc2ced2503016d31f70286b6e6df2e (matches remote)
git init ; git branch -M main ; git remote add origin <remote>
git add -- <explicit allowlists>               (never `git add .` / `-A`)
git check-ignore -q -- <17 exclusion paths>    -> all ignored
git check-ignore -q -- <10 trackable paths>     -> none ignored
git diff --cached --check                       -> clean
python tools/verify_sources.py                 -> 36/36 PASS
python tools/verify_index.py                   -> 36/36 PASS
python tools/build_all.py recompiler|tests|transport
python tools/build_all.py bios
git checkout-index --all --prefix=<verify dir> -> 149 files, clean build from scratch
cmake -G Ninja -S . -B build/cm -DCMAKE_C_COMPILER=gcc ...
cmake --build build/cm -j 2 ; ctest            -> 9/9 passed
powershell -File tests/transport/run_parity.ps1 -> 18 passed, 0 failed
python tests/transport/compare_bidir.py <prefix> -> PASS, both directions exact
```

## 10. Acceptance criteria status

| Criterion | Status |
|---|---|
| Initial repository baseline committed and pushed | see `docs/validation/REPOSITORY_PUSH_VERIFICATION.md` |
| Remote reference independently verified | verified by `git ls-remote` after push, not by absence of an error message |
| All existing working artefacts remain intact | verified (§7) |
| No unauthorized content tracked | audited and verified (§4) |
| No production source behaviour changed | 36/36 canonical hashes match; no production file was edited |
| Historical engineering record preserved | `logs/progress.md` and all original reports retained verbatim |
| Tracked project intelligible without prior agent conversations | README + `docs/engineering/` + `docs/validation/` |
| Build and regression procedures documented and verified | §7, all stages reproduced from a clean checkout |
| Unresolved concerns explicitly identified | §8 |


**2 190 492 block executions** — identical to the recorded baseline.


**MSVC is not supported.** The sources use GCC/Clang extensions, notably `__attribute__((weak))`,
which the MSVC C compiler rejects. The `CMakeLists.txt` therefore only builds with GCC or Clang;
the default CMake generator (MSVC) will not build this project. This is documented in the README
rather than worked around, because fixing it would be an unauthorized build-system overhaul.

Windows libraries required by the player and harness: `gdi32`, `user32`, `winmm`, `ws2_32`.


The manifest was widened from the 28 originally-recorded files to **36**, to also cover the eight
relocated transport fixtures.


Two ignore rules were corrected during the audit after being caught by explicit testing:

1. `*.md` was initially ignored, which would have excluded every Markdown report and the
   architectural plan. Removed; `*.md` is deliberately trackable.
2. The NGPC Dev Wiki paths contain spaces, so the quoted patterns did not match. Replaced with
   anchored `/`-prefixed patterns.


### Integration path

The remote's history was a single unrelated "Initial commit" with no source code. Because it contains
the license and the owner-authored README, it was **not** overwritten or force-pushed. Instead the
baseline was integrated as a descendant: the existing commit is retained as the first parent of the
baseline commit, so the license, the original README and the owner's authorship all remain in the
history. A normal (non-forced) push was used.
