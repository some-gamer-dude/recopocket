/* K2GE scanline renderer. */
#ifndef K2GE_H
#define K2GE_H
#include <stdint.h>

#define K2GE_W 160
#define K2GE_H_PX 152

/* vram: the 0x4000 bytes at 0x8000-0xBFFF. out: 160 pixels, 0x00RRGGBB. y: 0..151. */
void k2ge_render_line(const uint8_t *vram, unsigned y, uint32_t *out);

#endif
