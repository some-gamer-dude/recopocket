/* TLCS-900/H interpreter. Reference semantics for the recompiler. */
#include "t900.h"
#include "t900_alu.h"
#include <string.h>

/* ---------------- registers ---------------- */
static uint32_t g_dummy;
void (*t900_undef_hook)(t900_cpu *c, uint32_t pc);
uint8_t *t900_regp(t900_cpu *c, uint8_t code) {
  int grp = (code >> 2) & 3, off = code & 3;
  uint32_t *w;
  if (code < 0x40)            w = &c->bank[code >> 4][grp];
  else if ((code >> 4) == 0xD) w = &c->bank[(c->rfp - 1) & 3][grp];
  else if ((code >> 4) == 0xE) w = &c->bank[c->rfp][grp];
  else if ((code >> 4) == 0xF) w = &c->x[grp];
  else { g_dummy = 0; w = &g_dummy; }
  return (uint8_t *)w + off;
}
uint32_t t900_reg_get(t900_cpu *c, uint8_t code, int size) {
  uint8_t *p = t900_regp(c, code);
  if (size == 1) return *p;
  if (size == 2) return (uint32_t)p[0] | ((uint32_t)p[1] << 8);
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
void t900_reg_set(t900_cpu *c, uint8_t code, int size, uint32_t v) {
  uint8_t *p = t900_regp(c, code);
  p[0] = (uint8_t)v;
  if (size >= 2) p[1] = (uint8_t)(v >> 8);
  if (size == 4) { p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
}
#define XSP(c) ((c)->x[3])

/* ---------------- status register ---------------- */
uint16_t t900_get_sr(const t900_cpu *c) {
  return (uint16_t)((c->f & 0xD7) | ((c->rfp & 3) << 8) | (1u << 11) | ((c->iff & 7) << 12) | ((c->sysm & 1) << 15));
}
void t900_set_sr(t900_cpu *c, uint16_t sr) {
  c->f = sr & 0xD7; c->rfp = (sr >> 8) & 3; c->iff = (sr >> 12) & 7; c->sysm = (sr >> 15) & 1;
}
bool t900_cond(const t900_cpu *c, int cc) { return t9_cond(c->f, cc); }

/* ---------------- memory helpers ---------------- */
static uint32_t mrd(int sz, uint32_t a) { a &= 0xFFFFFF; return sz == 1 ? bus_r8(a) : sz == 2 ? bus_r16(a) : bus_r32(a); }
static void     mwr(int sz, uint32_t a, uint32_t v) {
  a &= 0xFFFFFF;
  if (sz == 1) bus_w8(a, (uint8_t)v); else if (sz == 2) bus_w16(a, (uint16_t)v); else bus_w32(a, v);
}
static void push(t900_cpu *c, int sz, uint32_t v) { XSP(c) -= sz; mwr(sz, XSP(c), v); }
static uint32_t pop(t900_cpu *c, int sz) { uint32_t v = mrd(sz, XSP(c)); XSP(c) += sz; return v; }

/* ---------------- control registers ---------------- */
static uint32_t cr_get(t900_cpu *c, uint8_t code) {
  int n = (code >> 2) & 3;
  if (code == 0x3C) return c->intnest;
  if (code < 0x10) return c->dmas[n];
  if (code < 0x20) return c->dmad[n];
  if (code < 0x30) return (code & 3) == 2 ? c->dmam[n] : c->dmac[n];
  return 0;
}
static void cr_set(t900_cpu *c, uint8_t code, uint32_t v) {
  int n = (code >> 2) & 3;
  if (code == 0x3C) { c->intnest = (uint16_t)v; return; }
  if (code < 0x10) c->dmas[n] = v & 0xFFFFFF;
  else if (code < 0x20) c->dmad[n] = v & 0xFFFFFF;
  else if (code < 0x30) { if ((code & 3) == 2) c->dmam[n] = (uint8_t)v; else c->dmac[n] = (uint16_t)v; }
}

/* ---------------- operand access ---------------- */
static uint32_t calc_ea(t900_cpu *c, const t900_opd *m) {
  switch (m->mmode) {
    case M_ABS:   return (uint32_t)m->val & 0xFFFFFF;
    case M_R:     return t900_reg_get(c, m->mreg, 4);
    case M_R_D:   return t900_reg_get(c, m->mreg, 4) + (uint32_t)m->val;
    case M_R_R8:  return t900_reg_get(c, m->mreg, 4) + (uint32_t)(int32_t)(int8_t)t900_reg_get(c, m->mreg2, 1);
    case M_R_R16: return t900_reg_get(c, m->mreg, 4) + (uint32_t)(int32_t)(int16_t)t900_reg_get(c, m->mreg2, 2);
    case M_PREDEC:  { uint32_t v = t900_reg_get(c, m->mreg, 4) - m->step; t900_reg_set(c, m->mreg, 4, v); return v; }
    case M_POSTINC: { uint32_t v = t900_reg_get(c, m->mreg, 4); t900_reg_set(c, m->mreg, 4, v + m->step); return v; }
    case M_PCREL: return (uint32_t)m->val;
  }
  return 0;
}
static uint32_t rd(t900_cpu *c, const t900_opd *o, uint32_t ea) {
  switch (o->kind) {
    case K_REG: return t900_reg_get(c, o->reg, o->size);
    case K_IMM: return (uint32_t)o->val & t9_mask(o->size);
    case K_MEM: return mrd(o->size, ea);
    case K_CR:  return cr_get(c, o->reg);
  }
  return 0;
}
static void wr(t900_cpu *c, const t900_opd *o, uint32_t ea, uint32_t v) {
  switch (o->kind) {
    case K_REG: t900_reg_set(c, o->reg, o->size, v); break;
    case K_MEM: mwr(o->size, ea, v); break;
    case K_CR:  cr_set(c, o->reg, v); break;
    default: break;
  }
}

/* ---------------- interrupts / traps ---------------- */
static void enter(t900_cpu *c, uint32_t retpc, uint32_t vec) {
  push(c, 4, retpc);
  push(c, 2, t900_get_sr(c));
  c->pc = bus_r32(vec) & 0xFFFFFF;
}
void t900_interrupt(t900_cpu *c, uint32_t vector_addr, int level) {
  c->halted = false;
  enter(c, c->pc, vector_addr);
  c->iff = (uint8_t)((level + 1) > 7 ? 7 : (level + 1));
  c->intnest++;
  c->cycles += 18;
}
void t900_swi_core(t900_cpu *c, int n) { enter(c, c->pc, 0xFFFF00u + 4u * (uint32_t)n); }   /* frame + vector, no state count */
void t900_swi(t900_cpu *c, int n) { t900_swi_core(c, n); c->cycles += 19; }

void t900_reset(t900_cpu *c) {
  memset(c, 0, sizeof *c);
  c->sysm = 1; c->iff = 7; c->rfp = 0;
  XSP(c) = 0x100;
  c->pc = bus_r32(0xFFFF00) & 0xFFFFFF;
}

/* ---------------- execute ---------------- */
static int bitnum(t900_cpu *c, const t900_opd *a, int sz) {
  int n = a->kind == K_IMM ? a->val : (int)(t900_reg_get(c, a->reg, 1) & 15);
  return n & (t9_bits(sz) - 1);
}

void t900_exec(t900_cpu *c, const t900_insn *i) {
  int sz = i->size;
  uint32_t next = (i->pc + i->len) & 0xFFFFFF;
  uint32_t ea_a = 0, ea_b = 0, va, vb, r;
  uint8_t *f = &c->f;
  c->pc = next;
  c->cycles += i->cycles;

  if (i->a.kind == K_MEM) ea_a = calc_ea(c, &i->a);
  if (i->b.kind == K_MEM) ea_b = calc_ea(c, &i->b);

  switch ((t900_op)i->op) {
    case OP_NOP: case OP_NORMAL: case OP_MAX: break;
    case OP_HALT: c->halted = true; t900_on_halt(c); break;
    case OP_EI: c->iff = (uint8_t)i->a.val; break;
    case OP_PUSH_SR: push(c, 2, t900_get_sr(c)); break;
    case OP_POP_SR:  t900_set_sr(c, (uint16_t)pop(c, 2)); break;
    case OP_RETI: {
      uint16_t sr = (uint16_t)pop(c, 2);
      uint32_t pc = pop(c, 4) & 0xFFFFFF;
      t900_set_sr(c, sr); c->pc = pc;
      if (c->intnest) c->intnest--;
      break;
    }
    case OP_LD:  va = rd(c, &i->b, ea_b); wr(c, &i->a, ea_a, va); break;
    case OP_LDX: va = rd(c, &i->b, ea_b); wr(c, &i->a, ea_a, va); break;
    case OP_LDA: wr(c, &i->a, 0, i->b.mmode == M_PCREL ? (uint32_t)i->b.val : ea_b); break;
    case OP_EX:  va = rd(c, &i->a, ea_a); vb = rd(c, &i->b, ea_b); wr(c, &i->a, ea_a, vb); wr(c, &i->b, ea_b, va); break;
    case OP_EX_FF: { uint8_t t = c->f; c->f = c->fa; c->fa = t; break; }
    case OP_MIRR: {
      uint32_t v = rd(c, &i->a, 0), m = 0;
      for (int k = 0; k < 16; k++) if (v & (1u << k)) m |= 1u << (15 - k);
      wr(c, &i->a, 0, m); break;
    }
    case OP_PUSH: if (i->a.kind == K_NONE) break; va = rd(c, &i->a, ea_a); push(c, i->a.kind == K_MEM || i->a.kind == K_REG || i->a.kind == K_IMM ? sz : sz, va); break;
    case OP_POP:  va = pop(c, sz); wr(c, &i->a, ea_a, va); break;
    case OP_PUSH_A: push(c, 1, t900_reg_get(c, 0xE0, 1)); break;
    case OP_POP_A:  t900_reg_set(c, 0xE0, 1, pop(c, 1)); break;
    case OP_PUSH_F: push(c, 1, c->f); break;
    case OP_POP_F:  c->f = (uint8_t)pop(c, 1) & 0xD7; break;

    case OP_ADD: case OP_ADC: case OP_SUB: case OP_SBC: case OP_CP:
    case OP_AND: case OP_OR: case OP_XOR: {
      va = rd(c, &i->a, ea_a); vb = rd(c, &i->b, ea_b);
      int cy = (c->f & FL_C) ? 1 : 0;
      switch (i->op) {
        case OP_ADD: r = t9_add(f, sz, va, vb, 0); break;
        case OP_ADC: r = t9_add(f, sz, va, vb, cy); break;
        case OP_SUB: case OP_CP: r = t9_sub(f, sz, va, vb, 0); break;
        case OP_SBC: r = t9_sub(f, sz, va, vb, cy); break;
        case OP_AND: r = t9_and(f, sz, va, vb); break;
        case OP_OR:  r = t9_or(f, sz, va, vb); break;
        default:     r = t9_xor(f, sz, va, vb); break;
      }
      if (i->op != OP_CP) wr(c, &i->a, ea_a, r);
      break;
    }
    case OP_INC: case OP_DEC: {
      va = rd(c, &i->a, ea_a);
      int nf = (i->a.kind == K_REG && sz != 1);          /* word/long register form: flags unchanged */
      if (nf) r = (i->op == OP_INC ? va + (uint32_t)i->b.val : va - (uint32_t)i->b.val) & t9_mask(sz);
      else    r = i->op == OP_INC ? t9_inc(f, sz, va, (uint32_t)i->b.val) : t9_dec(f, sz, va, (uint32_t)i->b.val);
      wr(c, &i->a, ea_a, r); break;
    }
    case OP_NEG: va = rd(c, &i->a, ea_a); wr(c, &i->a, ea_a, t9_neg(f, sz, va)); break;
    case OP_CPL: va = rd(c, &i->a, ea_a); wr(c, &i->a, ea_a, ~va & t9_mask(sz)); c->f |= FL_H | FL_N; break;
    case OP_EXTZ: va = rd(c, &i->a, 0); wr(c, &i->a, 0, va & (sz == 2 ? 0xFF : 0xFFFF)); break;
    case OP_EXTS: va = rd(c, &i->a, 0); wr(c, &i->a, 0, sz == 2 ? (uint32_t)(int32_t)(int8_t)va & 0xFFFF : (uint32_t)(int32_t)(int16_t)va); break;
    case OP_PAA:  va = rd(c, &i->a, 0); if (va & 1) wr(c, &i->a, 0, va + 1); break;
    case OP_DAA:  va = rd(c, &i->a, 0); wr(c, &i->a, 0, t9_daa(f, (uint8_t)va)); break;

    case OP_MUL: case OP_MULS: {
      int dsz = i->a.size;
      va = rd(c, &i->a, 0) & t9_mask(sz);          /* low half of destination */
      vb = rd(c, &i->b, ea_b);
      if (i->op == OP_MUL) r = va * vb;
      else r = (uint32_t)((int32_t)t9_sext(va, sz) * (int32_t)t9_sext(vb, sz));
      wr(c, &(t900_opd){ .kind = K_REG, .size = (uint8_t)dsz, .reg = i->a.reg }, 0, r);
      break;
    }
    case OP_DIV: case OP_DIVS: {
      int dsz = i->a.size;
      uint32_t dv = rd(c, &i->a, 0); vb = rd(c, &i->b, ea_b);
      uint32_t q = 0, rem = 0; int ov = 0;
      if ((vb & t9_mask(sz)) == 0) ov = 1;
      else if (i->op == OP_DIV) {
        uint32_t d = dv & t9_mask(dsz), s = vb & t9_mask(sz);
        q = d / s; rem = d % s; if (q > t9_mask(sz)) ov = 1;
      } else {
        int64_t d = t9_sext(dv, dsz), s = t9_sext(vb, sz);
        int64_t qq = d / s; rem = (uint32_t)(d % s);
        q = (uint32_t)qq;
        if (qq > (int64_t)(t9_msb(sz) - 1) || qq < -(int64_t)t9_msb(sz)) ov = 1;
      }
      if (ov) c->f |= FL_V; else c->f &= ~FL_V;
      if ((vb & t9_mask(sz)) != 0) {
        uint32_t out = (q & t9_mask(sz)) | ((rem & t9_mask(sz)) << t9_bits(sz));
        wr(c, &(t900_opd){ .kind = K_REG, .size = (uint8_t)dsz, .reg = i->a.reg }, 0, out);
      }
      break;
    }
    case OP_MULA: {
      t900_opd d = { .kind = K_REG, .size = 4, .reg = i->a.reg };
      int32_t m1 = (int16_t)mrd(2, t900_reg_get(c, 0xE8, 4)), m2 = (int16_t)mrd(2, t900_reg_get(c, 0xEC, 4));
      uint8_t sf;
      uint32_t res = t9_add(&sf, 4, rd(c, &d, 0), (uint32_t)(m1 * m2), 0);
      wr(c, &d, 0, res);
      c->f = (uint8_t)((c->f & ~(FL_S | FL_Z | FL_V)) | (sf & (FL_S | FL_Z | FL_V)));
      t900_reg_set(c, 0xEC, 4, t900_reg_get(c, 0xEC, 4) - 2);
      break;
    }
    case OP_MINC1: case OP_MINC2: case OP_MINC4: case OP_MDEC1: case OP_MDEC2: case OP_MDEC4: {
      /* encoded immediate = num - step; num is a power of two */
      uint32_t v = rd(c, &i->a, 0), imm = (uint32_t)i->b.val & 0xFFFF;
      int st = (i->op == OP_MINC1 || i->op == OP_MDEC1) ? 1 : (i->op == OP_MINC2 || i->op == OP_MDEC2) ? 2 : 4;
      uint32_t mask = imm + (uint32_t)st - 1;
      if (i->op <= OP_MINC4) { if ((v & mask) == imm) v -= imm; else v += (uint32_t)st; }
      else                   { if ((v & mask) == 0)   v += imm; else v -= (uint32_t)st; }
      wr(c, &i->a, 0, v & 0xFFFF); break;
    }
    case OP_RCF: c->f &= ~(FL_C | FL_N | FL_H); break;
    case OP_SCF: c->f = (uint8_t)((c->f & ~(FL_N | FL_H)) | FL_C); break;
    case OP_CCF: c->f = (uint8_t)((c->f & ~FL_N) ^ FL_C); break;
    case OP_ZCF: c->f = (uint8_t)((c->f & ~(FL_N | FL_C)) | ((c->f & FL_Z) ? 0 : FL_C)); break;

    case OP_BIT: case OP_RES: case OP_SET: case OP_CHG: case OP_TSET:
    case OP_ANDCF: case OP_ORCF: case OP_XORCF: case OP_LDCF: case OP_STCF: {
      int bsz = (i->b.kind == K_MEM) ? 1 : i->b.size;
      if (i->op == OP_STCF && i->a.kind == K_REG && bsz == 1 && (t900_reg_get(c, i->a.reg, 1) & 8)) break;
      int n = bitnum(c, &i->a, bsz);
      va = rd(c, &i->b, ea_b);
      uint32_t bit = (va >> n) & 1;
      switch (i->op) {
        case OP_BIT:  c->f = (uint8_t)((c->f & ~(FL_Z | FL_N)) | FL_H | (bit ? 0 : FL_Z)); break;
        case OP_TSET: c->f = (uint8_t)((c->f & ~(FL_Z | FL_N)) | FL_H | (bit ? 0 : FL_Z)); wr(c, &i->b, ea_b, va | (1u << n)); break;
        case OP_RES:  wr(c, &i->b, ea_b, va & ~(1u << n)); break;
        case OP_SET:  wr(c, &i->b, ea_b, va | (1u << n)); break;
        case OP_CHG:  wr(c, &i->b, ea_b, va ^ (1u << n)); break;
        case OP_ANDCF: if (!bit) c->f &= ~FL_C; break;
        case OP_ORCF:  if (bit) c->f |= FL_C; break;
        case OP_XORCF: if (bit) c->f ^= FL_C; break;
        case OP_LDCF:  c->f = (uint8_t)((c->f & ~FL_C) | (bit ? FL_C : 0)); break;
        default:       wr(c, &i->b, ea_b, (va & ~(1u << n)) | ((uint32_t)(c->f & FL_C) << n)); break;
      }
      break;
    }
    case OP_BS1F: case OP_BS1B: {
      va = rd(c, &i->b, 0) & t9_mask(sz);
      if (!va) { c->f |= FL_V; break; }
      int n = 0;
      if (i->op == OP_BS1F) { while (!((va >> n) & 1)) n++; } else { n = t9_bits(sz) - 1; while (!((va >> n) & 1)) n--; }
      t900_reg_set(c, 0xE0, 1, (uint32_t)n); c->f &= ~FL_V; break;
    }
    case OP_RLC: case OP_RRC: case OP_RL: case OP_RR: case OP_SLA: case OP_SRA: case OP_SLL: case OP_SRL: {
      int kind = i->op - OP_RLC, cnt;
      if (i->a.kind == K_MEM) cnt = 1;
      else { cnt = (int)(rd(c, &i->b, 0) & 15); if (cnt == 0) cnt = 16; }
      va = rd(c, &i->a, ea_a);
      wr(c, &i->a, ea_a, t9_shift(f, sz, kind, va, cnt));
      if (i->a.kind == K_REG) c->cycles += (uint64_t)(cnt / 4);
      break;
    }
    case OP_RLD: case OP_RRD: {
      uint32_t m = mrd(1, ea_b), a = t900_reg_get(c, 0xE0, 1), na, nm;
      if (i->op == OP_RLD) { nm = ((m << 4) | (a & 0xF)) & 0xFF; na = (a & 0xF0) | (m >> 4); }
      else                 { na = (a & 0xF0) | (m & 0xF); nm = (((a & 0xF) << 4) | (m >> 4)) & 0xFF; }
      mwr(1, ea_b, nm); t900_reg_set(c, 0xE0, 1, na);
      c->f = (uint8_t)((c->f & FL_C) | t9_sz(na, 1) | (t9_parity_even(na, 1) ? FL_V : 0));
      break;
    }

    case OP_JP:   if (i->a.kind == K_IMM) c->pc = (uint32_t)i->a.val & 0xFFFFFF;
                  else if (t900_cond(c, i->cc)) { c->pc = ea_a & 0xFFFFFF; c->cycles += 3; }
                  break;
    case OP_JR: case OP_JRL: if (t900_cond(c, i->cc)) { c->pc = (uint32_t)i->a.val & 0xFFFFFF; c->cycles += 3; } break;
    case OP_CALL: case OP_CALR:
      if (i->a.kind == K_IMM) { push(c, 4, next); c->pc = (uint32_t)i->a.val & 0xFFFFFF; }
      else if (t900_cond(c, i->cc)) { push(c, 4, next); c->pc = ea_a & 0xFFFFFF; c->cycles += 8; }
      break;
    case OP_DJNZ:
      va = (rd(c, &i->a, 0) - 1) & t9_mask(sz); wr(c, &i->a, 0, va);
      if (va) { c->pc = (next + (uint32_t)(int32_t)i->b.val) & 0xFFFFFF; c->cycles += 2; }
      break;
    case OP_RET:  if (i->len == 1) c->pc = pop(c, 4) & 0xFFFFFF;
                  else if (t900_cond(c, i->cc)) { c->pc = pop(c, 4) & 0xFFFFFF; c->cycles += 8; }
                  break;
    case OP_RETD: c->pc = pop(c, 4) & 0xFFFFFF; XSP(c) += (uint32_t)(int32_t)i->a.val; break;
    case OP_SWI:  t900_swi_core(c, i->a.val); break;
    case OP_LINK: push(c, 4, rd(c, &i->a, 0)); wr(c, &i->a, 0, XSP(c)); XSP(c) += (uint32_t)(int32_t)i->b.val; break;
    case OP_UNLK: XSP(c) = rd(c, &i->a, 0); wr(c, &i->a, 0, pop(c, 4)); break;
    case OP_LDC:  wr(c, &i->a, 0, rd(c, &i->b, 0)); break;
    case OP_LDF:  c->rfp = (uint8_t)(i->a.val & 3); break;
    case OP_INCF: c->rfp = (c->rfp + 1) & 3; break;
    case OP_DECF: c->rfp = (c->rfp - 1) & 3; break;
    case OP_SCC:  wr(c, &i->a, 0, t900_cond(c, i->cc) ? 1 : 0); break;

    case OP_LDI: case OP_LDD: case OP_LDIR: case OP_LDDR: {
      uint32_t d = t900_reg_get(c, i->a.mreg, 4), s = t900_reg_get(c, i->b.mreg, 4);
      int inc = (i->op == OP_LDI || i->op == OP_LDIR);
      mwr(sz, d, mrd(sz, s));
      t900_reg_set(c, i->a.mreg, 4, inc ? d + sz : d - sz);
      t900_reg_set(c, i->b.mreg, 4, inc ? s + sz : s - sz);
      uint32_t bc = (t900_reg_get(c, 0xE4, 2) - 1) & 0xFFFF;
      t900_reg_set(c, 0xE4, 2, bc);
      c->f = (uint8_t)((c->f & ~(FL_H | FL_N | FL_V)) | (bc ? FL_V : 0));
      if ((i->op == OP_LDIR || i->op == OP_LDDR) && bc) c->pc = i->pc;   /* repeat */
      else if (i->op == OP_LDIR || i->op == OP_LDDR) c->cycles += 1;
      break;
    }
    case OP_CPI: case OP_CPD: case OP_CPIR: case OP_CPDR: {
      uint32_t p = t900_reg_get(c, i->b.mreg, 4);
      uint8_t sf;
      t9_sub(&sf, sz, t900_reg_get(c, 0xE0, sz), mrd(sz, p), 0);
      int inc = (i->op == OP_CPI || i->op == OP_CPIR);
      t900_reg_set(c, i->b.mreg, 4, inc ? p + sz : p - sz);
      uint32_t bc = (t900_reg_get(c, 0xE4, 2) - 1) & 0xFFFF;
      t900_reg_set(c, 0xE4, 2, bc);
      c->f = (uint8_t)((sf & (FL_S | FL_Z | FL_H)) | FL_N | (bc ? FL_V : 0) | (c->f & FL_C));
      if ((i->op == OP_CPIR || i->op == OP_CPDR) && bc && !(sf & FL_Z)) c->pc = i->pc;
      else if (i->op == OP_CPIR || i->op == OP_CPDR) c->cycles += 1;
      break;
    }
    default: break;   /* OP_UNDEF handled by caller */
  }
}

int t900_step(t900_cpu *c) {
  if (c->halted) { c->cycles += 4; return 4; }
  t900_insn in;
  uint64_t before = c->cycles;
  c->irq_inhibit = false;
  if (!t900_decode(c->pc, &in)) {
    /* illegal instruction: INTUNDEF shares the SWI 2 vector */
    uint32_t bad = c->pc;
    if (t900_undef_hook) t900_undef_hook(c, bad);
    c->pc = (bad + in.len) & 0xFFFFFF;
    t900_swi(c, 2);
    return (int)(c->cycles - before);
  }
  t900_exec(c, &in);
  return (int)(c->cycles - before);
}
