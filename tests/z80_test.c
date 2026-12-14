/* Z80 core checks: results, flags, interrupts and T-state counts for hand-assembled sequences. */
#include "../src/hw/z80.h"
#include <stdio.h>
#include <string.h>

static uint8_t mem[65536]; static uint8_t last_out_val; static uint16_t last_out_port;
uint8_t z80_bus_r8(uint16_t a) { return mem[a]; }
void z80_bus_w8(uint16_t a, uint8_t v) { mem[a] = v; }
uint8_t z80_bus_in(uint16_t p) { (void)p; return 0x5A; }
void z80_bus_out(uint16_t p, uint8_t v) { last_out_port = p; last_out_val = v; }

static int checks, fails;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static z80_cpu cpu;
static int run(const uint8_t *code, int n, int steps) {
  memset(mem, 0, sizeof mem); memcpy(mem, code, (size_t)n);
  z80_reset(&cpu); cpu.sp = 0xF000; cpu.pc = 0; cpu.f = 0;
  int t = 0; for (int i = 0; i < steps; i++) t += z80_step(&cpu);
  return t;
}
#define RUN(steps, ...) ({ const uint8_t c_[] = { __VA_ARGS__ }; run(c_, (int)sizeof c_, steps); })
#define A cpu.r[7]
#define F cpu.f

