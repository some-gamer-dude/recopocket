/* RecoPocket native player menu: a compact Win32 menu bar.
 *
 * The menu is the single host-side control surface. It owns no guest state; every
 * action is delegated back to the player through the callback table below.
 *
 * Menu structure (adapted to the existing per-cartridge player; there is deliberately
 * no ROM browser or launcher):
 *
 *   File     Exit
 *   Video    Window scale >  Fullscreen   Integer scaling   Aspect-ratio preservation
 *   Audio    Volume >  Mute
 *   Input    Controller backend >  Select device >  Configure controls...  Restore defaults
 *   Link     Host session...  Join session...  Disconnect   (status shown in the title)
 *   Help     Controls   Version   About
 */
#ifndef RECOPOCKET_HOST_MENU_H
#define RECOPOCKET_HOST_MENU_H

#include <windows.h>
#include "host_config.h"

/* Menu command identifiers. */
enum {
  MENU_FILE_EXIT = 1000,
  MENU_VIDEO_SCALE_BASE = 1100,     /* 1x .. 6x */
  MENU_VIDEO_FULLSCREEN = 1120,
  MENU_VIDEO_INTEGER = 1121,
  MENU_VIDEO_ASPECT = 1122,
  MENU_AUDIO_VOLUME_BASE = 1200,    /* 0% .. 100% in steps of 10 */
  MENU_AUDIO_MUTE = 1300,
  MENU_INPUT_BACKEND_BASE = 1400,   /* auto / xinput / directinput / keyboard */
  MENU_INPUT_DEVICE_BASE = 1420,
  MENU_INPUT_CONFIGURE = 1460,
  MENU_INPUT_RESTORE = 1461,
  MENU_LINK_HOST = 1500,
  MENU_LINK_JOIN = 1501,
  MENU_LINK_DISCONNECT = 1502,
  MENU_HELP_CONTROLS = 1600,
  MENU_HELP_VERSION = 1601,
  MENU_HELP_ABOUT = 1602
};

/* What the menu needs the player to do. */
typedef struct {
  void *user;
  void (*exit)(void *user);
  void (*set_scale)(void *user, int scale);
  void (*set_scale_mode)(void *user, int mode);       /* SCALE_INTEGER | SCALE_FIT */
  void (*toggle_fullscreen)(void *user);
  void (*set_volume)(void *user, int percent);
  void (*toggle_mute)(void *user);
  void (*set_backend)(void *user, int backend);
  void (*set_device)(void *user, int device);
  void (*configure_controls)(void *user);
  void (*restore_default_input)(void *user);
  void (*link_host)(void *user);
  void (*link_join)(void *user);
  void (*link_disconnect)(void *user);
  void (*show_help)(void *user, int topic);            /* 0 controls, 1 version, 2 about */
} host_menu_actions;

/* Builds the menu bar and attaches it to the window. Returns the menu handle. */
HMENU host_menu_create(HWND hwnd, const host_menu_actions *actions, const host_config *cfg);

/* Refreshes the check marks and the enabled state from the current configuration and
 * the current link state. */
void host_menu_update(HWND hwnd, const host_config *cfg, int link_state, int link_fault);

/* Handles a WM_COMMAND from the menu. Returns 1 if the command was consumed. */
int  host_menu_command(HWND hwnd, int id, const host_menu_actions *actions, host_config *cfg);

/* The window title including the current link status, for the title bar. */
void host_menu_title(const host_config *cfg, int link_state, char *out, size_t n);

#endif
