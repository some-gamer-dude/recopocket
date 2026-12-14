/* RecoPocket host save persistence: cartridge save files.
 *
 * Location: <rom path>.sav  (next to the cartridge image)
 * Layout:   a small header followed by the raw cartridge image.
 *
 *   offset 0  : magic "RPVS"          (4 bytes)
 *   offset 4  : format version        (u32, currently 1)
 *   offset 8  : cartridge image size   (u32)
 *   offset 12 : SHA-256 of the original cartridge image (32 bytes)
 *   offset 44 : payload
 *
 * The header binds the save to the cartridge it was made from. A save whose size or
 * hash does not match the cartridge being loaded is refused and the file is left on
 * disk untouched, so a good save is never silently destroyed by a bad load.
 *
 * Writes go to a temporary file and are then renamed over the live save, so an
 * interrupted or failed write leaves the previous valid save intact.
 *
 * This module is host-side only. It does not change guest flash-memory semantics.
 */
#ifndef RECOPOCKET_HOST_SAVE_H
#define RECOPOCKET_HOST_SAVE_H

#include <stdint.h>
#include <stddef.h>

#define SAVE_MAGIC "RPVS"
#define SAVE_VERSION 1u
#define SAVE_HEADER_SIZE 44u

/* The result of a load attempt. */
typedef enum {
  SAVE_LOAD_OK = 0,          /* the save was applied */
  SAVE_LOAD_NONE,            /* no save file exists (not an error) */
  SAVE_LOAD_MISMATCH,        /* the save belongs to a different cartridge; kept as-is */
  SAVE_LOAD_ERROR            /* the file could not be read or is not a valid save */
} save_load_result;

/* Loads the save for a cartridge.
 *
 *   rom_path   the cartridge image path
 *   rom        the cartridge image bytes as loaded (before the save was applied)
 *   rom_n      their length
 *   out        receives the saved image (caller frees with save_free)
 *   out_n      receives its length
 *
 * The cartridge image itself is never modified.
 */
save_load_result save_load(const char *rom_path, const uint8_t *rom, size_t rom_n,
                           uint8_t **out, size_t *out_n);

/* Writes the save for a cartridge. Returns 0 on success.
 *
 *   rom_path   the cartridge image path
 *   img        the current cartridge image (with flash writes applied)
 *   img_n      its length
 *   orig       the original cartridge image, used for the header hash
 *   orig_n     its length
 */
int save_write(const char *rom_path, const uint8_t *img, size_t img_n,
               const uint8_t *orig, size_t orig_n);

/* The path of the save file that would be used for a cartridge. */
void save_path_for(const char *rom_path, char *out, size_t out_n);

/* Selects the save slot this process owns. Every subsequent load and write uses it.
 * Slot 0 is <rom>.sav, slot 1 is <rom>.sav.2, and so on. */
void save_set_slot(int slot);
int  save_get_slot(void);

/* The path of the save file this process actually uses. */
void save_active_path(const char *rom_path, char *out, size_t out_n);

/* Human-readable description of the last problem, or NULL. */
const char *save_last_error(void);

/* The path of the file that was quarantined by the last save_load call, or NULL. */
const char *save_last_quarantine(void);

/* Selects the save slot for this player instance.
 *
 * Slot 0 is the plain <rom>.sav. Slots 1..N are <rom>.sav.2, <rom>.sav.3 ...
 * A slot that already holds a save for this cartridge is reused; otherwise the next
 * free slot is chosen. This is what stops two players on the same cartridge (for
 * example a linked pair) from overwriting one another's persistent state.
 *
 * Returns the chosen slot number (0 = default slot).
 */
int save_select_slot(const char *rom_path, const uint8_t *rom, size_t rom_n, int requested_slot);

#endif
