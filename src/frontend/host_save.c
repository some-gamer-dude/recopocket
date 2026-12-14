#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_save.h"

/* NT_SUCCESS is not declared by this SDK's headers. NTSTATUS reports failure as a
 * positive value; success is 0. */
#ifndef NT_SUCCESS
#define NT_SUCCESS(st) (((NTSTATUS)(st)) >= 0)
#endif

static char g_err[512];
static char g_quarantine[MAX_PATH];

const char *save_last_error(void) { return g_err[0] ? g_err : NULL; }
const char *save_last_quarantine(void) { return g_quarantine[0] ? g_quarantine : NULL; }

static void set_err(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  vsnprintf(g_err, sizeof g_err, fmt, ap);
  va_end(ap);
}

/* ------------------------------------------------------------------ *
 * SHA-256 via the Windows CNG API (bcrypt.dll, present on every
 * supported Windows). No third-party dependency is introduced.
 * ------------------------------------------------------------------ */
static int sha256(const uint8_t *data, size_t n, uint8_t out[32]) {
  BCRYPT_ALG_HANDLE alg = NULL;
  BCRYPT_HASH_HANDLE h = NULL;
  PUCHAR obj = NULL;                 /* the hash object must stay alive while hashing */
  NTSTATUS st;
  int rc = 0;
  /* NTSTATUS reports failure as a POSITIVE value; success is 0. */
  st = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
  if (!NT_SUCCESS(st)) return 0;
  DWORD obj_size = 0, result_size = 0;
  st = BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&obj_size, sizeof obj_size, &result_size, 0);
  if (!NT_SUCCESS(st)) goto done;
  obj = (PUCHAR)malloc(obj_size);
  if (!obj) goto done;
  st = BCryptCreateHash(alg, &h, obj, obj_size, NULL, 0, 0);
  if (!NT_SUCCESS(st)) goto done;
  if (n) { st = BCryptHashData(h, (PUCHAR)data, (ULONG)n, 0); if (!NT_SUCCESS(st)) goto done; }
  st = BCryptFinishHash(h, out, 32, 0);
  if (!NT_SUCCESS(st)) goto done;
  rc = 1;
done:
  if (h) BCryptDestroyHash(h);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  free(obj);
  return rc;
}

/* ------------------------------------------------------------------ *
 * Paths
 * ------------------------------------------------------------------ */
void save_path_for(const char *rom_path, char *out, size_t out_n) {
  snprintf(out, out_n, "%s.sav", rom_path);
}

/* The path of a specific slot. Slot 0 is the plain <rom>.sav; slot 1 is <rom>.sav.2,
 * slot 2 is <rom>.sav.3, and so on. */
static void slot_path(const char *rom_path, int slot, char *out, size_t out_n) {
  if (slot <= 0) { save_path_for(rom_path, out, out_n); return; }
  snprintf(out, out_n, "%s.sav.%d", rom_path, slot + 1);
}

/* The slot this process owns. It is chosen once at start-up by save_select_slot and
 * is used by every subsequent load and write, so two players on the same cartridge
 * never write to the same file. */
static int g_slot;

void save_set_slot(int slot) { g_slot = slot < 0 ? 0 : slot; }
int  save_get_slot(void) { return g_slot; }

/* The save file this process actually uses. */
void save_active_path(const char *rom_path, char *out, size_t out_n) {
  slot_path(rom_path, g_slot, out, out_n);
}

/* ------------------------------------------------------------------ *
 * Header helpers
 * ------------------------------------------------------------------ */
