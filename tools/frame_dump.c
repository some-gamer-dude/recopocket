/* Boot BIOS + ROM on the system layer; write the framebuffer as PPM at the requested frames.
   frame_dump BIOS ROM OUTPREFIX FRAME [FRAME...]   (A pressed periodically to pass the BIOS setup screens) */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int ev[64][3], nev;   /* optional script from env GAME_BTN="frame:mask:len,..." applied after frame 1480 */
static uint8_t *load(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) { perror(p); exit(2); }
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) exit(2); fclose(f); return b;
}
int main(int argc, char **argv) {
  if (argc < 5) { fprintf(stderr, "frame_dump BIOS ROM OUTPREFIX FRAME...\n"); return 2; }
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr);
  int last = 0; for (int i = 4; i < argc; i++) if (atoi(argv[i]) > last) last = atoi(argv[i]);
  { const char *e = getenv("GAME_BTN"); while (e && *e && nev < 64) { int a, b, c, n = 0; if (sscanf(e, "%d:%d:%d%n", &a, &b, &c, &n) < 3) break; ev[nev][0] = a; ev[nev][1] = b; ev[nev][2] = c; nev++; e += n; if (*e == ',') e++; } }
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  for (int f = 0; f <= last; f++) {
    for (int s = 0; s < (int)LINES_TOTAL; s++) {
      int bt = f > 150 && f % 30 < 6 ? BTN_A : 0;
      if (nev) { bt = 0; for (int k = 0; k < nev; k++) if (f >= ev[k][0] && f < ev[k][0] + ev[k][2]) bt |= ev[k][1]; if (f < 1480 && f > 150 && f % 30 < 6) bt |= BTN_A; }
      ngpc_set_buttons(bt, f >= 3 && f < 43);
      ngpc_run(LINE_FC);
    }
    for (int i = 4; i < argc; i++) if (atoi(argv[i]) == f) {
      char name[512]; snprintf(name, sizeof name, "%s_%05d.ppm", argv[3], f);
      FILE *o = fopen(name, "wb"); fprintf(o, "P6\n160 152\n255\n");
      const uint32_t *fb = ngpc_framebuffer();
      for (int p = 0; p < 160 * 152; p++) { uint8_t px[3] = { (uint8_t)(fb[p] >> 16), (uint8_t)(fb[p] >> 8), (uint8_t)fb[p] }; fwrite(px, 1, 3, o); }
      fclose(o);
    }
  }
  return 0;
}
