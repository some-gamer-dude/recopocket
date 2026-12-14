/* Two consoles on the TCP cable, no host-side calls: both run the same cartridge with the same button script for N frames and
   print every byte and /RTS change that crosses the cable (set LINK_TRACE=1), then a summary. Used to observe what the game's own link code does.
   usage: link_pair_test a|b PORT bios rom frames */
#include "link_tcp.h"
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) { fclose(f); return 0; } fclose(f); return b; }
int main(int argc, char **argv) {
  if (argc < 6) return 2;
  int roleA = argv[1][0] == 'a'; size_t nb, nr; uint8_t *bios = load(argv[3], &nb), *rom = load(argv[4], &nr); if (!bios || !rom) return 3; int frames = atoi(argv[5]);
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  if (!link_start(roleA ? "listen" : "connect", argv[2])) return 5;
  for (int f = 0; f < 600 && g_ps == INVALID_SOCKET; f++) { link_poll(); Sleep(10); }
  if (g_ps == INVALID_SOCKET) { fprintf(stderr, "no peer\n"); return 6; }
  for (int f = 0; f < frames; f++) {
    for (int s = 0; s < (int)LINES_TOTAL; s++) { ngpc_set_buttons(f > 150 && f % 30 < 6 && f < 1480 ? BTN_A : 0, f >= 3 && f < 43); if ((s & 15) == 0) link_poll(); ngpc_run(LINE_FC); }
    if (f % 4 == 0) Sleep(1);
  }
  printf("%s done, digest %08X\n", roleA ? "A" : "B", ngpc_fb_digest());
  return 0;
}
