/* Flat-memory BIOS execution harness (no hardware model): runs reset code, reports PC behaviour. */
#include "../src/core/t900.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t mem[1 << 24];
static uint32_t ras; static uint32_t hist[1<<24];
uint8_t  bus_fetch8(uint32_t a) { return mem[a & 0xFFFFFF]; }
uint8_t  bus_r8 (uint32_t a) {
  a &= 0xFFFFFF;
  if (a == 0x8009) return (uint8_t)(ras++ >> 2) % 200;            /* raster counter */
  if (a == 0x8010) { ras += 4; return (ras >> 2) % 200 >= 152 ? 0x40 : 0; }     /* vblank flag */
  return mem[a];
}
uint16_t bus_r16(uint32_t a) { return (uint16_t)(bus_r8(a) | bus_r8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { return bus_r16(a) | (uint32_t)bus_r16(a + 2) << 16; }
void bus_w8 (uint32_t a, uint8_t v)  { a &= 0xFFFFFF; if (a >= 0xFF0000 || (a >= 0x200000 && a < 0x400000)) return; mem[a] = v; }
void bus_w16(uint32_t a, uint16_t v) { bus_w8(a, (uint8_t)v); bus_w8(a + 1, v >> 8); }
void bus_w32(uint32_t a, uint32_t v) { bus_w16(a, (uint16_t)v); bus_w16(a + 2, v >> 16); }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); } fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }

int main(int argc, char **argv) {
  size_t n; uint8_t *b = load(argv[1], &n); memcpy(mem + 0xFF0000, b, n > 65536 ? 65536 : n);
  if (argc > 2) { b = load(argv[2], &n); memcpy(mem + 0x200000, b, n > 0x200000 ? 0x200000 : n); }
  uint64_t limit = argc > 3 ? strtoull(argv[3], 0, 10) : 1000000;
  t900_cpu c; t900_reset(&c);
  uint32_t last = 0; uint64_t same = 0; int undef = 0;
  for (uint64_t k = 0; k < limit; k++) {
    uint32_t pc = c.pc;
    t900_insn in;
    if (!t900_decode(pc, &in)) { printf("UNDEF at %06X after %llu insns: %02X %02X %02X %02X\n", pc, (unsigned long long)k, mem[pc], mem[pc+1], mem[pc+2], mem[pc+3]); undef = 1; break; }
    if (in.op == OP_HALT) { printf("HALT at %06X after %llu insns\n", pc, (unsigned long long)k); break; }
    hist[pc]++;
    t900_step(&c);
    if (c.pc == last && c.pc == pc) { if (++same > 1000) { printf("self-loop at %06X after %llu insns\n", pc, (unsigned long long)k); break; } } else same = 0;
    last = pc;
    if (c.pc >= 0x200000 && c.pc < 0x400000 && pc >= 0xFF0000) { printf("BIOS -> cart entry %06X after %llu insns, cycles=%llu\n", c.pc, (unsigned long long)k, (unsigned long long)c.cycles); break; }
  }
  { for (int r = 0; r < 24; r++) { uint32_t best = 0, bc = 0; for (uint32_t a = 0; a < (1u<<24); a++) if (hist[a] > bc) { bc = hist[a]; best = a; } if (!bc) break; t900_insn in; char t[96]; t900_decode(best, &in); t900_disasm(&in, t, sizeof t); printf("%06X %9u  %s\n", best, bc, t); hist[best] = 0; } }
  printf("end pc=%06X XSP=%08X cycles=%llu undef=%d\n", c.pc, c.x[3], (unsigned long long)c.cycles, undef);
  return undef;
}
