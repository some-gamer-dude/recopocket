/* System layer implementation. Register layouts follow the TMP95C061B SFR tables; NGPC-specific
   registers (0x80, 0x90-0x9B, 0xA0-0xBC, 0x8000-0xBFFF) follow the developer reference and BIOS usage. */
#include "ngpc.h"
#include "psg.h"
#include "t900_rt.h"
#include "z80.h"
#include "k2ge.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ state */
typedef struct { uint8_t v, reg, shift; } ich_t;
static const ich_t ICH[22] = {
  {V_INT0,0x70,0},{V_INTAD,0x70,4},{V_INT4,0x71,0},{V_INT5,0x71,4},{V_INT6,0x72,0},{V_INT7,0x72,4},
  {V_INTT0,0x73,0},{V_INTT1,0x73,4},{V_INTT2,0x74,0},{V_INTT3,0x74,4},{V_INTTR4,0x75,0},{V_INTTR5,0x75,4},
  {V_INTTR6,0x76,0},{V_INTTR7,0x76,4},{V_INTRX0,0x77,0},{V_INTTX0,0x77,4},{V_INTRX1,0x78,0},{V_INTTX1,0x78,4},
  {V_INTTC0,0x79,0},{V_INTTC1,0x79,4},{V_INTTC2,0x7A,0},{V_INTTC3,0x7A,4}};
enum { CH_INT0, CH_AD, CH_INT4, CH_INT5, CH_INT6, CH_INT7, CH_T0, CH_T1, CH_T2, CH_T3, CH_TR4, CH_TR5, CH_TR6, CH_TR7,
       CH_RX0, CH_TX0, CH_RX1, CH_TX1, CH_TC0, CH_TC1, CH_TC2, CH_TC3 };

static struct {
  t900_cpu cpu;
  uint8_t *bios; size_t nbios;
  uint8_t *rom;  size_t nrom;
  uint8_t ram[0x3000];           /* 0x4000-0x6FFF */
  uint8_t z80ram[0x1000];
  uint8_t vram[0x4000];          /* 0x8000-0xBFFF */
  uint32_t fb[K2GE_W * K2GE_H_PX];   /* rendered frame, 0x00RRGGBB */
  uint8_t io[0x100];
  /* time */
  uint64_t fc;                   /* total fc ticks */
  uint64_t run_target;           /* nominal end of the current ngpc_run budget (instruction overshoot is credited against the next call) */
  uint64_t cyc_seen;             /* cpu.cycles already converted to fc */
  uint32_t lfc, line;            /* position inside video frame */
  /* interrupt controller */
  uint8_t req[22], lvl[22];
  uint8_t dmav[4];
  bool nmi_pend, wd_pend;
  /* prescaler / timers */
  uint32_t pre;
  uint8_t  cnt[4], treg[4], tbuf[4];
  uint16_t cnt16[2];             /* 16-bit mode counters for pairs 01 and 23 */
  uint16_t uc[2], treg45[4];     /* timers 4/5: up-counters UC4/UC5, TREG4..TREG7 */
  uint16_t tbuf45[2];            /* register buffers of TREG4 / TREG6 (double buffer) */
  uint8_t  tff1, tff3, tff45[3]; /* TFF1, TFF3, TFF4, TFF5, TFF6 */
  /* serial channel 0 (link) */
  uint8_t  sio_txbuf, sio_txfull, sio_shbyte, sio_txirq; uint32_t sio_shleft;       /* transmit buffer, shift register (fc ticks left) */
  uint8_t  sio_rxbuf, sio_rxfull; uint8_t sio_q[256]; uint32_t sio_qh, sio_qn, sio_gap;
  uint8_t  peer_rts;                                                      /* 1 = peer asserts its /RTS (our /CTS) */
  /* sound CPU */
  z80_cpu z80; bool z80_on; int64_t z80_budget; uint8_t z80_comm, psg_last[2]; uint32_t psg_writes[2];
  /* watchdog */
  uint32_t wd;
  /* rtc */
  uint32_t rtc_fc;
  /* adc */
  int32_t adc_left; uint16_t adc_val[4];
  /* input */
  uint8_t pad; uint8_t power;
  struct { uint8_t state, mode; } fl[2];   /* flash command state / read mode (0 array, 1 autoselect) */
  uint8_t flash_dirty;
  uint64_t st[8];
  uint32_t vcount[0x22];            /* interrupts accepted per vector value (V>>2) */
  int blocks;
} S;

#define IO(a) S.io[(a)]
t900_cpu *ngpc_cpu(void) { return &S.cpu; }
uint8_t *ngpc_ram(void) { return S.ram; }
uint8_t *ngpc_vram(void) { return S.vram; }
uint8_t *ngpc_z80ram(void) { return S.z80ram; }
z80_cpu *ngpc_z80(void) { return &S.z80; }                 /* inspection */
uint8_t *ngpc_io(void) { return S.io; }
size_t ngpc_audio_read(int16_t *lr, size_t frames) { return psg_read(lr, frames); }
size_t ngpc_audio_available(void) { return psg_available(); }
void ngpc_audio_set_gain(float g) { psg_set_gain(g); }
uint32_t ngpc_video_line(void) { return S.line; }
uint64_t ngpc_fc(void) { return S.fc; }
const uint32_t *ngpc_framebuffer(void) { return S.fb; }
uint32_t ngpc_fb_digest(void) { uint32_t h = 2166136261u; const uint8_t *q = (const uint8_t *)S.fb; for (size_t i = 0; i < sizeof S.fb; i++) h = (h ^ q[i]) * 16777619u; return h; }
uint64_t ngpc_stat(int id) { return S.st[id & 7]; }
uint32_t ngpc_vector_count(int v) { return S.vcount[(v >> 2) % 0x22]; }
int ngpc_tff(int n) { return n == 1 ? S.tff1 : n == 3 ? S.tff3 : (n >= 4 && n <= 6) ? S.tff45[n - 4] : 0; }
void ngpc_use_blocks(int on) { S.blocks = on; }
void (*t900_swi1_hook)(t900_cpu *c);
void t900_on_halt(t900_cpu *c) { (void)c; }

