/* TLCS-900/H core: state, decoded-instruction model, API. */
#ifndef T900_H
#define T900_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* ---- flags (F register / SR low byte) ---- */
#define FL_C 0x01
#define FL_N 0x02
#define FL_V 0x04
#define FL_H 0x10
#define FL_Z 0x40
#define FL_S 0x80

/* ---- opcodes ---- */
#define T900_OPS(X) \
 X(UNDEF) X(NOP) X(NORMAL) X(PUSH_SR) X(POP_SR) X(MAX) X(HALT) X(EI) X(RETI) \
 X(LD) X(PUSH) X(POP) X(LDA) X(LDAR) X(EX) X(MIRR) X(LDX) \
 X(LDI) X(LDIR) X(LDD) X(LDDR) X(CPI) X(CPIR) X(CPD) X(CPDR) \
 X(ADD) X(ADC) X(SUB) X(SBC) X(CP) X(AND) X(OR) X(XOR) \
 X(INC) X(DEC) X(NEG) X(CPL) X(EXTZ) X(EXTS) X(DAA) X(PAA) \
 X(MUL) X(MULS) X(DIV) X(DIVS) X(MULA) \
 X(MINC1) X(MINC2) X(MINC4) X(MDEC1) X(MDEC2) X(MDEC4) \
 X(RCF) X(SCF) X(CCF) X(ZCF) \
 X(BIT) X(RES) X(SET) X(CHG) X(TSET) \
 X(ANDCF) X(ORCF) X(XORCF) X(LDCF) X(STCF) X(BS1F) X(BS1B) \
 X(RLC) X(RRC) X(RL) X(RR) X(SLA) X(SRA) X(SLL) X(SRL) X(RLD) X(RRD) \
 X(JP) X(JR) X(JRL) X(CALL) X(CALR) X(DJNZ) X(RET) X(RETD) X(SWI) \
 X(LINK) X(UNLK) X(LDC) X(LDF) X(INCF) X(DECF) X(SCC) \
 X(PUSH_A) X(POP_A) X(PUSH_F) X(POP_F) X(EX_FF)

typedef enum {
#define X(n) OP_##n,
  T900_OPS(X)
#undef X
  OP__COUNT
} t900_op;

extern const char *const t900_op_name[OP__COUNT];

/* ---- operands ---- */
typedef enum {
  K_NONE = 0,
  K_REG,   /* register, full register code in .reg, width in .size */
  K_IMM,   /* immediate .val */
  K_MEM,   /* memory operand, see mmode */
  K_CR,    /* control register code in .reg */
} t900_kind;

typedef enum {
  M_ABS,      /* (val)                     */
  M_R,        /* (r32)                     */
  M_R_D,      /* (r32 + sval)              */
  M_R_R8,     /* (r32 + s8 reg)            */
  M_R_R16,    /* (r32 + s16 reg)           */
  M_PREDEC,   /* (-r32) step in .step      */
  M_POSTINC,  /* (r32+) step in .step      */
  M_PCREL,    /* (PC_after_disp + sval)    */
} t900_mmode;

typedef struct {
  uint8_t kind;    /* t900_kind */
  uint8_t size;    /* operand width in bytes: 1,2,4 */
  uint8_t reg;     /* register / control-register code */
  uint8_t mmode;   /* t900_mmode */
  uint8_t mreg;    /* base register code (32-bit) */
  uint8_t mreg2;   /* index register code */
  uint8_t step;    /* pre-dec / post-inc step */
  int32_t val;     /* immediate / displacement / absolute address */
  uint8_t aux;     /* K_IMM: 1 = coded inside opcode (#3), 2 = short-opcode R,#; K_REG: 1 = register coded in opcode;
                      K_MEM: addressing-mode state adder */
} t900_opd;

typedef struct {
  uint8_t  op;     /* t900_op */
  uint8_t  size;   /* operation size in bytes (1,2,4) */
  uint8_t  len;    /* total length in bytes */
  uint8_t  cc;     /* condition code (JP/JR/CALL/RET/SCC), 8 = always */
  uint32_t pc;     /* address of first byte */
  t900_opd a;      /* destination / first operand */
  t900_opd b;      /* source / second operand */
  t900_opd c;      /* count / bit number / third operand */
  uint8_t  xr;     /* register operand coded with extension byte (C7/D7/E7) */
  uint8_t  cycles; /* base states per reference instruction list (taken-branch / repeat deltas applied by executor) */
} t900_insn;

/* ---- CPU state ---- */
typedef struct {
  uint32_t bank[4][4];     /* XWA XBC XDE XHL for banks 0..3 */
  uint32_t x[4];           /* XIX XIY XIZ XSP */
  uint32_t pc;
  uint8_t  f, fa;          /* F, F' */
  uint8_t  rfp;            /* current register bank 0..3 */
  uint8_t  iff;            /* interrupt mask level 0..7 */
  uint8_t  sysm;
  uint16_t intnest;
  uint32_t dmas[4], dmad[4];
  uint16_t dmac[4];
  uint8_t  dmam[4];
  bool     halted;
  bool     irq_inhibit;    /* EI/RETI shadow */
  uint64_t cycles;         /* elapsed states */
} t900_cpu;

/* ---- bus (provided by the system / test harness) ---- */
uint8_t  bus_r8 (uint32_t a);
uint16_t bus_r16(uint32_t a);
uint32_t bus_r32(uint32_t a);
void     bus_w8 (uint32_t a, uint8_t v);
void     bus_w16(uint32_t a, uint16_t v);
void     bus_w32(uint32_t a, uint32_t v);
uint8_t  bus_fetch8(uint32_t a);   /* instruction fetch (no side effects) */

/* ---- API ---- */
bool     t900_decode(uint32_t pc, t900_insn *out);        /* false => undefined */
/* Instructions that end a basic block (shared by the lifter and the interpreter-mode scheduler). */
static inline int t900_is_term(const t900_insn *i) {
  switch (i->op) {
    case OP_JP: case OP_JR: case OP_JRL: case OP_CALL: case OP_CALR: case OP_DJNZ:
    case OP_RET: case OP_RETD: case OP_RETI: case OP_SWI: case OP_HALT:
    case OP_LDIR: case OP_LDDR: case OP_CPIR: case OP_CPDR: return 1;
    default: return 0;
  }
}
int      t900_disasm(const t900_insn *i, char *buf, size_t n);
void     t900_reset(t900_cpu *c);
int      t900_step(t900_cpu *c);                          /* returns states consumed */
void     t900_exec(t900_cpu *c, const t900_insn *i);      /* execute one decoded insn */
bool     t900_cond(const t900_cpu *c, int cc);
uint16_t t900_get_sr(const t900_cpu *c);
void     t900_set_sr(t900_cpu *c, uint16_t sr);
void     t900_interrupt(t900_cpu *c, uint32_t vector_addr, int level);
void     t900_swi(t900_cpu *c, int n);                    /* frame + vector + 19 states */
void     t900_swi_core(t900_cpu *c, int n);               /* frame + vector only */

/* register access by full register code */
uint8_t *t900_regp(t900_cpu *c, uint8_t code);
uint32_t t900_reg_get(t900_cpu *c, uint8_t code, int size);
void     t900_reg_set(t900_cpu *c, uint8_t code, int size, uint32_t v);

/* hooks implemented by the system layer */
extern void (*t900_swi1_hook)(t900_cpu *c);
extern void (*t900_undef_hook)(t900_cpu *c, uint32_t pc);   /* may be NULL */
void     t900_on_halt(t900_cpu *c);           /* system: HALT executed */

#endif
