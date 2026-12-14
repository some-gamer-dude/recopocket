/* Runs the system layer twice (interpreter, then recompiled blocks) for the same inputs and compares the
   state digest at the end of every frame. Usage: mode_cmp BIOS ROM FRAMES */
#include "../src/hw/ngpc.h"
#include "../src/rt/t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const rt_block bios_blocks[]; extern const size_t bios_nblocks;
extern const rt_block rom_blocks[];  extern const size_t rom_nblocks;

static uint8_t *load(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(2); fclose(f); return b;
}

static t900_cpu *snap[2]; static uint32_t *ldig[2];
static void pass(const uint8_t *bios, size_t nb, const uint8_t *rom, size_t nr, int frames, int blocks, uint32_t *dig, uint64_t *blockrun) {
  snap[blocks] = calloc((size_t)frames * LINES_TOTAL, sizeof(t900_cpu)); ldig[blocks] = calloc((size_t)frames * LINES_TOTAL, 4);
  ngpc_init(bios, nb, rom, nr);
  rt_clear(); rt_register(bios_blocks, bios_nblocks); rt_register(rom_blocks, rom_nblocks);
  ngpc_use_blocks(blocks);
  for (int f = 0; f < frames; f++) {
    for (int l = 0; l < LINES_TOTAL; l++) {
      ngpc_set_buttons((f > 150 && (f % 30) < 6) ? BTN_A : 0, f >= 3 && f < 43);   /* power held 40 frames */
      ngpc_run(LINE_FC);
      snap[blocks][f * LINES_TOTAL + l] = *ngpc_cpu(); ldig[blocks][f * LINES_TOTAL + l] = ngpc_digest();
    }
    dig[f] = ngpc_digest();
  }
  *blockrun = ngpc_stat(5);
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: mode_cmp BIOS ROM FRAMES\n"); return 2; }
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); int frames = atoi(argv[3]);
  uint32_t *a = calloc((size_t)frames, 4), *b = calloc((size_t)frames, 4); uint64_t ra = 0, rb = 0;
  pass(bios, nb, rom, nr, frames, 0, a, &ra);
  pass(bios, nb, rom, nr, frames, 1, b, &rb);
  int first = -1; for (int f = 0; f < frames; f++) if (a[f] != b[f]) { first = f; break; }
  if (first >= 0) {
    for (int i = 0; i < frames * LINES_TOTAL; i++) if (ldig[0][i] != ldig[1][i]) {
      t900_cpu *x = &snap[0][i], *y = &snap[1][i];
      printf("first line divergence: frame %d line %d\n", i / LINES_TOTAL, i % LINES_TOTAL);
      printf(" interp: pc=%06X cyc=%llu f=%02X iff=%d halted=%d xwa=%08X xsp=%08X\n", x->pc, (unsigned long long)x->cycles, x->f, x->iff, x->halted, x->bank[x->rfp][0], x->x[3]);
      printf(" blocks: pc=%06X cyc=%llu f=%02X iff=%d halted=%d xwa=%08X xsp=%08X\n", y->pc, (unsigned long long)y->cycles, y->f, y->iff, y->halted, y->bank[y->rfp][0], y->x[3]);
      if (i > 0) printf(" previous line digests equal; prev interp pc=%06X cyc=%llu, blocks pc=%06X cyc=%llu\n", snap[0][i-1].pc, (unsigned long long)snap[0][i-1].cycles, snap[1][i-1].pc, (unsigned long long)snap[1][i-1].cycles);
      break;
    }
  }
  printf("frames=%d blocks_executed=%llu first_divergence=%d final_digest=%08X/%08X\n", frames, (unsigned long long)rb, first, a[frames - 1], b[frames - 1]);
  return first >= 0;
}
