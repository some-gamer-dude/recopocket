#include "psg.h"
#include <math.h>
#include <string.h>

/* Clock: the Z80 and the sound chip run at 3.072 MHz = fc / 2. Tone and noise counters tick at N/16 = 192 kHz = fc / 32
   (SN76489AN block diagram). One output frame = 4 counter ticks = fc / 128 (48 kHz).

   Documented (developer reference audio chapter, SN76489AN datasheet, retail usage measured in the project):
   - Register byte: 1 RRR DDDD; R = 0/2/4 tone frequency (two bytes: low 4 bits, then 6 high bits with bit 7 = 0), 1/3/5 tone
     attenuation, 6 noise control (bit 2 feedback, bits 1-0 rate), 7 noise attenuation. Attenuation: 4 bits, 2 dB per step, 15 = off.
   - f = N / (32 n). Noise rate N/512, N/1024, N/2048 or the generator 3 output. A noise control write clears the shift register.
   - The register address is latched; later second bytes continue into the same register.
   - Port 0x4001 carries tone frequencies and the left attenuations; port 0x4000 carries the right attenuations, the noise
     control and a frequency register (register 4) used as the noise generator's own frequency. Retail drivers (115 of 116
     titles, frames 0-2400) write every attenuation to both ports and tone 1/2 frequencies only to 0x4001.

   ASSUMED (no provided document gives these; chosen for sound quality, logs/progress.md Entry 22):
   A1. Port 0x4001 = left output, port 0x4000 = right output (developer reference chapter 1.1).
   A2. Divider 0 behaves as 1.
   A3. Noise shift register: 15 bits, seed 0x4000 after a control write, white feedback = bit0 XOR bit3, periodic = bit0.
       Output = bit 0. Shifts on every counter expiry at the selected rate.
   A4. Noise rate 3 shifts on each rising edge of the noise generator's own frequency flip-flop (register 4, port 0x4000).
   A5. Output level per voice = 10^(-2*att/20) of a +/-0.2 swing (amplitude dB); four voices sum to at most 0.8 of full scale.
   A6. DAC: unsigned 8-bit, centre 0x80 (measured from retail PCM writes), 0.5 full scale, DC-blocked; silent until its first write.
   A7. Frames are formed by averaging the four 192 kHz counter ticks of each 48 kHz frame (box filter); a one-pole high-pass
       (about 15 Hz) removes DC from the final mix. Host presentation, not chip behaviour. */

enum { RING = 16384 };

static struct {
  uint16_t div[4];                 /* 0-2 tone dividers; 3 = noise generator's own divider */
  uint16_t cnt[4];
  uint8_t  out[4];                 /* flip-flop outputs 0/1 */
  uint8_t  att[2][4];              /* [0 left / 1 right][tone 0-2, noise] */
  uint8_t  nctrl;
  uint16_t lfsr, ncnt;
  uint8_t  latch[2];               /* last register byte written to each port */
  uint8_t  dac[2], dac_on[2], reprime[2];
  int      enabled;
  uint32_t acc;                    /* fc ticks not yet consumed */
  int      sub;                    /* counter ticks in the current output frame */
  float    sumL, sumR;
  float    hpL, hpR, prevL, prevR;
  float    gain;
  int16_t  ring[RING * 2];
  size_t   rd, wr, n;
} P;

static float g_lvl[16];

void psg_reset(void) {
  float g = P.gain > 0 ? P.gain : 1.0f;
  memset(&P, 0, sizeof P);
  P.gain = g;
  P.enabled = 1;
  P.lfsr = 0x4000;
  for (int s = 0; s < 2; s++) for (int c = 0; c < 4; c++) P.att[s][c] = 15;
  for (int c = 0; c < 4; c++) { P.div[c] = 1; P.cnt[c] = 1; }
  for (int i = 0; i < 15; i++) g_lvl[i] = 0.2f * powf(10.0f, -2.0f * (float)i / 20.0f);
  g_lvl[15] = 0.0f;
}

void psg_set_gain(float g) { P.gain = g; }
void psg_enable(int on) { P.enabled = on; }

static void set_att(int side, int ch, uint8_t v) { P.att[side][ch] = v & 15; }

static void write_reg(int port, uint8_t v) {
  int side = port ? 0 : 1;                         /* A1: port 1 (0x4001) = left, port 0 (0x4000) = right */
  if (v & 0x80) {
    P.latch[port] = v;
    unsigned r = (v >> 4) & 7;
    if (r == 1 || r == 3 || r == 5) set_att(side, (int)(r >> 1), v);
    else if (r == 7) set_att(side, 3, v);
    else if (r == 6) { if (port == 0) { P.nctrl = v & 7; P.lfsr = 0x4000; P.ncnt = 0; } }
    else if (r == 0 || r == 2 || r == 4) {
      int t = (int)(r >> 1);
      if (port == 0 && r == 4) t = 3;              /* 0x4000 register 4 = noise generator's own frequency */
      else if (port == 0) return;                  /* tone 1/2 frequency on the noise port: not used by retail drivers */
      P.div[t] = (uint16_t)((P.div[t] & 0x3F0) | (v & 15));
    }
  } else {
    unsigned r = (P.latch[port] >> 4) & 7;
    if (r == 0 || r == 2 || r == 4) {
      int t = (int)(r >> 1);
      if (port == 0 && r == 4) t = 3;
      else if (port == 0) return;
      P.div[t] = (uint16_t)((P.div[t] & 15) | ((v & 0x3F) << 4));
    }
  }
}

