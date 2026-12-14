/* TLCS-900/H instruction decoder. Produces t900_insn from a byte stream (bus_fetch8). */
#include "t900.h"
#include <string.h>

const char *const t900_op_name[OP__COUNT] = {
#define X(n) #n,
  T900_OPS(X)
#undef X
};

typedef struct { uint32_t p; bool bad; } fx;
static uint8_t  f8 (fx *x) { return bus_fetch8(x->p++); }
static uint16_t f16(fx *x) { uint16_t a = f8(x); a |= (uint16_t)f8(x) << 8; return a; }
static uint32_t f24(fx *x) { uint32_t a = f16(x); a |= (uint32_t)f8(x) << 16; return a; }
static uint32_t f32(fx *x) { uint32_t a = f16(x); a |= (uint32_t)f16(x) << 16; return a; }

/* byte-register index (W A B C D E H L) -> full register code (current bank) */
static const uint8_t r8code[8] = { 0xE1, 0xE0, 0xE5, 0xE4, 0xE9, 0xE8, 0xED, 0xEC };
static uint8_t rcode(int size, int idx) {
  return size == 1 ? r8code[idx & 7] : (uint8_t)(0xE0 + 4 * (idx & 7));
}

static t900_opd o_reg(int size, uint8_t code) {
  t900_opd o; memset(&o, 0, sizeof o); o.kind = K_REG; o.size = (uint8_t)size; o.reg = code; return o;
}
static t900_opd o_imm(int size, int32_t v) {
  t900_opd o; memset(&o, 0, sizeof o); o.kind = K_IMM; o.size = (uint8_t)size; o.val = v; return o;
}
static t900_opd o_mem(int size) {
  t900_opd o; memset(&o, 0, sizeof o); o.kind = K_MEM; o.size = (uint8_t)size; return o;
}
static t900_opd o_cr(int size, uint8_t code) {
  t900_opd o; memset(&o, 0, sizeof o); o.kind = K_CR; o.size = (uint8_t)size; o.reg = code; return o;
}

static int32_t imm_read(fx *x, int size) {
  if (size == 1) return (int32_t)f8(x);
  if (size == 2) return (int32_t)f16(x);
  return (int32_t)f32(x);
}

/* Decode memory operand selected by prefix byte p. kind: 0 src-class, 1 dst-class. */
static bool dec_mem(fx *x, uint8_t p, t900_opd *m) {
  memset(m, 0, sizeof *m); m->kind = K_MEM;
  uint8_t lo = p & 0x0F;
  if (p >= 0x80 && p < 0xC0) {                 /* 80-BF: (r32) / (r32+d8) */
    m->mreg = (uint8_t)(0xE0 + 4 * (p & 7));
    if (p & 8) { m->mmode = M_R_D; m->val = (int8_t)f8(x); m->aux = 1; } else m->mmode = M_R;
    return true;
  }
  switch (lo) {
    case 0: m->mmode = M_ABS; m->val = f8(x);  m->aux = 1; return true;
    case 1: m->mmode = M_ABS; m->val = f16(x); m->aux = 2; return true;
    case 2: m->mmode = M_ABS; m->val = (int32_t)f24(x); m->aux = 3; return true;
    case 3: {
      uint8_t c = f8(x);
      switch (c & 3) {
        case 0: m->mmode = M_R; m->mreg = c; m->aux = 1; return true;
        case 1: m->mmode = M_R_D; m->mreg = c & 0xFC; m->val = (int16_t)f16(x); m->aux = 3; return true;
        case 3:
          if (c == 0x03) { m->mmode = M_R_R8;  m->mreg = f8(x); m->mreg2 = f8(x); m->aux = 3; return true; }
          if (c == 0x07) { m->mmode = M_R_R16; m->mreg = f8(x); m->mreg2 = f8(x); m->aux = 3; return true; }
          if (c == 0x13) { m->mmode = M_PCREL; m->val = (int16_t)f16(x); m->aux = 0; return true; }
          return false;
        default: return false;
      }
    }
    case 4: case 5: {
      uint8_t c = f8(x);
      if ((c & 3) == 3) return false;
      m->mmode = (lo == 4) ? M_PREDEC : M_POSTINC;
      m->mreg = c & 0xFC; m->step = (uint8_t)(1u << (c & 3)); m->aux = 1;
      return true;
    }
    default: return false;
  }
}

