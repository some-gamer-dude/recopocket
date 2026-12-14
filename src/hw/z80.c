/* Z80 core: documented instruction set, documented T-state counts, flag bits 3 and 5 modelled. */
#include "z80.h"
#include <string.h>

#define RA r[7]
#define RB r[0]
#define RC r[1]
#define RD r[2]
#define RE r[3]
#define RH r[4]
#define RL r[5]

static inline uint8_t par(uint8_t v) { return __builtin_parity(v) ? 0 : Z80_P; }
static inline uint8_t rd8(uint16_t a) { return z80_bus_r8(a); }
static inline uint16_t rd16(uint16_t a) { return rd8(a) | (uint16_t)rd8((uint16_t)(a + 1)) << 8; }
static inline void wr16(uint16_t a, uint16_t v) { z80_bus_w8(a, (uint8_t)v); z80_bus_w8((uint16_t)(a + 1), (uint8_t)(v >> 8)); }
static inline uint8_t fetch(z80_cpu *c) { return rd8(c->pc++); }
static inline uint16_t fetch16(z80_cpu *c) { uint16_t v = rd16(c->pc); c->pc += 2; return v; }
static inline void push(z80_cpu *c, uint16_t v) { c->sp -= 2; wr16(c->sp, v); }
static inline uint16_t pop(z80_cpu *c) { uint16_t v = rd16(c->sp); c->sp += 2; return v; }

static inline uint16_t pair(z80_cpu *c, int p, int ixm) {
  switch (p) {
    case 0: return Z80_BC(c);
    case 1: return Z80_DE(c);
    case 2: return ixm == 1 ? c->ix : ixm == 2 ? c->iy : Z80_HL(c);
    default: return c->sp;
  }
}
static inline void set_pair(z80_cpu *c, int p, int ixm, uint16_t v) {
  switch (p) {
    case 0: c->RB = v >> 8; c->RC = (uint8_t)v; break;
    case 1: c->RD = v >> 8; c->RE = (uint8_t)v; break;
    case 2: if (ixm == 1) c->ix = v; else if (ixm == 2) c->iy = v; else { c->RH = v >> 8; c->RL = (uint8_t)v; } break;
    default: c->sp = v; break;
  }
}
static inline uint16_t pair_af(z80_cpu *c, int p, int ixm) { return p == 3 ? Z80_AF(c) : pair(c, p, ixm); }
static inline void set_pair_af(z80_cpu *c, int p, int ixm, uint16_t v) {
  if (p == 3) { c->RA = v >> 8; c->f = (uint8_t)v; } else set_pair(c, p, ixm, v);
}

/* 8-bit register access with IXH/IXL substitution (never for the (HL) slot) */
static inline uint8_t get_r(z80_cpu *c, int i, int ixm) {
  if (ixm && i == 4) return (uint8_t)((ixm == 1 ? c->ix : c->iy) >> 8);
  if (ixm && i == 5) return (uint8_t)(ixm == 1 ? c->ix : c->iy);
  return c->r[i];
}
static inline void set_r(z80_cpu *c, int i, int ixm, uint8_t v) {
  if (ixm && (i == 4 || i == 5)) {
    uint16_t *p = ixm == 1 ? &c->ix : &c->iy;
    *p = i == 4 ? (uint16_t)((*p & 0x00FF) | v << 8) : (uint16_t)((*p & 0xFF00) | v);
  } else c->r[i] = v;
}

