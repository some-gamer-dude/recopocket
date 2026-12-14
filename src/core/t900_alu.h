/* Shared TLCS-900/H arithmetic/logic/shift primitives with exact flag semantics.
 * Used by both the interpreter and recompiled output so the two cannot diverge. */
#ifndef T900_ALU_H
#define T900_ALU_H
#include <stdint.h>

#ifndef FL_C
#define FL_C 0x01
#define FL_N 0x02
#define FL_V 0x04
#define FL_H 0x10
#define FL_Z 0x40
#define FL_S 0x80
#endif

static inline uint32_t t9_mask(int sz) { return sz == 1 ? 0xFFu : sz == 2 ? 0xFFFFu : 0xFFFFFFFFu; }
static inline uint32_t t9_msb (int sz) { return sz == 1 ? 0x80u : sz == 2 ? 0x8000u : 0x80000000u; }
static inline int      t9_bits(int sz) { return sz * 8; }
static inline int      t9_parity_even(uint32_t v, int sz) {
  v &= t9_mask(sz); return !(__builtin_popcount(v) & 1);
}
static inline int32_t  t9_sext(uint32_t v, int sz) {
  return sz == 1 ? (int8_t)v : sz == 2 ? (int16_t)v : (int32_t)v;
}

/* S Z flags from result */
static inline uint8_t t9_sz(uint32_t r, int sz) {
  return (uint8_t)(((r & t9_msb(sz)) ? FL_S : 0) | (((r & t9_mask(sz)) == 0) ? FL_Z : 0));
}

static inline uint32_t t9_add(uint8_t *f, int sz, uint32_t a, uint32_t b, uint32_t cin) {
  uint32_t m = t9_mask(sz);
  uint64_t t = (uint64_t)(a & m) + (b & m) + cin;
  uint32_t r = (uint32_t)t & m;
  uint8_t fl = t9_sz(r, sz);
  if (((a & 0xF) + (b & 0xF) + cin) > 0xF) fl |= FL_H;
  if (((a ^ r) & (b ^ r) & t9_msb(sz))) fl |= FL_V;
  if (t > m) fl |= FL_C;
  *f = fl;
  return r;
}
static inline uint32_t t9_sub(uint8_t *f, int sz, uint32_t a, uint32_t b, uint32_t cin) {
  uint32_t m = t9_mask(sz);
  a &= m; b &= m;
  uint32_t r = (a - b - cin) & m;
  uint8_t fl = t9_sz(r, sz) | FL_N;
  if ((a & 0xF) < (b & 0xF) + cin) fl |= FL_H;
  if (((a ^ b) & (a ^ r) & t9_msb(sz))) fl |= FL_V;
  if ((uint64_t)a < (uint64_t)b + cin) fl |= FL_C;
  *f = fl;
  return r;
}
/* INC/DEC: carry preserved; 32-bit forms leave all flags untouched */
static inline uint32_t t9_inc(uint8_t *f, int sz, uint32_t a, uint32_t n) {
  if (sz == 4) return a + n;
  uint8_t c = *f & FL_C, t;
  uint32_t r = t9_add(&t, sz, a, n, 0);
  *f = (uint8_t)((t & ~FL_C) | c);
  return r;
}
static inline uint32_t t9_dec(uint8_t *f, int sz, uint32_t a, uint32_t n) {
  if (sz == 4) return a - n;
  uint8_t c = *f & FL_C, t;
  uint32_t r = t9_sub(&t, sz, a, n, 0);
  *f = (uint8_t)((t & ~FL_C) | c);
  return r;
}
static inline uint32_t t9_and(uint8_t *f, int sz, uint32_t a, uint32_t b) {
  uint32_t r = (a & b) & t9_mask(sz);
  *f = (uint8_t)(t9_sz(r, sz) | FL_H | (t9_parity_even(r, sz) ? FL_V : 0));
  return r;
}
static inline uint32_t t9_or(uint8_t *f, int sz, uint32_t a, uint32_t b) {
  uint32_t r = (a | b) & t9_mask(sz);
  *f = (uint8_t)(t9_sz(r, sz) | (t9_parity_even(r, sz) ? FL_V : 0));
  return r;
}
static inline uint32_t t9_xor(uint8_t *f, int sz, uint32_t a, uint32_t b) {
  uint32_t r = (a ^ b) & t9_mask(sz);
  *f = (uint8_t)(t9_sz(r, sz) | (t9_parity_even(r, sz) ? FL_V : 0));
  return r;
}
static inline uint32_t t9_neg(uint8_t *f, int sz, uint32_t a) { return t9_sub(f, sz, 0, a, 0); }

