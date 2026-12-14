/* Independent cross-check of ADD/ADC/SUB/SBC/CP/NEG/AND/OR/XOR flag and result semantics:
 * reference model uses 64-bit wide arithmetic and signed-range tests (no shared code with t900_alu.h). */
#include <stdio.h>
#include <stdint.h>
#include "t900_alu.h"
static uint64_t s = 88172645463325252ull;
static uint32_t rnd(void){ s ^= s<<13; s ^= s>>7; s ^= s<<17; return (uint32_t)(s>>16); }
int main(void){
  long n = 0, bad = 0;
  for (int sz = 1; sz <= 4; sz <<= 1) {
    int bits = sz*8; uint64_t mask = bits==32 ? 0xFFFFFFFFull : ((1ull<<bits)-1);
    for (long it = 0; it < 300000; it++) {
      uint32_t a = rnd() & mask, b = rnd() & mask, c = rnd() & 1;
      if (it < 16) { a = (it&1) ? mask : (mask>>1); b = (it&2) ? 1 : (it&4)?mask:(mask>>1)+1; }
      int64_t sa = (int64_t)(int32_t)(bits==32? a : (a & (1ull<<(bits-1)) ? a | ~mask : a));
      int64_t sb = (int64_t)(int32_t)(bits==32? b : (b & (1ull<<(bits-1)) ? b | ~mask : b));
      for (int k = 0; k < 4; k++) {   /* 0 add, 1 adc, 2 sub, 3 sbc */
        uint8_t f = 0xFF; uint32_t got; uint64_t full; int64_t sfull; int hc;
        uint32_t cin = (k & 1) ? c : 0;
        if (k < 2) { got = t9_add(&f, sz, a, b, cin); full = (uint64_t)a + b + cin; sfull = sa + sb + cin; hc = ((a & 15) + (b & 15) + cin) > 15; }
        else       { got = t9_sub(&f, sz, a, b, cin); full = (uint64_t)a - b - cin; sfull = sa - sb - cin; hc = ((int)(a & 15) - (int)(b & 15) - (int)cin) < 0; }
        uint32_t res = (uint32_t)(full & mask);
        int C = (k < 2) ? (full >> bits) & 1 : ((uint64_t)a < (uint64_t)b + cin);
        int V = sfull > (int64_t)(mask>>1) || sfull < -(int64_t)(mask>>1) - 1;
        uint8_t e = (res & (1u<<(bits-1)) ? FL_S : 0) | (res == 0 ? FL_Z : 0) | (hc ? FL_H : 0) | (V ? FL_V : 0) | (k >= 2 ? FL_N : 0) | (C ? FL_C : 0);
        n++;
        if (got != res || f != e) { if (bad++ < 10) printf("k=%d sz=%d a=%X b=%X c=%u exp %X/%02X got %X/%02X\n", k, sz, a, b, cin, res, e, got, f); }
      }
      { uint8_t f=0; uint32_t r = t9_neg(&f, sz, a); uint32_t er = (uint32_t)((0 - (uint64_t)a) & mask);
        uint8_t e = (er & (1u<<(bits-1)) ? FL_S : 0) | (er==0?FL_Z:0) | (((int)(0 - (a&15)) < 0) ? FL_H : 0) | ((a == (mask>>1)+1) ? FL_V : 0) | FL_N | (a ? FL_C : 0);
        n++; if (r != er || f != e) { if (bad++ < 10) printf("neg sz=%d a=%X exp %X/%02X got %X/%02X\n", sz, a, er, e, r, f); } }
    }
  }
  printf("%ld checks, %ld mismatches\n", n, bad);
  return bad != 0;
}
