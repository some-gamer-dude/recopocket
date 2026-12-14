# Progress Log

## Entry 1
- Created: src/core/t900.h, t900_alu.h, t900_decode.c, t900_disasm.c, t900_exec.c; tools/scan.c; CMakeLists.txt.
- Decoder: table-driven TLCS-900/H, 1-12 byte instructions, all register/memory addressing modes.
- Interpreter: one step per instruction, repeat ops (LDIR/LDDR/CPIR/CPDR) iterate per step; interrupt/SWI frame PC(4)+SR(2).
- Tool: tools/scan.c, recursive-descent decode from reset vector (BIOS 0xFF204A) and cart entry (header 0x1C).
- Measured, BIOS: 365 instructions reached, 0 undefined (reset vector and cart entry only).
- Measured, ROM set: 116 files; 109 with 0 undefined.
- Status at end of entry: not diffed against reference documentation.

## Entry 2 - Diff against CPU reference (Toshiba TLCS-900/H CPU, Appendix A/B/C, sections 3-6)
Sources diffed: instruction detail pages (ADC through XORCF/ZCF), instruction lists (Appendix B), code maps (Appendix C), register/addressing/flag/SR sections.

Discrepancies found and corrected:
- INC/DEC #3,r: word and long register forms leave all flags unchanged; byte register and byte/word memory forms set S Z H V, N per op, C preserved. Previous: only long form flag-free.
- EI: takes effect immediately; interrupt-inhibit-after-EI removed.
- MINC1/2/4, MDEC1/2/4: encoded immediate = num - step (observed in ROM: MINC2/MDEC2 DE,0x3E for num 0x40). Rule per reference: MINC: if (dst mod num) == num-step then dst -= num-step else dst += step; MDEC: if (dst mod num) == 0 then dst += num-step else dst -= step. Previous: treated immediate as num-1.
- BS1F/BS1B: word register source only; byte form removed from decoder.
- SCC: byte/word only; long form removed from decoder.
- STCF with A-specified bit number 8-15 on byte operand: operand unchanged.
- Illegal opcode: now vectors through SWI 2 (INTUNDEF shares vector 0xFFFF08), saved PC = address after consumed bytes; optional hook t900_undef_hook.
- Disassembler: DJNZ target printed as absolute address.

Verified equal to reference (no change needed): condition-code table; flag rules for ADD/ADC/SUB/SBC/CP/NEG/AND/OR/XOR/CPL/shifts/rotates/RLD/RRD/BIT/TSET/DAA/CPI-CPD/LDI-LDD/MUL/MULS/DIV/DIVS/MULA/PAA; register-prefix, memory-prefix and one-byte opcode assignments (Appendix B/C); LD R,r = 0x88+R and LD r,R = 0x98+R (confirmed by data flow in BIOS code); SR layout; SWI frame (SR at XSP, PC at XSP+2) and vector FFFF00+4n; DIV/DIVS remainder in upper half; LINK/UNLK; LDAR base ($+4+d16); RETD; LDX 6-byte form.

Reference inconsistency noted: DIVS example text lists quotient 16EE / remainder D89E; arithmetic and the stored result 16EED89E give quotient D89E (-10082), remainder 16EE (+5870). Implementation follows the arithmetic.

Tests added: tests/kat.c, 145 checks, each from a worked example in the reference (ADD/ADC/SUB/SBC/CP/AND/OR/XOR, bit ops, BS1F/BS1B, CALL, CPI/CPD/CPIR/CPDR, CPL, DAA, DEC/INC, DIV/DIVS, MUL/MULS, EXTZ/EXTS, LDA/LDAR, LDI/LDD/LDIR/LDDR, LINK/UNLK, MINC/MDEC, MIRR, MULA, NEG, PAA, PUSH/POP, rotates/shifts, RLD/RRD, SCC, ZCF/CCF, SWI frame, RETI, EI/DI, DJNZ, LDC, illegal opcode). Result: 145/145 pass.

Decode coverage after BIOS vector seeding (FFFF04-FFFF7F, FFFE00-FFFEFF) and bounded-to-mapped-memory scan:
- BIOS: 3484 instructions reachable, 0 undefined.
- ROM set: 116 files, 827707 instructions reachable in total, 115 files with 0 undefined.
- Remaining: Soreike!! Hanafuda Doujou, 6 undefined, at 0x208281, 0x211820, 0x212A94, 0x21198C and 2 others; cause: code following `CALL 0x200DED` is inline data (XHL loaded with the address after the CALL). Not decoder defects.
- Control flow leaving mapped code: BIOS reaches RAM address 0x006000 (and 0x006E00 in 3 ROMs): executes from RAM.

Execution check, tools/boot.c (flat memory, no hardware model; vblank/raster stub only): BIOS reset runs 13446 instructions, 51260 cycles (model), clears tile/scroll/palette areas, polls 0x8010 bit 6, ends on HALT at 0xFF1127. 0 undefined opcodes executed.

Open items:
- Cycle counts: Appendix B state tables not yet transcribed; est_cycles is a coarse model.
- Divide-by-zero / overflow: result registers on V=1 undefined in reference; currently unmodified on /0, written on overflow.
- Illegal-opcode saved PC: not specified in reference.
- Inline-data-after-CALL pattern (0x200DED) and RAM-resident code require runtime/dynamic handling in the recompiler.
- Interrupt vector map beyond SWI (NMI, INTWD, INT0-INT7, INTT0-INTTR7, serial, AD, micro-DMA completion) taken from TMP95C061B datasheet Table 3.3(1) at hardware stage.

## Entry 3 — Appendix B/C conformance

Source: TLCS-900/H instruction list (Appendix B, CPU900H-158..167, 19 rendered pages) and instruction code maps (Appendix C, CPU900H-168..171).

