/* Host-side test fixture for the player hardening work.
 *
 * Verifies, without a physical controller and without a window:
 *   - the configuration file round trip (write, load, defaults, malformed entries)
 *   - numeric range validation and clamping
 *   - the save header binding (a save is refused for the wrong cartridge)
 *   - legacy (headerless) save compatibility
 *   - save atomic replacement and the preservation of the previous save on failure
 *   - save slot selection and cartridge isolation
 *   - the input mapping layer (every guest button, simultaneous presses, release)
 *
 * Usage:  host_tests.exe
 * The fixture uses disposable files under a temporary directory; it never touches a
 * real cartridge or a real save.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_config.h"
#include "host_input.h"
#include "host_save.h"

#define CHECK(cond) do { if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); fails++; } else { passes++; } } while (0)

static int passes, fails;

static char g_dir[MAX_PATH];

static void make_temp_dir(void) {
  char t[MAX_PATH], p[MAX_PATH];
  GetTempPathA(sizeof t, t);
  snprintf(p, sizeof p, "%srecopocket_hosttest_%lu", t, (unsigned long)GetCurrentProcessId());
  CreateDirectoryA(p, NULL);
  snprintf(g_dir, sizeof g_dir, "%s", p);
}

/* The configuration module writes to %APPDATA%. The fixture points APPDATA at a
 * disposable directory for the duration of the run. */
static void set_appdata(void) {
  SetEnvironmentVariableA("APPDATA", g_dir);
}

static void path_in(const char *name, char *out, size_t n) {
  snprintf(out, n, "%s\\%s", g_dir, name);
}

/* ---- configuration tests ---- */
static void test_config_defaults(void) {
  host_config c;
  host_config_defaults(&c);
  CHECK(c.scale == 4);
  CHECK(c.scale_mode == SCALE_INTEGER);
  CHECK(c.volume == 100);
  CHECK(c.muted == 0);
  CHECK(c.backend == HOST_SRC_AUTO);
  CHECK(c.deadzone == 30);
  CHECK(c.device == -1);
  /* Every guest control has a keyboard binding by default. */
  for (int i = 0; i < CFG_COUNT; i++) {
    CHECK(c.keys[i].source == HOST_SRC_KEYBOARD);
    CHECK(c.keys[i].code >= 0);
    CHECK(c.pad[i].source == HOST_SRC_XINPUT);
    CHECK(c.pad[i].code >= 0);
  }
  /* The documented defaults: arrows, Z, X, Enter. */
  CHECK(c.keys[CFG_UP].code    == 0x26);
  CHECK(c.keys[CFG_DOWN].code  == 0x28);
  CHECK(c.keys[CFG_LEFT].code  == 0x25);
  CHECK(c.keys[CFG_RIGHT].code == 0x27);
  CHECK(c.keys[CFG_A].code     == 'Z');
  CHECK(c.keys[CFG_B].code     == 'X');
  CHECK(c.keys[CFG_OPTION].code== 0x0D);
}

static void test_config_roundtrip(void) {
  host_config c;
  host_config_defaults(&c);
  c.volume = 73; c.muted = 1; c.scale = 3; c.scale_mode = SCALE_FIT;
  c.backend = HOST_SRC_DIRECTINPUT; c.deadzone = 55; c.device = 2;
  c.link_port = 5555;
  snprintf(c.link_host, sizeof c.link_host, "10.0.0.7");
  c.keys[CFG_A].code = 'Q';
  c.pad[CFG_A].code  = 3;
  CHECK(host_config_save(&c) == 0);

  host_config d;
  host_config_load(&d);
  CHECK(d.volume == 73);
  CHECK(d.muted == 1);
  CHECK(d.scale == 3);
  CHECK(d.scale_mode == SCALE_FIT);
  CHECK(d.backend == HOST_SRC_DIRECTINPUT);
  CHECK(d.deadzone == 55);
  CHECK(d.device == 2);
  CHECK(d.link_port == 5555);
  CHECK(!strcmp(d.link_host, "10.0.0.7"));
  CHECK(d.keys[CFG_A].code == 'Q');
  CHECK(d.pad[CFG_A].code == 3);
}

