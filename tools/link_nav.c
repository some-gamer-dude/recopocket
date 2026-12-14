/* Link navigation harness. One console, optionally joined by the TCP cable to a second instance of the same program.
   Buttons: periodic A presses (BIOS screens) until frame A_END, then the script. Snapshots as PPM.
   usage: link_nav n|a|b PORT bios rom frames a_end
   env: REACT="x,y,RRGGBB,mask,len,delay;..." sequential steps: wait until the framebuffer pixel (x,y) equals the colour (and `delay` frames have passed since the previous step), then press mask for len frames;
        len < 0: press mask for -len frames every `delay` frames until the pixel equals the colour, then go on
        GAME_BTN="frame:mask:len,..."  SNAP="prefix:frame,..."  LINK_TRACE=1 (cable traffic)  PACE=1 (sleep 1 ms per frame when linked), PACE=2 (real time: 59.95 frames per second)
   role n = no cable; a = listens; b = connects. Prints the data bytes crossing the cable at the end of the run (hex) and the framebuffer digest. */
#include "link_tcp.h"
#include <mmsystem.h>
#include "t900_rt.h"
static uint8_t *load(const char *p, size_t *n) { FILE *f = fopen(p, "rb"); if (!f) return 0; fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET); uint8_t *b = malloc(*n); if (fread(b, 1, *n, f) != *n) { fclose(f); return 0; } fclose(f); return b; }
extern const rt_block rom_blocks[] __attribute__((weak)); extern const size_t rom_nblocks __attribute__((weak));
extern const rt_block bios_blocks[] __attribute__((weak)); extern const size_t bios_nblocks __attribute__((weak));
static struct { unsigned line; int tag, v; } rp[400000]; static int nrp; static int rpb[200000]; static FILE *g_dig, *g_fbl; static void rp_tx(uint8_t b) { if (g_rec) fprintf(g_rec, "T %u %u\n", g_curline, b); } static void rp_rts(int a) { (void)a; }
static int ev[4096][3], nev; static unsigned long long hl[400000]; static int hl_on;
static struct { int x, y, rgb, mask, len, delay; } rs[64]; static int nrs, rstep, rwait, rhold, rmask; static int snaps[256], nsnap; static char prefix[512];
static void snap(int f) { char p[600]; snprintf(p, sizeof p, "%s_%05d.ppm", prefix, f); FILE *o = fopen(p, "wb"); if (!o) return; const uint32_t *fb = ngpc_framebuffer(); fprintf(o, "P6\n160 152\n255\n"); for (int i = 0; i < 160 * 152; i++) { uint8_t px[3] = { (uint8_t)(fb[i] >> 16), (uint8_t)(fb[i] >> 8), (uint8_t)fb[i] }; fwrite(px, 1, 3, o); } fclose(o); }
static unsigned pc_lo, pc_hi; static int pc_on; static unsigned long long pc_n;
unsigned g_lastpc; static void pc_hook(uint32_t pc) { g_lastpc = pc; if (pc_on && pc >= pc_lo && pc < pc_hi && pc_n < 4000000ull) { fprintf(stderr, "PC %06X\n", pc); pc_n++; } }
int main(int argc, char **argv) {
  if (argc < 7) return 2;
  char role = argv[1][0]; size_t nb, nr; uint8_t *bios = load(argv[3], &nb), *rom = load(argv[4], &nr); if (!bios || !rom) return 3;
  int frames = atoi(argv[5]), a_end = atoi(argv[6]);
  { const char *e = getenv("GAME_BTN"); while (e && *e && nev < 4096) { int a, b, c, n = 0; if (sscanf(e, "%d:%d:%d%n", &a, &b, &c, &n) < 3) break; ev[nev][0] = a; ev[nev][1] = b; ev[nev][2] = c; nev++; e += n; if (*e == ',') e++; } }
  { const char *e = getenv("SNAP"); if (e) { const char *c = strchr(e, ':'); if (c) { size_t l = (size_t)(c - e); memcpy(prefix, e, l); e = c + 1; while (*e && nsnap < 256) { snaps[nsnap++] = atoi(e); while (*e && *e != ',') e++; if (*e == ',') e++; } } } }
  { const char *e = getenv("REACT"); while (e && *e && nrs < 64) { int x, y, m, l, d, n = 0; unsigned rgb; if (sscanf(e, "%d,%d,%x,%d,%d,%d%n", &x, &y, &rgb, &m, &l, &d, &n) < 6) break; rs[nrs].x = x; rs[nrs].y = y; rs[nrs].rgb = (int)rgb; rs[nrs].mask = m; rs[nrs].len = l; rs[nrs].delay = d; nrs++; e += n; if (*e == ';') e++; } }
  hl_on = getenv("HASHLOG") != NULL;
  ngpc_init(bios, nb, rom, nr); ngpc_use_blocks(0);
  int replay = 0; { const char *e = getenv("REPLAY"); if (e) { FILE *rf = fopen(e, "r"); char k; if (!rf) return 7; unsigned a, b, c; char ln[128]; while (fgets(ln, sizeof ln, rf)) { if (ln[0] == 'R' && sscanf(ln, "%c %u %u %u", &k, &a, &b, &c) == 4 && nrp < 400000) { rp[nrp].line = a; rp[nrp].tag = (int)b; rp[nrp].v = (int)c; nrp++; } else if (ln[0] == 'B' && sscanf(ln, "%c %u %u", &k, &a, &b) == 3 && a < 200000) rpb[a] = (int)b; } fclose(rf); replay = 1; } }
  { const char *e = getenv("REC"); if (e) { if (!link_rec_open(e)) { fprintf(stderr, "FATAL: recording was requested but could not be opened: %s\n", e); return 8; } } e = getenv("DIGLOG"); if (e) g_dig = fopen(e, "w"); e = getenv("FBLOG"); if (e) g_fbl = fopen(e, "w"); }
  if (&rom_nblocks && &bios_nblocks && rom_blocks && bios_blocks) { rt_clear(); rt_register(bios_blocks, bios_nblocks); rt_register(rom_blocks, rom_nblocks); ngpc_use_blocks(getenv("INTERP") ? 0 : 1); fprintf(stderr, "%c: %s (blocks registered)\n", role, getenv("INTERP") ? "interpreter" : "recompiled blocks"); }
  if (role != 'n') { if (!link_start(role == 'a' ? "listen" : "connect", argv[2])) return 5; for (int f = 0; f < 600 && g_ps == INVALID_SOCKET; f++) { link_poll(); Sleep(10); } if (g_ps == INVALID_SOCKET) { fprintf(stderr, "no peer\n"); return 6; } }
  if (role == 'b' && getenv("SKEW_MS")) Sleep((DWORD)atoi(getenv("SKEW_MS")));   /* console B powers on this many ms after the cable came up */
  int rpi = 0; if (replay) ngpc_link_attach(rp_tx, rp_rts);
  const char *pe = getenv("PACE"); int pace = pe != NULL, rt = pe && pe[0] == '2'; LARGE_INTEGER qf, q0; QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&q0); timeBeginPeriod(1); int rt_from = getenv("RT_FROM") ? atoi(getenv("RT_FROM")) : 0;
  for (int f = 0; f < frames; f++) {
    int bt = 0; if (f > 150 && f < a_end && f % 30 < 6) bt = BTN_A;
    if (getenv("REACT_DBG") && f % 200 == 0) { const uint32_t *q = ngpc_framebuffer(); fprintf(stderr, "f %d step %d px %06X (want %06X)\n", f, rstep, q[(nrs ? rs[rstep < nrs ? rstep : 0].y : 0) * 160 + (nrs ? rs[rstep < nrs ? rstep : 0].x : 0)] & 0xFFFFFF, nrs ? rs[rstep < nrs ? rstep : 0].rgb : 0); }
    if (f >= a_end && rstep < nrs) {
      const uint32_t *fb = ngpc_framebuffer(); int match = (int)(fb[rs[rstep].y * 160 + rs[rstep].x] & 0xFFFFFF) == rs[rstep].rgb;
      if (rs[rstep].len < 0) {                          /* repeat step: press mask for -len frames every `delay` frames until the pixel matches */
        if (match) { rstep++; rwait = 0; rhold = 0; }
        else { rwait++; if (rwait % rs[rstep].delay < -rs[rstep].len) bt |= rs[rstep].mask; }
      } else if (rhold > 0) { bt |= rmask; if (--rhold == 0) { rstep++; rwait = 0; } }
      else { rwait++; if (rwait >= rs[rstep].delay && match) { rhold = rs[rstep].len; rmask = rs[rstep].mask; bt |= rmask; } }
    }
    for (int i = 0; i < nev; i++) if (f >= ev[i][0] && f < ev[i][0] + ev[i][2]) bt |= ev[i][1];
    if (replay) bt = rpb[f];
    { static unsigned t0, t1; static int init; if (!init) { init = 1; const char *e = getenv("PCTRACE"); if (e && sscanf(e, "%x:%x:%u:%u", &pc_lo, &pc_hi, &t0, &t1) == 4) ngpc_set_exec_hook(pc_hook); } pc_on = (unsigned)f >= t0 && (unsigned)f < t1; if (pc_on) fprintf(stderr, "FRAME %d\n", f); }
    if (g_rec) fprintf(g_rec, "B %d %d\n", f, bt);
    for (int s = 0; s < (int)LINES_TOTAL; s++) {
      g_curline = (unsigned)f * LINES_TOTAL + (unsigned)s;
      ngpc_set_buttons((uint8_t)bt, f >= 3 && f < 43);
      if (replay) { while (rpi < nrp && rp[rpi].line <= g_curline) { if (rp[rpi].tag == 0) ngpc_link_rx((uint8_t)rp[rpi].v); else ngpc_link_peer_rts(rp[rpi].v); rpi++; } }
      else if (role != 'n' && (s & 15) == 0) link_poll();
      ngpc_run(LINE_FC);
    }
    if (getenv("FRAMETIME") && (f % 300 == 0 || (f >= 1560 && f <= 1700 && f % 4 == 0))) fprintf(stderr, "FT f=%d t=%.0f\n", f, link_now());
    g_curline = (unsigned)(f + 1) * LINES_TOTAL;   /* cable polls between frames belong before line 0 of the next frame */
    if (g_dig) fprintf(g_dig, "%d %08X\n", f, ngpc_digest());
    if (getenv("RAMDBG")) { static unsigned ra = 0, rl = 0, r0 = 0, r1 = 0; if (!rl) { sscanf(getenv("RAMDBG"), "%x:%u:%u:%u", &ra, &rl, &r0, &r1); if (!rl) rl = 1; } if ((unsigned)f >= r0 && (unsigned)f < r1) { fprintf(stderr, "RAM f%d", f); const uint8_t *rm = ra < 0x4000 ? ngpc_io() : ngpc_ram() - 0x4000; for (unsigned k = 0; k < rl; k++) fprintf(stderr, " %02X", rm[ra + k]); fprintf(stderr, "\n"); } }
    if (g_fbl) fprintf(g_fbl, "%d %08X\n", f, ngpc_fb_digest());
    if (getenv("DIGDBG") && f < 3) { const t900_cpu *c = ngpc_cpu(); fprintf(stderr, "f%d pc=%06X cyc=%llu f=%02X halted=%d ", f, c->pc, (unsigned long long)c->cycles, c->f, c->halted); const uint8_t *q = (const uint8_t *)c; uint32_t h = 2166136261u; for (size_t i = 0; i < sizeof *c; i++) h = (h ^ q[i]) * 16777619u; fprintf(stderr, "cpuhash=%08X size=%zu\n", h, sizeof *c); }
    for (int i = 0; i < nsnap; i++) if (snaps[i] == f) snap(f);
    if (hl_on && g_lrx_f8 < 400000) hl[g_lrx_f8] = ngpc_fb_digest() | 0x100000000ull;   /* last framebuffer digest seen while k F8 markers have been received */
    if (rt && f >= rt_from) { if (f == rt_from) QueryPerformanceCounter(&q0); double due = (double)(f + 1 - rt_from) * FRAME_FC / FC_HZ; for (;;) { LARGE_INTEGER q; QueryPerformanceCounter(&q); double now = (double)(q.QuadPart - q0.QuadPart) / (double)qf.QuadPart; if (now >= due) break; if (role != 'n') link_poll(); Sleep(0); if (due - now > 0.002) Sleep(1); } }
    else if (role != 'n' && pace) Sleep(1);
  }
    if (hl_on) { FILE *hf = fopen(getenv("HASHLOG"), "w"); if (hf) { for (unsigned k = 0; k < 400000; k++) if (hl[k]) fprintf(hf, "%u %08X\n", k, (unsigned)(hl[k] & 0xFFFFFFFFu)); fclose(hf); } }
  /* End the session in an orderly way: flush the queue, half-close and drain, so that the peer's
     remaining bytes are read rather than discarded by an RST.  Without this, the peer reports fewer
     received bytes than were sent and the difference is not a transport loss but an unterminated
     session. */
  int clean = 1;
  if (role != 'n') { int dm = getenv("LINK_DRAIN_MS") ? atoi(getenv("LINK_DRAIN_MS")) : 2000; clean = link_shutdown(dm); }
  link_rec_close(); if (g_dig) fclose(g_dig); if (g_fbl) fclose(g_fbl);
  if (g_rec || getenv("LINK_TRACE")) fprintf(stderr, "run end: frame %d t=%.0f ms\n", frames, link_now());
  { const link_stats *st = link_stats_get();
    fprintf(stderr, "link stats: state=%d fault=%d tx_guest=%llu tx_frames=%llu tx_committed=%llu tx_queued=%llu q_high=%llu tx_blocked=%llu tx_fatal=%llu tx_overflow=%llu tx_dropped=%llu rx_frames=%llu rx_bytes=%llu rx_protocol=%llu rx_truncated=%llu rx_staging_ovf=%llu rec_errors=%llu shutdown_clean=%d\n",
            st->state, st->fault, st->tx_guest_bytes, st->tx_frames, st->tx_committed, st->tx_queued,
            (unsigned long long)st->q_high_water, st->tx_blocked, st->tx_fatal, st->tx_overflow, st->tx_dropped,
            st->rx_frames, st->rx_bytes, st->rx_protocol, st->rx_truncated, st->rx_staging_ovf, st->rec_errors, clean); }
  printf("%c frames %d digest %08X tx %u rx %u\n", role, frames, ngpc_fb_digest(), g_ltx_bytes, g_lrx_bytes);
  return clean ? 0 : 9;
}