static const uint8_t alu_ops[8] = { OP_ADD, OP_ADC, OP_SUB, OP_SBC, OP_AND, OP_XOR, OP_OR, OP_CP };
static const uint8_t sh_ops[8]  = { OP_RLC, OP_RRC, OP_RL, OP_RR, OP_SLA, OP_SRA, OP_SLL, OP_SRL };

static int est_cycles(const t900_insn *i);

/* source-memory class: prefix p, operation size sz */
static bool dec_srcmem(fx *x, t900_insn *i, uint8_t p, int sz) {
  t900_opd m;
  if (!dec_mem(x, p, &m)) return false;
  m.size = (uint8_t)sz;
  uint8_t op = f8(x);
  i->size = (uint8_t)sz;
  int R = op & 7;
  if (op >= 0x80) {
    int row = (op >> 4) & 7;           /* 0:ADD 1:ADC 2:SUB 3:SBC 4:AND 5:XOR 6:OR 7:CP */
    i->op = alu_ops[row];
    if (op & 8) { i->a = m; i->b = o_reg(sz, rcode(sz, R)); }
    else        { i->a = o_reg(sz, rcode(sz, R)); i->b = m; }
    return true;
  }
  switch (op & 0xF8) {
    case 0x00:
      if (op == 0x04) { if (sz == 4) return false; i->op = OP_PUSH; i->a = m; return true; }
      if (op == 0x06) { if (sz != 1) return false; i->op = OP_RLD; i->a = o_reg(1, 0xE0); i->b = m; return true; }
      if (op == 0x07) { if (sz != 1) return false; i->op = OP_RRD; i->a = o_reg(1, 0xE0); i->b = m; return true; }
      return false;
    case 0x10:
      if (m.mmode != M_R || sz == 4) return false;
      {
        int ri = (m.mreg - 0xE0) >> 2;
        if (op < 0x14) {
          static const uint8_t lo[4] = { OP_LDI, OP_LDIR, OP_LDD, OP_LDDR };
          if (ri != 3 && ri != 5) return false;
          i->op = lo[op & 3];
          i->a = m; i->b = m;           /* pointer pair implied by register index */
          i->a.mreg = (ri == 3) ? 0xE8 : 0xF0;   /* dest XDE / XIX */
          i->b.mreg = (ri == 3) ? 0xEC : 0xF4;   /* src  XHL / XIY */
          i->a.mmode = i->b.mmode = M_R;
          i->c = o_imm(sz, 0);
          return true;
        } else if (op < 0x18) {
          static const uint8_t cp[4] = { OP_CPI, OP_CPIR, OP_CPD, OP_CPDR };
          i->op = cp[op & 3];
          i->a = o_reg(sz, 0xE0);                 /* A or WA */
          i->b = m;
          return true;
        }
      }
      return false;
    case 0x18:
      if (op == 0x19 && sz != 4) {          /* LD (nn),(mem) */
        t900_opd d = o_mem(sz); d.mmode = M_ABS; d.val = f16(x);
        i->op = OP_LD; i->a = d; i->b = m; return true;
      }
      return false;
    case 0x20: i->op = OP_LD; i->a = o_reg(sz, rcode(sz, R)); i->b = m; return true;
    case 0x30: if (sz == 4) return false; i->op = OP_EX; i->a = m; i->b = o_reg(sz, rcode(sz, R)); return true;
    case 0x38:
      if (sz == 4) return false;
      i->op = alu_ops[R]; i->a = m; i->b = o_imm(sz, imm_read(x, sz)); return true;
    case 0x40: case 0x48: case 0x50: case 0x58: {
      static const uint8_t md[4] = { OP_MUL, OP_MULS, OP_DIV, OP_DIVS };
      if (sz == 4) return false;
      i->op = md[(op >> 3) & 3];
      if (sz == 1) { if (!(R & 1)) return false; i->a = o_reg(2, rcode(2, R >> 1)); }
      else i->a = o_reg(4, rcode(4, R));
      i->b = m; return true;
    }
    case 0x60: if (sz == 4) return false; i->op = OP_INC; i->a = m; i->b = o_imm(1, R ? R : 8); return true;
    case 0x68: if (sz == 4) return false; i->op = OP_DEC; i->a = m; i->b = o_imm(1, R ? R : 8); return true;
    case 0x78: if (sz == 4) return false; i->op = sh_ops[R]; i->a = m; i->b = o_imm(1, 1); return true;
    default: return false;
  }
}

