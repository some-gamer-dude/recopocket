/* Known-answer tests: each case is a worked example from the CPU instruction reference. */
#include "../src/core/t900.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static uint8_t mem[1 << 24];
uint8_t  bus_fetch8(uint32_t a) { return mem[a & 0xFFFFFF]; }
uint8_t  bus_r8 (uint32_t a) { return mem[a & 0xFFFFFF]; }
uint16_t bus_r16(uint32_t a) { return (uint16_t)(bus_r8(a) | bus_r8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { return bus_r16(a) | (uint32_t)bus_r16(a + 2) << 16; }
void bus_w8 (uint32_t a, uint8_t v)  { mem[a & 0xFFFFFF] = v; }
void bus_w16(uint32_t a, uint16_t v) { bus_w8(a, (uint8_t)v); bus_w8(a + 1, v >> 8); }
void bus_w32(uint32_t a, uint32_t v) { bus_w16(a, (uint16_t)v); bus_w16(a + 2, v >> 16); }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

static t900_cpu cpu;
static int fails, total;
static const char *cur;

#define CHK(cond) do { total++; if (!(cond)) { fails++; printf("FAIL %s: %s (line %d)\n", cur, #cond, __LINE__); } } while (0)
#define CHKEQ(got, want) do { total++; uint32_t g_ = (uint32_t)(got), w_ = (uint32_t)(want); if (g_ != w_) { fails++; printf("FAIL %s: %s = %X, expected %X (line %d)\n", cur, #got, g_, w_, __LINE__); } } while (0)

static void setup(const char *name, uint32_t pc, const uint8_t *code, int n) {
  cur = name;
  memset(&cpu, 0, sizeof cpu);
  cpu.sysm = 1; cpu.iff = 7;
  cpu.x[3] = 0x100;
  memcpy(mem + pc, code, n);
  cpu.pc = pc;
}
#define CODE(...) (const uint8_t[]){ __VA_ARGS__ }, (int)sizeof((const uint8_t[]){ __VA_ARGS__ })
#define R32(code, v) t900_reg_set(&cpu, code, 4, v)
#define R16(code, v) t900_reg_set(&cpu, code, 2, v)
#define R8(code, v)  t900_reg_set(&cpu, code, 1, v)
#define G32(code) t900_reg_get(&cpu, code, 4)
#define G16(code) t900_reg_get(&cpu, code, 2)
#define G8(code)  t900_reg_get(&cpu, code, 1)
enum { XWA = 0xE0, XBC = 0xE4, XDE = 0xE8, XHL = 0xEC, XIX = 0xF0, XIY = 0xF4, XIZ = 0xF8, XSP = 0xFC };
#define A_ 0xE0
#define STEP() t900_step(&cpu)

int main(void) {
  /* ADC HL,IX */  setup("ADC", 0x1000, CODE(0xDC, 0x93)); R16(XHL, 0x2000); R16(XIX, 0x3456); cpu.f = FL_C; STEP(); CHKEQ(G16(XHL), 0x5457);
  setup("ADD", 0x1000, CODE(0xDC, 0x83)); R16(XHL, 0x2000); R16(XIX, 0x3456); STEP(); CHKEQ(G16(XHL), 0x5456);
  setup("AND", 0x1000, CODE(0xDC, 0xC3)); R16(XHL, 0x7350); R16(XIX, 0x3456); STEP(); CHKEQ(G16(XHL), 0x3050); CHK(cpu.f & FL_H); CHK(!(cpu.f & (FL_N | FL_C)));
  setup("OR", 0x1000, CODE(0xDC, 0xE3)); R16(XHL, 0x7350); R16(XIX, 0x3456); STEP(); CHKEQ(G16(XHL), 0x7756); CHK(!(cpu.f & FL_H));
  setup("XOR", 0x1000, CODE(0xDC, 0xD3)); R16(XHL, 0x7350); R16(XIX, 0x3456); STEP(); CHKEQ(G16(XHL), 0x4706);
  setup("SUB", 0x1000, CODE(0xDC, 0xA3)); R16(XHL, 0x7654); R16(XIX, 0x5000); STEP(); CHKEQ(G16(XHL), 0x2654); CHK(cpu.f & FL_N);
  setup("SBC", 0x1000, CODE(0xDC, 0xB3)); R16(XHL, 0x7654); R16(XIX, 0x5000); cpu.f = FL_C; STEP(); CHKEQ(G16(XHL), 0x2653);
  setup("CP", 0x1000, CODE(0xDC, 0xF3)); R16(XHL, 0x1234); R16(XIX, 0x1234); STEP(); CHKEQ(G16(XHL), 0x1234); CHK(cpu.f & FL_Z); CHK(cpu.f & FL_N); CHK(!(cpu.f & (FL_S | FL_H | FL_V | FL_C)));
  /* ANDCF 6,(100H) */ setup("ANDCF", 0x1000, CODE(0xF1, 0x00, 0x01, 0x86)); mem[0x100] = 0x40; cpu.f = FL_C; STEP(); CHK(cpu.f & FL_C);
  setup("ORCF", 0x1000, CODE(0xF1, 0x00, 0x01, 0x8E)); mem[0x100] = 0x40; cpu.f = 0; STEP(); CHK(cpu.f & FL_C);
  setup("XORCF", 0x1000, CODE(0xF1, 0x00, 0x01, 0x96)); mem[0x100] = 0x40; cpu.f = FL_C; STEP(); CHK(!(cpu.f & FL_C));
  setup("LDCF", 0x1000, CODE(0xF1, 0x00, 0x01, 0x9E)); mem[0x100] = 0x40; cpu.f = 0; STEP(); CHK(cpu.f & FL_C);
  setup("STCF", 0x1000, CODE(0xF1, 0x00, 0x01, 0xA5)); mem[0x100] = 0; cpu.f = FL_C; STEP(); CHKEQ(mem[0x100], 0x20);
  setup("BIT", 0x1000, CODE(0xF1, 0x00, 0x01, 0xCD)); mem[0x100] = 0x20; STEP(); CHK(!(cpu.f & FL_Z)); CHK(cpu.f & FL_H);
  setup("TSET", 0x1000, CODE(0xF1, 0x00, 0x01, 0xAB)); mem[0x100] = 0x20; STEP(); CHK(cpu.f & FL_Z); CHKEQ(mem[0x100], 0x28);
  setup("RES", 0x1000, CODE(0xF1, 0x00, 0x01, 0xB5)); mem[0x100] = 0x27 | 0x20; STEP(); CHKEQ(mem[0x100], 0x07);
  setup("SET", 0x1000, CODE(0xF1, 0x00, 0x01, 0xBD)); mem[0x100] = 0; STEP(); CHKEQ(mem[0x100], 0x20);
  setup("CHG", 0x1000, CODE(0xF1, 0x00, 0x01, 0xC5)); mem[0x100] = 0x27; STEP(); CHKEQ(mem[0x100], 0x07);
  /* BS1B / BS1F A,IX */
  setup("BS1B", 0x1000, CODE(0xDC, 0x0F)); R16(XIX, 0x1200); STEP(); CHKEQ(G8(A_), 0x0C); CHK(!(cpu.f & FL_V));
  setup("BS1F", 0x1000, CODE(0xDC, 0x0E)); R16(XIX, 0x1200); STEP(); CHKEQ(G8(A_), 0x09);
  setup("BS1F0", 0x1000, CODE(0xDC, 0x0E)); R16(XIX, 0); STEP(); CHK(cpu.f & FL_V);
  /* CALL 9000H at 8000H */ setup("CALL", 0x8000, CODE(0x1D, 0x00, 0x90, 0x00)); cpu.x[3] = 0x100; STEP(); CHKEQ(cpu.pc, 0x9000); CHKEQ(cpu.x[3], 0xFC); CHKEQ(bus_r32(0xFC), 0x8004);
  /* CPD A,(XIX-) */ setup("CPD", 0x1000, CODE(0x84, 0x16)); R32(XIX, 0x123456); R16(XBC, 0x200); STEP(); CHKEQ(G32(XIX), 0x123455); CHKEQ(G16(XBC), 0x1FF); CHK(cpu.f & FL_V); CHK(cpu.f & FL_N);
  setup("CPI", 0x1000, CODE(0x84, 0x14)); R32(XIX, 0x123456); R16(XBC, 0x200); STEP(); CHKEQ(G32(XIX), 0x123457); CHKEQ(G16(XBC), 0x1FF);
  setup("CPIR", 0x1000, CODE(0x84, 0x15)); R32(XIX, 0x123456); R16(XBC, 0x200); R8(A_, 0x33); mem[0x123456] = 0x11; mem[0x123457] = 0x22; mem[0x123458] = 0x33;
  for (int k = 0; k < 10 && cpu.pc == 0x1000; k++) STEP(); CHKEQ(G32(XIX), 0x123459); CHKEQ(G16(XBC), 0x1FD); CHK(cpu.f & FL_Z);
  setup("CPDR", 0x1000, CODE(0x84, 0x17)); R32(XIX, 0x123456); R16(XBC, 3); R8(A_, 0x55); mem[0x123456] = 0x11; mem[0x123455] = 0x22; mem[0x123454] = 0x33;
  for (int k = 0; k < 10 && cpu.pc == 0x1000; k++) STEP(); CHKEQ(G32(XIX), 0x123453); CHKEQ(G16(XBC), 0); CHK(!(cpu.f & FL_V));
  /* CPL WA */ setup("CPL", 0x1000, CODE(0xD8, 0x06)); R16(XWA, 0x1234); STEP(); CHKEQ(G16(XWA), 0xEDCB); CHK((cpu.f & (FL_H | FL_N)) == (FL_H | FL_N));
  /* DAA */ setup("DAA", 0x1000, CODE(0xCA, 0x81, 0xC9, 0x10)); R8(A_, 0x59); R8(0xE5, 0x13); STEP(); STEP(); CHKEQ(G8(A_), 0x72);
  /* DEC 4,HL */ setup("DEC", 0x1000, CODE(0xDB, 0x6C)); R16(XHL, 0x5678); cpu.f = FL_Z | FL_C; STEP(); CHKEQ(G16(XHL), 0x5674); CHKEQ(cpu.f, FL_Z | FL_C);
  setup("INC", 0x1000, CODE(0xDB, 0x65)); R16(XHL, 0x1239); STEP(); CHKEQ(G16(XHL), 0x123E);
  /* DIV XIX,IY ; DIVS */ setup("DIV", 0x1000, CODE(0xDD, 0x54)); R32(XIX, 0x12345678); R16(XIY, 0x89AB); STEP(); CHKEQ(G32(XIX), 0x0FDA21DA); CHK(!(cpu.f & FL_V));
  setup("DIVS", 0x1000, CODE(0xDD, 0x5C)); R32(XIX, 0x12345678); R16(XIY, 0x89AB); STEP(); CHKEQ(G32(XIX), 0x16EED89E);
  setup("DIV0", 0x1000, CODE(0xDD, 0x54)); R32(XIX, 0x12345678); R16(XIY, 0); STEP(); CHK(cpu.f & FL_V);
  /* MUL XIX,IY ; MULS */ setup("MUL", 0x1000, CODE(0xDD, 0x44)); R16(XIX, 0x1234); R16(XIY, 0x89AB); STEP(); CHKEQ(G32(XIX), 0x09C9FCBC);
  setup("MULS", 0x1000, CODE(0xDD, 0x4C)); R16(XIX, 0x1234); R16(XIY, 0x89AB); STEP(); CHKEQ(G32(XIX), 0xF795FCBC);
  /* EXTZ HL */ setup("EXTZ", 0x1000, CODE(0xDB, 0x12)); R16(XHL, 0x6789); STEP(); CHKEQ(G16(XHL), 0x0089);
  setup("EXTS", 0x1000, CODE(0xDB, 0x13)); R16(XHL, 0x6789); STEP(); CHKEQ(G16(XHL), 0xFF89);
  /* LDA XIX,XIY+33H */ setup("LDA", 0x1000, CODE(0xBD, 0x33, 0x34)); R32(XIY, 0x123456); STEP(); CHKEQ(G32(XIX), 0x123489);
  /* LDAR XIX,$+4+d16 */ setup("LDAR", 0x1000, CODE(0xF3, 0x13, 0x41, 0x13, 0x34)); STEP(); CHKEQ(G32(XIX), 0x2345);
  /* LDD / LDI / LDIR / LDDR */
  setup("LDD", 0x1000, CODE(0x85, 0x12)); R32(XIX, 0x123456); R32(XIY, 0x335577); R16(XBC, 0x700); mem[0x335577] = 0x5A; STEP(); CHKEQ(mem[0x123456], 0x5A); CHKEQ(G32(XIX), 0x123455); CHKEQ(G32(XIY), 0x335576); CHKEQ(G16(XBC), 0x6FF);
  setup("LDI", 0x1000, CODE(0x85, 0x10)); R32(XIX, 0x123456); R32(XIY, 0x335577); R16(XBC, 0x700); STEP(); CHKEQ(G32(XIX), 0x123457); CHKEQ(G32(XIY), 0x335578); CHKEQ(G16(XBC), 0x6FF);
  setup("LDIR", 0x1000, CODE(0x85, 0x11)); R32(XIX, 0x123456); R32(XIY, 0x335577); R16(XBC, 3); mem[0x335577] = 1; mem[0x335578] = 2; mem[0x335579] = 3;
  for (int k = 0; k < 10 && cpu.pc == 0x1000; k++) STEP(); CHKEQ(G32(XIX), 0x123459); CHKEQ(G32(XIY), 0x33557A); CHKEQ(G16(XBC), 0); CHKEQ(mem[0x123458], 3); CHK(!(cpu.f & FL_V));
  setup("LDDR", 0x1000, CODE(0x85, 0x13)); R32(XIX, 0x123456); R32(XIY, 0x335577); R16(XBC, 3); mem[0x335577] = 1; mem[0x335576] = 2; mem[0x335575] = 3;
  for (int k = 0; k < 10 && cpu.pc == 0x1000; k++) STEP(); CHKEQ(G32(XIX), 0x123453); CHKEQ(G32(XIY), 0x335574); CHKEQ(mem[0x123454], 3);
  /* LINK / UNLK */ setup("LINK", 0x1000, CODE(0xEE, 0x0C, 0xC0, 0xFF, 0xEE, 0x0D)); cpu.x[3] = 0x280; R32(XIZ, 0x290); STEP(); CHKEQ(bus_r32(0x27C), 0x290); CHKEQ(G32(XIZ), 0x27C); CHKEQ(cpu.x[3], 0x23C);
  STEP(); CHKEQ(G32(XIZ), 0x290); CHKEQ(cpu.x[3], 0x280);
  /* MINC / MDEC (encoded imm = num - step) */
  setup("MDEC2a", 0x1000, CODE(0xDC, 0x3D, 0x06, 0x00)); R16(XIX, 0x1238 + 2); STEP(); CHKEQ(G16(XIX), 0x1238);
  setup("MDEC2b", 0x1000, CODE(0xDC, 0x3D, 0x06, 0x00)); R16(XIX, 0x1238); STEP(); CHKEQ(G16(XIX), 0x123E);
  setup("MINC2a", 0x1000, CODE(0xDC, 0x39, 0x06, 0x00)); R16(XIX, 0x1234); STEP(); CHKEQ(G16(XIX), 0x1236);
  setup("MINC2b", 0x1000, CODE(0xDC, 0x39, 0x06, 0x00)); R16(XIX, 0x1236); STEP(); CHKEQ(G16(XIX), 0x1230);
  setup("MINC4", 0x1000, CODE(0xDC, 0x3A, 0x3C, 0x00)); R16(XIX, 0x1278); STEP(); CHKEQ(G16(XIX), 0x127C); STEP_RESET:; R16(XIX, 0x127C); cpu.pc = 0x1000; STEP(); CHKEQ(G16(XIX), 0x1240);
  setup("MDEC4", 0x1000, CODE(0xDC, 0x3E, 0x7C, 0x00)); R16(XIX, 0x1284); STEP(); CHKEQ(G16(XIX), 0x1280); R16(XIX, 0x1280); cpu.pc = 0x1000; STEP(); CHKEQ(G16(XIX), 0x12FC);
  setup("MINC1a", 0x1000, CODE(0xDC, 0x38, 0x07, 0x00)); R16(XIX, 0x1206); STEP(); CHKEQ(G16(XIX), 0x1207); cpu.pc = 0x1000; STEP(); CHKEQ(G16(XIX), 0x1200);
  setup("MDEC1a", 0x1000, CODE(0xDC, 0x3C, 0x07, 0x00)); R16(XIX, 0x1231); STEP(); CHKEQ(G16(XIX), 0x1230);
  /* MIRR HL */ setup("MIRR", 0x1000, CODE(0xDB, 0x16)); R16(XHL, 0x1234); STEP(); CHKEQ(G16(XHL), 0x2C48);
  /* MULA XIX */ setup("MULA", 0x1000, CODE(0xDC, 0x19)); R32(XIX, 0x50000000); R32(XDE, 0x100); R32(XHL, 0x200); bus_w16(0x100, 0x1234); bus_w16(0x200, 0x89AB); STEP(); CHKEQ(G32(XIX), 0x4795FCBC); CHKEQ(G32(XHL), 0x1FE);
  /* NEG IX */ setup("NEG", 0x1000, CODE(0xDC, 0x07)); R16(XIX, 0xFFFE); STEP(); CHKEQ(G16(XIX), 2); CHK(cpu.f & FL_N); CHK(cpu.f & FL_C);
  /* PAA XIZ */ setup("PAA", 0x1000, CODE(0xEE, 0x14)); R32(XIZ, 0x00234567); STEP(); CHKEQ(G32(XIZ), 0x00234568);
  /* PUSH HL / POP IX */ setup("PUSH", 0x1000, CODE(0x2B, 0x4C)); R16(XHL, 0x1234); STEP(); CHKEQ(cpu.x[3], 0xFE); CHKEQ(mem[0xFE], 0x34); CHKEQ(mem[0xFF], 0x12); STEP(); CHKEQ(G16(XIX), 0x1234); CHKEQ(cpu.x[3], 0x100);
  /* rotates / shifts by immediate 4 */
  setup("RL", 0x1000, CODE(0xDB, 0xEA, 0x04)); R16(XHL, 0x6230); cpu.f = FL_C; STEP(); CHKEQ(G16(XHL), 0x230B); CHK(!(cpu.f & FL_C));
  setup("RLC", 0x1000, CODE(0xDB, 0xE8, 0x04)); R16(XHL, 0x1230); STEP(); CHKEQ(G16(XHL), 0x2301); CHK(cpu.f & FL_C);
  setup("RR", 0x1000, CODE(0xDB, 0xEB, 0x04)); R16(XHL, 0x6230); cpu.f = FL_C; STEP(); CHKEQ(G16(XHL), 0x1623); CHK(!(cpu.f & FL_C));
  setup("RRC", 0x1000, CODE(0xDB, 0xE9, 0x04)); R16(XHL, 0x1230); STEP(); CHKEQ(G16(XHL), 0x0123); CHK(!(cpu.f & FL_C));
  setup("SLA", 0x1000, CODE(0xDB, 0xEC, 0x04)); R16(XHL, 0x1234); STEP(); CHKEQ(G16(XHL), 0x2340); CHK(cpu.f & FL_C);
  setup("SRA", 0x1000, CODE(0xDB, 0xED, 0x04)); R16(XHL, 0x8230); STEP(); CHKEQ(G16(XHL), 0xF823); CHK(!(cpu.f & FL_C));
  setup("SLL", 0x1000, CODE(0xDB, 0xEE, 0x04)); R16(XHL, 0x1234); STEP(); CHKEQ(G16(XHL), 0x2340); CHK(cpu.f & FL_C);
  setup("SRL", 0x1000, CODE(0xDB, 0xEF, 0x04)); R16(XHL, 0x1238); STEP(); CHKEQ(G16(XHL), 0x0123); CHK(cpu.f & FL_C);
  /* RLD / RRD A,(100H) */ setup("RLD", 0x1000, CODE(0xC1, 0x00, 0x01, 0x06)); R8(A_, 0x12); mem[0x100] = 0x34; STEP(); CHKEQ(G8(A_), 0x13); CHKEQ(mem[0x100], 0x42);
  setup("RRD", 0x1000, CODE(0xC1, 0x00, 0x01, 0x07)); R8(A_, 0x12); mem[0x100] = 0x34; STEP(); CHKEQ(G8(A_), 0x14); CHKEQ(mem[0x100], 0x23);
  /* SCC / ZCF / CCF / SCF / RCF */
  setup("SCC", 0x1000, CODE(0xDB, 0x78)); R16(XHL, 0x5555); STEP(); CHKEQ(G16(XHL), 1);
  setup("ZCF", 0x1000, CODE(0x13)); cpu.f = 0; STEP(); CHK(cpu.f & FL_C);
  setup("CCF", 0x1000, CODE(0x12)); cpu.f = 0; STEP(); CHK(cpu.f & FL_C); cpu.pc = 0x1000; STEP(); CHK(!(cpu.f & FL_C));
  /* SWI 5 : frame */ setup("SWI", 0x8400, CODE(0xFD)); bus_w32(0xFFFF14, 0xFF1234); cpu.f = 0; cpu.rfp = 0; cpu.sysm = 1; cpu.iff = 0; cpu.x[3] = 0x100; STEP();
  CHKEQ(cpu.x[3], 0xFA); CHKEQ(bus_r16(0xFA), 0x8800); CHKEQ(bus_r32(0xFC), 0x8401); CHKEQ(cpu.pc, 0xFF1234);
  /* RETI */ STEP_NOP:; cpu.pc = 0x1000; mem[0x1000] = 0x07; STEP(); CHKEQ(cpu.pc, 0x8401); CHKEQ(cpu.x[3], 0x100);
  /* EI / DI */ setup("DI", 0x1000, CODE(0x06, 0x07)); cpu.iff = 0; STEP(); CHKEQ(cpu.iff, 7);
  setup("EI", 0x1000, CODE(0x06, 0x03)); STEP(); CHKEQ(cpu.iff, 3);
  /* DJNZ loop: LOOP: ADD A,A ; DJNZ W,LOOP */ setup("DJNZ", 0x1000, CODE(0xC9, 0x81, 0xC8, 0x1C, 0xFB)); R8(A_, 0x12); R8(0xE1, 3);
  for (int k = 0; k < 20 && cpu.pc != 0x1005; k++) STEP(); CHKEQ(G8(A_), 0x90); CHKEQ(G8(0xE1), 0); CHKEQ(cpu.pc, 0x1005);
  /* LDC DMAC0,WA */ setup("LDC", 0x1000, CODE(0xD8, 0x2E, 0x20, 0xD8, 0x2F, 0x20)); R16(XWA, 0x1234); STEP(); CHKEQ(cpu.dmac[0], 0x1234); R16(XWA, 0); STEP(); CHKEQ(G16(XWA), 0x1234);
  /* illegal instruction -> SWI 2 vector */ setup("UNDEF", 0x1000, CODE(0xC6)); bus_w32(0xFFFF08, 0xFF4444); STEP(); CHKEQ(cpu.pc, 0xFF4444); CHKEQ(bus_r32(cpu.x[3] + 2), 0x1001);
  /* LD forms */ setup("LDrR", 0x1000, CODE(0xDA, 0x8C)); R16(0xE8, 0x4567); STEP(); CHKEQ(G16(XIX), 0x4567);  /* LD IX,DE */
  /* reset vectors */
  printf("%d/%d checks passed\n", total - fails, total);
  return fails != 0;
}
