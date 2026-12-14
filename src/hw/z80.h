/* Z80 core (sound CPU). Instruction-accurate with documented T-state counts. */
#ifndef Z80_CORE_H
#define Z80_CORE_H
#include <stdint.h>

enum { Z80_C = 0x01, Z80_N = 0x02, Z80_P = 0x04, Z80_X = 0x08, Z80_H = 0x10, Z80_Y = 0x20, Z80_Z = 0x40, Z80_S = 0x80 };

typedef struct {
  uint8_t r[8];        /* B C D E H L (unused) A */
  uint8_t f;
  uint8_t r2[8];       /* alternate set */
  uint8_t f2;
  uint16_t ix, iy, sp, pc;
  uint8_t i, rr;
  uint8_t iff1, iff2, im;
  uint8_t halted;
  uint8_t ei_pending;  /* interrupts enabled after the next instruction */
  uint8_t nmi;         /* NMI edge latched */
  uint8_t irq;         /* maskable interrupt line (level) */
  uint64_t cycles;
} z80_cpu;

/* Bus supplied by the host. */
extern uint8_t z80_bus_r8(uint16_t addr);
extern void z80_bus_w8(uint16_t addr, uint8_t v);
extern uint8_t z80_bus_in(uint16_t port);
extern void z80_bus_out(uint16_t port, uint8_t v);

void z80_reset(z80_cpu *c);
int z80_step(z80_cpu *c);          /* executes one instruction or interrupt entry; returns T-states */

#define Z80_AF(c) ((uint16_t)((c)->r[7] << 8 | (c)->f))
#define Z80_BC(c) ((uint16_t)((c)->r[0] << 8 | (c)->r[1]))
#define Z80_DE(c) ((uint16_t)((c)->r[2] << 8 | (c)->r[3]))
#define Z80_HL(c) ((uint16_t)((c)->r[4] << 8 | (c)->r[5]))

#endif
