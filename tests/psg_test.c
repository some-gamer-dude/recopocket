#include "psg.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void both(uint8_t v) { psg_write(0, v); psg_write(1, v); }
static void tone(int ch, unsigned div, unsigned att) {
  psg_write(1, (uint8_t)(0x80 | ch * 0x20 | (div & 15))); psg_write(1, (uint8_t)((div >> 4) & 0x3F));
  both((uint8_t)(0x90 | ch * 0x20 | att));
}
static size_t render(int16_t *buf, double seconds) {
  size_t want = (size_t)(seconds * PSG_RATE), got = 0;
  while (got < want) { psg_advance(128 * 64); got += psg_read(buf + got * 2, want - got); }
  return got;
}
static double rms(const int16_t *b, size_t n, int side) { double s = 0; for (size_t i = 0; i < n; i++) { double v = b[i * 2 + side]; s += v * v; } return sqrt(s / (double)n); }
static double crossings_hz(const int16_t *b, size_t n, int side) {
  int c = 0; for (size_t i = 1; i < n; i++) if ((b[(i - 1) * 2 + side] < 0) != (b[i * 2 + side] < 0)) c++;
  return (double)c / 2.0 / ((double)n / PSG_RATE);
}
static int16_t buf[PSG_RATE * 2 * 2];

int main(void) {
  /* power-on: silent */
  psg_reset(); size_t n = render(buf, 0.1); CHECK(rms(buf, n, 0) < 1 && rms(buf, n, 1) < 1);

  /* tone 1 divider 218 = about 440 Hz on both sides */
  psg_reset(); tone(0, 218, 0); n = render(buf, 0.5); (void)n;
  n = render(buf, 0.5);
  { double f = crossings_hz(buf, n, 0); CHECK(f > 436 && f < 445); f = crossings_hz(buf, n, 1); CHECK(f > 436 && f < 445); }
  CHECK(psg_tone_div(0) == 218);

  /* frequency formula spot checks (documented: F = 3,072,000 / (32 n)) */
  psg_reset(); tone(0, 109, 0); render(buf, 0.3); n = render(buf, 0.5); { double f = crossings_hz(buf, n, 0); CHECK(f > 872 && f < 889); }
  psg_reset(); tone(0, 436, 0); render(buf, 0.3); n = render(buf, 0.5); { double f = crossings_hz(buf, n, 0); CHECK(f > 217 && f < 223); }

  /* two-byte latch: a second byte alone updates the high bits of the latched register */
  psg_reset(); psg_write(1, 0x80 | 0x0A); psg_write(1, 0x05); CHECK(psg_tone_div(0) == (0x05u << 4 | 0x0A));
  psg_write(1, 0x07); CHECK(psg_tone_div(0) == (0x07u << 4 | 0x0A));

  /* attenuation: 2 dB per step, 15 = off */
  psg_reset(); tone(0, 218, 0); render(buf, 0.2); n = render(buf, 0.5); double a0 = rms(buf, n, 0);
  psg_reset(); tone(0, 218, 5); render(buf, 0.2); n = render(buf, 0.5); double a5 = rms(buf, n, 0);
  CHECK(fabs(20 * log10(a5 / a0) + 10.0) < 0.6);
  psg_reset(); tone(0, 218, 15); render(buf, 0.2); n = render(buf, 0.3); CHECK(rms(buf, n, 0) < 1);

  /* stereo: left attenuation from 0x4001 only, right stays off */
  psg_reset(); psg_write(1, 0x80 | 0x0A); psg_write(1, 0x0D); psg_write(1, 0x90 | 0);
  render(buf, 0.2); n = render(buf, 0.3); CHECK(rms(buf, n, 0) > 1000 && rms(buf, n, 1) < 1);
  CHECK(psg_att(0, 0) == 0 && psg_att(1, 0) == 15);
  psg_reset(); psg_write(1, 0x80 | 0x0A); psg_write(1, 0x0D); psg_write(0, 0x90 | 0);
  render(buf, 0.2); n = render(buf, 0.3); CHECK(rms(buf, n, 1) > 1000 && rms(buf, n, 0) < 1);

  /* noise: control write on port 0 clears the shift register; white and periodic differ; rate select */
  psg_reset(); both(0xF0 | 0); psg_write(0, 0xE0 | 4 | 0); render(buf, 0.2);
  n = render(buf, 0.4); CHECK(rms(buf, n, 0) > 500 && rms(buf, n, 1) > 500); CHECK(psg_noise_ctrl() == 4);
  { int16_t *w = malloc(sizeof(int16_t) * 2 * 24000), *p = malloc(sizeof(int16_t) * 2 * 24000);
    psg_reset(); both(0xF0); psg_write(0, 0xE0 | 4); render(w, 0.3); size_t nw = render(w, 0.4);
    psg_reset(); both(0xF0); psg_write(0, 0xE0 | 0); render(p, 0.3); size_t np = render(p, 0.4);
    CHECK(nw == np && memcmp(w, p, nw * 4) != 0); free(w); free(p); }
  /* noise attenuation off silences it */
  psg_reset(); both(0xF0 | 15); psg_write(0, 0xE0 | 4); render(buf, 0.2); n = render(buf, 0.2); CHECK(rms(buf, n, 0) < 1);
  /* noise control on port 1 is ignored (retail drivers write it only to 0x4000) */
  psg_reset(); psg_write(1, 0xE0 | 7); CHECK(psg_noise_ctrl() == 0);
  /* noise generator's own divider (register 4 on port 0x4000) */
  psg_reset(); psg_write(0, 0x80 | 0x40 | 3); psg_write(0, 0x02); CHECK(psg_noise_div() == (0x02u << 4 | 3));
  psg_write(0, 0x90); /* tone 1 attenuation right; does not disturb divider */ CHECK(psg_noise_div() == 0x23);

  /* DAC: unsigned, centre 0x80, DC-blocked; a held offset decays */
  psg_reset(); psg_dac(0, 0x80); psg_dac(1, 0x80); n = render(buf, 0.2); CHECK(rms(buf, n, 0) < 5);
  psg_dac(0, 0xFF); n = render(buf, 0.02); CHECK(rms(buf, n, 0) > 1000 && rms(buf, n, 1) < 5);
  psg_dac(0, 0xFF); n = render(buf, 1.0); CHECK(fabs((double)buf[(n - 1) * 2]) < 4000);

  /* 0xB9 off silences the tone generators */
  psg_reset(); tone(0, 218, 0); psg_enable(0); render(buf, 0.2); n = render(buf, 0.2); CHECK(rms(buf, n, 0) < 1);

  printf("%d checks, %d failures\n", total, fails);
  return fails != 0;
}
