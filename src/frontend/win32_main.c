/* Windows player: window, input, audio output, menu and frame pacing around the system layer.
 *
 *   usage: recopocket BIOS ROM [--scale N] [--frames N] [--interp] [--hz N] [--run-seconds N]
 *         [--link-listen PORT] [--link-connect HOST:PORT] [--buttons FILE] [--flash-selftest]
 *         [--config FILE] [--save-slot N] [--no-config]
 *
 *   keys: arrows = D-pad, Z = A, X = B, Enter = Option, P = power button (pressed
 *         automatically at start), Esc = quit, F11 = full screen, F5 = reset,
 *         [ and ] = volume. A menu bar provides the same controls plus controller
 *         configuration and link-session setup.
 *
 *   Cartridge flash changes are written to <rom>.sav next to the ROM on exit and loaded
 *   on start. The ROM image itself is never modified.
 *
 *   Host configuration lives in %APPDATA%\RecoPocket\recopocket.cfg and is created on
 *   first run. Delete it to restore factory defaults.
 *
 * This file is host-side only. The guest hardware layer, the CPU core, the lifter and the
 * link wire protocol are unchanged.
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <mmsystem.h>
#include "ngpc.h"
#include "t900_rt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

/* Recompiled blocks for the cartridge and the BIOS are linked in by tools/build_player.py; without them the player interprets. */
extern const rt_block rom_blocks[] __attribute__((weak)); extern const size_t rom_nblocks __attribute__((weak));
extern const rt_block bios_blocks[] __attribute__((weak)); extern const size_t bios_nblocks __attribute__((weak));

#include "link_tcp.h"
#include "host_config.h"
#include "host_input.h"
#include "host_menu.h"
#include "host_save.h"

enum { W = 160, H = 152, ABUF = 6, AFRAMES = 960 };

/* Build identification, shown by Help > Version. */
#define RECO_VERSION "0.1.0"
#define RECO_BUILD_DATE __DATE__ " " __TIME__

static uint8_t *load_file(const char *p, size_t *n) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
  uint8_t *b = malloc(*n ? *n : 1); if (fread(b, 1, *n, f) != *n) { fclose(f); free(b); return NULL; }
  fclose(f); return b;
}

static volatile int g_quit, g_power, g_reset, g_fullscreen, g_vol_step;
static HWND g_hwnd;
static uint32_t g_shadow[W * H];
static BITMAPINFO g_bmi;

/* Host state shared between the window procedure and the menu. */
static host_config g_cfg;
static int  g_use_blocks;
static int  g_have_audio;
static int  g_minimized;
static char g_title[256];
static char g_rompath[MAX_PATH];
static uint8_t *g_orig_rom;
static size_t   g_orig_rom_n;
static int  g_save_slot;
static int  g_link_mode;            /* 0 none, 1 listen, 2 connect */
static char g_link_arg[256];
static int  g_headless;             /* --frames run: no window, no modal dialogs */
static FILE *g_log;

/* Diagnostics log: technical detail goes here, the user sees a concise message. */
static void logf_(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  if (g_log) { vfprintf(g_log, fmt, ap); fputc('\n', g_log); fflush(g_log); }
  va_end(ap);
}
static void log_open(void) {
  char dir[MAX_PATH], path[MAX_PATH];
  if (!GetEnvironmentVariableA("APPDATA", dir, sizeof dir) || !dir[0]) return;
  snprintf(path, sizeof path, "%s\\RecoPocket", dir);
  CreateDirectoryA(path, NULL);
  snprintf(path, sizeof path, "%s\\RecoPocket\\player.log", dir);
  g_log = fopen(path, "ab");
}

static void user_error(const char *title, const char *msg) {
  logf_("%s: %s", title, msg);
  /* In a headless run there is no window to parent the dialog to, and a modal box
   * would block the run forever. The message still goes to the log and to stderr. */
  if (g_headless) { fprintf(stderr, "%s: %s\n", title, msg); return; }
  MessageBoxA(g_hwnd ? g_hwnd : NULL, msg, title, MB_OK | MB_ICONWARNING);
}

/* ---- video ---- */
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

/* The guest framebuffer is 160x152. The display never stretches it disproportionately
 * and never crops it: either an integer multiple is used, or the image is scaled to fit
 * while preserving the 160:152 aspect ratio. The unused area is filled with black. */
static void paint(HDC dc) {
  RECT rc; GetClientRect(g_hwnd, &rc);
  int cw = rc.right - rc.left, ch = rc.bottom - rc.top;
  if (cw <= 0 || ch <= 0) return;
  int dw, dh;
  if (g_cfg.scale_mode == SCALE_FIT) {
    int s_num = cw * H, s_den = W * ch;
    if (s_num <= s_den) { dw = cw; dh = cw * H / W; }
    else { dh = ch; dw = ch * W / H; }
    if (dw < 1) dw = 1; if (dh < 1) dh = 1;
  } else {
    int s = g_cfg.scale; if (s < 1) s = 1;
    dw = W * s; dh = H * s;
    if (dw > cw || dh > ch) {              /* window too small: fall back to fit */
      int s_num = cw * H, s_den = W * ch;
      if (s_num <= s_den) { dw = cw; dh = cw * H / W; } else { dh = ch; dw = ch * W / H; }
      if (dw < 1) dw = 1; if (dh < 1) dh = 1;
    }
  }
  int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
  if (dx > 0 || dy > 0) { HBRUSH b = (HBRUSH)GetStockObject(BLACK_BRUSH); RECT r;
    r = (RECT){ 0, 0, cw, dy }; FillRect(dc, &r, b); r = (RECT){ 0, dy + dh, cw, ch }; FillRect(dc, &r, b);
    r = (RECT){ 0, dy, dx, dy + dh }; FillRect(dc, &r, b); r = (RECT){ dx + dw, dy, cw, dy + dh }; FillRect(dc, &r, b); }
  SetStretchBltMode(dc, COLORONCOLOR);       /* nearest-neighbour: no smoothing */
  StretchDIBits(dc, dx, dy, dw, dh, 0, 0, W, H, g_shadow, &g_bmi, DIB_RGB_COLORS, SRCCOPY);
}

