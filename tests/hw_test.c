/* System-layer checks. Expected values are derived from the TMP95C061B datasheet (interrupt controller, micro DMA,
   timers, watchdog, A/D, ports) and from the register behaviour observed in the BIOS. */
#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static uint8_t bios[65536], rom[0x300000];
static t900_cpu *C;
#define W8(a, v) bus_w8((a), (v))
#define R8(a) bus_r8(a)
static uint32_t vec(int v) { return 0xFF2000u + (uint32_t)v; }          /* handler address per vector value */

static void fresh(void) {
  ngpc_reset();
  C = ngpc_cpu();
  C->iff = 0;                                      /* interrupts open */
  C->x[3] = 0x6C00; C->pc = 0xFF1000;
}
static int req(int v) {                            /* read request flag via priority register nibble */
  static const struct { int v, reg, sh; } t[] = {{V_INT0,0x70,0},{V_INTAD,0x70,4},{V_INT4,0x71,0},{V_INT5,0x71,4},{V_INT6,0x72,0},{V_INT7,0x72,4},{V_INTT0,0x73,0},{V_INTT1,0x73,4},{V_INTT2,0x74,0},{V_INTT3,0x74,4},{V_INTTR4,0x75,0},{V_INTTR5,0x75,4},{V_INTTR6,0x76,0},{V_INTTR7,0x76,4},{V_INTRX0,0x77,0},{V_INTTX0,0x77,4},{V_INTTC0,0x79,0},{V_INTTC1,0x79,4},{V_INTTC2,0x7A,0},{V_INTTC3,0x7A,4}};
  for (unsigned i = 0; i < sizeof t / sizeof *t; i++) if (t[i].v == v) return (R8(t[i].reg) >> (t[i].sh + 3)) & 1;
  return -1;
}
static void clearreq(void) { for (int r = 0x70; r <= 0x7A; r++) W8(r, R8(r) & 0x77); }

