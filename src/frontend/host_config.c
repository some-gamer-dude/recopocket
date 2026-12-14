#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "host_config.h"

/* ---- warning collection ---- */
#define CFG_MAX_WARN 32
static char g_warn[CFG_MAX_WARN][256];
static int  g_nwarn;

static void warn(const char *fmt, ...) {
  if (g_nwarn >= CFG_MAX_WARN) return;
  va_list ap; va_start(ap, fmt);
  vsnprintf(g_warn[g_nwarn], sizeof g_warn[0], fmt, ap);
  va_end(ap);
  g_nwarn++;
}

int  host_config_warnings(void) { return g_nwarn; }
const char *host_config_warning(int i) { return (i >= 0 && i < g_nwarn) ? g_warn[i] : NULL; }

/* ---- path ---- */
static char g_path[MAX_PATH];
static char g_override[MAX_PATH];

void host_config_set_path(const char *path) {
  if (path && *path) {
    snprintf(g_override, sizeof g_override, "%s", path);
    snprintf(g_path, sizeof g_path, "%s", path);
  } else {
    g_override[0] = 0;
    g_path[0] = 0;                 /* recomputed on the next request */
  }
}

const char *host_config_path(void) {
  if (g_path[0]) return g_path;
  char base[MAX_PATH];
  if (!GetEnvironmentVariableA("APPDATA", base, sizeof base) || !base[0]) {
    /* No APPDATA: fall back next to the executable rather than failing outright. */
    char exe[MAX_PATH]; DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!n) { snprintf(g_path, sizeof g_path, "recopocket.cfg"); return g_path; }
    char *slash = strrchr(exe, '\\'); if (slash) *slash = 0;
    snprintf(g_path, sizeof g_path, "%srecopocket.cfg", exe);
    return g_path;
  }
  CreateDirectoryA(base, NULL);                       /* idempotent */
  char dir[MAX_PATH];
  snprintf(dir, sizeof dir, "%s\\RecoPocket", base);
  CreateDirectoryA(dir, NULL);                        /* idempotent */
  snprintf(g_path, sizeof g_path, "%s\\recopocket.cfg", dir);
  return g_path;
}

/* ---- defaults ---- */
void host_config_defaults(host_config *cfg) {
  memset(cfg, 0, sizeof *cfg);
  cfg->scale_mode = SCALE_INTEGER;
  cfg->scale = 4;
  cfg->fullscreen = 0;
  cfg->win_w = 0; cfg->win_h = 0;
  cfg->volume = 100;
  cfg->muted = 0;
  cfg->backend = HOST_SRC_AUTO;
  cfg->deadzone = 30;
  cfg->device = -1;

  /* Keyboard defaults: arrows = D-pad, Z = A, X = B, Enter = Option. */
  cfg->keys[CFG_UP].source    = HOST_SRC_KEYBOARD; cfg->keys[CFG_UP].code    = 0x26; /* VK_UP */
  cfg->keys[CFG_DOWN].source  = HOST_SRC_KEYBOARD; cfg->keys[CFG_DOWN].code  = 0x28; /* VK_DOWN */
  cfg->keys[CFG_LEFT].source  = HOST_SRC_KEYBOARD; cfg->keys[CFG_LEFT].code  = 0x25; /* VK_LEFT */
  cfg->keys[CFG_RIGHT].source = HOST_SRC_KEYBOARD; cfg->keys[CFG_RIGHT].code = 0x27; /* VK_RIGHT */
  cfg->keys[CFG_A].source     = HOST_SRC_KEYBOARD; cfg->keys[CFG_A].code     = 'Z';
  cfg->keys[CFG_B].source     = HOST_SRC_KEYBOARD; cfg->keys[CFG_B].code     = 'X';
  cfg->keys[CFG_OPTION].source= HOST_SRC_KEYBOARD; cfg->keys[CFG_OPTION].code= 0x0D; /* VK_RETURN */

  /* Controller defaults: XInput D-pad bits 0..3, A=12, B=13, START=7 for Option. */
  cfg->pad[CFG_UP].source    = HOST_SRC_XINPUT; cfg->pad[CFG_UP].code    = 0;  /* DPAD_UP */
  cfg->pad[CFG_DOWN].source  = HOST_SRC_XINPUT; cfg->pad[CFG_DOWN].code  = 1;  /* DPAD_DOWN */
  cfg->pad[CFG_LEFT].source  = HOST_SRC_XINPUT; cfg->pad[CFG_LEFT].code  = 2;  /* DPAD_LEFT */
  cfg->pad[CFG_RIGHT].source = HOST_SRC_XINPUT; cfg->pad[CFG_RIGHT].code = 3;  /* DPAD_RIGHT */
  cfg->pad[CFG_A].source     = HOST_SRC_XINPUT; cfg->pad[CFG_A].code     = 12; /* A */
  cfg->pad[CFG_B].source     = HOST_SRC_XINPUT; cfg->pad[CFG_B].code     = 13; /* B */
  cfg->pad[CFG_OPTION].source= HOST_SRC_XINPUT; cfg->pad[CFG_OPTION].code= 7;  /* START */

  snprintf(cfg->link_host, sizeof cfg->link_host, "127.0.0.1");
  cfg->link_port = 4444;
}

