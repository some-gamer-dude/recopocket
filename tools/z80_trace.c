/* Runs a cartridge with the periodic-A input script and logs, between two frames, the sound CPU's decoded music stream
   as seen by the cartridge's driver (Last Blade driver addresses) together with every PSG register write.
   Records: "<fc> B <nbits> <caller> <value> <iy>"  bit-field read through the driver's bit reader (RST 0x30 / 0x048F)
            "<fc> C <channel> <opcode>"        4-bit command code read at 0x0384
            "<fc> S <channel> <iy> <start>"    track start (stream pointer stored for a channel)
            "<fc> P <port> <byte>"             PSG register write
   usage: z80_trace bios rom first_frame last_frame out.txt [coverage.txt [z80ram_at_first_frame.bin]]   (coverage: addresses where the sound CPU executed an instruction, whole run) */
#include "ngpc.h"
#include "psg.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static FILE *out; static int on; static uint8_t cov[4096];
static struct { int n; uint16_t sp; } stk[16]; static int sd;
static uint16_t m16(uint16_t a) { return (uint16_t)(z80_bus_r8(a) | z80_bus_r8(a + 1) << 8); }
static void hook(z80_cpu *c) {
  uint16_t pc = c->pc; if (pc < 4096) cov[pc] = 1;
  if (!on) return;
  if (pc == 0x048F) { if (sd < 16 && !(sd && stk[sd - 1].sp == c->sp)) { stk[sd].n = c->r[7]; stk[sd].sp = c->sp; sd++; } }   /* an interrupt return can present the same pc twice: ignore a repeat with the same stack pointer */
  else if (pc == 0x04C6 && sd) {
    if (m16(c->sp) == 0x0499 || c->sp != stk[sd - 1].sp) return;      /* inner half of a read wider than 8 bits, or a repeat after an interrupt return */
    sd--; int n = stk[sd].n; unsigned v = n <= 8 ? c->r[7] : ((unsigned)c->r[3] << (n - 8)) | c->r[7];
    fprintf(out, "%llu B %d %04X %u %04X\n", (unsigned long long)ngpc_fc(), n, m16(stk[sd].sp), v, c->iy);
  } else if (pc == 0x05D4) {
    fprintf(out, "%llu S %d %04X %04X\n", (unsigned long long)ngpc_fc(), c->iy >= 0xE5 ? (c->iy - 0xE5) / 0x20 : -1, c->iy, m16(c->iy + 5));
  } else if (pc == 0x0384) {
    int ch = c->iy >= 0xE5 ? (c->iy - 0xE5) / 0x20 : -1;
    fprintf(out, "%llu C %d %d\n", (unsigned long long)ngpc_fc(), ch, c->r[7]);
  }
}
static void ptrace(int port, uint8_t v) { if (on) fprintf(out, "%llu P %d %02X\n", (unsigned long long)ngpc_fc(), port, v); }
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
int main(int argc, char **argv) {
  if (argc < 6) return 2;
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); if (!bios || !rom) return 3;
  int f0 = atoi(argv[3]), f1 = atoi(argv[4]); out = fopen(argv[5], "w");
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0); ngpc_set_z80_hook(hook); psg_set_trace(ptrace);
  for (int f = 0; f <= f1; f++) {
    on = f >= f0;
    if (f == f0 && argc > 7) { FILE *q = fopen(argv[7], "wb"); fwrite(ngpc_z80ram(), 1, 4096, q); fclose(q); }
    for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons(f > 150 && f % 30 < 6 ? BTN_A : 0, f >= 3 && f < 43); ngpc_run(LINE_FC); }
  }
  fclose(out);
  if (argc > 6) { FILE *q = fopen(argv[6], "w"); for (int i = 0; i < 4096; i++) if (cov[i]) fprintf(q, "0x%04X\n", i); fclose(q); }
  return 0;
}
