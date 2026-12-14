/* Runtime interface for recompiled TLCS-900/H blocks. */
#ifndef T900_RT_H
#define T900_RT_H
#include "t900.h"
#include "t900_alu.h"

/* A block executes a straight run of instructions and returns the address of the next one to execute. */
typedef uint32_t (*rt_block_fn)(t900_cpu *c);
typedef struct { uint32_t addr; uint32_t ninsn; rt_block_fn fn; } rt_block;

/* ---- register file access by full register code (little-endian host, as the interpreter) ---- */
extern uint32_t rt_dummy;
static inline uint8_t *rt_rp(t900_cpu *c, unsigned code) {
  unsigned grp = (code >> 2) & 3, off = code & 3;
  uint32_t *w;
  if (code < 0x40)             w = &c->bank[code >> 4][grp];
  else if ((code >> 4) == 0xD) w = &c->bank[(c->rfp - 1u) & 3u][grp];
  else if ((code >> 4) == 0xE) w = &c->bank[c->rfp][grp];
  else if ((code >> 4) == 0xF) w = &c->x[grp];
  else { rt_dummy = 0; w = &rt_dummy; }
  return (uint8_t *)w + off;
}
static inline uint32_t rt_rg(t900_cpu *c, unsigned code, int sz) {
  const uint8_t *p = rt_rp(c, code);
  if (sz == 1) return p[0];
  if (sz == 2) return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void rt_rs(t900_cpu *c, unsigned code, int sz, uint32_t v) {
  uint8_t *p = rt_rp(c, code);
  p[0] = (uint8_t)v;
  if (sz >= 2) p[1] = (uint8_t)(v >> 8);
  if (sz == 4) { p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
}

/* ---- memory (24-bit address space) ---- */
static inline uint32_t rt_mr(int sz, uint32_t a) {
  a &= 0xFFFFFFu;
  return sz == 1 ? bus_r8(a) : sz == 2 ? bus_r16(a) : bus_r32(a);
}
static inline void rt_mw(int sz, uint32_t a, uint32_t v) {
  a &= 0xFFFFFFu;
  if (sz == 1) bus_w8(a, (uint8_t)v); else if (sz == 2) bus_w16(a, (uint16_t)v); else bus_w32(a, v);
}
static inline void rt_push(t900_cpu *c, int sz, uint32_t v) { c->x[3] -= (uint32_t)sz; rt_mw(sz, c->x[3], v); }
static inline uint32_t rt_pop(t900_cpu *c, int sz) { uint32_t v = rt_mr(sz, c->x[3]); c->x[3] += (uint32_t)sz; return v; }

/* ---- dispatcher ---- */
void        rt_register(const rt_block *tab, size_t n);   /* add generated blocks */
void        rt_clear(void);
rt_block_fn rt_lookup(uint32_t pc);
extern void (*rt_poll)(t900_cpu *c);                      /* called between blocks; may be NULL */
extern uint64_t rt_stat_blocks, rt_stat_interp;
void        rt_run(t900_cpu *c, uint64_t until_cycles);   /* run recompiled blocks, interpreter for everything else */

#endif
