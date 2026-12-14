/* audit: which serial-related registers a link game's BIOS/cart code touches; run one console with a dummy peer (/CTS asserted) */
#include "ngpc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) return 0; fclose(f); return b; }
static unsigned rd[256]; static unsigned long long txn;
static void rh(uint32_t a, int s) { (void)s; if (a < 256) rd[a]++; }
static void tx(uint8_t b) { (void)b; txn++; }
static void rts(int a) { (void)a; }
int main(int argc, char **argv) {
  size_t nb, nr; uint8_t *bios = load(argv[1], &nb), *rom = load(argv[2], &nr); int frames = atoi(argv[3]);
  int ev[64][3], nev = 0; for (int i = 4; i + 2 < argc && nev < 64; i += 3) { ev[nev][0] = atoi(argv[i]); ev[nev][1] = atoi(argv[i + 1]); ev[nev][2] = atoi(argv[i + 2]); nev++; }
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0); ngpc_set_read_hook(rh);
  ngpc_link_attach(tx, rts); ngpc_link_peer_rts(1);
  uint8_t last[256]; memset(last, 0, sizeof last); uint8_t *io = ngpc_io();
  for (int f = 0; f < frames; f++) {
    int bt = 0; if (f > 150 && f < 1390 && f % 30 < 6) bt |= BTN_A; for (int i = 0; i < nev; i++) if (f >= ev[i][0] && f < ev[i][0] + 6) bt |= ev[i][1];
    for (int l = 0; l < LINES_TOTAL; l++) { ngpc_set_buttons((uint8_t)bt, f >= 3 && f < 43); ngpc_run(LINE_FC); }
    static const uint8_t watch[] = { 0x50, 0x51, 0x52, 0x53, 0x77, 0xB1, 0xB2 };
    for (unsigned k = 0; k < sizeof watch; k++) if (io[watch[k]] != last[watch[k]] && watch[k] != 0x50) { printf("frame %d: IO[%02X] %02X -> %02X\n", f, watch[k], last[watch[k]], io[watch[k]]); last[watch[k]] = io[watch[k]]; }
  }
  uint8_t *ram = ngpc_ram();
  printf("reads: SC0BUF %u SC0CR %u SC0MOD %u BR0CR %u INTES0 %u B1 %u B2 %u\n", rd[0x50], rd[0x51], rd[0x52], rd[0x53], rd[0x77], rd[0xB1], rd[0xB2]);
  printf("tx bytes %llu; RAM vectors 6FE4=%02X%02X%02X%02X 6FE8=%02X%02X%02X%02X\n", txn, ram[0x6FE7 - 0x4000], ram[0x6FE6 - 0x4000], ram[0x6FE5 - 0x4000], ram[0x6FE4 - 0x4000], ram[0x6FEB - 0x4000], ram[0x6FEA - 0x4000], ram[0x6FE9 - 0x4000], ram[0x6FE8 - 0x4000]);
  return 0;
}