static uint32_t rd32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void wr32(uint8_t *p, uint32_t v) {
  p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

/* Reads the header of an open save file and checks it against the cartridge.
 * The file position is rewound first, so the caller may have already peeked at the
 * magic bytes. Returns 0 when the header is valid for this cartridge. */
static int header_ok(FILE *f, const uint8_t *rom, size_t rom_n) {
  uint8_t h[SAVE_HEADER_SIZE];
  rewind(f);
  if (fread(h, 1, sizeof h, f) != sizeof h) return 1;
  if (memcmp(h, SAVE_MAGIC, 4) != 0) return 2;
  if (rd32(h + 4) != SAVE_VERSION) return 3;
  if ((size_t)rd32(h + 8) != rom_n) return 4;
  uint8_t want[32];
  if (!sha256(rom, rom_n, want)) return 5;
  if (memcmp(h + 12, want, 32) != 0) return 6;
  return 0;
}

/* The pre-header save format was a bare copy of the cartridge image, with no
 * identification at all. Such a file is still valid and must keep working: it is
 * accepted when its length matches the cartridge, and it is rewritten in the
 * identified format the next time the player saves.
 *
 * Returns 1 when the file is a legacy (headerless) save for this cartridge. */
static int legacy_save_ok(const char *path, size_t rom_n) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
  long n = ftell(f);
  fclose(f);
  return n == (long)rom_n;
}

/* ------------------------------------------------------------------ *
 * Load
 * ------------------------------------------------------------------ */
save_load_result save_load(const char *rom_path, const uint8_t *rom, size_t rom_n,
                           uint8_t **out, size_t *out_n) {
  g_err[0] = 0;
  g_quarantine[0] = 0;
  *out = NULL; *out_n = 0;

  char path[MAX_PATH];
  save_active_path(rom_path, path, sizeof path);
  FILE *f = fopen(path, "rb");
  if (!f) return SAVE_LOAD_NONE;                 /* no save is not an error */

  /* Distinguish the identified format from the legacy headerless format before
   * deciding anything: a legacy save is valid and must be loaded, not quarantined. */
  uint8_t magic[4];
  size_t got_magic = fread(magic, 1, 4, f);
  int identified = (got_magic == 4 && memcmp(magic, SAVE_MAGIC, 4) == 0);

  if (!identified) {
    /* Legacy format: the whole file is the cartridge image. */
    rewind(f);
    if (legacy_save_ok(path, rom_n)) {
      uint8_t *buf = (uint8_t *)malloc(rom_n);
      if (!buf) { fclose(f); set_err("out of memory reading %s", path); return SAVE_LOAD_ERROR; }
      size_t got = fread(buf, 1, rom_n, f);
      fclose(f);
      if (got != rom_n) {
        free(buf);
        set_err("save file %s was truncated (%zu of %zu bytes) and was not loaded; it was left untouched", path, got, rom_n);
        return SAVE_LOAD_ERROR;
      }
      *out = buf; *out_n = rom_n;
      return SAVE_LOAD_OK;
    }
    fclose(f);
    /* Neither an identified save nor a valid legacy save.
     *
     * The file is deliberately LEFT IN PLACE. Renaming or deleting the user's save
     * behind their back is surprising and can look like data loss; the file is
     * reported instead, and the player will overwrite it only when the guest actually
     * changes the cartridge flash and a new save is written. */
    set_err("save file %s was not a recognised save (wrong size or format) and was not loaded; it was left untouched", path);
    return SAVE_LOAD_ERROR;
  }

  int hv = header_ok(f, rom, rom_n);
  if (hv != 0) {
    fclose(f);
    if (hv == 6 || hv == 4) {
      set_err("save file %s belongs to a different cartridge (size or hash mismatch); it was left untouched and not loaded", path);
      return SAVE_LOAD_MISMATCH;
    }
    set_err("save file %s could not be validated and was not loaded; it was left untouched", path);
    return SAVE_LOAD_ERROR;
  }

  uint8_t *buf = (uint8_t *)malloc(rom_n);
  if (!buf) { fclose(f); set_err("out of memory reading %s", path); return SAVE_LOAD_ERROR; }
  size_t got = fread(buf, 1, rom_n, f);
  fclose(f);
  if (got != rom_n) {
    free(buf);
    set_err("save file %s was truncated (%zu of %zu bytes) and was not loaded; it was left untouched", path, got, rom_n);
    return SAVE_LOAD_ERROR;
  }
  *out = buf; *out_n = rom_n;
  return SAVE_LOAD_OK;
}


