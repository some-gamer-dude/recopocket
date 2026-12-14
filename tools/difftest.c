/* Differential test: recompiled blocks vs interpreter, randomised machine state, identical bus model. */
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const rt_block fuzz_blocks[]; extern const size_t fuzz_nblocks;

/* ---- bus: ROM image + deterministic noise elsewhere, writes logged ---- */
typedef struct { uint32_t a; uint8_t v; } wr_t;
typedef struct { wr_t w[8192]; int n; } ctx_t;
static ctx_t ctx[2]; static ctx_t *cur;
static uint8_t *rom; static uint32_t rom_lo = 0x200000, rom_n; static uint64_t noise_seed;
static uint8_t noise(uint32_t a) { uint64_t x = (a + 1ull) * 0x9E3779B97F4A7C15ull ^ noise_seed; x ^= x >> 29; x *= 0xBF58476D1CE4E5B9ull; x ^= x >> 32; return (uint8_t)x; }
static int in_rom(uint32_t a) { return a >= rom_lo && a < rom_lo + rom_n; }
static uint8_t rd8(const ctx_t *x, uint32_t a) {
  a &= 0xFFFFFF;
  for (int k = x->n - 1; k >= 0; k--) if (x->w[k].a == a) return x->w[k].v;
  return in_rom(a) ? rom[a - rom_lo] : noise(a);
}
uint8_t bus_fetch8(uint32_t a) { a &= 0xFFFFFF; return in_rom(a) ? rom[a - rom_lo] : 0; }
uint8_t bus_r8(uint32_t a) { return rd8(cur, a); }
uint16_t bus_r16(uint32_t a) { return (uint16_t)(bus_r8(a) | bus_r8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { return bus_r16(a) | (uint32_t)bus_r16(a + 2) << 16; }
void bus_w8(uint32_t a, uint8_t v) { a &= 0xFFFFFF; if (in_rom(a)) return; if (cur->n < 8192) { cur->w[cur->n].a = a; cur->w[cur->n].v = v; cur->n++; } }
void bus_w16(uint32_t a, uint16_t v) { bus_w8(a, (uint8_t)v); bus_w8(a + 1, (uint8_t)(v >> 8)); }
void bus_w32(uint32_t a, uint32_t v) { bus_w16(a, (uint16_t)v); bus_w16(a + 2, (uint16_t)(v >> 16)); }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

static uint64_t rs = 88172645463325252ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }

static uint8_t *load(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(2); fclose(f); return b;
}

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "difftest IMAGE.bin SLOTS.txt REPS [seed]\n"); return 2; }
  size_t n; rom = load(argv[1], &n); rom_n = (uint32_t)n;
  FILE *sf = fopen(argv[2], "r"); int reps = atoi(argv[3]); if (argc > 4) rs ^= strtoull(argv[4], 0, 10) * 0x9E3779B97F4A7C15ull;
  rt_register(fuzz_blocks, fuzz_nblocks);
  char line[64]; long runs = 0, bad = 0, recomp_blocks = 0;
  while (fgets(line, sizeof line, sf)) {
    uint32_t slot = (uint32_t)strtoul(line, 0, 16); char *opn = strchr(line, ' ');
    for (int rep = 0; rep < reps; rep++) {
      noise_seed = ((uint64_t)rnd() << 32) | rnd();
      t900_cpu a; memset(&a, 0, sizeof a);
      for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) a.bank[i][j] = rnd() ^ (rnd() << 16);
      for (int j = 0; j < 4; j++) a.x[j] = rnd() ^ (rnd() << 16);
      a.x[3] = 0x100000 + (rnd() & 0xFFFF0);           /* stack in plain memory, avoids ROM overlap */
      uint32_t sr = rnd(); a.f = (uint8_t)(sr & 0xD7); a.fa = (uint8_t)(rnd() & 0xD7);
      a.rfp = (rnd() >> 3) & 3; a.iff = (rnd() >> 5) & 7; a.sysm = 1; a.intnest = (uint16_t)(rnd() & 3);
      for (int i = 0; i < 4; i++) { a.dmas[i] = rnd() & 0xFFFFFF; a.dmad[i] = rnd() & 0xFFFFFF; a.dmac[i] = (uint16_t)rnd(); a.dmam[i] = (uint8_t)rnd(); }
      a.cycles = rnd() & 0xFFFF;
      if (rep & 1) { /* small pointers so memory operands overlap ROM/stack more often */
        for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) if (rnd() & 1) a.bank[i][j] = 0x200000 + (rnd() & 0xFFFF);
      }
      a.pc = slot;
      t900_cpu b = a;
      ctx[0].n = ctx[1].n = 0;
      /* interpreter */
      cur = &ctx[0];
      for (int steps = 0; steps < 200000; steps++) {
        if (a.pc < slot || a.pc >= slot + 32 || a.halted) break;
        t900_step(&a);
      }
      /* recompiled */
      cur = &ctx[1];
      for (int steps = 0; steps < 200000; steps++) {
        if (b.pc < slot || b.pc >= slot + 32 || b.halted) break;
        rt_block_fn fn = rt_lookup(b.pc);
        if (!fn) { printf("NOBLOCK %06X (%s)\n", b.pc, opn ? opn : ""); bad++; break; }
        b.pc = fn(&b); recomp_blocks++;
      }
      runs++;
      int diff = memcmp(&a, &b, sizeof a) != 0;
      if (!diff) {
        for (int k = 0; k < 2 && !diff; k++) for (int m = 0; m < ctx[k].n; m++) {
          uint32_t ad = ctx[k].w[m].a; cur = &ctx[0]; uint8_t x = bus_r8(ad); cur = &ctx[1]; uint8_t y = bus_r8(ad);
          if (x != y) { diff = 2; break; }
        }
      }
      if (diff) {
        bad++;
        if (bad <= 15) {
          printf("MISMATCH slot %06X %s rep %d (%s)\n", slot, opn ? opn : "", rep, diff == 2 ? "memory" : "cpu state");
          if (diff == 1) {
            if (a.pc != b.pc) printf("  pc %06X vs %06X\n", a.pc, b.pc);
            if (a.f != b.f) printf("  f %02X vs %02X\n", a.f, b.f);
            if (a.cycles != b.cycles) printf("  cycles %llu vs %llu\n", (unsigned long long)a.cycles, (unsigned long long)b.cycles);
            for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) if (a.bank[i][j] != b.bank[i][j]) printf("  bank%d[%d] %08X vs %08X\n", i, j, a.bank[i][j], b.bank[i][j]);
            for (int j = 0; j < 4; j++) if (a.x[j] != b.x[j]) printf("  x[%d] %08X vs %08X\n", j, a.x[j], b.x[j]);
            if (a.rfp != b.rfp || a.iff != b.iff || a.intnest != b.intnest || a.fa != b.fa || a.halted != b.halted) printf("  rfp/iff/intnest/fa/halted differ\n");
          }
        }
      }
    }
  }
  printf("%ld runs, %ld mismatches, %ld recompiled blocks executed\n", runs, bad, recomp_blocks);
  return bad != 0;
}