/* destination-memory class: prefix p */
static bool dec_dstmem(fx *x, t900_insn *i, uint8_t p) {
  t900_opd m;
  if (!dec_mem(x, p, &m)) return false;
  uint8_t op = f8(x);
  int R = op & 7;
  switch (op & 0xF8) {
    case 0x00:
      if (op == 0x00) { i->op = OP_LD; i->size = 1; m.size = 1; i->a = m; i->b = o_imm(1, f8(x)); return true; }
      if (op == 0x02) { i->op = OP_LD; i->size = 2; m.size = 2; i->a = m; i->b = o_imm(2, f16(x)); return true; }
      if (op == 0x04) { i->op = OP_POP; i->size = 1; m.size = 1; i->a = m; return true; }
      if (op == 0x06) { i->op = OP_POP; i->size = 2; m.size = 2; i->a = m; return true; }
      return false;
    case 0x10:
      if (op == 0x14 || op == 0x16) {
        int sz = (op == 0x14) ? 1 : 2;
        t900_opd s = o_mem(sz); s.mmode = M_ABS; s.val = f16(x);
        m.size = (uint8_t)sz; i->op = OP_LD; i->size = (uint8_t)sz; i->a = m; i->b = s; return true;
      }
      return false;
    case 0x20: i->op = OP_LDA; i->size = 2; i->a = o_reg(2, rcode(2, R)); m.size = 0; i->b = m; return true;
    case 0x28:
      if (R > 4) return false;
      { static const uint8_t cf[5] = { OP_ANDCF, OP_ORCF, OP_XORCF, OP_LDCF, OP_STCF };
        i->op = cf[R]; i->size = 1; m.size = 1; i->a = o_reg(1, 0xE0); i->b = m; return true; }
    case 0x30: i->op = OP_LDA; i->size = 4; i->a = o_reg(4, rcode(4, R)); m.size = 0; i->b = m; return true;
    case 0x40: i->op = OP_LD; i->size = 1; m.size = 1; i->a = m; i->b = o_reg(1, rcode(1, R)); return true;
    case 0x50: i->op = OP_LD; i->size = 2; m.size = 2; i->a = m; i->b = o_reg(2, rcode(2, R)); return true;
    case 0x60: i->op = OP_LD; i->size = 4; m.size = 4; i->a = m; i->b = o_reg(4, rcode(4, R)); return true;
    case 0x80: case 0x88: case 0x90: case 0x98: case 0xA0: case 0xA8: case 0xB0: case 0xB8: case 0xC0: case 0xC8: {
      static const uint8_t bo[10] = { OP_ANDCF, OP_ORCF, OP_XORCF, OP_LDCF, OP_STCF, OP_TSET, OP_RES, OP_SET, OP_CHG, OP_BIT };
      i->op = bo[(op - 0x80) >> 3]; i->size = 1; m.size = 1; i->a = o_imm(1, R); i->b = m; return true;
    }
    case 0xD0: case 0xD8: i->op = OP_JP;   i->cc = op & 15; i->a = m; m.size = 0; i->a = m; return true;
    case 0xE0: case 0xE8: i->op = OP_CALL; i->cc = op & 15; m.size = 0; i->a = m; return true;
    case 0xF0: case 0xF8: if (p != 0xB0) return false; i->op = OP_RET; i->cc = op & 15; return true;
    default: return false;
  }
}

