# RecoPocket — Reference Guide
Neo Geo Pocket Color static recompiler. State as of 2026-12-11. Figures are measured results of the project's own test tools unless marked inferred, unverified or not modelled.

## 1. Status summary

| Area | State |
| --- | --- |
| TLCS-900/H decoder, ALU, interpreter, disassembler | Complete; verified (section 12) |
| Lifter / C emitter / block runtime | Complete; verified (section 12) |
| System bus, interrupts, timers, micro DMA, watchdog, RTC, ADC, | Implemented |
| input, video timing, flash cartridge, Z80 sound CPU, T6W28 PSG and |  |
| DAC rendering to 48 kHz stereo |  |
| K2GE renderer (160 x 152, per scanline) | Implemented; 41 unit checks; frames inspected visually (no reference frames) |
| BIOS boot and cartridge hand-off | 116 / 116 ROMs reach cartridge code |
| Timers 4/5 capture registers, software capture, TFF4–6, double buffer | Implemented; 20 unit checks |
| Serial channel 0 (UART, /RTS-/CTS) and TCP link cable | Implemented; 15 unit checks; two Last Blade instances complete the identity exchange (Entry 34) |
| Win32 player (window, keyboard, waveOut audio, pacing, flash | Implemented (src/frontend, tools/ |
| persistence, recompiled-block build, link options) | build_player.py); audible output not verified |
| Settings persistence beyond cartridge flash, controller input, CMake | Not implemented / not run |
| run |  |

## 2. Source map

| Path | Content |
| --- | --- |
| src/core | t900.h, t900_decode.c, t900_exec.c, t900_disasm.c, t900_alu.h (decoder, ALU, interpreter, disassembler) |
| src/recomp/ | Lifter and C emitter (recomp.exe) |
| lift.c |  |
| src/rt | t900_rt.h, rt_dispatch.c (register/memory helpers, block table, dispatcher) |
| src/hw | ngpc.c/.h (system layer), k2ge.c/.h (renderer), z80.c/.h (sound CPU), psg.c/.h (T6W28 and DAC synthesis) |
| tests | kat, cyc, exec2, alu_xcheck, alu_xcheck2, dref, z80_test, hw_test, k2ge_test, psg_test |
| tools | coverage, build_player.py, link_pair_test, audio_dump, z80_image, z80_trace, z80dis.py, lb_track.py, psg_audio_diff.py, boot_sys, frame_dump, mode_cmp (+ mode_cmp_all.py), difftest, difftest_bios, dis, scan, lift_all.py, spec_check.py, opmap |
| docs | DEVREF (developer reference), NGPC (CPU books, TMP95C265/CS64 datasheet, Z80 and misc.), TOSHIBA (TMP95C061B catalogues) |
| src/frontend | win32_main.c (player), link_tcp.h (link cable over TCP) |
| rip | last_blade: sound driver, instrument and song tables, track decoder output (INDEX.txt) |
| logs/ | Development log, Entries 1–34 |
| progress.md |  |

Build: all sources are compiled by hand with clang (no CMake run). Example: clang -O1 -Isrc/core -Isrc/rt -Isrc/hw tools/boot_sys.c src/hw/ngpc.c src/hw/k2ge.c src/hw/z80.c src/hw/psg.c src/rt/rt_dispatch.c src/core/t900_decode.c src/core/t900_disasm.c src/core/t900_exec.c -o build/boot_sys.exe

## 3. Memory map (as implemented)

| Range | Content |
| --- | --- |
| 0x000000–0x0000FF | Internal I/O (TMP95C061 SFR and NGPC registers) |
| 0x004000–0x006FFF | Work RAM, 12 KiB |
| 0x007000–0x007FFF | Z80 shared RAM, 4 KiB |
| 0x008000–0x00BFFF | K2GE registers, colour RAM, OAM, tilemaps, tile RAM |
| 0x200000–0x3FFFFF | Cartridge chip 0 (up to 2 MiB); chip 1 at 0x800000 for 4 MiB images |
| 0xFF0000–0xFFFFFF | BIOS, 64 KiB; vector table 0xFFFF00 and later |

Internal I/O registers used by the model

| Address | Register | Address | Register |
| --- | --- | --- | --- |
| 0x20 | TRUN (prescaler bit 7, timers 0–3 bits 0–3, timer 4/5 bits 4/5) | 0x70–0x7A | Interrupt priority registers (22 channels) |
| 0x22, 0x23, 0x26, | TREG0, TREG1, TREG2, TREG3 | 0x7C–0x7F | Micro DMA start vectors 0–3 |
| 0x27 |  |  |  |
| 0x24 / 0x25 / 0x28 | T01MOD / TFFCR / T23MOD | 0x80 | Clock gear (CPU only) |
| 0x38 / 0x48 | Timer 4 / timer 5 mode | 0x90–0x9B | RTC (date/time, alarm) |
| 0x60 / 0x6D | ADC result / ADC mode | 0xA2 | DAC data write (sample output) |
| 0x6E / 0x6F | WDMOD / WDCR | 0xB0 / 0xB1 0xB8, 0xBA, 0xBC | Buttons / power-button and sub-battery status Z80 control (0x55 start, 0xAA stop) / Z80 NMI / comm byte |

## 4. CPU core

- TLCS-900/H, 24-bit address space. State count per instruction follows the CPU reference Appendix A/B/C; interpreter and emitted code share the same tables. Verified 80 / 80 state-count checks.

- Time unit of the model: the CPU state at 6.144 MHz (the source constant FC_HZ is the state clock, not a verified oscillator frequency). Basis: developer reference cycle counts, e.g. the VBlank window of about 3.94 ms = about 24,200 cycles (47 lines × 515), and the stated CPU frequency of 384 kHz–6.144 MHz across the clock gear.

- Unreconciled: the Toshiba datasheets (TMP95C061B, TMP95CS64F) define state = 2 / fc (160 ns minimum instruction and 640 ns per 2-byte micro DMA at 25 MHz, i.e. 80 ns state). If that generic relation holds for the NGPC, a 6.144 MHz state rate means fc = 12.288 MHz, and the datasheet prescaler formula φT1 = 8 / fc would give 4 states (0.651 μs), which Faselei! excludes (finding F6). The NGPC prescaler therefore does not follow the generic formula with that fc, or the state rate is not 6.144 MHz. The oscillator frequency and the state/prescaler relation are not given by any provided document; the model uses the state count of the CPU reference (relative costs are unaffected) and the prescaler base of F6 (φT1 = 128 states). The absolute scale of states to seconds rests on the developer reference only.