/* ---- audio ---- */
static HWAVEOUT g_wo; static unsigned long long g_aq_frames, g_adrop_frames; static unsigned g_aunder;
static WAVEHDR g_hdr[ABUF];
static int16_t g_abuf[ABUF][AFRAMES * 2];

/* The number of audio frames one guest video frame produces: LINE_FC*LINES_TOTAL fc ticks
 * at one sample per 128 fc ticks. This is NOT a whole number (800.6641), so the host must
 * carry the fractional remainder across frame boundaries. */
#define AUDIO_PER_VIDEO_FRAME ((double)(LINE_FC * LINES_TOTAL) / 128.0)

/* Staging FIFO: audio taken from the guest but not yet handed to the sound device.
 *
 * The guest produces audio in fractional video-frame amounts while the host device
 * consumes it in fixed 960-frame buffers. The FIFO sits between the two so that neither
 * side has to match the other's granularity. It is sized to hold several host buffers
 * so a momentary device delay cannot overflow it. */
#define AFIFO_FRAMES (8 * AFRAMES)
static int16_t g_afifo[AFIFO_FRAMES * 2];
static size_t g_afifo_w, g_afifo_r;            /* monotonic write/read frame counters */
static double g_audio_owed;                 /* audio frames owed to the host, including the fraction */

static int audio_open(void) {
  WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 48000, 48000 * 4, 4, 16, 0 };
  if (waveOutOpen(&g_wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) return 0;
  for (int i = 0; i < ABUF; i++) { memset(&g_hdr[i], 0, sizeof g_hdr[i]); g_hdr[i].lpData = (LPSTR)g_abuf[i]; g_hdr[i].dwBufferLength = AFRAMES * 4; waveOutPrepareHeader(g_wo, &g_hdr[i], sizeof g_hdr[i]); g_hdr[i].dwFlags |= WHDR_DONE; }
  return 1;
}

/* Accounts for the audio one guest video frame just produced. */
static void audio_account_frame(void) { g_audio_owed += AUDIO_PER_VIDEO_FRAME; }

/* Number of frames currently held in the staging FIFO. */
static size_t audio_fifo_count(void) { return g_afifo_w - g_afifo_r; }

/* Moves up to `want` frames from the guest ring into the staging FIFO, taking only what
 * the guest has actually produced and what the FIFO has room for.
 *
 * The guest is drained at exactly its own production rate: g_audio_owed accumulates one
 * video frame's worth of production per guest frame, and the fractional remainder is
 * carried across frame boundaries. Nothing is discarded here, so nothing is lost. */
static void audio_fill_fifo(void) {
  size_t whole = (size_t)g_audio_owed;              /* whole frames owed */
  double frac = g_audio_owed - (double)whole;        /* fraction carried forward */
  size_t room = AFIFO_FRAMES - audio_fifo_count();
  if (!whole) { g_audio_owed = frac; return; }
  if (whole > room) whole = room;
  size_t avail = ngpc_audio_available();
  if (!avail) { g_audio_owed = frac + (double)whole; return; }   /* guest has not produced yet */
  if (whole > avail) whole = avail;
  size_t got = 0;
  if (whole) {
    /* The FIFO is a ring: a write may wrap past the end of the array, so it is split. */
    size_t start = g_afifo_w % AFIFO_FRAMES;
    size_t first = AFIFO_FRAMES - start; if (first > whole) first = whole;
    got = ngpc_audio_read(g_afifo + start * 2, first);
    if (got < first) { g_afifo_w += got; g_audio_owed = frac + (double)(whole - got); return; }
    size_t second = whole - first;
    if (second) {
      size_t got2 = ngpc_audio_read(g_afifo, second);
      got += got2;
    }
  }
  g_afifo_w += got;
  g_audio_owed = frac + (double)(whole - got);
}

/* Hands staged audio to the sound device. A host buffer is filled only from the FIFO,
 * and only when the device has released it. */