static void test_config_malformed(void) {
  char path[MAX_PATH]; path_in("bad.cfg", path, sizeof path);
  FILE *f = fopen(path, "wb");
  CHECK(f != NULL);
  if (!f) return;
  fprintf(f, "this is not a pair\n");
  fprintf(f, "= novalue\n");
  fprintf(f, "unknown_key = 5\n");
  fprintf(f, "volume = notanumber\n");
  fprintf(f, "scale = 999\n");
  fprintf(f, "deadzone = -20\n");
  fprintf(f, "input_backend = nonsense\n");
  fprintf(f, "key_up = kbd:38\n");
  fprintf(f, "key_a = badbinding\n");
  fprintf(f, "# a comment\n");
  fprintf(f, "volume = 42\n");
  fclose(f);

  /* Point the module at the disposable file by copying it into place. */
  const char *cfgpath = host_config_path();
  FILE *src = fopen(path, "rb"), *dst = fopen(cfgpath, "wb");
  CHECK(src && dst);
  if (src && dst) {
    char buf[512]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, src)) > 0) fwrite(buf, 1, n, dst);
  }
  if (src) fclose(src);
  if (dst) fclose(dst);

  host_config c;
  int warns = host_config_load(&c);
  /* Malformed lines are reported, not fatal. */
  CHECK(warns >= 7);
  /* The valid entry after the malformed ones is still applied. */
  CHECK(c.volume == 42);
  /* Out-of-range values are clamped. */
  CHECK(c.scale == 16);
  CHECK(c.deadzone == 0);
  /* An unknown backend leaves the default in place. */
  CHECK(c.backend == HOST_SRC_AUTO);
  /* A valid binding is applied; an invalid one leaves the default. */
  CHECK(c.keys[CFG_UP].code == 38);
  CHECK(c.keys[CFG_A].code == 'Z');
}

static void test_config_missing_file(void) {
  const char *cfgpath = host_config_path();
  remove(cfgpath);
  host_config c;
  int warns = host_config_load(&c);
  /* A missing configuration is not an error and yields the defaults. */
  CHECK(warns == 0);
  CHECK(c.scale == 4);
  CHECK(c.volume == 100);
}

static void test_config_sections(void) {
  /* The file the player itself writes contains section headers such as [video].
     They must be accepted without being reported as problems. */
  host_config c;
  host_config_defaults(&c);
  c.volume = 42; c.scale = 6;
  CHECK(host_config_save(&c) == 0);

  host_config d;
  int warns = host_config_load(&d);
  CHECK(warns == 0);                      /* no section header is a problem */
  CHECK(d.volume == 42);
  CHECK(d.scale == 6);
}


