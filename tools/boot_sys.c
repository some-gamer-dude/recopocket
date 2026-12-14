/* Boot BIOS + cartridge on the system layer (interpreter-only scheduling) and report hand-off/run state. */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *load(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(2); fclose(f); return b;
}
static uint32_t undef_pc; static int undef_n;
static void on_undef(t900_cpu *c, uint32_t pc) { (void)c; if (!undef_n++) undef_pc = pc; }

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "boot_sys BIOS ROM [frames]\n"); return 2; }
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr);
  int frames = argc > 3 ? atoi(argv[3]) : 60; int pressA = argc > 4;
  t900_undef_hook = on_undef;
  ngpc_init(bios, nb, rom, nr);
  ngpc_use_blocks(0);
  t900_cpu *c = ngpc_cpu();
  uint32_t entry = (uint32_t)rom[0x1C] | rom[0x1D] << 8 | rom[0x1E] << 16 | (uint32_t)rom[0x1F] << 24;
  int handoff = -1; uint32_t stray = 0; int stray_frame = -1;
  for (int f = 0; f < frames; f++) {
    for (int s = 0; s < (int)LINES_TOTAL; s++) {
      ngpc_set_buttons(pressA && f > 200 && (f % 40) < 4 ? BTN_A : 0, f >= 3 && f < 43);   /* power: held 40 frames */
      ngpc_run(LINE_FC);
      uint32_t pc = c->pc & 0xFFFFFF;
      if (handoff < 0 && pc >= 0x200000 && pc < 0x400000) handoff = f;
      int ok = pc >= 0xFF0000 || (pc >= 0x200000 && pc < 0x400000) || (pc >= 0x800000 && pc < 0xA00000) || (pc >= 0x4000 && pc < 0x7000);
      if (!ok && !stray) { stray = pc; stray_frame = f; }
    }
  }
  printf("entry=%06X handoff_frame=%d pc=%06X iff=%d xsp=%08X frames=%llu irq=%llu nmi=%llu dma=%llu wd=%llu undef=%d",
         entry, handoff, c->pc, c->iff, c->x[3], (unsigned long long)ngpc_stat(3), (unsigned long long)ngpc_stat(1),
         (unsigned long long)ngpc_stat(2), (unsigned long long)ngpc_stat(0), (unsigned long long)ngpc_stat(4), undef_n);
  if (undef_n) printf(" undef_pc=%06X", undef_pc);
  if (stray) printf(" stray_pc=%06X@frame%d", stray, stray_frame);
  printf(" halted=%d\n", c->halted);
  return 0;
}