/* ------------------------------------------------------------------ interrupt controller */
static int ch_of(int v) { for (int i = 0; i < 22; i++) if (ICH[i].v == v) return i; return -1; }
void ngpc_irq_raise(int vector) {
  if (vector == V_NMI) { S.nmi_pend = true; return; }
  if (vector == V_INTWD) { S.wd_pend = true; return; }
  int c = ch_of(vector); if (c >= 0) S.req[c] = 1;
}
static uint8_t int_reg_read(unsigned a) {
  uint8_t r = 0;
  for (int i = 0; i < 22; i++) if (ICH[i].reg == a) r |= (uint8_t)((S.req[i] << 3 | S.lvl[i]) << ICH[i].shift);
  return r;
}
static void int_reg_write(unsigned a, uint8_t v) {
  for (int i = 0; i < 22; i++) if (ICH[i].reg == a) {
    uint8_t n = (uint8_t)((v >> ICH[i].shift) & 0xF);
    S.lvl[i] = n & 7;
    if (!(n & 8)) S.req[i] = 0;               /* writing C=0 clears the request flip-flop */
  }
}

static uint32_t dma_rd(uint32_t a, int sz) { a &= 0xFFFFFF; return sz == 1 ? bus_r8(a) : sz == 2 ? bus_r16(a) : bus_r32(a); }
static void dma_wr(uint32_t a, int sz, uint32_t v) { a &= 0xFFFFFF; if (sz == 1) bus_w8(a, (uint8_t)v); else if (sz == 2) bus_w16(a, (uint16_t)v); else bus_w32(a, v); }

static void micro_dma(int n) {
  t900_cpu *c = &S.cpu;
  uint8_t m = c->dmam[n]; int sz = 1 << (m & 3); if (sz > 4) sz = 4;
  int type = (m >> 2) & 7;
  if (type == 5) {                                   /* counter mode */
    c->dmas[n] += 1; c->cycles += 5;
  } else {
    uint32_t v = dma_rd(c->dmas[n], sz);
    dma_wr(c->dmad[n], sz, v);
    switch (type) {
      case 0: c->dmad[n] += (uint32_t)sz; break;     /* destination INC */
      case 1: c->dmad[n] -= (uint32_t)sz; break;     /* destination DEC */
      case 2: c->dmas[n] += (uint32_t)sz; break;     /* source INC */
      case 3: c->dmas[n] -= (uint32_t)sz; break;     /* source DEC */
      default: break;                                /* fixed */
    }
    c->cycles += (sz == 4) ? 12 : 8;
  }
  S.st[0]++;
  c->dmac[n]--;
  if (c->dmac[n] == 0) { S.dmav[n] = 0; S.req[CH_TC0 + n] = 1; }
}

int ngpc_irq_poll(void) {
  t900_cpu *c = &S.cpu;
  if (S.nmi_pend) { S.nmi_pend = false; S.st[2]++; t900_interrupt(c, 0xFFFF00u + V_NMI, 7); return 1; }
  if (S.wd_pend)  { S.wd_pend = false;  t900_interrupt(c, 0xFFFF00u + V_INTWD, 7); S.st[1]++; return 1; }
  /* micro DMA: highest priority, needs IFF <= 6 and a running CPU */
  if (!c->halted && c->iff <= 6) {
    for (int n = 0; n < 4; n++) if (S.dmav[n]) {
      int ci = ch_of(S.dmav[n] << 2);
      if (ci >= 0 && S.req[ci]) { S.req[ci] = 0; micro_dma(n); return 0; }
    }
  }
  int best = -1;
  for (int i = 0; i < 22; i++) {
    if (!S.req[i] || S.lvl[i] == 0 || S.lvl[i] == 7) continue;
    if (S.lvl[i] < c->iff) continue;
    if (best < 0 || S.lvl[i] > S.lvl[best] || (S.lvl[i] == S.lvl[best] && ICH[i].v < ICH[best].v)) best = i;
  }
  if (best < 0) return 0;
  S.req[best] = 0; S.st[1]++; S.vcount[ICH[best].v >> 2]++;
  t900_interrupt(c, 0xFFFF00u + ICH[best].v, S.lvl[best]);
  return 1;
}

/* ------------------------------------------------------------------ timers */
/* Prescaler taps are the datasheet ratios 8/32/128/2048 of the prescaler base clock fc. The developer reference states
   the base clock is 384 kHz, fixed (independent of the CPU clock gear): phiT1 = 20.83 us, phiT4 = 83.33 us,
   phiT16 = 333.3 us, phiT256 = 5.333 ms. In system clock ticks (6.144 MHz) that is a multiplier of 16 on the ratios. */
#define PRESCALER_BASE_HZ 384000u          /* developer reference: prescaler base clock fc = 384 kHz fixed (phiT1 = 8/fc = 20.83 us) */
#define PRESCALE_DEFAULT (FC_HZ / PRESCALER_BASE_HZ)   /* system clock ticks per prescaler base tick = 16 */
static uint32_t g_unit = PRESCALE_DEFAULT;
void ngpc_set_prescale_unit(uint32_t unit) { g_unit = unit ? unit : PRESCALE_DEFAULT; }   /* 0 restores the default */
#define DIV_T1 (8u * g_unit)
#define DIV_T4 (32u * g_unit)
#define DIV_T16 (128u * g_unit)
#define DIV_T256 (2048u * g_unit)