static void audio_submit(void) {
  while (audio_fifo_count() >= AFRAMES) {
    int free_buf = -1;
    for (int i = 0; i < ABUF; i++) {
      if (g_hdr[i].dwFlags & WHDR_DONE) { free_buf = i; break; }
    }
    if (free_buf < 0) break;                  /* every buffer is owned by the device: wait */

    /* Copy a full buffer's worth out of the FIFO. */
    for (int i = 0; i < AFRAMES; i++) {
      size_t src = (g_afifo_r + i) % AFIFO_FRAMES;
      g_abuf[free_buf][i * 2]     = g_afifo[src * 2];
      g_abuf[free_buf][i * 2 + 1] = g_afifo[src * 2 + 1];
    }
    g_afifo_r += AFRAMES;

    g_hdr[free_buf].dwFlags &= ~WHDR_DONE;
    MMRESULT mr = waveOutWrite(g_wo, &g_hdr[free_buf], sizeof g_hdr[free_buf]);
    if (mr != MMSYSERR_NOERROR) {
      g_aunder++;
      g_hdr[free_buf].dwFlags |= WHDR_DONE;
      break;
    }
    g_aq_frames += AFRAMES;
  }
}

static void audio_pump(void) {
  if (!g_wo) return;

  /* Overflow guard. The guest ring holds 16384 frames and the staging FIFO holds
   * AFIFO_FRAMES, so together they buffer ~0.5 s of audio. If the FIFO is full and the
   * guest is still producing, the excess has nowhere to go: the guest ring would
   * overflow and silently discard its oldest samples. The excess is discarded here
   * instead, and counted so the loss is always visible in the report. */
  if (audio_fifo_count() >= AFIFO_FRAMES) {
    size_t avail = ngpc_audio_available();
    const size_t GUARD = 8 * AFRAMES;
    if (avail > GUARD) {
      static int16_t junk[AFRAMES * 2];
      while (ngpc_audio_available() > GUARD) { ngpc_audio_read(junk, AFRAMES); g_adrop_frames += AFRAMES; }
    }
  }

  audio_fill_fifo();
  audio_submit();
}

/* The host applies the volume and mute state at the presentation boundary only. The
 * guest audio hardware keeps running identically whatever the host volume is. */
static float g_gain = 1.0f;
static void audio_apply_volume(void) {
  float g = g_cfg.muted ? 0.0f : (g_cfg.volume / 100.0f) * 2.0f;
  if (g < 0.f) g = 0.f; if (g > 2.f) g = 2.f;
  g_gain = g;
  ngpc_audio_set_gain(g);
}

/* ---- menu actions ---- */
static void act_exit(void *u) { (void)u; g_quit = 1; }
static void act_set_scale(void *u, int s) { (void)u; g_cfg.scale = s; g_cfg.scale_mode = SCALE_INTEGER; InvalidateRect(g_hwnd, NULL, FALSE); }
static void act_set_scale_mode(void *u, int m) { (void)u; g_cfg.scale_mode = m; InvalidateRect(g_hwnd, NULL, FALSE); }
static void act_toggle_fullscreen(void *u) { (void)u; toggle_fullscreen(); InvalidateRect(g_hwnd, NULL, FALSE); }
static void act_set_volume(void *u, int v) { (void)u; g_cfg.volume = v; audio_apply_volume(); }
static void act_toggle_mute(void *u) { (void)u; g_cfg.muted = !g_cfg.muted; audio_apply_volume(); }
static void act_set_backend(void *u, int b) { (void)u; g_cfg.backend = b; host_input_set_config(&g_cfg); }
static void act_set_device(void *u, int d) { (void)u; g_cfg.device = d; host_input_set_config(&g_cfg); }
static void act_restore_defaults(void *u) {
  (void)u;
  host_config d; host_config_defaults(&d);
  for (int i = 0; i < CFG_COUNT; i++) { g_cfg.keys[i] = d.keys[i]; g_cfg.pad[i] = d.pad[i]; }
  host_input_set_config(&g_cfg);
  user_error("RecoPocket", "The default control mappings have been restored.");
}

/* The control configuration dialog. It is modal, so its keystrokes never reach the
 * guest. The bindings themselves are edited in the configuration file. */
static void act_configure_controls(void *u) {
  (void)u;
  const char *names[CFG_COUNT] = { "Up", "Down", "Left", "Right", "A", "B", "Option" };
  char text[2048]; int pos = 0;
  pos += snprintf(text + pos, sizeof text - pos,
    "RecoPocket - Configure controls\n\n"
    "Keyboard and controller bindings are stored in:\n  %s\n\n"
    "Current keyboard bindings:\n", host_config_path());
  for (int i = 0; i < CFG_COUNT; i++) {
    int vk = g_cfg.keys[i].code;
    char kn[32];
    if (vk >= 'A' && vk <= 'Z') snprintf(kn, sizeof kn, "%c", vk);
    else if (vk >= 0x30 && vk <= 0x39) snprintf(kn, sizeof kn, "%c", vk);
    else snprintf(kn, sizeof kn, "VK 0x%02X", vk);
    pos += snprintf(text + pos, sizeof text - pos, "  %-8s %s\n", names[i], kn);
  }
  pos += snprintf(text + pos, sizeof text - pos,
    "\nController bindings use the button numbering of the active backend:\n"
    "  XInput       button bit index (A=12, B=13, X=14, START=7, D-pad=0..3)\n"
    "  DirectInput  button offset, 0-based\n\n"
    "Bindings can be edited by hand in the configuration file, for example:\n"
    "  key_a = kbd:90\n"
    "  pad_a = xinput:12\n"
    "  pad_up = dinput:0\n\n"
    "Use Input > Restore default mappings to return to the defaults.");
  MessageBoxA(g_hwnd, text, "Configure controls", MB_OK | MB_ICONINFORMATION);
}

