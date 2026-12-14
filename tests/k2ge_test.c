/* K2GE renderer checks. The video RAM image is built directly and one line is rendered.
   Colour words are 0x0BGR: 0x00F = red, 0x0F0 = green, 0xF00 = blue. */
#include "k2ge.h"
#include <stdio.h>
#include <string.h>
static int total, fails;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
#define RED 0xFF0000u
#define GRN 0x00FF00u
#define BLU 0x0000FFu
static uint8_t v[0x4000]; static uint32_t px[160];
static void w16(unsigned a, unsigned x) { v[a] = (uint8_t)x; v[a + 1] = (uint8_t)(x >> 8); }
static void clear(void) { memset(v, 0, sizeof v); v[4] = 160; v[5] = 152; v[0x118] = 0x80; }
static void tilerow(unsigned t, unsigned row, unsigned word) { w16(0x2000 + t * 16 + row * 2, word); }
static void solid(unsigned t, unsigned idx) { for (int r = 0; r < 8; r++) tilerow(t, r, idx * 0x5555); }
static void spr(int n, unsigned tile, unsigned fl, unsigned x, unsigned y, unsigned pal) { v[0x800 + n * 4] = (uint8_t)tile; v[0x801 + n * 4] = (uint8_t)fl; v[0x802 + n * 4] = (uint8_t)x; v[0x803 + n * 4] = (uint8_t)y; v[0xC00 + n] = (uint8_t)pal; }
static void col(unsigned idx, unsigned c) { w16(0x200 + idx * 2, c); }
static void line(unsigned y) { k2ge_render_line(v, y, px); }
int main(void) {
  /* colour decode: 4 bits per channel, scaled by 17 */
  clear(); col(0xF0, 0xF53); line(0); CHECK(px[0] == (0x33u << 16 | 0x55u << 8 | 0xFFu));
  /* background colour enabled by 0x8118 bits 7-6 = 10 (documented); black otherwise */
  clear(); col(0xF0, 0x00F); v[0x118] = 0x80; line(0); CHECK(px[5] == RED);
  v[0x118] = 0x00; line(0); CHECK(px[5] == 0);
  v[0x118] = 0x40; line(0); CHECK(px[5] == 0);
  /* plane 1 pixel order: leftmost pixel in the high bits; index 0 transparent */
  clear(); tilerow(1, 0, 0xE4E4); w16(0x1000, 1); col(0x43, 0x00F); col(0x42, 0x0F0); col(0x41, 0xF00); col(0xF0, 0x000);
  line(0); CHECK(px[0] == RED && px[1] == GRN && px[2] == BLU && px[3] == 0 && px[4] == RED && px[7] == 0);
  /* horizontal and vertical flip */
  w16(0x1000, 1 | 0x8000); line(0); CHECK(px[0] == 0 && px[1] == BLU && px[2] == GRN && px[3] == RED && px[7] == RED);
  clear(); solid(1, 0); tilerow(1, 0, 0xFFFF); col(0x43, 0x00F); w16(0x1000, 1 | 0x4000); line(7); CHECK(px[0] == RED); line(0); CHECK(px[0] == 0);
  /* tile number bit 8 and palette number */
  clear(); solid(300, 1); col(0x40 + 5 * 4 + 1, 0x0F0); w16(0x1000, (300 & 0xFF) | 0x100 | (5 << 9)); line(0); CHECK(px[0] == GRN);
  /* scroll wraps at 256 */
  clear(); solid(2, 3); col(0x43, 0x00F); w16(0x1000 + 31 * 2, 2); v[0x32] = 248; line(0); CHECK(px[0] == RED && px[7] == RED && px[8] == 0);
  v[0x32] = 0; v[0x33] = 8; w16(0x1000 + 32 * 2, 2); line(0); CHECK(px[0] == RED);   /* row 1 of the map after a vertical scroll of 8 */
  /* plane priority: 0x8030 bit 7 clear -> plane 1 in front */
  clear(); solid(1, 1); solid(2, 2); col(0x41, 0x00F); col(0x80 + 2, 0x0F0); w16(0x1000, 1); w16(0x1800, 2);
  line(0); CHECK(px[0] == RED); v[0x30] = 0x80; line(0); CHECK(px[0] == GRN);
  /* sprites: placement, hide, palette number from 0x8C00, flips */
  clear(); solid(3, 2); col(4 * 6 + 2, 0xF00); spr(0, 3, 0x18, 10, 20, 6); line(20); CHECK(px[10] == BLU && px[17] == BLU && px[9] == 0 && px[18] == 0);
  line(19); CHECK(px[10] == 0); line(28); CHECK(px[10] == 0);
  spr(0, 3, 0x00, 10, 20, 6); line(20); CHECK(px[10] == 0);                         /* priority 00: hidden */
  clear(); tilerow(3, 0, 0xE4E4); col(1, 0xF00); col(3, 0x00F); spr(0, 3, 0x18 | 0x80, 0, 0, 0); line(0); CHECK(px[7] == RED && px[5] == BLU && px[0] == 0);
  /* sprite priorities against the planes: 1 behind both, 2 between, 3 in front (plane 1 in front, plane 2 rear) */
  clear(); solid(1, 1); solid(2, 1); solid(3, 1); col(0x41, 0x00F); col(0x81, 0x0F0); col(1, 0xF00); w16(0x1000, 1); w16(0x1800, 2);
  spr(0, 3, 0x08, 0, 0, 0); line(0); CHECK(px[0] == RED);                           /* behind both: plane 1 shows */
  w16(0x1000, 0); line(0); CHECK(px[0] == GRN);                                      /* plane 1 empty: plane 2 over sprite */
  spr(0, 3, 0x10, 0, 0, 0); line(0); CHECK(px[0] == BLU);                            /* between: sprite over rear plane */
  w16(0x1000, 1); line(0); CHECK(px[0] == RED);                                      /* but under the front plane */
  spr(0, 3, 0x18, 0, 0, 0); line(0); CHECK(px[0] == BLU);                            /* in front of both */
  /* lowest-numbered opaque sprite decides colour and priority, even when higher numbers have higher priority */
  clear(); solid(1, 1); solid(3, 1); col(0x41, 0x00F); col(1, 0xF00); col(2, 0x0F0); w16(0x1000, 1);
  spr(0, 3, 0x08, 0, 0, 0); spr(5, 3, 0x18, 0, 0, 1); line(0); CHECK(px[0] == RED);
  /* a transparent pixel of a low-numbered sprite does not block a later sprite */
  col(3, 0x0F0); tilerow(4, 0, 0x00FF); spr(0, 4, 0x18, 0, 0, 0); spr(5, 3, 0x18, 0, 0, 0); line(0); CHECK(px[0] == BLU && px[3] == BLU && px[4] == GRN && px[7] == GRN);
  /* horizontal chain: the following sprite is placed relative to the previous object */
  clear(); solid(3, 1); col(1, 0xF00); col(4 + 1, 0x00F); spr(0, 3, 0x18, 8, 0, 0); spr(1, 3, 0x1C, 8, 0, 1);
  line(0); CHECK(px[8] == BLU && px[15] == BLU && px[16] == RED && px[23] == RED && px[24] == 0);
  spr(1, 3, 0x1A, 0, 8, 1); line(8); CHECK(px[0] == RED && px[8] == 0);              /* vertical chain, x not chained */
  /* sprite scroll offset moves sprites only */
  clear(); solid(3, 1); solid(1, 1); col(1, 0xF00); col(0x41, 0x00F); w16(0x1000, 1); spr(0, 3, 0x18, 0, 0, 0); v[0x20] = 40; v[0x21] = 4;
  line(4); CHECK(px[40] == BLU && px[0] == RED && px[47] == BLU && px[48] == 0);
  /* sprite x wraps through 256 */
  clear(); solid(3, 1); col(1, 0xF00); spr(0, 3, 0x18, 252, 0, 0); line(0); CHECK(px[0] == BLU && px[3] == BLU && px[4] == 0);
  /* window: outside shows the window colour; inside the layers */
  clear(); solid(1, 1); col(0x41, 0x00F); col(0xF8 + 2, 0x0F0); v[0x12] = 2; w16(0x1000, 1); w16(0x1000 + 2, 1); v[2] = 4; v[3] = 2; v[4] = 6; v[5] = 3;
  line(1); CHECK(px[4] == GRN && px[0] == GRN); line(2); CHECK(px[3] == GRN && px[4] == RED && px[9] == RED && px[10] == GRN); line(5); CHECK(px[4] == GRN);
  clear(); col(0xF8, 0x00F); v[4] = 0; v[5] = 0; line(10); CHECK(px[80] == RED);   /* closed window: all window colour */
  /* LCD inversion (0x8012 bit 7, documented) inverts all channels, window fill included */
  clear(); col(0xF0, 0x00F); v[0x12] = 0x80; line(0); CHECK(px[0] == (RED ^ 0xFFFFFF));
  v[4] = 0; col(0xF8, 0xF00); line(0); CHECK(px[0] == (BLU ^ 0xFFFFFF));
  /* compatible mode: 3-bit shades pick one of 8 colours per layer and palette select at 0x8380 / 0x83A0 / 0x83C0 */
  clear(); v[0x7E2] = 0x80; solid(3, 2); col(0xC0 + 5, 0x00F); col(0xC0 + 8 + 4, 0x0F0); v[0x102] = 5; v[0x106] = 4; spr(0, 3, 0x18, 0, 0, 0); line(0); CHECK(px[0] == RED);
  spr(0, 3, 0x18 | 0x20, 0, 0, 0); line(0); CHECK(px[0] == GRN);
  clear(); v[0x7E2] = 0x80; solid(1, 3); w16(0x1000, 1); col(0xD0 + 2, 0xF00); v[0x10B] = 2; line(0); CHECK(px[0] == BLU);
  clear(); v[0x7E2] = 0x80; solid(2, 3); w16(0x1800, 2); col(0xE0 + 8 + 7, 0x0F0); v[0x117] = 7; w16(0x1800, 2 | 0x2000); line(0); CHECK(px[0] == GRN);
  /* background and window colours use the same tables in compatible mode */
  clear(); v[0x7E2] = 0x80; v[0x118] = 0x82; col(0xF2, 0xF00); col(0xF8 + 1, 0x00F); v[0x12] = 1; line(0); CHECK(px[0] == BLU); v[4] = 0; line(0); CHECK(px[0] == RED);
  printf("%d checks, %d failures\n", total, fails);
  return fails != 0;
}