/* ---- ALU ---- */
static uint8_t alu_add(z80_cpu *c, uint8_t a, uint8_t v, int cy) {
  unsigned r = a + v + cy;
  c->f = (r & 0xA8) | ((r & 0xFF) == 0 ? Z80_Z : 0) | (((a ^ v ^ r) & 0x10) ? Z80_H : 0) | ((~(a ^ v) & (a ^ r) & 0x80) ? Z80_P : 0) | ((r >> 8) & 1);
  return (uint8_t)r;
}
static uint8_t alu_sub(z80_cpu *c, uint8_t a, uint8_t v, int cy) {
  unsigned r = a - v - cy;
  c->f = (r & 0xA8) | ((r & 0xFF) == 0 ? Z80_Z : 0) | (((a ^ v ^ r) & 0x10) ? Z80_H : 0) | (((a ^ v) & (a ^ r) & 0x80) ? Z80_P : 0) | Z80_N | ((r >> 8) & 1);
  return (uint8_t)r;
}
static void alu(z80_cpu *c, int op, uint8_t v) {
  uint8_t a = c->RA;
  switch (op) {
    case 0: c->RA = alu_add(c, a, v, 0); break;
    case 1: c->RA = alu_add(c, a, v, c->f & Z80_C); break;
    case 2: c->RA = alu_sub(c, a, v, 0); break;
    case 3: c->RA = alu_sub(c, a, v, c->f & Z80_C); break;
    case 4: a &= v; c->RA = a; c->f = (a & 0xA8) | (a ? 0 : Z80_Z) | Z80_H | par(a); break;
    case 5: a ^= v; c->RA = a; c->f = (a & 0xA8) | (a ? 0 : Z80_Z) | par(a); break;
    case 6: a |= v; c->RA = a; c->f = (a & 0xA8) | (a ? 0 : Z80_Z) | par(a); break;
    default: alu_sub(c, a, v, 0); c->f = (uint8_t)((c->f & ~0x28) | (v & 0x28)); break;
  }
}
static uint8_t inc8(z80_cpu *c, uint8_t v) {
  uint8_t r = v + 1;
  c->f = (c->f & Z80_C) | (r & 0xA8) | (r ? 0 : Z80_Z) | ((v & 0xF) == 0xF ? Z80_H : 0) | (v == 0x7F ? Z80_P : 0);
  return r;
}
static uint8_t dec8(z80_cpu *c, uint8_t v) {
  uint8_t r = v - 1;
  c->f = (c->f & Z80_C) | (r & 0xA8) | (r ? 0 : Z80_Z) | ((v & 0xF) == 0 ? Z80_H : 0) | (v == 0x80 ? Z80_P : 0) | Z80_N;
  return r;
}
static uint16_t add16(z80_cpu *c, uint16_t a, uint16_t b) {
  unsigned r = a + b;
  c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | ((r >> 8) & 0x28) | (((a ^ b ^ r) & 0x1000) ? Z80_H : 0) | ((r >> 16) & 1);
  return (uint16_t)r;
}
static uint16_t adc16(z80_cpu *c, uint16_t a, uint16_t b) {
  unsigned cy = c->f & Z80_C, r = a + b + cy;
  c->f = ((r >> 8) & 0xA8) | ((r & 0xFFFF) ? 0 : Z80_Z) | (((a ^ b ^ r) & 0x1000) ? Z80_H : 0) | ((~(a ^ b) & (a ^ r) & 0x8000) ? Z80_P : 0) | ((r >> 16) & 1);
  return (uint16_t)r;
}
static uint16_t sbc16(z80_cpu *c, uint16_t a, uint16_t b) {
  unsigned cy = c->f & Z80_C, r = a - b - cy;
  c->f = ((r >> 8) & 0xA8) | ((r & 0xFFFF) ? 0 : Z80_Z) | (((a ^ b ^ r) & 0x1000) ? Z80_H : 0) | (((a ^ b) & (a ^ r) & 0x8000) ? Z80_P : 0) | Z80_N | ((r >> 16) & 1);
  return (uint16_t)r;
}
static void daa(z80_cpu *c) {
  uint8_t a = c->RA, corr = 0, cf = c->f & Z80_C, h;
  if ((c->f & Z80_H) || (a & 0xF) > 9) corr |= 6;
  if (cf || a > 0x99) { corr |= 0x60; cf = 1; }
  if (c->f & Z80_N) { h = ((c->f & Z80_H) && (a & 0xF) < 6) ? Z80_H : 0; a -= corr; }
  else { h = (a & 0xF) > 9 ? Z80_H : 0; a += corr; }
  c->RA = a;
  c->f = (a & 0xA8) | (a ? 0 : Z80_Z) | par(a) | (c->f & Z80_N) | h | cf;
}
static int cond(z80_cpu *c, int cc) {
  switch (cc) {
    case 0: return !(c->f & Z80_Z);
    case 1: return c->f & Z80_Z;
    case 2: return !(c->f & Z80_C);
    case 3: return c->f & Z80_C;
    case 4: return !(c->f & Z80_P);
    case 5: return c->f & Z80_P;
    case 6: return !(c->f & Z80_S);
    default: return c->f & Z80_S;
  }
}

