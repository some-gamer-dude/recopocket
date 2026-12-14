/* TLCS-900/H static lifter: discovers code in ROM images and emits one C function per basic block. */
#include "t900.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* ---------------- image ---------------- */
static uint8_t *img, *mapped, *seen, *lead;       /* 16 MiB each */
uint8_t bus_fetch8(uint32_t a) { return img[a & 0xFFFFFF]; }
uint8_t bus_r8(uint32_t a) { return img[a & 0xFFFFFF]; }
uint16_t bus_r16(uint32_t a) { return (uint16_t)(bus_r8(a) | bus_r8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { return bus_r16(a) | (uint32_t)bus_r16(a + 2) << 16; }
void bus_w8(uint32_t a, uint8_t v) { (void)a; (void)v; }
void bus_w16(uint32_t a, uint16_t v) { (void)a; (void)v; }
void bus_w32(uint32_t a, uint32_t v) { (void)a; (void)v; }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

static uint32_t reg_lo, reg_hi = 0x1000000;       /* lifting region [lo,hi) */
static int inreg(uint32_t a) { a &= 0xFFFFFF; return a >= reg_lo && a < reg_hi && mapped[a]; }

static uint8_t *load(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n ? *n : 1); if (fread(b, 1, *n, f) != *n) { perror(p); exit(2); } fclose(f); return b;
}
static void map_at(const uint8_t *b, size_t n, uint32_t at) {
  for (size_t k = 0; k < n && at + k < 0x1000000; k++) { img[at + k] = b[k]; mapped[at + k] = 1; }
}

/* ---------------- worklist ---------------- */
static uint32_t *wl; static size_t nwl, capwl;
static void push_wl(uint32_t a) {
  a &= 0xFFFFFF;
  if (!inreg(a)) return;
  lead[a] = 1;
  if (seen[a]) return;
  if (nwl == capwl) { capwl = capwl ? capwl * 2 : 4096; wl = realloc(wl, capwl * 4); }
  wl[nwl++] = a;
}

/* ---------------- classification ---------------- */
static int is_blockop(int op) { return op == OP_LDIR || op == OP_LDDR || op == OP_CPIR || op == OP_CPDR; }
static int is_term(const t900_insn *i) { return t900_is_term(i); }
static int falls_through(const t900_insn *i) {   /* control can continue at the next instruction */
  switch (i->op) {
    case OP_JP: case OP_JR: case OP_JRL: return i->cc != 8;
    case OP_RET: return i->len != 1 && i->cc != 8;
    case OP_RETD: case OP_RETI: return 0;
    default: return 1;
  }
}
static int fallback_op(int op) {
  switch (op) {
    case OP_MUL: case OP_MULS: case OP_DIV: case OP_DIVS: case OP_MULA:
    case OP_MINC1: case OP_MINC2: case OP_MINC4: case OP_MDEC1: case OP_MDEC2: case OP_MDEC4:
    case OP_LDC: case OP_RLD: case OP_RRD: case OP_BS1F: case OP_BS1B: case OP_MIRR: case OP_RETI:
    case OP_LDI: case OP_LDD: case OP_LDIR: case OP_LDDR: case OP_CPI: case OP_CPD: case OP_CPIR: case OP_CPDR: return 1;
    default: return 0;
  }
}

/* ---------------- text buffer ---------------- */
static char *B; static size_t Bn, Bcap;
static void bp(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  for (;;) {
    size_t room = Bcap - Bn;
    va_list cp; va_copy(cp, ap);
    int n = vsnprintf(B + Bn, room, fmt, cp); va_end(cp);
    if (n >= 0 && (size_t)n < room) { Bn += (size_t)n; break; }
    Bcap = Bcap ? Bcap * 2 : 65536; B = realloc(B, Bcap);
  }
  va_end(ap);
}

/* ---------------- expression helpers ---------------- */
static char tb[16][160]; static int ti;
static char *T(void) { return tb[ti++ & 15]; }
static uint32_t mask_of(int sz) { return sz == 1 ? 0xFFu : sz == 2 ? 0xFFFFu : 0xFFFFFFFFu; }

static const char *rdx(const t900_opd *o, const char *ea) {
  char *s = T();
  switch (o->kind) {
    case K_REG: snprintf(s, 160, "rt_rg(c,0x%02X,%d)", o->reg, o->size); break;
    case K_IMM: snprintf(s, 160, "0x%Xu", (uint32_t)o->val & mask_of(o->size)); break;
    case K_MEM: snprintf(s, 160, "rt_mr(%d,%s)", o->size, ea); break;
    default: snprintf(s, 160, "0u"); break;
  }
  return s;
}
static void wrs(const t900_opd *o, const char *ea, const char *v) {
  if (o->kind == K_REG) bp("rt_rs(c,0x%02X,%d,%s);", o->reg, o->size, v);
  else if (o->kind == K_MEM) bp("rt_mw(%d,%s,%s);", o->size, ea, v);
}
static void emit_ea(const t900_opd *m, const char *var) {
  if (m->kind != K_MEM) return;
  switch (m->mmode) {
    case M_ABS:    bp("uint32_t %s = 0x%Xu;", var, (uint32_t)m->val & 0xFFFFFF); break;
    case M_PCREL:  bp("uint32_t %s = 0x%Xu;", var, (uint32_t)m->val); break;
    case M_R:      bp("uint32_t %s = rt_rg(c,0x%02X,4);", var, m->mreg); break;
    case M_R_D:    bp("uint32_t %s = rt_rg(c,0x%02X,4) + 0x%Xu;", var, m->mreg, (uint32_t)m->val); break;
    case M_R_R8:   bp("uint32_t %s = rt_rg(c,0x%02X,4) + (uint32_t)(int32_t)(int8_t)rt_rg(c,0x%02X,1);", var, m->mreg, m->mreg2); break;
    case M_R_R16:  bp("uint32_t %s = rt_rg(c,0x%02X,4) + (uint32_t)(int32_t)(int16_t)rt_rg(c,0x%02X,2);", var, m->mreg, m->mreg2); break;
    case M_PREDEC: bp("uint32_t %s = rt_rg(c,0x%02X,4) - %uu; rt_rs(c,0x%02X,4,%s);", var, m->mreg, m->step, m->mreg, var); break;
    case M_POSTINC:bp("uint32_t %s = rt_rg(c,0x%02X,4); rt_rs(c,0x%02X,4,%s + %uu);", var, m->mreg, m->mreg, var, m->step); break;
  }
}
static void opd_lit(const t900_opd *o) {
  bp("{.kind=%d,.size=%d,.reg=%d,.mmode=%d,.mreg=%d,.mreg2=%d,.step=%d,.val=%d,.aux=%d}",
     o->kind, o->size, o->reg, o->mmode, o->mreg, o->mreg2, o->step, o->val, o->aux);
}

/* ---------------- statistics ---------------- */
static size_t st_blocks, st_insn, st_native, st_fallback;
static size_t fb_count[OP__COUNT];

/* ---------------- instruction emission ---------------- */
/* returns 1 when the instruction ends the block (all paths return) */
static int emit_insn(const t900_insn *i, uint32_t next, uint32_t *K) {
  int sz = i->size ? i->size : 1;
  const t900_opd *a = &i->a, *b = &i->b;
  char sa[40], sb[40]; (void)sa; (void)sb;
  st_insn++;
  bp("\n  { /* %06X %s */ ", i->pc, t900_op_name[i->op]);
  if (fallback_op(i->op)) {
    st_fallback++; fb_count[i->op]++;
    bp("static const t900_insn I = {.op=OP_%s,.size=%d,.len=%d,.cc=%d,.pc=0x%X,.xr=%d,.cycles=%d,.a=", t900_op_name[i->op], i->size, i->len, i->cc, i->pc, i->xr, i->cycles);
    opd_lit(a); bp(",.b="); opd_lit(b); bp(",.c="); opd_lit(&i->c); bp("};");
    bp(" t900_exec(c,&I);");
    int term = (i->op == OP_RETI || is_blockop(i->op));
    if (term) bp(" return c->pc;");
    bp(" }");
    return term;
  }
  st_native++;
  *K += i->cycles;
  int ma = a->kind == K_MEM, mb = b->kind == K_MEM;
  if (ma) emit_ea(a, "ea_a");
  if (mb) emit_ea(b, "ea_b");
  const char *ra = rdx(a, "ea_a"), *rb = rdx(b, "ea_b");
  switch ((t900_op)i->op) {
    case OP_NOP: case OP_NORMAL: case OP_MAX: break;
    case OP_HALT: bp("c->halted = true; t900_on_halt(c); return 0x%Xu; }", next); return 1;
    case OP_EI:   bp("c->iff = %d;", a->val); break;
    case OP_PUSH_SR: bp("rt_push(c,2,t900_get_sr(c));"); break;
    case OP_POP_SR:  bp("t900_set_sr(c,(uint16_t)rt_pop(c,2));"); break;
    case OP_LD: case OP_LDX: bp("uint32_t va = %s; ", rb); wrs(a, "ea_a", "va"); break;
    case OP_LDA: bp("uint32_t va = ea_b; "); wrs(a, "ea_a", "va"); break;
    case OP_EX:  bp("uint32_t va = %s; uint32_t vb = %s; ", ra, rb); wrs(a, "ea_a", "vb"); wrs(b, "ea_b", "va"); break;
    case OP_EX_FF: bp("uint8_t t = c->f; c->f = c->fa; c->fa = t;"); break;
    case OP_PUSH: bp("rt_push(c,%d,%s);", sz, ra); break;
    case OP_POP:  bp("uint32_t va = rt_pop(c,%d); ", sz); wrs(a, "ea_a", "va"); break;
    case OP_PUSH_A: bp("rt_push(c,1,rt_rg(c,0xE0,1));"); break;
    case OP_POP_A:  bp("rt_rs(c,0xE0,1,rt_pop(c,1));"); break;
    case OP_PUSH_F: bp("rt_push(c,1,c->f);"); break;
    case OP_POP_F:  bp("c->f = (uint8_t)rt_pop(c,1) & 0xD7;"); break;
    case OP_ADD: case OP_ADC: case OP_SUB: case OP_SBC: case OP_CP: case OP_AND: case OP_OR: case OP_XOR: {
      bp("uint32_t va = %s; uint32_t vb = %s; uint32_t r; ", ra, rb);
      switch (i->op) {
        case OP_ADD: bp("r = t9_add(&c->f,%d,va,vb,0);", sz); break;
        case OP_ADC: bp("r = t9_add(&c->f,%d,va,vb,(c->f & FL_C) ? 1u : 0u);", sz); break;
        case OP_SUB: case OP_CP: bp("r = t9_sub(&c->f,%d,va,vb,0);", sz); break;
        case OP_SBC: bp("r = t9_sub(&c->f,%d,va,vb,(c->f & FL_C) ? 1u : 0u);", sz); break;
        case OP_AND: bp("r = t9_and(&c->f,%d,va,vb);", sz); break;
        case OP_OR:  bp("r = t9_or(&c->f,%d,va,vb);", sz); break;
        default:     bp("r = t9_xor(&c->f,%d,va,vb);", sz); break;
      }
      if (i->op != OP_CP) { bp(" "); wrs(a, "ea_a", "r"); }
      break;
    }
    case OP_INC: case OP_DEC: {
      int inc = i->op == OP_INC, nf = (a->kind == K_REG && sz != 1);
      bp("uint32_t va = %s; uint32_t r; ", ra);
      if (nf) bp("r = (va %c %uu) & 0x%Xu;", inc ? '+' : '-', (uint32_t)b->val, mask_of(sz));
      else    bp("r = %s(&c->f,%d,va,%uu);", inc ? "t9_inc" : "t9_dec", sz, (uint32_t)b->val);
      bp(" "); wrs(a, "ea_a", "r"); break;
    }
    case OP_NEG: bp("uint32_t va = %s; uint32_t r = t9_neg(&c->f,%d,va); ", ra, sz); wrs(a, "ea_a", "r"); break;
    case OP_CPL: bp("uint32_t va = %s; uint32_t r = ~va & 0x%Xu; ", ra, mask_of(sz)); wrs(a, "ea_a", "r"); bp(" c->f |= FL_H | FL_N;"); break;
    case OP_EXTZ: bp("uint32_t va = %s; uint32_t r = va & 0x%Xu; ", ra, sz == 2 ? 0xFFu : 0xFFFFu); wrs(a, NULL, "r"); break;
    case OP_EXTS:
      if (sz == 2) bp("uint32_t va = %s; uint32_t r = (uint32_t)(int32_t)(int8_t)va & 0xFFFFu; ", ra);
      else         bp("uint32_t va = %s; uint32_t r = (uint32_t)(int32_t)(int16_t)va; ", ra);
      wrs(a, NULL, "r"); break;
    case OP_PAA: bp("uint32_t va = %s; if (va & 1u) { uint32_t r = va + 1u; ", ra); wrs(a, NULL, "r"); bp(" }"); break;
    case OP_DAA: bp("uint32_t va = %s; ", ra); wrs(a, NULL, "t9_daa(&c->f,(uint8_t)va)"); break;
    case OP_RCF: bp("c->f &= (uint8_t)~(FL_C | FL_N | FL_H);"); break;
    case OP_SCF: bp("c->f = (uint8_t)((c->f & ~(FL_N | FL_H)) | FL_C);"); break;
    case OP_CCF: bp("c->f = (uint8_t)((c->f & ~FL_N) ^ FL_C);"); break;
    case OP_ZCF: bp("c->f = (uint8_t)((c->f & ~(FL_N | FL_C)) | ((c->f & FL_Z) ? 0 : FL_C));"); break;
    case OP_RLC: case OP_RRC: case OP_RL: case OP_RR: case OP_SLA: case OP_SRA: case OP_SLL: case OP_SRL: {
      int kind = i->op - OP_RLC;
      if (a->kind == K_MEM) { bp("uint32_t va = %s; uint32_t r = t9_shift(&c->f,%d,%d,va,1); ", ra, sz, kind); wrs(a, "ea_a", "r"); }
      else if (b->kind == K_IMM) {
        int cnt = (int)((uint32_t)b->val & 15); if (!cnt) cnt = 16;
        bp("uint32_t va = %s; uint32_t r = t9_shift(&c->f,%d,%d,va,%d); ", ra, sz, kind, cnt); wrs(a, NULL, "r");
        *K += (uint32_t)(cnt / 4);
      } else {
        bp("int cnt = (int)(rt_rg(c,0x%02X,1) & 15u); if (!cnt) cnt = 16; uint32_t va = %s; uint32_t r = t9_shift(&c->f,%d,%d,va,cnt); ", b->reg, ra, sz, kind);
        wrs(a, NULL, "r"); bp(" c->cycles += (uint64_t)(cnt / 4);");
      }
      break;
    }
    default: break;
  }
  /* second-stage ops that need distinct handling */
  switch ((t900_op)i->op) {
    case OP_BIT: case OP_RES: case OP_SET: case OP_CHG: case OP_TSET:
    case OP_ANDCF: case OP_ORCF: case OP_XORCF: case OP_LDCF: case OP_STCF: {
      int bsz = (b->kind == K_MEM) ? 1 : b->size;
      int mb2 = 8 * bsz - 1;
      if (a->kind == K_IMM) bp("uint32_t n = %uu; ", (uint32_t)a->val & (uint32_t)mb2);
      else                  bp("uint32_t n = (rt_rg(c,0x%02X,1) & 15u) & %uu; ", a->reg, (uint32_t)mb2);
      if (i->op == OP_STCF && a->kind == K_REG && bsz == 1) bp("if (rt_rg(c,0x%02X,1) & 8u) goto done_%06X; ", a->reg, i->pc);
      bp("uint32_t va = %s; uint32_t bit = (va >> n) & 1u; ", rb);
      switch (i->op) {
        case OP_BIT:  bp("c->f = (uint8_t)((c->f & ~(FL_Z | FL_N)) | FL_H | (bit ? 0 : FL_Z));"); break;
        case OP_TSET: bp("c->f = (uint8_t)((c->f & ~(FL_Z | FL_N)) | FL_H | (bit ? 0 : FL_Z)); "); wrs(b, "ea_b", "va | (1u << n)"); break;
        case OP_RES:  wrs(b, "ea_b", "va & ~(1u << n)"); break;
        case OP_SET:  wrs(b, "ea_b", "va | (1u << n)"); break;
        case OP_CHG:  wrs(b, "ea_b", "va ^ (1u << n)"); break;
        case OP_ANDCF: bp("if (!bit) c->f &= (uint8_t)~FL_C;"); break;
        case OP_ORCF:  bp("if (bit) c->f |= FL_C;"); break;
        case OP_XORCF: bp("if (bit) c->f ^= FL_C;"); break;
        case OP_LDCF:  bp("c->f = (uint8_t)((c->f & ~FL_C) | (bit ? FL_C : 0));"); break;
        default:       wrs(b, "ea_b", "(va & ~(1u << n)) | ((uint32_t)(c->f & FL_C) << n)"); break;
      }
      if (i->op == OP_STCF && a->kind == K_REG && bsz == 1) bp(" done_%06X:;", i->pc);
      break;
    }
    case OP_LINK: bp("rt_push(c,4,%s); ", ra); wrs(a, NULL, "c->x[3]"); bp(" c->x[3] += 0x%Xu;", (uint32_t)b->val); break;
    case OP_UNLK: bp("c->x[3] = %s; ", ra); wrs(a, NULL, "rt_pop(c,4)"); break;
    case OP_LDF:  bp("c->rfp = %du;", a->val & 3); break;
    case OP_INCF: bp("c->rfp = (uint8_t)((c->rfp + 1) & 3);"); break;
    case OP_DECF: bp("c->rfp = (uint8_t)((c->rfp - 1) & 3);"); break;
    /* ---- control flow ---- */
    case OP_JP:
      if (a->kind == K_IMM) { bp(" return 0x%Xu; }", (uint32_t)a->val & 0xFFFFFF); return 1; }
      bp(" if (t9_cond(c->f,%d)) { c->cycles += 3; return ea_a & 0xFFFFFFu; } return 0x%Xu; }", i->cc, next); return 1;
    case OP_JR: case OP_JRL:
      if (i->cc == 8) { bp("c->cycles += 3; return 0x%Xu; }", (uint32_t)a->val & 0xFFFFFF); return 1; }
      bp("if (t9_cond(c->f,%d)) { c->cycles += 3; return 0x%Xu; } return 0x%Xu; }", i->cc, (uint32_t)a->val & 0xFFFFFF, next); return 1;
    case OP_CALL: case OP_CALR:
      if (a->kind == K_IMM) { bp("rt_push(c,4,0x%Xu); return 0x%Xu; }", next, (uint32_t)a->val & 0xFFFFFF); return 1; }
      bp(" if (t9_cond(c->f,%d)) { rt_push(c,4,0x%Xu); c->cycles += 8; return ea_a & 0xFFFFFFu; } return 0x%Xu; }", i->cc, next, next); return 1;
    case OP_DJNZ:
      bp("uint32_t va = (%s - 1u) & 0x%Xu; ", ra, mask_of(sz)); wrs(a, NULL, "va");
      bp(" if (va) { c->cycles += 2; return 0x%Xu; } return 0x%Xu; }", (next + (uint32_t)b->val) & 0xFFFFFF, next); return 1;
    case OP_RET:
      if (i->len == 1) { bp("return rt_pop(c,4) & 0xFFFFFFu; }"); return 1; }
      bp("if (t9_cond(c->f,%d)) { c->cycles += 8; return rt_pop(c,4) & 0xFFFFFFu; } return 0x%Xu; }", i->cc, next); return 1;
    case OP_RETD: bp("uint32_t t = rt_pop(c,4) & 0xFFFFFFu; c->x[3] += 0x%Xu; return t; }", (uint32_t)a->val); return 1;
    case OP_SWI:  bp("c->pc = 0x%Xu; t900_swi_core(c,%d); return c->pc; }", next, a->val); return 1;
    default: break;
  }
  if (i->op == OP_SCC) { bp("rt_rs(c,0x%02X,%d,t9_cond(c->f,%d) ? 1u : 0u);", a->reg, a->size, i->cc); }
  bp(" }");
  return 0;
}

/* ---------------- block emission ---------------- */
typedef struct { uint32_t addr, ninsn; } blk;
static blk *blks; static size_t nblk, capblk;
static FILE *out; static int fileno_, per_file; static const char *outdir, *tag;

static void open_unit(void) {
  char path[512]; snprintf(path, sizeof path, "%s/%s_%03d.c", outdir, tag, fileno_++);
  if (out) fclose(out);
  out = fopen(path, "wb"); if (!out) { perror(path); exit(2); }
  fprintf(out, "/* generated */\n#include \"t900_rt.h\"\n");
  per_file = 0;
}

static void emit_block(uint32_t start) {
  Bn = 0; uint32_t K = 0, pc = start, n = 0; int ended = 0;
  size_t body_mark;
  bp("uint32_t b_%06X(t900_cpu *c) {\n", start);
  body_mark = Bn;
  while (!ended) {
    t900_insn in;
    if (!t900_decode(pc, &in)) { bp("\n  return 0x%Xu;\n", pc); ended = 2; break; }
    uint32_t next = (pc + in.len) & 0xFFFFFF;
    n++;
    ended = emit_insn(&in, next, &K);
    if (ended) break;
    if (lead[next] || !seen[next]) { bp("\n  return 0x%Xu;", next); ended = 2; break; }
    pc = next;
  }
  bp("\n}\n\n");
  /* prepend the static cycle charge */
  if (!out || per_file >= 300) open_unit();
  per_file++;
  fwrite(B, 1, body_mark, out);
  if (K) fprintf(out, "  c->cycles += %u;\n", K);
  fwrite(B + body_mark, 1, Bn - body_mark, out);
  if (nblk == capblk) { capblk = capblk ? capblk * 2 : 1024; blks = realloc(blks, capblk * sizeof *blks); }
  blks[nblk].addr = start; blks[nblk].ninsn = n; nblk++; st_blocks++;
}

/* ---------------- main ---------------- */
static uint32_t hex(const char *s) { return (uint32_t)strtoul(s, NULL, 16); }

int main(int argc, char **argv) {
  img = calloc(1, 1 << 24); mapped = calloc(1, 1 << 24); seen = calloc(1, 1 << 24); lead = calloc(1, 1 << 24);
  int vectors = 0, entry = 0;
  for (int k = 1; k < argc; k++) {
    const char *s = argv[k];
    if (!strcmp(s, "-o") && k + 1 < argc) outdir = argv[++k];
    else if (!strcmp(s, "-t") && k + 1 < argc) tag = argv[++k];
    else if (!strcmp(s, "-bios") && k + 1 < argc) { size_t n; uint8_t *b = load(argv[++k], &n); map_at(b, n > 65536 ? 65536 : n, 0xFF0000); free(b); }
    else if (!strcmp(s, "-rom") && k + 1 < argc) {
      size_t n; uint8_t *b = load(argv[++k], &n);
      if (n > 0x200000) { map_at(b, 0x200000, 0x200000); map_at(b + 0x200000, n - 0x200000, 0x800000); } else map_at(b, n, 0x200000);
      free(b);
    }
    else if (!strcmp(s, "-map") && k + 1 < argc) {
      char *a = argv[++k], *at = strchr(a, '@'); if (!at) { fprintf(stderr, "-map FILE@HEXADDR\n"); return 2; }
      *at = 0; size_t n; uint8_t *b = load(a, &n); map_at(b, n, hex(at + 1)); free(b);
    }
    else if (!strcmp(s, "-region") && k + 1 < argc) { char *a = argv[++k], *d = strchr(a, '-'); if (!d) return 2; *d = 0; reg_lo = hex(a); reg_hi = hex(d + 1); }
    else if (!strcmp(s, "-vectors")) vectors = 1;
    else if (!strcmp(s, "-entry")) entry = 1;
    else if (!strcmp(s, "-seed") && k + 1 < argc) push_wl(hex(argv[++k]));
    else if (!strcmp(s, "-seeds") && k + 1 < argc) {
      FILE *f = fopen(argv[++k], "r"); char line[64]; if (!f) { perror(argv[k]); return 2; }
      while (fgets(line, sizeof line, f)) if (line[0] != '#' && line[0] > ' ') push_wl(hex(line));
      fclose(f);
    }
    else { fprintf(stderr, "unknown option %s\n", s); return 2; }
  }
  if (!outdir || !tag) { fprintf(stderr, "usage: recomp -o DIR -t TAG [-bios F] [-rom F] [-map F@ADDR] [-region LO-HI] [-vectors] [-entry] [-seed A] [-seeds F]\n"); return 2; }
  if (vectors && mapped[0xFFFF00]) {
    push_wl(bus_r32(0xFFFF00));
    for (uint32_t a = 0xFFFF04; a < 0xFFFF80; a += 4) push_wl(bus_r32(a));
    for (uint32_t a = 0xFFFE00; a < 0xFFFF00; a += 4) push_wl(bus_r32(a));
  }
  if (entry && mapped[0x20001C]) push_wl(bus_r32(0x20001C));

  /* discovery */
  size_t undef = 0;
  while (nwl) {
    uint32_t pc = wl[--nwl];
    for (;;) {
      pc &= 0xFFFFFF;
      if (seen[pc] || !inreg(pc)) break;
      t900_insn in;
      if (!t900_decode(pc, &in)) { undef++; fprintf(stderr, "undefined at %06X\n", pc); break; }
      for (int k = 0; k < in.len; k++) seen[(pc + k) & 0xFFFFFF] = (k == 0) ? 1 : 2;
      uint32_t nx = (pc + in.len) & 0xFFFFFF;
      if (is_blockop(in.op)) lead[pc] = 1;
      switch (in.op) {
        case OP_JP: case OP_JR: case OP_JRL: case OP_CALL: case OP_CALR:
          if (in.a.kind == K_IMM) push_wl((uint32_t)in.a.val);
          break;
        case OP_DJNZ: push_wl(nx + (uint32_t)in.b.val); break;
        default: break;
      }
      if (is_term(&in)) {
        if (falls_through(&in)) { lead[nx] = 1; push_wl(nx); }
        break;
      }
      pc = nx;
    }
  }

  /* emission */
  if (!outdir) return 2;
  for (uint32_t a = 0; a < 0x1000000; a++) if (lead[a] && seen[a] == 1) emit_block(a);
  if (out) fclose(out);
  char path[512]; snprintf(path, sizeof path, "%s/%s_table.c", outdir, tag);
  FILE *t = fopen(path, "wb"); if (!t) { perror(path); return 2; }
  fprintf(t, "/* generated */\n#include \"t900_rt.h\"\n");
  for (size_t k = 0; k < nblk; k++) fprintf(t, "uint32_t b_%06X(t900_cpu *c);\n", blks[k].addr);
  fprintf(t, "const rt_block %s_blocks[] = {\n", tag);
  for (size_t k = 0; k < nblk; k++) fprintf(t, "  {0x%06Xu, %u, b_%06X},\n", blks[k].addr, blks[k].ninsn, blks[k].addr);
  fprintf(t, "};\nconst size_t %s_nblocks = %zu;\n", tag, nblk);
  fclose(t);
  printf("%s: %zu blocks, %zu instructions (%zu native, %zu via interpreter helper), %zu undefined\n", tag, st_blocks, st_insn, st_native, st_fallback, undef);
  for (int o = 0; o < OP__COUNT; o++) if (fb_count[o]) printf("  helper %-6s %zu\n", t900_op_name[o], fb_count[o]);
  return 0;
}