/* ---- save tests ---- */
static void test_save_roundtrip(void) {
  char rom[MAX_PATH], sav[MAX_PATH];
  path_in("cart.rom", rom, sizeof rom);
  path_in("cart.rom.sav", sav, sizeof sav);
  const size_t N = 4096;
  uint8_t *img = (uint8_t *)malloc(N), *orig = (uint8_t *)malloc(N);
  for (size_t i = 0; i < N; i++) { img[i] = (uint8_t)(i * 7); orig[i] = (uint8_t)(i * 3); }

  /* No save yet. */
  uint8_t *out = NULL; size_t out_n = 0;
  CHECK(save_load(rom, orig, N, &out, &out_n) == SAVE_LOAD_NONE);

  /* Write a save, then read it back. */
  CHECK(save_write(rom, img, N, orig, N) == 0);
  CHECK(save_load(rom, orig, N, &out, &out_n) == SAVE_LOAD_OK);
  CHECK(out_n == N);
  CHECK(out && memcmp(out, img, N) == 0);
  free(out); out = NULL;

  /* A save written for a different cartridge is refused and left on disk. */
  uint8_t *other = (uint8_t *)malloc(N);
  for (size_t i = 0; i < N; i++) other[i] = (uint8_t)(i * 11);
  CHECK(save_load(rom, other, N, &out, &out_n) == SAVE_LOAD_MISMATCH);
  CHECK(out == NULL);
  FILE *f = fopen(sav, "rb"); CHECK(f != NULL); if (f) fclose(f);
  free(other);

  /* A legacy headerless save of the right length is accepted. */
  f = fopen(sav, "wb"); CHECK(f != NULL);
  if (f) { fwrite(img, 1, N, f); fclose(f); }
  CHECK(save_load(rom, orig, N, &out, &out_n) == SAVE_LOAD_OK);
  CHECK(out && memcmp(out, img, N) == 0);
  free(out); out = NULL;

  /* A legacy save of the wrong length is not accepted, and is not destroyed. */
  f = fopen(sav, "wb"); CHECK(f != NULL);
  if (f) { fwrite(img, 1, N / 2, f); fclose(f); }
  save_load_result r = save_load(rom, orig, N, &out, &out_n);
  CHECK(r != SAVE_LOAD_OK);
  CHECK(out == NULL);
  f = fopen(sav, "rb"); CHECK(f != NULL); if (f) fclose(f);

  free(img); free(orig);
}

static void test_save_write_preserves_previous(void) {
  char rom[MAX_PATH];
  path_in("keep.rom", rom, sizeof rom);
  const size_t N = 1024;
  uint8_t *a = (uint8_t *)malloc(N), *b = (uint8_t *)malloc(N);
  memset(a, 0xAA, N); memset(b, 0xBB, N);
  CHECK(save_write(rom, a, N, a, N) == 0);
  /* A write with a mismatched size is refused. */
  CHECK(save_write(rom, b, N, a, N / 2) != 0);
  /* The previous save must still be readable and unchanged. */
  uint8_t *out = NULL; size_t out_n = 0;
  CHECK(save_load(rom, a, N, &out, &out_n) == SAVE_LOAD_OK);
  CHECK(out && out_n == N && out[0] == 0xAA);
  free(out);
  free(a); free(b);
}

static void test_save_slots(void) {
  char rom[MAX_PATH];
  path_in("slots.rom", rom, sizeof rom);
  const size_t N = 512;
  uint8_t *img = (uint8_t *)malloc(N);
  memset(img, 0x5A, N);
  save_set_slot(0);
  CHECK(save_select_slot(rom, img, N, 0) == 0);
  CHECK(save_write(rom, img, N, img, N) == 0);
  CHECK(save_select_slot(rom, img, N, 0) == 0);
  /* A second instance takes a separate slot, so the two cannot clobber each other. */
  int s2 = save_select_slot(rom, img, N, 1);
  CHECK(s2 == 1);
  /* When the process owns slot 1, its writes go to the numbered file. */
  save_set_slot(s2);
  CHECK(save_get_slot() == 1);
  CHECK(save_write(rom, img, N, img, N) == 0);
  char p2[MAX_PATH];
  save_active_path(rom, p2, sizeof p2);
  CHECK(strstr(p2, ".sav.2") != NULL);
  FILE *f = fopen(p2, "rb"); CHECK(f != NULL); if (f) fclose(f);
  /* The default slot still holds the first instance's save. */
  char p0[MAX_PATH];
  save_path_for(rom, p0, sizeof p0);
  f = fopen(p0, "rb"); CHECK(f != NULL); if (f) fclose(f);
  save_set_slot(0);
  free(img);
}