/* register class: register operand r (size sz), then sub-opcode */
static bool dec_reg(fx *x, t900_insn *i, int sz, uint8_t rc) {
  uint8_t op = f8(x);
  int R = op & 7;
  i->size = (uint8_t)sz;
  t900_opd r = o_reg(sz, rc);
  if (op >= 0x80) {
    int hi = op & 0xF8;
    switch (hi) {
      case 0x80: i->op = OP_ADD; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0x88: i->op = OP_LD;  i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0x90: i->op = OP_ADC; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0x98: i->op = OP_LD;  i->a = r; i->b = o_reg(sz, rcode(sz, R)); return true;
      case 0xA0: i->op = OP_SUB; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xA8: i->op = OP_LD;  i->a = r; i->b = o_imm(sz, R); i->b.aux = 1; return true;
      case 0xB0: i->op = OP_SBC; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xB8: if (sz == 4) return false; i->op = OP_EX;  i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xC0: i->op = OP_AND; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xC8: i->op = alu_ops[R]; i->a = r; i->b = o_imm(sz, imm_read(x, sz)); return true;
      case 0xD0: i->op = OP_XOR; i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xD8: if (sz == 4) return false; i->op = OP_CP;  i->a = r; i->b = o_imm(sz, R); i->b.aux = 1; return true;
      case 0xE0: i->op = OP_OR;  i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xE8: i->op = sh_ops[R]; i->a = r; i->b = o_imm(1, f8(x) & 15); return true;
      case 0xF0: i->op = OP_CP;  i->a = o_reg(sz, rcode(sz, R)); i->b = r; return true;
      case 0xF8: i->op = sh_ops[R]; i->a = r; i->b = o_reg(1, 0xE0); return true;
    }
    return false;
  }
  switch (op) {
    case 0x03: i->op = OP_LD; i->a = r; i->b = o_imm(sz, imm_read(x, sz)); return true;
    case 0x04: i->op = OP_PUSH; i->a = r; return true;
    case 0x05: i->op = OP_POP;  i->a = r; return true;
    case 0x06: if (sz == 4) return false; i->op = OP_CPL;  i->a = r; return true;
    case 0x07: if (sz == 4) return false; i->op = OP_NEG;  i->a = r; return true;
    case 0x08: case 0x09: case 0x0A: case 0x0B: {
      static const uint8_t md[4] = { OP_MUL, OP_MULS, OP_DIV, OP_DIVS };
      if (sz == 4) return false;
      i->op = md[op & 3];
      i->a = r;                                    /* low half source/dest base */
      i->a.size = (uint8_t)(sz * 2);               /* destination width */
      if (rc & 3) return false;                    /* rr must be a 16/32-bit register (byte: R=1,3,5,7 -> WA,BC,DE,HL; ext. code names rr) */
      i->b = o_imm(sz, imm_read(x, sz)); return true;
    }
    case 0x0C: if (sz != 4) return false; i->op = OP_LINK; i->a = r; i->b = o_imm(2, (int16_t)f16(x)); return true;
    case 0x0D: if (sz != 4) return false; i->op = OP_UNLK; i->a = r; return true;
    case 0x0E: if (sz != 2) return false; i->op = OP_BS1F; i->a = o_reg(1, 0xE0); i->b = r; return true;
    case 0x0F: if (sz != 2) return false; i->op = OP_BS1B; i->a = o_reg(1, 0xE0); i->b = r; return true;
    case 0x10: if (sz != 1) return false; i->op = OP_DAA; i->a = r; return true;
    case 0x12: if (sz == 1) return false; i->op = OP_EXTZ; i->a = r; return true;
    case 0x13: if (sz == 1) return false; i->op = OP_EXTS; i->a = r; return true;
    case 0x14: if (sz == 1) return false; i->op = OP_PAA;  i->a = r; return true;
    case 0x16: if (sz != 2) return false; i->op = OP_MIRR; i->a = r; return true;
    case 0x19: if (sz != 2 || (rc & 3)) return false; i->op = OP_MULA; i->a = r; return true;
    case 0x1C: if (sz == 4) return false; i->op = OP_DJNZ; i->a = r; i->b = o_imm(1, (int8_t)f8(x)); return true;
    case 0x20: case 0x21: case 0x22: case 0x23: case 0x24: {
      static const uint8_t cf[5] = { OP_ANDCF, OP_ORCF, OP_XORCF, OP_LDCF, OP_STCF };
      if (sz == 4) return false;
      i->op = cf[op - 0x20]; i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    }
    case 0x28: case 0x29: case 0x2A: case 0x2B: case 0x2C: {
      static const uint8_t cf[5] = { OP_ANDCF, OP_ORCF, OP_XORCF, OP_LDCF, OP_STCF };
      if (sz == 4) return false;
      i->op = cf[op - 0x28]; i->a = o_reg(1, 0xE0); i->b = r; return true;
    }
    case 0x2E: i->op = OP_LDC; i->a = o_cr(sz, f8(x)); i->b = r; return true;
    case 0x2F: i->op = OP_LDC; i->a = r; i->b = o_cr(sz, f8(x)); return true;
    case 0x30: if (sz == 4) return false; i->op = OP_RES;  i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    case 0x31: if (sz == 4) return false; i->op = OP_SET;  i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    case 0x32: if (sz == 4) return false; i->op = OP_CHG;  i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    case 0x33: if (sz == 4) return false; i->op = OP_BIT;  i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    case 0x34: if (sz == 4) return false; i->op = OP_TSET; i->a = o_imm(1, f8(x) & 15); i->b = r; return true;
    case 0x38: case 0x39: case 0x3A: case 0x3C: case 0x3D: case 0x3E: {
      static const uint8_t mm[8] = { OP_MINC1, OP_MINC2, OP_MINC4, 0, OP_MDEC1, OP_MDEC2, OP_MDEC4, 0 };
      if (sz != 2) return false;
      i->op = mm[op - 0x38]; i->a = r; i->b = o_imm(2, f16(x)); return true;
    }
    default: break;
  }
  switch (op & 0xF8) {
    case 0x40: case 0x48: case 0x50: case 0x58: {
      static const uint8_t md[4] = { OP_MUL, OP_MULS, OP_DIV, OP_DIVS };
      if (sz == 4) return false;
      i->op = md[(op >> 3) & 3];
      if (sz == 1) { if (!(R & 1)) return false; i->a = o_reg(2, rcode(2, R >> 1)); }
      else i->a = o_reg(4, rcode(4, R));
      i->b = r; return true;
    }
    case 0x60: i->op = OP_INC; i->a = r; i->b = o_imm(1, R ? R : 8); return true;
    case 0x68: i->op = OP_DEC; i->a = r; i->b = o_imm(1, R ? R : 8); return true;
    default: break;
  }
  if ((op & 0xF0) == 0x70 && sz != 4) { i->op = OP_SCC; i->cc = op & 15; i->a = r; return true; }
  return false;
}