/* ------------------------------------------------------------------ *
 * Write
 * ------------------------------------------------------------------ */
int save_write(const char *rom_path, const uint8_t *img, size_t img_n,
               const uint8_t *orig, size_t orig_n) {
  g_err[0] = 0;
  if (img_n != orig_n) { set_err("save refused: image size %zu does not match the cartridge size %zu", img_n, orig_n); return 1; }
  uint8_t digest[32];
  if (!sha256(orig, orig_n, digest)) { set_err("save refused: could not hash the cartridge image"); return 1; }

  char path[MAX_PATH];
  save_active_path(rom_path, path, sizeof path);
  char tmp[MAX_PATH];
  snprintf(tmp, sizeof tmp, "%s.tmp", path);

  FILE *f = fopen(tmp, "wb");
  if (!f) { set_err("could not open %s for writing (the existing save was left intact)", tmp); return 2; }

  uint8_t h[SAVE_HEADER_SIZE];
  memset(h, 0, sizeof h);
  memcpy(h, SAVE_MAGIC, 4);
  wr32(h + 4, SAVE_VERSION);
  wr32(h + 8, (uint32_t)img_n);
  memcpy(h + 12, digest, 32);

  int ok = 1;
  if (fwrite(h, 1, sizeof h, f) != sizeof h) ok = 0;
  if (ok && img_n && fwrite(img, 1, img_n, f) != img_n) ok = 0;
  int bad = ferror(f);
  if (fclose(f) != 0 || bad || !ok) {
    remove(tmp);
    set_err("writing the save to %s failed; the previous save was left intact", path);
    return 3;
  }
  /* Replace atomically. The live save is only replaced once the new file is complete. */
  if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    remove(tmp);
    set_err("could not replace %s with the new save (error %lu); the previous save was left intact", path, (unsigned long)GetLastError());
    return 4;
  }
  return 0;
}

/* ------------------------------------------------------------------ *
 * Slot selection
 * ------------------------------------------------------------------ */
static int slot_matches(const char *path, const uint8_t *rom, size_t rom_n) {
  FILE *f = fopen(path, "rb");
  if (!f) return 0;
  int ok = (header_ok(f, rom, rom_n) == 0);
  fclose(f);
  return ok;
}

int save_select_slot(const char *rom_path, const uint8_t *rom, size_t rom_n, int requested_slot) {
  char path[MAX_PATH];
  if (requested_slot < 0) requested_slot = 0;
  /* An explicitly requested slot is honoured when it is free or already holds a save
   * for this cartridge. A slot owned by a different cartridge is refused. */
  if (requested_slot > 0) {
    slot_path(rom_path, requested_slot, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (f) {
      fclose(f);
      if (slot_matches(path, rom, rom_n)) return requested_slot;
      set_err("save slot %d is already in use by another cartridge; using the default slot instead", requested_slot + 1);
      return 0;
    }
    return requested_slot;                     /* free */
  }
  /* Automatic: reuse the default slot if it holds a save for this cartridge, else use
   * the default slot if it is free, else the first free numbered slot. */
  save_path_for(rom_path, path, sizeof path);
  if (slot_matches(path, rom, rom_n)) return 0;
  FILE *f = fopen(path, "rb");
  if (!f) return 0;                           /* the default slot is free */
  fclose(f);
  for (int s = 1; s < 64; s++) {
    slot_path(rom_path, s, path, sizeof path);
    f = fopen(path, "rb");
    if (!f) return s;                          /* free slot */
    fclose(f);
    if (slot_matches(path, rom, rom_n)) return s;   /* existing save for this cartridge */
  }
  return 0;
}
