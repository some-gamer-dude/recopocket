/* Sound test: boots a cartridge to the given frame, blocks the game's own mailbox writes, sends one command byte to the
   sound driver and records the audio as a 48 kHz stereo 16-bit WAV.
   usage: sound_test bios rom boot_frames cmd seconds out.wav */
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); fread(b, 1, *n, f); fclose(f); return b; }
static void le32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
int main(int argc, char **argv) {
  if (argc < 7) return 2;
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); if (!bios || !rom) return 3;
  int boot = atoi(argv[3]), cmd = (int)strtol(argv[4], 0, 0); double secs = atof(argv[5]);
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  static int16_t buf[4096 * 2];
  for (int f = 0; f < boot; f++) { for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons(f > 150 && f % 30 < 6 ? BTN_A : 0, f >= 3 && f < 43); ngpc_run(LINE_FC); } while (ngpc_audio_read(buf, 4096)) {} }
  ngpc_mailbox_block(1); ngpc_mailbox_send((uint8_t)cmd);
  FILE *o = fopen(argv[6], "wb"); uint8_t h[44]; memset(h, 0, 44); fwrite(h, 1, 44, o); uint32_t total = 0;
  int frames = (int)(secs * 59.95);
  for (int f = 0; f < frames; f++) {
    for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons(0, 0); ngpc_run(LINE_FC); }
    size_t k; while ((k = ngpc_audio_read(buf, 4096)) > 0) { fwrite(buf, 4, k, o); total += (uint32_t)k; }
  }
  memcpy(h, "RIFF", 4); le32(h + 4, 36 + total * 4); memcpy(h + 8, "WAVEfmt ", 8); le32(h + 16, 16); h[20] = 1; h[22] = 2;
  le32(h + 24, 48000); le32(h + 28, 48000 * 4); h[32] = 4; h[34] = 16; memcpy(h + 36, "data", 4); le32(h + 40, total * 4);
  fseek(o, 0, SEEK_SET); fwrite(h, 1, 44, o); fclose(o);
  return 0;
}