bool t900_decode(uint32_t pc, t900_insn *i) {
  memset(i, 0, sizeof *i);
  fx x = { pc & 0xFFFFFF, false };
  i->pc = pc & 0xFFFFFF;
  i->cc = 8;
  uint8_t b = f8(&x);
  bool ok = true;
  int R = b & 7;

  if (b >= 0x80) {
    if (b <= 0xBF) {
      if (b >= 0xB0) ok = dec_dstmem(&x, i, b);
      else ok = dec_srcmem(&x, i, b, (b < 0x90) ? 1 : (b < 0xA0) ? 2 : 4);
    }
    else if (b <= 0xC5) ok = dec_srcmem(&x, i, b, 1);
    else if (b == 0xC7) { uint8_t rc = f8(&x); i->xr = 1; ok = dec_reg(&x, i, 1, rc); }
    else if (b <= 0xCF && b >= 0xC8) ok = dec_reg(&x, i, 1, rcode(1, R));
    else if (b >= 0xD0 && b <= 0xD5) ok = dec_srcmem(&x, i, b, 2);
    else if (b == 0xD7) { uint8_t rc = f8(&x); i->xr = 1; ok = dec_reg(&x, i, 2, rc); }
    else if (b >= 0xD8 && b <= 0xDF) ok = dec_reg(&x, i, 2, rcode(2, R));
    else if (b >= 0xE0 && b <= 0xE5) ok = dec_srcmem(&x, i, b, 4);
    else if (b == 0xE7) { uint8_t rc = f8(&x); i->xr = 1; ok = dec_reg(&x, i, 4, rc); }
    else if (b >= 0xE8 && b <= 0xEF) ok = dec_reg(&x, i, 4, rcode(4, R));
    else if (b >= 0xF0 && b <= 0xF5) ok = dec_dstmem(&x, i, b);
    else if (b == 0xF7) {
      uint8_t z1 = f8(&x), n = f8(&x), z2 = f8(&x), v = f8(&x), z3 = f8(&x); (void)z1; (void)z2; (void)z3;
      t900_opd m = o_mem(1); m.mmode = M_ABS; m.val = n;
      i->op = OP_LDX; i->size = 1; i->a = m; i->b = o_imm(1, v);
    }
    else if (b >= 0xF8) { i->op = OP_SWI; i->a = o_imm(1, b & 7); }
    else ok = false;   /* C6 D6 E6 F6 */
  }
  else if (b >= 0x70) { i->op = OP_JRL; i->cc = b & 15; i->a = o_imm(4, (int32_t)((pc + 3) + (int16_t)f16(&x))); }
  else if (b >= 0x60) { i->op = OP_JR;  i->cc = b & 15; i->a = o_imm(4, (int32_t)((pc + 2) + (int8_t)f8(&x))); }
  else if (b >= 0x58) { i->op = OP_POP;  i->size = 4; i->a = o_reg(4, rcode(4, R)); i->a.aux = 1; }
  else if (b >= 0x50) ok = false;
  else if (b >= 0x48) { i->op = OP_POP;  i->size = 2; i->a = o_reg(2, rcode(2, R)); i->a.aux = 1; }
  else if (b >= 0x40) { i->op = OP_LD;   i->size = 4; i->a = o_reg(4, rcode(4, R)); i->b = o_imm(4, imm_read(&x, 4)); i->b.aux = 2; }
  else if (b >= 0x38) { i->op = OP_PUSH; i->size = 4; i->a = o_reg(4, rcode(4, R)); i->a.aux = 1; }
  else if (b >= 0x30) { i->op = OP_LD;   i->size = 2; i->a = o_reg(2, rcode(2, R)); i->b = o_imm(2, imm_read(&x, 2)); i->b.aux = 2; }
  else if (b >= 0x28) { i->op = OP_PUSH; i->size = 2; i->a = o_reg(2, rcode(2, R)); i->a.aux = 1; }
  else if (b >= 0x20) { i->op = OP_LD;   i->size = 1; i->a = o_reg(1, rcode(1, R)); i->b = o_imm(1, imm_read(&x, 1)); i->b.aux = 2; }
  else {
    switch (b) {
      case 0x00: i->op = OP_NOP; break;
      case 0x01: return false;   /* dummy code, not for use */
      case 0x02: i->op = OP_PUSH_SR; i->size = 2; break;
      case 0x03: i->op = OP_POP_SR;  i->size = 2; break;
      case 0x04: return false;   /* dummy code, not for use */
      case 0x05: i->op = OP_HALT; break;
      case 0x06: i->op = OP_EI; i->a = o_imm(1, f8(&x) & 7); break;
      case 0x07: i->op = OP_RETI; break;
      case 0x08: { t900_opd m = o_mem(1); m.mmode = M_ABS; m.val = f8(&x);
                   i->op = OP_LD; i->size = 1; i->a = m; i->b = o_imm(1, f8(&x)); break; }
      case 0x09: i->op = OP_PUSH; i->size = 1; i->a = o_imm(1, f8(&x)); break;
      case 0x0A: { t900_opd m = o_mem(2); m.mmode = M_ABS; m.val = f8(&x);
                   i->op = OP_LD; i->size = 2; i->a = m; i->b = o_imm(2, f16(&x)); break; }
      case 0x0B: i->op = OP_PUSH; i->size = 2; i->a = o_imm(2, f16(&x)); break;
      case 0x0C: i->op = OP_INCF; break;
      case 0x0D: i->op = OP_DECF; break;
      case 0x0E: i->op = OP_RET; break;
      case 0x0F: i->op = OP_RETD; i->a = o_imm(2, (int16_t)f16(&x)); break;
      case 0x10: i->op = OP_RCF; break;
      case 0x11: i->op = OP_SCF; break;
      case 0x12: i->op = OP_CCF; break;
      case 0x13: i->op = OP_ZCF; break;
      case 0x14: i->op = OP_PUSH_A; i->size = 1; break;
      case 0x15: i->op = OP_POP_A;  i->size = 1; break;
      case 0x16: i->op = OP_EX_FF; break;
      case 0x17: i->op = OP_LDF; i->a = o_imm(1, f8(&x) & 3); break;
      case 0x18: i->op = OP_PUSH_F; i->size = 1; break;
      case 0x19: i->op = OP_POP_F;  i->size = 1; break;
      case 0x1A: i->op = OP_JP;   i->a = o_imm(4, f16(&x)); break;
      case 0x1B: i->op = OP_JP;   i->a = o_imm(4, (int32_t)f24(&x)); break;
      case 0x1C: i->op = OP_CALL; i->a = o_imm(4, f16(&x)); break;
      case 0x1D: i->op = OP_CALL; i->a = o_imm(4, (int32_t)f24(&x)); break;
      case 0x1E: { int16_t d = (int16_t)f16(&x); i->op = OP_CALR; i->a = o_imm(4, (int32_t)((pc + 3) + d)); break; }
      default: ok = false;
    }
  }
  i->len = (uint8_t)(x.p - i->pc);
  if (!ok) { i->op = OP_UNDEF; i->cycles = 4; return false; }
  /* PC-relative memory operand: base is address after the displacement */
  if (i->a.kind == K_MEM && i->a.mmode == M_PCREL) i->a.val += (int32_t)(i->pc + 4);
  if (i->b.kind == K_MEM && i->b.mmode == M_PCREL) i->b.val += (int32_t)(i->pc + 4);
  i->cycles = (uint8_t)est_cycles(i);
  return true;
}