static uint32_t counter8(uint8_t *cnt, uint8_t treg, uint32_t ticks) {   /* returns number of comparator matches */
  uint32_t m = 0;
  while (ticks) {
    uint32_t d = (uint32_t)((treg - *cnt) & 0xFF); if (!d) d = 256;
    if (ticks < d) { *cnt = (uint8_t)(*cnt + ticks); break; }
    ticks -= d; *cnt = 0; m++;
  }
  return m;
}
static uint32_t counter16(uint16_t *cnt, uint16_t treg, uint32_t ticks) {
  uint32_t m = 0;
  while (ticks) {
    uint32_t d = (uint32_t)((uint16_t)(treg - *cnt)); if (!d) d = 65536;
    if (ticks < d) { *cnt = (uint16_t)(*cnt + ticks); break; }
    ticks -= d; *cnt = 0; m++;
  }
  return m;
}
static void t45_capture(int k, int which);
static void tff1_set(uint8_t v) {
  if (S.tff1 == v) return;
  S.tff1 = v;
  for (int k = 0; k < 2; k++)                                       /* capture mode 11: CAP1/CAP3 at the TFF1 rise, CAP2/CAP4 at the fall */
    if (((IO(k ? 0x48 : 0x38) >> 3) & 3) == 3) t45_capture(k, v ? 0 : 1);
}
static void tff_invert_ff1(void) { tff1_set(S.tff1 ^ 1); }
/* Timers 4/5 (TMP95C061 section 3.9). k = 0: timer 4 (UC4, TREG4/5, CAP1/2, TFF4/TFF5, T4MOD 0x38, T4FFCR 0x39); k = 1: timer 5 (UC5, TREG6/7, CAP3/4, TFF6, T5MOD 0x48, T5FFCR 0x49). */
static void t45_capture(int k, int which) {
  uint8_t *cap = &IO(k ? 0x44 : 0x34); uint16_t v = S.uc[k];
  cap[which * 2] = (uint8_t)v; cap[which * 2 + 1] = (uint8_t)(v >> 8);
  uint8_t ffcr = IO(k ? 0x49 : 0x39);
  if (ffcr & (0x10 << which)) S.tff45[k ? 2 : 0] ^= 1;                /* CAPnT: invert TFF4 / TFF6 when the counter is loaded into CAPn */
  if (k == 0 && which == 1 && (IO(0x38) & 0x80)) S.tff45[1] ^= 1;     /* CAP2T5: invert TFF5 when the counter is loaded into CAP2 */
}
static void t45_match(int k, int reg) {                               /* reg 0: match with TREG4/6, 1: with TREG5/7 */
  uint8_t ffcr = IO(k ? 0x49 : 0x39);
  if (ffcr & (reg ? 8 : 4)) S.tff45[k ? 2 : 0] ^= 1;
  if (k == 0 && reg == 1 && (IO(0x38) & 0x40)) S.tff45[1] ^= 1;       /* EQ5T5 */
  if (reg == 1 && (IO(0x3A) & (k ? 2 : 1))) {                         /* double buffer: register buffer -> TREG4 / TREG6 at the match with TREG5 / TREG7 */
    S.treg45[k * 2] = S.tbuf45[k];
  }
}
/* Timer 3 output drives the Z80 interrupt input; one interrupt per RISING edge of TFF3, i.e. one per two matches.
   Basis: project lead's report that the previous one-interrupt-per-match model ran the sound at twice the speed; the reference
   emulator raises the interrupt on the rising edge only (reference only, not authoritative; no provided document states the edge). */
static void ff3_set(uint8_t v) { uint8_t old = S.tff3; S.tff3 = v; if (v && !old && S.z80_on) S.z80.irq = 1; }
static void tff_invert_ff3(void) { ff3_set(S.tff3 ^ 1); }

static void timers_advance(uint32_t seg, uint32_t ti0_pulses) {
  uint8_t trun = IO(0x20);
  uint32_t t1 = 0, t4 = 0, t16 = 0, t256 = 0;
  if (trun & 0x80) {
    uint32_t p = S.pre, q = S.pre + seg;
    t1 = q / DIV_T1 - p / DIV_T1; t4 = q / DIV_T4 - p / DIV_T4; t16 = q / DIV_T16 - p / DIV_T16; t256 = q / DIV_T256 - p / DIV_T256;
    S.pre = q % (DIV_T256 * 4u);                    /* common multiple of all divisors */
  } else S.pre = 0;
  uint8_t t01 = IO(0x24), t23 = IO(0x28), ff = IO(0x25);
  /* ---- timers 0/1 ---- */
  {
    uint32_t src0 = (t01 & 3) == 0 ? ti0_pulses : (t01 & 3) == 1 ? t1 : (t01 & 3) == 2 ? t4 : t16;
    if (((t01 >> 6) & 3) == 1) {                                  /* 16-bit timer */
      if (trun & 1) {
        uint32_t m = counter16(&S.cnt16[0], (uint16_t)(S.treg[1] << 8 | S.treg[0]), src0);
        if (m) { S.req[CH_T1] = 1; if (ff & 2) for (uint32_t k = 0; k < m; k++) tff_invert_ff1(); }
      } else S.cnt16[0] = 0;
    } else {
      uint32_t m0 = 0;
      if (trun & 1) m0 = counter8(&S.cnt[0], S.treg[0], src0); else S.cnt[0] = 0;
      if (m0) { S.req[CH_T0] = 1; if ((ff & 2) && !(ff & 1)) for (uint32_t k = 0; k < m0; k++) tff_invert_ff1(); }
      uint32_t c1 = (t01 >> 2) & 3;
      uint32_t src1 = c1 == 0 ? m0 : c1 == 1 ? t1 : c1 == 2 ? t16 : t256;
      uint32_t m1 = 0;
      if (trun & 2) m1 = counter8(&S.cnt[1], S.treg[1], src1); else S.cnt[1] = 0;
      if (m1) { S.req[CH_T1] = 1; if ((ff & 2) && (ff & 1)) for (uint32_t k = 0; k < m1; k++) tff_invert_ff1(); }
    }
  }
  /* ---- timers 2/3 ---- */
  {
    uint32_t c2 = t23 & 3;
    uint32_t src2 = c2 == 0 ? 0 : c2 == 1 ? t1 : c2 == 2 ? t4 : t16;
    if (((t23 >> 6) & 3) == 1) {
      if (trun & 4) {
        uint32_t m = counter16(&S.cnt16[1], (uint16_t)(S.treg[3] << 8 | S.treg[2]), src2);
        if (m) { S.req[CH_T3] = 1; if (ff & 0x20) for (uint32_t k = 0; k < m; k++) tff_invert_ff3(); }
      } else S.cnt16[1] = 0;
    } else {
      uint32_t m2 = 0;
      if (trun & 4) m2 = counter8(&S.cnt[2], S.treg[2], src2); else S.cnt[2] = 0;
      if (m2) { S.req[CH_T2] = 1; if ((ff & 0x20) && !(ff & 0x10)) for (uint32_t k = 0; k < m2; k++) tff_invert_ff3(); }
      uint32_t c3 = (t23 >> 2) & 3;
      uint32_t src3 = c3 == 0 ? m2 : c3 == 1 ? t1 : c3 == 2 ? t16 : t256;
      uint32_t m3 = 0;
      if (trun & 8) m3 = counter8(&S.cnt[3], S.treg[3], src3); else S.cnt[3] = 0;
      if (m3) { S.req[CH_T3] = 1; if ((ff & 0x20) && (ff & 0x10)) for (uint32_t k = 0; k < m3; k++) tff_invert_ff3(); }
    }
  }
  /* ---- timers 4/5 (16-bit; clock selects T1/T4/T16; TI4..TI7 pins not driven on this machine, capture modes 01/10 therefore never trigger) ---- */
  for (int k = 0; k < 2; k++) {
    uint8_t mod = IO(k ? 0x48 : 0x38);
    uint32_t clk = mod & 3, src = clk == 0 ? 0 : clk == 1 ? t1 : clk == 2 ? t4 : t16;
    if (!(trun & (k ? 0x20 : 0x10))) { S.uc[k] = 0; continue; }
    uint16_t ra = S.treg45[k * 2], rb = S.treg45[k * 2 + 1];
    uint32_t left = src;
    while (left) {
      uint32_t da = (uint16_t)(ra - S.uc[k]); if (!da) da = 65536;
      uint32_t db = (uint16_t)(rb - S.uc[k]); if (!db) db = 65536;
      uint32_t d = da < db ? da : db;
      if (left < d) { S.uc[k] = (uint16_t)(S.uc[k] + left); break; }
      left -= d; S.uc[k] = (uint16_t)(S.uc[k] + d);
      if (S.uc[k] == ra) { S.req[k ? CH_TR6 : CH_TR4] = 1; t45_match(k, 0); }
      if (S.uc[k] == rb) { S.req[k ? CH_TR7 : CH_TR5] = 1; t45_match(k, 1); if (mod & 4) S.uc[k] = 0; }
      ra = S.treg45[k * 2];
    }
  }
}

