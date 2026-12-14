import pymupdf, glob, os, re, html as H

# ---- data read at build time (ROM headers, comparison log) ----
roms = sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
rows = []
for i, r in enumerate(roms, 1):
    d = open(r, 'rb').read(0x30); n = os.path.getsize(r)
    cat = d[0x20] | d[0x21] << 8
    rows.append('<tr><td>%d</td><td>%s</td><td>%04X-%02X</td><td>%d</td><td>%s</td></tr>' % (
        i, H.escape(os.path.basename(r)[:-4]), cat, d[0x22], n // 1024, 'colour' if d[0x23] == 0x10 else 'mono' if d[0x23] == 0 else '%02X' % d[0x23]))
romtable = '<table><tr><th>#</th><th>Title (file name)</th><th>Catalogue-sub</th><th>KiB</th><th>Mode</th></tr>' + ''.join(rows) + '</table>'
mc_ok = mc_n = mc_blocks = 0
if os.path.exists('build/modecmp_out.txt'):
    for l in open('build/modecmp_out.txt', encoding='utf-8', errors='replace'):
        if ' :: ' in l:
            mc_n += 1
            if ' :: OK' in l:
                mc_ok += 1
                m = re.search(r'blocks_executed=(\d+)', l)
                if m: mc_blocks += int(m.group(1))

html = """
<style>
body{font-family:sans-serif;font-size:9pt;color:#111}
h1{font-size:20pt;margin:0 0 2pt 0} h2{font-size:12.5pt;border-bottom:1px solid #444;margin:12pt 0 3pt 0} h3{font-size:10pt;margin:8pt 0 2pt 0}
table{border-collapse:collapse;width:100%} td,th{border:1px solid #888;padding:2pt 4pt;text-align:left;vertical-align:top}
th{background:#e6e6e6} .s{color:#444;font-size:8.5pt} li{margin-bottom:1.5pt} code{font-family:monospace;font-size:8.5pt}
.sm td,.sm th{font-size:7.5pt;padding:1pt 3pt}
</style>
<h1>RecoPocket &mdash; Reference Guide</h1>
<p class="s">Neo Geo Pocket Color static recompiler. State as of 2026-12-11. Figures are measured results of the project's own test tools unless marked inferred, unverified or not modelled.</p>

<h2>1. Status summary</h2>
<table><tr><th>Area</th><th>State</th></tr>
<tr><td>TLCS-900/H decoder, ALU, interpreter, disassembler</td><td>Complete; verified (section 12)</td></tr>
<tr><td>Lifter / C emitter / block runtime</td><td>Complete; verified (section 12)</td></tr>
<tr><td>System bus, interrupts, timers, micro DMA, watchdog, RTC, ADC, input, video timing, flash cartridge, Z80 sound CPU, T6W28 PSG and DAC rendering to 48 kHz stereo</td><td>Implemented</td></tr>
<tr><td>K2GE renderer (160 x 152, per scanline)</td><td>Implemented; 41 unit checks; frames inspected visually (no reference frames)</td></tr>
<tr><td>BIOS boot and cartridge hand-off</td><td>116 / 116 ROMs reach cartridge code</td></tr>
<tr><td>Timers 4/5 capture registers, software capture, TFF4&ndash;6, double buffer</td><td>Implemented; 20 unit checks</td></tr>
<tr><td>Serial channel 0 (UART, /RTS-/CTS) and TCP link cable</td><td>Implemented; 15 unit checks; two Last Blade instances complete the identity exchange (Entry 34)</td></tr>
<tr><td>Win32 player (window, keyboard, waveOut audio, pacing, flash persistence, recompiled-block build, link options)</td><td>Implemented (src/frontend, tools/build_player.py); audible output not verified</td></tr>
<tr><td>Settings persistence beyond cartridge flash, controller input, CMake run</td><td>Not implemented / not run</td></tr></table>

<h2>2. Source map</h2>
<table><tr><th>Path</th><th>Content</th></tr>
<tr><td>src/core</td><td>t900.h, t900_decode.c, t900_exec.c, t900_disasm.c, t900_alu.h (decoder, ALU, interpreter, disassembler)</td></tr>
<tr><td>src/recomp/lift.c</td><td>Lifter and C emitter (recomp.exe)</td></tr>
<tr><td>src/rt</td><td>t900_rt.h, rt_dispatch.c (register/memory helpers, block table, dispatcher)</td></tr>
<tr><td>src/hw</td><td>ngpc.c/.h (system layer), k2ge.c/.h (renderer), z80.c/.h (sound CPU), psg.c/.h (T6W28 and DAC synthesis)</td></tr>
<tr><td>tests</td><td>kat, cyc, exec2, alu_xcheck, alu_xcheck2, dref, z80_test, hw_test, k2ge_test, psg_test</td></tr>
<tr><td>tools</td><td>coverage, build_player.py, link_pair_test, audio_dump, z80_image, z80_trace, z80dis.py, lb_track.py, psg_audio_diff.py, boot_sys, frame_dump, mode_cmp (+ mode_cmp_all.py), difftest, difftest_bios, dis, scan, lift_all.py, spec_check.py, opmap</td></tr>
<tr><td>docs</td><td>DEVREF (developer reference), NGPC (CPU books, TMP95C265/CS64 datasheet, Z80 and misc.), TOSHIBA (TMP95C061B catalogues)</td></tr>
<tr><td>src/frontend</td><td>win32_main.c (player), link_tcp.h (link cable over TCP)</td></tr>
<tr><td>rip</td><td>last_blade: sound driver, instrument and song tables, track decoder output (INDEX.txt)</td></tr>
<tr><td>logs/progress.md</td><td>Development log, Entries 1&ndash;34</td></tr></table>
<p class="s">Build: all sources are compiled by hand with clang (no CMake run). Example: <code>clang -O1 -Isrc/core -Isrc/rt -Isrc/hw tools/boot_sys.c src/hw/ngpc.c src/hw/k2ge.c src/hw/z80.c src/hw/psg.c src/rt/rt_dispatch.c src/core/t900_decode.c src/core/t900_disasm.c src/core/t900_exec.c -o build/boot_sys.exe</code></p>

<h2>3. Memory map (as implemented)</h2>
<table><tr><th>Range</th><th>Content</th></tr>
<tr><td>0x000000&ndash;0x0000FF</td><td>Internal I/O (TMP95C061 SFR and NGPC registers)</td></tr>
<tr><td>0x004000&ndash;0x006FFF</td><td>Work RAM, 12 KiB</td></tr>
<tr><td>0x007000&ndash;0x007FFF</td><td>Z80 shared RAM, 4 KiB</td></tr>
<tr><td>0x008000&ndash;0x00BFFF</td><td>K2GE registers, colour RAM, OAM, tilemaps, tile RAM</td></tr>
<tr><td>0x200000&ndash;0x3FFFFF</td><td>Cartridge chip 0 (up to 2 MiB); chip 1 at 0x800000 for 4 MiB images</td></tr>
<tr><td>0xFF0000&ndash;0xFFFFFF</td><td>BIOS, 64 KiB; vector table 0xFFFF00 and later</td></tr></table>
<h3>Internal I/O registers used by the model</h3>
<table class="sm"><tr><th>Address</th><th>Register</th><th>Address</th><th>Register</th></tr>
<tr><td>0x20</td><td>TRUN (prescaler bit 7, timers 0&ndash;3 bits 0&ndash;3, timer 4/5 bits 4/5)</td><td>0x70&ndash;0x7A</td><td>Interrupt priority registers (22 channels)</td></tr>
<tr><td>0x22, 0x23, 0x26, 0x27</td><td>TREG0, TREG1, TREG2, TREG3</td><td>0x7C&ndash;0x7F</td><td>Micro DMA start vectors 0&ndash;3</td></tr>
<tr><td>0x24 / 0x25 / 0x28</td><td>T01MOD / TFFCR / T23MOD</td><td>0x80</td><td>Clock gear (CPU only)</td></tr>
<tr><td>0x38 / 0x48</td><td>Timer 4 / timer 5 mode</td><td>0x90&ndash;0x9B</td><td>RTC (date/time, alarm)</td></tr>
<tr><td>0x60 / 0x6D</td><td>ADC result / ADC mode</td><td>0xA2</td><td>DAC data write (sample output)</td></tr>
<tr><td>0x6E / 0x6F</td><td>WDMOD / WDCR</td><td>0xB0 / 0xB1</td><td>Buttons / power-button and sub-battery status</td></tr>
<tr><td colspan="2"></td><td>0xB8, 0xBA, 0xBC</td><td>Z80 control (0x55 start, 0xAA stop) / Z80 NMI / comm byte</td></tr></table>

<h2>4. CPU core</h2>
<ul>
<li>TLCS-900/H, 24-bit address space. State count per instruction follows the CPU reference Appendix A/B/C; interpreter and emitted code share the same tables. Verified 80 / 80 state-count checks.</li>
<li>Time unit of the model: the CPU state at 6.144 MHz (the source constant <code>FC_HZ</code> is the state clock, not a verified oscillator frequency). Basis: developer reference cycle counts, e.g. the VBlank window of about 3.94 ms = about 24,200 cycles (47 lines &times; 515), and the stated CPU frequency of 384 kHz&ndash;6.144 MHz across the clock gear.</li>
<li>Unreconciled: the Toshiba datasheets (TMP95C061B, TMP95CS64F) define state = 2 / fc (160 ns minimum instruction and 640 ns per 2-byte micro DMA at 25 MHz, i.e. 80 ns state). If that generic relation holds for the NGPC, a 6.144 MHz state rate means fc = 12.288 MHz, and the datasheet prescaler formula &phi;T1 = 8 / fc would give 4 states (0.651 &micro;s), which Faselei! excludes (finding F6). The NGPC prescaler therefore does not follow the generic formula with that fc, or the state rate is not 6.144 MHz. The oscillator frequency and the state/prescaler relation are not given by any provided document; the model uses the state count of the CPU reference (relative costs are unaffected) and the prescaler base of F6 (&phi;T1 = 128 states). The absolute scale of states to seconds rests on the developer reference only.</li>
<li>Not defined by the provided documents and therefore chosen by the implementation: divide-by-zero result registers, saved PC for an illegal opcode, results of flags marked X in Appendix B, numeric LDC codes (implemented DMAS 0x00+4n, DMAD 0x10+4n, DMAC 0x20+4n word, DMAM 0x22+4n byte, INTNEST 0x3C; BIOS uses CR10/14, 20/24/28/2C, 22/26).</li>
<li>Instruction <code>RETD d16</code> (opcode 0x0F) returns and then adds the sign-extended d16 to XSP, per the developer reference table.</li></ul>

<h2>5. Lifter, emitter, runtime</h2>
<ul>
<li>Recursive descent from seeds (cartridge start address at header 0x1C, BIOS reset vector, vector table 0xFFFF04&ndash;0xFFFF7F, call table 0xFFFE00&ndash;0xFFFEFF, direct jump/call/DJNZ targets). One C function per basic block returning the next PC. Addresses without a block fall to the interpreter.</li>
<li>Helper instructions (executed through the interpreter helper): MUL, MULS, DIV, DIVS, MULA, MINC/MDEC, LDC, RLD, RRD, BS1F/BS1B, MIRR, RETI, LDI/LDD/LDIR/LDDR, CPI/CPD/CPIR/CPDR. All others are emitted natively.</li>
<li>Lift results: BIOS 1,112 blocks, 3,484 instructions (3,441 native + 43 helper), 0 undefined. 116 ROMs: 121,669 blocks, 423,563 instructions (418,292 native + 5,271 helper), 6 undefined (inline data after CALL 0x200DED in one title); 585 generated C files compile with 0 errors.</li>
<li>Interrupt and cycle-budget checks occur between blocks; hardware timing granularity is block-level. Indirect jumps/calls, RAM-resident code (0x6000, 0x6E00) and inline data run through the interpreter.</li></ul>

<h2>6. Interrupts and micro DMA</h2>
<table class="sm"><tr><th>Vector</th><th>Source</th><th>Vector</th><th>Source</th><th>Vector</th><th>Source</th></tr>
<tr><td>0x20</td><td>NMI (power button)</td><td>0x48</td><td>INTT2</td><td>0x64</td><td>INTTX0</td></tr>
<tr><td>0x24</td><td>INTWD (watchdog)</td><td>0x4C</td><td>INTT3</td><td>0x68</td><td>INTRX1</td></tr>
<tr><td>0x28</td><td>INT0 (RTC alarm)</td><td>0x50&ndash;0x5C</td><td>INTTR4&ndash;INTTR7</td><td>0x6C</td><td>INTTX1</td></tr>
<tr><td>0x2C</td><td>INT4 (VBlank)</td><td>0x40</td><td>INTT0 (TI0 / HBlank)</td><td>0x70</td><td>INTAD</td></tr>
<tr><td>0x30</td><td>INT5 (Z80 signal)</td><td>0x44</td><td>INTT1</td><td>0x74&ndash;0x80</td><td>INTTC0&ndash;INTTC3</td></tr>
<tr><td>0x34, 0x38</td><td>INT6, INT7</td><td>0x60</td><td>INTRX0</td><td></td><td></td></tr></table>
<ul>
<li>22 maskable channels with 3-bit priority fields (0x70&ndash;0x7A); acceptance when level &ge; IFF; equal level: smaller vector first; NMI and INTWD above all levels.</li>
<li>Micro DMA: all modes and sizes, counter mode, INTTC chaining, state cost per datasheet. Start vectors at 0x7C&ndash;0x7F.</li>
<li>VBlank interrupt (INT4) requires 0x8000 bit 7; the TI0 pulse (timer 0 input, HBlank) requires 0x8000 bit 6.</li></ul>

<h2>7. Timers, prescaler, watchdog, RTC, ADC</h2>
<ul>
<li>Prescaler input is fc/4 into a 9-bit divider: &phi;T1 = 8/fc, &phi;T4 = 32/fc, &phi;T16 = 128/fc, &phi;T256 = 2048/fc (datasheet). The prescaler base clock fc is 384 kHz fixed per the developer reference, independent of the clock gear: &phi;T1 = 20.83 &micro;s, &phi;T4 = 83.33 &micro;s, &phi;T16 = 333.3 &micro;s, &phi;T256 = 5.333 ms. In system ticks the multiplier on the datasheet ratios is 16 (<code>ngpc_set_prescale_unit</code>; 0 = default, 1 = ratios at 6.144 MHz).</li>
<li>Timers 0&ndash;3 8-bit and 16-bit modes, cascade, TFFCR flip-flops 1 and 3; timers 4/5 compare (capture, TI4/TI6, PWM/PPG double buffering not modelled). Timer 3 matches raise the Z80 interrupt (inferred; one interrupt per match in the model).</li>
<li>Timer 0 input TI0: one pulse per visible line (timer 0 counts the rising edge).</li>
<li>Watchdog: period from WDMOD (2<sup>16</sup>, 2<sup>18</sup>, 2<sup>20</sup>, 2<sup>22</sup> system ticks in the model); expiry raises INTWD.</li>
<li>RTC at 0x90&ndash;0x9B: one-second tick; alarm compare on hour/minute (register meaning inferred from BIOS use, unverified). ADC: conversion 160 states; battery value 0x3A0 (inferred); the BIOS needs &ge; 0x200.</li></ul>

<h2>8. Video timing and K2GE</h2>
<h3>8.1 Timing</h3>
<p>515 CPU states per line; 199 lines per frame (0x8006 reset value 0xC6 = last line index; value clamped to &ge; 152); 152 visible lines; VBlank from line 152 (0x8010 bit 6); 6,144,000 / (515 &times; 199) = 59.95 frames per second. Reading 0x8008 returns the time remaining on the current line ((515 &minus; line state) / 4: 128 at line start, 0 at line end, every line); 0x8009 current line.</p>
<h3>8.2 Registers (0x8000 +)</h3>
<table class="sm"><tr><th>Offset</th><th>Function</th><th>Basis</th></tr>
<tr><td>0x00</td><td>bit 7 VBlank IRQ enable, bit 6 HBlank (TI0) enable</td><td>Developer reference</td></tr>
<tr><td>0x02&ndash;0x05</td><td>Window X, Y, width, height. Inside: x &isin; [X, X+W), y &isin; [Y, Y+H); outside drawn with the window/border colour. Documentation notes full screen may be 160/152 or 159/151 (edge inclusivity unverified)</td><td>Developer reference; ares agrees</td></tr>
<tr><td>0x06</td><td>Last line index</td><td>Developer reference</td></tr>
<tr><td>0x10</td><td>bit 6 VBlank status</td><td>Developer reference</td></tr>
<tr><td>0x12</td><td>bit 7 LCD inversion (applied to every output pixel), bits 2&ndash;0 border colour index (colour RAM 0x83F0)</td><td>Developer reference</td></tr>
<tr><td>0x20, 0x21</td><td>Position offset PO.H/PO.V: applied to <b>sprites only</b></td><td>Deviation, see 11 (F10)</td></tr>
<tr><td>0x30</td><td>bit 7: 0 = plane 1 in front, 1 = plane 2 in front</td><td>Developer reference; ares agrees</td></tr>
<tr><td>0x32&ndash;0x35</td><td>Plane 1 X/Y, plane 2 X/Y scroll, 8-bit, wrap at 256</td><td>Developer reference; ares agrees</td></tr>
<tr><td>0x100&ndash;0x117</td><td>Monochrome palette registers (compatibility mode)</td><td>Developer reference</td></tr>
<tr><td>0x118</td><td>Background control; enabled only when bits 7&ndash;6 = 10; colour index = bits 2&ndash;0 into colour RAM 0x83E0</td><td>Developer reference (ares enables on bit 6 only; not adopted)</td></tr>
<tr><td>0x7E2</td><td>Mode: bit 7 = 1 compatibility (mono) tables, 0 = K2GE colour; writable by BIOS code only</td><td>Developer reference ("do not modify"); BIOS-only write is ares-referenced, unverified</td></tr></table>
<h3>8.3 Memory areas</h3>
<table class="sm"><tr><th>Area</th><th>Layout</th></tr>
<tr><td>Colour RAM 0x8200&ndash;0x83FF</td><td>256 entries, 12-bit 0x0BGR, 4-bit component expanded &times;17. Sprites 0x8200, plane 1 0x8280, plane 2 0x8300, compat sprite 0x8380, compat plane 1 0x83A0, compat plane 2 0x83C0, background 0x83E0, window 0x83F0. Odd-byte high nibble reads 0.</td></tr>
<tr><td>OAM 0x8800</td><td>64 objects &times; 4 bytes: tile, flags, x, y. Flags: bit 7 H-flip, bit 6 V-flip, bits 4&ndash;3 priority (0 hidden, 1 behind both planes, 2 between planes, 3 in front), bit 2 H-chain, bit 1 V-chain, bit 0 tile bit 8. Palette number at 0x8C00+n (low 4 bits). Chained object x/y are relative to the previous object.</td></tr>
<tr><td>Tilemaps 0x9000 (plane 1), 0x9800 (plane 2)</td><td>32 &times; 32 entries of 16 bits: bit 15 H-flip, bit 14 V-flip, bit 13 mono palette select, bits 12&ndash;9 palette, bits 8&ndash;0 tile.</td></tr>
<tr><td>Tile RAM 0xA000</td><td>8 &times; 8 tiles, 2 bits per pixel, 16 bytes per tile, leftmost pixel in the high bits; index 0 transparent for sprites and planes.</td></tr></table>
<h3>8.4 Compositing order (back to front)</h3>
<p>background; sprite priority 1; rear plane; sprite priority 2; front plane; sprite priority 3; outside-window override (x range and y range). Among sprites the lowest-numbered opaque sprite pixel wins and decides both colour and priority (ares-referenced, not in the documentation; unverified). Colour index: native = layer &times; 0x40 + palette &times; 4 + pixel; compatibility = 0xC0 + layer &times; 0x10 + select &times; 8 + (mono register & 7) (ares-referenced, unverified).</p>

<h2>9. Z80 sound CPU</h2>
<ul>
<li>Z80 core: documented instruction set including CB/DD/ED/FD, block operations, IM 0/1/2, NMI; 3.072 MHz (1 Z80 T-state = 2 CPU states).</li>
<li>Z80 view: 0x0000&ndash;0x0FFF shared RAM; 0x4000 / 0x4001 PSG write ports (rendered by psg.c; 0x4001 = left and tones, 0x4000 = right and noise); 0x8000 comm byte (mirrors 0xBC); a write to 0xC000 raises INT5 on the main CPU. Main side: 0xB8 (0x55 start/reset, 0xAA stop), 0xBA NMI, 0xBC comm.</li>
<li>The BIOS start of cartridge waits on RAM 0x6DA2 bit 7, set by the INT5 handler after the Z80 driver signals; the Z80 core is required for hand-off. DAC writes (0xA2) are recorded by the model.</li></ul>

<h2>10. Cartridge, BIOS boot, input</h2>
<ul>
<li>Header: 0x00&ndash;0x1B licence string, 0x1C start address, 0x20 catalogue number (16-bit), 0x22 sub-number, 0x23 mode (0 mono, 0x10 colour), 0x24&ndash;0x2F title. Library: 115 colour, 1 mono.</li>
<li>Flash: AMD command set (autoselect, program, block/chip erase) at command addresses 0x5555 / 0x2AAA; autoselect +0 = 0x98, +1 = device (0xAB 4 Mbit, 0x2C 8 Mbit, 0x2F 16 Mbit). Basis: BIOS routines FF751D / FF7530 / FF30F8 and the developer reference; not in the datasheet. Image changes available through <code>ngpc_cart_image</code> / <code>ngpc_cart_dirty</code>; persistence to disk not implemented.</li>
<li>Reset path ends in HALT at 0xFF1127 / 0xFF1128 (power-off wait); the power-button NMI wakes it. Port 0xB1 (verified against the BIOS debounce loop at FF1A5D&ndash;FF1A67): bit 0 = power button (1 released, 0 pressed), bit 1 = sub-battery OK (must be 1), bit 2 = 1. After the NMI the BIOS samples bit 0 about 40 times and shuts down if it reads 1; the press must be held (the tools hold it 40 frames).</li>
<li>First boot runs setup screens (language, clock) and needs button input; the settings are held in RAM only. The normal BIOS main loop waits at 0xFF35E7. Battery check reads ADC result 0x60.</li></ul>

<h2>11. Findings register</h2>
<table><tr><th>ID</th><th>Finding</th><th>Result</th></tr>
<tr><td>F1</td><td>NgpCraft disassembler comparison (its decoder vs this decoder over all 116 ROMs)</td><td>423,212 of 423,563 verified instruction lengths agree; 0 length disagreements; 18 printed as <code>db</code> by it (MINC2, MDEC2, BS1F); 333 at positions off its instruction boundaries (sweep desynchronisation). Its claims on LINK frame size &ge; 5 and <code>adc W,B</code> are contradicted by retail code; none adopted.</td></tr>
<tr><td>F2</td><td>Byte pattern <code>CB 81</code></td><td>Flagged 1,365 times in 101 ROMs. 3,000-frame runs with a varied button script (Entry 31): 156 addresses executed, 258 in lifter-reached code not executed, 951 not reached (775 of them more than 1 KiB from any lifter-reached instruction). No hangs. Silicon defect of the CB register forms not modelled.</td></tr>
<tr><td>F3</td><td>Port 0xB1 semantics</td><td>Bit 1 = 0 produced the "sub battery dead" message; corrected to (power ? 0 : 1) | 2 | 4. Power must be held (F4).</td></tr>
<tr><td>F4</td><td>BIOS power hold</td><td>A one-line power pulse released before the debounce loop finished sent the BIOS to shutdown; holding 40 frames gives the real first boot.</td></tr>
<tr><td>F5</td><td>Prescaler base clock</td><td>Literal ratio at 6.144 MHz (&phi;T1 = 1.302 &micro;s; source: unsourced external text) made Faselei! (Japan, Europe) fail: timer 2 with TREG2 = 6 on &phi;T1 fires every 7.8 &micro;s; its interrupt routine (about 140 states, one 8-bit PCM sample to the DAC at 0xA2 per interrupt) leaves the main loop one instruction per interrupt (2,189 of each over 3 frames), the watchdog expires 44 times and the BIOS powers off. With fc = 384 kHz (developer reference) &phi;T1 = 20.83 &micro;s, timer 2 runs at 8 kHz and the title runs 3,220 frames with 0 watchdog expiries. Census 116 ROMs: literal base 5 flagged (Faselei! &times; 2, Neo Turf Masters Beta, Pusher Program, Hanabi), 384 kHz base 3 flagged (Neo Turf Masters Beta, Pusher Program, Hanabi); of these, Hanabi is not a failure (F11).</td></tr>
<tr><td>F6</td><td>Timer 2 / timer 3 setup of Faselei! and the base-clock conflict</td><td>T23MOD = 0x05 (both timers on &phi;T1, 8-bit independent), TREG2 = 6, TREG3 = 0x62 (98), T01MOD = 0x0C, TREG0 = 1, TREG1 = 0xBB. TRUN 0x88 at frame 1481 (prescaler + timer 3), 0x8C at 1760 (+ timer 2), 0x84 at 1801 (timer 3 stopped). TREG3 = 0x62 on &phi;T1 with TFFCR 0xB0 and T23MOD 0x05 is also the setting of the other titles measured (Puyo Pop, SNK vs. Capcom: The Match of the Millennium). Periods at 384 kHz: timer 2 8 kHz, timer 3 match 490 Hz; at 6.144 MHz: 128 kHz and 7.84 kHz. Conflict: the developer reference states &phi;T1 = 20.83 &micro;s (table and the example's own comment) and also "about 7,800 IRQ/s" for TREG3 = 0x62; 98 &times; 20.83 &micro;s gives 490/s, so the reference contradicts itself. Both timers share one prescaler, so one &phi;T1 applies. Status: provisionally resolved, pending hardware verification (implementation kept at 384 kHz). Basis: Faselei!'s timer-2 routine (about 140 states per interrupt) requires 6 &times; &phi;T1 &gt; 22.8 &micro;s, i.e. &phi;T1 &gt; 3.8 &micro;s, which excludes 1.302 &micro;s (and 0.651 &micro;s); the 7,800 figure is therefore not attainable and is treated as an error in the reference (it equals 1 / (98 &times; 1.302 &micro;s)). The Z80 interrupt routine at 0x38 measured in three titles is 45 T-states, so a 490 Hz tick is serviceable. The Z80 routine's execution cost shows a 490 Hz tick is serviceable, not that it is the intended frequency. No document or physical measurement confirms the timing.</td></tr>
<tr><td>F7</td><td>Clock gear</td><td>Faselei! runs with gear register 0x80 = 0 (full speed). Neither provided Toshiba datasheet describes a clock gear; only the developer reference does. The model scales CPU states only; prescaler, video, RTC, watchdog and Z80 stay on the fixed clock.</td></tr>
<tr><td>F8</td><td>Neo Turf Masters (World) (En,Ja) (Beta)</td><td>Retail version runs (3,220 frames, 0 expiries). The Beta file differs in 2,212 bytes: 2,196 in the save area 0x3E0000&ndash;0x3E0AFF (retail holds a saved game, Beta erased) and 16 single bytes at 256-byte-aligned offsets, each +1 (bit 0 set). Only the byte at 0x20AC00 matters: retail 0x0E (RET) vs Beta 0x0F (RETD d16, operand C3 F9), which moves XSP by &minus;1,597 and corrupts the stack. The model executes RETD as documented. Whether the Beta file is a genuine build or a corrupted dump is not established by the byte comparison (16 +1 differences at 256-byte-aligned offsets suggest dump corruption but do not prove it). Project decision: the crash is not treated as a model defect.</td></tr>
<tr><td>F9</td><td>Pusher Program (PP-AA01)</td><td>Hands off at frame 26, then ends in BIOS power-off with 110 watchdog expiries; appears to wait for a link partner (serial not modelled). Unresolved.</td></tr>
<tr><td>F10</td><td>Position offset 0x8020/0x8021</td><td>Developer reference: shifts the entire display (sprites and both planes). Model: sprites only (ares also sprites only). Puyo Pop mode select (PO = 0xF8 / 0xFC, plane scrolls unchanged) rendered both ways: whole-display shifts the planes 8 px against the sprites (cursor bracket and tag misaligned, left rabbit clipped, field frame asymmetric); sprites-only aligns. Project decision: keep sprites only (documented deviation).</td></tr>
<tr><td>F11</td><td>Hanabi (Japan)</td><td>Census end state PC 0xFF22A9 is a BIOS interrupt-vector trampoline (<code>PUSH.W (0x6FD4) / RET</code>), not a failure. 264,844 of 277,678 interrupts are timer 0 on TI0 (TREG0 = 1, one per scanline; the raster-bar header uses it). With scripted input the title, mode select, notebook and data menus render complete; transition frames show fade and slide.</td></tr>
<tr><td>F12</td><td>Puyo Pop mode select</td><td>An earlier right-edge clip was a mid-slide animation frame. Settled frames show three complete rabbits, yellow body columns 1&ndash;158 of 160 (1 px margin each side). Window at that state: X 0, Y 4, W 160, H 144; plane 1 scroll (0x00, 0xFC); plane 2 scroll (0x60, 0xFC); registers static across the frame.</td></tr>
<tr><td>F13</td><td>Watchdog period experiment</td><td>A flat 1 s period (as in the reference emulator) leaves Pusher Program (76 vs 110 expiries) and Neo Turf Masters Beta (21 vs 30) in the power-off state: the period is not their cause. Not adopted.</td></tr>
<tr><td>F14</td><td>Reference emulator source diff (reference only, not authoritative)</td><td>Confirmed: 515 states per line, VBlank at line 152, OAM/tilemap/palette layouts, plane priority order, window and colour decode. Ares-referenced, unverified, kept: lowest-numbered sprite wins, compatibility colour tables, BIOS-only 0x87E2 write, line count from 0x8006, colour-RAM high-nibble masks. Differences not adopted: background enable on bit 6 only (documentation: bits 7&ndash;6 = 10), absence of LCD inversion (documentation: 0x8012 bit 7). Differences open: TI0 pulse phase (model: end of lines 0&ndash;151; reference: lines 0&ndash;150 and start of the last line; both 152 per frame; documentation: 152 pulses per frame on visible lines only, phase not specified, so documentation does not decide it; Entry 10), watchdog counter reset on WDMOD write, ADC flat 1023, serial stub, RTC without alarm.</td></tr><tr><td>F16</td><td>Window edge inclusivity (Hardware-Registers 5.1, Effects-and-Raster 7 and parameter table, Game-Loop)</td><td>Documentation: 0x8004/05 are width/height (max 160/152), full screen 0,0,160,152, closed 0,0; this defines [X, X+W) x [Y, Y+H). The model uses the same range. The note &ldquo;some games use 159/151&rdquo; was not observed in retail; Game-Loop calls the bytes &ldquo;right/bottom bounds&rdquo;, contradicting the width/height wording and not adopted. Scan of all 116 ROMs (frames 1500&ndash;2200, once per frame, 189 distinct states): 112 titles hold 0,0,160,152; 96 centred wipe states satisfy 2X+W = 160 and 2Y+H = 152, which is symmetric only under the half-open reading. Model kept. Mid-frame window changes not covered by the scan.</td></tr><tr><td>F17</td><td>Character Over, 0x8010 bit 7 (Hardware-Registers 5.1 and 12.1, Sprites-and-OAM, Game-Loop 11)</td><td>Documentation names two causes (too many sprites overlapping on one scanline; VRAM access during active render) and gives no threshold, timing or effect. Model: bit never set. Retail measurement, 116 ROMs, frames 1500&ndash;2600 sampled once per frame: up to 37 sprites cover one scanline (Neo Poke Pro Yakyuu), 26 Pachi-Slot Azteca, 24 Pachi-Slot Hanabi, 22 Densha de Go! 2; whether hardware sets the bit for these is not established, so no threshold is adopted. Not implemented; retail reads of the bit not measured.</td></tr><tr><td>F18</td><td>Mid-frame window changes (Effects-and-Raster 1.1, 6.5; DMA 4.2; Game-Loop)</td><td>Documentation: video registers written mid-frame apply from the next scanline; MicroDMA channel 0 can be pointed at 0x8002 per scanline; window_flush runs last in the main loop (not in VBlank). No sampling point within a line and no window latch are documented (the line-0 latch is stated for scroll only). Model: window registers read per line when the line is rendered; interrupt-routine writes first apply to the next line. Retail: 45 of 116 ROMs change the window during visible lines (frames 1500&ndash;2200, read after each line), at most 3 changes per frame, at lines 3&ndash;150, consistent with one flush per frame from the main loop. Sampling point inside a line unestablished; no reference frames.</td></tr><tr><td>F19</td><td>TI0 pulse width, register sampling point, RAS.H (Hardware-Registers 5.1/12.1, Effects-and-Raster 1.1/1.3/6.2/6.5, DMA 2.3)</td><td>Documentation: HBlank about 5 &micro;s (about 30 cycles); a routine longer than that has its last write land on the next scanline; RAS.H is &ldquo;time remaining on current line&rdquo;; sub-scanline TREG0 values given in CPU cycles (not reconcilable with the timer clock sources, not adopted). Model: instantaneous TI0 pulse at line end, whole line sampled once at line end (so the documented late-write glitch cannot occur), RAS.H previously counted the visible 480 states upward (35 non-visible states). Retail: 0x8008 read by 3 ROMs, 0x8009 by 22, 0x8010 by 6 (frames 1500&ndash;2200). RAS.H was changed (F20); pulse position and sample instant remain open (F21).</td></tr><tr><td>F20</td><td>RAS.H direction and scale (DMA 2.3, Hardware-Registers 5.1)</td><td>Documentation: time remaining on the current line (counts down, every line); unit and range not given. Previous model: visible part counted upward, 0 in VBlank (reference-emulator-derived). Changed: 0x8008 = (515 &minus; line state) &gt;&gt; 2, 128 to 0, every line; step size kept (undocumented). Retail: Memories Off - Pure polls it in eight loops against 0x3C (both senses) and writes scroll Y, PO.V and the background colour once per line; Neo Derby, SNK vs. Capcom titles and Soreike Hanafuda use it as entropy. Frame digests unchanged to frame 1800 (Memories Off, Neo Derby); interpreter/recompiler 116/116 identical; hw_test 186, k2ge_test 41.</td></tr><tr><td>F21</td><td>Register sampling point (Effects-and-Raster 1.1, 6.5; Game-Loop 11)</td><td>Documentation: writes apply from the next scanline; writes after the HBlank window land on the next scanline; sample instant, granularity and pulse position not documented. Model: whole line sampled at line end. Retail write positions (frames 1500&ndash;2000): scroll writes concentrate at line states 0&ndash;95 (interrupt routines) plus a uniform floor from polling code; Memories Off writes window/PO and colour RAM at line states about 275&ndash;350 on every line. Sample instant not established; no code change; no reference frames.</td></tr><tr><td>F22</td><td>PSG and DAC rendering (psg.c; Audio.md, SN76489AN datasheet, retail usage)</td><td>Documented: register format, f = 3,072,000 / (32 n), 2 dB attenuation steps with 15 = off, noise control and clearing. Measured from retail code (115 of 116 titles write PSG data): every attenuation is written to both ports (per-side stereo), tone 1/2 frequencies only to 0x4001, noise control and a separate frequency register only to 0x4000. Assumed and listed in the source: left = 0x4001, divider 0 = 1, 15-bit noise register with bit0/bit3 feedback, amplitude 0.2 &times; 10<sup>&minus;2att/20</sup> per voice, DAC unsigned centred at 0x80 (measured), box-filter decimation and 15 Hz high-pass. tests/psg_test 24 checks; four titles rendered for 40 s each without clipping or DC offset, dominant tones at musical pitches. Subjective sound quality not assessed.</td></tr><tr><td>F15</td><td>Renderer diff against the graphics documentation (Colors-and-Palettes, Sprites-and-OAM, Tilemaps-and-Scrolling, Hardware-Registers sections 5 and 8)</td><td>Agree: colour format 0x0BGR and palette bank layout, tilemap entry fields, 32 &times; 32 maps with 8-bit scroll wrap at 256, tile rows big-endian 2 bpp, index 0 transparent on planes and sprites, sprite priority codes, 64 objects, palette numbers at 0x8C00, plane priority bit. <b>Chaining:</b> the documentation places the chain flag on the first slot and says the extension slot's x/y and flags are ignored; the model (and ares) take the flag on the following slot with x/y as offsets relative to the previous slot. Scan of all 116 ROMs, 3,000 frames: 42 titles use chain flags; in all 216 sampled entries the flagged slot carries both chain bits (flags 0x07/0x17/0x1F...), small relative offsets (for example x = 8, y = 0; x = 240, y = 8) and consecutive tile numbers, after an unflagged anchor slot. This matches the model, not the documentation; chained logos render intact (Crush Roller, Cool Boarders Pocket). Model kept; documentation statement not adopted (retail data excludes it). <b>Character Over</b> (0x8010 bit 7): the documentation gives contradictory conditions (64 sprites per scanline; VRAM access during render) and no threshold; not modelled.</td></tr>
</table>

<h2>12. Verification results</h2>
<table><tr><th>Check</th><th>Result</th></tr>
<tr><td>Known-answer tests (CPU reference worked examples)</td><td>145 / 145</td></tr>
<tr><td>State-count tests</td><td>80 / 80</td></tr>
<tr><td>Instruction-level execution tests</td><td>11,871 / 11,871</td></tr>
<tr><td>ALU cross-checks</td><td>4,500,000 and 7,400,764 comparisons, 0 mismatches</td></tr>
<tr><td>Encodings generated from Appendix B/C tables</td><td>40,426, 0 mismatches; 2,560 definedness checks, 0 mismatches</td></tr>
<tr><td>Differential fuzz, interpreter vs recompiled blocks (not re-run in this entry; core and lifter unchanged)</td><td>323,400 runs, 0 mismatches; 7,678,406 recompiled blocks</td></tr>
<tr><td>BIOS lockstep, interpreter vs recompiled</td><td>5,087 blocks, 13,447 instructions, 72,875 states, 0 divergences</td></tr>
<tr><td>tests/hw_test</td><td>224 checks, 0 failures</td></tr><tr><td>tests/psg_test</td><td>24 checks, 0 failures</td></tr>
<tr><td>tests/z80_test</td><td>73 checks, 0 failures</td></tr>
<tr><td>tests/k2ge_test (colour decode, background enable, tile order and flips, scroll wrap, plane priority, sprite placement/hide/palette/flips/priorities/chaining/offset/wrap, window, inversion, compatibility tables)</td><td>41 checks, 0 failures</td></tr>
<tr><td>BIOS + each ROM to cartridge code, 3,200 frames, scripted input (384 kHz base)</td><td>116 / 116 reach cartridge code; 0 undefined opcodes; 2 end in the BIOS power-off state with watchdog expiries (Neo Turf Masters Beta, Pusher Program; see F8, F9). Hanabi is listed by the census only because its final PC lies in BIOS address space; it is running, not powered off, with 0 expiries (F11)</td></tr>
<tr><td>Interpreter vs recompiled blocks, system state digest at every video line, 2,000 frames per ROM. Both modes poll hardware at the same unit boundaries, so this shows equivalence under a shared scheduling model, not hardware timing precision</td><td>%(mc)s</td></tr></table>

<h2>13. Sources of fact</h2>
<table><tr><th>Source</th><th>Used for</th></tr>
<tr><td>CPU books (900H, TLCS-900/H instruction set, Appendix A/B/C)</td><td>Decoder, flags, state counts, conformance passes (log Entries 2&ndash;4)</td></tr>
<tr><td>TMP95C061B / TMP95C265F-CS64F datasheets</td><td>Interrupt controller, micro DMA, timers, watchdog, ADC, state duration, prescaler formula</td></tr>
<tr><td>Developer reference (docs/DEVREF)</td><td>NGPC registers, K2GE layouts, memory map, prescaler base clock, Z80 mapping</td></tr>
<tr><td>BIOS image</td><td>Port semantics, boot path, flash routines, battery check, Z80 hand-off</td></tr>
<tr><td>Reference emulator source (reference only)</td><td>Cross-check; every ares-only change marked unverified above</td></tr>
<tr><td>Z80 documents (docs/NGPC)</td><td>Z80 core</td></tr>
<tr><td>Manuals archive (roms/manuals)</td><td>Not yet read</td></tr></table>

<h2>14. Open items</h2>
<ul>
<li>Prescaler base clock / timer 3 rate (F6): 384 kHz is the supported working hypothesis, provisionally resolved pending hardware verification. Evidence: Faselei! timer 2 compatibility and the reference's internal contradiction; not established: the intended Z80 interrupt frequency.</li>
<li>Pusher Program power-off (F9).</li>
<li>WDMOD-write counter reset, interrupt priority and micro DMA timing against the reference emulator; reference I/O file not fully diffed. Unspecified video behaviour (TI0 pulse position and width, register sample instant, RAS.H unit and range, Character Over condition, 159/151 window edge) is classified &ldquo;unspecified (no data)&rdquo; and kept as modelled (Entry 17).</li>
<li>Hardware polling occurs between blocks (interpreter and recompiler share the same unit boundaries); interrupt latency and in-block timing are therefore approximate, and interpreter/recompiler agreement does not validate them against hardware.</li>
<li>State-to-seconds scale and the state/prescaler relation (section 4).</li>
<li>Character Over status (0x8010 bit 7) not modelled: documentation gives no usable condition.</li>
<li>Window edge inclusivity (documentation ambiguity 159/151 vs 160/152).</li>
<li><code>CB 81</code>: 258 addresses in reachable code not exercised, 951 not reached (Entry 31).</li>
<li>Link (Entries 35-48): Last Blade matches, SNK vs. Capcom fight and King of Fighters R-2 VS match run over the cable on two consoles with scripted inputs; match-end teardown (F8 FE FE, return to idle) observed. Pair identity (Entry 49): Last Blade, 4,000 frames, both consoles, live = interpreter replay = recompiled replay at every frame. Entry 52: earlier link failures on Samurai Shodown! 2 and Baseball Stars Color came from the harness (console output read through pipes stalled one console about 6 s), not the serial model. Per-game link status is kept in reports/RecoPocket_Link_Compatibility.pdf (Entries 52-58): linked play for 60 seconds or more on Baseball Stars Color (4,050 frames) and Bust-A-Move Pocket (about 4,300 frames); placeholders: Biomotor Unitron, Card Fighters Clash (both versions); Crush Roller handshake ends in Error (cause not isolated; port 0xB1 bit 2 now follows the peer /RTS level, inferred). Latency sweeps are not run (placeholder for future testing). Delay tolerance measured earlier on Last Blade only (one way): full speed to 4 ms, slow motion at 8 and 16 ms, one of six attempts linked at 33 ms; jitter 8 ms + 0-8 ms and one dropped byte in 400 end the link. Remaining cartridges in the list are not yet tested. King of Fighters R-2 Beta images and other cartridges not verified. Image-only manuals (48 of 74) unread. Audible output verified by device measurement only (no listening by the author of this log).</li>
<li>Manuals archive unread; no reference frames exist, so rendering has been judged by inspection and unit checks only.</li></ul>

<h2>Appendix A. ROM library (116 images)</h2>
<p class="s">115 colour, 1 monochrome. Sizes: 512 KiB &times; 17, 1,024 KiB &times; 46, 2,048 KiB &times; 49, 4,096 KiB &times; 4. All 116 reach cartridge code in the 3,200-frame census.</p>
<div class="sm">%(roms)s</div>
<div style="white-space:pre-wrap;font-size:8.5pt;margin-top:14pt;border-top:1px solid #000;padding-top:6pt">CREATOR, RESEARCHER &amp; PROJECT DIRECTOR: Chris Kincaid
NETWORK/SERIAL LINK ENGINEERING FRAMEWORK: Caio Luders https://github.com/caioluders/ngp-link
GENERAL CODE IMPLEMENTATION &amp; TROUBLESHOOTING: Anthropic Claude Sonnet 5.5
DIFFERENTIAL TESTING: ares https://github.com/ares-emulator/ares
RecoPocket will always be free and open-source. It is built from hard documentation,  dedicated fan research, and reverse engineering efforts.</div>
"""
mc = ('%d / %d identical; %s recompiled blocks executed' % (mc_ok, mc_n, format(mc_blocks, ',')) if mc_n else 'not run')
html = html.replace('%(mc)s', mc).replace('%(roms)s', romtable)

story = pymupdf.Story(html=html)
out = "reports/RecoPocket_Project_Sheet.pdf"
w = pymupdf.DocumentWriter(out)
mediabox = pymupdf.paper_rect("a4"); where = mediabox + (45, 45, -45, -45)
more = 1
while more:
    dev = w.begin_page(mediabox); more, _ = story.place(where); story.draw(dev); w.end_page()
w.close()
d = pymupdf.open(out); d.set_metadata({}); d.saveIncr(); print(d.page_count, "pages", mc)