- Not defined by the provided documents and therefore chosen by the implementation: divide-by-zero result registers, saved PC for an illegal opcode, results of flags marked X in Appendix B, numeric LDC codes (implemented DMAS 0x00+4n, DMAD 0x10+4n, DMAC 0x20+4n word, DMAM 0x22+4n byte, INTNEST 0x3C; BIOS uses CR10/14, 20/24/28/2C, 22/26).

- Instruction RETD d16 (opcode 0x0F) returns and then adds the sign-extended d16 to XSP, per the developer reference table.

## 5. Lifter, emitter, runtime

- Recursive descent from seeds (cartridge start address at header 0x1C, BIOS reset vector, vector table 0xFFFF04– 0xFFFF7F, call table 0xFFFE00–0xFFFEFF, direct jump/call/DJNZ targets). One C function per basic block returning the next PC. Addresses without a block fall to the interpreter.

- Helper instructions (executed through the interpreter helper): MUL, MULS, DIV, DIVS, MULA, MINC/MDEC, LDC, RLD, RRD, BS1F/BS1B, MIRR, RETI, LDI/LDD/LDIR/LDDR, CPI/CPD/CPIR/CPDR. All others are emitted natively.

- Lift results: BIOS 1,112 blocks, 3,484 instructions (3,441 native + 43 helper), 0 undefined. 116 ROMs: 121,669 blocks, 423,563 instructions (418,292 native + 5,271 helper), 6 undefined (inline data after CALL 0x200DED in one title); 585 generated C files compile with 0 errors.

- Interrupt and cycle-budget checks occur between blocks; hardware timing granularity is block-level. Indirect jumps/ calls, RAM-resident code (0x6000, 0x6E00) and inline data run through the interpreter.

## 6. Interrupts and micro DMA

| Vector | Source | Vector | Source | Vector | Source |
| --- | --- | --- | --- | --- | --- |
| 0x20 | NMI (power button) | 0x48 | INTT2 | 0x64 | INTTX0 |
| 0x24 | INTWD (watchdog) | 0x4C | INTT3 | 0x68 | INTRX1 |
| 0x28 | INT0 (RTC alarm) | 0x50–0x5C | INTTR4–INTTR7 | 0x6C | INTTX1 |
| 0x2C | INT4 (VBlank) | 0x40 | INTT0 (TI0 / HBlank) | 0x70 | INTAD |
| 0x30 | INT5 (Z80 signal) | 0x44 | INTT1 | 0x74–0x80 | INTTC0–INTTC3 |
| 0x34, 0x38 | INT6, INT7 | 0x60 | INTRX0 |  |  |

- 22 maskable channels with 3-bit priority fields (0x70–0x7A); acceptance when level ≥ IFF; equal level: smaller vector first; NMI and INTWD above all levels.

- Micro DMA: all modes and sizes, counter mode, INTTC chaining, state cost per datasheet. Start vectors at 0x7C– 0x7F.

- VBlank interrupt (INT4) requires 0x8000 bit 7; the TI0 pulse (timer 0 input, HBlank) requires 0x8000 bit 6.

## 7. Timers, prescaler, watchdog, RTC, ADC

- Prescaler input is fc/4 into a 9-bit divider: φT1 = 8/fc, φT4 = 32/fc, φT16 = 128/fc, φT256 = 2048/fc (datasheet). The prescaler base clock fc is 384 kHz fixed per the developer reference, independent of the clock gear: φT1 =

### 20.83 μs, φT4 = 83.33 μs, φT16 = 333.3 μs, φT256 = 5.333 ms. In system ticks the multiplier on the datasheet

ratios is 16 (ngpc_set_prescale_unit; 0 = default, 1 = ratios at 6.144 MHz).

- Timers 0–3 8-bit and 16-bit modes, cascade, TFFCR flip-flops 1 and 3; timers 4/5 compare (capture, TI4/TI6, PWM/PPG double buffering not modelled). Timer 3 matches raise the Z80 interrupt (inferred; one interrupt per match in the model).

- Timer 0 input TI0: one pulse per visible line (timer 0 counts the rising edge).

- Watchdog: period from WDMOD (216, 218, 220, 222 system ticks in the model); expiry raises INTWD.

- RTC at 0x90–0x9B: one-second tick; alarm compare on hour/minute (register meaning inferred from BIOS use, unverified). ADC: conversion 160 states; battery value 0x3A0 (inferred); the BIOS needs ≥ 0x200.

## 8. Video timing and K2GE

### 8.1 Timing

515 CPU states per line; 199 lines per frame (0x8006 reset value 0xC6 = last line index; value clamped to ≥ 152); 152 visible lines; VBlank from line 152 (0x8010 bit 6); 6,144,000 / (515 × 199) = 59.95 frames per second. Reading 0x8008 returns the time remaining on the current line ((515 − line state) / 4: 128 at line start, 0 at line end, every line); 0x8009 current line.

### 8.2 Registers (0x8000 +)

| Offset | Function | Basis |
| --- | --- | --- |
| 0x00 | bit 7 VBlank IRQ enable, bit 6 HBlank (TI0) enable | Developer reference |
| 0x02– | Window X, Y, width, height. Inside: x ∈ [X, X+W), y ∈ [Y, Y+H); outside drawn with the | Developer reference; ares agrees |
| 0x05 | window/border colour. Documentation notes full screen may be 160/152 or 159/151 (edge inclusivity unverified) |  |
| 0x06 | Last line index | Developer reference |
| 0x10 | bit 6 VBlank status | Developer reference |
| 0x12 | bit 7 LCD inversion (applied to every output pixel), bits 2–0 border colour index (colour RAM 0x83F0) | Developer reference |
| 0x20, | Position offset PO.H/PO.V: applied to sprites only | Deviation, see 11 (F10) |
| 0x21 |  |  |
| 0x30 | bit 7: 0 = plane 1 in front, 1 = plane 2 in front | Developer reference; ares agrees |
| 0x32– | Plane 1 X/Y, plane 2 X/Y scroll, 8-bit, wrap at 256 | Developer reference; ares agrees |
| 0x35 |  |  |
| 0x100– | Monochrome palette registers (compatibility mode) | Developer reference |
| 0x117 |  |  |
| 0x118 | Background control; enabled only when bits 7–6 = 10; colour index = bits 2–0 into colour RAM 0x83E0 | Developer reference (ares enables on bit 6 only; not adopted) |
| 0x7E2 | Mode: bit 7 = 1 compatibility (mono) tables, 0 = K2GE colour; writable by BIOS code only | Developer reference ("do not modify"); BIOS-only write is ares-referenced, unverified |