/* ---- parsing helpers ---- */
static char *trim(char *s) {
  while (*s && isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}

static int parse_int(const char *v, int *out) {
  if (!v || !*v) return 0;
  char *end = NULL; long n = strtol(v, &end, 10);
  if (end == v || (end && *end && !isspace((unsigned char)*end))) return 0;
  *out = (int)n; return 1;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Parse "source:code" or a bare code into a binding. */
static int parse_binding(const char *v, host_binding *b, int default_source) {
  const char *colon = strchr(v, ':');
  int src = default_source;
  if (colon) {
    char sbuf[32]; size_t n = (size_t)(colon - v);
    if (n >= sizeof sbuf) return 0;
    memcpy(sbuf, v, n); sbuf[n] = 0;
    if (!strcmp(sbuf, "kbd") || !strcmp(sbuf, "keyboard")) src = HOST_SRC_KEYBOARD;
    else if (!strcmp(sbuf, "xinput") || !strcmp(sbuf, "pad")) src = HOST_SRC_XINPUT;
    else if (!strcmp(sbuf, "dinput") || !strcmp(sbuf, "directinput")) src = HOST_SRC_DIRECTINPUT;
    else return 0;
    v = colon + 1;
  }
  int code;
  if (!parse_int(v, &code)) return 0;
  b->source = src; b->code = code;
  return 1;
}

static const char *const CFG_NAMES[CFG_COUNT] = {"up","down","left","right","a","b","option"};

static int cfg_index(const char *name) {
  for (int i = 0; i < CFG_COUNT; i++) if (!strcmp(name, CFG_NAMES[i])) return i;
  return -1;
}


int host_config_load(host_config *cfg) {
  host_config_defaults(cfg);
  g_nwarn = 0;
  const char *path = host_config_path();
  FILE *f = fopen(path, "rb");
  if (!f) return 0;                          /* no file: defaults are correct, not an error */
  char line[512]; int lineno = 0;
  while (fgets(line, sizeof line, f)) {
    lineno++;
    char *s = trim(line);
    if (!*s || *s == '#' || *s == ';') continue;
    /* Section headers such as "[video]" are accepted and ignored: they exist to make
     * the file readable, and the keys are unique across the whole file. */
    if (*s == '[') {
      char *close = strchr(s, ']');
      if (!close || close == s + 1) { warn("line %d: malformed section header, ignored", lineno); continue; }
      continue;
    }
    char *eq = strchr(s, '=');
    if (!eq) { warn("line %d: not a 'key = value' pair, ignored", lineno); continue; }
    *eq = 0;
    char *key = trim(s), *val = trim(eq + 1);
    if (!*key) { warn("line %d: empty key, ignored", lineno); continue; }

    int n;
    if (!strcmp(key, "scale_mode")) {
      if (!parse_int(val, &n)) { warn("line %d: scale_mode must be a number", lineno); continue; }
      cfg->scale_mode = n ? SCALE_FIT : SCALE_INTEGER;
    } else if (!strcmp(key, "scale")) {
      if (!parse_int(val, &n)) { warn("line %d: scale must be a number", lineno); continue; }
      if (n < 1 || n > 16) warn("line %d: scale %d out of range 1-16, clamped", lineno, n);
      cfg->scale = clampi(n, 1, 16);
    } else if (!strcmp(key, "fullscreen")) {
      if (!parse_int(val, &n)) { warn("line %d: fullscreen must be 0 or 1", lineno); continue; }
      cfg->fullscreen = n ? 1 : 0;
    } else if (!strcmp(key, "window_width")) {
      if (!parse_int(val, &n)) { warn("line %d: window_width must be a number", lineno); continue; }
      /* 0 means "no saved size": the player then uses its default window size. */
      if (n < 0 || n > 16384) warn("line %d: window_width %d out of range, clamped", lineno, n);
      cfg->win_w = clampi(n, 0, 16384);
    } else if (!strcmp(key, "window_height")) {
      if (!parse_int(val, &n)) { warn("line %d: window_height must be a number", lineno); continue; }
      if (n < 0 || n > 16384) warn("line %d: window_height %d out of range, clamped", lineno, n);
      cfg->win_h = clampi(n, 0, 16384);
    } else if (!strcmp(key, "volume")) {
      if (!parse_int(val, &n)) { warn("line %d: volume must be a number", lineno); continue; }
      if (n < 0 || n > 100) warn("line %d: volume %d out of range 0-100, clamped", lineno, n);
      cfg->volume = clampi(n, 0, 100);
    } else if (!strcmp(key, "muted")) {
      if (!parse_int(val, &n)) { warn("line %d: muted must be 0 or 1", lineno); continue; }
      cfg->muted = n ? 1 : 0;
    } else if (!strcmp(key, "input_backend")) {
      if (!strcmp(val, "auto")) cfg->backend = HOST_SRC_AUTO;
      else if (!strcmp(val, "xinput")) cfg->backend = HOST_SRC_XINPUT;
      else if (!strcmp(val, "directinput")) cfg->backend = HOST_SRC_DIRECTINPUT;
      else if (!strcmp(val, "keyboard")) cfg->backend = HOST_SRC_KEYBOARD;
      else warn("line %d: unknown input_backend '%s' (auto|xinput|directinput|keyboard), ignored", lineno, val);
    } else if (!strcmp(key, "deadzone")) {
      if (!parse_int(val, &n)) { warn("line %d: deadzone must be a number", lineno); continue; }
      if (n < 0 || n > 100) warn("line %d: deadzone %d out of range 0-100, clamped", lineno, n);
      cfg->deadzone = clampi(n, 0, 100);
    } else if (!strcmp(key, "input_device")) {
      if (!parse_int(val, &n)) { warn("line %d: input_device must be a number", lineno); continue; }
      cfg->device = n < 0 ? -1 : n;
    } else if (!strcmp(key, "link_host")) {
      if (!*val) { warn("line %d: link_host is empty, ignored", lineno); continue; }
      snprintf(cfg->link_host, sizeof cfg->link_host, "%s", val);
    } else if (!strcmp(key, "link_port")) {
      if (!parse_int(val, &n)) { warn("line %d: link_port must be a number", lineno); continue; }
      if (n < 1 || n > 65535) warn("line %d: link_port %d out of range 1-65535, clamped", lineno, n);
      cfg->link_port = clampi(n, 1, 65535);
    } else if (!strncmp(key, "key_", 4)) {
      int i = cfg_index(key + 4);
      if (i < 0) { warn("line %d: unknown control '%s', ignored", lineno, key + 4); continue; }
      if (!parse_binding(val, &cfg->keys[i], HOST_SRC_KEYBOARD))
        warn("line %d: bad binding '%s' for %s, ignored", lineno, val, key + 4);
    } else if (!strncmp(key, "pad_", 4)) {
      int i = cfg_index(key + 4);
      if (i < 0) { warn("line %d: unknown control '%s', ignored", lineno, key + 4); continue; }
      if (!parse_binding(val, &cfg->pad[i], HOST_SRC_XINPUT))
        warn("line %d: bad binding '%s' for %s, ignored", lineno, val, key + 4);
    } else {
      warn("line %d: unknown key '%s', ignored", lineno, key);
    }
  }
  fclose(f);
  return g_nwarn;
}


/* ---- writing ---- */
/* Writes to a temporary file and renames it over the live file, so that an interrupted
 * or failed write can never destroy a valid configuration. */
int host_config_save(const host_config *cfg) {
  const char *path = host_config_path();
  char tmp[MAX_PATH];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);
  FILE *f = fopen(tmp, "wb");
  if (!f) return 1;
  fprintf(f, "# RecoPocket host configuration\n");
  fprintf(f, "# Location: %s\n", path);
  fprintf(f, "# Delete this file to restore factory defaults.\n");
  fprintf(f, "# Section headers are for readability only; the keys are unique file-wide.\n");
  fprintf(f, "\n[video]\n");
  fprintf(f, "scale_mode = %d\n", cfg->scale_mode == SCALE_FIT ? 1 : 0);
  fprintf(f, "scale = %d\n", cfg->scale);
  fprintf(f, "fullscreen = %d\n", cfg->fullscreen ? 1 : 0);
  fprintf(f, "window_width = %d\n", cfg->win_w);
  fprintf(f, "window_height = %d\n", cfg->win_h);
  fprintf(f, "\n[audio]\n");
  fprintf(f, "volume = %d\n", cfg->volume);
  fprintf(f, "muted = %d\n", cfg->muted ? 1 : 0);
  fprintf(f, "\n[input]\n");
  fprintf(f, "input_backend = %s\n",
          cfg->backend == HOST_SRC_XINPUT ? "xinput" :
          cfg->backend == HOST_SRC_DIRECTINPUT ? "directinput" :
          cfg->backend == HOST_SRC_KEYBOARD ? "keyboard" : "auto");
  fprintf(f, "deadzone = %d\n", cfg->deadzone);
  fprintf(f, "input_device = %d\n", cfg->device);
  static const char *const kn[CFG_COUNT] = {"up","down","left","right","a","b","option"};
  for (int i = 0; i < CFG_COUNT; i++) {
    if (cfg->keys[i].code >= 0) fprintf(f, "key_%s = %d\n", kn[i], cfg->keys[i].code);
    if (cfg->pad[i].code  >= 0) fprintf(f, "pad_%s = %d\n", kn[i], cfg->pad[i].code);
  }
  fprintf(f, "\n[link]\n");
  fprintf(f, "link_host = %s\n", cfg->link_host);
  fprintf(f, "link_port = %d\n", cfg->link_port);
  int bad = ferror(f);
  if (fclose(f) != 0 || bad) { remove(tmp); return 2; }
  /* Replace atomically. MOVEFILE_REPLACE_EXISTING keeps the destination's identity
   * while guaranteeing that the old content is only lost once the new file exists. */
  if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    remove(tmp);
    return 3;
  }
  return 0;
}
