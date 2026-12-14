/* Runs BIOS + ROM with a varied button script and records which cartridge addresses were executed (interpreter, per instruction)
   and which were read as data by the main CPU.
   usage: coverage bios rom frames out_prefix   -> out_prefix.exec / out_prefix.read: bitmaps over 0x000000-0x3FFFFF (bit = address & 7 of byte address >> 3) */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t ex[0x400000 / 8], rd[0x400000 / 8];
static void on_exec(uint32_t pc) { pc &= 0xFFFFFF; if (pc < 0x400000) ex[pc >> 3] |= (uint8_t)(1u << (pc & 7)); }
static void on_read(uint32_t a, int n) { a &= 0xFFFFFF; for (int i = 0; i < n; i++) { uint32_t x = a + (uint32_t)i; if (x >= 0x200000 && x < 0x400000) rd[x >> 3] |= (uint8_t)(1u << (x & 7)); } }
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) { fclose(f); return 0; } fclose(f); return b; }
int main(int argc, char **argv) {
  if (argc < 5) return 2;
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); if (!bios || !rom) return 3;
  int frames = atoi(argv[3]);
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0); ngpc_set_exec_hook(on_exec); ngpc_set_read_hook(on_read);
  static const uint8_t combo[] = { BTN_A, BTN_B, BTN_DOWN, BTN_UP, BTN_RIGHT, BTN_LEFT, BTN_OPTION, BTN_A | BTN_B, BTN_A, BTN_RIGHT | BTN_A, BTN_DOWN | BTN_A, BTN_LEFT | BTN_B };
  for (int f = 0; f < frames; f++) {
    int bt = 0; if (f > 150) { int ph = f % 24; if (ph < 6) bt = combo[(f / 24) % (int)sizeof combo]; }
    for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons((uint8_t)bt, f >= 3 && f < 43); ngpc_run(LINE_FC); }
  }
  char p[1024]; FILE *o;
  snprintf(p, sizeof p, "%s.exec", argv[4]); o = fopen(p, "wb"); fwrite(ex, 1, sizeof ex, o); fclose(o);
  snprintf(p, sizeof p, "%s.read", argv[4]); o = fopen(p, "wb"); fwrite(rd, 1, sizeof rd, o); fclose(o);
  return 0;
}
