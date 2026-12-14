/* Windows player: window, keyboard, audio output and frame pacing around the system layer.
   usage: recopocket BIOS ROM [--scale N] [--frames N] [--interp] [--hz N] [--run-seconds N]   (--frames N: run N frames without a window, for smoke tests)
   keys: arrows = D-pad, Z = A, X = B, Enter = Option, P = power button (pressed automatically at start), Esc = quit, F11 = full screen, F5 = reset,
         [ and ] = volume. Cartridge flash changes are written to ROM.sav next to the ROM on exit and loaded on start. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Recompiled blocks for the cartridge and the BIOS are linked in by tools/build_player.py; without them the player interprets. */
extern const rt_block rom_blocks[] __attribute__((weak)); extern const size_t rom_nblocks __attribute__((weak));
extern const rt_block bios_blocks[] __attribute__((weak)); extern const size_t bios_nblocks __attribute__((weak));

#include "link_tcp.h"

enum { W = 160, H = 152, ABUF = 6, AFRAMES = 960 };

static uint8_t *load_file(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n ? *n : 1); if (fread(b, 1, *n, f) != *n) { fclose(f); free(b); return NULL; }
  fclose(f); return b;
}

static volatile int g_quit, g_keys, g_power, g_reset, g_fullscreen, g_vol_step;
static int g_scale = 4;
static HWND g_hwnd;
static uint32_t g_shadow[W * H];
static BITMAPINFO g_bmi;

static int key_bit(WPARAM k) {
  switch (k) {
    case VK_UP: return BTN_UP; case VK_DOWN: return BTN_DOWN; case VK_LEFT: return BTN_LEFT; case VK_RIGHT: return BTN_RIGHT;
    case 'Z': return BTN_A; case 'X': return BTN_B; case VK_RETURN: return BTN_OPTION;
  }
  return 0;
}

static void toggle_fullscreen(void) {
  static WINDOWPLACEMENT wp = { sizeof wp };
  DWORD st = (DWORD)GetWindowLong(g_hwnd, GWL_STYLE);
  if (!g_fullscreen) {
    MONITORINFO mi = { sizeof mi };
    if (GetWindowPlacement(g_hwnd, &wp) && GetMonitorInfo(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
      SetWindowLong(g_hwnd, GWL_STYLE, (LONG)(st & ~WS_OVERLAPPEDWINDOW));
      SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
      g_fullscreen = 1;
    }
  } else {
    SetWindowLong(g_hwnd, GWL_STYLE, (LONG)(st | WS_OVERLAPPEDWINDOW));
    SetWindowPlacement(g_hwnd, &wp);
    SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    g_fullscreen = 0;
  }
}

static void paint(HDC dc) {
  RECT rc; GetClientRect(g_hwnd, &rc);
  int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
  int s = cw / W < ch / H ? cw / W : ch / H; if (s < 1) s = 1;           /* integer scale, centred */
  int dw = W * s, dh = H * s, dx = (cw - dw) / 2, dy = (ch - dh) / 2;
  if (dx > 0 || dy > 0) { HBRUSH b = (HBRUSH)GetStockObject(BLACK_BRUSH); RECT r;
    r = (RECT){ 0, 0, cw, dy }; FillRect(dc, &r, b); r = (RECT){ 0, dy + dh, cw, ch }; FillRect(dc, &r, b);
    r = (RECT){ 0, dy, dx, dy + dh }; FillRect(dc, &r, b); r = (RECT){ dx + dw, dy, cw, dy + dh }; FillRect(dc, &r, b); }
  SetStretchBltMode(dc, COLORONCOLOR);
  StretchDIBits(dc, dx, dy, dw, dh, 0, 0, W, H, g_shadow, &g_bmi, DIB_RGB_COLORS, SRCCOPY);
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_CLOSE: g_quit = 1; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
      int b = key_bit(w);
      if (b) g_keys |= b;
      else if (w == 'P') g_power = 1;
      else if (w == VK_ESCAPE) g_quit = 1;
      else if (w == VK_F11 && !(l & 0x40000000)) toggle_fullscreen();
      else if (w == VK_F5 && !(l & 0x40000000)) g_reset = 1;
      else if (w == VK_OEM_4) g_vol_step = -1;
      else if (w == VK_OEM_6) g_vol_step = 1;
      return 0;
    }
    case WM_KEYUP: case WM_SYSKEYUP: { int b = key_bit(w); if (b) g_keys &= ~b; else if (w == 'P') g_power = 0; return 0; }
    case WM_KILLFOCUS: g_keys = 0; g_power = 0; return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
  }
  return DefWindowProc(h, m, w, l);
}

/* ---- audio ---- */
static HWAVEOUT g_wo; static unsigned long long g_aq_frames, g_adrop_frames; static unsigned g_aunder;
static WAVEHDR g_hdr[ABUF];
static int16_t g_abuf[ABUF][AFRAMES * 2];

