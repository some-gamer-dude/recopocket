/* TLCS-900/H disassembler (text form of t900_insn). */
#include "t900.h"
#include <stdio.h>
#include <string.h>

static const char *g32[8] = { "XWA", "XBC", "XDE", "XHL", "XIX", "XIY", "XIZ", "XSP" };
static const char *g16[8] = { "WA", "BC", "DE", "HL", "IX", "IY", "IZ", "SP" };
static const char *g8l[8] = { "A", "C", "E", "L", "?", "?", "?", "?" };
static const char *g8h[8] = { "W", "B", "D", "H", "?", "?", "?", "?" };

static void regname(uint8_t code, int size, char *out) {
  int grp = (code >> 2) & 3, off = code & 3;
  char sfx[8] = "";
  int gi;
  if (code < 0x40) { snprintf(sfx, sizeof sfx, "%d", code >> 4); gi = grp; }
  else if ((code >> 4) == 0xD) { strcpy(sfx, "'"); gi = grp; }
  else if ((code >> 4) == 0xE) gi = grp;
  else if ((code >> 4) == 0xF) gi = 4 + grp;
  else { strcpy(out, "r??"); return; }
  if (size == 4) { sprintf(out, "%s%s", g32[gi], sfx); return; }
  if (size == 2) { sprintf(out, "%s%s%s", off ? "Q" : "", g16[gi], sfx); return; }
  /* 8-bit */
  if (gi >= 4) { sprintf(out, "%s%s%s", g16[gi], off ? "H" : "L", sfx); return; }
  sprintf(out, "%s%s%s", (off & 2) ? "Q" : "", (off & 1) ? g8h[gi] : g8l[gi], sfx);
}

static const char *cc_name[16] = { "F", "LT", "LE", "ULE", "OV", "MI", "Z", "C", "T", "GE", "GT", "UGT", "NOV", "PL", "NZ", "NC" };

static void opd_str(const t900_opd *o, char *out, size_t n) {
  char a[24], b[24];
  switch (o->kind) {
    case K_NONE: out[0] = 0; return;
    case K_REG: regname(o->reg, o->size, out); return;
    case K_IMM: snprintf(out, n, "%s%X", (uint32_t)o->val > 9 ? "0x" : "", (uint32_t)o->val & (o->size == 1 ? 0xFFu : o->size == 2 ? 0xFFFFu : 0xFFFFFFFFu)); return;
    case K_CR:  snprintf(out, n, "CR%02X", o->reg); return;
    case K_MEM:
      switch (o->mmode) {
        case M_ABS:   snprintf(out, n, "(0x%X)", (uint32_t)o->val); return;
        case M_R:     regname(o->mreg, 4, a); snprintf(out, n, "(%s)", a); return;
        case M_R_D:   regname(o->mreg, 4, a); snprintf(out, n, "(%s%+d)", a, o->val); return;
        case M_R_R8:  regname(o->mreg, 4, a); regname(o->mreg2, 1, b); snprintf(out, n, "(%s+%s)", a, b); return;
        case M_R_R16: regname(o->mreg, 4, a); regname(o->mreg2, 2, b); snprintf(out, n, "(%s+%s)", a, b); return;
        case M_PREDEC:  regname(o->mreg, 4, a); snprintf(out, n, "(-%s:%d)", a, o->step); return;
        case M_POSTINC: regname(o->mreg, 4, a); snprintf(out, n, "(%s+:%d)", a, o->step); return;
        case M_PCREL: snprintf(out, n, "(PC:0x%X)", (uint32_t)o->val); return;
      }
  }
  out[0] = 0;
}

int t900_disasm(const t900_insn *i, char *buf, size_t n) {
  char a[40], b[40], c[40];
  const char *nm = t900_op_name[i->op];
  opd_str(&i->a, a, sizeof a); opd_str(&i->b, b, sizeof b); opd_str(&i->c, c, sizeof c);
  char tb[40];
  if (i->op == OP_DJNZ) { snprintf(tb, sizeof tb, "0x%X", (i->pc + i->len + (uint32_t)(int32_t)i->b.val) & 0xFFFFFF); strcpy(b, tb); }
  const char *sz = i->size == 1 ? ".B" : i->size == 2 ? ".W" : i->size == 4 ? ".L" : "";
  char cc[8] = "";
  if (i->op == OP_JP || i->op == OP_JR || i->op == OP_JRL || i->op == OP_CALL || i->op == OP_CALR || i->op == OP_RET || i->op == OP_SCC)
    if (i->cc != 8) snprintf(cc, sizeof cc, "%s,", cc_name[i->cc]);
  if (i->op == OP_UNDEF) return snprintf(buf, n, "???");
  if (a[0] && b[0]) return snprintf(buf, n, "%s%s %s%s,%s", nm, sz, cc, a, b);
  if (a[0]) return snprintf(buf, n, "%s%s %s%s", nm, sz, cc, a);
  return snprintf(buf, n, "%s%s %s", nm, sz, cc);
}