static void (*g_trace)(int, uint8_t);
void psg_set_trace(void (*f)(int, uint8_t)) { g_trace = f; }
void psg_write(int port, uint8_t v) { if (g_trace) g_trace(port & 1, v); write_reg(port & 1, v); }
void psg_dac(int side, uint8_t v) { side &= 1; if (!P.dac_on[side]) { P.dac_on[side] = 1; P.reprime[side] = 1; } P.dac[side] = v; }

static inline unsigned eff(unsigned d) { return d ? d : 1; }      /* A2 */

static void tick(void) {
  for (int c = 0; c < 3; c++) {
    if (--P.cnt[c] == 0 || P.cnt[c] > 0x3FF) { P.cnt[c] = (uint16_t)eff(P.div[c]); P.out[c] ^= 1; }
  }
  int rising = 0;
  if (--P.cnt[3] == 0 || P.cnt[3] > 0x3FF) { P.cnt[3] = (uint16_t)eff(P.div[3]); P.out[3] ^= 1; rising = P.out[3]; }
  unsigned rate = P.nctrl & 3, shift = 0;
  static const unsigned period[3] = {32, 64, 128};
  if (rate < 3) { if (++P.ncnt >= period[rate]) { P.ncnt = 0; shift = 1; } }
  else shift = (unsigned)rising;
  if (shift) {
    unsigned fb = (P.nctrl & 4) ? ((P.lfsr ^ (P.lfsr >> 3)) & 1u) : (P.lfsr & 1u);
    P.lfsr = (uint16_t)((P.lfsr >> 1) | (fb << 14));
  }
  float vo[4] = { P.out[0] ? 1.f : -1.f, P.out[1] ? 1.f : -1.f, P.out[2] ? 1.f : -1.f, (P.lfsr & 1) ? 1.f : -1.f };
  float l = 0, r = 0;
  for (int c = 0; c < 4; c++) { l += vo[c] * g_lvl[P.att[0][c]]; r += vo[c] * g_lvl[P.att[1][c]]; }
  P.sumL += l; P.sumR += r;
}

static void push(float l, float r) {
  if (P.n == RING) { P.rd = (P.rd + 1) % RING; P.n--; }
  float g = P.gain;
  l *= g; r *= g;
  if (l > 1.f) l = 1.f; if (l < -1.f) l = -1.f;
  if (r > 1.f) r = 1.f; if (r < -1.f) r = -1.f;
  P.ring[P.wr * 2] = (int16_t)lrintf(l * 32767.f);
  P.ring[P.wr * 2 + 1] = (int16_t)lrintf(r * 32767.f);
  P.wr = (P.wr + 1) % RING; P.n++;
}

void psg_advance(uint64_t fc_ticks) {
  P.acc += (uint32_t)fc_ticks;
  while (P.acc >= 32) {
    P.acc -= 32;
    if (P.enabled) tick();
    if (++P.sub == 4) {
      P.sub = 0;
      float l = P.sumL * 0.25f, r = P.sumR * 0.25f;
      P.sumL = P.sumR = 0;
      if (P.dac_on[0]) l += ((float)P.dac[0] - 128.f) * (0.5f / 128.f);   /* A6: silent until the first write, no step on entry */
      if (P.dac_on[1]) r += ((float)P.dac[1] - 128.f) * (0.5f / 128.f);
      if (P.reprime[0]) { P.reprime[0] = 0; P.prevL = l; P.hpL = 0; }
      if (P.reprime[1]) { P.reprime[1] = 0; P.prevR = r; P.hpR = 0; }
      float yl = l - P.prevL + 0.998f * P.hpL, yr = r - P.prevR + 0.998f * P.hpR;   /* A7 */
      P.prevL = l; P.prevR = r; P.hpL = yl; P.hpR = yr;
      push(yl, yr);
    }
  }
}

size_t psg_available(void) { return P.n; }

size_t psg_read(int16_t *lr, size_t frames) {
  size_t k = 0;
  while (k < frames && P.n) {
    lr[k * 2] = P.ring[P.rd * 2]; lr[k * 2 + 1] = P.ring[P.rd * 2 + 1];
    P.rd = (P.rd + 1) % RING; P.n--; k++;
  }
  return k;
}

unsigned psg_tone_div(int ch) { return P.div[ch & 3]; }
unsigned psg_att(int side, int ch) { return P.att[side & 1][ch & 3]; }
unsigned psg_noise_ctrl(void) { return P.nctrl; }
unsigned psg_noise_div(void) { return P.div[3]; }