### 8.3 Memory areas

| Area | Layout |
| --- | --- |
| Colour RAM 0x8200– | 256 entries, 12-bit 0x0BGR, 4-bit component expanded ×17. Sprites 0x8200, plane 1 0x8280, plane 2 0x8300, compat |
| 0x83FF | sprite 0x8380, compat plane 1 0x83A0, compat plane 2 0x83C0, background 0x83E0, window 0x83F0. Odd-byte high nibble reads 0. |
| OAM 0x8800 | 64 objects × 4 bytes: tile, flags, x, y. Flags: bit 7 H-flip, bit 6 V-flip, bits 4–3 priority (0 hidden, 1 behind both planes, 2 between planes, 3 in front), bit 2 H-chain, bit 1 V-chain, bit 0 tile bit 8. Palette number at 0x8C00+n (low 4 bits). Chained object x/y are relative to the previous object. |
| Tilemaps 0x9000 | 32 × 32 entries of 16 bits: bit 15 H-flip, bit 14 V-flip, bit 13 mono palette select, bits 12–9 palette, bits 8–0 tile. |
| (plane 1), 0x9800 |  |
| (plane 2) |  |
| Tile RAM 0xA000 | 8 × 8 tiles, 2 bits per pixel, 16 bytes per tile, leftmost pixel in the high bits; index 0 transparent for sprites and planes. |

### 8.4 Compositing order (back to front)

background; sprite priority 1; rear plane; sprite priority 2; front plane; sprite priority 3; outside-window override (x range and y range). Among sprites the lowest-numbered opaque sprite pixel wins and decides both colour and priority (ares- referenced, not in the documentation; unverified). Colour index: native = layer × 0x40 + palette × 4 + pixel; compatibility = 0xC0 + layer × 0x10 + select × 8 + (mono register & 7) (ares-referenced, unverified).

## 9. Z80 sound CPU

- Z80 core: documented instruction set including CB/DD/ED/FD, block operations, IM 0/1/2, NMI; 3.072 MHz (1 Z80 T-state = 2 CPU states).

- Z80 view: 0x0000–0x0FFF shared RAM; 0x4000 / 0x4001 PSG write ports (rendered by psg.c; 0x4001 = left and tones, 0x4000 = right and noise); 0x8000 comm byte (mirrors 0xBC); a write to 0xC000 raises INT5 on the main CPU. Main side: 0xB8 (0x55 start/reset, 0xAA stop), 0xBA NMI, 0xBC comm.

- The BIOS start of cartridge waits on RAM 0x6DA2 bit 7, set by the INT5 handler after the Z80 driver signals; the Z80 core is required for hand-off. DAC writes (0xA2) are recorded by the model.

## 10. Cartridge, BIOS boot, input

- Header: 0x00–0x1B licence string, 0x1C start address, 0x20 catalogue number (16-bit), 0x22 sub-number, 0x23 mode (0 mono, 0x10 colour), 0x24–0x2F title. Library: 115 colour, 1 mono.

- Flash: AMD command set (autoselect, program, block/chip erase) at command addresses 0x5555 / 0x2AAA; autoselect +0 = 0x98, +1 = device (0xAB 4 Mbit, 0x2C 8 Mbit, 0x2F 16 Mbit). Basis: BIOS routines FF751D / FF7530 / FF30F8 and the developer reference; not in the datasheet. Image changes available through ngpc_cart_image / ngpc_cart_dirty; persistence to disk not implemented.

- Reset path ends in HALT at 0xFF1127 / 0xFF1128 (power-off wait); the power-button NMI wakes it. Port 0xB1 (verified against the BIOS debounce loop at FF1A5D–FF1A67): bit 0 = power button (1 released, 0 pressed), bit 1 = sub-battery OK (must be 1), bit 2 = 1. After the NMI the BIOS samples bit 0 about 40 times and shuts down if it reads 1; the press must be held (the tools hold it 40 frames).

- First boot runs setup screens (language, clock) and needs button input; the settings are held in RAM only. The normal BIOS main loop waits at 0xFF35E7. Battery check reads ADC result 0x60.

## 11. Findings register