int main(void) {
  int t;
  t = RUN(1, 0x3E, 0x12);                 CHECK(A == 0x12 && t == 7, "LD A,n");
  t = RUN(2, 0x3E, 0xFF, 0x3C);           CHECK(A == 0 && (F & Z80_Z) && (F & Z80_H) && !(F & Z80_N) && t == 11, "INC A wrap f=%02X", F);
  RUN(2, 0x3E, 0x7F, 0x3C);               CHECK(A == 0x80 && (F & Z80_P) && (F & Z80_S), "INC A overflow");
  RUN(2, 0x3E, 0x80, 0x3D);               CHECK(A == 0x7F && (F & Z80_P) && (F & Z80_N) && (F & Z80_H), "DEC A overflow");
  RUN(2, 0x3E, 0xF0, 0xC6, 0x20);         CHECK(A == 0x10 && (F & Z80_C) && !(F & Z80_Z), "ADD A,n carry");
  RUN(2, 0x3E, 0x10, 0xD6, 0x20);         CHECK(A == 0xF0 && (F & Z80_C) && (F & Z80_N) && (F & Z80_S), "SUB n borrow");
  RUN(3, 0x37, 0x3E, 0x01, 0xCE, 0x01);   CHECK(A == 3 || A == 2, "ADC A,n");
  RUN(3, 0x3E, 0x01, 0x37, 0xCE, 0x01);   CHECK(A == 3, "ADC A,n with carry A=%d", A);
  RUN(2, 0x3E, 0x44, 0xFE, 0x44);         CHECK(A == 0x44 && (F & Z80_Z) && (F & Z80_N), "CP n");
  RUN(2, 0x3E, 0x0F, 0xE6, 0xF0);         CHECK(A == 0 && (F & Z80_Z) && (F & Z80_H) && (F & Z80_P), "AND n");
  RUN(2, 0x3E, 0x03, 0xEE, 0x01);         CHECK(A == 2 && !(F & Z80_P), "XOR n f=%02X", F);
  RUN(3, 0x3E, 0x15, 0xC6, 0x27, 0x27);   CHECK(A == 0x42, "DAA add %02X", A);
  RUN(3, 0x3E, 0x42, 0xD6, 0x15, 0x27);   CHECK(A == 0x27, "DAA sub %02X", A);
  RUN(3, 0x3E, 0x99, 0xC6, 0x01, 0x27);   CHECK(A == 0 && (F & Z80_C) && (F & Z80_Z), "DAA 99+1");
  t = RUN(1, 0x21, 0x34, 0x12);           CHECK(Z80_HL(&cpu) == 0x1234 && t == 10, "LD HL,nn");
  t = RUN(3, 0x21, 0xFF, 0xFF, 0x01, 0x01, 0x00, 0x09); CHECK(Z80_HL(&cpu) == 0, "ADD HL,BC");
  RUN(4, 0x21, 0xFF, 0xFF, 0x01, 0x01, 0x00, 0x09); CHECK(Z80_HL(&cpu) == 0 && (F & Z80_C) && (F & Z80_H), "ADD HL,BC carry f=%02X", F);
  RUN(3, 0x21, 0x00, 0x80, 0x01, 0x00, 0x00, 0xED, 0x42); CHECK(Z80_HL(&cpu) == 0x8000 && (F & Z80_S), "SBC HL,BC");
  RUN(2, 0x01, 0xFF, 0xFF, 0x03);         CHECK(Z80_BC(&cpu) == 0, "INC BC wrap");
  RUN(2, 0x3E, 0xAB, 0x32, 0x00, 0x80);   CHECK(mem[0x8000] == 0xAB, "LD (nn),A");
  RUN(2, 0x21, 0x00, 0x80, 0x36, 0x77);   CHECK(mem[0x8000] == 0x77, "LD (HL),n");
  RUN(3, 0x21, 0x00, 0x80, 0x36, 0x77, 0x34); CHECK(mem[0x8000] == 0x78, "INC (HL)");
  t = RUN(3, 0x01, 0x34, 0x12, 0xC5, 0xD1); CHECK(Z80_DE(&cpu) == 0x1234 && cpu.sp == 0xF000, "PUSH/POP");
  t = RUN(1, 0x18, 0x02);                 CHECK(cpu.pc == 4 && t == 12, "JR d t=%d", t);
  t = RUN(1, 0x20, 0x02);                 CHECK(cpu.pc == 4 && t == 12, "JR NZ taken");
  t = RUN(2, 0xAF, 0x20, 0x02);           CHECK(cpu.pc == 3 && t == 4 + 7, "JR NZ not taken");
  RUN(30, 0x3E, 0x00, 0x06, 0x03, 0x10, 0xFE, 0x3C);  CHECK(cpu.r[0] == 0 && A == 1, "DJNZ loop b=%d a=%d", cpu.r[0], A);
  t = RUN(1, 0xCD, 0x10, 0x00);           CHECK(cpu.pc == 0x10 && t == 17 && mem[0xEFFE] == 3, "CALL");
  { uint8_t c[0x20] = { 0xCD, 0x10, 0x00, 0x3E, 0x99 }; c[0x10] = 0xC9; run(c, sizeof c, 2); CHECK(cpu.pc == 3 && cpu.sp == 0xF000, "RET"); }
  t = RUN(1, 0xC7);                       CHECK(cpu.pc == 0 && t == 11 && mem[0xEFFE] == 1, "RST 0");
  /* rotates / CB */
  RUN(2, 0x3E, 0x81, 0x07);               CHECK(A == 0x03 && (F & Z80_C), "RLCA");
  RUN(2, 0x06, 0x81, 0xCB, 0x00);         CHECK(cpu.r[0] == 0x03 && (F & Z80_C), "RLC B");
  RUN(2, 0x06, 0x81, 0xCB, 0x38);         CHECK(cpu.r[0] == 0x40 && (F & Z80_C), "SRL B");
  RUN(2, 0x06, 0x81, 0xCB, 0x28);         CHECK(cpu.r[0] == 0xC0 && (F & Z80_C), "SRA B");
  RUN(2, 0x06, 0x00, 0xCB, 0xF8);         CHECK(cpu.r[0] == 0x80, "SET 7,B");
  RUN(2, 0x06, 0xFF, 0xCB, 0xB8);         CHECK(cpu.r[0] == 0x7F, "RES 7,B");
  RUN(2, 0x06, 0x01, 0xCB, 0x40);         CHECK(!(F & Z80_Z) && (F & Z80_H), "BIT 0,B set");
  RUN(2, 0x06, 0x01, 0xCB, 0x48);         CHECK((F & Z80_Z) && (F & Z80_P), "BIT 1,B clear");
  t = RUN(3, 0x21, 0x00, 0x80, 0xCB, 0xC6); CHECK(mem[0x8000] == 1, "SET 0,(HL)");
  t = RUN(1, 0xCB, 0x00);                 CHECK(t == 8, "CB reg t=%d", t);
  t = RUN(2, 0x21, 0x00, 0x80);           t = RUN(1, 0xCB, 0x06); CHECK(t == 15, "CB (HL) t=%d", t);
  /* IX/IY */
  t = RUN(1, 0xDD, 0x21, 0x00, 0x90);     CHECK(cpu.ix == 0x9000 && t == 14, "LD IX,nn t=%d", t);
  { uint8_t c[] = { 0xDD, 0x21, 0x00, 0x90, 0xDD, 0x36, 0x05, 0x42, 0xDD, 0x7E, 0x05, 0xFD, 0x21, 0x10, 0x90, 0xFD, 0x36, 0xFF, 0x33 };
    t = run(c, sizeof c, 6); CHECK(cpu.ix == 0x9000 && mem[0x9005] == 0x42 && A == 0x42 && mem[0x900F] == 0x33, "IX/IY displacement"); }
  { uint8_t c[] = { 0xDD, 0x21, 0x00, 0x90, 0xDD, 0x36, 0x05, 0x42 }; run(c, sizeof c, 2); }
  t = RUN(2, 0xDD, 0x21, 0x00, 0x90); t = RUN(1, 0xDD, 0x7E, 0x05); CHECK(t == 19, "LD A,(IX+d) t=%d", t);
  { uint8_t c[] = { 0xDD, 0x21, 0x00, 0x90, 0xDD, 0xCB, 0x02, 0xC6 }; run(c, sizeof c, 2); CHECK(mem[0x9002] == 1, "SET 0,(IX+2)"); }
  { uint8_t c[] = { 0xDD, 0xCB, 0x02, 0xC6 }; t = run(c, sizeof c, 1); CHECK(t == 23, "DDCB t=%d", t); }
  { uint8_t c[] = { 0xDD, 0x21, 0x34, 0x12, 0xDD, 0x44 }; run(c, sizeof c, 2); CHECK(cpu.r[0] == 0x12, "LD B,IXH"); }
  /* ED */
  RUN(2, 0x3E, 0x01, 0xED, 0x44);         CHECK(A == 0xFF && (F & Z80_C) && (F & Z80_N), "NEG");
  RUN(1, 0xED, 0x56);                     CHECK(cpu.im == 1, "IM 1");
  RUN(1, 0xED, 0x5E);                     CHECK(cpu.im == 2, "IM 2");
  RUN(3, 0x21, 0x00, 0x80, 0xED, 0x73, 0x10, 0x90); CHECK(mem[0x9010] == 0x00 && mem[0x9011] == 0xF0, "LD (nn),SP %02X%02X", mem[0x9011], mem[0x9010]);
  RUN(4, 0x3E, 0x12, 0x21, 0x00, 0x80, 0x36, 0x34, 0xED, 0x6F); CHECK(A == 0x13 && mem[0x8000] == 0x42, "RLD");
  RUN(4, 0x3E, 0x12, 0x21, 0x00, 0x80, 0x36, 0x34, 0xED, 0x67); CHECK(A == 0x14 && mem[0x8000] == 0x23, "RRD A=%02X m=%02X", A, mem[0x8000]);
  { uint8_t c[] = { 0x21, 0x00, 0x80, 0x11, 0x00, 0x81, 0x01, 0x04, 0x00, 0xED, 0xB0 }; memset(mem, 0, 1); 
    memset(mem, 0, sizeof mem); memcpy(mem, c, sizeof c); for (int i = 0; i < 4; i++) mem[0x8000 + i] = (uint8_t)(i + 1);
    z80_reset(&cpu); cpu.sp = 0xF000; int tt = 0; for (int i = 0; i < 7; i++) tt += z80_step(&cpu);
    CHECK(mem[0x8100] == 1 && mem[0x8103] == 4 && Z80_BC(&cpu) == 0 && !(F & Z80_P), "LDIR");
    CHECK(tt == 10 + 10 + 10 + 21 * 3 + 16, "LDIR t=%d", tt); }
  { uint8_t c[] = { 0x21, 0x00, 0x80, 0x01, 0x05, 0x00, 0x3E, 0x03, 0xED, 0xB1 };
    memset(mem, 0, sizeof mem); memcpy(mem, c, sizeof c); mem[0x8002] = 3;
    z80_reset(&cpu); cpu.sp = 0xF000; for (int i = 0; i < 6; i++) z80_step(&cpu);
    CHECK((F & Z80_Z) && Z80_BC(&cpu) == 2 && Z80_HL(&cpu) == 0x8003, "CPIR bc=%d hl=%04X", Z80_BC(&cpu), Z80_HL(&cpu)); }
  /* misc */
  RUN(4, 0x21, 0x34, 0x12, 0x11, 0x78, 0x56, 0xEB); CHECK(Z80_HL(&cpu) == 0x5678 && Z80_DE(&cpu) == 0x1234, "EX DE,HL");
  RUN(3, 0x3E, 0x11, 0x08, 0x3E, 0x22); CHECK(A == 0x22, "EX AF,AF'");
  RUN(5, 0x01, 0x11, 0x11, 0xD9, 0x01, 0x22, 0x22, 0xD9); CHECK(Z80_BC(&cpu) == 0x1111, "EXX");
  RUN(2, 0x3E, 0x0F, 0x2F);               CHECK(A == 0xF0 && (F & Z80_H) && (F & Z80_N), "CPL");
  RUN(2, 0x37, 0x3F);                     CHECK(!(F & Z80_C) && (F & Z80_H), "SCF/CCF");
  t = RUN(1, 0x76);                       CHECK(cpu.halted && t == 4, "HALT");
  { uint8_t c[] = { 0xDB, 0x00 }; run(c, 2, 1); CHECK(A == 0x5A, "IN A,(n)"); }
  { uint8_t c[] = { 0x3E, 0x77, 0xD3, 0x10 }; run(c, 4, 2); CHECK(last_out_val == 0x77 && last_out_port == 0x7710, "OUT (n),A port=%04X", last_out_port); }
  { uint8_t c[] = { 0xE3 }; memset(mem, 0, sizeof mem); memcpy(mem, c, 1); mem[0xF000] = 0x34; mem[0xF001] = 0x12;
    z80_reset(&cpu); cpu.sp = 0xF000; cpu.r[4] = 0xAB; cpu.r[5] = 0xCD; t = z80_step(&cpu);
    CHECK(Z80_HL(&cpu) == 0x1234 && mem[0xF000] == 0xCD && mem[0xF001] == 0xAB && t == 19, "EX (SP),HL"); }
  /* interrupts */
  { uint8_t c[] = { 0xFB, 0x00, 0x00, 0x00 };   /* EI; NOP; NOP */
    memset(mem, 0, sizeof mem); memcpy(mem, c, sizeof c); z80_reset(&cpu); cpu.sp = 0xF000; cpu.im = 1; cpu.irq = 1;
    z80_step(&cpu); CHECK(cpu.iff1 == 0, "EI delay");
    z80_step(&cpu); CHECK(cpu.iff1 == 1 && cpu.pc == 2, "EI takes effect after next instruction");
    t = z80_step(&cpu); CHECK(cpu.pc == 0x38 && t == 13 && cpu.iff1 == 0 && mem[0xEFFE] == 2, "IM1 irq pc=%04X t=%d", cpu.pc, t); }
  { memset(mem, 0, sizeof mem); z80_reset(&cpu); cpu.sp = 0xF000; cpu.iff1 = 1; cpu.nmi = 1; t = z80_step(&cpu);
    CHECK(cpu.pc == 0x66 && t == 11 && cpu.iff1 == 0 && cpu.iff2 == 1, "NMI"); }
  { memset(mem, 0, sizeof mem); mem[0] = 0x76; mem[0x66] = 0xED; mem[0x67] = 0x45; z80_reset(&cpu); cpu.sp = 0xF000; cpu.iff1 = 1;
    z80_step(&cpu); CHECK(cpu.halted, "halted"); cpu.nmi = 1; z80_step(&cpu); CHECK(!cpu.halted && cpu.pc == 0x66, "NMI releases HALT");
    t = z80_step(&cpu); CHECK(cpu.pc == 1 && cpu.iff1 == 1 && t == 14, "RETN restores IFF1 pc=%04X t=%d", cpu.pc, t); }
  { memset(mem, 0, sizeof mem); z80_reset(&cpu); cpu.sp = 0xF000; cpu.iff1 = 1; cpu.im = 2; cpu.i = 0x80; mem[0x80FF] = 0x00; mem[0x8100] = 0x90; cpu.irq = 1;
    t = z80_step(&cpu); CHECK(cpu.pc == 0x9000 && t == 19, "IM2 pc=%04X", cpu.pc); }
  printf("%d checks, %d failures\n", checks, fails);
  return fails != 0;
}