static void act_link_host(void *u) {
  (void)u;
  snprintf(g_link_arg, sizeof g_link_arg, "0.0.0.0:%d", g_cfg.link_port);
  g_link_mode = 1;
  if (link_start("listen", g_link_arg)) {
    logf_("link: hosting on %s", g_link_arg);
    user_error("RecoPocket", "The link session is now hosting. Start a second instance and choose Join session.");
  } else {
    g_link_mode = 0;
    logf_("link: could not host on %s", g_link_arg);
    user_error("RecoPocket", "Could not start hosting. The port may already be in use.");
  }
}

static void act_link_join(void *u) {
  (void)u;
  snprintf(g_link_arg, sizeof g_link_arg, "%s:%d", g_cfg.link_host, g_cfg.link_port);
  g_link_mode = 2;
  if (link_start("connect", g_link_arg)) {
    logf_("link: joining %s", g_link_arg);
    user_error("RecoPocket", "The link session is connecting. The title bar shows the status.");
  } else {
    g_link_mode = 0;
    logf_("link: could not join %s", g_link_arg);
    user_error("RecoPocket", "Could not join the session. Check that the other instance is hosting on the same port.");
  }
}

static void act_link_disconnect(void *u) {
  (void)u;
  logf_("link: disconnect requested");
  g_link_mode = 0;
  /* Orderly close: flush the queue, half-close, drain, then close the socket. */
  link_shutdown(250);
  user_error("RecoPocket", "The link session has been closed.");
}

static void act_show_help(void *u, int topic) {
  (void)u;
  char text[2048];
  if (topic == 0) {
    snprintf(text, sizeof text,
      "RecoPocket - Controls\n\n"
      "Keyboard (default)\n"
      "  Arrow keys   D-pad\n"
      "  Z            A button\n"
      "  X            B button\n"
      "  Enter        Option\n"
      "  P            Power button (held automatically for the first 40 frames)\n"
      "  F5           Reset the console\n"
      "  F11          Fullscreen\n"
      "  [ and ]      Volume down / up\n"
      "  Esc          Quit\n\n"
      "Controller\n"
      "  XInput and DirectInput pads are detected automatically.\n"
      "  D-pad or the left analog stick moves the D-pad.\n"
      "  A maps to the A button, B to the B button, START to Option.\n"
      "  Use Input > Configure controls to change the mapping.\n\n"
      "Active input backend: %s", host_input_backend_name());
  } else if (topic == 1) {
    snprintf(text, sizeof text,
      "RecoPocket %s\n"
      "Built: %s\n\n"
      "Execution mode: %s\n"
      "Input backend: %s\n"
      "Configuration: %s\n"
      "Cartridge: %s\n"
      "Save file: %s.sav\n",
      RECO_VERSION, RECO_BUILD_DATE,
      g_use_blocks ? "recompiled native blocks" : "interpreter",
      host_input_backend_name(), host_config_path(), g_rompath, g_rompath);
  } else {
    snprintf(text, sizeof text,
      "RecoPocket\n"
      "A recompilation framework for the Neo Geo Pocket Color.\n\n"
      "Created, researched and directed by Christian Kincaid.\n"
      "Network/serial link engineering framework: Caio Luders (ngp-link).\n"
      "Differential testing: ares.\n\n"
      "RecoPocket will always be free and open-source. It is built from hard\n"
      "documentation, dedicated fan research and reverse-engineering efforts.");
  }
  MessageBoxA(g_hwnd, text, topic == 0 ? "Controls" : (topic == 1 ? "Version" : "About"), MB_OK | MB_ICONINFORMATION);
}

static host_menu_actions g_actions = {
  NULL,
  act_exit, act_set_scale, act_set_scale_mode, act_toggle_fullscreen,
  act_set_volume, act_toggle_mute, act_set_backend, act_set_device,
  act_configure_controls, act_restore_defaults,
  act_link_host, act_link_join, act_link_disconnect, act_show_help
};


/* ---- window procedure ---- */
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_CLOSE: g_quit = 1; return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    case WM_SIZE:
      if (w == SIZE_MINIMIZED) { g_minimized = 1; return 0; }
      if (g_minimized) { g_minimized = 0; }
      InvalidateRect(h, NULL, FALSE);
      return 0;
    case WM_ACTIVATE:
      if (LOWORD(w) == WA_INACTIVE) host_input_clear();     /* no stuck input after focus loss */
      return 0;
    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
      int repeat = (l & 0x40000000) != 0;
      if (w == VK_ESCAPE) { g_quit = 1; return 0; }
      if (w == VK_F11 && !repeat) { toggle_fullscreen(); InvalidateRect(h, NULL, FALSE); return 0; }
      if (w == VK_F5 && !repeat) { g_reset = 1; return 0; }
      if (w == VK_OEM_4 && !repeat) { g_vol_step = -1; return 0; }
      if (w == VK_OEM_6 && !repeat) { g_vol_step = 1; return 0; }
      if (w == 'P') { g_power = 1; host_input_key((int)w, 1); return 0; }
      /* Every other key is offered to the input layer, which decides whether it is
       * bound to a guest control. Unbound keys never reach the guest. */
      host_input_key((int)w, 1);
      return 0;
    }
    case WM_KEYUP: case WM_SYSKEYUP: {
      if (w == 'P') { g_power = 0; host_input_key((int)w, 0); return 0; }
      host_input_key((int)w, 0);
      return 0;
    }
    case WM_KILLFOCUS: g_power = 0; host_input_clear(); return 0;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); paint(dc); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    case WM_COMMAND: {
      if (host_menu_command(h, (int)(LOWORD(w)), &g_actions, &g_cfg)) {
        host_menu_update(h, &g_cfg, link_state(), link_fault());
        return 0;
      }
      break;
    }
  }
  return DefWindowProc(h, m, w, l);
}