Decoder changes:
- Size restrictions applied per Appendix B/C: NEG, CPL, EX (reg and mem), CP r,#3, ANDCF/ORCF/XORCF/LDCF/STCF (#4,r and A,r), RES/SET/CHG/BIT/TSET (reg) rejected for long size; RET cc accepted only after prefix B0.
- Codes 0x01 and 0x04 (dummy per Appendix C note 2) now undefined (were NORMAL and MAX).
- Operand metadata added: addressing-mode adder (t900_opd.aux), immediate coded in opcode, register coded in opcode, extension-register prefix flag (t900_insn.xr).
- est_cycles replaced by table-driven base states from the Appendix B state column plus the addressing-mode adders (R +0, r +1, (#8) +1, (#16) +2, (#24) +3, (R+d8) +1, (r) +1, (r+d16) +3, (r+r8/r16) +3, (-r)/(r+) +1; LDAR/PC-relative +0).

Executor changes:
- Taken-branch deltas: JR/JRL +3 (5 total), DJNZ +2 (6), JP cc,mem +3 (7), CALL cc,mem +8 (12), RET cc +8 (12).
- Repeat instructions: LDIR/LDDR/CPIR/CPDR 7n+1 / 6n+1.
- Register shifts: +n/4 states.
- SWI: 19 states (previously 32); interrupt entry 18 states.

Verification:
- Opcode map: decoder defined/undefined status of 2560 (prefix, opcode) pairs across 11 prefix classes plus 256 single-byte opcodes compared with Appendix C (tools/opmap.c, tools/opmap_check.py): 0 differences after correcting the check's byte-MUL expectation (byte MUL/MULS/DIV/DIVS accept odd R only: R=1,3,5,7 -> WA,BC,DE,HL, per Appendix A note).
- State counts: 80 instruction encodings checked against the reference table (tests/cyc.c): 80/80.
- Known-answer tests: 145/145.
- Decode scan: BIOS 3484 instructions, 0 undefined; ROM set 115/116 files with 0 undefined (Soreike!! Hanafuda Doujou: 6 undefined, inline data after CALL 0x200DED).
- BIOS reset run (tools/boot.c): 13446 instructions, 72869 states (was 51260 under the coarse model), HALT at 0xFF1127, 0 undefined.

Developer-reference diff (docs/DEVREF/02_CPU-and-Toolchain/TLCS900-Reference.md, tests/dref.c):
- Agree with implementation: register numbering, condition codes, SR layout, DI=06 07, EI n, SWI F8+n, JP/CALL #24 lengths, CALR/JRL/DJNZ base (end of instruction), LD R,# forms, PUSH/POP R forms, LD (n16),R/# via F1, LDW (n8),#16 = 0A, bank-3 forms via C7, ALU memory forms (9D = word (XIY+d8)), LDX.
- Disagree with Appendix B/C; implementation follows Appendix B/C (code maps, 115/116 ROM decode and BIOS run corroborate):
  - word register prefix: reference lists D0..D7 (and D3 = HL); Appendix C: D0..D5 are word memory prefixes, word register prefix is D8..DF. The reference is itself inconsistent (section 35 states D0..D5 are memory prefixes).
  - LINK/UNLK: reference lists 98+r; Appendix C: E8+r (long registers).
  - LDX: reference lists 5 bytes; Appendix C: 6 bytes (F7 00 n 00 n 00).
  - DIV word-register example: reference places quotient in W, remainder in A; Appendix A: quotient in lower half, remainder in upper half.

Independent ALU cross-check (tests/alu_xcheck.c, 64-bit wide-arithmetic model, no shared code): ADD/ADC/SUB/SBC/NEG over sizes 1/2/4, 4,500,000 result+flag comparisons, 0 mismatches.

Open items:
- Divide-by-zero result registers: unspecified in reference.
- Illegal-opcode saved PC: unspecified in reference.
- Inline data after CALL and RAM-resident code require runtime handling.
- Interrupt vector map beyond SWI to be implemented in the hardware layer.

## Entry 4 — Second conformance pass (Appendix A/B/C flag, length and state columns)

Defect found and corrected:
- MUL/MULS/DIV/DIVS rr,# and MULA decoded with a register that is not a valid rr. Appendix A (CPU900H-109): byte-size rr is WA/BC/DE/HL (first-byte r = 1,3,5,7; extension code names the 16-bit register); word-size rr is a 32-bit register. Decoder now rejects any register code with low two bits non-zero for these forms.
- tools/opmap_check.py byte-MUL expectation corrected (odd R only).

Added verification (all against Appendix A/B/C):
- tools/spec_check.py + tools/dumpdec.c: 40426 encodings generated from the Appendix B/C code tables (all register classes incl. C7/D7/E7 extension codes, all source/destination memory addressing modes, single-byte and short forms); decoder output compared on op, size, length, condition code, operand kind/size/register/mode/base/index/step/value and state count (base + addressing adder, incl. LDAR 7): 0 mismatches. Mutation test of the checker: 335 detected mismatches.
- Definedness: 2560 sub-opcode probes over 14 prefix classes compared with the set built from the tables: 0 mismatches.
- tests/alu_xcheck2.c: shifts/rotates (8 kinds, sizes 1/2/4, counts 1..16, carry-in), AND/OR/XOR flags, INC/DEC flags against independent models, and every row of the Appendix A DAA table: 7,400,764 comparisons, 0 mismatches.
- tests/exec2.c: all 16 condition codes against 64 flag combinations for JR, RET cc, JP cc,mem, CALL cc,mem, SCC (taken/not-taken results and state counts); JP/JR/JRL/CALL/CALR/RET/RETD; PUSH/POP SR/A/F/R/#; EX F,F'; INCF/DECF/LDF; RCF/SCF/CCF/ZCF; logic and INC/DEC flags at instruction level; shifts by 16; MUL/DIV flag behaviour; EI/DI; interrupt entry: 11871/11871.
- Regression: KAT 145/145; state counts 80/80; ALU cross-check 4,500,000/0; BIOS 3484 insns 0 undefined; ROM set 115/116 clean; BIOS reset run 13446 insns, 72869 states, HALT 0xFF1127.

Not derivable from the provided documents:
- Control-register numeric codes for LDC. The provided documents give no code table. Implemented mapping DMAS 0x00+4n, DMAD 0x10+4n, DMAC 0x20+4n (word), DMAM 0x22+4n (byte), INTNEST 0x3C. Observed in BIOS: CR20/24/28/2C (word, DMAC), CR22/26 (byte, DMAM), CR10/14 (long, DMAD). DMAS and INTNEST codes are unobserved in BIOS and ROMs.
- Divide-by-zero result registers, saved PC for illegal opcodes, results of flags marked X (undefined) in Appendix B.

## Entry 5 — Lifter, C emitter, block runtime (milestone 2)

Components:
- src/recomp/lift.c (build/recomp.exe): recursive-descent discovery from seeds (cart start address at header 0x1C, BIOS reset vector, vector table 0xFFFF04-0xFFFF7F, call table 0xFFFE00-0xFFFEFF, direct jump/call/DJNZ targets, explicit seeds); basic-block leaders; one C function per block returning the next PC. Region-bounded (ROM/BIOS only); addresses outside discovered code fall to the interpreter at run time.
- src/rt/t900_rt.h, src/rt/rt_dispatch.c: register access by register code, 24-bit memory helpers, stack helpers, block table (open-addressing hash), dispatcher (generated block if present, else t900_step).
- Generated per-block static state counts; dynamic deltas (taken branch, shift count) inline. CALL pushes return address on the emulated stack; RET pops it.
- Instructions executed through t900_exec helper (static t900_insn): MUL, MULS, DIV, DIVS, MULA, MINC/MDEC, LDC, RLD, RRD, BS1F/BS1B, MIRR, RETI, LDI/LDD/LDIR/LDDR, CPI/CPD/CPIR/CPDR. All other instructions emitted natively using t900_alu.h.
- t900_swi_core exported from t900_exec.c (frame + vector, no state count) for emitted SWI.

Lift results:
- BIOS: 1112 blocks, 3484 instructions (3441 native, 43 helper: RETI 15, LDIR 13, MUL 1, MULS 4, DIV 8, DIVS 2), 0 undefined.
- 116 ROMs (entry-seeded, region 0x200000-0xFFFFFF): 121,669 blocks, 423,563 instructions (418,292 native, 5,271 helper), 6 undefined (Soreike!! Hanafuda Doujou, inline data after CALL 0x200DED). 585 generated C files; all compile with clang -O1, 0 errors (tools/lift_all.py --compile).

Verification:
- Differential fuzz (tools/difftest.c, tools/spec_check.py FUZZ_OUT): one slot per each of the 40,425 spec-table encodings, lifted to C and compiled (41,950 blocks, 604,312 instructions); each slot run from randomised CPU state (all banks, XSP, flags, RFP, IFF, DMA registers) with identical randomised memory; interpreter vs recompiled compared on full t900_cpu state and all written memory: 323,400 runs, 0 mismatches, 7,678,406 recompiled blocks executed. A first run showed 6 mismatches, all CALR; cause was the test slot (target inside a following instruction), corrected in the slot generator.
- BIOS lockstep (tools/difftest_bios.c): interpreter and recompiled BIOS on separate flat memories, full CPU state and 64 KiB RAM compared at every block boundary from reset to HALT: 5087 blocks, 13,447 instructions, 0 divergences, 72,875 states, 0 interpreter fallbacks.
- Regression unchanged: KAT 145/145, state counts 80/80, exec2 11871/11871.

Open items:
- Block-transfer, multiply/divide, MINC/MDEC, LDC and RETI remain helper calls.
- Indirect jump/call targets, RAM-resident code (0x6000, 0x6E00), inline data after CALL: interpreter at run time.
- Interrupt/cycle-budget checks occur between blocks only; hardware-timing granularity is block-level.
- CMake targets for recomp, difftest, difftest_bios not yet added.

## Entry 6 — Hardware layer: system bus, interrupts, timers, Z80, cartridge flash, BIOS boot

Components (src/hw):
- ngpc.c/ngpc.h: memory map (I/O 0x00-0xFF, RAM 0x4000-0x6FFF, Z80 RAM 0x7000-0x7FFF, K2GE 0x8000-0xBFFF, cartridge 0x200000/0x800000, BIOS 0xFF0000); 22-channel interrupt controller (priority registers, IFF acceptance, same-level smaller-V-first, NMI, INTWD); micro DMA (all modes, sizes, counter mode, INTTC chaining, state costs); 8-bit and 16-bit timers 0-3, timers 4/5, flip-flops; watchdog; RTC; ADC; input and power-button NMI; frame/line/VBlank timing (515 states x 199 lines, TI0 pulse per visible line); clock gear; state digest.
- Cartridge flash: AMD command set (autoselect, program, block/chip erase), chips at 0x200000 and 0x800000, ID read 0x98 / 0xAB, 0x2C, 0x2F by size. Basis: BIOS routines FF751D/FF7530/FF30F8 and developer reference; not in datasheet.
- z80.c/z80.h: Z80 core (documented set, CB/DD/ED/FD, block ops, IM0-2, NMI), 3.072 MHz. Z80 view: 0x0000-0x0FFF shared RAM, 0x4000/0x4001 PSG write ports (writes recorded), 0x8000 comm byte (mirrors 0xBC), write 0xC000 raises INT5. Main side: 0xB8 (0x55 start/reset, 0xAA stop), 0xBA NMI, 0xBC comm. Timer 3 match raises the Z80 interrupt (inferred).
- Scheduler (ngpc_run): hardware polled at block-unit boundaries. Interpreter mode runs the same units as block mode (a unit ends at a block-terminating instruction, a block leader, or halt; terminator test shared with the lifter, t900_is_term).

Timing basis:
- Prescaler: datasheet ratios 8/32/128/2048 multiplied by a unit, default 16 (phiT1 = 128 states = 20.83 us). Basis: developer reference value and a commercial title configuring timer 2 with TREG2 = 6 for sample playback (48 kHz / 6 = 8 kHz). Literal datasheet ratio (unit 1) differs; selectable with ngpc_set_prescale_unit.
- Datasheet-derived: interrupt vectors/levels/acceptance, micro DMA, timer modes, TFFCR, watchdog periods, ADC registers.
- Inferred: 515 states per line, 199 lines, VBlank at line 152, TI0 pulse timing, ADC conversion 160 states and battery value 0x3A0, RTC alarm compare (unverified), Z80 interrupt source.
- Not modelled: timers 4/5 capture, TI4/TI6, PWM/PPG double buffering, serial, K2GE rendering, PSG synthesis.

BIOS boot findings:
- Reset path ends in HALT at 0xFF1127 (power-off wait); power-button NMI wakes it.
- On first boot the BIOS runs setup screens (language, clock) and requires button input; settings are held in RAM (not persisted). Scheduler wait at 0xFF35E7 is the normal main loop.
- BIOS start of cartridge waits on 6DA2 bit 7, set by the INT5 handler after the Z80 driver signals (write 0xC000); Z80 core required for hand-off.
- Battery check reads ADC result 0x60 (needs >= 0x200).

Corrections made during this entry:
- Prescaler unit (above): with the literal ratio, a commercial title's timer-2 interrupt (every 6 phiT1) starved main code and the watchdog expired.
- Interpreter-mode unit boundary: first version stopped only at block leaders, so unlifted code between leaders was not polled per instruction as in block mode; second version detected control transfer by PC != pc+len, missing a jump to the next address (JP (XHL)). Now uses t900_is_term.
- Z80 test: initial 6 failures were test errors (step counts, cycle double count of DD/FD prefix in the core fixed).

Verification:
- tests/hw_test: 179 checks, 0 failures (memory map, priority registers, 22 vectors, timers, micro DMA, watchdog, RTC, ADC, input, video timing, gear, default prescaler).
- tests/z80_test: 73 checks, 0 failures (ALU/flags, DAA, 16-bit, stack, jumps, CB, DD/FD, ED, block ops, EI delay, IM1/IM2, NMI, RETN, T-state counts for sampled opcodes).
- BIOS + each of 116 ROMs, interpreter scheduling, scripted input, 3200 frames: 116/116 enter cartridge code; 0 undefined opcodes. Two end in BIOS power-off state (see open items).
- tools/mode_cmp_all.py: per ROM, lift, compile, run BIOS + ROM for 2000 frames in interpreter mode and block mode, compare system state digest at every video line: 116/116 identical, 1,767,895,656 recompiled blocks executed in total. First run: 109/116 identical, 7 divergences, all from the scheduling defect above; after correction 116/116.
- Regression: hw_test 179/179 after the correction.

Open items:
- PP-AA01 Pusher Program: watchdog expiries after hand-off (link program; serial not modelled).
- Neo Turf Masters (Beta): enters BIOS power-off state after ~1100 game frames; cause not determined.
- Settings persistence for BIOS setup; K2GE renderer; PSG synthesis and audio output; serial/link; Win32 frontend; CMake targets; manuals archive unread.
- Z80 interrupt rate (one per timer-3 match) and PSG port semantics unverified against hardware.

## Entry 7 — K2GE renderer, input/power model, prescaler base, reference comparisons, ROM-library results

Components added:
- src/hw/k2ge.c, k2ge.h: per-scanline renderer, 160 x 152, 0x00RRGGBB; called when a visible line ends (raster effects apply to following lines). Layout and rules in the reference guide, section 8.
- tests/k2ge_test.c: 41 checks.
- tools/frame_dump.c: framebuffer to PPM at requested frames; optional button script (GAME_BTN="frame:mask:length,...").
- src/hw/ngpc.c: renderer hook, ngpc_framebuffer, ngpc_fb_digest; line count derived from 0x8006 (clamped >= 152); colour-RAM odd-byte and 0x8C00 high-nibble masks; 0x87E2 writable from BIOS code only; 0x8008 reads the visible-part position; port 0xB1 reads (power ? 0 : 1) | 2 | 4.
- tools/boot_sys.c, tools/mode_cmp.c: power button held frames 3-42 (was a one-line pulse); tools/mode_cmp_all.py: k2ge.c added to the build list.

Documentation comparisons:
- State duration = 2/fc (TMP95C061B and TMP95CS64F datasheets; 160 ns minimum instruction and 640 ns per 2-byte micro DMA at 25 MHz). Relative costs consistent with the model's micro DMA costs. Not reconciled: the model's time unit is one state at 6.144 MHz (constant FC_HZ; basis: developer reference cycle counts, VBlank window about 24,200 cycles = 3.94 ms). With state = 2/fc this implies fc = 12.288 MHz and datasheet phiT1 = 8/fc = 4 states (0.651 us), which Faselei! excludes (below); the NGPC prescaler therefore differs from the generic formula, or the state rate is not 6.144 MHz. Oscillator frequency and the state/prescaler relation are not given by any provided document.
- Prescaler: datasheet ratios 8/32/128/2048 of the prescaler base fc. Developer reference states base fc = 384 kHz fixed (phiT1 20.83 us, phiT4 83.33 us, phiT16 333.3 us, phiT256 5.333 ms). Its TREG3 example (TREG3 = 0x62, about 7,800 interrupts/s) is consistent only with 6.144 MHz as base. Neither Toshiba datasheet describes a clock gear.
- Windows, scrolls, plane priority, colour RAM, OAM and tilemap layouts: model agrees with the developer reference (guide section 8). Window edge inclusivity: documentation ambiguity (full screen 160/152 or 159/151), not resolved.
- Position offset 0x8020/0x8021: documentation says whole display; model applies to sprites only. Puyo Pop mode select rendered both ways (build/shots/puyo_po_sprites_only_vs_whole_display.png): whole-display misaligns planes by 8 px against sprites. Project decision: sprites only (documented deviation).

Prescaler base decision:
- Literal ratio at 6.144 MHz (phiT1 = 1.302 us) was set as default for one run: Faselei! (Japan, Europe) ended in the BIOS power-off state, 44 watchdog expiries each. Cause: timer 2 (TREG2 = 6, T23MOD = 0x05, phiT1) fires every 7.8 us; its interrupt routine (about 140 states, one 8-bit PCM sample written to 0xA2 per interrupt, 24ACB9-24AD09) leaves the main loop one instruction per interrupt (2,189 of each over 3 frames, 215F21 / 24ACB9-24AD09 / FF22BB-FF22BF).
- Default set to fc = 384 kHz (multiplier 16 on the datasheet ratios). Faselei!: 3,220 frames, 0 expiries. hw_test updated (181 checks).
- Faselei! timer registers: T23MOD 0x05; TREG2 6; TREG3 0x62; T01MOD 0x0C; TREG0 1; TREG1 0xBB; TRUN 0x88 (frame 1481), 0x8C (1760), 0x84 (1801); gear 0x80 = 0. Periods at 384 kHz: timer 2 8 kHz, timer 3 490 Hz; at 6.144 MHz: 128 kHz, 7.84 kHz.
- 116-ROM census, 3,200 frames: base 6.144 MHz: 116/116 reach cartridge, 5 end in BIOS or with expiries (Faselei! x2, Neo Turf Masters Beta, Pusher Program, Hanabi); base 384 kHz: 116/116, 3 flagged (Neo Turf Masters Beta, Pusher Program, Hanabi). Hanabi is flagged by final PC in BIOS address space only; it is running, 0 expiries.

Reference comparisons (reference emulator source; not authoritative, not executed; no code copied):
- Confirmed: 515 states/line, VBlank at line 152, OAM/tilemap/palette layout, plane priority order, window and colour decode.
- Ares-referenced and unverified, kept: lowest-numbered sprite wins for colour and priority; compatibility-mode colour tables; BIOS-only 0x87E2 write; 0x8008 visible-part read; line count from 0x8006; colour-RAM high-nibble masks.
- Differences not adopted (documentation takes precedence): background enable on bit 6 only (documentation: bits 7-6 = 10); no LCD inversion (documentation: 0x8012 bit 7).
- Open differences: TI0 pulse placement (model: end of lines 0-151; reference: lines 0-150 plus start of last line), watchdog counter reset on WDMOD write, ADC returns flat 1023, serial stub, RTC without alarm. Flat 1 s watchdog period tried: Pusher Program (76 vs 110) and Neo Turf Masters Beta (21 vs 30) unchanged in outcome; not adopted.
- NgpCraft disassembler: 423,212 of 423,563 instruction lengths agree, 0 length disagreements; its LINK and adc W,B claims contradicted by retail code. CB 81: 1,365 flagged in 101 ROMs, 285 reached by lifter descent, 24 addresses executed (2,927 times, 10 ROMs), 1,341 unexecuted unclassified.

ROM findings:
- Neo Turf Masters (World) (En,Ja): runs. Beta file differs from retail in 2,212 bytes (2,196 save area, 16 single bytes at 256-aligned offsets, each +1). Byte 0x20AC00 (retail 0x0E RET, Beta 0x0F RETD d16 operand C3 F9, XSP -1,597) causes the stack corruption; other 15 bytes irrelevant (each patched alone on scratch copies). Authenticity of the Beta file is not established by the byte comparison (dump corruption is suggested, not proven). Project decision: not treated as a model defect.
- Hanabi (Japan): end-of-run PC FF22A9 is the BIOS interrupt trampoline (PUSH.W (0x6FD4) / RET); not halted, 0 expiries, 0 undefined. 264,844 of 277,678 interrupts are timer 0 / TI0 (TREG0 = 1). Menu screens inspected complete.
- Puyo Pop (World): mode-select edge clipping reported earlier was a mid-slide frame; settled frames complete (yellow body columns 1-158 of 160). Window X 0, Y 4, W 160, H 144; plane 1 scroll (0x00, 0xFC); plane 2 scroll (0x60, 0xFC); registers static across the frame.
- Corrections to earlier statements: dialog top-border clipping (mid-animation frame); Faselei! "timer-2 flood at TREG2 = 6" (timer 2 not started until frame 1760); "literal ratio 2x off in states" (artefact of assuming state = 2 fc ticks).
- Retail renders inspected (no reference frames): Puyo Pop to mode select, character select and play; SNK vs. Capcom: The Match of the Millennium to title, Style Select and fights; Hanabi menus.

Verification (this entry):
- kat 145/145; cyc 80/80; exec2 11871/11871; alu_xcheck 4,500,000 / 0; alu_xcheck2 7,400,764 / 0; spec_check 40,426 encodings / 0 mismatches, 2,560 definedness checks / 0; BIOS lockstep 5,087 blocks, 13,447 instructions, 0 divergences; z80_test 73/73; hw_test 181/181; k2ge_test 41/41.
- Interpreter vs recompiled blocks (both poll hardware at the same unit boundaries: equivalence under a shared scheduling model, not hardware timing precision), state digest at every video line, 2,000 frames per ROM: 116 / 116 identical (first divergence none in every ROM); 1,511,436,145 recompiled blocks executed. First run of this check after the power-hold change; tools/mode_cmp.c power input updated to match boot_sys.
- Not re-run: differential fuzz (323,400 runs) and lifter compile of all ROMs; core and lifter sources unchanged since Entry 6.

Open items:
- Timer 2 / timer 3 base-clock conflict (see Entry 8); state-to-seconds scale and state/prescaler relation; block-level hardware polling (interrupt latency and in-block timing approximate).
- Pusher Program power-off (serial/link not modelled).
- TI0 placement, WDMOD-write counter reset, interrupt priority, micro DMA timing and reference I/O file diff.
- Window edge inclusivity; 1,341 unexecuted CB 81 addresses.
- Not implemented: PSG synthesis and audio output, settings/flash persistence, serial/link, timers 4/5 capture, Win32 frontend, CMake targets. Manuals archive unread.

## Entry 8 — Prescaler base-clock conflict (timer 2 / timer 3)

Conflict: developer reference gives phiT1 = 20.83 us (prescaler table, fc = 384 kHz; the timer 3 example comment "clock = T1 (20.83 us)") and also "~7800 IRQ/s" for TREG3 = 0x62 on phiT1. 98 x 20.83 us = 2.04 ms = 490/s; 7,800/s requires phiT1 = 1.302 us (1 / (98 x 1.302 us) = 7.84 kHz).

Measurements:
- Faselei! (Japan): T23MOD 0x05, TREG2 6, TREG3 0x62, TFFCR bit 5-4 set, TRUN 0x88 (frame 1481), 0x8C (1760), 0x84 (1801). Timer 2 interrupt routine (24ACB9-24AD09, one PCM sample to 0xA2 per interrupt) about 140 states. Both timers share one prescaler.
- Puyo Pop and SNK vs. Capcom: The Match of the Millennium: TREG3 0x62, T23MOD 0x05 (same setting as Faselei!).
- Z80 interrupt routine at 0x38: 45 T-states, constant, in the three titles measured (SNK vs. Capcom, Puyo Pop, Faselei!). Z80 interrupts at base 384 kHz: one per timer 3 match (8.17 per frame), routine share 0.7%; at base 6.144 MHz: 11.5%.
- Timer 2 with TREG2 = 6 needs 6 x phiT1 > 22.8 us (routine length at 6.144 MHz states) for the main loop to progress: phiT1 > 3.8 us. 1.302 us (and 0.651 us) are excluded.

Status: provisionally resolved, pending hardware verification. Base 384 kHz kept as the working hypothesis (phiT1 = 20.83 us). The "~7800 IRQ/s" statement (Hardware-Registers.md timer 3 example, Audio.md section 1.7) is not attainable under the constraint above and is treated as an arithmetic error in the reference. Timer 3 matches: 490 Hz. No code change to the timing model. Not established: the intended Z80 interrupt frequency (the 45 T-state routine cost shows a 490 Hz tick is serviceable, not that it is intended); no document or physical measurement confirms the timing. Remains on the open-items list.

Added: ngpc_z80() accessor (inspection). Tools: build/z80isr.c, z80duty.c, z80irq.c (scratch, untracked).

Open items:
- Prescaler base clock / timer 3 rate: hardware verification pending.

## Entry 9 — Renderer diff against graphics documentation

Scope: Colors-and-Palettes.md, Sprites-and-OAM.md, Tilemaps-and-Scrolling.md, Overview.md, Hardware-Registers.md (sections 5, 8, 9).

Agreement (no change): colour 0x0BGR; palette bank layout (sprite 0x8200, plane 1 0x8280, plane 2 0x8300, background 0x83E0, window 0x83F0); tilemap entry fields; 32 x 32 maps, 8-bit scroll wrap at 256; tile rows big-endian 2 bpp; index 0 transparent; sprite priority codes 0-3; 64 objects; palette numbers 0x8C00+n; 0x8030 bit 7 plane priority.

Disagreement: sprite chaining. Documentation: chain flag on the first slot, extension slot's x/y and flags ignored. Model: flag on the following slot, x/y relative to the previous slot (flag per axis). Evidence (tools: build/oamchain2.c, build/chainscan.py; all 116 ROMs, 3,000 frames, OAM sampled every 100 frames from frame 1500): 42 titles use chain flags; 216 sampled flagged entries, all with both chain bits set on the flagged slot, small relative offsets (x = 8, y = 0; x = 240, y = 8), consecutive tile numbers, preceded by an unflagged anchor slot. Matches the model. Chained logos render intact (Crush Roller title, Cool Boarders Pocket menu). Model kept; documentation statement not adopted.

Not modelled: Character Over (0x8010 bit 7); documentation gives two inconsistent conditions ("64 sprites per scanline", "VRAM access during render") and no threshold.

Open items: window edge inclusivity; TI0 placement; Character Over; no reference frames.

## Entry 10 — TI0 pulse placement against documentation

Scope: Hardware-Registers.md (section 5 timer 0, section 12.1), Effects-and-Raster.md (sections 1.1-1.3, 5), DMA.md (sections 2-4), BIOS.md (Timer0 vector).

Documentation statements:
- Timer 0 clock = TI0, TREG0 = 1 fires "every HBlank" (Hardware-Registers.md).
- 152 visible scanlines x 60 fps = 9,120 IRQ/s with TREG0 = 1 (Effects-and-Raster.md): one pulse per visible line, none during VBlank. DMA.md: 152 triggers per frame, 76 with TREG1 = 2; "start Timer0 only inside VBlank" after RAS.V >= 152.
- HBlank duration about 5 us (about 30 cycles) per line (Hardware-Registers.md 12.1).
- TREG0 = 136 fires at scanline 136 when armed at scanline ~0 (Effects-and-Raster.md).

Model: one pulse at the end of each of lines 0-151 when 0x8000 bit 6 is set (152 per frame, none in VBlank, none when the bit is clear). Pulse is instantaneous.

Agreement: pulses per frame (152); none in VBlank; gate on 0x8000 bit 6; TREG0 = 136 expires after the 136th pulse, i.e. at the end of line 135 / start of line 136, matching "scanline 136" within the +/-1 line the document states.
Not specified by documentation: pulse position within the line (end vs start of HBlank relative to line 0); pulse width (about 5 us stated, not modelled); phase of the pulse relative to RAS.H.
Documentation inconsistency: Effects-and-Raster.md section 5 gives 1 scanline = 6.5 us (about 40 cycles); the same file's 9,120 IRQ/s and 515-state lines at 6.144 MHz give 83.8 us. Not adopted; line length unchanged.
Difference to the reference emulator (reference only): pulses at lines 0-150 plus the start of the last line. Count per frame is equal (152); only the phase differs by one line. Documentation does not decide it. Model kept.

No code change. Open items: TI0 pulse phase within the frame (documentation silent); pulse width; window edge inclusivity; Character Over; no reference frames.

## Entry 11 — Window edge inclusivity against documentation

Scope: Hardware-Registers.md (5.1), Effects-and-Raster.md (7, 11 table), Game-Loop.md (main loop notes), DMA.md (register table).

Documentation:
- 0x8002/03 = window origin X/Y; 0x8004/05 = width (max 160) / height (max 152). Full screen X = 0, Y = 0, W = 160, H = 152; fully closed W = 0, H = 0 (Effects-and-Raster.md 7.1). These values define a half-open range [X, X+W) x [Y, Y+H).
- Effects-and-Raster.md parameter table: "Some games use 159/151 - HW ambiguity".
- Game-Loop.md describes the same four bytes as "window right/bottom bounds and control flags", which contradicts the width/height wording.

Model: inside = x in [X, X+W) and y in [Y, Y+H); outside = border colour (0x83F0 index from 0x8012 bits 2-0). Agrees with the width/height wording and with the full-screen and closed values.

Retail evidence (tool build/winscan.c, build/winscan.py; output build/winscan_out.txt): 116 ROMs, window registers sampled once per frame, frames 1500-2200, 189 distinct (X,Y,W,H) states.
- 112 titles hold X = 0, Y = 0, W = 160, H = 152.
- Wipe states with X+W <= 160 and Y+H <= 152 and non-zero size: 96 states satisfy 2X + W = 160 and 2Y + H = 152 (centred, for example X = 70, W = 20; X = 72, Y = 68, W = 16, H = 16). These are symmetric on a 160 x 152 screen only under the half-open reading (W columns shown). An inclusive reading (W + 1 columns) would make them asymmetric by one pixel.
- No state with W = 159 or H = 151 was observed in the sampled frames. Other observed forms: W/H = 255 (whole screen), H = 160 (above 152, whole height), W = 0 or H = 0 (closed).
- Five Pachi-Slot Aruze Oukoku Pocket - Azteca (Japan) states are off by one from centred (for example X = 76, Y = 73, W = 7, H = 6); consistent with an integer interpolation, not evidence of an inclusive edge.

Result: half-open model kept; supported by the width/height documentation and by retail wipe geometry. The "159/151" note is not observed in retail; the Game-Loop "right/bottom bounds" wording is not adopted. Sampling is once per frame (not per line), so mid-frame window changes are not covered.

Open items: window edge on mid-frame changes; TI0 pulse phase; pulse width; Character Over; no reference frames.

## Entry 12 — Character Over against documentation

Scope: Hardware-Registers.md (5.1, 12.1), Sprites-and-OAM.md (section 4 notes, summary table), Game-Loop.md (section 11).

Documentation:
- 0x8010 bit 7 = CharOver, bit 6 = VBlank, read-only (Hardware-Registers.md 5.1).
- Sprites-and-OAM.md (two places): fires when too many sprites overlap on one scanline; remedy: reduce overlap or hide lower-priority sprites.
- Hardware-Registers.md 12.1 and Game-Loop.md 11: VRAM access during active render "can cause" Character Over (graphics glitch).
- Two causes are documented, not contradictory. No threshold (sprites per line, tiles per line, or cycle budget), no set/clear timing, and no behaviour on the picture when set are given. Maximum sprites: 64 (hard limit).

Model: bit 7 never set (read as 0); bit 6 implemented; writes ignored. No sprite limit applied during rendering.

Retail measurement (tools build/sprdens.c, build/sprdens.py; output build/sprdens_out.txt): 116 ROMs, OAM sampled once per frame, frames 1500-2600, sprites with non-zero priority whose 8-line tile span covers a line (position offset and chaining applied; transparent pixels not excluded). Maximum per ROM: Neo Poke Pro Yakyuu 37, Pachi-Slot Azteca 26, Pachi-Slot Hanabi 24, Densha de Go! 2 22, Metal Slug 1st Mission 21, Neo Derby Champ Daiyosou 21. Per-scanline overlaps of 37 occur in retail frames; whether hardware flags them is not established.

Result: documentation gives no implementable condition; not implemented. A threshold chosen from the retail maximum would be an invented constant. VRAM-access cause: no documented timing window beyond "active render"; not implemented. Retail games' use of the flag (reads of 0x8010 bit 7) not measured.

Open items: Character Over condition and threshold; reads of 0x8010 bit 7 by retail code; TI0 pulse phase and width; mid-frame window changes; no reference frames.

## Entry 13 — Mid-frame window changes against documentation

Scope: Effects-and-Raster.md (1.1, 6.2, 6.5, 7), DMA.md (4.2 Pattern B), Game-Loop.md (main loop order, window_flush).

Documentation:
- "Video registers are updated mid-frame via the Timer0 HBlank interrupt. The K2GE applies changes immediately on the next scanline." (Effects-and-Raster.md 1.1). Applies to video registers in general; window not singled out.
- DMA.md 4.2: MicroDMA channel 0 can be redirected to 0x8002 (word covers WIN_X + WIN_Y) once per scanline (ROM table of four destinations; 0x8002, 0x8020, 0x8032, 0x8034).
- Game-Loop.md: window_flush (LDIRW shadow -> 0x8002-0x8005) is the last step of the main loop, after game logic, not inside VBlank.
- Effects-and-Raster.md 6.5: a write sequence longer than the HBlank budget (about 30 cycles) lands on the next scanline. Same file: scroll registers "latched at line 0" (scroll only; no statement for the window).
- Not specified: the sampling point of the window registers within a line; whether X/Y/W/H are latched per line or per frame.

Model: each visible line is rendered when the line ends (k2ge_render_line, using the register state at that moment). The HBlank pulse is raised before the line is rendered and the interrupt routine runs after it, so an interrupt-routine write first affects the next line; a write between two lines affects the line that follows. Window registers are read per line (no frame latch). No sub-line effect.
Agreement: changes apply from the next scanline; per-scanline MicroDMA writes to 0x8002 take effect line by line; window_flush mid-frame produces a split frame, as the documentation's loop order implies.
Not modelled / not documented: sampling point inside a line; a latch at line 0 for the window (documented for scroll only).

Retail measurement (tools build/winline.c, build/winline.py; output build/winline_out.txt): 116 ROMs, frames 1500-2200, window registers read after every visible line. 45 of 116 ROMs change the window during the visible lines in at least one frame; at most 3 changes per frame. Examples: Samurai Shodown! 2 (281 of 701 frames, 3 changes), SNK Gals' Fighters, Dynamite Slugger, NeoGeo Cup '98 Plus Color (to 159,151,0,0), Metal Slug 1st Mission, Neo Turf Masters, Dive Alert. Change lines fall anywhere in 3-150 (first changes at lines 26, 72, 61, 25, 128, 130, 118, 87), consistent with a once-per-frame write from the main loop (window_flush), not a per-line raster pattern. Whether the real K2GE splits those frames identically depends on the unestablished register sampling point; no reference frames exist.

Open items: window and scroll register sampling point within a line; per-frame latch of the window (undocumented); TI0 pulse phase and width; Character Over; no reference frames.

## Entry 14 — TI0 pulse width and register sampling point against documentation

Scope: Hardware-Registers.md (5.1, 12.1), Effects-and-Raster.md (1.1, 1.3, 6.2, 6.5), DMA.md (2.3, 9.5), Game-Loop.md.

Documentation:
- HBlank duration about 5 us (about 30 cycles at 6.144 MHz); the HBlank routine must fit this budget, "1-2 registers" (Hardware-Registers.md 12.1, Effects-and-Raster.md 1.3, Game-Loop.md).
- A routine that writes four scroll registers "overruns the ~30-cycle HBlank window; the last write lands on the next scanline -> visible tile glitches" (Effects-and-Raster.md 6.5). Implies registers are sampled while the line is drawn, not once per line, with writes after the line boundary affecting the next line's start.
- "The K2GE applies changes immediately on the next scanline" (1.1); scroll "latched at line 0" (6.5, scroll only).
- RAS.H (0x8008, read-only): "horizontal position (time remaining on current line)" (DMA.md 2.3). Units and scale not given.
- Effects-and-Raster.md 6.2: "sub-scanline splits" with TREG0 = 24, 57, 65 given as CPU cycles (about 3.9, 9.3, 10.6 us). Timer 0 clock sources are TI0, phiT1, phiT4, phiT16 (Toshiba timer description); none is one tick per state, and in TI0 mode TREG0 counts HBlank pulses (TREG0 = 136 = scanline 136, same file). The cycle-valued table is not reconcilable with the timer clock sources; not adopted.
- Not documented: pulse position relative to the line, pulse width as an interrupt-visible quantity, sampling instant of any register.

Model:
- TI0: instantaneous pulse at the end of each visible line, before the line is rendered; the interrupt routine runs after the render. Window, scroll, palette and sprite registers are read once, when the line is rendered, at the end of the line (whole-line sampling, no per-pixel effect).
- RAS.H: visible part of the line, 480 of 515 states (3 states per pixel), counted upward in units of 4 states (0-120), 0 in VBlank. Non-visible part: 35 states (5.7 us), close to the documented 5 us / 30 cycles but not derived from it.

Differences:
1. Width: documentation about 30 cycles, model 35 non-visible states for RAS.H and an instantaneous TI0 pulse. Within rounding of the documented figure; no timing behaviour depends on it in the model.
2. Sampling: documentation implies a writes-after-boundary glitch for routines longer than the HBlank window; the model gives a routine a full line before the line is rendered, so the documented glitch cannot occur. Model is more permissive than documentation. Not changed: the documentation does not give the pulse position, the interrupt latency or the sample instant needed to define the window.
3. RAS.H direction: documentation "time remaining" (counts down); model counts up. Retail: 3 of 116 ROMs read 0x8008 after frame 1500 (Memories Off - Pure 3,787,889 reads, Neo Derby Champ Daiyosou 707, SNK vs. Capcom - Gekitotsu Card Fighters (Demo) 50). Experiment on scratch copy (counter replaced by 120 - value): frame digests every 200 frames to frame 1800 identical to the up-count in all three, so these titles do not distinguish the direction. Direction kept (reference-emulator-derived, unverified); documentation wording recorded as the open difference.

Retail reads after frame 1500 (tool: instrumented scratch copy of ngpc.c, scratchpad): 0x8009 read by 22 ROMs (Metal Slug 1st Mission 1,583,893 reads, Cool Cool Jam 1,227,547); 0x8010 read by 6 ROMs (Pusher Program 2,826, Neo Turf Masters Beta 2,717, Pocket Love - if 1,938); in the model 0x8010 bit 7 is always 0, so no retail read has observed it set.

No code change. Open items: pulse position and sample instant (documentation silent); RAS.H direction and scale; Character Over; no reference frames.

## Entry 15 — RAS.H direction and scale against documentation; code change

Scope: DMA.md 2.3, Hardware-Registers.md 5.1, plus retail code that reads 0x8008.

Documentation: 0x8008 = "horizontal position (time remaining on current line)" (DMA.md 2.3); "horizontal raster position (read-only)" (Hardware-Registers.md 5.1). Direction: remaining, i.e. counts down. Quantity: remaining time of the current line. Unit and range: not documented. Applies to every line (no VBlank exception stated).

Previous model (reference-emulator-derived): elapsed visible part, counted upward, 0 to 120 in units of 4 states, 0 in VBlank. Differs from documentation in direction, in extent (visible part only, not the whole line) and in VBlank behaviour.

Retail readers (frames 1500+, instrumented scratch copy):
- Memories Off - Pure: 3,787,889 reads. Eight polling loops (examples at 2005E7, 20061B, 20037A, 2004F8) compare against constant 0x3C in both senses (wait while above, wait while below) and, after the first loop, write 0x8033/0x8035 (scroll Y), 0x8021 (PO.V) and 0x83E0 (background colour) from tables indexed by a line counter, one iteration per line. Needs only that the value crosses 0x3C once per line; the range must therefore exceed 0x3C.
- Neo Derby Champ Daiyosou (209B0B) and SNK vs. Capcom Card Fighters titles (for example 201BFD copies 0x8008 and 0x8009 into RAM): value used as entropy; the direction is not significant. Soreike Hanafuda Doujou reads 0x8008 as a word (with 0x8009), same use.

Change (src/hw/ngpc.c): 0x8008 reads (LINE_FC - lfc) >> 2: remaining states of the current line, 4 states per step (step size not documented; kept from the previous model), 128 at line start, 0 at line end, valid on every line including VBlank. tests/hw_test.c: 5 checks added (counts down, 25 steps per 100 states, bounded by LINE_FC / 4, near zero at line end); 186 checks, 0 failures. k2ge_test 41/41. Frame digests every 200 frames to frame 1800 for Memories Off and Neo Derby unchanged. mode_cmp_all 2000 frames: 116/116 identical (equivalence under shared scheduling only).

Open: scale of the counter (unit and maximum) undocumented; documented value taken as the whole line, not only the visible part.

## Entry 16 — Mid-frame register sampling point against documentation

Scope: Effects-and-Raster.md (1.1, 6.5), Game-Loop.md (section 11), DMA.md (14.5), plus retail write positions.

Documentation:
- Writes apply from the next scanline (1.1); writes issued after the HBlank window land on the next scanline and produce tile glitches (6.5); scroll "latched at line 0" (6.5, comment on the post-VBlank write); game-loop rules say to write video registers once per VBlank, not in game logic (Game-Loop.md 11), which retail code does not follow (see Entry 13).
- Not documented: the sample instant within a line, whether sampling is per pixel, per tile or per line, the position of the TI0 pulse relative to the end of the line.

Model: whole line sampled once at the end of the line; TI0 pulse at the end of the line; a routine started by the pulse writes after the line boundary and first affects the following line.

Retail write positions (model time, frames 1500-2000, 116 ROMs; instrumented scratch copy; output build/writephase_out.txt; writes to registers during visible lines, bucketed in 32-state steps of the 515-state line):
- Window and position offset: 36 ROMs write in visible lines; concentration at line states 288-351 (26,670 and 14,868 writes), which is the Memories Off per-line routine (PO.V written once the remaining-time value passes 0x3C, that is at line state about 275 onward).
- Scroll: 60 ROMs; highest at line states 0-95 (about 487,000, 473,000, 412,000 per bucket: raster interrupt routines started by the TI0 pulse), a uniform floor of about 145,000 per bucket from continuous polling code, a rise at states 288-319.
- Colour RAM: 65 ROMs; line states 0-31 (111,784) and 64-95 (334,406) and 288-351.
- The model delivers interrupt-routine writes at states 0-95 of the line after the pulse; under the documentation's HBlank timing (about 30 cycles) they would fall in the last states of the preceding line or the first of the next.

Result: documentation does not define the sample instant; no code change. Model remains whole-line sampling at line end. One retail routine (Memories Off) writes at line state about 275-350 on every line; under per-pixel sampling those writes would split each line, under whole-line sampling they apply to the whole line; which is correct is not established without reference frames.

Open items: sample instant and pulse position; counter scale; Character Over; no reference frames.

## Entry 17 — Classification of unspecified video behaviour

Rule applied: behaviour the documentation does not specify stays as modelled and is classified "unspecified (no data)". Not open work; reopened only by reference data (frames, hardware measurement, official documentation). None is available in the project.

Unspecified, kept as modelled:
- TI0 pulse position within the line (model: end of line) and width (model: instantaneous).
- Register sample instant within a line (model: whole line at line end).
- RAS.H unit and range (model: 4 states per step, 128 to 0).
- Character Over set condition (model: never set).
- Window edge for 159/151 forms (model: half-open [X, X+W) x [Y, Y+H)).

Remaining implementation scope: T6W28 PSG synthesis and audio output; Win32 frontend (window, input, display); flash/settings persistence; serial/link; timers 4/5 capture; CMake targets; manuals archive unread; Pusher Program.

## Entry 18 — PSG documentation survey

Sources read: docs/DEVREF/04_Audio/Audio.md (sections 1-6), BIOS.md (WAVE_OUT), Hardware-Registers.md (Z80 control, NMI mailbox), docs/NGPC/NGPC Sound Tutorial.doc (text extracted), docs/NGPC/tech-11.txt. Searched without result for T6W28/PSG/sound/DAC content: docs/NGPC/tosslides99.pdf, TMP95C265F/TMP95CS64F datasheet, TMP95C061B datasheet, consolegfx.txt, z80 text files.

Documented:
- 3 tone channels (10-bit divider, F = 3,072,000 / (32 n)) and 1 noise channel; 4-bit attenuation, 0 loudest, 15 silent.
- Z80 ports 0x4000 and 0x4001; byte encodings (first byte bit 7 = 1, bits 6-4 register, bits 3-0 data; tone frequency second byte bits 5-0 = divider bits 9-4; attenuation one byte; noise control one byte: bits 1-0 rate select N/512, N/1024, N/2048 or tone 3, bit 2 white/periodic, shift register reset on control write).
- Main-CPU side: 0x00B8 Z80 reset/start, 0x00B9 sound chip activation, 0x00BA Z80 NMI, 0x00BC comm, 0x00A0/0x00A1 direct PSG writes, 0x00A2/0x00A3 DAC left/right.
- BIOS WAVE_OUT: 8 kHz 8-bit mono PCM.

Not documented (no source in the project):
1. Port-to-output mapping: Audio.md 1.1 assigns 0x4000 to the right channel and 0x4001 to the left; 1.2 and the tutorial assign 0x4000 to noise and 0x4001 to tones 1-3. Which port feeds which output and what each port latches is unresolved.
2. Noise generator: shift register width, feedback taps for white and periodic, seed, output bit, meaning of N in N/512..N/2048.
3. Attenuation step size and output amplitude per level; mixing levels of the four channels and of the DAC.
4. Divider value 0 behaviour (tutorial gives range 0-1023, formula 1-1023); channel initial phase and level; behaviour after power-on and on 0x00B9 = 0xAA.
5. DAC format (width, signedness, range, relation to PSG) and output behaviour of 0x00A2/0x00A3.
6. Latch behaviour of the tone data byte when no latch byte preceded it, and which register a second byte applies to after an attenuation or noise write.
7. Host output format (not hardware; implementation choice).

Status: PSG synthesis not started; items 1-6 unspecified.

## Entry 19 — Reference emulator repository: PSG provenance search

Scope: full source release of the reference emulator (4,221 archive entries, 3,633 files; extracted to an isolated scratch directory, never built or run). Provenance only; no implementation read, adopted or derived.

Findings:
- Component directory ares/component/audio/t6w28 (4 files) and ares/ngp/psg (3 files) contain the only T6W28 references (plus build lists and the include in ngp.hpp). The component header describes it in one line, "T6W28 (SN76489 variant)". The SN76489 component header gives "Texas Instruments SN76489". No other comments describe behaviour.
- Comment lines in both components and in ares/ngp/apu: no URL, no datasheet name, no citation, no author or contributor attribution, no measurement note, no TODO/FIXME, no mention of hardware verification.
- Repository-wide search (documentation files, README, LICENSE, dependency manifest, tools, tests, thirdparty): no T6W28 documentation, no datasheet, no research note. README and LICENSE credit "ares team, Near et al" generically. The tests directory covers arm7tdmi, i8080, m68000 only. thirdparty has no PSG material (the only SN76489 text is a VGM file-format note in the ymfm example renderer, unrelated to the T6W28).
- The archive holds no version-control history, issue tracker, wiki or pull requests, so no commit message or discussion supporting any decision is available locally.

Result: the reference emulator's local repository supplies no original source (datasheet, measurement or citation) for its T6W28 behaviour. Nothing from it is adopted. PSG items 1-6 of Entry 18 remain unspecified.

## Entry 20 — SN76489AN datasheet and T6W28 secondary sources

Sources: docs/texas_instruments_sn76489an.pdf (9 pages, scanned images, read visually); web page "Sound chip support" of a VGM analyzer (secondary, tool documentation, no citations).

SN76489AN datasheet (official, for the SN76489 only; T6W28 is described elsewhere as a variant, so it applies where the NGPC documents agree):
- Tone: 10-bit counter decremented at N/16, borrow toggles the output flip-flop; f = N / (32 n), N = clock in Hz. Audio.md's formula 3,072,000 / (32 n) is the same formula with N = 3.072 MHz.
- Attenuation: four bits, weights 2, 4, 8, 16 dB, additive (A3 = 2 dB ... A0 = 16 dB; byte bit 3..0 = A0..A3 as printed), all four set = OFF; maximum non-off attenuation 28 dB. Typical values 2/4/8/16 dB, limits 1-3 / 3-5 / 7-9 / 15-17 dB. Matches the 4-bit 0..15 attenuation in Audio.md (value x 2 dB, 15 = off). Output: analog summing amplifier over three tones and noise; absolute channel amplitude not given.
- Noise: shift register with exclusive-OR feedback, protected against the all-zero state; FB bit selects periodic (0) or white (1); shift register cleared on any noise control write; shift rate N/512, N/1024, N/2048 or tone generator 3 output (block diagram: N/16 / 16 / (2, 4, 8)). Register width, tap positions, seed, output tap and the zero-lock correction are not given.
- Interface: register address latched on the first byte (bit 7 = 1, three-bit register field, four data bits); frequency update is two bytes, the second byte (bit 7 = 0) carries the six most significant bits and later second bytes continue into the same latched register; attenuation and noise control are single-byte. Register codes 000/001 tone 1 frequency/attenuation, 010/011 tone 2, 100/101 tone 3, 110/111 noise control/attenuation. Identical to Audio.md section 1.3-1.4 (0x80..0xF0).
- Printing errors in the datasheet: Table 4 prints tone 1 attenuation as 000 (duplicate of tone 1 frequency); Table 3 prints the second row as NFO NFI = 0 0 (duplicate of the first). Audio.md's order (0 = N/512, 1 = N/1024, 2 = N/2048, 3 = tone 3) resolves both consistently.

T6W28-specific statements (secondary, not original):
- Quote supplied for review ("noise pitch is independent of channel 3; free panning stereo"): not found on the web page loaded from the supplied address (page text searched; no match for the quoted wording). Source of the quote unestablished.
- The page's T6W28 row: 3.072 MHz stereo PSG; 3 tones and noise; tone periods, noise clock and mode, left and right attenuation; DAC write log for left and right DAC waveforms. Consistent with independent left/right attenuation and a separate noise clock; gives no register layout, no port assignment, no noise taps and no DAC format.
- Cross-check: NGPC Sound Tutorial (Entry 18) writes a tone-3 frequency through the noise-side port (0x4000) and states it is separate from tone 3 on the other port; consistent with an independent noise pitch.

Effect on Entry 18 gaps:
- Gap 3 (attenuation): step size and off level resolved for the SN76489 (2 dB per step, 15 = off). Not resolved: absolute amplitude, mix weights, whether dB is amplitude or power, T6W28 differences.
- Gap 2 (noise): meaning of N resolved (3.072 MHz by consistency); rates, feedback selection and reset-on-write resolved; width, taps, seed, output tap not resolved; noise-rate source "tone 3" on the T6W28 side not resolved.
- Gap 6 (latch): latched-register behaviour resolved for frequency data bytes; a data byte after an attenuation or noise write not specified.
- Gap 4 (divider 0, power-on state): not resolved.
- Gap 1 (port to output mapping) and gap 5 (DAC): not resolved.

## Entry 21 — Project decision: scope of fidelity

Decision: perfect hardware fidelity is not a goal in itself. Targets: games run, audio and video are good. Host-side enhancement permitted. Where documentation is silent, the choice is made for result quality and recorded as an assumption. Register semantics and software-visible timing remain as documented so that games run. Enhancements are separable from the faithful path.

## Entry 22 — PSG and DAC output (src/hw/psg.c, psg.h)

Implemented: T6W28-style sound generator (3 tones, 1 noise, separate left/right attenuation) and the two DAC outputs, rendered to 48 kHz interleaved stereo 16-bit through a 16,384-frame ring buffer (ngpc_audio_read, ngpc_audio_available, ngpc_audio_set_gain). Driven from ngpc_advance_fc in fc ticks: counters tick at fc / 32 (192 kHz = N / 16 with N = 3.072 MHz), one output frame per 4 counter ticks. Inputs: Z80 writes to 0x4000 / 0x4001; main-CPU writes to 0x00A0 / 0x00A1 (direct), 0x00A2 / 0x00A3 (DAC), 0x00B9 (0x55 on, 0xAA off).

Documented behaviour used: register byte format, two-byte frequency with latched register, f = 3,072,000 / (32 n), 4-bit attenuation 2 dB per step with 15 = off, noise control (feedback bit, rate N/512, N/1024, N/2048, generator output), noise register cleared on control write.

Retail usage measured (tool: instrumented scratch copy, 116 ROMs, frames 0-2400): 115 titles write PSG data (Pusher Program none). Port 0x4001: tone 1/2/3 frequencies, tone and noise attenuations. Port 0x4000: tone and noise attenuations (equal counts to 0x4001: 740,259 / 740,257 tone 1; 538,409 each noise), noise control, and register 4 (85,502 writes, each with a data byte), never tone 1/2 frequencies. Conclusions applied: attenuation is per side (stereo); register 4 on 0x4000 is a separate frequency (the noise generator's own); noise control exists only on 0x4000.
DAC values written by retail code (Faselei!, Puyo Pop): concentrated at 96-159, centre 0x80 (unsigned); both channels carry the same values in the sampled titles.

ASSUMED (no provided document; chosen for result quality; listed in the source header):
- A1 port 0x4001 = left, 0x4000 = right.
- A2 divider 0 behaves as 1.
- A3 noise: 15-bit shift register, seed 0x4000, white feedback bit0 XOR bit3, periodic bit0, output bit 0.
- A4 noise rate 3 shifts on the rising edge of the noise generator's own frequency flip-flop.
- A5 voice amplitude 0.2 x 10^(-2 att / 20); four voices sum to at most 0.8 full scale.
- A6 DAC unsigned 8-bit, centre 0x80, 0.5 full scale, silent until first write, no step on entry.
- A7 box-filter decimation (4 counter ticks per frame); one-pole high-pass about 15 Hz on the mix.

Verification:
- tests/psg_test.c: 24 checks, 0 failures (silence at power-on; 440 Hz, 880 Hz, 220 Hz tones within 1%; two-byte latch; 2 dB attenuation steps and off; left/right independence; noise control write, white versus periodic, noise attenuation, noise control only on 0x4000, noise generator's own divider; DAC centre, step and decay; 0x00B9 off).
- hw_test 186/186 with the PSG linked.
- Audio render of four titles, 2,400 frames each (tools/audio_dump.c; output build/audio/*.wav): 40 s each; no clipping, DC about 0, 31-38 of 40 seconds active, peak 0.66-0.70, dominant tones 117, 131, 166, 233 Hz (musical pitches). Subjective quality of the sound not assessed (no listening performed).
- Interpreter/recompiler comparison re-run with the PSG linked (see next entry).

Not implemented: stereo DAC differences beyond the two channels, enhanced-mode options (resampling filter selection, stereo widening, mixer), Win32 audio output.

Interpreter/recompiler comparison with the PSG linked (tools/mode_cmp_all.py, 2000 frames): 116/116 identical.

## Entry 23 — Audio capture tools; Last Blade playthrough render

Tools: tools/audio_dump.c (cartridge run with scripted input, optional framebuffer snapshots, WAV output; GAME_BTN, GAME_BTN_FILE, SNAP), tools/sound_test.c (boots to a frame, blocks the game's mailbox writes, sends one command byte, records WAV). System layer additions: ngpc_mailbox_block, ngpc_mailbox_send (sound test only).

Last Blade - Beyond the Destiny (USA, Europe): 24,000-frame run with scripted button input (build/lb_script.txt): game progresses through four fights (forest, forest with sea, sunset stage); rendering of backgrounds, sprites and dialogue inspected in snapshots every 1,000 frames. Audio render build/audio/lb_long.wav (404 s, peak 0.76, rms about 0.12 during music) split at silences into segments build/audio/lb/segment_1..7.wav: segment 1 BIOS start-up (0-21 s), segment 3 (29-179 s) first stage music, segment 5 (186-301 s) second stage music, segment 7 (308-404 s) third stage music; segments 2, 4 and 6 are short transitions.
Sound-test command injection (commands 0x00-0x3F at frame 1700): every even command produced the same 8-second sound, every odd command nearly silence; the mailbox byte is not a song selector in this title's driver at that point, so song selection by injected command is not usable.
Subjective quality not assessed (no listening).

## Entry 24 — Frame time base and Z80 interrupt rate (Last Blade)

Frame time base: one frame = LINE_FC 515 x LINES_TOTAL 199 = 102,485 fc at 6,144,000 Hz = 59.95 Hz; no wall-clock pacing exists (no frontend); tool output (WAV) follows emulated time (48,000 output frames per 6,144,000 fc). Observation: ngpc_run(LINE_FC) does not carry instruction overshoot into the next call, so tools that call it once per line run 0.4-0.8% more emulated time than frames x 102,485 fc (lb_long.wav 403.66 s for 24,001 tool frames; 400.35 s nominal). Video line/frame events are generated inside ngpc_advance_fc and are unaffected.
Z80 interrupt (timer 3 output): Last Blade sets T23MOD 0x05 (timer 3 clocked by T1), TREG3 0x62 (98), TFFCR 0xFC. Model (384 kHz prescaler base, T1 = 20.83 us): 8,240 toggles per 1,000 tool frames = 494 Hz. Developer reference Audio.md 1.7 states about 7.8 kHz, which corresponds to T1 = 1.302 us (8 / 6.144 MHz), 16 x faster and inconsistent with the 384 kHz base stated in the same reference. Scratch run with timer 3 only at 16 x: 131,827 toggles (7.9 kHz); Z80 writes to the PSG per 1,000 frames 47,495 (model) vs 17,535 (16 x); tone-register change rate 10.0 /s (model) vs 18.0 /s (16 x), i.e. the 16 x rate makes the music faster, not slower. No project source changed for this entry (scratch copies only).
Model rate: tone-register change intervals cluster at 57, 115 and 230 ms (ratio 1:2:4).
Open: absolute tempo reference not available; user report: music sounds too fast.

## Entry 25 — Reference recording analysis (docs/ ... Vicissitudes (TLB1 Battle 3).mp3)

File: MPEG-1 Layer 3, 44.1 kHz stereo, VBR 32-256 kbps, 66.5 s, ID3v2 tag 444,005 bytes (embedded picture). Decoder: Python package miniaudio (installed with user approval); analysis scripts in the scratchpad, not in the project.
Reference measurements: rms 0.080, peak 0.36; onset-autocorrelation beat period 0.46 s (130.4 BPM), strong sub-pulse 0.23 s; most energetic pitch classes E, G, F, A, D, C.
Model output (segments 3, 5, 7 of build/audio/lb): PSG tone-change grid 57 / 115 / 230 ms (115 ms = reference 0.23 s / 2); onset periods 0.93, 0.58, 0.35 s. Chroma time-warp fit of the reference against each segment (scales 0.5-2.0, all offsets): best scores 0.32-0.34 for every segment and scale, no distinct match (not distinguishable from chance), so no segment identified as the same piece and no speed ratio derived. The reference is a different arrangement from the cartridge music; pitch-class comparison is therefore weak evidence.

## Entry 26 — Last Blade sound code extraction (rip/last_blade)

Extracted from the cartridge: Z80 sound driver (cart 0x1EA9C4, 2,741 bytes; recursive disassembly tools/z80dis.py, 637 instructions), main CPU sound code (disassembly 0x3EF506-0x3EF66E), instrument table (0x1EB479, 9-byte records), song table (0x1EB57F, 28 entries, ids 0x00-0x1B), song entries and track data, and a 4 KB Z80 RAM image per id produced by running the cartridge's own loader (0x3EF5E5) as a subroutine (tools/z80_image.c). Index: rip/last_blade/INDEX.txt.
Findings: Z80 IRQ (0x0038) increments an 8-bit tick counter in A'; the main loop derives tempo from the tick delta. Main CPU code sets timer 3 for a 2,000 us interrupt period (TREG3 = WA x 1000 / 0x5000 = 98, T1 clock), i.e. 500 Hz designed; model produces 494 Hz (T1 = 20.83 us), a 1.2% difference. The developer-reference figure of about 7.8 kHz (Audio.md 1.7) is not what this driver requests. Entry 24's 16 x experiment is therefore not applicable.
Earlier sound_test command injection (mailbox byte alone) could not select songs: a song is loaded into Z80 RAM by the main CPU loader (id -> song table entry) before a command byte is meaningful.
Song data decoding (track format) not yet done; renders not produced in this entry.

## Entry 27 — Track format decode, track dump, diffs (Last Blade, sound set id 0x0D)

Decode: bit-stream grammar derived from the Z80 driver code (bit reader 0x048F, event routines 0x0309/0x032E/0x037F/0x0479, command table 0x03E6 with handlers 0x042E, 0x0441, 0x0472, 0x02D4, 0x02EA) and implemented in tools/lb_track.py; full description in rip/last_blade/INDEX.txt. Driver disassembly regenerated from execution coverage (1,712 executed addresses, 1,842 instructions). Not decoded: meaning of parameter commands 0-3 beyond their field widths, and the envelope/bend stage between note and PSG divider (0x0774-0x0900).
Dump: rip/last_blade/track_dump_id13.txt, channels 0-2 of the music started at frame 1966 (streams 0x0B42, 0x0BC0, 0x0C52; record 0x0B38, three tracks).
Diff 1 (decoder versus the cartridge's driver): z80_trace logs every bit-field read the driver performs (instrumented after each Z80 instruction via ngpc_set_z80_hook). Over frames 1905-6500 the decoder's read sequence equals the driver's: channel 0 2,279 of 2,279, channel 1 3,839 of 3,839, channel 2 1,770 of 1,770 (7,888 of 7,888). Two decoder defects were found and fixed by this diff: byte alignment after loop commands (op4/op5), and the call/return commands (op7/op8). A logging defect (repeat of the same pc after an interrupt return) was fixed in z80_trace.
Diff 2 (chip versus the driver's PSG register stream; tools/psg_audio_diff.py, audio 6,500 frames from audio_dump): 644 pitch runs (constant divider, at least 80 ms): error mean -0.08 cents, median 0.02, 95th percentile 2.90, maximum 10.46 (short windows); level against attenuation over 13 values (2-14): slope -1.99 dB per step (documented -2.00), residual 0.10 dB. This compares the chip with the documented relations using real driver traffic; it is not a comparison with hardware.
Added: ngpc_set_z80_hook (ngpc.c/.h) and psg_set_trace (psg.c/.h), inspection callbacks, default off. psg_test 24/24, hw_test 186/186 after the change.
Timing: the main CPU requests a 2,000 us Z80 interrupt period (Entry 26); song time unit not yet mapped to seconds; the report that the music sounds too fast remains open.

## Entry 28 — Tempo mapping (Last Blade sound driver)

Mapping from the driver code (routine 0x024A and command 6): seconds per duration unit = 1250 / (4 x T x f); T = tempo command value, f = sound CPU interrupt rate. Waits: a command event with a repeated duration code waits 0 and clears the stored duration (routine 0x0309); decoder corrected (reads unchanged, 7,888 of 7,888 identical).
Measurement (set 13, T = 66, frames 1905-6500, 1,112 events on three channels): 9.667 ms per unit, residual std 1.7-2.7 ms; formula 9.585 ms at 494 Hz (model interrupt rate), 9.470 ms at 500 Hz (rate requested by the main CPU). The 0.8% excess over the formula follows from interrupts not taken while the sound CPU has them disabled (model behaviour; hardware behaviour not measured).
Result: 48 duration units (the unit of the set-13 note lengths 6-96) = 464 ms = 129.3 BPM; reference recording beat period 0.46 s (130.4 BPM); onset analysis of the model audio finds the 0.23 s pulse (24 units) of the reference. No evidence of a tempo error in the model for this song (difference 0.8%, within the reference measurement resolution of 0.01 s).
Tempo values T in the first events of other sets: id01 62, id05 88, id06 79, id09 64, id12 79, id14 152, id16 62, id17 102, id20 50, id21 52, id22 81, id25 81 (13 of 197 records recognised this way).
Open: reported "too fast" impression not reproduced by timing measurement for set 13; which song was heard is not identified.

## Entry 29 — Project decision: scope and method

Project decision: the project is a recompilation framework; the criterion is games running in a state equal to or better than the original hardware, not hardware fidelity. Unknown behaviour is guessed and logged as an assumption; behaviour that cannot be guessed, and failed attempts, are logged as unknown or failed. Audio reviewed by the project lead as acceptable; any tempo or level adjustment is a post-processing matter. The tempo item of Entry 28 is closed without further work.

## Entry 30 — Windows player (src/frontend/win32_main.c)

Implemented: window (160x152, integer scaling, full screen F11), keyboard input (arrows, Z = A, X = B, Enter = Option, P = power, F5 reset, [ ] volume, Esc quit), audio output (waveOut, 48 kHz stereo 16-bit, six 20 ms buffers, oldest audio dropped when production outruns playback), frame pacing from emulated time (59.95 Hz, resynchronisation after stalls), automatic power-button press for the first 40 frames, flash persistence (changed cartridge written to ROM.sav on exit, loaded on start), --frames N smoke-test mode without a window. CMake target recopocket (WIN32 only).
Measurements: interpreter-mode throughput 2,400 frames in 5.0 s (about 480 frames per second, 8 times real time); Last Blade run in the window with key presses sent: BIOS language screen, then the game's fight screen rendered correctly (screenshots build/shots/player_ab.png); process responsive, 22 MB.
Not verified: audible output (no listening), recompiled-block mode in the player (interpreter used), controller input, window behaviour on other displays.

## Entry 31 — CB 81 address classification

Tooling: tools/coverage.c (per-instruction execution bitmap and main-CPU data-read bitmap of the cartridge, via ngpc_set_exec_hook / ngpc_set_read_hook added to the system layer; read hook covers data reads only, not fetches); build/covall.py runs all 116 ROMs, 3,000 frames each, varied button script (12 button combinations, 6-frame presses every 24 frames after frame 150). Run time 138 s for all ROMs.
Result for the 1,365 flagged CB 81 addresses (101 ROMs): executed 156 (previously 24; 2,000-frame single-button runs); in lifter-reached code, not executed 258; not reached 951 (of these 775 lie more than 1,024 bytes from any lifter-reached instruction, 136 within 1,024, 37 within 64, 3 within 8); read as data 0 (class precedence: executed, lifted, data-read, not reached).
Interpretation (assumption): the 951 unreached addresses are byte patterns inside data or code not reached by the entry-point descent; the 258 lifted-unexecuted are real code paths not exercised by the script. No hangs, no undefined-instruction events in any run.
Unknown: effect of the documented silicon defect of the CB-prefix register forms on real hardware; the model executes the documented operation.

## Entry 32 — Timers 4/5 capture and flip-flops

Source: TMP95C061 datasheet section 3.9 (pages rendered from the image-only PDF). Implemented: capture registers CAP1-4 (0x34-0x37, 0x44-0x47, read-only), software capture (T4MOD/T5MOD bit 5 written 0 loads UC4/UC5 into CAP1/CAP3; bit reads 1), capture mode 11 (CAP1/CAP3 at TFF1 rising edge, CAP2/CAP4 at falling edge, including software writes of 0x25 that change TFF1), flip-flops TFF4/TFF5/TFF6 with invert triggers (CAPnT, EQnT, CAP2T5, EQ5T5) and software control (T4FFCR/T5FFCR, fields read 11), double buffer of TREG4/TREG6 (T45CR 0x3A bits 0/1; buffer transferred at match with TREG5/TREG7). Reset values: T4MOD/T5MOD 0x20.
Not modelled: capture modes 01 and 10 (TI4-TI7 pins are not driven on this machine), TFF4-6 pin outputs, INT4/INT6 from capture edges.
T45CR (0x3A) bit positions checked at full resolution (datasheet page 95C061B-111, Figure 3.9 (9)): bit 0 DB4EN, bit 1 DB6EN, bits 2-3 PG0T/PG1T (pattern generator triggers, stored, not modelled), bit 7 reads 0. Initial reading was from a 40 dpi overview. UC value at a TFF1 edge is the counter value at the start of the current advance step.
Tests: hw_test 206 checks, 0 failures (20 added); psg_test 24/24; interpreter vs recompiled 116/116 identical (2,000 frames).

## Entry 33 — Player in recompiled-block mode

tools/build_player.py: lifts the cartridge, compiles it with the recompiled BIOS and the player into one executable (weak block tables in the player; without them it interprets; --interp forces interpretation; CONSOLE=1 builds a console-subsystem variant for smoke tests). Build time for Last Blade 3.7 s.
Measurements (Last Blade, 2,400 frames, no pacing): recompiled 3.9 s (10,120,248 block executions), interpreter 5.1 s; framebuffer digest identical (3D64EA94). Window title "RecoPocket (recompiled)", process responsive, CPU 0.6 s in 6 s. Speed-up 1.3x; remainder of the time is peripheral, video and audio emulation.
Not verified: audible output; other ROMs in the player (build is per ROM; full comparison 116/116 identical covers the system layer).

## Entry 34 — Serial channel 0 and link cable

Reference: link-cable documentation (protocol, BIOS COM ABI, compatibility and netplay-transport pages, read 2026-12-11). Method taken from it: the console runs the real BIOS COM routines and the cartridge's own link code; the framework supplies the UART device and the cable. Nothing of the link protocol is implemented in the framework.
Device (src/hw/ngpc.c): SC0BUF (0x50) double-buffered transmit, receive buffer with overrun flag (SC0CR bit 4, error flags cleared on read), INTTX0 when the transmit buffer moves to the shift register, INTRX0 per received byte, receiver gated by SC0MOD RXE, transmitter gated by /CTS when SC0MOD CTSE = 1; byte time = 10 x 16 x BR0CR divider x prescaler (3,200 fc ticks = 520.8 us at BR0CR 0x05, i.e. 19,200 baud); /RTS = port 0xB2 bit 0 (0 = asserted), reset value 1. API: ngpc_link_attach / ngpc_link_rx / ngpc_link_peer_rts / ngpc_link_rts. Without a peer the transmitter is never blocked and bytes are discarded (assumption).
Transport (src/frontend/link_tcp.h, player options --link-listen PORT / --link-connect HOST:PORT): TCP, two-byte messages (tag 0 data byte, tag 1 /RTS level), peer disconnect detaches the link. /RTS is reported as asserted if it was asserted at any time since the last poll (every 16 lines): the BIOS deasserts it for 340-5,300 fc ticks every frame, which over a delayed connection made the peer's transmitter stall.
Observed: two unmodified Last Blade instances (interpreter, scripted buttons) complete the identity exchange without any host-side calls: one side sends FC 02 00 95, the other FD 02 00 95, followed by F0 idle exchanges in both directions (184 data bytes per side in 3,000 frames) - the structure given in the documentation, with protocol revision 02 and catalogue word 0x0095 for this cartridge (documentation example: 01 / 0x0030). Player in recompiled mode, 3,000 frames: 4 bytes each way, identical framebuffer digests on both sides.
Tests: hw_test 221 checks, 0 failures (15 added: transmit timing, /CTS gating, double buffering, CTSE off, /RTS edges, receive, overrun, RXE off, no peer).
Not verified: gameplay exchange (F8 frames) and teardown (needs navigation to the cartridge's link mode); games with their own serial handlers (SNK vs. Capcom, King of Fighters R-1/R-2); behaviour with high latency; real-hardware /CTS state with no cable.

## Entry 35 — Link gameplay exchange (two Last Blade consoles)

Tool: tools/link_nav.c (one console, optional TCP cable, scripted buttons, PPM snapshots). Navigation found by snapshots: title screen (PRESS A BUTTON, A at frame 1450) -> menu 1P PLAY / VS PLAY / ??? / GAME OPTION (Down, A at 1500/1540) -> Player Select -> VS Mode settings (GAME TIME 60, ROUND SET 2, REPEL, STAGE RANDOM, HANDICAP) -> fight. Both instances run the same script, A button every 80 frames from 1700.
Result (3,500 frames, interpreter, cable paced 1 ms per frame): both consoles leave the menu together, show the same characters (Kaede left, Moriya right) and enter the fight "Ready" screen, round timers 58/59, 53/53, 48/48, 43/43 at the sampled frames. Cable traffic per side: 2,695 / 2,699 bytes, composition on side A: F8 1,596, F1 293, F0 227, F9 10, F5 9, F2 and payload bytes the rest. Sequence: FC 02 00 95 / FD 02 00 95 handshake, F0 idle exchange (player select), barrier base F1 with payload (F5, F9 acknowledgements) for the settings screen, then F8 gameplay frames: each side sends F8 00 00 (no inputs pressed) once per frame, alternating with the peer's - the documented gameplay frame shape.
Not verified: F8 frames carrying controller input (no fight buttons scripted), teardown (FE) and disconnect behaviour, the three own-handler cartridges, frame-rate lock under latency, recompiled mode through the whole sequence (recompiled player verified only for the handshake, Entry 34).

Regression after serial device (Entries 34-35): interpreter vs recompiled 116/116 identical, 2,000 frames; hw_test 221/221 after the T45CR mask change.

## Entry 36 — Scripted fight inputs over the cable (Last Blade)

Script: side A RIGHT held 25 frames plus A at offsets, side B LEFT held 25 frames plus B (tools/link_nav.c, env GAME_BTN), 3,700 frames, interpreter, cable paced 1 ms per frame.
Result: F8 payload pairs carry the inputs (00 08 = right, 04 00 = left, 00 18 = right + A, 24 00 / 24 08 = left + B, symmetric on both consoles); four sampled screens pixel-identical on both consoles; final digests identical (E102E114); bytes tx/rx 2,913/2,915 and 2,915/2,911.

## Entry 37 — Cartridges with their own serial handler

tools/link_nav.c gained REACT (pixel-triggered button steps; len < 0 = repeat press until the pixel matches). Navigation of SNK vs. Capcom - The Match of the Millennium: title (cyan pixel 120,36) -> MAIN MENU -> VS MODE (RIGHT) -> VS submenu -> ONE VS -> Style Select -> VS screen -> fight; A presses every 100 frames after frame 3,300.
SNK vs. Capcom (5,100 frames, two interpreter consoles, cable paced 1 ms per frame): handshake byte 0x92 exchanged both ways, then 00 polling and 0x10 command bytes (103), 0xFF x6; both consoles reach the VS screen, READY and the fight (Kyo vs Ryu), round timers 57/52/48 (A) and 57/53/48 (B). Link bytes tx/rx 1,043/1,045 and 1,045/1,043. The game's own receive handler (vector 0x6FE4 path) ran on the serial device model with no host assistance.
King of Fighters R-2 (World): MAIN menu -> VS MODE -> GAME SELECT (TEAM / SINGLE) -> both consoles reach MEMBER SELECT; handshake byte 0x91 both ways; 6,900 frames, 208/209 bytes, final digests identical (38071E75). Script only pressed A; match start not reached.
King of Fighters R-1: no such file in the library (only R-2 variants, Beta and Version 2 Beta; Beta variants not linked).
Not verified: KOF R-2 gameplay frames; the Beta variants over the cable.

## Entry 38 — Latency against the cable (Last Blade, real-time pacing)

Tools: tools/link_proxy.py (order-preserving TCP delay proxy; delay applies after the first F8 frame; optional abrupt cut), link_nav PACE=2 / RT_FROM (59.95 frames per second from a given frame).
Zero added latency, 4,000 frames: both consoles in the fight, digests identical (3657F5ED), 2,744/2,751 bytes.
One-way delay with F8 traffic delayed (results vary from run to run; the host runs both consoles and the proxy in real time): 3 ms - one console showed LINK ERROR while the other kept fighting (digests differ, 3,162 bytes); 8 ms and 14 ms - both consoles in the fight at sampled frames, 106-139 bytes in the run; 25 ms - both consoles on "RETRY AGAIN AT FIRST" (digests identical, 388 bytes); 75 ms - one console fighting, the other "PLEASE WAIT"; 150 ms - same pattern.
Finding: the cartridge's own link timeout is reached at one-way delays of 25 ms and above in this setup; behaviour between 3 and 14 ms is not consistent. The framework does not add or hide latency. No bytes lost or reordered at any delay (cable messages in order; proxy counts match).
Receive-side flow control (hold delivery while the receive buffer is full) was tried during this run and reverted when throughput dropped; the drop was later traced to menu navigation timing, so the change was not re-tested.
Connect retries in link_tcp.h reduced from 100 to 10 (refused connections took about 2 s each on this host).
Not verified: latency behaviour of the other cartridges; cable loss (dropped bytes); latency below 3 ms.

## Entry 39 — Recompiled mode, extended

Interpreter vs recompiled blocks, system-layer comparison, 6,000 frames, 116 ROMs, scripted buttons: 116/116 identical (SUMMARY line).
tools/build_link_nav.py builds link_nav with the cartridge and BIOS recompiled. Link pairs (Last Blade): interpreter + interpreter, recompiled + recompiled and interpreter + recompiled complete the identity exchange and reach the fight; recompiled pair 3,919/3,912 bytes, mixed pair 1,351/1,360 bytes. Frame-aligned screen comparison between the two consoles of a pair was not usable (consoles start unpaced and are not aligned by frame index; one console ending its run shows LINK ERROR on the other), so pair-level state identity in recompiled mode is not established beyond the earlier 3,000-frame recompiled pair (identical digests 46E9BAB4) and the digest 3657F5ED seen in an interpreter pair (4,000 frames) and a mixed pair (4,500 frames).
GUI player rebuilt (the previous build predated link support and ignored --link-listen).

## Entry 40 — Teardown

Peer process killed mid-fight (zero latency): the other console exited normally (code 0), 3,200 frames completed, no process left.
Cable cut by the proxy at 22 s (abrupt close with reset): both consoles exited normally (code 0), no hang, no process left.
Console player pair (headless, 300 and 900 frames): the peer closing first leaves the listener running to the end, both exit code 0.
GUI player closed through the window close message (alone, and with a link peer attached): exit within 5 s, code 0, no process left; the peer ran on to its frame limit.
Game-level teardown (FE message after leaving the link menu): not exercised. Cartridge flash file after close: not inspected.
Tests at end of stretch: hw_test 221 checks, 0 failures.

## Entry 41 — Z80 interrupt rate halved (sound ran at twice the speed)

Report (project lead, listening to the player): sound too fast, no artifacts; the earlier timing measurements (Entries 24-28) were taken as agreeing with the cartridge code and did not reproduce it.
Diff against the reference emulator source (reference only, not authoritative): prescaler ratios identical (phiT1 128 states, phiT4 512, phiT16 2,048); Z80 clock identical (fc / 2); CPU step unit identical; difference found in timer 3 output: reference raises the Z80 interrupt on the rising edge of TFF3 only (apu.irq set when TO3 becomes 1), the model raised it on every inversion (every match).
Change (src/hw/ngpc.c): ff3_set(); Z80 interrupt on the 0->1 transition of TFF3 only, including software set/invert through TFFCR. Basis is the project lead's report plus the reference behaviour; no provided document states the edge. Unverified against hardware.
Measurement (Last Blade, 2,400 frames, Z80 entries at 0x0038): before about 490 per second (Entry 24: 494), after 242.5 per second. Music tempo derived from that tick (Entry 28 formula) halves accordingly.
Consequence for earlier entries: the reference-recording tempo agreement in Entry 28 (129.3 vs 130.4 BPM) belonged to the doubled rate and is not evidence for the new rate; Entry 29's closure of the tempo item is withdrawn.
Player frame pacing: default locked at 60 Hz (--hz N), no catch-up bursts, --run-seconds N prints the measured rate (60.0 Hz console build, 60.09 Hz GUI build).
Tests: hw_test 224 checks, 0 failures (3 added: rising-edge interrupt); psg_test 24/24.

PDF: end-of-document block added (text supplied by the project lead, kept verbatim in every revision; build/mkpdf.py).

## Entry 42 — Game-level teardown (Last Blade, link match to the end)

Scripted mash on both consoles (RIGHT/LEFT held, attack taps, real-time pacing from frame 1,300-2,400): at the end of a match each console sends one F8 frame whose payload is FE FE (four FE bytes across the two directions), both consoles then return to F0/F1 idle exchange, re-send the F5 identity block and keep exchanging until the run ends; no hang, no stall. In that run one console later showed LINK ERROR while the other showed the result screen (TOTAL); cause not isolated (single occurrence).
Pause (Option) mid-fight is mirrored on both consoles (PAUSE shown on both). B at Player Select does not leave the menu. A 14,100-frame interpreter pair (about 4 minutes of play, repeated Time Up rounds) exchanged 37,464 data bytes with identical final digests (C49062B6).
Navigation through the menus under unpaced or load-dependent timing links on roughly half of the attempts; the harness retries until 300 or more F8 markers are seen.

## Entry 43 — Flash persistence

Test aid: player option --flash-selftest erases the last 64 KiB block of chip 0 and programs one byte through the bus; the smoke run then writes ROM.sav. On a copy of Last Blade: .sav written (2,097,152 bytes, 2,012 bytes differ from the original in 0x1F0000-0x1F07FF, byte 0x5A at 0x1F0000), the original file unchanged (checksum equal), the next run loads the .sav. Smoke runs write a .sav only with this option; the window player writes it on exit when the flash content changed.
Real games: in 2,500-frame runs Puyo Pop (World) (Beta) and SNK vs. Capcom - Card Fighters 2 - Expand Edition changed their flash contents and produced .sav files (deleted afterwards; they were test output). 20 of 116 images flagged the flash as written within 4,000 frames (byte-level comparison in that scan tool was not reliable and is not reported).

## Entry 44 — King of Fighters R-2 link

Manuals (text layer, king_of_fighters_r2-english_digital.pdf): VS MODE on the main menu offers TEAM VS, SINGLE VS, MAKING VS and SKILL TRADE. Main menu in the cartridge: K.O.F., MAKING (greyed), SPARRING, VS MODE, DC MODE (greyed); VS MODE is two DOWN presses from the first item (three presses, used earlier, selected the local SPARRING path: no gameplay traffic).
World image, two consoles, real-time pacing: "Just a moment!" then MEMBER SELECT on both, ORDER SELECT, and a match (Kyo vs Shingo, same stage, round timers equal on both: 52, 36, 20, 03, 55, 39), 11,100 frames, 3,860/3,859 data bytes sent/received, final digests identical (80658671); stream carries 0x91 handshake, 0x10 framing and input bytes 0x08 / 0x18.
Beta images: (World) (Beta) offers GAME SELECT with SINGLE only, no cable traffic with this script; Version 2 (Beta) main menu differs, handshake byte 0x99 seen (about 260 bytes), match not reached. Beta link play not verified.

## Entry 45 — Latency, jitter and loss (replaces the proxy figures of Entry 38)

Entry 38's proxy-based figures are withdrawn: the Python proxy disturbed menu navigation and its results were not repeatable. Delay now lives in the cable code (src/frontend/link_tcp.h): LINK_DELAY_MS, LINK_JITTER_MS (order kept), LINK_DROP_N, all active after the first F8 marker crosses; navigation is therefore identical to the zero-delay path.
Last Blade, 4,000 frames, real time from frame 2,400, F8 markers per console (one per game frame pair) by one-way delay: 0 ms 2,099; 1 ms 2,097; 2 ms 2,094; 4 ms 2,045; 8 ms 1,862; 16 ms 1,181; 33 ms 725 (one of six attempts; the other five lost the link at start, two after 5 F8 markers). At 8 and 16 ms both consoles show identical screens at every sampled frame, game timers advance slower (slow motion), no desynchronisation.
Jitter 8 ms + uniform 0-8 ms: link lost after 885 F8 markers (game error state). One data byte in 400 dropped: link lost after about 267 F8 markers (about 9 s of play); the game does not recover from a lost byte.
Not measured: other cartridges, latency below 1 ms steps, loss below one in 400.

## Entry 46 — Recompiled mode, extended (supersedes the pair statements of Entry 39)

Per-ROM players (tools/build_player.py, one executable per ROM), 2,500 frames, recompiled vs --interp digest: identical for Delta Warp (Beta), Puyo Pop (Beta), Faselei!, Metal Slug 1st Mission, Sonic Pocket Adventure (Beta), SNK vs. Capcom Card Fighters 2, Dark Arms, Densha de Go! 2 (two images), Pachinko Hisshou Guide (10 of 10). First comparison for Puyo Pop and Card Fighters 2 was invalid (a .sav written by the first run was loaded by the second); rerun without saves identical.
Link pairs: end-of-run digests were identical for interpreter pairs in several runs and different for recompiled pairs in three runs (A55BE313/2A301405, F7B6D952/63F5CDC5, and a mixed pair). A per-F8-marker comparison of the two consoles' framebuffer digests (link_nav HASHLOG) gives the same level for all three combinations: interpreter pair 69.4 % (75.1 % at one marker shift), recompiled pair 69.0 % (75.2 %), interpreter + recompiled 67.3 % (81.8 %). The two consoles of a pair do not reach 100 % in any combination (display phase differs between consoles), so no difference attributable to recompiled mode was found, and pair-level state identity is not established as exact.
System layer: 116/116 identical at 6,000 frames (before the timing change of Entry 47) and 116/116 at 2,000 frames after it.

## Entry 47 — Emulated time per frame, audio device measurement

ngpc_run() now credits instruction overshoot against the next call (run_target). Before: 803.37 audio frames per video frame (102,831 fc, 0.34 % more emulated time than the frame length); after: 800.66 (48,000 Hz at 59.95 Hz). hw_test 224/0, psg_test 24/24, interpreter vs recompiled 116/116 at 2,000 frames.
Player audio path (30 s, console build, default 60 Hz pacing): 1,441,920 frames queued (30.04 s), 0 dropped, device played 29.96 s (waveOutGetPosition). Pacing 60.03 Hz over the same run.
Receive-side flow control (hold delivery while the receive buffer is full) not adopted: no overrun was observed to need it.
Cable test aids added to link_tcp.h and link_nav (HASHLOG, delay/jitter/drop).

## Entry 48 — Build and manuals

CMake: configured with Ninja and gcc, all targets built (library t900, library hw, tests, recopocket, link_nav), ctest 9/9 (kat, cyc, alu_xcheck, alu_xcheck2, exec2, hw_test, psg_test, k2ge_test, z80_test); the CMake executable interprets (recompiled blocks only through tools/build_player.py).
Manuals archive: 74 PDFs (675 MiB uncompressed); 26 have a text layer, 48 are image-only and unread (no OCR available); 12 mention link or cable. Read: King of Fighters R-2 and SNK vs. Capcom manuals (VS MODE procedures). Index: build/manuals_index.txt.
Scratch snapshots, traces and test builds from this stretch removed from build/.

## Entry 49 — Link pair identity by record and replay

link_nav records, per console, every cable event with the video line at which it reached the console (REC), the button state of every frame, and the full-state digest after every frame (DIGLOG); REPLAY re-runs one console alone from that file with no cable, in either mode (INTERP=1 keeps the registered blocks but interprets).
Finding: the interpreter chunks its instruction batches at registered block entry points, so an interpreter without registered blocks has different poll points than the recompiled path (and differs from it in cycle count from frame 0). Interpreter comparisons are therefore made with blocks registered (the player's --interp behaves this way).
Last Blade, two recompiled consoles on the TCP cable, 4,000 frames (real time from frame 2,400), 1,002 F8 markers each way: for console A and console B separately, the live run, the interpreter replay and the recompiled replay have identical full-state digests at all 4,000 frames and identical transmitted-byte streams including the video line of every byte (A 3,311 bytes, B 3,309 bytes). Cable integrity: the bytes A sent equal the bytes B received and the reverse. Cable polls between frames are stamped to the next frame's first line.
Not covered: other cartridges; delay/jitter/loss runs (replay assumes the recorded delivery lines).

## Entry 50 — Multiplayer cartridges attempted (link carries gameplay not established except where stated)

Menu paths read from the manuals and screens: Fatal Fury F-Contact MODE SELECT 1P/2P PLAY MODE; Pocket Tennis Color title 1PLAYER/2PLAYERS; SNK Gals' Fighters Mode Select (Q.O.F. Mode, 2P VS, Training, Item, Game Option, EXIT); SNK vs. Capcom MOTM MAIN MENU -> VS MODE -> ONE VS / TAG VS / TEAM VS / CFC LINK / DC LINK / KOF LINK; Samurai Shodown! 2 title 1P PLAY, SURVIVAL, VS PLAY, COLLECTION, GAME OPTION; KOF R-2 MAIN -> VS MODE -> TEAM / SINGLE.
Results with the scripted two-console harness:
- Samurai Shodown! 2 (VS PLAY): FC 01 00 30 identity exchanged at frame about 1,355 on both consoles, F0/F1 transport and F5 payloads exchanged ("VSPL" payload, 03/01 payloads), then LINK ERROR on both at about frame 1,650 (deterministic, same final screen in two runs; with 100 ms power-on offset of one console no error but a fight against the CPU). Cause not isolated.
- Pocket Tennis Color (2PLAYERS): both consoles exchange 00 04 / 00 4C pairs once per frame at the title; with simultaneous selection the game shows COMMUNICATION PLAY NOT AVAILABLE; with staggered selection console A polls indefinitely and console B stops answering. Cause not isolated.
- Fatal Fury F-Contact (2P PLAY MODE): handshake bytes D2, C2/C6/C3, FF, 00, then 04 polls and 05 bytes (about 200 bytes), no traffic during the fight; both consoles fight; link carrying inputs not confirmed.
- SNK vs. Capcom MOTM: VS MODE reached, player select and fight reached; the loading tip UNPLUGGED CABLE appears; fight screens show the CPU opponent; traffic about 170 bytes. Entry 37's linked run (0x92 handshake, 1,043 bytes) was done with pixel-triggered navigation and was not reproduced with the fixed-frame script.
- SNK Gals' Fighters: no traffic (menu item for 2P VS not reached with the scripts used).
- KOF R-2 (World): after the timing change of Entry 47 the fixed-frame script reaches TEAM member select and a fight against the CPU with about 230 bytes; the linked fight of Entry 44 was not reproduced.
Latency was therefore measured on Last Blade only (Entry 45). No latency figures exist for the other cartridges.
Harness changes: SKEW_MS (power-on offset of console B), FBLOG (per-frame framebuffer digest), per-game script helpers in build/lg.py. Fixed-frame navigation scripts are sensitive to emulated-time changes; pixel-triggered navigation (REACT) is required for repeatable entry per game.

## Entry 51 — Audit of the published link-cable documentation against the framework

Source: all 25 pages of the ngp-link documentation (protocol, implementation guide, transport, reference, reverse engineering, appendix). Framework compared: src/hw/ngpc.c serial channel 0, src/frontend/link_tcp.h, tools/link_nav.c traces. Checked on the real BIOS image (tools: build/link_audit.c, recorded cable events of Last Blade and Samurai Shodown! 2).
Match:
- Line: 19200 8N1. BIOS boot programs BR0CR 15 / SC0CR 20 / SC0MOD 69; the game's COMINIT (frame 1,350, Samurai Shodown! 2) rewrites BR0CR to 05 and SC0CR to 00 and asserts /RTS (I/O B2 bit 0 = 0). Model byte time at BR0CR 05 = 3,200 fc = 520.8 us, as the document predicts.
- Cable wire format: one tag byte (0 = data, 1 = /RTS level) plus one value byte, reliable and ordered (TCP, no delay): identical to the document's channel format.
- Handshake and framing seen on the wire: FC/FD identity, F0/F1 control, F5 payload with F9 acknowledgement, F8 gameplay frames, F8 FE FE teardown. Controller bits UP 01, DOWN 02, LEFT 04, RIGHT 08, A 10, B 20, OPTION 40 identical.
- Gameplay cadence: Last Blade F8 interval median 2.00 frames = 33.4 ms (document: 33.39 ms); mean 2.03-2.06 frames (29.1-29.2 Hz).
- BIOS-COM games run on the real BIOS; the RAM serial vector 6FE4 holds the BIOS default handler (FF2D03) for Samurai Shodown! 2; vector slots 6FE4/6FE8 are the document's own-ISR hooks.
- Error flags in SC0CR read clean unless an overrun occurred (OERR); documented requirement met.
Deviations:
- Identity frame: Last Blade sends FC 02 00 95, not FC 01 <catalog>; the document's "byte 1 must be 01" is specific to Samurai Shodown! 2 (revision 01); revision and catalog are per game.
- /RTS handling: the document signals every /RTS edge. link_tcp.h reports /RTS asserted if it was asserted at any time since the last poll (one poll per 16 video lines, 1.34 ms), so deassertions shorter than that are not seen by the peer. Effect on games not measured.
- Delay behaviour: document (Samurai Shodown! 2): locked to 150 ms one-way, slow motion (about 20 Hz at 17 ms one-way, 12 Hz at 33 ms), disconnect at about 300 ms one-way. Framework (Last Blade): rate 0.89 of unloaded at 8 ms, 0.56 at 16 ms, link lost in 5 of 6 attempts at 33 ms, lost with 8 ms jitter. The framework disconnects far below the documented limit. Defect candidate; not isolated.
- Samurai Shodown! 2: the document lists it as linking (in-page and online). Framework: identity and F5 payload exchange complete, no F2/F3/F6/F7 event toggle is ever sent (Last Blade sends one F2 before its first F8), both consoles show LINK ERROR about 100 frames after the barrier starts (about the 60-tick event watchdog). Defect candidate; not isolated.
- 0xB1: document says reads should be consistent with the modelled line for games polling it. Framework returns only power/battery bits (BIOS reads it about once per frame, 2,209 reads in 2,200 frames); the document gives no link bit definition. Unverified.
- Role arbitration: document says whichever FC lands first becomes P1 and to stagger simultaneous starts; the harness started both consoles in the same frame, so FC frames crossed (Samurai Shodown! 2 trace).
Not comparable: documented tick constants (15/30/60/150) and 0x564d bit semantics are game code; the framework runs that code unchanged. Dropped-byte behaviour is not specified (transport is reliable).

## Entry 52 — Harness fault removed; Baseball Stars Color link; link compatibility PDF
- Harness: consoles' output was captured through pipes; one console stalled about 6 s (frame ~1630) and the peer reported link down. Output now written to files. Samurai Shodown! 2 then reaches a linked battle on both consoles (tx 184/204, 3,300 frames). The Entry 50 LINK ERROR for Samurai Shodown! 2 and the CONNECTION LOST for Baseball Stars were caused by this fault, not by the serial model.
- Debug hooks added to the harness: RAMDBG, PCTRACE, FRAMETIME, link-down trace.
- Baseball Stars Color (World): BIOS-COM, identity FC/FD 01 00 25. Linked 2P game reaches the field on both consoles (tx 3,878/3,866, 4,100 frames). Pair identity: per-frame state digests of live and replay runs identical for both consoles over 4,100 frames; transmit streams identical.
- Delay sweep 0-300 ms: inconclusive (scripted menu timing shifts with delay); one console showed CONNECTION LOST at 33 ms and above in 5 of 5 runs.
- New report: reports/RecoPocket_Link_Compatibility.pdf (build/mkpdf_link.py); one section per listed game, 25 marked not yet tested.

## Entry 53 — Link compatibility PDF: screenshots; scope
- Project decision: latency sweeps removed from the current workstream; scope is connectivity, gameplay proof and PDF logging.
- reports/RecoPocket_Link_Compatibility.pdf: each tested game carries a screenshot strip (title screen first, then console A over console B in linked gameplay), stored in reports/link_shots/.
- Baseball Stars Color: title screen (frame 1380), 2P starters select (3,300), lineup (3,700), team screen (3,950), field (4,200); both consoles; tx 3,969/4,012 in the capture run.
- Delay-sweep result removed from the Baseball Stars entry.

## Entry 54 — Baseball Stars Color: 60-second gameplay connection
- Requirement: each game stays connected for at least 60 s of gameplay (about 3,600 frames at 59.95 Hz).
- Baseball Stars Color: 2 consoles, 8,000 frames, field reached at frame 3,950; 4,050 frames (67.6 s) of gameplay connected; tx 15,825/15,823; about 1,800 bytes each way in the final 600 frames; no connection loss.
- PDF: every entry now carries a 60-second connection row and a latency sweep row (not yet run; placeholder for future testing). Screenshot strip replaced with the 8,000-frame run (frames 3,950 to 7,990).

## Entry 55 — Biomotor Unitron (USA, Europe): placeholder
- Rule: a game without link entry from the title/main menu is marked placeholder and skipped; no in-game progress is made to unlock modes.
- Manual: trade of items and parts over the link cable, entered in-game from the Works menu (Trade).
- Serial audit, 3,000 frames from boot, one console with dummy peer: SC0MOD/BR0CR written at frame 15 (BIOS), BR0CR 05 / SC0CR 00 at frame 1,350 (game), SC0BUF not accessed, 0 bytes transmitted.
- Status: placeholder; PDF entry added without screenshots.

## Entry 56 — Bust-A-Move Pocket (USA): linked play, 60-second connection
- Serial audit, solo, 3,000 frames: BIOS COM vector installed at frame 1,355, game transmits from frame 1,384 (about 2.6 bytes per frame at the menu).
- Link menu: VS-PLAYER appears in place of VS-CPU while the peer is connected. Packets at menu: FF FF 34 12, then FF FF 76 98. Simultaneous VS-PLAYER selection on both consoles does not assign roles (play falls to single-player Puzzle); with console B selecting about 40 frames after A, stage select shows 1P on A and 2P on B.
- Run: 6,600 frames, play from about frame 2,300; about 4,300 frames (71.7 s) connected; tx 13,736 each; 1,600 bytes each way in the final 600 frames; PLAYER 1 / PLAYER 2 tally shown on both consoles at the end.
- PDF: entry added with screenshot strip (title screen, then frames 2,500 / 3,500 / 4,500 / 5,500 / 6,550, console A over console B).

## Entry 57 — Card Fighters Clash (Capcom Version, SNK Version, USA/Europe): placeholders
- Title menu (both versions): START GAME, EXPLAIN RULES; unchanged with the cable attached. Capcom Version, two consoles 1,800 frames: 0 bytes transmitted; solo audit 2,500 frames: SC0BUF not accessed, 0 bytes, BIOS COM vector not installed. SNK Version, two consoles 1,800 frames: 0 bytes transmitted.
- Link play is reached after character selection and name entry (human input); not attempted.
- Status: both placeholders; PDF entries added without screenshots.

## Entry 58 — Crush Roller (World): VS handshake
- Manual (pages 7, 12-13): link entry is the title menu item VS (NEW GAME / COLLECTION / TRIAL / VS), then Two-Player Play; host picks the stage. Fits the out-of-the-box criterion.
- Reached on both consoles with pixel-triggered navigation: title, VS, confirm prompt Versus? Yes / No, Just a moment.
- Cartridge serial code (state byte 0x4A16): after the first poll byte it reads bit 2 of port 0xB1 and restarts while it is 1. The model returned bit 2 constantly 1. Result: host sends 00 pings only (130 bytes each), then Error. Try again.
- Model change (src/hw/ngpc.c, port 0xB1 bit 2): 0 while a connected peer asserts /RTS, otherwise 1. Inferred from cartridge code and from the /CTS wiring in the link documentation; no document states the bit. Effect: framed packet exchange starts (0B/0C headers, W0/W1 payloads, 0C acknowledges); host then stops acknowledging the guest keep-alive and both consoles show Error. Try again. Second-console Yes offsets 0, 10, 40, 140 frames: same outcome.
- Regression after the change: Bust-A-Move Pocket linked VS (4,000 frames, tx 6,832 each, both consoles at the result tally) and Baseball Stars Color linked play (4,300 frames, tx 4,701/4,702) unchanged.
- Status: handshake not completed; no linked gameplay reached; cause not isolated. PDF entry added without screenshots.
- Tools: REACT steps are sequential (not independent rules); REACT_B overrides REACT for console B in build/lg.py.

## Entry 59 — Project parked
- Project decision: work paused after Entry 58.
- State: linked 60-second play verified on Baseball Stars Color and Bust-A-Move Pocket; placeholders Biomotor Unitron, Card Fighters Clash (Capcom, SNK); Crush Roller handshake ends in Error (cause not isolated). Remaining listed games from Dark Arms onward not tested. Latency sweeps not run for any game (placeholder rows in the link PDF).
- Open items: Crush Roller host stops acknowledging the guest keep-alive after the first W1 exchange; port 0xB1 bit 2 level is inferred (no document); /RTS is reported per 16-line poll (coalesced) instead of per edge; pair identity checked on Last Blade and Baseball Stars Color only.
- Reports refreshed: reports/RecoPocket_Project_Sheet.pdf (build/mkpdf.py), reports/RecoPocket_Link_Compatibility.pdf (build/mkpdf_link.py).
- Processes: none left running by this work.

## Entry 60 — NGP-Link link-layer source read (reference only, unverified)
- Source: caioluders/ngp-link, emulator/race-wasm (link_transport.c, web.c, race-memory.h, play.html, signal.js), read through a model summary of the files; one file (tlcs900h.c) only partly read. Reference only; nothing changed in the framework.
- Port 0xB1 read: bit 0 = receive FIFO not empty, bit 1 = transmit FIFO empty, bit 2 always 0 (code comment: line error / stuck bit that some games watchdog on, cited for Match of the Millennium; polarity "not hardware-verified"), bits 3-7 clear; no power or battery bits; independent of peer /RTS. Framework: bit 0 power, bit 1 battery, bit 2 = 1 (or 0 while peer /RTS asserted, Entry 58).
- /RTS: every write of port 0xB2 forwarded as level (no edge detection, no coalescing); peer level gates transmission when read; read of 0xB2 returns local bit 0 and peer bit 1. No SC0MOD CTSE check found.
- Serial timing: none per byte (queue drained whole); no OERR; RX interrupt only if the game installed its own handler; TX interrupt raised on every write and once per frame.
- No per-game notes for Crush Roller, Pocket Tennis, Gals' Fighters, Fatal Fury, Card Fighters, Puzzle Link, Dive Alert, Biomotor Unitron.
- Session start: no common start frame; both players enter link mode manually; P1/P2 decided by the game handshake (first FC wins).
- Implication for Entry 58: the Crush Roller cartridge treats port 0xB1 bit 2 as an error flag (restart while 1); NGP-Link reports 0. Candidate to test when work resumes: bit 2 constant 0 instead of the peer /RTS inference. Conflict: ares comments bit 2 must be 1 for Gals' Fighters.

## Entry 61 — Crush Roller: port 0xB1 bit 2 and handshake trace
- Port 0xB1 bit 2 now constant 0 (line error flag clear), replacing the peer /RTS inference of Entry 58; basis: cartridge restarts its handshake while the bit is 1 (Entry 58) and the NGP-Link source reads it as 0 (Entry 60). Not hardware-verified. tests/hw_test.c updated (B1 = 0x03 / 0x02); hw_test 224 checks, 0 failures.
- Result for Crush Roller identical to Entry 58 (tx 21 / 68 bytes, same end screens): bit 2 is not the remaining cause.
- Trace (console A host, B guest): cartridge serial code uses framed packets (0B data, 0C control, W0/W1 payloads, 49 'I' packet, 'N' = NAK frame 0C 00 01 4E A4, 'A'-type acknowledge 0C 00 01 41 B1) with sum-to-FF checksums; the handler at 0x208D6E accumulates the sum and sends the NAK when it is not FF.
- Observed fault: console B writes its own start byte 00 (SC0BUF at 0x20869E, state 0, no check for a transmission in progress) inside its acknowledge frame to A's 'I' packet, giving A the byte sequence 0C 00 00 01 41 B1; the sum is wrong, A replies NAK, B then repeats the W0 keep-alive about every 2 s without an acknowledge from A, and both consoles show Error. Second-console Yes offsets 20, 100, 130, 160, 230, 260 frames: no linked round.
- Not determined: whether this collision also occurs on hardware (cartridge code does not guard it) or whether a timing difference in the model (TX interrupt per byte, transmit-buffer overwrite, byte spacing) makes it occur here. No change made for it.
- Status: Crush Roller still not linked. Project paused again by this entry unless directed.

## Entry 62 — Samurai Shodown! 2 and Match of the Millennium: 60-second linked play
- Samurai Shodown! 2 (World): VS PLAY on both consoles (second console about 1 s later), 7,400 frames, fight from about frame 2,300; about 5,100 frames (85 s) connected, several rounds, second stage reached; tx 8,373 / 8,350; about 900 bytes each way in the final 600 frames.
- Match of the Millennium (World): VS MODE, ONE VS; player select one side per console (Kyo / Ryu); 7,100 frames, fight from about frame 2,900; about 4,200 frames (70 s) connected through TIME OVER; tx 2,631 / 2,632.
- Entries and screenshot strips added to reports/RecoPocket_Link_Compatibility.pdf. Pair identity not re-run for these two.
- Scope: Project decision: main fighting games first (out of alphabetical order).

## Entry 63 — Fatal Fury First Contact: 60-second linked play
- Fatal Fury First Contact (World): START, 2P PLAY MODE on both consoles; player select with one cursor per console (Terry / Andy); 7,200 frames, fight from about frame 2,300; about 4,900 frames (82 s) connected over three rounds; tx 3,057 / 3,057; about 300 bytes each way in the final 600 frames.
- PDF entry and screenshot strip added.

## Entry 64 — King of Fighters R-2: 60-second linked play
- King of Fighters R-2 (World): START, main menu VS MODE (enabled only while the peer is connected), EXTRA, member and order select, 3-on-3 fight; 8,000 frames, fight from about frame 3,000; about 5,000 frames (83 s) connected with a member change; tx 3,175 / 3,177; about 300 bytes each way in the final 600 frames.
- Observation: pressing A on SPARRING with the peer connected leaves the peer's VS MODE greyed afterwards; cursor must be on VS MODE (three DOWN presses from K.O.F.).
- Harness: build/addgame.py builds screenshot strips and PDF entries; LG_GAP env sets the delay between launching the two consoles.
- PDF entry and screenshot strip added.

## Entry 65 — Gals' Fighters: 60-second linked play
- Gals' Fighters (USA, Europe): A at title, 2P VS, player select with one cursor per console (Mai / Leona); 7,300 frames, fight from about frame 2,400; about 4,900 frames (82 s) connected over two rounds; tx 11,946 / 9,218; 1,197 and 899 bytes in the final 600 frames.
- PDF entry and screenshot strip added. Main fighting games from the Project decision (Entry 62): Samurai Shodown! 2, Match of the Millennium, Fatal Fury First Contact, King of Fighters R-2, Gals' Fighters each connected for 60 seconds or more of gameplay. Not yet run: Last Blade (Entry 49 covers 4,000 frames), Pocket Tennis, Card Fighters.

## Entry 66 — Pair identity: five fighting games
- Method: live two-console run recorded (cable events, transmitted bytes, per-frame buttons, per-frame full-state digest); each console replayed alone with no cable (interpreter, blocks registered) and compared.
- Results, both consoles per game, digest differences / frames: Samurai Shodown! 2 0 / 7,400; Match of the Millennium 0 / 7,100; Fatal Fury First Contact 0 / 7,200; King of Fighters R-2 0 / 8,000; Gals' Fighters 0 / 7,300. Transmitted bytes: live stream is a prefix of the replay stream in all ten cases (replay sends 0-3 further bytes in the last frame after the live process ended).
- Pair identity established now for: Last Blade, Baseball Stars Color, and these five. PDF entries updated.

## Entry 67 — Serial transmit interrupt timing (datasheet) and Crush Roller
- Datasheet (TMP95C265, section 3.9, signal generation timing, UART send): INTTX0 is generated immediately before the stop bit is sent. Model change in src/hw/ngpc.c: INTTX0 now requested when one bit time (1/10 of the byte time) remains in the shift register; previously requested when the byte moved from the transmit buffer to the shift register. Buffer-to-shift transfer timing unchanged. tests/hw_test.c updated (227 checks, 0 failures).
- Regression, linked fights after the change: Fatal Fury First Contact 5,200 frames tx 2,114 / 2,114 and Gals' Fighters 5,200 frames tx 7,787 / 6,099; both consoles show matching timers and positions at frames 3,000, 4,000, 5,190. Other linked games not re-run after the change; Entry 66 pair-identity results were taken before it.
- Crush Roller (World): Versus handshake with the new timing: tx 693 / 1,347 bytes in 4,200 frames (previously 21 / 68). Console A repeats the ack frame 0C 00 01 41 B1; console B transmits frames with interleaved or duplicated start bytes (0C 00 04 49 00 64 01 41 ...; 0B 0B 01 02 57 30 6A). One console reaches "Just a moment" then "Error. Try again."; the other stays on "Versus? Yes". No linked round. Unresolved.