/* CB rotate/shift group */
static uint8_t cb_rot(z80_cpu *c, int y, uint8_t v) {
  uint8_t r, co;
  switch (y) {
    case 0: co = v >> 7; r = (uint8_t)(v << 1 | co); break;
    case 1: co = v & 1; r = (uint8_t)(v >> 1 | co << 7); break;
    case 2: co = v >> 7; r = (uint8_t)(v << 1 | (c->f & Z80_C)); break;
    case 3: co = v & 1; r = (uint8_t)(v >> 1 | (c->f & Z80_C) << 7); break;
    case 4: co = v >> 7; r = (uint8_t)(v << 1); break;
    case 5: co = v & 1; r = (uint8_t)(v >> 1 | (v & 0x80)); break;
    case 6: co = v >> 7; r = (uint8_t)(v << 1 | 1); break;
    default: co = v & 1; r = (uint8_t)(v >> 1); break;
  }
  c->f = (r & 0xA8) | (r ? 0 : Z80_Z) | par(r) | co;
  return r;
}

static int exec_cb(z80_cpu *c, int ixm) {
  uint16_t ea = 0; uint8_t op, v, r;
  if (ixm) { int8_t d = (int8_t)fetch(c); ea = (uint16_t)((ixm == 1 ? c->ix : c->iy) + d); op = fetch(c); }
  else { op = fetch(c); c->rr = (c->rr & 0x80) | ((c->rr + 1) & 0x7F); }
  int x = op >> 6, y = (op >> 3) & 7, z = op & 7;
  int mem = ixm || z == 6;
  if (mem && !ixm) ea = Z80_HL(c);
  v = mem ? rd8(ea) : c->r[z];
  if (x == 1) {
    uint8_t m = v & (1 << y), yx = mem ? (uint8_t)((ea >> 8) & 0x28) : (uint8_t)(v & 0x28);
    c->f = (c->f & Z80_C) | Z80_H | (m ? 0 : Z80_Z | Z80_P) | (m & 0x80) | yx;
    return ixm ? 16 : z == 6 ? 12 : 8;      /* ixm: excludes the 4-state DD/FD prefix added by the caller */
  }
  if (x == 0) r = cb_rot(c, y, v);
  else if (x == 2) r = (uint8_t)(v & ~(1 << y));
  else r = (uint8_t)(v | (1 << y));
  if (mem) z80_bus_w8(ea, r);
  if (!mem || (ixm && z != 6)) c->r[z] = r;
  return ixm ? 19 : z == 6 ? 15 : 8;
}

