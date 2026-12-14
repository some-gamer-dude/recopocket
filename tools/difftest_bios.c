/* BIOS lockstep: interpreter and recompiled blocks run on separate flat-memory copies; CPU state and memory digest compared at every block boundary. */
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern const rt_block bios_blocks[]; extern const size_t bios_nblocks;

static uint8_t m[2][1 << 24]; static int cur; static uint32_t ras[2];
uint8_t bus_fetch8(uint32_t a) { return m[cur][a & 0xFFFFFF]; }
uint8_t bus_r8(uint32_t a) {
  a &= 0xFFFFFF;
  if (a == 0x8009) return (uint8_t)(ras[cur]++ >> 2) % 200;
  if (a == 0x8010) { ras[cur] += 4; return (ras[cur] >> 2) % 200 >= 152 ? 0x40 : 0; }
  return m[cur][a];
}
uint16_t bus_r16(uint32_t a) { return (uint16_t)(bus_r8(a) | bus_r8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { return bus_r16(a) | (uint32_t)bus_r16(a + 2) << 16; }
void bus_w8(uint32_t a, uint8_t v) { a &= 0xFFFFFF; if (a >= 0xFF0000) return; m[cur][a] = v; }
void bus_w16(uint32_t a, uint16_t v) { bus_w8(a, (uint8_t)v); bus_w8(a + 1, v >> 8); }
void bus_w32(uint32_t a, uint32_t v) { bus_w16(a, (uint16_t)v); bus_w16(a + 2, v >> 16); }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

int main(int argc, char **argv) {
  FILE *f = fopen(argv[1], "rb"); if (!f) return 2; uint8_t *b = malloc(65536); size_t n = fread(b, 1, 65536, f); fclose(f);
  memcpy(m[0] + 0xFF0000, b, n); memcpy(m[1] + 0xFF0000, b, n);
  rt_register(bios_blocks, bios_nblocks);
  t900_cpu a, r; cur = 0; t900_reset(&a); cur = 1; t900_reset(&r);
  uint64_t steps = 0, blocks = 0, interp_only = 0;
  for (;;) {
    t900_insn in; cur = 1; if (!t900_decode(r.pc, &in)) { printf("undefined at %06X\n", r.pc); return 1; }
    if (in.op == OP_HALT) { printf("HALT at %06X\n", r.pc); break; }
    uint32_t startpc = r.pc; uint8_t pre[sizeof(t900_cpu)]; memcpy(pre, &r, sizeof r);
    rt_block_fn fn = rt_lookup(r.pc);
    uint64_t target;
    if (fn) { r.pc = fn(&r); blocks++; target = r.pc; } else { t900_step(&r); interp_only++; target = r.pc; }
    /* interpreter: step until it reaches the pc the recompiled block returned */
    cur = 0;
    { int g = 0; do { t900_step(&a); steps++; } while (a.pc != r.pc && ++g < 4096); }
    (void)target;
    if (memcmp(&a, &r, sizeof a) || memcmp(m[0], m[1], 0x10000)) {
      printf("block %06X; ", startpc); { t900_cpu *p = (t900_cpu*)pre; printf("pre f=%02X cycles=%llu\n", p->f, (unsigned long long)p->cycles); }
      printf("DIVERGE after %llu blocks: pc %06X vs %06X cycles %llu vs %llu\n", (unsigned long long)blocks, a.pc, r.pc, (unsigned long long)a.cycles, (unsigned long long)r.cycles);
      for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) if (a.bank[i][j] != r.bank[i][j]) printf(" bank%d[%d] %08X %08X\n", i, j, a.bank[i][j], r.bank[i][j]);
      for (int j = 0; j < 4; j++) if (a.x[j] != r.x[j]) printf(" x%d %08X %08X\n", j, a.x[j], r.x[j]);
      printf(" f %02X %02X\n", a.f, r.f);
      return 1;
    }
    if (r.halted) { printf("HALT state reached at %06X\n", r.pc); break; }
    if (blocks + interp_only > 5000000) { printf("limit\n"); break; }
  }
  printf("lockstep ok: %llu blocks, %llu interpreter steps (fallback), %llu reference instructions, cycles=%llu pc=%06X\n", (unsigned long long)blocks, (unsigned long long)interp_only, (unsigned long long)steps, (unsigned long long)r.cycles, r.pc);
  return 0;
}
