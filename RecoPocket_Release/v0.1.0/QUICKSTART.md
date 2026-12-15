# RecoPocket v0.1.0 — Quick Start

This is the tested path from a fresh extraction to a running game.
Every command below was executed against this exact package during release
qualification.

## 1. What you need

| Requirement | Detail |
|---|---|
| OS | Windows x64 (Windows 10 or later) |
| Compiler | **clang** with the GNU MinGW driver (`x86_64-w64-windows-gnu`). MSVC is **not** supported. |
| Python | 3.8 or later |
| Cartridge | **Your own** legally acquired `.ngc` image |
| BIOS | **Your own** legally acquired `.ngp` image |

Nothing copyrighted is included in this package. You must supply the cartridge and
BIOS images yourself.

Check the compiler:

```
clang --version
```

It must report the `x86_64-w64-windows-gnu` target. If it reports an MSVC target,
install clang with the MinGW driver.

## 2. Extract

Extract the ZIP anywhere. The layout is:

```
RecoPocket/
  recomp.exe            the static lifter
  src/                  framework source (CPU, hardware, runtime, frontend)
  tools/                build scripts
  docs/                 engineering reports and validation evidence
  CMakeLists.txt        optional alternative test build
  LICENSE, README.md
```

You can use a path containing spaces; the build scripts were qualified with one.

## 3. Put your own cartridge and BIOS in place

Create these two folders next to `recomp.exe`:

```
mkdir roms\BIOS
mkdir "roms\Neo Geo Pocket Color"
```

Copy your BIOS image into `roms\BIOS\` and your cartridge image into
`roms\Neo Geo Pocket Color\`.

The scripts look for the **first** `.ngp` under `roms\BIOS\` and match cartridges by
name under `roms\Neo Geo Pocket Color\`.

## 4. Build the lifter

```
python tools\build_all.py recompiler
```

Produces `build\recomp.exe`.

## 5. Generate the native code

The BIOS and the cartridge are each recompiled to native C code.

```
python tools\build_all.py bios
```

Produces `build\gen_bios\*.c` (5 files).

```
python tools\build_all.py cart "Last Blade"
```

Produces `build\gen\<cartridge>\*.c`. Replace `"Last Blade"` with part of your
cartridge's filename.

## 6. Build the native player

```
python tools\build_all.py player "Last Blade"
```

Produces `build\player\<cartridge>.exe`.

This step requires step 5 to have been run for that cartridge, and step 4's BIOS
blocks to be present. If the BIOS blocks are missing the script stops with a clear
message rather than producing a player that interprets the BIOS instead of
recompiling it.

## 7. Play it

**Put three files in one folder and double-click the player:**

| File | What it is |
|---|---|
| `build\player\<cartridge>.exe` | the player you just built |
| your BIOS image (`.ngp`) | the console firmware |
| your cartridge image (`.ngc`) | the game |

The player looks for the `.ngp` and the `.ngc` **in the folder it is sitting in** and
boots with them. The file names do not matter, and no particular folder layout is
required. The save file is written next to the cartridge image, so keep the three files
together.

Two instances for link play: give each its own folder with the same three files, then
use **Link ▸ Host session** on one and **Link ▸ Join session** on the other.

## 8. Configure

The player writes its configuration to `%APPDATA%\RecoPocket\recopocket.cfg` on exit
(for example `C:\Users\<you>\AppData\Roaming\RecoPocket\recopocket.cfg`). You can also
open the menu while running:

| Key | Action |
|---|---|
| Arrows | D-pad |
| `Z` | A |
| `X` | B |
| `Enter` | Option |
| `P` | Power (auto-pressed at start) |
| `Esc` | Quit |
| `F5` | Reset |
| `F11` | Fullscreen |
| `[` / `]` | Volume down / up |

Controller support: XInput pads are detected automatically. DirectInput is
implemented and unit-tested but was not exercised against physical hardware — see
*Known limitations* in `docs/engineering/PLAYER_RELEASE_HARDENING_REPORT.md`.

## 9. Saves

The player writes `<cartridge>.ngc.sav` next to your cartridge image, and only if the
cartridge's flash actually changed. The save is bound to its cartridge: a save from a
different cartridge is refused and left in place. Legacy headerless saves are still
read.

## 10. The command line, if you prefer it

The BIOS and cartridge may also be passed explicitly. Options may appear before,
between or after the file arguments; the order does not matter:

```
build\player\<cartridge>.exe "roms\BIOS\<your bios>.ngp" "roms\Neo Geo Pocket Color\<your cartridge>.ngc"
```

---

## Troubleshooting

**`No BIOS image found under roms/BIOS/`** — the BIOS is not where the script expects
it. Check step 3.

**`No generated BIOS blocks found under build/gen_bios/`** — run step 5 before step 6.

**`lift failed`** — the lifter could not read or analyse the image. Confirm the file is
a genuine `.ngc` / `.ngp` and that the path is correct.

**The player reports `blocks off`** — the native blocks were not linked in. Re-run step
5 and step 6 in order.

**The player reports that it found no cartridge** — it was launched with no arguments
and found no `.ngp` or `.ngc` beside the executable. Put the BIOS and the cartridge in
the same folder as the player.

**The player reports "no audio device"** — the run continues without sound. Check that
Windows has a working playback device.