static int exec_ed(z80_cpu *c) {
  uint8_t op = fetch(c);
  c->rr = (c->rr & 0x80) | ((c->rr + 1) & 0x7F);
  int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1;
  if (x == 1) {
    switch (z) {
      case 0: {
        uint8_t v = z80_bus_in(Z80_BC(c));
        c->f = (c->f & Z80_C) | (v & 0xA8) | (v ? 0 : Z80_Z) | par(v);
        if (y != 6) c->r[y] = v;
        return 12;
      }
      case 1: z80_bus_out(Z80_BC(c), y == 6 ? 0 : c->r[y]); return 12;
      case 2: {
        uint16_t hl = Z80_HL(c), rp = pair(c, p, 0);
        set_pair(c, 2, 0, (y & 1) ? adc16(c, hl, rp) : sbc16(c, hl, rp));
        return 15;
      }
      case 3: {
        uint16_t nn = fetch16(c);
        if (y & 1) set_pair(c, p, 0, rd16(nn)); else wr16(nn, pair(c, p, 0));
        return 20;
      }
      case 4: { uint8_t a = c->RA; c->RA = alu_sub(c, 0, a, 0); return 8; }
      case 5: c->pc = pop(c); c->iff1 = c->iff2; return 14;
      case 6: c->im = (uint8_t)((y & 3) == 2 ? 1 : (y & 3) == 3 ? 2 : 0); return 8;
      default:
        switch (y) {
          case 0: c->i = c->RA; return 9;
          case 1: c->rr = c->RA; return 9;
          case 2: case 3: {
            uint8_t v = y == 2 ? c->i : c->rr;
            c->RA = v;
            c->f = (c->f & Z80_C) | (v & 0xA8) | (v ? 0 : Z80_Z) | (c->iff2 ? Z80_P : 0);
            return 9;
          }
          case 4: { /* RRD */
            uint8_t m = rd8(Z80_HL(c)), a = c->RA;
            z80_bus_w8(Z80_HL(c), (uint8_t)((a << 4) | (m >> 4)));
            c->RA = (a & 0xF0) | (m & 0xF);
            c->f = (c->f & Z80_C) | (c->RA & 0xA8) | (c->RA ? 0 : Z80_Z) | par(c->RA);
            return 18;
          }
          case 5: { /* RLD */
            uint8_t m = rd8(Z80_HL(c)), a = c->RA;
            z80_bus_w8(Z80_HL(c), (uint8_t)((m << 4) | (a & 0xF)));
            c->RA = (a & 0xF0) | (m >> 4);
            c->f = (c->f & Z80_C) | (c->RA & 0xA8) | (c->RA ? 0 : Z80_Z) | par(c->RA);
            return 18;
          }
          default: return 8;
        }
    }
  }
  if (x == 2 && z < 4 && y >= 4) {
    int dec = y & 1, rep = y >= 6;
    uint16_t hl = Z80_HL(c), de = Z80_DE(c), bc = Z80_BC(c);
    int step = dec ? -1 : 1, again = 0;
    switch (z) {
      case 0: {
        uint8_t v = rd8(hl); z80_bus_w8(de, v);
        set_pair(c, 2, 0, (uint16_t)(hl + step)); set_pair(c, 1, 0, (uint16_t)(de + step)); bc--; set_pair(c, 0, 0, bc);
        uint8_t n = (uint8_t)(v + c->RA);
        c->f = (c->f & (Z80_S | Z80_Z | Z80_C)) | ((n & 2) ? Z80_Y : 0) | (n & 8) | (bc ? Z80_P : 0);
        again = bc != 0;
        break;
      }
      case 1: {
        uint8_t v = rd8(hl), r = (uint8_t)(c->RA - v), h = ((c->RA ^ v ^ r) & 0x10) ? Z80_H : 0;
        set_pair(c, 2, 0, (uint16_t)(hl + step)); bc--; set_pair(c, 0, 0, bc);
        uint8_t n = (uint8_t)(r - (h ? 1 : 0));
        c->f = (c->f & Z80_C) | (r & Z80_S) | (r ? 0 : Z80_Z) | h | Z80_N | ((n & 2) ? Z80_Y : 0) | (n & 8) | (bc ? Z80_P : 0);
        again = bc != 0 && r != 0;
        break;
      }
      case 2: {
        uint8_t v = z80_bus_in(bc); z80_bus_w8(hl, v);
        set_pair(c, 2, 0, (uint16_t)(hl + step)); c->RB--;
        c->f = (c->f & Z80_C) | (c->RB & 0xA8) | (c->RB ? 0 : Z80_Z) | Z80_N;
        again = c->RB != 0;
        break;
      }
      default: {
        uint8_t v = rd8(hl); c->RB--;
        z80_bus_out(Z80_BC(c), v);
        set_pair(c, 2, 0, (uint16_t)(hl + step));
        c->f = (c->f & Z80_C) | (c->RB & 0xA8) | (c->RB ? 0 : Z80_Z) | Z80_N;
        again = c->RB != 0;
        break;
      }
    }
    if (rep && again) { c->pc -= 2; return 21; }
    return 16;
  }
  return 8; /* undefined ED: two-byte NOP */
}

