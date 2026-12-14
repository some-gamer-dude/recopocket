/* K2GE scanline renderer. Pure function of video RAM (0x8000-0xBFFF, passed as a 0x4000-byte array) and the line
   number; called once per visible line when the line ends so raster effects take effect on following lines.
   Per pixel, back to front: background, sprite (priority 1), rear scroll plane, sprite (priority 2), front scroll
   plane, sprite (priority 3), window. Colour index 0 is transparent for sprites and planes. Of the sprites covering a
   pixel, the lowest-numbered opaque one decides both colour and priority (ares-referenced, not in the documentation). */
#include "k2ge.h"
#include <string.h>

#define R8(a) vram[(a)]
static inline uint16_t r16(const uint8_t *vram, unsigned a) { return (uint16_t)(vram[a] | vram[a + 1] << 8); }

static uint32_t rgb12(uint16_t c) {                          /* 0x0BGR */
  uint32_t r = (c & 0xF) * 17u, g = ((c >> 4) & 0xF) * 17u, b = ((c >> 8) & 0xF) * 17u;
  return r << 16 | g << 8 | b;
}
static inline uint32_t colr(const uint8_t *vram, unsigned idx) { return rgb12(r16(vram, 0x200 + idx * 2)); }   /* 256 colours at 0x8200 */

static inline unsigned tile_px(const uint8_t *vram, unsigned tile, unsigned row, unsigned col, int hflip, int vflip) {
  if (vflip) row = 7 - row;
  if (hflip) col = 7 - col;
  unsigned w = r16(vram, 0x2000 + tile * 16 + row * 2);
  return (w >> (14 - 2 * col)) & 3;
}

/* colour table index of (layer, palette select, palette number, pixel index). layer: 0 sprite, 1 scroll 1, 2 scroll 2.
   Native colour mode: 16 palettes of 4 colours per layer at 0x8200 / 0x8280 / 0x8300. Compatible mode: the 3-bit shade
   from the monochrome palette registers (0x8100..0x8117) selects one of 8 colours per palette select at 0x8380 /
   0x83A0 / 0x83C0. */
static inline unsigned color_index(const uint8_t *vram, int compat, int layer, unsigned pal, unsigned msel, unsigned idx) {
  if (!compat) return layer * 0x40 + pal * 4 + idx;
  unsigned shade = R8(0x100 + layer * 8 + msel * 4 + idx) & 7;
  return 0xC0 + layer * 0x10 + msel * 8 + shade;
}

void k2ge_render_line(const uint8_t *vram, unsigned y, uint32_t *out) {
  const int compat = (R8(0x7E2) & 0x80) != 0;
  const unsigned x0 = R8(0x02), y0 = R8(0x03), w = R8(0x04), h = R8(0x05);
  const uint32_t inv = (R8(0x12) & 0x80) ? 0xFFFFFFu : 0;           /* documented: 0x8012 bit 7 = LCD inversion */
  const uint32_t win = colr(vram, 0xF8 + (R8(0x12) & 7));
    const uint32_t bg = (R8(0x118) & 0xC0) == 0x80 ? colr(vram, 0xF0 + (R8(0x118) & 7)) : 0;   /* documented: bits 7-6 = 10 enable */
  if (y < y0 || y >= y0 + h) { for (int x = 0; x < 160; x++) out[x] = win ^ inv; return; }

  /* sprites: first opaque sprite in object order wins; 0 = none, else priority<<24 | colour */
  uint32_t spr[160]; memset(spr, 0, sizeof spr);
  {
    unsigned px = 0, py = 0;
    const unsigned pox = R8(0x20), poy = R8(0x21);   /* PO.H/PO.V: applied to sprites only. Documentation words it as the whole display; retail layouts (e.g. Puyo Pop mode select) only align with sprites-only. Project decision: sprites only. */
    unsigned sx[64], sy[64];
    for (int n = 0; n < 64; n++) {                           /* chain: position relative to the previous object */
      unsigned fl = R8(0x800 + n * 4 + 1), x = R8(0x800 + n * 4 + 2), yy = R8(0x800 + n * 4 + 3);
      if (fl & 4) x = (x + px) & 255;
      if (fl & 2) yy = (yy + py) & 255;
      px = x; py = yy; sx[n] = (x + pox) & 255; sy[n] = yy;
    }
    for (int n = 0; n < 64; n++) {
      unsigned fl = R8(0x800 + n * 4 + 1), prio = (fl >> 3) & 3;
      if (!prio) continue;
      unsigned dy = (y - (sy[n] + poy)) & 255;
      if (dy >= 8) continue;
      unsigned tile = R8(0x800 + n * 4) | (fl & 1) << 8, pal = R8(0xC00 + n) & 15;
      for (unsigned c = 0; c < 8; c++) {
        unsigned X = (sx[n] + c) & 255; if (X >= 160 || spr[X]) continue;
        unsigned idx = tile_px(vram, tile, dy, c, fl & 0x80, fl & 0x40);
        if (idx) spr[X] = (uint32_t)prio << 24 | colr(vram, color_index(vram, compat, 0, pal, (fl >> 5) & 1, idx));
      }
    }
  }
  /* scroll planes: 0 = transparent, else 0x1000000 | colour */
  uint32_t pl[3][160]; memset(pl, 0, sizeof pl);
  for (int p = 1; p <= 2; p++) {
    unsigned map = p == 1 ? 0x1000 : 0x1800, sxo = R8(p == 1 ? 0x32 : 0x34), syo = R8(p == 1 ? 0x33 : 0x35);
    unsigned Y = (y + syo) & 255, ty = Y >> 3, row = Y & 7;
    for (int x = 0; x < 160; x++) {
      unsigned X = (x + sxo) & 255, tx = X >> 3, col = X & 7;
      unsigned e = r16(vram, map + (ty * 32 + tx) * 2);
      unsigned idx = tile_px(vram, e & 0x1FF, row, col, e & 0x8000, e & 0x4000);
      if (idx) pl[p][x] = 0x1000000u | colr(vram, color_index(vram, compat, p, (e >> 9) & 15, (e >> 13) & 1, idx));
    }
  }
  const int p2front = (R8(0x30) & 0x80) != 0;
  const int rear = p2front ? 1 : 2, front = p2front ? 2 : 1;
  for (int x = 0; x < 160; x++) {
    uint32_t c = bg, s = spr[x]; unsigned sp = s >> 24;
    if (sp == 1) c = s & 0xFFFFFF;
    if (pl[rear][x]) c = pl[rear][x] & 0xFFFFFF;
    if (sp == 2) c = s & 0xFFFFFF;
    if (pl[front][x]) c = pl[front][x] & 0xFFFFFF;
    if (sp == 3) c = s & 0xFFFFFF;
    if ((unsigned)x < x0 || (unsigned)x >= x0 + w) c = win;
    out[x] = c ^ inv;
  }
}