static uint8_t txlog[64]; static int ntx, rtslog[16], nrts;
static void tx_cb(uint8_t b) { txlog[ntx++] = b; }
static void rts_cb(int a) { rtslog[nrts++] = a; }
int main(void) {
  for (int i = 0; i < 65536; i++) bios[i] = 0;                       /* NOP fill */
  for (int v = 0; v < 0x100; v += 4) { uint32_t h = vec(v); bios[0xFF00 + v] = (uint8_t)h; bios[0xFF01 + v] = (uint8_t)(h >> 8); bios[0xFF02 + v] = (uint8_t)(h >> 16); }
  bios[0xFF00] = 0x00; bios[0xFF01] = 0x10; bios[0xFF02] = 0xFF;      /* reset -> 0xFF1000 */
  for (size_t i = 0; i < sizeof rom; i++) rom[i] = (uint8_t)(i * 7 + (i >> 8));
  ngpc_init(bios, sizeof bios, rom, sizeof rom);

  /* ---------- memory map ---------- */
  fresh();
  CHECK(R8(0xFF0000) == 0 && bus_r32(0xFFFF00) == 0xFF1000);
  CHECK(R8(0x200000) == rom[0] && R8(0x2FFFFF) == rom[0xFFFFF]);
  CHECK(R8(0x800000) == rom[0x200000] && R8(0x8FFFFF) == rom[0x2FFFFF] && R8(0x900000) == 0xFF);
  CHECK(R8(0x3FFFFF) == rom[0x1FFFFF]);
  W8(0x200000, 0x12); W8(0xFF0000, 0x34); CHECK(R8(0x200000) == rom[0] && R8(0xFF0000) == 0);
  W8(0x4000, 0xA5); W8(0x6FFF, 0x5A); CHECK(R8(0x4000) == 0xA5 && R8(0x6FFF) == 0x5A);
  W8(0x7000, 1); W8(0x7FFF, 2); CHECK(R8(0x7000) == 1 && R8(0x7FFF) == 2 && ngpc_z80ram()[0xFFF] == 2);
  W8(0x9000, 0x77); CHECK(R8(0x9000) == 0x77 && ngpc_vram()[0x1000] == 0x77);
  bus_w32(0x5000, 0x11223344); CHECK(bus_r16(0x5000) == 0x3344 && bus_r16(0x5002) == 0x1122 && bus_r32(0x5000) == 0x11223344);
  CHECK(R8(0x5000) == 0x44);
  CHECK(R8(0x0100) == 0 && R8(0x3FFF) == 0);

  /* ---------- interrupt priority registers ---------- */
  fresh();
  W8(0x73, 0x03);                                                    /* INTT0 level 3, INTT1 level 0 */
  CHECK((R8(0x73) & 0x77) == 0x03);
  ngpc_irq_raise(V_INTT0); CHECK(R8(0x73) == 0x0B && req(V_INTT0) == 1);
  W8(0x73, 0x0B); CHECK(req(V_INTT0) == 1);                          /* C=1 written: no clear */
  W8(0x73, 0x03); CHECK(req(V_INTT0) == 0 && (R8(0x73) & 7) == 3);   /* C=0 clears */
  ngpc_irq_raise(V_INTT0);
  C->iff = 0; CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTT0) && C->iff == 4);
  CHECK(C->x[3] == 0x6C00 - 6 && bus_r32(C->x[3] + 2) == 0xFF1000 && req(V_INTT0) == 0);
  CHECK(C->intnest == 1);
  /* level 7 and level 0 never interrupt */
  fresh(); W8(0x73, 0x07); ngpc_irq_raise(V_INTT0); CHECK(ngpc_irq_poll() == 0 && C->pc == 0xFF1000);
  fresh(); W8(0x73, 0x00); ngpc_irq_raise(V_INTT0); CHECK(ngpc_irq_poll() == 0 && req(V_INTT0) == 1);   /* latched */
  /* acceptance vs IFF: level >= IFF */
  fresh(); W8(0x73, 0x03); ngpc_irq_raise(V_INTT0); C->iff = 4; CHECK(ngpc_irq_poll() == 0);
  C->iff = 3; CHECK(ngpc_irq_poll() == 1 && C->iff == 4);
  fresh(); W8(0x73, 0x06); ngpc_irq_raise(V_INTT0); C->iff = 7; CHECK(ngpc_irq_poll() == 0);
  fresh(); W8(0x73, 0x06); ngpc_irq_raise(V_INTT0); C->iff = 6; CHECK(ngpc_irq_poll() == 1 && C->iff == 7);   /* level 6 -> IFF 7 */
  /* same level: smaller vector first; higher level beats smaller vector */
  fresh(); W8(0x73, 0x02); W8(0x74, 0x22); ngpc_irq_raise(V_INTT2); ngpc_irq_raise(V_INTT0); ngpc_irq_raise(V_INTT3);
  CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTT0));
  C->iff = 0; CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTT2));
  C->iff = 0; CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTT3));
  fresh(); W8(0x73, 0x03); W8(0x74, 0x50); ngpc_irq_raise(V_INTT0); ngpc_irq_raise(V_INTT3);
  CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTT3) && C->iff == 6);
  CHECK(ngpc_irq_poll() == 0);                                       /* level 3 < IFF 6 */
  /* NMI and watchdog interrupt ignore IFF */
  fresh(); C->iff = 7; ngpc_irq_raise(V_NMI); CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_NMI) && C->iff == 7);
  fresh(); C->iff = 7; ngpc_irq_raise(V_INTWD); CHECK(ngpc_irq_poll() == 1 && C->pc == vec(V_INTWD));
  /* registers share bytes: INT0 low nibble, INTAD high nibble */
  fresh(); W8(0x70, 0x52); ngpc_irq_raise(V_INTAD); ngpc_irq_raise(V_INT0);
  CHECK(R8(0x70) == 0xDA);
  /* all channels reachable at their vectors */
  { static const int vs[] = {V_INT0,V_INT4,V_INT5,V_INT6,V_INT7,V_INTT0,V_INTT1,V_INTT2,V_INTT3,V_INTTR4,V_INTTR5,V_INTTR6,V_INTTR7,V_INTRX0,V_INTTX0,V_INTRX1,V_INTTX1,V_INTAD,V_INTTC0,V_INTTC1,V_INTTC2,V_INTTC3};
    for (unsigned i = 0; i < sizeof vs / sizeof *vs; i++) {
      fresh(); for (int r = 0x70; r <= 0x7A; r++) W8(r, 0x11); ngpc_irq_raise(vs[i]);
      CHECK(ngpc_irq_poll() == 1 && C->pc == vec(vs[i]));
    } }

  /* ---------- timers ---------- */
  ngpc_set_prescale_unit(1);                 /* counting logic checked with the literal datasheet ratios */
  /* 8-bit timer 0 from phiT1 (8 fc), TREG0 = 5 */
  fresh(); W8(0x24, 0x01); W8(0x22, 5); W8(0x20, 0x81);
  ngpc_advance_fc(39); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  clearreq(); ngpc_advance_fc(39); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  /* phiT4 / phiT16 */
  fresh(); W8(0x24, 0x02); W8(0x22, 3); W8(0x20, 0x81); ngpc_advance_fc(95); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  fresh(); W8(0x24, 0x03); W8(0x22, 2); W8(0x20, 0x81); ngpc_advance_fc(255); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  /* TREG = 0: match on overflow after 256 ticks */
  fresh(); W8(0x24, 0x01); W8(0x22, 0); W8(0x20, 0x81); ngpc_advance_fc(2047); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  /* stop and clear */
  fresh(); W8(0x24, 0x01); W8(0x22, 5); W8(0x20, 0x81); ngpc_advance_fc(24); W8(0x20, 0x00); ngpc_advance_fc(100); W8(0x20, 0x81);
  ngpc_advance_fc(39); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1);
  /* timer run bit without prescaler: no count */
  fresh(); W8(0x24, 0x01); W8(0x22, 1); W8(0x20, 0x01); ngpc_advance_fc(1000); CHECK(req(V_INTT0) == 0);
  /* timer 1 clocked by timer 0 match: TREG0=3, TREG1=2 -> INTT0 at 24 fc, INTT1 at 48 fc */
  fresh(); W8(0x24, 0x01); W8(0x22, 3); W8(0x23, 2); W8(0x20, 0x83);
  ngpc_advance_fc(24); CHECK(req(V_INTT0) == 1 && req(V_INTT1) == 0); clearreq(); ngpc_advance_fc(23); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1);
  /* timer 1 from phiT16 / phiT256 */
  fresh(); W8(0x24, 0x04 | 0x00); W8(0x23, 1); W8(0x20, 0x82); ngpc_advance_fc(7); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1);
  fresh(); W8(0x24, 0x08); W8(0x23, 1); W8(0x20, 0x82); ngpc_advance_fc(127); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1);
  fresh(); W8(0x24, 0x0C); W8(0x23, 1); W8(0x20, 0x82); ngpc_advance_fc(2047); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1);
  /* 16-bit timer 0/1 (T01M=01): compare {TREG1,TREG0} = 0x0102 = 258 phiT1 ticks, only INTT1 */
  fresh(); W8(0x24, 0x41); W8(0x22, 0x02); W8(0x23, 0x01); W8(0x20, 0x81);
  ngpc_advance_fc(258 * 8 - 1); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1 && req(V_INTT0) == 0);
  /* timer 2 and 3 */
  fresh(); W8(0x28, 0x01); W8(0x26, 4); W8(0x20, 0x84); ngpc_advance_fc(31); CHECK(req(V_INTT2) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT2) == 1);
  fresh(); W8(0x28, 0x02); W8(0x26, 1); W8(0x20, 0x84); ngpc_advance_fc(31); CHECK(req(V_INTT2) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT2) == 1);
  fresh(); W8(0x28, 0x03); W8(0x26, 1); W8(0x20, 0x84); ngpc_advance_fc(127); CHECK(req(V_INTT2) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT2) == 1);
  fresh(); W8(0x28, 0x04); W8(0x27, 0x62); W8(0x20, 0x88); ngpc_advance_fc(0x62 * 8 - 1); CHECK(req(V_INTT3) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT3) == 1);
  fresh(); W8(0x28, 0x41); W8(0x26, 0x00); W8(0x27, 0x01); W8(0x20, 0x84); ngpc_advance_fc(256 * 8 - 1); CHECK(req(V_INTT3) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT3) == 1 && req(V_INTT2) == 0);
  /* flip-flops: FF1 toggles on timer 0 match (IS=0), FF3 on timer 3 match (IS=1) */
  fresh(); W8(0x24, 0x01); W8(0x22, 1); W8(0x25, 0x0E); W8(0x20, 0x81);       /* FF1C=11 keep, FF1IE=1 */
  CHECK(ngpc_tff(1) == 0); ngpc_advance_fc(8); CHECK(ngpc_tff(1) == 1); ngpc_advance_fc(8); CHECK(ngpc_tff(1) == 0);
  fresh(); W8(0x25, 0x44); CHECK(ngpc_tff(1) == 1 && ngpc_tff(3) == 1);                      /* 01 set */
  W8(0x25, 0x88); CHECK(ngpc_tff(1) == 0 && ngpc_tff(3) == 0);                                  /* 10 clear */
  W8(0x25, 0x00); CHECK(ngpc_tff(1) == 1 && ngpc_tff(3) == 1);                                  /* 00 invert */
  W8(0x25, 0xCC); CHECK(ngpc_tff(1) == 1 && ngpc_tff(3) == 1);                                  /* 11 no change */
  W8(0x25, 0xC4); W8(0x25, 0xC8); CHECK(ngpc_tff(1) == 0 && ngpc_tff(3) == 1);                  /* FF1 set then clear, FF3 kept */
  CHECK((R8(0x25) & 0xCC) == 0xCC);
  /* IS=1: FF1 inverts on timer 1 match only (timer 1 clocked by timer 0 match: every second timer 0 match) */
  fresh(); W8(0x24, 0x01); W8(0x23, 2); W8(0x22, 1); W8(0x25, 0xCF); W8(0x20, 0x83);
  ngpc_advance_fc(8); CHECK(ngpc_tff(1) == 0); ngpc_advance_fc(8); CHECK(ngpc_tff(1) == 1); ngpc_advance_fc(16); CHECK(ngpc_tff(1) == 0);
  /* IE=0: no inversion */
  fresh(); W8(0x24, 0x01); W8(0x22, 1); W8(0x25, 0xCC); W8(0x20, 0x81); ngpc_advance_fc(64); CHECK(ngpc_tff(1) == 0);
  /* FF3 from timer 3 match (IS=1) with phiT1 clock: TREG3 = 3 */
  fresh(); W8(0x28, 0x04); W8(0x27, 3); W8(0x25, 0xFC | 0x30 & 0xFF); W8(0x20, 0x88);
  ngpc_advance_fc(23); CHECK(ngpc_tff(3) == 0); ngpc_advance_fc(1); CHECK(ngpc_tff(3) == 1);
  /* Z80 interrupt: raised on the rising edge of TFF3 only (every second match) */
  fresh(); W8(0xB8, 0x55); W8(0x28, 0x04); W8(0x27, 3); W8(0x25, 0xFC | 0x30 & 0xFF); W8(0x20, 0x88); ngpc_z80()->irq = 0;
  ngpc_advance_fc(24); CHECK(ngpc_tff(3) == 1 && ngpc_z80()->irq == 1);                          /* first match: rising edge */
  ngpc_z80()->irq = 0; ngpc_advance_fc(24); CHECK(ngpc_tff(3) == 0 && ngpc_z80()->irq == 0);       /* second match: falling edge, no interrupt */
  ngpc_advance_fc(24); CHECK(ngpc_tff(3) == 1 && ngpc_z80()->irq == 1);
  /* timer 4 (16-bit): clock phiT1, TREG4=3 -> INTTR4, TREG5=5 -> INTTR5 and clear (CLE) */
  fresh(); W8(0x38, 0x05); W8(0x30, 3); W8(0x31, 0); W8(0x32, 5); W8(0x33, 0); W8(0x20, 0x90);
  ngpc_advance_fc(23); CHECK(req(V_INTTR4) == 0); ngpc_advance_fc(1); CHECK(req(V_INTTR4) == 1 && req(V_INTTR5) == 0);
  ngpc_advance_fc(16); CHECK(req(V_INTTR5) == 1); clearreq(); ngpc_advance_fc(24); CHECK(req(V_INTTR4) == 1);
  /* timer 5 */
  fresh(); W8(0x48, 0x02); W8(0x40, 2); W8(0x42, 4); W8(0x20, 0xA0); ngpc_advance_fc(63); CHECK(req(V_INTTR6) == 0); ngpc_advance_fc(1); CHECK(req(V_INTTR6) == 1);

  /* ---------- micro DMA ---------- */
  /* source INTT0 (V=0x40 -> start vector 0x10), channel 0, dest INC, byte, source fixed */
  fresh(); W8(0x73, 0x00); W8(0x7C, 0x10); W8(0x5000, 0xAB);
  C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 3; C->dmam[0] = 0x00;
  { uint64_t cy = C->cycles; uint32_t sp = C->x[3], pc = C->pc;
    ngpc_irq_raise(V_INTT0); CHECK(ngpc_irq_poll() == 0); CHECK(C->cycles - cy == 8 && C->x[3] == sp && C->pc == pc);
    CHECK(R8(0x5100) == 0xAB && C->dmad[0] == 0x5101 && C->dmac[0] == 2 && req(V_INTT0) == 0); }
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); ngpc_irq_raise(V_INTT0); CHECK(req(V_INTTC0) == 0); ngpc_irq_poll();
  CHECK(R8(0x5102) == 0xAB && C->dmac[0] == 0 && req(V_INTTC0) == 1 && R8(0x7C) == 0);       /* end: INTTC0, vector cleared */
  ngpc_irq_raise(V_INTT0); W8(0x79, 0x00); ngpc_irq_poll(); CHECK(R8(0x5103) == 0 && C->dmad[0] == 0x5103);   /* no longer a DMA source */
  /* dest DEC */
  fresh(); W8(0x7C, 0x10); W8(0x5000, 0x11); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x04;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0x5100) == 0x11 && C->dmad[0] == 0x50FF);
  /* source INC: dest fixed */
  fresh(); W8(0x7C, 0x10); W8(0x5000, 1); W8(0x5001, 2); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x08;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); ngpc_irq_raise(V_INTT0); ngpc_irq_poll();
  CHECK(R8(0x5100) == 2 && C->dmas[0] == 0x5002 && C->dmad[0] == 0x5100);
  /* source DEC */
  fresh(); W8(0x7C, 0x10); W8(0x5000, 9); W8(0x4FFF, 8); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x0C;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0x5100) == 8 && C->dmas[0] == 0x4FFE);
  /* fixed */
  fresh(); W8(0x7C, 0x10); W8(0x5000, 0x66); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x10;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0x5100) == 0x66 && C->dmas[0] == 0x5000 && C->dmad[0] == 0x5100);
  /* counter mode: DMAS+1, DMAC-1, 5 states */
  fresh(); W8(0x7C, 0x10); C->dmas[0] = 0x1000; C->dmac[0] = 2; C->dmam[0] = 0x14;
  { uint64_t cy = C->cycles; ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(C->cycles - cy == 5 && C->dmas[0] == 0x1001 && C->dmac[0] == 1); }
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(req(V_INTTC0) == 1);
  /* word and long transfers */
  fresh(); W8(0x7C, 0x10); bus_w16(0x5000, 0xBEEF); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x01;
  { uint64_t cy = C->cycles; ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(C->cycles - cy == 8 && bus_r16(0x5100) == 0xBEEF && C->dmad[0] == 0x5102); }
  fresh(); W8(0x7C, 0x10); bus_w32(0x5000, 0xCAFEBABE); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x02;
  { uint64_t cy = C->cycles; ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(C->cycles - cy == 12 && bus_r32(0x5100) == 0xCAFEBABE && C->dmad[0] == 0x5104); }
  /* IFF = 7 blocks micro DMA; request stays latched */
  fresh(); W8(0x7C, 0x10); C->iff = 7; C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x00;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(C->dmac[0] == 2 && req(V_INTT0) == 1); C->iff = 6; ngpc_irq_poll(); CHECK(C->dmac[0] == 1);
  /* DMAC = 0 means 65536 transfers */
  fresh(); W8(0x7C, 0x10); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 0; C->dmam[0] = 0x10;
  for (int i = 0; i < 65535; i++) { ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); }
  CHECK(req(V_INTTC0) == 0 && C->dmac[0] == 1); ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(req(V_INTTC0) == 1);
  /* same vector in channels 0 and 1: channel 0 first until it ends, then channel 1 */
  fresh(); W8(0x7C, 0x10); W8(0x7D, 0x10); W8(0x5000, 0x21);
  for (int n = 0; n < 2; n++) { C->dmas[n] = 0x5000; C->dmad[n] = 0x5100 + 0x10 * (uint32_t)n; C->dmac[n] = 1; C->dmam[n] = 0x10; }
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0x5100) == 0x21 && R8(0x5110) == 0 && R8(0x7C) == 0 && R8(0x7D) == 0x10);
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0x5110) == 0x21 && R8(0x7D) == 0);
  /* micro DMA with the I/O target: INTT0 timer interrupt moving a byte to the Z80 comm register */
  fresh(); W8(0x7C, 0x10); W8(0x5000, 0x5C); C->dmas[0] = 0x5000; C->dmad[0] = 0xBC; C->dmac[0] = 1; C->dmam[0] = 0x10;
  ngpc_irq_raise(V_INTT0); ngpc_irq_poll(); CHECK(R8(0xBC) == 0x5C);
  /* priority to micro DMA over CPU interrupt on the same source is by start vector, level 0 still starts it */
  fresh(); W8(0x7C, 0x10); W8(0x73, 0x03); C->dmas[0] = 0x5000; C->dmad[0] = 0x5100; C->dmac[0] = 2; C->dmam[0] = 0x00;
  ngpc_irq_raise(V_INTT0); CHECK(ngpc_irq_poll() == 0 && C->pc == 0xFF1000 && C->dmac[0] == 1);

  /* ---------- watchdog ---------- */
  fresh(); CHECK(R8(0x6E) == 0x80);
  ngpc_advance_fc(65535); CHECK(ngpc_stat(4) == 0); ngpc_advance_fc(1); CHECK(ngpc_stat(4) == 1 && ngpc_irq_poll() == 1 && C->pc == vec(V_INTWD));
  fresh(); W8(0x6E, 0xA0); ngpc_advance_fc(65536); CHECK(ngpc_stat(4) == 0); ngpc_advance_fc((1u << 18) - 65536); CHECK(ngpc_stat(4) == 1);
  fresh(); W8(0x6E, 0xC0); ngpc_advance_fc((1u << 20) - 1); CHECK(ngpc_stat(4) == 0); ngpc_advance_fc(1); CHECK(ngpc_stat(4) == 1);
  fresh(); W8(0x6E, 0xE0); ngpc_advance_fc((1u << 22) - 1); CHECK(ngpc_stat(4) == 0); ngpc_advance_fc(1); CHECK(ngpc_stat(4) == 1);
  fresh(); ngpc_advance_fc(60000); W8(0x6F, 0x4E); ngpc_advance_fc(60000); CHECK(ngpc_stat(4) == 0); ngpc_advance_fc(5536); CHECK(ngpc_stat(4) == 1);
  fresh(); W8(0x6F, 0x00); ngpc_advance_fc(65536); CHECK(ngpc_stat(4) == 1);                   /* other codes ignored */
  fresh(); W8(0x6E, 0x04); W8(0x6F, 0xB1); ngpc_advance_fc(1u << 23); CHECK(ngpc_stat(4) == 0);   /* BIOS reset sequence */
  fresh(); W8(0x6F, 0xB1); CHECK((R8(0x6E) & 0x80) == 0); W8(0x6E, 0xF0); ngpc_advance_fc((1u << 22) - 1); CHECK(ngpc_stat(4) == 0);

  /* ---------- RTC ---------- */
  fresh(); W8(0x91, 0x99); W8(0x92, 0x12); W8(0x93, 0x31); W8(0x94, 0x23); W8(0x95, 0x59); W8(0x96, 0x59); W8(0x90, 1);
  ngpc_advance_fc(FC_HZ - 1); CHECK(R8(0x96) == 0x59); ngpc_advance_fc(1);
  CHECK(R8(0x91) == 0 && R8(0x92) == 1 && R8(0x93) == 1 && R8(0x94) == 0 && R8(0x95) == 0 && R8(0x96) == 0);
  fresh(); W8(0x91, 0x01); W8(0x92, 0x02); W8(0x93, 0x28); W8(0x94, 0x23); W8(0x95, 0x59); W8(0x96, 0x59); W8(0x90, 1);
  ngpc_advance_fc(FC_HZ); CHECK(R8(0x92) == 3 && R8(0x93) == 1);                               /* non-leap */
  fresh(); W8(0x91, 0x04); W8(0x92, 0x02); W8(0x93, 0x28); W8(0x94, 0x23); W8(0x95, 0x59); W8(0x96, 0x59); W8(0x90, 1);
  ngpc_advance_fc(FC_HZ); CHECK(R8(0x92) == 2 && R8(0x93) == 0x29);                            /* leap */
  fresh(); W8(0x91, 0x25); W8(0x92, 0x04); W8(0x93, 0x30); W8(0x94, 0x23); W8(0x95, 0x59); W8(0x96, 0x59); W8(0x90, 1);
  ngpc_advance_fc(FC_HZ); CHECK(R8(0x92) == 5 && R8(0x93) == 1);
  fresh(); W8(0x96, 0x09); W8(0x90, 1); ngpc_advance_fc(FC_HZ); CHECK(R8(0x96) == 0x10);
  fresh(); W8(0x96, 0x05); W8(0x90, 0); ngpc_advance_fc(FC_HZ * 3); CHECK(R8(0x96) == 5);       /* stopped */
  fresh(); CHECK(R8(0x91) == 0x99 && R8(0x92) == 1 && R8(0x93) == 1);

  /* ---------- A/D ---------- */
  fresh(); W8(0x6D, 0x04); CHECK((R8(0x6D) & 0xC0) == 0x40);
  ngpc_advance_fc(159); CHECK(req(V_INTAD) == 0 && (R8(0x6D) & 0x80) == 0); ngpc_advance_fc(1);
  CHECK((R8(0x6D) & 0xC0) == 0x80 && req(V_INTAD) == 1);
  CHECK(bus_r16(0x60) == 0xE83F && (bus_r16(0x60) >> 6) == 0x3A0 && req(V_INTAD) == 0);
  W8(0x60, 0); CHECK(bus_r16(0x60) == 0xE83F);                                                /* read-only */

  /* ---------- input ---------- */
  fresh(); ngpc_set_buttons(BTN_A | BTN_UP | BTN_OPTION, 0); CHECK(R8(0xB0) == 0x51 && R8(0xB1) == 0x03);                       /* power released: bit0 = 1; sub battery OK, bit2 = 0 (line error flag clear) */
  ngpc_set_buttons(0, 1); CHECK(R8(0xB1) == 0x02 && ngpc_irq_poll() == 1 && C->pc == vec(V_NMI));
  ngpc_set_buttons(0, 1); CHECK(ngpc_irq_poll() == 0);                                         /* edge only */
  W8(0xB0, 0xFF); CHECK(R8(0xB0) == 0);

  /* ---------- video timing ---------- */
  fresh(); W8(0x8000, 0xC0);
  CHECK(ngpc_video_line() == 0 && R8(0x8009) == 0 && (R8(0x8010) & 0x40) == 0 && R8(0x8006) == 0xC6);
  ngpc_advance_fc(LINE_FC * 152 - 1); CHECK(R8(0x8009) == 151 && (R8(0x8010) & 0x40) == 0 && req(V_INT4) == 0);
  ngpc_advance_fc(1); CHECK(R8(0x8009) == 152 && (R8(0x8010) & 0x40) && req(V_INT4) == 1);
  ngpc_advance_fc(LINE_FC * 46 + LINE_FC - 1); CHECK(R8(0x8009) == 198 && (R8(0x8010) & 0x40));
  ngpc_advance_fc(1); CHECK(R8(0x8009) == 0 && (R8(0x8010) & 0x40) == 0 && ngpc_stat(3) == 1);
  W8(0x8009, 77); W8(0x8010, 0); CHECK(R8(0x8009) == 0);
  { int v4 = 0, t0 = 0; fresh(); W8(0x8000, 0xC0); W8(0x24, 0x00); W8(0x22, 1); W8(0x20, 0x81);
    for (uint32_t l = 0; l < LINES_TOTAL * 3; l++) { ngpc_advance_fc(LINE_FC); int a4 = req(V_INT4), a0 = req(V_INTT0); v4 += a4; t0 += a0; clearreq(); }
    CHECK(v4 == 3 && t0 == 152 * 3); }
  fresh(); W8(0x8000, 0x80); W8(0x24, 0x00); W8(0x22, 1); W8(0x20, 0x81); ngpc_advance_fc(FRAME_FC); CHECK(req(V_INTT0) == 0 && req(V_INT4) == 1);   /* HBlank enable off */
  fresh(); W8(0x8000, 0x40); ngpc_advance_fc(FRAME_FC); CHECK(req(V_INT4) == 0);
  /* timer 0 from TI0: TREG0 = 136 -> request when line 136 begins */
  fresh(); W8(0x8000, 0x40); W8(0x24, 0x00); W8(0x22, 136); W8(0x20, 0x81);
  ngpc_advance_fc(LINE_FC * 136 - 1); CHECK(req(V_INTT0) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT0) == 1 && R8(0x8009) == 136);

  /* ---------- timers 4/5: compare, software capture, TFF1 capture, flip-flops, double buffer ---------- */
  ngpc_set_prescale_unit(0);
  fresh(); W8(0x38, 0x05); W8(0x32, 10); W8(0x33, 0); W8(0x20, 0x90);              /* T4MOD: phiT1, clear on TREG5 match; run */
  ngpc_advance_fc(10 * 128 - 1); CHECK(req(V_INTTR5) == 0); ngpc_advance_fc(1); CHECK(req(V_INTTR5) == 1);
  clearreq(); ngpc_advance_fc(10 * 128); CHECK(req(V_INTTR5) == 1);               /* cleared by the match: periodic */
  fresh(); W8(0x38, 0x01); W8(0x32, 0xFF); W8(0x33, 0xFF); W8(0x20, 0x90); ngpc_advance_fc(7 * 128);
  CHECK(R8(0x38) & 0x20); W8(0x38, 0x21); CHECK(R8(0x38) & 0x20); CHECK(R8(0x34) == 0 && R8(0x35) == 0);   /* bit 5 set: no capture */
  W8(0x38, 0x01); CHECK(R8(0x34) == 7 && R8(0x35) == 0);           /* software capture: bit 5 = 0 */
  W8(0x34, 0x55); CHECK(R8(0x34) == 7);                                           /* capture registers read-only */
  fresh(); W8(0x48, 0x21); W8(0x42, 0xFF); W8(0x43, 0xFF); W8(0x20, 0xA0); ngpc_advance_fc(300 * 128); W8(0x48, 0x01);
  CHECK(R8(0x44) == (300 & 0xFF) && R8(0x45) == (300 >> 8));                      /* timer 5 / CAP3 */
  /* TFF4 inverted by TREG5 match and by writes */
  fresh(); W8(0x39, 0xCB); W8(0x38, 0x05); W8(0x32, 4); W8(0x33, 0); W8(0x20, 0x90);   /* EQ5T4 enabled */
  CHECK(ngpc_tff(4) == 0); ngpc_advance_fc(4 * 128); CHECK(ngpc_tff(4) == 1); ngpc_advance_fc(4 * 128); CHECK(ngpc_tff(4) == 0);
  W8(0x39, 0xC8 | 1); CHECK(ngpc_tff(4) == 1); W8(0x39, 0xC8 | 2); CHECK(ngpc_tff(4) == 0);
  CHECK((R8(0x39) & 3) == 3);
  /* capture mode 11: CAP1 at the TFF1 rising edge, CAP2 at the falling edge (timer 1 flip-flop 1 toggled by software) */
  fresh(); W8(0x38, 0x39); W8(0x32, 0xFF); W8(0x33, 0xFF); W8(0x20, 0x90);       /* CAP12M = 11, T4CLK = phiT1 */
  ngpc_advance_fc(5 * 128); W8(0x25, 0x04);                                        /* TFF1 <- 1 (set): rising */
  CHECK(ngpc_tff(1) == 1);
  ngpc_advance_fc(3 * 128); W8(0x25, 0x00);                                        /* TFF1 inverted -> 0: falling */
  CHECK(R8(0x34) == 5 && R8(0x36) == 8);
  /* double buffer: TREG4 takes the buffer value at the next TREG5 match */
  fresh(); W8(0x3A, 1); W8(0x38, 0x05); W8(0x30, 3); W8(0x31, 0); W8(0x32, 20); W8(0x33, 0); W8(0x20, 0x90);
  ngpc_advance_fc(3 * 128); CHECK(req(V_INTTR4) == 0);                              /* TREG4 still 0 (buffer only): UC4 3 would not match... */
  ngpc_advance_fc(17 * 128); CHECK(req(V_INTTR5) == 1);
  clearreq(); ngpc_advance_fc(3 * 128); CHECK(req(V_INTTR4) == 1);                  /* new TREG4 = 3 after the transfer */

  /* ---------- serial channel 0: transmit timing, /CTS gating, receive, overrun, /RTS ---------- */
  { ntx = nrts = 0;
    fresh(); ngpc_link_attach(tx_cb, rts_cb);
    W8(0x53, 5); W8(0x52, 0x49);                                                    /* 19200 baud, UART 8 bit, CTS enable */
    W8(0x50, 0xFC); ngpc_advance_fc(10000); CHECK(ntx == 0 && req(V_INTTX0) == 0);     /* peer /RTS deasserted: the byte stays in the buffer */
    ngpc_link_peer_rts(1); ngpc_advance_fc(100); CHECK(ntx == 0 && req(V_INTTX0) == 0);   /* moves to the shift register; INTTX0 only just before the stop bit */
    ngpc_advance_fc(2700); CHECK(ntx == 0 && req(V_INTTX0) == 0); ngpc_advance_fc(100); CHECK(ntx == 0 && req(V_INTTX0) == 1); clearreq();
    ngpc_advance_fc(200); CHECK(ntx == 0);
    ngpc_advance_fc(3200); CHECK(ntx == 1 && txlog[0] == 0xFC);
    W8(0x50, 1); W8(0x50, 2); ngpc_advance_fc(3200 * 2 + 64); CHECK(ntx == 3 && txlog[1] == 1 && txlog[2] == 2);   /* double buffered */
    W8(0x52, 0x09); ngpc_link_peer_rts(0); W8(0x50, 9); ngpc_advance_fc(4000); CHECK(ntx == 4);   /* CTSE off: sends regardless */
    fresh(); ngpc_link_attach(tx_cb, rts_cb); nrts = 0; W8(0xB2, 1); CHECK(nrts == 0); W8(0xB2, 0); CHECK(nrts == 1 && rtslog[0] == 1 && ngpc_link_rts()); W8(0xB2, 1); CHECK(nrts == 2 && rtslog[1] == 0);
    /* receive */
    fresh(); ngpc_link_attach(tx_cb, rts_cb); W8(0x53, 5); W8(0x52, 0x69);
    ngpc_link_rx(0x5A); ngpc_advance_fc(10); CHECK(req(V_INTRX0) == 1 && R8(0x50) == 0x5A); clearreq();
    fresh(); ngpc_link_attach(tx_cb, rts_cb); W8(0x53, 5); W8(0x52, 0x69);
    fresh(); ngpc_link_attach(NULL, NULL); W8(0x53, 5); W8(0x52, 0x69);                      /* no peer attached: a real overrun */
    ngpc_link_rx(7); ngpc_advance_fc(10); ngpc_link_rx(8); ngpc_advance_fc(3300);
    CHECK(R8(0x51) & 0x10); CHECK((R8(0x51) & 0x1C) == 0); CHECK(R8(0x50) == 8);             /* OERR set, cleared by the read */
    fresh(); ngpc_link_attach(tx_cb, rts_cb);
    fresh(); ngpc_link_attach(tx_cb, rts_cb); W8(0x52, 0x49); ngpc_link_rx(3); ngpc_advance_fc(10); CHECK(req(V_INTRX0) == 0);   /* RXE off: byte lost */
    ngpc_link_attach(NULL, NULL);
    fresh(); W8(0x53, 5); W8(0x52, 0x49); W8(0x50, 0x11); ngpc_advance_fc(10); CHECK(req(V_INTTX0) == 0); ngpc_advance_fc(3200); CHECK(req(V_INTTX0) == 1);   /* no peer: never blocked */
  }

  /* ---------- gear ---------- */
  fresh(); W8(0x80, 4); CHECK(R8(0x80) == 4);

  /* ---------- default prescaler: fc = 384 kHz (developer reference), phiT1 = 8/fc = 128 system ticks = 20.83 us ---------- */
  ngpc_set_prescale_unit(0);
  fresh(); W8(0x28, 0x01); W8(0x26, 6); W8(0x20, 0x84);                          /* timer 2, TREG2 = 6, phiT1: 8 kHz */
  ngpc_advance_fc(6 * 128 - 1); CHECK(req(V_INTT2) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT2) == 1);
  fresh(); W8(0x24, 0x0C); W8(0x23, 1); W8(0x20, 0x82); ngpc_advance_fc(32768 - 1); CHECK(req(V_INTT1) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT1) == 1);
  ngpc_set_prescale_unit(1);                                                      /* multiplier remains selectable */
  fresh(); W8(0x28, 0x01); W8(0x26, 6); W8(0x20, 0x84); ngpc_advance_fc(6 * 8 - 1); CHECK(req(V_INTT2) == 0); ngpc_advance_fc(1); CHECK(req(V_INTT2) == 1);
  ngpc_set_prescale_unit(0);

  /* ---------- RAS.H (0x8008): time remaining on the current line, counts down ---------- */
  fresh(); ngpc_advance_fc(0); { unsigned a = R8(0x8008); ngpc_advance_fc(100); unsigned b = R8(0x8008); ngpc_advance_fc(100); unsigned c2 = R8(0x8008);
    CHECK(a > b); CHECK(b > c2); CHECK(a - b >= 24 && a - b <= 26); CHECK(a <= (LINE_FC >> 2)); }
  fresh(); ngpc_advance_fc(LINE_FC - 4); CHECK(R8(0x8008) <= 1);

  printf("%d checks, %d failures\n", total, fails);
  return fails != 0;
}