/* Executes one (possibly prefixed) instruction. ixm: 0 none, 1 IX, 2 IY. */
static int exec_main(z80_cpu *c, int ixm) {
  uint8_t op = fetch(c);
  c->rr = (c->rr & 0x80) | ((c->rr + 1) & 0x7F);
  int x = op >> 6, y = (op >> 3) & 7, z = op & 7, p = y >> 1, q = y & 1;
  uint16_t ea = 0, hlv;
  int pre = ixm ? 4 : 0;

  /* operand address for (HL)/(IX+d) forms */
  int uses_mem = 0;
  if (x == 0 && ((z == 4 || z == 5 || z == 6) && y == 6)) uses_mem = 1;
  if (x == 1 && (y == 6) != (z == 6)) uses_mem = 1;
  if (x == 2 && z == 6) uses_mem = 1;
  if (uses_mem) {
    if (ixm) { int8_t d = (int8_t)fetch(c); ea = (uint16_t)((ixm == 1 ? c->ix : c->iy) + d); }
    else ea = Z80_HL(c);
  }
  hlv = pair(c, 2, ixm);

  switch (x) {
    case 0:
      switch (z) {
        case 0:
          if (y == 0) return 4 + pre;
          if (y == 1) { uint8_t t = c->RA; c->RA = c->r2[7]; c->r2[7] = t; t = c->f; c->f = c->f2; c->f2 = t; return 4 + pre; }
          if (y == 2) { int8_t d = (int8_t)fetch(c); if (--c->RB) { c->pc += d; return 13 + pre; } return 8 + pre; }
          if (y == 3) { int8_t d = (int8_t)fetch(c); c->pc += d; return 12 + pre; }
          { int8_t d = (int8_t)fetch(c); if (cond(c, y - 4)) { c->pc += d; return 12 + pre; } return 7 + pre; }
        case 1:
          if (!q) { set_pair(c, p, ixm, fetch16(c)); return 10 + pre; }
          set_pair(c, 2, ixm, add16(c, hlv, pair(c, p, ixm))); return 11 + pre;
        case 2: {
          if (!q) {
            if (p == 0) z80_bus_w8(Z80_BC(c), c->RA);
            else if (p == 1) z80_bus_w8(Z80_DE(c), c->RA);
            else if (p == 2) wr16(fetch16(c), hlv);
            else z80_bus_w8(fetch16(c), c->RA);
            return (p == 2 ? 16 : p == 3 ? 13 : 7) + pre;
          }
          if (p == 0) c->RA = rd8(Z80_BC(c));
          else if (p == 1) c->RA = rd8(Z80_DE(c));
          else if (p == 2) set_pair(c, 2, ixm, rd16(fetch16(c)));
          else c->RA = rd8(fetch16(c));
          return (p == 2 ? 16 : p == 3 ? 13 : 7) + pre;
        }
        case 3:
          set_pair(c, p, ixm, (uint16_t)(pair(c, p, ixm) + (q ? -1 : 1))); return 6 + pre;
        case 4:
          if (y == 6) { z80_bus_w8(ea, inc8(c, rd8(ea))); return ixm ? 23 : 11; }
          set_r(c, y, ixm, inc8(c, get_r(c, y, ixm))); return 4 + pre;
        case 5:
          if (y == 6) { z80_bus_w8(ea, dec8(c, rd8(ea))); return ixm ? 23 : 11; }
          set_r(c, y, ixm, dec8(c, get_r(c, y, ixm))); return 4 + pre;
        case 6:
          if (y == 6) { uint8_t n = fetch(c); z80_bus_w8(ea, n); return ixm ? 19 : 10; }
          set_r(c, y, ixm, fetch(c)); return 7 + pre;
        default:
          switch (y) {
            case 0: { uint8_t a = c->RA, co = a >> 7; c->RA = (uint8_t)(a << 1 | co); c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | (c->RA & 0x28) | co; break; }
            case 1: { uint8_t a = c->RA, co = a & 1; c->RA = (uint8_t)(a >> 1 | co << 7); c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | (c->RA & 0x28) | co; break; }
            case 2: { uint8_t a = c->RA, co = a >> 7; c->RA = (uint8_t)(a << 1 | (c->f & Z80_C)); c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | (c->RA & 0x28) | co; break; }
            case 3: { uint8_t a = c->RA, co = a & 1; c->RA = (uint8_t)(a >> 1 | (c->f & Z80_C) << 7); c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | (c->RA & 0x28) | co; break; }
            case 4: daa(c); break;
            case 5: c->RA = (uint8_t)~c->RA; c->f = (c->f & (Z80_S | Z80_Z | Z80_P | Z80_C)) | Z80_H | Z80_N | (c->RA & 0x28); break;
            case 6: c->f = (c->f & (Z80_S | Z80_Z | Z80_P)) | Z80_C | (c->RA & 0x28); break;
            default: c->f = (uint8_t)((c->f & (Z80_S | Z80_Z | Z80_P)) | ((c->f & Z80_C) ? Z80_H : 0) | (c->RA & 0x28) | ((c->f & Z80_C) ? 0 : Z80_C)); break;
          }
          return 4 + pre;
      }
    case 1:
      if (y == 6 && z == 6) { c->halted = 1; return 4 + pre; }
      if (y == 6) { z80_bus_w8(ea, c->r[z]); return ixm ? 19 : 7; }
      if (z == 6) { c->r[y] = rd8(ea); return ixm ? 19 : 7; }
      set_r(c, y, ixm, get_r(c, z, ixm)); return 4 + pre;
    case 2:
      if (z == 6) { alu(c, y, rd8(ea)); return ixm ? 19 : 7; }
      alu(c, y, get_r(c, z, ixm)); return 4 + pre;
    default:
      switch (z) {
        case 0:
          if (cond(c, y)) { c->pc = pop(c); return 11 + pre; }
          return 5 + pre;
        case 1:
          if (!q) { set_pair_af(c, p, ixm, pop(c)); return 10 + pre; }
          if (p == 0) { c->pc = pop(c); return 10 + pre; }
          if (p == 1) {
            for (int i = 0; i < 6; i++) { uint8_t t = c->r[i]; c->r[i] = c->r2[i]; c->r2[i] = t; }
            return 4 + pre;
          }
          if (p == 2) { c->pc = hlv; return 4 + pre; }
          c->sp = hlv; return 6 + pre;
        case 2: { uint16_t nn = fetch16(c); if (cond(c, y)) c->pc = nn; return 10 + pre; }
        case 3:
          switch (y) {
            case 0: c->pc = fetch16(c); return 10 + pre;
            case 1:
              return exec_cb(c, ixm) + pre;
            case 2: z80_bus_out((uint16_t)(c->RA << 8 | fetch(c)), c->RA); return 11 + pre;
            case 3: c->RA = z80_bus_in((uint16_t)(c->RA << 8 | fetch(c))); return 11 + pre;
            case 4: { uint16_t t = rd16(c->sp); wr16(c->sp, hlv); set_pair(c, 2, ixm, t); return 19 + pre; }
            case 5: { uint8_t t = c->RD; c->RD = c->RH; c->RH = t; t = c->RE; c->RE = c->RL; c->RL = t; return 4 + pre; }
            case 6: c->iff1 = c->iff2 = 0; return 4 + pre;
            default: c->ei_pending = 1; return 4 + pre;
          }
        case 4: { uint16_t nn = fetch16(c); if (cond(c, y)) { push(c, c->pc); c->pc = nn; return 17 + pre; } return 10 + pre; }
        case 5:
          if (!q) { push(c, pair_af(c, p, ixm)); return 11 + pre; }
          if (p == 0) { uint16_t nn = fetch16(c); push(c, c->pc); c->pc = nn; return 17 + pre; }
          if (p == 1) return exec_main(c, 1);
          if (p == 2) return exec_ed(c);
          return exec_main(c, 2);
        case 6: alu(c, y, fetch(c)); return 7 + pre;
        default: push(c, c->pc); c->pc = (uint16_t)(y * 8); return 11 + pre;
      }
  }
}

void z80_reset(z80_cpu *c) {
  memset(c, 0, sizeof *c);
  c->sp = 0xFFFF; c->f = 0xFF; c->RA = 0xFF;
}

int z80_step(z80_cpu *c) {
  int t;
  uint8_t delay = c->ei_pending;
  c->ei_pending = 0;
  if (c->nmi) {
    c->nmi = 0; c->halted = 0; c->iff2 = c->iff1; c->iff1 = 0;
    push(c, c->pc); c->pc = 0x66; t = 11;
  } else if (c->irq && c->iff1 && !delay) {
    c->halted = 0; c->iff1 = c->iff2 = 0; c->irq = 0;      /* interrupt latch cleared on acceptance */
    push(c, c->pc);
    if (c->im == 2) { c->pc = rd16((uint16_t)(c->i << 8 | 0xFF)); t = 19; }
    else { c->pc = 0x38; t = 13; }
  } else if (c->halted) {
    t = 4;
  } else {
    t = exec_main(c, 0);
    if (delay) c->iff1 = c->iff2 = 1;
  }
  c->cycles += (uint64_t)t;
  return t;
}