/* ---- frame ---- */
/* The guest's true frame rate, derived from the documented clock: FC_HZ over one frame of
 * LINE_FC * LINES_TOTAL ticks.
 *
 * The host MUST pace the guest at exactly this rate. If it paces faster, the guest
 * produces audio faster than the sound device consumes it and the surplus accumulates in
 * the PSG ring until the host has to discard a burst of samples, which is audible as a
 * musical hitch. The player used to pace at a flat 60 Hz, which is 0.083 % fast against
 * the guest's real 59.95023662 Hz; that surplus reaches the drop threshold in about
 * 5.7 minutes of continuous playback. */
#define GUEST_FRAME_HZ ((double)FC_HZ / ((double)LINE_FC * (double)LINES_TOTAL))

static int g_since_reset; static unsigned g_paced_frames; static double g_hz = GUEST_FRAME_HZ;   /* output frame rate; the guest's true rate by default (--hz N to override) */
static void run_frame(uint8_t keys) {
  int power = g_power || (g_since_reset >= 3 && g_since_reset < 43);     /* power-on: the console starts with the power button pressed for 40 frames */
  for (int s = 0; s < (int)LINES_TOTAL; s++) { if ((s & 15) == 0) link_poll(); ngpc_set_buttons(keys, power); ngpc_run(LINE_FC); }
  g_since_reset++;
  memcpy(g_shadow, ngpc_framebuffer(), sizeof g_shadow);
}

/* ---- save ---- */
static void save_flash(void) {
  if (!ngpc_cart_dirty()) return;
  size_t n; uint8_t *img = ngpc_cart_image(&n);
  if (!img || n != g_orig_rom_n || !memcmp(img, g_orig_rom, n)) return;
  int rc = save_write(g_rompath, img, n, g_orig_rom, g_orig_rom_n);
  if (rc) user_error("RecoPocket", save_last_error() ? save_last_error() : "The save could not be written.");
}

/* ---- usage ---- */
static void print_usage(const char *exe) {
  fprintf(stderr,
    "RecoPocket %s\n"
    "usage: %s [BIOS ROM] [options]\n"
    "\n"
    "  With no arguments the player looks for the BIOS image (.ngp) and the\n"
    "  cartridge image (.ngc) in the same folder as this executable.\n"
    "\n"
    "  --scale N           window scale, 1..16 (default 4)\n"
    "  --frames N          run N frames without a window (smoke test)\n"
    "  --interp            use the interpreter instead of recompiled blocks\n"
    "  --hz N              output frame rate, 1..240 (default: the guest's own rate, 59.9502)\n"
    "  --run-seconds N     run for N seconds then exit\n"
    "  --link-listen PORT  host a link session on PORT\n"
    "  --link-connect H:P  join a link session\n"
    "  --buttons FILE      replay a button script from FILE\n"
    "  --flash-selftest    exercise the save path (test aid)\n"
    "  --config FILE       use FILE instead of the default configuration\n"
    "  --save-slot N       use save slot N (1 = a second independent slot)\n"
    "  --no-config         ignore the configuration file entirely\n"
    "\n"
    "The BIOS and cartridge images must be supplied by the user; none are bundled.\n",
    RECO_VERSION, exe);
}

/* The directory the player executable lives in. The player looks for the BIOS and the
 * cartridge image next to itself, so a cartridge-specific player can be double-clicked
 * and run without any command line. */
static void exe_dir(const char *exe, char *out, size_t out_n) {
  char buf[MAX_PATH];
  DWORD n = GetModuleFileNameA(NULL, buf, sizeof buf);
  if (!n || n >= sizeof buf) { out[0] = 0; return; }
  char *slash = strrchr(buf, '\\');
  if (slash) *slash = 0;
  snprintf(out, out_n, "%s", buf);
}

/* Searches `dir` for the first file matching `ext` (".ngp", ".ngc"). Returns a malloc'd
 * copy of the full path, or NULL. */
static char *find_first_ext(const char *dir, const char *ext) {
  char pat[MAX_PATH];
  snprintf(pat, sizeof pat, "%s\\*%s", dir, ext);
  WIN32_FIND_DATAA fd;
  HANDLE h = FindFirstFileA(pat, &fd);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  char *found = NULL;
  do {
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN)) {
      char full[MAX_PATH];
      snprintf(full, sizeof full, "%s\\%s", dir, fd.cFileName);
      found = _strdup(full);
      break;
    }
  } while (FindNextFileA(h, &fd));
  FindClose(h);
  return found;
}