/* shifts / rotates; cnt >= 1. kind: 0 RLC 1 RRC 2 RL 3 RR 4 SLA 5 SRA 6 SLL 7 SRL */
static inline uint32_t t9_shift(uint8_t *f, int sz, int kind, uint32_t v, int cnt) {
  uint32_t m = t9_mask(sz), ms = t9_msb(sz);
  int cy = (*f & FL_C) ? 1 : 0;
  v &= m;
  for (int k = 0; k < cnt; k++) {
    int out;
    switch (kind) {
      case 0: out = (v & ms) != 0; v = ((v << 1) | out) & m; cy = out; break;
      case 1: out = v & 1; v = (v >> 1) | (out ? ms : 0); cy = out; break;
      case 2: out = (v & ms) != 0; v = ((v << 1) | cy) & m; cy = out; break;
      case 3: out = v & 1; v = (v >> 1) | (cy ? ms : 0); cy = out; break;
      case 4: case 6: cy = (v & ms) != 0; v = (v << 1) & m; break;
      case 5: cy = v & 1; v = (v >> 1) | (v & ms); break;
      default: cy = v & 1; v >>= 1; break;
    }
  }
  *f = (uint8_t)(t9_sz(v, sz) | (t9_parity_even(v, sz) ? FL_V : 0) | (cy ? FL_C : 0));
  return v;
}

/* DAA (Z80-style decimal adjust on byte) */
static inline uint8_t t9_daa(uint8_t *f, uint8_t a) {
  uint8_t fl = *f, adj = 0, c = (fl & FL_C) != 0;
  int lo = a & 0xF;
  if (fl & FL_N) {
    if ((fl & FL_H) || lo > 9) adj |= 0x06;
    if (c || a > 0x99) { adj |= 0x60; c = 1; }
    uint8_t r = (uint8_t)(a - adj);
    uint8_t nf = (uint8_t)(t9_sz(r, 1) | FL_N | (t9_parity_even(r, 1) ? FL_V : 0) | (c ? FL_C : 0) |
                           (((a & 0xF) < (adj & 0xF)) ? FL_H : 0));
    *f = nf; return r;
  } else {
    if ((fl & FL_H) || lo > 9) adj |= 0x06;
    if (c || a > 0x99) { adj |= 0x60; c = 1; }
    uint8_t r = (uint8_t)(a + adj);
    uint8_t nf = (uint8_t)(t9_sz(r, 1) | (t9_parity_even(r, 1) ? FL_V : 0) | (c ? FL_C : 0) |
                           ((((a & 0xF) + (adj & 0xF)) > 0xF) ? FL_H : 0));
    *f = nf; return r;
  }
}

/* condition evaluation on F */
static inline int t9_cond(uint8_t f, int cc) {
  int s = !!(f & FL_S), z = !!(f & FL_Z), v = !!(f & FL_V), c = !!(f & FL_C);
  switch (cc & 15) {
    case 0: return 0;
    case 1: return s ^ v;
    case 2: return z | (s ^ v);
    case 3: return c | z;
    case 4: return v;
    case 5: return s;
    case 6: return z;
    case 7: return c;
    case 8: return 1;
    case 9: return !(s ^ v);
    case 10: return !(z | (s ^ v));
    case 11: return !(c | z);
    case 12: return !v;
    case 13: return !s;
    case 14: return !z;
    default: return !c;
  }
}
#endif