| ID | Finding | Result |
| --- | --- | --- |
| F1 | NgpCraft disassembler comparison (its decoder vs this decoder over all 116 ROMs) | 423,212 of 423,563 verified instruction lengths agree; 0 length disagreements; 18 printed as db by it (MINC2, MDEC2, BS1F); 333 at positions off its instruction boundaries (sweep desynchronisation). Its claims on LINK frame size ≥ 5 and adc W,B are contradicted by retail code; none adopted. |
| F2 | Byte pattern CB 81 | Flagged 1,365 times in 101 ROMs. 3,000-frame runs with a varied button script (Entry 31): 156 addresses executed, 258 in lifter-reached code not executed, 951 not reached (775 of them more than 1 KiB from any lifter-reached instruction). No hangs. Silicon defect of the CB register forms not modelled. |
| F3 | Port 0xB1 semantics | Bit 1 = 0 produced the "sub battery dead" message; corrected to (power ? 0 : 1) \| 2 \| 4. Power must be held (F4). |
| F4 | BIOS power hold | A one-line power pulse released before the debounce loop finished sent the BIOS to shutdown; holding 40 frames gives the real first boot. |
| F5 | Prescaler base clock | Literal ratio at 6.144 MHz (φT1 = 1.302 μs; source: unsourced external text) made Faselei! (Japan, Europe) fail: timer 2 with TREG2 = 6 on φT1 fires every 7.8 μs; its interrupt routine (about 140 states, one 8-bit PCM sample to the DAC at 0xA2 per interrupt) leaves the main loop one instruction per interrupt (2,189 of each over 3 frames), the watchdog expires 44 times and the BIOS powers off. With fc = 384 kHz (developer reference) φT1 = 20.83 μs, timer 2 runs at 8 kHz and the title runs 3,220 frames with 0 watchdog expiries. Census 116 ROMs: literal base 5 flagged (Faselei! × 2, Neo Turf Masters Beta, Pusher Program, Hanabi), 384 kHz base 3 flagged (Neo Turf Masters Beta, Pusher Program, Hanabi); of these, Hanabi is not a failure (F11). |
| F6 | Timer 2 / timer 3 setup of Faselei! and the base-clock conflict | T23MOD = 0x05 (both timers on φT1, 8-bit independent), TREG2 = 6, TREG3 = 0x62 (98), T01MOD = 0x0C, TREG0 = 1, TREG1 = 0xBB. TRUN 0x88 at frame 1481 (prescaler + timer 3), 0x8C at 1760 (+ timer 2), 0x84 at 1801 (timer 3 stopped). TREG3 = 0x62 on φT1 with TFFCR 0xB0 and T23MOD 0x05 is also the setting of the other titles measured (Puyo Pop, SNK vs. Capcom: The Match of the Millennium). Periods at 384 kHz: timer 2 8 kHz, timer 3 match 490 Hz; at 6.144 MHz: 128 kHz and 7.84 kHz. Conflict: the developer reference states φT1 = 20.83 μs (table and the example's own comment) and also "about 7,800 IRQ/s" for TREG3 = 0x62; 98 × 20.83 μs gives 490/s, so the reference contradicts itself. Both timers share one prescaler, so one φT1 applies. Status: provisionally resolved, pending hardware verification (implementation kept at 384 kHz). Basis: Faselei!'s timer-2 routine (about 140 states per interrupt) requires 6 × φT1 > 22.8 μs, i.e. φT1 > 3.8 μs, which excludes 1.302 μs (and 0.651 μs); the 7,800 figure is therefore not attainable and is treated as an error in the reference (it equals 1 / (98 × |

### 1.302 μs)). The Z80 interrupt routine at 0x38 measured in three titles is 45 T-states, so a

490 Hz tick is serviceable. The Z80 routine's execution cost shows a 490 Hz tick is serviceable, not that it is the intended frequency. No document or physical measurement confirms the timing. F7    Clock gear                 Faselei! runs with gear register 0x80 = 0 (full speed). Neither provided Toshiba datasheet describes a clock gear; only the developer reference does. The model scales CPU states only; prescaler, video, RTC, watchdog and Z80 stay on the fixed clock. F8    Neo Turf Masters           Retail version runs (3,220 frames, 0 expiries). The Beta file differs in 2,212 bytes: 2,196 (World) (En,Ja) (Beta)     in the save area 0x3E0000–0x3E0AFF (retail holds a saved game, Beta erased) and 16 single bytes at 256-byte-aligned offsets, each +1 (bit 0 set). Only the byte at 0x20AC00 matters: retail 0x0E (RET) vs Beta 0x0F (RETD d16, operand C3 F9), which moves XSP by −1,597 and corrupts the stack. The model executes RETD as documented. Whether the Beta file is a genuine build or a corrupted dump is not established by the byte comparison (16 +1 differences at 256-byte-aligned offsets suggest dump corruption but do not prove it). Project decision: the crash is not treated as a model defect. F9    Pusher Program (PP-        Hands off at frame 26, then ends in BIOS power-off with 110 watchdog expiries; appears AA01)                      to wait for a link partner (serial not modelled). Unresolved. F10   Position offset             Developer reference: shifts the entire display (sprites and both planes). Model: sprites 0x8020/0x8021              only (ares also sprites only). Puyo Pop mode select (PO = 0xF8 / 0xFC, plane scrolls unchanged) rendered both ways: whole-display shifts the planes 8 px against the sprites (cursor bracket and tag misaligned, left rabbit clipped, field frame asymmetric); sprites- only aligns. Project decision: keep sprites only (documented deviation). F11   Hanabi (Japan)             Census end state PC 0xFF22A9 is a BIOS interrupt-vector trampoline (PUSH.W (0x6FD4) / RET), not a failure. 264,844 of 277,678 interrupts are timer 0 on TI0 (TREG0 = 1, one per scanline; the raster-bar header uses it). With scripted input the title, mode select, notebook and data menus render complete; transition frames show fade and slide. F12   Puyo Pop mode              An earlier right-edge clip was a mid-slide animation frame. Settled frames show three select                     complete rabbits, yellow body columns 1–158 of 160 (1 px margin each side). Window at that state: X 0, Y 4, W 160, H 144; plane 1 scroll (0x00, 0xFC); plane 2 scroll (0x60, 0xFC); registers static across the frame. F13   Watchdog period            A flat 1 s period (as in the reference emulator) leaves Pusher Program (76 vs 110 experiment                 expiries) and Neo Turf Masters Beta (21 vs 30) in the power-off state: the period is not their cause. Not adopted. F14   Reference emulator         Confirmed: 515 states per line, VBlank at line 152, OAM/tilemap/palette layouts, plane source diff (reference      priority order, window and colour decode. Ares-referenced, unverified, kept: lowest- only, not authoritative)   numbered sprite wins, compatibility colour tables, BIOS-only 0x87E2 write, line count from 0x8006, colour-RAM high-nibble masks. Differences not adopted: background enable on bit 6 only (documentation: bits 7–6 = 10), absence of LCD inversion (documentation: 0x8012 bit 7). Differences open: TI0 pulse phase (model: end of lines 0–151; reference: lines 0–150 and start of the last line; both 152 per frame; documentation: 152 pulses per frame on visible lines only, phase not specified, so documentation does not decide it; Entry 10), watchdog counter reset on WDMOD write, ADC flat 1023, serial stub, RTC without alarm. F16   Window edge               Documentation: 0x8004/05 are width/height (max 160/152), full screen 0,0,160,152, inclusivity (Hardware-    closed 0,0; this defines [X, X+W) x [Y, Y+H). The model uses the same range. The note Registers 5.1, Effects-    “some games use 159/151” was not observed in retail; Game-Loop calls the bytes “right/ and-Raster 7 and          bottom bounds”, contradicting the width/height wording and not adopted. Scan of all 116 parameter table,          ROMs (frames 1500–2200, once per frame, 189 distinct states): 112 titles hold Game-Loop)                0,0,160,152; 96 centred wipe states satisfy 2X+W = 160 and 2Y+H = 152, which is symmetric only under the half-open reading. Model kept. Mid-frame window changes not covered by the scan. F17   Character Over,           Documentation names two causes (too many sprites overlapping on one scanline; 0x8010 bit 7              VRAM access during active render) and gives no threshold, timing or effect. Model: bit (Hardware-Registers       never set. Retail measurement, 116 ROMs, frames 1500–2600 sampled once per frame:

### 5.1 and 12.1, Sprites-    up to 37 sprites cover one scanline (Neo Poke Pro Yakyuu), 26 Pachi-Slot Azteca, 24

and-OAM, Game-            Pachi-Slot Hanabi, 22 Densha de Go! 2; whether hardware sets the bit for these is not Loop 11)                  established, so no threshold is adopted. Not implemented; retail reads of the bit not measured. F18   Mid-frame window          Documentation: video registers written mid-frame apply from the next scanline; changes (Effects-and-      MicroDMA channel 0 can be pointed at 0x8002 per scanline; window_flush runs last in Raster 1.1, 6.5; DMA      the main loop (not in VBlank). No sampling point within a line and no window latch are 4.2; Game-Loop)           documented (the line-0 latch is stated for scroll only). Model: window registers read per line when the line is rendered; interrupt-routine writes first apply to the next line. Retail: 45 of 116 ROMs change the window during visible lines (frames 1500–2200, read after each line), at most 3 changes per frame, at lines 3–150, consistent with one flush per frame from the main loop. Sampling point inside a line unestablished; no reference frames. F19   TI0 pulse width,          Documentation: HBlank about 5 μs (about 30 cycles); a routine longer than that has its register sampling         last write land on the next scanline; RAS.H is “time remaining on current line”; sub- point, RAS.H              scanline TREG0 values given in CPU cycles (not reconcilable with the timer clock (Hardware-Registers       sources, not adopted). Model: instantaneous TI0 pulse at line end, whole line sampled 5.1/12.1, Effects-and-     once at line end (so the documented late-write glitch cannot occur), RAS.H previously Raster 1.1/1.3/6.2/6.5,   counted the visible 480 states upward (35 non-visible states). Retail: 0x8008 read by 3 DMA 2.3)                  ROMs, 0x8009 by 22, 0x8010 by 6 (frames 1500–2200). RAS.H was changed (F20); pulse position and sample instant remain open (F21). F20   RAS.H direction and       Documentation: time remaining on the current line (counts down, every line); unit and scale (DMA 2.3,           range not given. Previous model: visible part counted upward, 0 in VBlank (reference- Hardware-Registers        emulator-derived). Changed: 0x8008 = (515 − line state) >> 2, 128 to 0, every line; step 5.1)                      size kept (undocumented). Retail: Memories Off - Pure polls it in eight loops against 0x3C (both senses) and writes scroll Y, PO.V and the background colour once per line; Neo Derby, SNK vs. Capcom titles and Soreike Hanafuda use it as entropy. Frame digests unchanged to frame 1800 (Memories Off, Neo Derby); interpreter/recompiler 116/116 identical; hw_test 186, k2ge_test 41. F21   Register sampling         Documentation: writes apply from the next scanline; writes after the HBlank window land point (Effects-and-        on the next scanline; sample instant, granularity and pulse position not documented. Raster 1.1, 6.5;          Model: whole line sampled at line end. Retail write positions (frames 1500–2000): scroll Game-Loop 11)             writes concentrate at line states 0–95 (interrupt routines) plus a uniform floor from polling code; Memories Off writes window/PO and colour RAM at line states about 275–350 on every line. Sample instant not established; no code change; no reference frames. F22   PSG and DAC               Documented: register format, f = 3,072,000 / (32 n), 2 dB attenuation steps with 15 = off, rendering (psg.c;         noise control and clearing. Measured from retail code (115 of 116 titles write PSG data): Audio.md,                 every attenuation is written to both ports (per-side stereo), tone 1/2 frequencies only to SN76489AN                 0x4001, noise control and a separate frequency register only to 0x4000. Assumed and datasheet, retail         listed in the source: left = 0x4001, divider 0 = 1, 15-bit noise register with bit0/bit3 usage)                    feedback, amplitude 0.2 × 10−2att/20 per voice, DAC unsigned centred at 0x80 (measured), box-filter decimation and 15 Hz high-pass. tests/psg_test 24 checks; four titles rendered for 40 s each without clipping or DC offset, dominant tones at musical pitches. Subjective sound quality not assessed. F15   Renderer diff against      Agree: colour format 0x0BGR and palette bank layout, tilemap entry fields, 32 × 32 maps the graphics              with 8-bit scroll wrap at 256, tile rows big-endian 2 bpp, index 0 transparent on planes documentation             and sprites, sprite priority codes, 64 objects, palette numbers at 0x8C00, plane priority (Colors-and-Palettes,     bit. Chaining: the documentation places the chain flag on the first slot and says the Sprites-and-OAM,          extension slot's x/y and flags are ignored; the model (and ares) take the flag on the Tilemaps-and-             following slot with x/y as offsets relative to the previous slot. Scan of all 116 ROMs, Scrolling, Hardware-      3,000 frames: 42 titles use chain flags; in all 216 sampled entries the flagged slot carries Registers sections 5      both chain bits (flags 0x07/0x17/0x1F...), small relative offsets (for example x = 8, y = 0; and 8)                    x = 240, y = 8) and consecutive tile numbers, after an unflagged anchor slot. This matches the model, not the documentation; chained logos render intact (Crush Roller, Cool Boarders Pocket). Model kept; documentation statement not adopted (retail data excludes it). Character Over (0x8010 bit 7): the documentation gives contradictory conditions (64 sprites per scanline; VRAM access during render) and no threshold; not modelled.

## 12. Verification results

| Check | Result |
| --- | --- |
| Known-answer tests (CPU reference worked | 145 / 145 |
| examples) |  |
| State-count tests | 80 / 80 |
| Instruction-level execution tests | 11,871 / 11,871 |
| ALU cross-checks | 4,500,000 and 7,400,764 comparisons, 0 mismatches |
| Encodings generated from Appendix B/C tables | 40,426, 0 mismatches; 2,560 definedness checks, 0 mismatches |
| Differential fuzz, interpreter vs recompiled blocks | 323,400 runs, 0 mismatches; 7,678,406 recompiled blocks |
| (not re-run in this entry; core and lifter unchanged) |  |
| BIOS lockstep, interpreter vs recompiled | 5,087 blocks, 13,447 instructions, 72,875 states, 0 divergences |
| tests/hw_test | 224 checks, 0 failures |
| tests/psg_test | 24 checks, 0 failures |
| tests/z80_test | 73 checks, 0 failures |
| tests/k2ge_test (colour decode, background enable, | 41 checks, 0 failures |
| tile order and flips, scroll wrap, plane priority, sprite |  |
| placement/hide/palette/flips/priorities/chaining/offset/ |  |
| wrap, window, inversion, compatibility tables) |  |
| BIOS + each ROM to cartridge code, 3,200 frames, | 116 / 116 reach cartridge code; 0 undefined opcodes; 2 end in |
| scripted input (384 kHz base) | the BIOS power-off state with watchdog expiries (Neo Turf Masters Beta, Pusher Program; see F8, F9). Hanabi is listed by the census only because its final PC lies in BIOS address space; it is running, not powered off, with 0 expiries (F11) |
| Interpreter vs recompiled blocks, system state digest | 116 / 116 identical; 1,511,436,911 recompiled blocks executed |
| at every video line, 2,000 frames per ROM. Both |  |
| modes poll hardware at the same unit boundaries, |  |
| so this shows equivalence under a shared |  |
| scheduling model, not hardware timing precision |  |

## 13. Sources of fact

| Source | Used for |
| --- | --- |
| CPU books (900H, TLCS-900/H instruction set, | Decoder, flags, state counts, conformance passes (log Entries 2– |

Appendix A/B/C)                                            4) TMP95C061B / TMP95C265F-CS64F datasheets                   Interrupt controller, micro DMA, timers, watchdog, ADC, state duration, prescaler formula Developer reference (docs/DEVREF)                          NGPC registers, K2GE layouts, memory map, prescaler base clock, Z80 mapping BIOS image                                                 Port semantics, boot path, flash routines, battery check, Z80 hand- off Reference emulator source (reference only)                 Cross-check; every ares-only change marked unverified above Z80 documents (docs/NGPC)                                  Z80 core Manuals archive (roms/manuals)                               Not yet read

## 14. Open items

- Prescaler base clock / timer 3 rate (F6): 384 kHz is the supported working hypothesis, provisionally resolved pending hardware verification. Evidence: Faselei! timer 2 compatibility and the reference's internal contradiction; not established: the intended Z80 interrupt frequency.

- Pusher Program power-off (F9).

- WDMOD-write counter reset, interrupt priority and micro DMA timing against the reference emulator; reference I/O file not fully diffed. Unspecified video behaviour (TI0 pulse position and width, register sample instant, RAS.H unit and range, Character Over condition, 159/151 window edge) is classified “unspecified (no data)” and kept as modelled (Entry 17).

- Hardware polling occurs between blocks (interpreter and recompiler share the same unit boundaries); interrupt latency and in-block timing are therefore approximate, and interpreter/recompiler agreement does not validate them against hardware.

- State-to-seconds scale and the state/prescaler relation (section 4).

- Character Over status (0x8010 bit 7) not modelled: documentation gives no usable condition.

- Window edge inclusivity (documentation ambiguity 159/151 vs 160/152).

- CB 81: 258 addresses in reachable code not exercised, 951 not reached (Entry 31).

- Link (Entries 35-48): Last Blade matches, SNK vs. Capcom fight and King of Fighters R-2 VS match run over the cable on two consoles with scripted inputs; match-end teardown (F8 FE FE, return to idle) observed. Pair identity (Entry 49): Last Blade, 4,000 frames, both consoles, live = interpreter replay = recompiled replay at every frame. Entry 52: earlier link failures on Samurai Shodown! 2 and Baseball Stars Color came from the harness (console output read through pipes stalled one console about 6 s), not the serial model. Per-game link status is kept in reports/RecoPocket_Link_Compatibility.pdf (Entries 52-58): linked play for 60 seconds or more on Baseball Stars Color (4,050 frames) and Bust-A-Move Pocket (about 4,300 frames); placeholders: Biomotor Unitron, Card Fighters Clash (both versions); Crush Roller handshake ends in Error (cause not isolated; port 0xB1 bit 2 now follows the peer /RTS level, inferred). Latency sweeps are not run (placeholder for future testing). Delay tolerance measured earlier on Last Blade only (one way): full speed to 4 ms, slow motion at 8 and 16 ms, one of six attempts linked at 33 ms; jitter 8 ms + 0-8 ms and one dropped byte in 400 end the link. Remaining cartridges in the list are not yet tested. King of Fighters R-2 Beta images and other cartridges not verified. Image-only manuals (48 of 74) unread. Audible output verified by device measurement only (no listening by the author of this log).

- Manuals archive unread; no reference frames exist, so rendering has been judged by inspection and unit checks only.

## Appendix A. ROM library (116 images)

115 colour, 1 monochrome. Sizes: 512 KiB × 17, 1,024 KiB × 46, 2,048 KiB × 49, 4,096 KiB × 4. All 116 reach cartridge code in the 3,200-frame census.

| # | Title (file name) | Catalogue-sub | KiB | Mode |
| --- | --- | --- | --- | --- |
| 1 | Bakumatsu Rouman Tokubetsu Hen - Gekka no Kenshi - Tsuki ni Saku Hana, Chiri Yuku Hana (Japan) | 0064-1F | 2048 | colour |
| 2 | Baseball Stars Color - Pocket Sports Series (World) (En,Ja) | 0025-07 | 1024 | colour |
| 3 | Big Bang Pro Wrestling (Japan) (En,Ja) | 0066-02 | 2048 | colour |
| 4 | Bikkuriman 2000 - Viva! Pocket Festival! (Japan) | 0083-04 | 1024 | colour |
| 5 | Biomotor Unitron (Japan) (Beta) | 9008-20 | 1024 | colour |
| 6 | Biomotor Unitron (Japan) | 0010-00 | 1024 | colour |
| 7 | Biomotor Unitron (USA, Europe) | 0053-00 | 1024 | colour |
| 8 | Bust-A-Move Pocket (USA) (Beta) | 0020-09 | 1024 | colour |
| 9 | Bust-A-Move Pocket (USA) | 0031-01 | 1024 | colour |
| 10 | Cool Boarders Pocket (Japan, Europe) (En,Ja) | 0075-02 | 1024 | colour |
| 11 | Cool Cool Jam (Japan) | 0100-35 | 2048 | colour |
| 12 | Cool Cool Jam (USA) (Proto) | 1234-A1 | 2048 | mono |
| 13 | Crush Roller (World) (En,Ja) | 0038-00 | 1024 | colour |
| 14 | Dark Arms - Beast Buster 1999 (World) (En,Ja) | 0045-14 | 2048 | colour |
| 15 | Delta Warp (Japan) (Beta) | 9026-04 | 512 | colour |
| 16 | Delta Warp (Japan) (En,Ja) | 0103-05 | 512 | colour |
| 17 | Densetsu no Ogre Battle Gaiden - Zenobia no Ouji (Japan) | 0085-08 | 2048 | colour |
| 18 | Densha de Go! 2 on Neo Geo Pocket (Japan) (Beta) | 0060-30 | 4096 | colour |
| 19 | Densha de Go! 2 on Neo Geo Pocket (Japan) | 0060-50 | 4096 | colour |
| 20 | Dive Alert - Becky's Version (USA, Europe) | 0089-02 | 2048 | colour |
| 21 | Dive Alert - Burn Hen (Japan) (Beta) | 0000-00 | 2048 | colour |
| 22 | Dive Alert - Burn Hen (Japan) | 0036-03 | 2048 | colour |
| 23 | Dive Alert - Matt's Version (USA, Europe) | 0088-02 | 2048 | colour |
| 24 | Dive Alert - Rebecca Hen (Japan) | 0037-03 | 2048 | colour |
| 25 | Dokodemo Mahjong (Japan) | 0033-21 | 512 | colour |
| 26 | Dynamite Slugger (Japan, Europe) (En,Ja) | 0071-10 | 1024 | colour |
| 27 | Evolution - Eternal Dungeons (Europe) | 0099-A1 | 2048 | colour |
| 28 | Fantastic Night Dreams - Cotton (Europe) | 0105-03 | 1024 | colour |
| 29 | Fantastic Night Dreams - Cotton (Japan) | 0080-10 | 1024 | colour |
| 30 | Faselei! (Europe) | 0090-03 | 2048 | colour |
| 31 | Faselei! (Japan) | 0051-09 | 2048 | colour |
| 32 | Fatal Fury F-Contact - Pocket Fighting Series (World) (En,Ja) | 0011-90 | 2048 | colour |
| 33 | Ganbare Neo Poke-kun (Kari) (Japan) | 0097-02 | 2048 | colour |
| 34 | Infinity Cure (Japan) | 0109-22 | 1024 | colour |
| 35 | Kikou Seiki Unitron - Sono Tsuide. Hikari Umareru Chi Yori. (Japan) | 0050-60 | 2048 | colour |
| 36 | King of Fighters R-2 - Pocket Fighting Series (World) (En,Ja) (Beta) | 9004-06 | 2048 | colour |
| 37 | King of Fighters R-2 - Pocket Fighting Series (World) (En,Ja) | 0023-15 | 2048 | colour |
| 38 | King of Fighters R-2 Version 2 - Pocket Fighting Series (World) (En,Ja) (Beta) | 9006-03 | 2048 | colour |
| 39 | King of Fighters, The - Battle de Paradise (Japan) | 0092-05 | 2048 | colour |
| 40 | Koi Koi Mahjong (Japan) | 0091-0B | 512 | colour |
| 41 | Last Blade, The - Beyond the Destiny (USA, Europe) | 0095-24 | 2048 | colour |
| 42 | Magical Drop Pocket (Japan) (Beta) | 9011-01 | 1024 | colour |
| 43 | Magical Drop Pocket (Japan) | 0048-04 | 1024 | colour |
| 44 | Magical Drop Pocket (USA, Europe) | 0058-04 | 1024 | colour |
| 45 | Memories Off - Pure (Japan) | 0087-07 | 1024 | colour |
| 46 | Metal Slug - 1st Mission (World) (En,Ja) | 0021-15 | 2048 | colour |
| 47 | Metal Slug - 2nd Mission (World) (En,Ja) (Beta) | 9021-01 | 2048 | colour |
| 48 | Metal Slug - 2nd Mission (World) (En,Ja) | 0061-04 | 4096 | colour |
| 49 | Mezase! Kanji Ou (Japan) | 0063-06 | 2048 | colour |
| 50 | Mizuki Shigeru no Youkai Shashinkan (Japan) | 0062-03 | 2048 | colour |
| 51 | Neo 21 - Pocket Casino Series (World) | 0070-20 | 1024 | colour |
| 52 | Neo Baccarat - Pocket Casino Series (Japan, Europe) (Beta) | 0098-A4 | 1024 | colour |
| 53 | Neo Baccarat - Pocket Casino Series (Japan, Europe) | 0098-16 | 1024 | colour |
| 54 | Neo Cherry Master Color - Pocket Casino Series (World) (En,Ja) (Beta) | 0024-06 | 1024 | colour |
| 55 | Neo Cherry Master Color - Pocket Casino Series (World) (En,Ja) | 0024-10 | 1024 | colour |
| 56 | Neo Derby Champ Daiyosou (Japan) | 0017-13 | 2048 | colour |
| 57 | Neo Dragon's Wild - Pocket Casino Series (World) (En,Ja) | 0015-13 | 1024 | colour |
| 58 | Neo Dragon's Wild - Real Casino Series (World) (En,Ja) (Beta) | 0015-11 | 1024 | colour |
| 59 | Neo Mystery Bonus - Pocket Casino Series (World) (En,Ja) | 0016-12 | 1024 | colour |
| 60 | Neo Poke Pro Yakyuu (Japan) | 0026-32 | 1024 | colour |
| 61 | Neo Turf Masters (World) (En,Ja) (Beta) | 0035-11 | 2048 | colour |
| 62 | Neo Turf Masters (World) (En,Ja) | 0035-11 | 2048 | colour |
| 63 | NeoGeo Cup '98 Plus Color - Pocket Sports Series (World) (En,Ja) | 0039-0E | 1024 | colour |
| 64 | Nige-ron-pa (Japan) | 0096-18 | 1024 | colour |
| 65 | Oekaki Puzzle (Japan) | 0081-0B | 512 | colour |
| 66 | PP-AA01 - Pusher - Program - Hontai Controller Gawa (Japan) | FFFE-00 | 512 | colour |
| 67 | Pac-Man (World) (En,Ja) | 0055-80 | 512 | colour |
| 68 | Pachi-Slot Aruze Oukoku Pocket - Azteca (Japan) | 0074-04 | 512 | colour |
| 69 | Pachi-Slot Aruze Oukoku Pocket - Dekahel 2 (Japan) | 0108-01 | 1024 | colour |
| 70 | Pachi-Slot Aruze Oukoku Pocket - Delsol 2 (Japan) | 0107-03 | 1024 | colour |
| 71 | Pachi-Slot Aruze Oukoku Pocket - Hanabi (Japan) (Beta) | 0052-03 | 512 | colour |
| 72 | Pachi-Slot Aruze Oukoku Pocket - Hanabi (Japan) | 0052-05 | 512 | colour |
| 73 | Pachi-Slot Aruze Oukoku Pocket - Ohhanabi (Japan) | 0110-01 | 1024 | colour |
| 74 | Pachi-Slot Aruze Oukoku Pocket - Porcano 2 (Japan) | 0102-02 | 1024 | colour |
| 75 | Pachi-Slot Aruze Oukoku Pocket - Ward of Lights (Japan) | 0084-03 | 512 | colour |
| 76 | Pachi-Slot Aruze Oukoku Pocket - e-Cup (Japan) | 0112-04 | 1024 | colour |
| 77 | Pachinko Hisshou Guide - Pocket Parlor (Japan) | 0046-02 | 1024 | colour |
| 78 | Party Mail (Japan) (Beta) | 0032-00 | 2048 | colour |
| 79 | Party Mail (Japan) | 0032-15 | 1024 | colour |
| 80 | Picture Puzzle (USA, Europe) | 0106-03 | 1024 | colour |
| 81 | Pocket Love - if (Japan) | 0044-08 | 2048 | colour |
| 82 | Pocket Reversi (Europe) | 0104-A1 | 1024 | colour |
| 83 | Pocket Reversi (Japan) | 0079-03 | 512 | colour |
| 84 | Pocket Tennis Color - Pocket Sports Series (World) (En,Ja) | 0028-30 | 512 | colour |
| 85 | Puyo Pop (World) (En,Ja) (Beta) | 0041-05 | 1024 | colour |
| 86 | Puyo Pop (World) (En,Ja) | 0041-06 | 1024 | colour |
| 87 | Puzzle Bobble Mini (Japan, Europe) (En,Ja) (Beta) | 0020-09 | 1024 | colour |
| 88 | Puzzle Bobble Mini (Japan, Europe) | 0020-10 | 1024 | colour |
| 89 | Puzzle Link (Europe) | 0054-20 | 512 | colour |
| 90 | Puzzle Link 2 (USA, Europe) | 0076-30 | 1024 | colour |
| 91 | Renketsu Puzzle Tsunagete Pon! Color (Japan) | 0029-30 | 512 | colour |
| 92 | Rockman - Battle & Fighters (Japan) (Beta) | 9025-05 | 2048 | colour |
| 93 | Rockman - Battle & Fighters (Japan) | 0094-04 | 2048 | colour |
| 94 | SNK Gals' Fighters (Japan) | 0065-30 | 2048 | colour |
| 95 | SNK Gals' Fighters (USA, Europe) | 0093-30 | 2048 | colour |
| 96 | SNK vs. Capcom - Card Fighters 2 - Expand Edition (Japan) | 0116-06 | 2048 | colour |
| 97 | SNK vs. Capcom - Card Fighters' Clash - Capcom Version (USA, Europe) | 0068-03 | 2048 | colour |
| 98 | SNK vs. Capcom - Card Fighters' Clash - SNK Version (USA, Europe) | 0067-03 | 2048 | colour |
| 99 | SNK vs. Capcom - Gekitotsu Card Fighters (Japan) (Demo) | 9015-02 | 2048 | colour |
| 100 | SNK vs. Capcom - Gekitotsu Card Fighters - Capcom Supporter Version (Japan) | 0057-07 | 2048 | colour |
| 101 | SNK vs. Capcom - Gekitotsu Card Fighters - SNK Supporter Version (Japan) (Beta) | 0056-06 | 2048 | colour |
| 102 | SNK vs. Capcom - Gekitotsu Card Fighters - SNK Supporter Version (Japan) | 0056-07 | 2048 | colour |
| 103 | SNK vs. Capcom - The Match of the Millennium (World) (En,Ja) | 0069-15 | 4096 | colour |
| 104 | Samurai Shodown! 2 - Pocket Fighting Series (World) (En,Ja) | 0030-1A | 2048 | colour |
| 105 | Shanghai Mini (Japan) (En,Ja) (Beta) | 0040-04 | 1024 | colour |
| 106 | Shanghai Mini (USA) (En,Ja) (Beta) | 0000-01 | 1024 | colour |
| 107 | Shanghai Mini (World) (En,Ja) | 0040-03 | 1024 | colour |
| 108 | Shinki Sekai Evolution - Hateshinai Dungeon (Japan) | 0082-08 | 2048 | colour |
| 109 | Shougi no Tatsujin Color (Japan) | 0027-04 | 512 | colour |
| 110 | Sonic The Hedgehog - Pocket Adventure (World) (Beta) (1999-10-22) | 0039-0F | 2048 | colour |
| 111 | Sonic The Hedgehog - Pocket Adventure (World) (Demo) | 9019-02 | 2048 | colour |
| 112 | Sonic The Hedgehog - Pocket Adventure (World) | 0059-05 | 2048 | colour |
| 113 | Soreike!! Hanafuda Doujou (Japan) | 0078-03 | 512 | colour |
| 114 | Super Real Mahjong - Premium Collection (Japan) | 0111-02 | 2048 | colour |
| 115 | Tsunagete Pon! 2 (Japan) | 0049-50 | 1024 | colour |
| 116 | Wrestling Madness (Japan) (En) (Beta) | 0066-F1 | 2048 | colour |

CREATOR, RESEARCHER & PROJECT DIRECTOR: Chris Kincaid

NETWORK/SERIAL LINK ENGINEERING FRAMEWORK: Caio Luders https://github.com/caioluders/ngp-link

GENERAL CODE IMPLEMENTATION & TROUBLESHOOTING: Anthropic Claude Sonnet 5.5

DIFFERENTIAL TESTING: ares https://github.com/ares-emulator/ares RecoPocket will always be free and open-source. It is built from hard documentation, dedicated fan research, and reverse engineering efforts.
