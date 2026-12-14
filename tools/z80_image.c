/* Boots a cartridge to the given frame, then calls the cartridge's own sound-set loader (entry address, id in XWA)
   as a subroutine on the main CPU (return into a HALT placed in work RAM), lets the system run the given number of
   further frames and writes the 4 KB sound CPU RAM image the loader produced.
   usage: z80_image bios rom boot_frame loader_addr id run_frames out.bin */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
int main(int argc, char **argv) {
  if (argc < 8) return 2;
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); if (!bios || !rom) return 3;
  int boot = atoi(argv[3]); uint32_t entry = (uint32_t)strtoul(argv[4], 0, 0); int id = atoi(argv[5]), run = atoi(argv[6]);
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  for (int f = 0; f < boot; f++) { for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons(f > 150 && f % 30 < 6 && f < 1480 ? BTN_A : 0, f >= 3 && f < 43); ngpc_run(LINE_FC); } }
  t900_cpu *c = ngpc_cpu(); uint8_t *ram = ngpc_ram();
  ram[0x6FF0 - 0x4000] = 0x05;                                  /* HALT */
  uint8_t sf = c->iff; c->iff = 7;
  c->bank[c->rfp][0] = (uint32_t)id;                           /* XWA */
  c->x[3] -= 4; { uint32_t sp = c->x[3] - 0x4000, ra = 0x6FF0; for (int i = 0; i < 4; i++) ram[sp + i] = (uint8_t)(ra >> (8 * i)); }
  c->pc = entry; c->halted = false;
  int guard = 0; while (!(c->halted && c->pc >= 0x6FF0 && c->pc <= 0x6FF1) && guard++ < 400000) { ngpc_run(64); }
  fprintf(stderr, "loader returned after %d slices, pc %06X\n", guard, c->pc);
  for (int f = 0; f < run; f++) for (int s = 0; s < (int)LINES_TOTAL; s++) ngpc_run(LINE_FC);
  (void)sf;
  FILE *o = fopen(argv[7], "wb"); fwrite(ngpc_z80ram(), 1, 4096, o); fclose(o);
  return 0;
}
