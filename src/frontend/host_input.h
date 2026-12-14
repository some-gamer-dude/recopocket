/* RecoPocket host input: keyboard, XInput and DirectInput behind ONE interface.
 *
 * The guest never learns which source produced a button press: every source resolves to
 * the same guest button bitmask, which the player samples at exactly the same point in
 * the scanline loop as before. The guest-side sampling cadence is therefore unchanged.
 *
 * Backend policy (no duplicate input):
 *   - HOST_SRC_AUTO      XInput if any pad is present, else DirectInput, else keyboard.
 *   - HOST_SRC_XINPUT    XInput only.
 *   - HOST_SRC_DIRECTINPUT  DirectInput only.
 *   - HOST_SRC_KEYBOARD  keyboard only.
 * The backends are never combined, so a pad exposed by both interfaces cannot drive the
 * guest twice.
 */
#ifndef RECOPOCKET_HOST_INPUT_H
#define RECOPOCKET_HOST_INPUT_H

#include <stdint.h>
#include "host_config.h"

#define HOST_INPUT_MAX_PADS 4

/* One enumerated input device. */
typedef struct {
  char name[128];        /* display name */
  char guid[64];         /* instance id / guid text, for display and selection */
  int  index;            /* XInput user index, or DirectInput enumeration index */
  int  is_xinput;
  int  connected;        /* currently present */
} host_device;

/* The resolved input state for one poll. */
typedef struct {
  uint8_t buttons;   /* guest button bitmask (BTN_* values) */
  int     power;     /* power button held */
} host_input_state;

/* Initialises the input layer. Safe to call when no controller exists: the layer then
 * reports "no device" and the keyboard remains fully functional.
 * Returns 0 on success, non-zero if a backend failed to initialise (non-fatal). */
int  host_input_init(const host_config *cfg);

/* Releases any input resources. */
void host_input_shutdown(void);

/* Polls all active sources and returns the resolved state. */
host_input_state host_input_poll(void);

/* Applies keyboard key state (called from the window procedure). A key press or release
 * is routed through the configured bindings; the key is not sent to the guest unless it
 * is bound to a guest control. */
void host_input_key(int vk, int down);

/* Clears all held input (focus loss, device disconnect, or entering a modal dialog). */
void host_input_clear(void);

/* Number of devices currently known. */
int  host_input_device_count(void);

/* Device information for display / selection. */
const host_device *host_input_device(int i);

/* Name of the active backend, for display. */
const char *host_input_backend_name(void);

/* Human-readable description of the last input-related problem, or NULL. */
const char *host_input_last_error(void);

/* Re-reads the configuration (after the user changes a mapping). */
void host_input_set_config(const host_config *cfg);

/* The window handle is needed by DirectInput for its cooperative level. */
void host_input_set_window(void *hwnd);

/* Applies a new deadzone (percent) at runtime. */
void host_input_set_deadzone(int percent);

#endif
