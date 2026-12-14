/* Runs a cartridge for N frames with scripted input and writes the audio output as a 48 kHz stereo 16-bit WAV file.
   usage: audio_dump bios rom frames out.wav [gain]
   env GAME_BTN="frame:mask:len,..." (or GAME_BTN_FILE=path) button script (applied on top of the periodic A press used for the BIOS screens before frame 1480)
   env SNAP="prefix:frame,frame,..." writes the framebuffer as PPM at those frames */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int ev[4096][3], nev, snap[256], nsnap; static char snap_prefix[400];
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
static void le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
int main(int argc, char **argv) {
  if (argc < 5) return 2;
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr);
  if (!bios || !rom) return 3;
  int frames = atoi(argv[3]);
  { static char fbuf[200000]; const char *e = getenv("GAME_BTN"); const char *ff = getenv("GAME_BTN_FILE"); if (ff) { FILE *q = fopen(ff, "rb"); if (q) { size_t k = fread(fbuf, 1, sizeof fbuf - 1, q); fbuf[k] = 0; fclose(q); e = fbuf; } } while (e && *e && nev < 4096) { int a, b, c, n = 0; if (sscanf(e, "%d:%d:%d%n", &a, &b, &c, &n) < 3) break; ev[nev][0] = a; ev[nev][1] = b; ev[nev][2] = c; nev++; e += n; if (*e == ',') e++; } }
  { const char *e = getenv("SNAP"); if (e) { const char *c = strchr(e, ':'); if (c) { size_t l = (size_t)(c - e); memcpy(snap_prefix, e, l); e = c + 1; while (*e && nsnap < 256) { snap[nsnap++] = atoi(e); while (*e && *e != ',') e++; if (*e == ',') e++; } } } }
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  if (argc > 5) ngpc_audio_set_gain((float)atof(argv[5]));
  FILE *o = fopen(argv[4], "wb"); uint8_t h[44]; memset(h, 0, 44); fwrite(h, 1, 44, o);
  static int16_t buf[4096 * 2]; uint32_t total = 0;
  for (int f = 0; f < frames; f++) {
    for (int s = 0; s < (int)LINES_TOTAL; s++) {
      int bt = f > 150 && f % 30 < 6 ? BTN_A : 0;
      if (nev) { bt = 0; for (int k = 0; k < nev; k++) if (f >= ev[k][0] && f < ev[k][0] + ev[k][2]) bt |= ev[k][1]; if (f < 1480 && f > 150 && f % 30 < 6) bt |= BTN_A; }
      ngpc_set_buttons(bt, f >= 3 && f < 43); ngpc_run(LINE_FC);
    }
    for (int i = 0; i < nsnap; i++) if (snap[i] == f) {
      char name[512]; snprintf(name, sizeof name, "%s_%05d.ppm", snap_prefix, f); FILE *q = fopen(name, "wb"); fprintf(q, "P6\n160 152\n255\n");
      const uint32_t *fb = ngpc_framebuffer(); for (int p = 0; p < 160 * 152; p++) { uint8_t px[3] = { (uint8_t)(fb[p] >> 16), (uint8_t)(fb[p] >> 8), (uint8_t)fb[p] }; fwrite(px, 1, 3, q); } fclose(q);
    }
    size_t k; while ((k = ngpc_audio_read(buf, 4096)) > 0) { fwrite(buf, 4, k, o); total += (uint32_t)k; }
  }
  memcpy(h, "RIFF", 4); le32(h + 4, 36 + total * 4); memcpy(h + 8, "WAVEfmt ", 8); le32(h + 16, 16); h[20] = 1; h[22] = 2;
  le32(h + 24, 48000); le32(h + 28, 48000 * 4); h[32] = 4; h[34] = 16; memcpy(h + 36, "data", 4); le32(h + 40, total * 4);
  fseek(o, 0, SEEK_SET); fwrite(h, 1, 44, o); fclose(o);
  printf("%u frames (%.1f s)\n", total, total / 48000.0);
  return 0;
}
