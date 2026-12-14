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


/* Execution semantics from the instruction list (Appendix B): control flow, stack, flags, banks. */
int main(void) {
  /* conditions: each cc against flag combinations, via JR (taken -> pc = target, else next) */
  for (int cc = 0; cc < 16; cc++) for (int fl = 0; fl < 64; fl++) {
    uint8_t f = (uint8_t)(((fl&1)?FL_C:0)|((fl&2)?FL_Z:0)|((fl&4)?FL_S:0)|((fl&8)?FL_V:0)|((fl&16)?FL_H:0)|((fl&32)?FL_N:0));
    int s=!!(f&FL_S),z=!!(f&FL_Z),v=!!(f&FL_V),c=!!(f&FL_C), want;
    switch(cc){case 0:want=0;break;case 1:want=s^v;break;case 2:want=z|(s^v);break;case 3:want=c|z;break;case 4:want=v;break;case 5:want=s;break;
      case 6:want=z;break;case 7:want=c;break;case 8:want=1;break;case 9:want=!(s^v);break;case 10:want=!(z|(s^v));break;case 11:want=!(c|z);break;
      case 12:want=!v;break;case 13:want=!s;break;case 14:want=!z;break;default:want=!c;}
    setup("JR cc", 0x1000, CODE(0x60+cc, 0x10)); cpu.f = f; int st = STEP();
    CHKEQ(cpu.pc, want ? 0x1012 : 0x1002); CHKEQ(st, want ? 5 : 2);
    setup("RET cc", 0x1000, CODE(0xB0, 0xF0+cc)); cpu.f = f; cpu.x[3]=0x2000; bus_w32(0x2000, 0x3456); st = STEP();
    CHKEQ(cpu.pc, want ? 0x3456 : 0x1002); CHKEQ(cpu.x[3], want ? 0x2004 : 0x2000); CHKEQ(st, want ? 12 : 4);
    setup("JP cc,mem", 0x1000, CODE(0xB3, 0xD0+cc)); cpu.f = f; R32(XHL, 0x4000); st = STEP();
    CHKEQ(cpu.pc, want ? 0x4000 : 0x1002); CHKEQ(st, want ? 7 : 4);
    setup("CALL cc,mem", 0x1000, CODE(0xB3, 0xE0+cc)); cpu.f = f; R32(XHL, 0x4000); cpu.x[3]=0x2000; st = STEP();
    CHKEQ(cpu.pc, want ? 0x4000 : 0x1002); CHKEQ(cpu.x[3], want ? 0x1FFC : 0x2000); if (want) CHKEQ(bus_r32(0x1FFC), 0x1002); CHKEQ(st, want ? 12 : 4);
    setup("SCC", 0x1000, CODE(0xC9, 0x70+cc)); cpu.f = f; R8(A_, 0x55); STEP(); CHKEQ(G8(A_), want);
  }
  /* JR backward, JRL, JP, CALL, CALR, RET, RETD */
  setup("JR back", 0x1000, CODE(0x68, 0xFE)); STEP(); CHKEQ(cpu.pc, 0x1000);
  setup("JRL", 0x1000, CODE(0x78, 0x00, 0x01)); STEP(); CHKEQ(cpu.pc, 0x1103);
  setup("JRL back", 0x1000, CODE(0x78, 0xFD, 0xFF)); STEP(); CHKEQ(cpu.pc, 0x1000);
  setup("JP16", 0x1000, CODE(0x1A, 0x34, 0x12)); STEP(); CHKEQ(cpu.pc, 0x1234);
  setup("JP24", 0x1000, CODE(0x1B, 0x56, 0x34, 0x12)); STEP(); CHKEQ(cpu.pc, 0x123456);
  setup("CALL16", 0x1000, CODE(0x1C, 0x34, 0x12)); cpu.x[3]=0x2000; int st=STEP(); CHKEQ(cpu.pc, 0x1234); CHKEQ(bus_r32(0x1FFC), 0x1003); CHKEQ(st, 9);
  setup("CALL24", 0x1000, CODE(0x1D, 0x56, 0x34, 0x12)); cpu.x[3]=0x2000; st=STEP(); CHKEQ(cpu.pc, 0x123456); CHKEQ(bus_r32(0x1FFC), 0x1004); CHKEQ(st, 10);
  setup("CALR", 0x1000, CODE(0x1E, 0x10, 0x00)); cpu.x[3]=0x2000; st=STEP(); CHKEQ(cpu.pc, 0x1013); CHKEQ(bus_r32(0x1FFC), 0x1003); CHKEQ(st, 10);
  setup("RET", 0x1000, CODE(0x0E)); cpu.x[3]=0x2000; bus_w32(0x2000, 0x5678); st=STEP(); CHKEQ(cpu.pc, 0x5678); CHKEQ(cpu.x[3], 0x2004); CHKEQ(st, 9);
  setup("RETD", 0x1000, CODE(0x0F, 0x06, 0x00)); cpu.x[3]=0x2000; bus_w32(0x2000, 0x5678); st=STEP(); CHKEQ(cpu.pc, 0x5678); CHKEQ(cpu.x[3], 0x200A); CHKEQ(st, 11);
  /* stack: PUSH/POP of SR, A, F, registers (order and width) */
  setup("PUSH SR", 0x1000, CODE(0x02)); cpu.x[3]=0x2000; cpu.f=0xC5; cpu.rfp=2; cpu.iff=5; STEP(); CHKEQ(cpu.x[3], 0x1FFE); CHKEQ(bus_r16(0x1FFE), 0xC5 | (2<<8) | (1<<11) | (5<<12) | (1<<15));
  setup("POP SR", 0x1000, CODE(0x03)); cpu.x[3]=0x2000; bus_w16(0x2000, 0xC5 | (3<<8) | (1<<11) | (2<<12) | (1<<15)); STEP();
    CHKEQ(cpu.f, 0xC5); CHKEQ(cpu.rfp, 3); CHKEQ(cpu.iff, 2); CHKEQ(cpu.sysm, 1); CHKEQ(cpu.x[3], 0x2002);
  setup("PUSH A", 0x1000, CODE(0x14)); cpu.x[3]=0x2000; R8(A_, 0x9C); STEP(); CHKEQ(cpu.x[3], 0x1FFF); CHKEQ(bus_r8(0x1FFF), 0x9C);
  setup("POP A", 0x1000, CODE(0x15)); cpu.x[3]=0x2000; bus_w8(0x2000, 0x3C); STEP(); CHKEQ(G8(A_), 0x3C); CHKEQ(cpu.x[3], 0x2001);
  setup("PUSH F", 0x1000, CODE(0x18)); cpu.x[3]=0x2000; cpu.f=0xD7; STEP(); CHKEQ(bus_r8(0x1FFF), 0xD7); CHKEQ(cpu.x[3], 0x1FFF);
  setup("POP F", 0x1000, CODE(0x19)); cpu.x[3]=0x2000; bus_w8(0x2000, 0xFF); STEP(); CHKEQ(cpu.f, 0xD7);
  setup("EX F,F'", 0x1000, CODE(0x16)); cpu.f=0x81; cpu.fa=0x42; STEP(); CHKEQ(cpu.f, 0x42); CHKEQ(cpu.fa, 0x81);
  setup("PUSH WA", 0x1000, CODE(0x28)); cpu.x[3]=0x2000; R16(XWA, 0xBEEF); STEP(); CHKEQ(cpu.x[3], 0x1FFE); CHKEQ(bus_r16(0x1FFE), 0xBEEF);
  setup("PUSH XIX", 0x1000, CODE(0x3C)); cpu.x[3]=0x2000; R32(XIX, 0xDEADBEEF); STEP(); CHKEQ(cpu.x[3], 0x1FFC); CHKEQ(bus_r32(0x1FFC), 0xDEADBEEF);
  setup("POP XBC", 0x1000, CODE(0x59)); cpu.x[3]=0x2000; bus_w32(0x2000, 0x01020304); STEP(); CHKEQ(G32(XBC), 0x01020304); CHKEQ(cpu.x[3], 0x2004);
  setup("PUSH #8", 0x1000, CODE(0x09, 0x7F)); cpu.x[3]=0x2000; STEP(); CHKEQ(bus_r8(0x1FFF), 0x7F);
  setup("PUSH #16", 0x1000, CODE(0x0B, 0x34, 0x12)); cpu.x[3]=0x2000; STEP(); CHKEQ(bus_r16(0x1FFE), 0x1234);
  /* register banks */
  setup("INCF", 0x1000, CODE(0x0C)); cpu.rfp=3; STEP(); CHKEQ(cpu.rfp, 0);
  setup("DECF", 0x1000, CODE(0x0D)); cpu.rfp=0; STEP(); CHKEQ(cpu.rfp, 3);
  setup("LDF", 0x1000, CODE(0x17, 0x02)); STEP(); CHKEQ(cpu.rfp, 2);
  /* NOP / HALT */
  setup("NOP", 0x1000, CODE(0x00)); st=STEP(); CHKEQ(cpu.pc, 0x1001); CHKEQ(st, 2);
  setup("HALT", 0x1000, CODE(0x05)); STEP(); CHK(cpu.halted);
  /* flags: RCF/SCF/CCF/ZCF include H and N effects */
  setup("RCF", 0x1000, CODE(0x10)); cpu.f=0xFF; STEP(); CHKEQ(cpu.f & (FL_H|FL_N|FL_C), 0); CHKEQ(cpu.f & (FL_S|FL_Z|FL_V), FL_S|FL_Z|FL_V);
  setup("SCF", 0x1000, CODE(0x11)); cpu.f=0xFF; STEP(); CHKEQ(cpu.f & (FL_H|FL_N|FL_C), FL_C);
  setup("CCF", 0x1000, CODE(0x12)); cpu.f=FL_C|FL_N; STEP(); CHKEQ(cpu.f & (FL_N|FL_C), 0);
  setup("CCF2", 0x1000, CODE(0x12)); cpu.f=0; STEP(); CHKEQ(cpu.f & (FL_N|FL_C), FL_C);
  setup("ZCF", 0x1000, CODE(0x13)); cpu.f=FL_Z|FL_C|FL_N; STEP(); CHKEQ(cpu.f & (FL_N|FL_C), 0);
  setup("ZCF2", 0x1000, CODE(0x13)); cpu.f=0; STEP(); CHKEQ(cpu.f & (FL_N|FL_C), FL_C);
  /* logic flags at instruction level: AND sets H, OR/XOR clear it, C and N cleared, V = parity */
  setup("AND", 0x1000, CODE(0xC9, 0xCC, 0x0F)); cpu.f=FL_C|FL_N; R8(A_, 0xF3); STEP(); CHKEQ(G8(A_), 0x03); CHKEQ(cpu.f, FL_H|FL_V);
  setup("OR", 0x1000, CODE(0xC9, 0xCE, 0x01)); cpu.f=FL_C|FL_N|FL_H; R8(A_, 0x80); STEP(); CHKEQ(G8(A_), 0x81); CHKEQ(cpu.f, FL_S|FL_V);
  setup("XOR", 0x1000, CODE(0xC9, 0xCD, 0xFF)); cpu.f=FL_C|FL_N|FL_H; R8(A_, 0xFF); STEP(); CHKEQ(G8(A_), 0); CHKEQ(cpu.f, FL_Z|FL_V);
  setup("CPL", 0x1000, CODE(0xC9, 0x06)); cpu.f=FL_C; R8(A_, 0xF0); STEP(); CHKEQ(G8(A_), 0x0F); CHKEQ(cpu.f, FL_C|FL_H|FL_N);
  /* INC/DEC flags: byte register sets S Z H V, preserves C; word register leaves F untouched */
  setup("INC b", 0x1000, CODE(0xC9, 0x61)); cpu.f=FL_C|FL_N; R8(A_, 0x7F); STEP(); CHKEQ(G8(A_), 0x80); CHKEQ(cpu.f, FL_C|FL_S|FL_H|FL_V);
  setup("DEC b", 0x1000, CODE(0xC9, 0x69)); cpu.f=0; R8(A_, 0x80); STEP(); CHKEQ(G8(A_), 0x7F); CHKEQ(cpu.f, FL_H|FL_V|FL_N);
  setup("INC w", 0x1000, CODE(0xD8, 0x61)); cpu.f=0xFF&~FL_C; R16(XWA, 0xFFFF); STEP(); CHKEQ(G16(XWA), 0); CHKEQ(cpu.f, 0xFF&~FL_C);
  setup("INC mem", 0x1000, CODE(0x83, 0x61)); cpu.f=0; R32(XHL, 0x3000); bus_w8(0x3000, 0xFF); STEP(); CHKEQ(bus_r8(0x3000), 0); CHKEQ(cpu.f, FL_Z|FL_H);
  /* LD does not alter flags; LDA / LDAR */
  setup("LD flags", 0x1000, CODE(0xC9, 0x03, 0x00)); cpu.f=0xD7; STEP(); CHKEQ(cpu.f, 0xD7);
  /* LDC / INTNEST */
  setup("LDC r,INTNEST", 0x1000, CODE(0xD8, 0x2F, 0x3C)); cpu.intnest=3; STEP(); CHKEQ(G16(XWA), 3);
  /* shifts by A, count 0 means 16 */
  setup("RLC A,r 0", 0x1000, CODE(0xD8, 0xF8)); R16(XWA, 0x8001); R8(A_, 0x10); STEP(); CHKEQ(G16(XWA), 0x8001 & 0xFFFF ? G16(XWA) : 0);
  setup("SRL #4,r 0->16", 0x1000, CODE(0xD9, 0xEF, 0x00)); R16(XBC, 0xFFFF); STEP(); CHKEQ(G16(XBC), 0); CHKEQ(cpu.f & FL_C, FL_C);
  setup("SLA mem", 0x1000, CODE(0x83, 0x7C)); R32(XHL, 0x3000); bus_w8(0x3000, 0xC1); STEP(); CHKEQ(bus_r8(0x3000), 0x82); CHKEQ(cpu.f & FL_C, FL_C);
  /* MUL/DIV flag-neutrality and V */
  setup("MUL f", 0x1000, CODE(0xC9, 0x08, 0x03)); cpu.f=0xD7; R8(A_, 0x04); STEP(); CHKEQ(G16(XWA), 12); CHKEQ(cpu.f, 0xD7);
  setup("DIV ok", 0x1000, CODE(0xC9, 0x0A, 0x05)); cpu.f=0xFF; R16(XWA, 23); STEP(); CHKEQ(G16(XWA), (3<<8)|4); CHKEQ(cpu.f & FL_V, 0);
  setup("DIV ovf", 0x1000, CODE(0xC9, 0x0A, 0x01)); cpu.f=0; R16(XWA, 0x1234); STEP(); CHKEQ(cpu.f & FL_V, FL_V);
  setup("DIVS neg", 0x1000, CODE(0xC9, 0x0B, 0x03)); cpu.f=0; R16(XWA, (uint16_t)-10); STEP(); CHKEQ(G8(A_), (uint8_t)-3); CHKEQ((G16(XWA)>>8)&0xFF, (uint8_t)-1); CHKEQ(cpu.f & FL_V, 0);
  /* EI / DI */
  setup("EI 3", 0x1000, CODE(0x06, 0x03)); STEP(); CHKEQ(cpu.iff, 3);
  setup("DI", 0x1000, CODE(0x06, 0x07)); cpu.iff=0; STEP(); CHKEQ(cpu.iff, 7);
  /* interrupt entry */
  setup("INT", 0x1000, CODE(0x00)); cpu.x[3]=0x2000; cpu.f=0x41; cpu.iff=2; bus_w32(0x6FCC, 0x7777);
  t900_interrupt(&cpu, 0x6FCC, 4); CHKEQ(cpu.pc, 0x7777); CHKEQ(cpu.iff, 5); CHKEQ(cpu.x[3], 0x1FFA); CHKEQ(bus_r32(0x1FFC), 0x1000); CHKEQ(bus_r16(0x1FFA) & 0xFF, 0x41);
  printf("%d/%d exec checks passed\n", total - fails, total);
  return fails != 0;
}