/* Locates the BIOS and cartridge images when the player is launched with no file
 * arguments. The BIOS is the .ngp beside the executable and the cartridge is the .ngc
 * beside it. Returns 0 on success. */
static int locate_images_next_to_exe(char *bios_out, char *rom_out) {
  char dir[MAX_PATH];
  exe_dir(NULL, dir, sizeof dir);
  if (!dir[0]) return -1;
  char *bios = find_first_ext(dir, ".ngp");
  char *rom  = find_first_ext(dir, ".ngc");
  if (!bios || !rom) { free(bios); free(rom); return -1; }
  snprintf(bios_out, MAX_PATH, "%s", bios);
  snprintf(rom_out, MAX_PATH, "%s", rom);
  free(bios); free(rom);
  return 0;
}

int main(int argc, char **argv) {
  log_open();

  /* The player may be launched with no arguments at all: a cartridge-specific player
   * then finds the BIOS and the cartridge image next to itself. */
  const char *bios_path = NULL, *rom_path = NULL;
  char auto_bios[MAX_PATH], auto_rom[MAX_PATH];

  /* One pass over the command line. Positional arguments are the BIOS and the cartridge
   * image; options may appear before, between or after them, in any order. */
  const char *files[2];
  int nfiles = 0;
  int i = 1;
  int want_value = 0;
  for (; i < argc; i++) {
    const char *a = argv[i];
    if (want_value) { want_value = 0; continue; }        /* this is an option's value */
    if (a[0] == '-' && a[1]) {
      /* An option. The ones that take a value consume the next argument. */
      if (!strcmp(a, "--link-listen") || !strcmp(a, "--link-connect") ||
          !strcmp(a, "--buttons") || !strcmp(a, "--scale") || !strcmp(a, "--frames") ||
          !strcmp(a, "--hz") || !strcmp(a, "--run-seconds") || !strcmp(a, "--config") ||
          !strcmp(a, "--save-slot")) {
        if (i + 1 < argc) want_value = 1;
        continue;
      }
      continue;
    }
    if (nfiles < 2) files[nfiles++] = a;
  }
  if (nfiles > 0) bios_path = files[0];
  if (nfiles > 1) rom_path  = files[1];

  if (!bios_path || !rom_path) {
    /* No usable file arguments: look for the images next to the executable, so that a
     * cartridge-specific player can simply be double-clicked. */
    char found_bios[MAX_PATH], found_rom[MAX_PATH];
    if (locate_images_next_to_exe(found_bios, found_rom) == 0) {
      if (!bios_path) bios_path = found_bios;
      if (!rom_path)  rom_path  = found_rom;
    }
  }
  if (!bios_path || !rom_path) {
    print_usage(argv[0]);
    user_error("RecoPocket - no cartridge",
               "This player was launched without a BIOS or cartridge image, and none were "
               "found next to the executable.\n\nPut the BIOS image (.ngp) and the "
               "cartridge image (.ngc) in the same folder as the player executable, or "
               "pass them on the command line.");
    return 2;
  }

  /* Second pass: the options themselves. */
  int frames = 0; const char *script = NULL; double run_seconds = 0; int flash_selftest = 0;
  int use_config = 1; const char *config_path = NULL; int requested_slot = 0;
  const char *link_mode_s = NULL, *link_arg_s = NULL;
  int cli_scale = -1;

  for (i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--link-listen") && i + 1 < argc) { link_mode_s = "listen"; link_arg_s = argv[++i]; }
    else if (!strcmp(argv[i], "--link-connect") && i + 1 < argc) { link_mode_s = "connect"; link_arg_s = argv[++i]; }
    else if (!strcmp(argv[i], "--buttons") && i + 1 < argc) script = argv[++i];
    else if (!strcmp(argv[i], "--scale") && i + 1 < argc) cli_scale = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
    else if (!strcmp(argv[i], "--flash-selftest")) flash_selftest = 1;
    else if (!strcmp(argv[i], "--interp")) g_use_blocks = -1;
    else if (!strcmp(argv[i], "--hz") && i + 1 < argc) g_hz = atof(argv[++i]);
    else if (!strcmp(argv[i], "--run-seconds") && i + 1 < argc) run_seconds = atof(argv[++i]);
    else if (!strcmp(argv[i], "--config") && i + 1 < argc) { config_path = argv[++i]; use_config = 1; }
    else if (!strcmp(argv[i], "--no-config")) use_config = 0;
    else if (!strcmp(argv[i], "--save-slot") && i + 1 < argc) requested_slot = atoi(argv[++i]);
    else if (argv[i][0] == '-') {
      char buf[256]; snprintf(buf, sizeof buf, "unknown option '%s'", argv[i]);
      print_usage(argv[0]); fprintf(stderr, "%s\n", buf);
      return 2;
    }
  }

  /* ---- configuration ---- */
  g_headless = (frames > 0);
  if (config_path) host_config_set_path(config_path);
  if (use_config) {
    int warns = host_config_load(&g_cfg);
    for (int i = 0; i < warns; i++) {
      const char *w = host_config_warning(i);
      if (w) logf_("config: %s", w);
    }
    if (warns) {
      char buf[512];
      snprintf(buf, sizeof buf, "%d problem(s) were found in the configuration file. The affected settings were left at their defaults. See %s and the player log for details.", warns, host_config_path());
      user_error("RecoPocket - configuration", buf);
    }
  } else {
    host_config_defaults(&g_cfg);
  }
  if (cli_scale > 0) { g_cfg.scale = cli_scale > 16 ? 16 : cli_scale; g_cfg.scale_mode = SCALE_INTEGER; }

  /* ---- inputs ---- */
  if (!rom_path) {
    char buf[512]; snprintf(buf, sizeof buf, "The cartridge image could not be read:\n  %s", bios_path);
    user_error("RecoPocket - missing cartridge", buf);
    return 3;
  }
  size_t nb, nr; uint8_t *bios = load_file(bios_path, &nb), *rom = load_file(rom_path, &nr);
  if (!bios) {
    char buf[512]; snprintf(buf, sizeof buf, "The BIOS image could not be read:\n  %s", bios_path);
    user_error("RecoPocket - missing BIOS", buf);
    return 3;
  }
  if (!rom) {
    char buf[512]; snprintf(buf, sizeof buf, "The cartridge image could not be read:\n  %s", rom_path);
    user_error("RecoPocket - missing cartridge", buf);
    return 3;
  }
  snprintf(g_rompath, sizeof g_rompath, "%s", rom_path);
  g_orig_rom = (uint8_t *)malloc(nr); memcpy(g_orig_rom, rom, nr); g_orig_rom_n = nr;

  /* ---- save ---- */
  g_save_slot = save_select_slot(g_rompath, g_orig_rom, g_orig_rom_n, requested_slot);
  {
    uint8_t *saved = NULL; size_t saved_n = 0;
    save_load_result r = save_load(g_rompath, g_orig_rom, g_orig_rom_n, &saved, &saved_n);
    if (r == SAVE_LOAD_OK && saved) {
      memcpy(rom, saved, saved_n);
      free(saved);
      logf_("save: loaded %s.sav", g_rompath);
    } else if (r == SAVE_LOAD_MISMATCH || r == SAVE_LOAD_ERROR) {
      logf_("save: %s", save_last_error() ? save_last_error() : "load failed");
      user_error("RecoPocket - save file", save_last_error() ? save_last_error() : "The save file could not be loaded.");
    }
  }

  if (ngpc_init(bios, nb, rom, nr) != 0) {
    user_error("RecoPocket", "The console could not be initialised. The BIOS and cartridge images may be incompatible.");
    return 4;
  }
  int use_blocks = 0;
  if (&rom_nblocks && &bios_nblocks && rom_blocks && bios_blocks) { rt_clear(); rt_register(bios_blocks, bios_nblocks); rt_register(rom_blocks, rom_nblocks); use_blocks = 1; }
  if (g_use_blocks == -1) use_blocks = 0;
  g_use_blocks = use_blocks;
  ngpc_use_blocks(use_blocks);
  if (!use_blocks) logf_("player: running in interpreter mode (no recompiled blocks are linked into this executable)");

  if (link_mode_s) {
    g_link_mode = !strcmp(link_mode_s, "listen") ? 1 : 2;
    snprintf(g_link_arg, sizeof g_link_arg, "%s", link_arg_s);
    if (!link_start(link_mode_s, link_arg_s)) {
      char buf[512];
      snprintf(buf, sizeof buf, "The link session could not be started (%s %s).", link_mode_s, link_arg_s);
      user_error("RecoPocket - link", buf);
      return 5;
    }
  }

  if (frames) {                                   /* smoke test: no window, no pacing */
    /* The headless smoke run uses a fixed scripted input so that it is deterministic
     * and independent of the user's configuration and of any attached controller. This
     * is the established regression stimulus: the A button is pressed on frames
     * 151-155 of every 30-frame period. The guest therefore receives exactly the same
     * input as in the pre-hardening player, which is what makes the framebuffer
     * digests comparable across the change. */
    for (int f = 0; f < frames; f++) { uint8_t keys = (f > 150 && f % 30 < 6) ? BTN_A : 0; run_frame(keys); }
    printf("frames %d digest %08X audio frames pending %zu blocks %s (%llu block executions)\n", frames, ngpc_fb_digest(), ngpc_audio_available(), use_blocks ? "on" : "off", (unsigned long long)ngpc_stat(5));
    if (link_mode_s) printf("link: %u bytes sent, %u bytes received\n", g_ltx_bytes, g_lrx_bytes);
    if (flash_selftest) save_flash();             /* smoke runs never write the .sav unless the flash self-test asked for it */
    return 0;
  }

  WNDCLASSA wc = { 0 }; wc.lpfnWndProc = wndproc; wc.hInstance = GetModuleHandle(NULL); wc.lpszClassName = "RecoPocketWindow"; wc.hCursor = LoadCursor(NULL, IDC_ARROW);
  RegisterClassA(&wc);
  int win_w = g_cfg.win_w ? g_cfg.win_w : W * g_cfg.scale;
  int win_h = g_cfg.win_h ? g_cfg.win_h : H * g_cfg.scale;
  RECT rc = { 0, 0, win_w, win_h }; AdjustWindowRect(&rc, WS_OVERLAPPEDWINDOW, FALSE);
  g_hwnd = CreateWindowA("RecoPocketWindow", "RecoPocket", WS_OVERLAPPEDWINDOW | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, rc.right - rc.left, rc.bottom - rc.top, NULL, NULL, wc.hInstance, NULL);
  if (!g_hwnd) { user_error("RecoPocket", "The player window could not be created."); return 6; }

  host_input_set_window(g_hwnd);
  host_input_init(&g_cfg);
  {
    const char *e = host_input_last_error();
    if (e) {
      logf_("input: %s", e);
      user_error("RecoPocket - input", e);
    }
  }
  host_menu_create(g_hwnd, &g_actions, &g_cfg);

  memset(&g_bmi, 0, sizeof g_bmi); g_bmi.bmiHeader.biSize = sizeof g_bmi.bmiHeader; g_bmi.bmiHeader.biWidth = W; g_bmi.bmiHeader.biHeight = -H; g_bmi.bmiHeader.biPlanes = 1; g_bmi.bmiHeader.biBitCount = 32; g_bmi.bmiHeader.biCompression = BI_RGB;
  int have_audio = audio_open();
  g_have_audio = have_audio;
  if (!have_audio) {
    logf_("audio: no output device; continuing without sound");
    SetWindowTextA(g_hwnd, "RecoPocket (no audio device)");
  }
  audio_apply_volume();
  if (g_cfg.fullscreen) toggle_fullscreen();

  timeBeginPeriod(1);
  LARGE_INTEGER fq, t0; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
  if (g_hz < 1.0 || g_hz > 240.0) g_hz = GUEST_FRAME_HZ;
  double frame_s = 1.0 / g_hz, next = 0;
  int last_link_state = -1;

  while (!g_quit) {
    MSG m; while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
    if (g_reset) { g_reset = 0; ngpc_reset(); g_since_reset = 0; host_input_clear(); }
    if (g_vol_step) {
      g_cfg.volume += g_vol_step * 10;
      if (g_cfg.volume < 0) g_cfg.volume = 0;
      if (g_cfg.volume > 100) g_cfg.volume = 100;
      audio_apply_volume();
      g_vol_step = 0;
      host_menu_update(g_hwnd, &g_cfg, link_state(), link_fault());
    }
    /* The link status shown in the title bar reflects the adapter's actual state. */
    int ls = link_state();
    if (ls != last_link_state) {
      last_link_state = ls;
      host_menu_title(&g_cfg, ls, g_title, sizeof g_title);
      SetWindowTextA(g_hwnd, g_title);
      host_menu_update(g_hwnd, &g_cfg, ls, link_fault());
      if (ls == LINK_FAILED) {
        const char *why = "The link session failed.";
        logf_("link: session failed (fault %d)", link_fault());
        user_error("RecoPocket - link", why);
      }
    }
    LARGE_INTEGER t; QueryPerformanceCounter(&t);
    double now = (double)(t.QuadPart - t0.QuadPart) / (double)fq.QuadPart;
    if (run_seconds > 0 && now >= run_seconds) g_quit = 1;
    if (now > next + 2 * frame_s) next = now;                      /* fell behind (window drag, load): resynchronise; never burst frames to catch up */
    /* The guest does not advance while the window is minimised: the console is paused,
     * not run at a different rate. */
    if (!g_minimized) {
      if (now >= next) {
        host_input_state st = host_input_poll();
        run_frame(st.buttons);
        if (have_audio) audio_account_frame();   /* the guest produced this frame's audio */
        g_paced_frames++;
        next += frame_s;
        if (have_audio) audio_pump();
        InvalidateRect(g_hwnd, NULL, FALSE); UpdateWindow(g_hwnd);
      } else {
        if (have_audio) audio_pump();
        Sleep(1);
      }
    } else {
      Sleep(10);
    }
  }
  timeEndPeriod(1);
  { LARGE_INTEGER te; QueryPerformanceCounter(&te); double el = (double)(te.QuadPart - t0.QuadPart) / (double)fq.QuadPart; if (run_seconds > 0) printf("paced run: %u frames in %.3f s = %.3f Hz\n", g_paced_frames, el, g_paced_frames / el); }
  if (have_audio && run_seconds > 0) { MMTIME mt; memset(&mt, 0, sizeof mt); mt.wType = TIME_SAMPLES; waveOutGetPosition(g_wo, &mt, sizeof mt); printf("audio: %llu frames queued (%.3f s), %llu dropped (%.3f s), %u underruns, device played %lu samples (%.2f s)\n", g_aq_frames, g_aq_frames / 48000.0, g_adrop_frames, g_adrop_frames / 48000.0, g_aunder, (unsigned long)mt.u.sample, mt.u.sample / 48000.0); }
  if (have_audio) { waveOutReset(g_wo); for (int i = 0; i < ABUF; i++) waveOutUnprepareHeader(g_wo, &g_hdr[i], sizeof g_hdr[i]); waveOutClose(g_wo); }
  host_input_shutdown();
  save_flash();
  /* Persist the host preferences on a clean exit. */
  if (use_config) {
    RECT wr; GetWindowRect(g_hwnd, &wr);
    if (!g_fullscreen) { g_cfg.win_w = wr.right - wr.left; g_cfg.win_h = wr.bottom - wr.top; }
    int rc = host_config_save(&g_cfg);
    if (rc) logf_("config: could not save the configuration (error %d)", rc);
  }
  if (g_log) { fclose(g_log); g_log = NULL; }
  return 0;
}