/* ------------------------------------------------------------------ rtc / adc / watchdog */
static uint8_t bcd_inc(uint8_t v) { return (uint8_t)(((v & 0xF) == 9) ? ((v & 0xF0) + 0x10) : v + 1); }
static uint8_t bcd_dec(uint8_t v) { return (uint8_t)(((v >> 4) * 10) + (v & 0xF)); }
static void rtc_second(void) {
  uint8_t *r = &IO(0x91);       /* yy mm dd hh mi ss, then weekday/leap */
  r[5] = bcd_inc(r[5]); if (r[5] < 0x60) return; r[5] = 0;
  r[4] = bcd_inc(r[4]);
  if (IO(0x90) & 2) {           /* alarm compare on hour/minute (register meaning inferred from BIOS use) */
    if (r[4] == IO(0x9A) && r[3] == IO(0x99) && r[2] == IO(0x98)) S.req[CH_INT0] = 1;
  }
  if (r[4] < 0x60) return; r[4] = 0;
  r[3] = bcd_inc(r[3]); if (r[3] < 0x24) return; r[3] = 0;
  r[6] = (uint8_t)((r[6] & 0xF0) | (((r[6] & 0xF) + 1) % 7));
  static const uint8_t dim[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
  int mon = bcd_dec(r[1]); if (mon < 1 || mon > 12) mon = 1;
  int yy = bcd_dec(r[0]), days = dim[mon - 1] + ((mon == 2 && yy % 4 == 0) ? 1 : 0);
  if (bcd_dec(r[2]) < days) { r[2] = bcd_inc(r[2]); return; }
  r[2] = 1;
  if (mon < 12) { r[1] = bcd_inc(r[1]); return; }
  r[1] = 1; r[0] = bcd_inc(r[0]); if (r[0] > 0x99) r[0] = 0;
}

static void adc_advance(uint32_t seg) {
  if (S.adc_left <= 0) return;
  S.adc_left -= (int32_t)seg;
  if (S.adc_left <= 0) {
    S.adc_left = 0;
    unsigned ch = IO(0x6D) & 3;
    uint16_t v = S.adc_val[ch];
    IO(0x60 + ch * 2) = (uint8_t)(0x3F | ((v & 3) << 6)); IO(0x61 + ch * 2) = (uint8_t)(v >> 2);
    IO(0x6D) = (uint8_t)((IO(0x6D) & ~0x44) | 0x80);          /* EOCF=1, busy 0, start cleared */
    S.req[CH_AD] = 1;
  }
}

static uint32_t wd_period(void) { static const uint32_t sh[4] = {16, 18, 20, 22}; return 1u << sh[(IO(0x6E) >> 5) & 3]; }

/* ------------------------------------------------------------------ video timing */
static void line_event(void) {
  uint32_t old = S.line;
  if (old < LINES_VISIBLE) k2ge_render_line(S.vram, old, &S.fb[old * K2GE_W]);
  S.line = (S.line + 1) % ((S.vram[0x06] < LINES_VISIBLE ? LINES_VISIBLE : S.vram[0x06]) + 1u);   /* 0x8006 = last line index */
  S.lfc = 0;
  (void)old;
  if (S.line == LINES_VISIBLE) {
    S.vram[0x10] |= 0x40;                                   /* VBlank status */
    if (S.vram[0x00] & 0x80) S.req[CH_INT4] = 1;
  } else if (S.line == 0) {
    S.vram[0x10] &= (uint8_t)~0x40; S.st[3]++;
  }
}

static void (*g_z80_hook)(z80_cpu *);
void ngpc_set_z80_hook(void (*h)(z80_cpu *)) { g_z80_hook = h; }   /* inspection: called after every sound CPU instruction */
/* ------------------------------------------------------------------ serial channel 0 (EXT link)

   19200 8N1 UART per the link documentation; /RTS = bit 0 of port 0xB2 (0 = asserted), /CTS = peer /RTS gating the transmitter when SC0MOD<CTSE> = 1.
   Without an attached peer the transmitter is never blocked and transmitted bytes are discarded (assumption). */
static void (*g_link_tx)(uint8_t), (*g_link_rts)(int); static int g_link_on;
void ngpc_link_attach(void (*tx)(uint8_t byte), void (*rts)(int asserted)) { g_link_tx = tx; g_link_rts = rts; g_link_on = tx != NULL; S.peer_rts = 0; }
/* Host-to-guest staging admission.  A byte that cannot be admitted is reported to the caller rather
   than silently dropped: the host staging overflow is a transport condition and must stay distinct
   from the guest UART receiver overrun (OERR in SC0CR).  UART register behaviour, timing, interrupt
   generation and buffer semantics are unchanged; only the admission result is exposed. */
int ngpc_link_rx(uint8_t b) {
  if (S.sio_qn >= sizeof S.sio_q) { S.st[7]++; return 0; }   /* staging overflow: byte declined */
  S.sio_q[(S.sio_qh + S.sio_qn) & 255] = b; S.sio_qn++; S.st[6]++;
  return 1;
}
void ngpc_link_peer_rts(int asserted) { S.peer_rts = asserted ? 1 : 0; }
int  ngpc_link_rts(void) { return !(IO(0xB2) & 1); }
uint64_t ngpc_link_stat(int id) { return S.st[6 + (id & 1)]; }
static uint32_t sio_byte_fc(void) {                                    /* 10 bit times */
  uint8_t br = IO(0x53), s = br & 15; if (!s) s = 16;
  static const uint32_t div[4] = { 4, 16, 64, 256 };                   /* BR0CK: phiT0, phiT2, phiT8, phiT32 */
  return 10u * 16u * s * div[(br >> 4) & 3];
}
static int sio_cts(void) { return !(IO(0x52) & 0x40) || !g_link_on || S.peer_rts; }
static void sio_start_shift(void) {
  S.sio_shbyte = S.sio_txbuf; S.sio_txfull = 0; S.sio_shleft = sio_byte_fc(); S.sio_txirq = 1;   /* INTTX0 follows just before the stop bit (UART send timing) */
}
static void sio_advance(uint32_t seg) {                                /* exact within the step: events are processed in time order */
  while (1) {
    if (!S.sio_shleft && S.sio_txfull && sio_cts()) sio_start_shift();
    uint32_t step = seg;
    if (S.sio_shleft && S.sio_shleft < step) step = S.sio_shleft;
    uint32_t stopbit = sio_byte_fc() / 10;
    if (S.sio_txirq && S.sio_shleft > stopbit && S.sio_shleft - stopbit < step) step = S.sio_shleft - stopbit;
    if (S.sio_qn && S.sio_gap && S.sio_gap < step) step = S.sio_gap;
    if (S.sio_shleft) { S.sio_shleft -= step; if (S.sio_txirq && S.sio_shleft <= stopbit) { S.sio_txirq = 0; S.req[CH_TX0] = 1; } if (!S.sio_shleft && g_link_on && g_link_tx) g_link_tx(S.sio_shbyte); }
    S.sio_gap = S.sio_gap > step ? S.sio_gap - step : 0;
    seg -= step;
    if (S.sio_qn && !S.sio_gap) {
      uint8_t b = S.sio_q[S.sio_qh]; S.sio_qh = (S.sio_qh + 1) & 255; S.sio_qn--; S.sio_gap = sio_byte_fc();
      if (IO(0x52) & 0x20) {                                            /* RXE */
        if (S.sio_rxfull) IO(0x51) |= 0x10;                             /* OERR: previous byte not read */
        S.sio_rxbuf = b; S.sio_rxfull = 1; S.req[CH_RX0] = 1;
      }
      continue;
    }
    if (!seg && !(S.sio_txfull && !S.sio_shleft && sio_cts())) break;
    if (!seg) continue;
    if (!step && !S.sio_shleft && !S.sio_qn) break;
  }
}

void ngpc_advance_fc(uint64_t ticks) {
  while (ticks) {
    uint32_t seg = (uint32_t)(ticks < (LINE_FC - S.lfc) ? ticks : (LINE_FC - S.lfc));
    if (seg > 4096) seg = 4096;
    int end_of_line = (S.lfc + seg == LINE_FC);
    uint32_t ti0 = (end_of_line && S.line < LINES_VISIBLE && (S.vram[0] & 0x40)) ? 1u : 0u;
    timers_advance(seg, ti0);
    if (S.z80_on) { S.z80_budget += seg; while (S.z80_budget > 0 && S.z80_on) { S.z80_budget -= 2 * z80_step(&S.z80); if (g_z80_hook) g_z80_hook(&S.z80); } }   /* 3.072 MHz = fc / 2 */
    adc_advance(seg);
    sio_advance(seg);
    if (IO(0x90) & 1) { S.rtc_fc += seg; while (S.rtc_fc >= FC_HZ) { S.rtc_fc -= FC_HZ; rtc_second(); } }
    if (IO(0x6E) & 0x80) { S.wd += seg; if (S.wd >= wd_period()) { S.wd = 0; S.st[4]++; S.wd_pend = true; } } else S.wd = 0;
    psg_advance(seg);
    S.lfc += seg; S.fc += seg; ticks -= seg;
    if (S.lfc >= LINE_FC) line_event();
  }
}


/* ------------------------------------------------------------------ cartridge flash (AMD-style command set) */
/* Chip 0 at 0x200000 (up to 2 MB), chip 1 at 0x800000 for 4 MB images. Command addresses 0x5555 / 0x2AAA.
   Autoselect: +0 manufacturer 0x98, +1 device (0xAB 4 Mbit, 0x2C 8 Mbit, 0x2F 16 Mbit), +2 block protect, +3 0x80.
   Programming clears bits only; erase sets a block to 0xFF. Block map: 64 KB blocks, top 64 KB split 32/8/8/16 KB. */
static size_t chip_size(int ch) {
  if (ch == 0) return S.nrom > 0x200000 ? 0x200000 : S.nrom;
  return S.nrom > 0x200000 ? S.nrom - 0x200000 : 0;
}
static uint8_t *chip_data(int ch) { return ch == 0 ? S.rom : S.rom + 0x200000; }
static uint8_t flash_read(int ch, uint32_t off) {
  size_t sz = chip_size(ch);
  if (!sz || off >= 0x200000) return 0xFF;
  if (S.fl[ch].mode == 1) {
    switch (off & 3) {
      case 0: return 0x98;
      case 1: return sz >= 0x200000 ? 0x2F : sz >= 0x100000 ? 0x2C : 0xAB;
      case 2: return 0x00;
      default: return 0x80;
    }
  }
  return off < sz ? chip_data(ch)[off] : 0xFF;
}
static void flash_erase_block(int ch, uint32_t off) {
  size_t sz = chip_size(ch); uint32_t lo, hi;
  if (off >= sz) return;
  if (off >= sz - 0x10000) {
    uint32_t t = (uint32_t)(sz - 0x10000), r = off - t;
    if (r < 0x8000) { lo = t; hi = t + 0x8000; }
    else if (r < 0xA000) { lo = t + 0x8000; hi = t + 0xA000; }
    else if (r < 0xC000) { lo = t + 0xA000; hi = t + 0xC000; }
    else { lo = t + 0xC000; hi = (uint32_t)sz; }
  } else { lo = off & ~0xFFFFu; hi = lo + 0x10000; }
  memset(chip_data(ch) + lo, 0xFF, hi - lo); S.flash_dirty = 1;
}
static void flash_write(int ch, uint32_t off, uint8_t v) {
  size_t sz = chip_size(ch); if (!sz) return;
  uint8_t *st = &S.fl[ch].state; uint32_t a = off & 0x7FFF;
  switch (*st) {
    case 0: *st = (a == 0x5555 && v == 0xAA) ? 1 : 0; if (v == 0xF0) S.fl[ch].mode = 0; break;
    case 1: *st = (a == 0x2AAA && v == 0x55) ? 2 : 0; break;
    case 2:
      *st = 0;
      if (a == 0x5555) { if (v == 0xF0) S.fl[ch].mode = 0; else if (v == 0x90) S.fl[ch].mode = 1; else if (v == 0xA0) *st = 3; else if (v == 0x80) *st = 4; }
      break;
    case 3: if (off < sz) { chip_data(ch)[off] &= v; S.flash_dirty = 1; } *st = 0; S.fl[ch].mode = 0; break;
    case 4: *st = (a == 0x5555 && v == 0xAA) ? 5 : 0; break;
    case 5: *st = (a == 0x2AAA && v == 0x55) ? 6 : 0; break;
    case 6:
      *st = 0;
      if (a == 0x5555 && v == 0x10) { memset(chip_data(ch), 0xFF, sz); S.flash_dirty = 1; }
      else if (v == 0x30) flash_erase_block(ch, off);
      S.fl[ch].mode = 0;
      break;
  }
}
uint8_t *ngpc_cart_image(size_t *n) { if (n) *n = S.nrom; return S.rom; }
int ngpc_cart_dirty(void) { return S.flash_dirty; }

/* ------------------------------------------------------------------ sound CPU bus */
static int g_mbx_block;
void ngpc_mailbox_block(int on) { g_mbx_block = on; }                                   /* sound test: ignore the main CPU's mailbox writes */
void ngpc_mailbox_send(uint8_t cmd) { S.z80_comm = cmd; if (S.z80_on) S.z80.nmi = 1; }   /* sound test: command byte + Z80 NMI */
/* Z80 view: 0x0000-0x0FFF shared RAM, 0x4000/0x4001 PSG write ports, 0x8000 comm byte, write to 0xC000 raises INT5. */
uint8_t z80_bus_r8(uint16_t a) {
  if (a < 0x1000) return S.z80ram[a];
  if (a == 0x8000) return S.z80_comm;
  return 0xFF;
}
void z80_bus_w8(uint16_t a, uint8_t v) {
  if (a < 0x1000) S.z80ram[a] = v;
  else if (a == 0x4000 || a == 0x4001) { S.psg_last[a & 1] = v; S.psg_writes[a & 1]++; psg_write(a & 1, v); }
  else if (a == 0x8000) S.z80_comm = v;
  else if (a == 0xC000) ngpc_irq_raise(V_INT5);
}
uint8_t z80_bus_in(uint16_t port) { (void)port; return 0xFF; }
void z80_bus_out(uint16_t port, uint8_t v) { (void)port; (void)v; }

/* ------------------------------------------------------------------ bus */
static uint8_t io_read(unsigned a) {
  switch (a) {
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77: case 0x78: case 0x79: case 0x7A:
      return int_reg_read(a);
    case 0x25: return (uint8_t)((IO(0x25) & 0x33) | 0xCC);          /* FF1C/FF3C read as 11 */
    case 0x50: S.sio_rxfull = 0; return S.sio_rxbuf;
    case 0x51: { uint8_t v = IO(0x51); IO(0x51) &= (uint8_t)~0x1C; return v; }   /* error flags clear on read */
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67:
      S.req[CH_AD] = 0;                                              /* reading the result clears INTAD */
      return IO(a);
    case 0x7C: case 0x7D: case 0x7E: case 0x7F: return S.dmav[a - 0x7C];
    case 0xB0: return S.pad;
    case 0xB1: return (uint8_t)((S.power ? 0 : 1) | 2);                /* bit0 power button (1 = released), bit1 sub battery OK, bit2 = 0 (line error flag clear) */
    case 0xBC: return S.z80_comm;
    default: return IO(a);
  }
}
static void io_write(unsigned a, uint8_t v) {
  switch (a) {
    case 0x20: IO(a) = v; break;                                     /* run bits handled by the counters */
    case 0x22: case 0x23: case 0x26: case 0x27: {
      int n = a == 0x22 ? 0 : a == 0x23 ? 1 : a == 0x26 ? 2 : 3;
      IO(a) = v;
      int de = (n == 0 && (IO(0x29) & 1)) || (n == 2 && (IO(0x29) & 2));
      if (de) S.tbuf[n] = v; else { S.treg[n] = v; S.tbuf[n] = v; }
      break;
    }
    case 0x29: IO(a) = v & 3; break;
    case 0x50:
      S.sio_txbuf = v; S.sio_txfull = 1;
      if (!S.sio_shleft && sio_cts()) sio_start_shift();
      break;
    case 0x51: IO(a) = (uint8_t)((IO(a) & 0x9C) | (v & 0x63)); break;
    case 0xB2: { uint8_t old = IO(a); IO(a) = v; if ((old ^ v) & 1) { if (g_link_on && g_link_rts) g_link_rts(!(v & 1)); } break; }
    case 0x25:
      IO(a) = v;
      switch ((v >> 2) & 3) { case 0: tff_invert_ff1(); break; case 1: tff1_set(1); break; case 2: tff1_set(0); break; default: break; }
      switch ((v >> 6) & 3) { case 0: ff3_set(S.tff3 ^ 1); break; case 1: ff3_set(1); break; case 2: ff3_set(0); break; default: break; }
      break;
    case 0x30: case 0x31: case 0x32: case 0x33: case 0x40: case 0x41: case 0x42: case 0x43: {
      IO(a) = v; int k = a >= 0x40 ? 1 : 0, reg = (a & 2) ? 1 : 0, hi = a & 1;
      uint16_t *r = &S.treg45[k * 2 + reg];
      uint16_t *b = &S.tbuf45[k];
      int dbuf = reg == 0 && (IO(0x3A) & (k ? 2 : 1));               /* TREG4 / TREG6 double buffer enabled: writes go to the register buffer only */
      uint16_t nv_r = (uint16_t)(hi ? ((*r & 0x00FF) | (v << 8)) : ((*r & 0xFF00) | v));
      uint16_t nv_b = (uint16_t)(hi ? ((*b & 0x00FF) | (v << 8)) : ((*b & 0xFF00) | v));
      if (reg == 0) { *b = nv_b; if (!dbuf) *r = nv_r; } else *r = nv_r;
      break;
    }
    case 0x34: case 0x35: case 0x36: case 0x37: case 0x44: case 0x45: case 0x46: case 0x47: break;   /* capture registers are read-only */
    case 0x38: case 0x48: {
      int k = a == 0x48;
      IO(a) = (uint8_t)(v | 0x20);                                      /* CAP1IN / CAP3IN read as 1 */
      if (!(v & 0x20)) t45_capture(k, 0);                              /* writing 0: software capture of the up-counter into CAP1 / CAP3 */
      break;
    }
    case 0x39: case 0x49: {
      int k = a == 0x49;
      IO(a) = (uint8_t)(v | 0x03 | (k ? 0 : 0xC0));                    /* TFFnC fields read as 11 */
      switch (v & 3) { case 0: S.tff45[k ? 2 : 0] ^= 1; break; case 1: S.tff45[k ? 2 : 0] = 1; break; case 2: S.tff45[k ? 2 : 0] = 0; break; default: break; }
      if (!k) switch ((v >> 6) & 3) { case 0: S.tff45[1] ^= 1; break; case 1: S.tff45[1] = 1; break; case 2: S.tff45[1] = 0; break; default: break; }
      break;
    }
    case 0x3A: IO(a) = v & 0x0F; break;                              /* DB4EN, DB6EN; PG0T, PG1T stored, pattern generator not modelled */
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77: case 0x78: case 0x79: case 0x7A:
      int_reg_write(a, v); break;
    case 0x7C: case 0x7D: case 0x7E: case 0x7F: IO(a) = v & 0x1F; S.dmav[a - 0x7C] = v & 0x1F; break;
    case 0x6D:
      IO(a) = (uint8_t)((IO(a) & 0xC0) | (v & 0x3F));
      if (v & 4) { S.adc_left = 160; IO(a) = (uint8_t)((IO(a) & ~0x80) | 0x40); }       /* start: EOCF cleared, busy */
      break;
    case 0x6E: IO(a) = v; break;
    case 0x6F:
      if (v == 0x4E) S.wd = 0;
      else if (v == 0xB1) IO(0x6E) &= 0x7F;                           /* disable code */
      break;
    case 0x80: IO(a) = v & 7; break;
    case 0x90: IO(a) = v; break;
    case 0x60: case 0x61: case 0x62: case 0x63: case 0x64: case 0x65: case 0x66: case 0x67: break;   /* read-only */
    case 0xB0: case 0xB1: break;                                      /* inputs */
    case 0xB8:                                                        /* 0x55 start (reset + run), 0xAA stop */
      IO(a) = v;
      if (v == 0x55) { z80_reset(&S.z80); S.z80_on = true; S.z80_budget = 0; }
      else if (v == 0xAA) S.z80_on = false;
      break;
    case 0xA0: case 0xA1: IO(a) = v; psg_write((int)(a & 1), v); break;        /* direct PSG writes (noise side, tone side) */
    case 0xA2: case 0xA3: IO(a) = v; psg_dac((int)(a & 1), v); break;           /* DAC left, right */
    case 0xB9: IO(a) = v; if (v == 0x55) psg_enable(1); else if (v == 0xAA) psg_enable(0); break;
    case 0xBA: if (g_mbx_block) break; IO(a) = v; if (S.z80_on) S.z80.nmi = 1; break;
    case 0xBC: if (g_mbx_block) break; S.z80_comm = v; break;
    default: IO(a) = v; break;
  }
}

static uint8_t vram_read(unsigned a) {      /* a: offset within 0x8000-0xBFFF */
  switch (a) {
    case 0x08: return (uint8_t)((LINE_FC - S.lfc) >> 2);   /* documented: time remaining on the current line; scale (4 states per step) not documented */
    case 0x09: return (uint8_t)S.line;
    default: return S.vram[a];
  }
}
static void vram_write(unsigned a, uint8_t v) {
  if (a == 0x08 || a == 0x09 || a == 0x10) return;                   /* read-only */
  if (a >= 0x200 && a < 0x400 && (a & 1)) v &= 0x0F;                  /* colour RAM: 12 bits per entry */
  else if (a >= 0xC00 && a < 0xD00) v &= 0x0F;                        /* sprite palette numbers */
  else if (a == 0x7E2) { if (S.cpu.pc < 0xFF0000u) return; v &= 0x80; }   /* colour mode: BIOS only */
  else if (a == 0x06 && v < LINES_VISIBLE) v = LINES_VISIBLE;
  S.vram[a] = v;
}

static void (*g_read_hook)(uint32_t addr, int size);     /* inspection: data reads (not instruction fetches) */
static void (*g_exec_hook)(uint32_t pc);                  /* inspection: before every interpreted instruction */
void ngpc_set_read_hook(void (*h)(uint32_t, int)) { g_read_hook = h; }
void ngpc_set_exec_hook(void (*h)(uint32_t)) { g_exec_hook = h; }
static uint8_t rd8(uint32_t a) {
  a &= 0xFFFFFF;
  if (a < 0x100) return io_read(a);
  if (a >= 0x4000 && a < 0x7000) return S.ram[a - 0x4000];
  if (a >= 0x7000 && a < 0x8000) return S.z80ram[a - 0x7000];
  if (a >= 0x8000 && a < 0xC000) return vram_read(a - 0x8000);
  if (a >= 0x200000 && a < 0x400000) return flash_read(0, a - 0x200000);
  if (a >= 0x800000 && a < 0xA00000) return flash_read(1, a - 0x800000);
  if (a >= 0xFF0000) { size_t o = a - 0xFF0000; return o < S.nbios ? S.bios[o] : 0xFF; }
  return 0;
}
uint8_t bus_r8(uint32_t a) { if (g_read_hook) g_read_hook(a, 1); return rd8(a); }
uint8_t bus_fetch8(uint32_t a) { return rd8(a); }
uint16_t bus_r16(uint32_t a) { if (g_read_hook) g_read_hook(a, 2); return (uint16_t)(rd8(a) | rd8(a + 1) << 8); }
uint32_t bus_r32(uint32_t a) { if (g_read_hook) g_read_hook(a, 4); return rd8(a) | rd8(a + 1) << 8 | rd8(a + 2) << 16 | (uint32_t)rd8(a + 3) << 24; }
void bus_w8(uint32_t a, uint8_t v) {
  a &= 0xFFFFFF;
  if (a < 0x100) io_write(a, v);
  else if (a >= 0x4000 && a < 0x7000) S.ram[a - 0x4000] = v;
  else if (a >= 0x7000 && a < 0x8000) S.z80ram[a - 0x7000] = v;
  else if (a >= 0x8000 && a < 0xC000) vram_write(a - 0x8000, v);
  else if (a >= 0x200000 && a < 0x400000) flash_write(0, a - 0x200000, v);
  else if (a >= 0x800000 && a < 0xA00000) flash_write(1, a - 0x800000, v);
}
void bus_w16(uint32_t a, uint16_t v) { bus_w8(a, (uint8_t)v); bus_w8(a + 1, (uint8_t)(v >> 8)); }
void bus_w32(uint32_t a, uint32_t v) { bus_w16(a, (uint16_t)v); bus_w16(a + 2, (uint16_t)(v >> 16)); }

/* ------------------------------------------------------------------ lifecycle */
void ngpc_set_buttons(uint8_t mask, int power) {
  S.pad = mask & 0x7F;
  if (power && !S.power) S.nmi_pend = true;                          /* power button edge -> NMI */
  S.power = (uint8_t)(power != 0);
}

int ngpc_init(const uint8_t *bios, size_t nbios, const uint8_t *rom, size_t nrom) {
  free(S.bios); free(S.rom);
  S.bios = malloc(nbios ? nbios : 1); S.rom = malloc(nrom ? nrom : 1);
  if (!S.bios || !S.rom) return -1;
  memcpy(S.bios, bios, nbios); S.nbios = nbios; memcpy(S.rom, rom, nrom); S.nrom = nrom;
  ngpc_reset();
  return 0;
}

void ngpc_reset(void) {
  uint8_t *b = S.bios, *r = S.rom; size_t nb = S.nbios, nr = S.nrom; int blocks = S.blocks;
  memset(&S, 0, sizeof S);
  S.bios = b; S.rom = r; S.nbios = nb; S.nrom = nr; S.blocks = blocks;
  IO(0xB2) = 1;
  psg_reset();
  IO(0x6E) = 0x80;                          /* WDMOD: WDTE=1 after reset */
  IO(0x38) = IO(0x48) = 0x20; IO(0x39) = 0xC3; IO(0x49) = 0x03;   /* T4MOD/T5MOD: CAP1IN/CAP3IN = 1; FFCR field reads 11 */
  IO(0x6D) = 0; IO(0x25) = 0xCC;
  S.vram[0x06] = 0xC6;                      /* frame rate register reset value */
  S.adc_val[0] = 0x3A0; S.adc_val[1] = S.adc_val[2] = S.adc_val[3] = 0x3FF;
  IO(0x91) = 0x99; IO(0x92) = 1; IO(0x93) = 1;
  t900_reset(&S.cpu);
}

/* ------------------------------------------------------------------ execution */
/* one scheduling unit: a recompiled block when present at pc, otherwise one instruction. With blocks
   disabled the interpreter runs the same unit boundaries so both modes poll hardware at identical points. */
static void sync_hw(void) {
  t900_cpu *c = &S.cpu;
  uint64_t d = c->cycles - S.cyc_seen;
  if (d) { S.cyc_seen = c->cycles; ngpc_advance_fc(d << (IO(0x80) & 7)); }
}

void ngpc_run(uint64_t fc_ticks) {
  t900_cpu *c = &S.cpu;
  if (S.run_target + 4096 < S.fc || S.run_target > S.fc + 4096) S.run_target = S.fc;   /* budget not in step with the clock (other advance calls): resynchronise */
  S.run_target += fc_ticks; uint64_t target = S.run_target;
  while (S.fc < target) {
    sync_hw();
    ngpc_irq_poll();
    if (c->halted) { c->cycles += 16; continue; }          /* idle until an interrupt arrives */
    rt_block_fn fn = rt_lookup(c->pc);
    if (fn && S.blocks) { c->pc = fn(c); S.st[5]++; }
    else {
      /* interpreter: one instruction; from a block leader keep going until the unit a recompiled block would
         cover has ended (control transfer, next block leader, or halt), so both modes poll at the same points */
      if (fn) {
        for (;;) {
          uint32_t pc0 = c->pc; t900_insn in; bool ok = t900_decode(pc0, &in);
          if (g_exec_hook) g_exec_hook(pc0);
          t900_step(c);
          if (!ok || c->halted || t900_is_term(&in) || rt_lookup(c->pc)) break;
        }
      } else { if (g_exec_hook) g_exec_hook(c->pc); t900_step(c); }
    }
  }
}

uint32_t ngpc_digest(void) {
  uint32_t h = 2166136261u;
#define MIX(p, n) do { const uint8_t *q = (const uint8_t *)(p); for (size_t i = 0; i < (n); i++) h = (h ^ q[i]) * 16777619u; } while (0)
  MIX(&S.cpu, sizeof S.cpu); MIX(S.ram, sizeof S.ram); MIX(S.z80ram, sizeof S.z80ram); MIX(S.vram, sizeof S.vram); MIX(S.io, sizeof S.io);
  MIX(S.req, sizeof S.req); MIX(S.lvl, sizeof S.lvl); MIX(S.cnt, 4); MIX(&S.z80, sizeof S.z80); MIX(&S.z80_comm, 1); MIX(&S.fc, 8); MIX(&S.line, 4); MIX(&S.lfc, 4); MIX(&S.pre, 4);
  return h;
}