/* ---- input tests ---- */
static void test_input_mapping(void) {
  host_config c;
  host_config_defaults(&c);
  c.backend = HOST_SRC_KEYBOARD;
  host_input_init(&c);

  /* Every guest control maps from its default key. */
  host_input_key(0x26, 1); { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x01); } host_input_key(0x26, 0);
  host_input_key(0x28, 1); { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x02); } host_input_key(0x28, 0);
  host_input_key(0x25, 1); { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x04); } host_input_key(0x25, 0);
  host_input_key(0x27, 1); { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x08); } host_input_key(0x27, 0);
  host_input_key('Z', 1);  { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x10); } host_input_key('Z', 0);
  host_input_key('X', 1);  { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x20); } host_input_key('X', 0);
  host_input_key(0x0D, 1); { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x40); } host_input_key(0x0D, 0);

  /* Simultaneous direction and action buttons. */
  host_input_key(0x26, 1); host_input_key('Z', 1);
  { host_input_state s = host_input_poll();
    CHECK((s.buttons & 0x01) && (s.buttons & 0x10));
    CHECK(s.buttons == 0x11); }
  host_input_key(0x26, 0); host_input_key('Z', 0);

  /* Release clears the state. */
  { host_input_state s = host_input_poll(); CHECK(s.buttons == 0); }

  /* An unbound key does not reach the guest. */
  host_input_key('Q', 1);
  { host_input_state s = host_input_poll(); CHECK(s.buttons == 0); }
  host_input_key('Q', 0);

  /* Focus loss clears everything. */
  host_input_key('Z', 1);
  host_input_clear();
  { host_input_state s = host_input_poll(); CHECK(s.buttons == 0); }

  /* A remap is honoured, and the old key stops driving the guest. */
  host_config d; host_config_defaults(&d);
  d.backend = HOST_SRC_KEYBOARD;
  d.keys[CFG_A].code = 'Q';
  host_input_set_config(&d);
  host_input_key('Q', 1);
  { host_input_state s = host_input_poll(); CHECK(s.buttons & 0x10); }
  host_input_key('Q', 0);
  host_input_key('Z', 1);
  { host_input_state s = host_input_poll(); CHECK(s.buttons == 0); }
  host_input_key('Z', 0);

  host_input_shutdown();
}

static void test_input_no_controller(void) {
  /* The layer must initialise and poll without a controller present, and the
   * keyboard must keep working. This is the graceful-fallback requirement. */
  host_config c;
  host_config_defaults(&c);
  c.backend = HOST_SRC_AUTO;
  int rc = host_input_init(&c);
  CHECK(rc == 0);                       /* never fatal */
  host_input_key('Z', 1);
  host_input_state s = host_input_poll();
  CHECK(s.buttons & 0x10);
  host_input_key('Z', 0);
  host_input_shutdown();
}

static void test_config_override_path(void) {
  /* --config must be honoured: the module reads and writes the named file, and the
   * default location is left alone. */
  char custom[MAX_PATH];
  path_in("custom.cfg", custom, sizeof custom);
  host_config_set_path(custom);

  host_config c;
  host_config_defaults(&c);
  c.volume = 33;
  CHECK(host_config_save(&c) == 0);
  CHECK(strcmp(host_config_path(), custom) == 0);

  host_config d;
  int warns = host_config_load(&d);
  CHECK(warns == 0);
  CHECK(d.volume == 33);

  /* Restore the default location for the remaining tests. */
  host_config_set_path(NULL);
  CHECK(strstr(host_config_path(), "recopocket.cfg") != NULL);
}

int main(void) {
  make_temp_dir();
  set_appdata();

  test_config_defaults();
  test_config_roundtrip();
  test_config_malformed();
  test_config_missing_file();
  test_config_sections();
  test_config_override_path();

  test_save_roundtrip();
  test_save_write_preserves_previous();
  test_save_slots();

  test_input_mapping();
  test_input_no_controller();

  printf("host tests: %d checks passed, %d failed\n", passes, fails);
  char cmd[MAX_PATH + 32];
  snprintf(cmd, sizeof cmd, "rmdir /s /q \"%s\"", g_dir);
  system(cmd);
  return fails ? 1 : 0;
}