/* State counts from the reference instruction list. Index by operation size: B, W, L.
 * Memory operands are charged the (R) base; the addressing-mode adder is added separately. */
static int st3(int size, int b, int w, int l) { return size == 1 ? b : size == 2 ? w : l; }

static int est_cycles(const t900_insn *i) {
  const t900_opd *a = &i->a, *b = &i->b;
  int sz = i->size ? i->size : 1, c = 2;
  bool am = a->kind == K_MEM && a->size, bm = b->kind == K_MEM && b->size;
  switch ((t900_op)i->op) {
    case OP_NOP: case OP_NORMAL: case OP_MAX: c = 2; break;
    case OP_EI: c = (a->val == 7) ? 4 : 3; break;
    case OP_PUSH_SR: c = 3; break;
    case OP_POP_SR: c = 4; break;
    case OP_SWI: c = 19; break;
    case OP_HALT: c = 6; break;
    case OP_RETI: c = 12; break;
    case OP_RET: c = (i->len == 1) ? 9 : 4; break;          /* RET cc: 12 taken / 4 not taken */
    case OP_RETD: c = 11; break;
    case OP_LD:
      if (am) c = (b->kind == K_IMM) ? st3(sz, 5, 6, 0) : (b->kind == K_MEM) ? 8 : st3(sz, 4, 4, 6);
      else if (b->kind == K_REG) c = 2;
      else if (b->kind == K_IMM) c = b->aux == 1 ? 2 : b->aux == 2 ? st3(sz, 2, 3, 5) : st3(sz, 3, 4, 6);
      else c = st3(sz, 4, 4, 6);
      break;
    case OP_LDX: c = 8; break;
    case OP_PUSH: case OP_PUSH_A: case OP_PUSH_F:
      if (i->op != OP_PUSH) c = 3;
      else if (a->kind == K_IMM) c = st3(sz, 4, 5, 0);
      else if (a->kind == K_MEM) c = 6;
      else c = a->aux ? st3(sz, 0, 3, 5) : st3(sz, 4, 4, 6);
      break;
    case OP_POP: case OP_POP_A: case OP_POP_F:
      if (i->op != OP_POP) c = 4;
      else if (a->kind == K_MEM) c = 7;
      else c = a->aux ? st3(sz, 0, 4, 6) : st3(sz, 5, 5, 7);
      break;
    case OP_LDA: c = (b->kind == K_MEM && b->mmode == M_PCREL) ? 7 : 4; break;   /* LDAR 7 */
    case OP_LDAR: c = 7; break;
    case OP_EX: c = am ? 6 : 3; break;
    case OP_EX_FF: c = 2; break;
    case OP_MIRR: c = 3; break;
    case OP_LDI: case OP_LDD: c = 8; break;
    case OP_LDIR: case OP_LDDR: c = 7; break;               /* per iteration; +1 on completion */
    case OP_CPI: case OP_CPD: c = 6; break;
    case OP_CPIR: case OP_CPDR: c = 6; break;               /* per iteration; +1 on completion */
    case OP_ADD: case OP_ADC: case OP_SUB: case OP_SBC: case OP_AND: case OP_OR: case OP_XOR:
      if (am) c = (b->kind == K_IMM) ? st3(sz, 7, 8, 0) : st3(sz, 6, 6, 10);
      else if (b->kind == K_REG) c = 2;
      else if (b->kind == K_IMM) c = st3(sz, 3, 4, 6);
      else c = st3(sz, 4, 4, 6);
      break;
    case OP_CP:
      if (am) c = (b->kind == K_IMM) ? st3(sz, 5, 6, 0) : st3(sz, 4, 4, 6);
      else if (b->kind == K_REG) c = 2;
      else if (b->kind == K_IMM) c = b->aux == 1 ? 2 : st3(sz, 3, 4, 6);
      else c = st3(sz, 4, 4, 6);
      break;
    case OP_INC: case OP_DEC: c = am ? 6 : 2; break;
    case OP_NEG: case OP_CPL: c = 2; break;
    case OP_EXTZ: case OP_EXTS: c = 3; break;
    case OP_DAA: case OP_PAA: c = 4; break;
    case OP_MUL:  c = b->kind == K_IMM ? st3(sz, 12, 15, 0) : bm ? st3(sz, 13, 16, 0) : st3(sz, 11, 14, 0); break;
    case OP_MULS: c = b->kind == K_IMM ? st3(sz, 10, 13, 0) : bm ? st3(sz, 11, 14, 0) : st3(sz, 9, 12, 0); break;
    case OP_DIV:  c = bm ? st3(sz, 16, 24, 0) : st3(sz, 15, 23, 0); break;
    case OP_DIVS: c = bm ? st3(sz, 19, 27, 0) : st3(sz, 18, 26, 0); break;
    case OP_MULA: c = 19; break;
    case OP_MINC1: case OP_MINC2: case OP_MINC4: c = 5; break;
    case OP_MDEC1: case OP_MDEC2: case OP_MDEC4: c = 4; break;
    case OP_RCF: case OP_SCF: case OP_CCF: case OP_ZCF: c = 2; break;
    case OP_ANDCF: case OP_ORCF: case OP_XORCF: case OP_LDCF: c = (b->kind == K_MEM) ? 6 : 3; break;
    case OP_STCF: c = (b->kind == K_MEM) ? 7 : 3; break;
    case OP_BIT: c = (b->kind == K_MEM) ? 6 : 3; break;
    case OP_RES: case OP_SET: case OP_CHG: c = (b->kind == K_MEM) ? 7 : 3; break;
    case OP_TSET: c = (b->kind == K_MEM) ? 7 : 4; break;
    case OP_BS1F: case OP_BS1B: c = 3; break;
    case OP_RLC: case OP_RRC: case OP_RL: case OP_RR: case OP_SLA: case OP_SRA: case OP_SLL: case OP_SRL:
      c = am ? 6 : 3; break;                                 /* register forms: +n/4 added by executor */
    case OP_RLD: case OP_RRD: c = 14; break;
    case OP_JP:   c = (a->kind == K_IMM) ? (i->len == 3 ? 5 : 6) : 4; break;   /* JP cc,mem: 7 taken / 4 not */
    case OP_JR: case OP_JRL: c = 2; break;                   /* 5 taken */
    case OP_CALL: c = (a->kind == K_IMM) ? (i->len == 3 ? 9 : 10) : 4; break;  /* CALL cc,mem: 12 taken / 4 not */
    case OP_CALR: c = 10; break;
    case OP_DJNZ: c = 4; break;                              /* 6 taken */
    case OP_LDC: c = 3; break;
    case OP_LINK: c = 8; break;
    case OP_UNLK: c = 7; break;
    case OP_LDF: case OP_INCF: case OP_DECF: c = 2; break;
    case OP_SCC: c = 2; break;
    default: c = 2; break;
  }
  /* addressing-mode adders */
  if (a->kind == K_MEM && a->mmode != M_PCREL) c += a->aux;
  if (b->kind == K_MEM && b->mmode != M_PCREL) c += b->aux;
  if (i->xr) c += 1;
  return c;
}
