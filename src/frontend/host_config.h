/* RecoPocket host configuration: persistent user preferences.
 *
 * Location: %APPDATA%\RecoPocket\recopocket.cfg
 * Format:  simple "key = value" lines, '#' starts a comment. Unknown keys are ignored
 *          with a warning; malformed lines are reported and skipped without aborting.
 *
 * This file holds HOST preferences only. It is deliberately separate from cartridge save
 * data, which lives next to the ROM as <rom path>.sav.
 *
 * Every write goes to a temporary file which is then atomically renamed over the live
 * file, so an interrupted or failed write can never destroy a valid configuration.
 */
#ifndef RECOPOCKET_CONFIG_H
#define RECOPOCKET_CONFIG_H

#include <stdint.h>

/* ---- input backend ---- */
enum {
  HOST_SRC_AUTO = 0,        /* XInput if a pad is present, else DirectInput, else keyboard */
  HOST_SRC_XINPUT,
  HOST_SRC_DIRECTINPUT,
  HOST_SRC_KEYBOARD
};

/* ---- presentation ---- */
enum { SCALE_INTEGER = 0, SCALE_FIT };   /* integer multiples, or aspect-preserving fit */

/* The seven guest buttons this host can map. Order matches the BTN_* bit order. */
enum {
  CFG_UP = 0, CFG_DOWN, CFG_LEFT, CFG_RIGHT, CFG_A, CFG_B, CFG_OPTION, CFG_COUNT
};

/* A binding names an input source and a code within it. The code meaning depends on
 * the source: for the keyboard it is a virtual-key code; for XInput it is an XINPUT
 * button bit index; for DirectInput it is a button offset (or the POV-hat pseudo id). */
typedef struct {
  int  source;      /* HOST_SRC_KEYBOARD / HOST_SRC_XINPUT / HOST_SRC_DIRECTINPUT */
  int  code;        /* source-specific code, or -1 for unbound */
} host_binding;

/* The complete persisted host configuration. */
typedef struct {
  /* presentation */
  int   scale_mode;        /* SCALE_INTEGER | SCALE_FIT */
  int   scale;             /* integer scale factor, 1..16 */
  int   fullscreen;        /* 0/1 - start fullscreen */
  int   win_w, win_h;      /* saved window size, 0 = use default */

  /* audio */
  int   volume;            /* 0..100 */
  int   muted;             /* 0/1 */

  /* input */
  int   backend;           /* HOST_SRC_AUTO | HOST_SRC_XINPUT | HOST_SRC_DIRECTINPUT | HOST_SRC_KEYBOARD */
  int   deadzone;          /* analog deadzone, 0..100 (percent of full deflection) */
  int   device;            /* selected device index, -1 = first available */
  host_binding keys[CFG_COUNT];   /* keyboard bindings, by virtual-key code */
  host_binding pad[CFG_COUNT];    /* controller bindings, by button index */

  /* link (non-sensitive) */
  char  link_host[128];    /* address for --link-connect */
  int   link_port;         /* port for host/join */

  /* link session state is not persisted: a session is per-run. */
} host_config;

/* Fills cfg with the built-in defaults. Always safe to call. */
void host_config_defaults(host_config *cfg);

/* Loads the configuration file. Missing file is not an error (defaults are kept).
 * Returns the number of warnings raised; malformed entries are skipped and the
 * corresponding default is retained. */
int  host_config_load(host_config *cfg);

/* Writes the configuration atomically. Returns 0 on success, non-zero on failure.
 * A failed write leaves any existing configuration intact. */
int  host_config_save(const host_config *cfg);

/* Full path of the configuration file (for display in diagnostics). */
const char *host_config_path(void);

/* Overrides the configuration file path. Passing NULL restores the default location
 * (%APPDATA%\RecoPocket\recopocket.cfg). Must be called before host_config_load or
 * host_config_save. */
void host_config_set_path(const char *path);

/* Number of warnings raised by the last load (for the diagnostics log). */
int  host_config_warnings(void);

/* Warning text for the i-th warning of the last load, or NULL. */
const char *host_config_warning(int i);

#endif
