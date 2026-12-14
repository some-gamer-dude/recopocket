# Legacy analysis utilities

These are the original ad-hoc analysis and disassembly helpers that were developed under
`build/` during the early stages of the project. They are preserved here verbatim so that the
development history and the findings they produced remain reproducible.

**They are historical artifacts, not a supported toolchain.** Several of them are single-purpose
scripts written against a specific scratch directory at a specific time. They are kept unchanged on
purpose: altering them would misrepresent what was actually run when the findings were recorded.

## Path assumptions

Some scripts hardcode absolute paths. These are **not** bugs to be fixed here; they are recorded
below so a future reader knows what to change if they want to re-run one:

| Script | Hardcoded path | Note |
|---|---|---|
| `hitall.py`, `xall.py`, `cb81.py` | `C:\Users\Carpool\AppData\Local\Temp\claude\s\076131840772\scratchpad\ngpcdis` | points at a temporary scratchpad that no longer exists; the scripts will need their own disassembly directory before they will run |
| `lbscan.py` | `C:\Users\Carpool\Desktop\RecoPocket_Project` | `os.chdir` into the project root |
| `asmrange.py` | `C:\Users\Carpool\Desktop\RecoPocket_Project\rip\last_blade\z80_driver.asm` | reads a cartridge-specific disassembly, which is **not** tracked (see the repository policy on `rip/`) |

The remaining scripts in this directory take their inputs from the command line or from the current
working directory and need no change.

## What *is* a supported toolchain

For anything that must be re-run or relied upon, use the maintained entry points instead:

* `tools/build_all.py` — builds the recompiler, the BIOS blocks, the unit tests, the transport
  fixtures and the native player.
* `tests/transport/run_parity.ps1` — runs the 18-case transport parity suite.
* `tools/link_nav.c` — the link navigation harness.
* `tools/link_pair_test.c` — the paired link-instance test.

The scripts here are retained for provenance, not as a build dependency.