static int audio_open(void) {
  WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0 };
  if (waveOutOpen(&g_wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return 0;
  for (int i = 0; i < ABUF; i++) { memset(&g_hdr[i], 0, sizeof g_hdr[i]); g_hdr[i].lpData = (LPSTR)g_abuf[i]; g_hdr[i].dwBufferLength = AFRAMES * 4; waveOutPrepareHeader(g_wo, &g_hdr[i], sizeof g_hdr[i]); g_hdr[i].dwFlags |= WHDR_DONE; }
  return 1;
}
static void audio_pump(void) {
  size_t avail = ngpc_audio_available();
  if (avail > 8 * AFRAMES) { static int16_t junk[AFRAMES * 2]; while (ngpc_audio_available() > 3 * AFRAMES) { ngpc_audio_read(junk, AFRAMES); g_adrop_frames += AFRAMES; } }   /* producing faster than playback: drop the oldest */
  for (int i = 0; i < ABUF; i++) {
    if (!(g_hdr[i].dwFlags & WHDR_DONE)) continue;
    if (ngpc_audio_available() < AFRAMES) break;
    ngpc_audio_read(g_abuf[i], AFRAMES);
    g_hdr[i].dwFlags &= ~WHDR_DONE;
    waveOutWrite(g_wo, &g_hdr[i], sizeof g_hdr[i]); g_aq_frames += AFRAMES;
  }
}

static int g_since_reset; static unsigned g_paced_frames; static double g_hz = 60.0;   /* output frame rate; default locked at 60 Hz (--hz N to change) */
static void run_frame(void) {
  int power = g_power || (g_since_reset >= 3 && g_since_reset < 43);     /* power-on: the console starts with the power button pressed for 40 frames */
  for (int s = 0; s < (int)LINES_TOTAL; s++) { if ((s & 15) == 0) link_poll(); ngpc_set_buttons((uint8_t)g_keys, power); ngpc_run(LINE_FC); }
  g_since_reset++;
  memcpy(g_shadow, ngpc_framebuffer(), sizeof g_shadow);
}

static void save_flash(const char *rompath, size_t orig_n, const uint8_t *orig) {
  if (!ngpc_cart_dirty()) return;
  size_t n; uint8_t *img = ngpc_cart_image(&n); if (!img || n != orig_n || !memcmp(img, orig, n)) return;
  char p[1024]; snprintf(p, sizeof p, "%s.sav", rompath);
  FILE *f = fopen(p, "wb"); if (f) { fwrite(img, 1, n, f); fclose(f); }
}

int main(int argc, char **argv) {
  if (argc < 3) { fprintf(stderr, "usage: %s BIOS ROM [--scale N] [--frames N]\n", argv[0]); return 2; }
  int frames = 0; const char *link_mode = NULL, *link_arg = NULL; const char *script = NULL; double run_seconds = 0; int flash_selftest = 0;
  for (int i = 3; i < argc; i++) { if (!strcmp(argv[i], "--link-listen") && i + 1 < argc) { link_mode = "listen"; link_arg = argv[++i]; } else if (!strcmp(argv[i], "--link-connect") && i + 1 < argc) { link_mode = "connect"; link_arg = argv[++i]; } else if (!strcmp(argv[i], "--buttons") && i + 1 < argc) script = argv[++i]; else if (!strcmp(argv[i], "--scale") && i + 1 < argc) g_scale = atoi(argv[++i]); else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]); else if (!strcmp(argv[i], "--flash-selftest")) flash_selftest = 1; else if (!strcmp(argv[i], "--hz") && i + 1 < argc) g_hz = atof(argv[++i]); else if (!strcmp(argv[i], "--run-seconds") && i + 1 < argc) run_seconds = atof(argv[++i]); }
  size_t nb, nr; uint8_t *bios = load_file(argv[1], &nb), *rom = load_file(argv[2], &nr);
  if (!bios || !rom) { fprintf(stderr, "cannot read BIOS or ROM\n"); return 3; }
  uint8_t *orig = malloc(nr); memcpy(orig, rom, nr);
  { char p[1024]; size_t ns; snprintf(p, sizeof p, "%s.sav", argv[2]); uint8_t *sv = load_file(p, &ns); if (sv && ns == nr) memcpy(rom, sv, nr); free(sv); }
  if (ngpc_init(bios, nb, rom, nr) != 0) { fprintf(stderr, "initialisation failed\n"); return 4; }
  int use_blocks = 0;
  if (&rom_nblocks && &bios_nblocks && rom_blocks && bios_blocks) { rt_clear(); rt_register(bios_blocks, bios_nblocks); rt_register(rom_blocks, rom_nblocks); use_blocks = 1; }
  for (int i = 3; i < argc; i++) if (!strcmp(argv[i], "--interp")) use_blocks = 0;
  ngpc_use_blocks(use_blocks);
  if (link_mode && !link_start(link_mode, link_arg)) { fprintf(stderr, "link setup failed\n"); return 5; }
  if (flash_selftest) {                           /* test aid: erase the last 64 KiB block of chip 0 and program one byte, exercising the .sav path */
    uint32_t base = 0x200000, blk = (uint32_t)(nr < 0x200000 ? nr : 0x200000) - 0x10000;
    bus_w8(base + 0x5555, 0xAA); bus_w8(base + 0x2AAA, 0x55); bus_w8(base + 0x5555, 0x80); bus_w8(base + 0x5555, 0xAA); bus_w8(base + 0x2AAA, 0x55); bus_w8(base + blk, 0x30);
    bus_w8(base + 0x5555, 0xAA); bus_w8(base + 0x2AAA, 0x55); bus_w8(base + 0x5555, 0xA0); bus_w8(base + blk, 0x5A);
    printf("flash self-test: block at %06X erased, byte programmed; dirty=%d\n", (unsigned)blk, ngpc_cart_dirty());
  }
  if (frames) {                                   /* smoke test: no window, no pacing */
    for (int f = 0; f < frames; f++) { g_keys = f > 150 && f % 30 < 6 ? BTN_A : 0; run_frame(); }
    printf("frames %d digest %08X audio frames pending %zu blocks %s (%llu block executions)\n", frames, ngpc_fb_digest(), ngpc_audio_available(), use_blocks ? "on" : "off", (unsigned long long)ngpc_stat(5));
    if (link_mode) printf("link: %u bytes sent, %u bytes received\n", g_ltx_bytes, g_lrx_bytes);
    if (flash_selftest) save_flash(argv[2], nr, orig);   /* smoke runs never write the .sav unless the flash self-test asked for it */
    return 0;
  }
  WNDCLASSA wc = { 0 }; wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = "RecoPocketWindow"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  RegisterClassA(&wc);
  RECT rc = { 0, 0, W * g_scale, H * g_scale }; AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
  g_hwnd = CreateWindowA("RecoPocketWindow", "RecoPocket", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
  memset(&g_bmi, 0, sizeof g_bmi); g_bmi.bmiHeader.biSize = sizeof g_bmi.bmiHeader; g_bmi.bmiHeader.biWidth = W; g_bmi.bmiHeader.biHeight = -H; g_bmi.bmiHeader.biPlanes = 1; g_bmi.bmiHeader.biBitCount = 32; g_bmi.bmiHeader.biCompression = BI_RGB;
  int have_audio = audio_open();
  if (!have_audio) SetWindowTextA(g_hwnd, "RecoPocket (no audio device)");
  else if (use_blocks) SetWindowTextA(g_hwnd, "RecoPocket (recompiled)");
  timeBeginPeriod(1);
  LARGE_INTEGER fq, t0; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
  if (g_hz < 1.0 || g_hz > 240.0) g_hz = 60.0;
  double frame_s = 1.0 / g_hz, next = 0; float gain = 1.0f;
  while (!g_quit) {
    MSG m; while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
    if (g_reset) { g_reset = 0; ngpc_reset(); g_since_reset = 0; }
    if (g_vol_step) { gain += g_vol_step * 0.1f; if (gain < 0.f) gain = 0.f; if (gain > 2.f) gain = 2.f; ngpc_audio_set_gain(gain); g_vol_step = 0; }
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    double now = (double)(t.QuadPart - t0.QuadPart) / (double)fq.QuadPart;
    if (run_seconds > 0 && now >= run_seconds) g_quit = 1;
    if (now > next + 2 * frame_s) next = now;                      /* fell behind (window drag, load): resynchronise; never burst frames to catch up */
    if (now >= next) { run_frame(); g_paced_frames++; next += frame_s; if (have_audio) audio_pump(); InvalidateRect(g_hwnd, NULL, FALSE); UpdateWindow(g_hwnd); }
    else { if (have_audio) audio_pump(); Sleep(1); }
  }
  timeEndPeriod(1);
  { LARGE_INTEGER te; QueryPerformanceCounter(&te); double el = (double)(te.QuadPart - t0.QuadPart) / (double)fq.QuadPart; if (run_seconds > 0) printf("paced run: %u frames in %.3f s = %.3f Hz\n", g_paced_frames, el, g_paced_frames / el); }
  if (have_audio && run_seconds > 0) { MMTIME mt; memset(&mt, 0, sizeof mt); mt.wType = TIME_SAMPLES; waveOutGetPosition(g_wo, &mt, sizeof mt); printf("audio: %llu frames queued (%.2f s), %llu dropped (%.3f s), device played %lu samples (%.2f s)\n", g_aq_frames, g_aq_frames / 48000.0, g_adrop_frames, g_adrop_frames / 48000.0, (unsigned long)mt.u.sample, mt.u.sample / 48000.0); }
  if (have_audio) { waveOutReset(g_wo); for (int i = 0; i < ABUF; i++) waveOutUnprepareHeader(g_wo, &g_hdr[i], sizeof g_hdr[i]); waveOutClose(g_wo); }
  save_flash(argv[2], nr, orig);
  return 0;
}
