#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "host_menu.h"
#include "host_input.h"

/* ---- link states, mirrored from link_tcp.h so the menu does not depend on it ---- */
enum { LMENU_IDLE = 0, LMENU_ACTIVE, LMENU_BACKPRESSURED, LMENU_CLOSED, LMENU_FAILED };

static const host_menu_actions *g_actions;

static void add_item(HMENU m, UINT id, const char *text, UINT flags) {
  MENUITEMINFOA mi; memset(&mi, 0, sizeof mi);
  mi.cbSize = sizeof mi;
  mi.fMask = MIIM_STATE | MIIM_ID | MIIM_STRING;
  mi.fState = flags;
  mi.wID = id;
  mi.dwTypeData = (LPSTR)text;
  mi.hbmpChecked = NULL;
  InsertMenuItemA(m, 0, TRUE, &mi);
}

static void add_sep(HMENU m) {
  MENUITEMINFOA mi; memset(&mi, 0, sizeof mi);
  mi.cbSize = sizeof mi;
  mi.fMask = MIIM_FTYPE;
  mi.fType = MFT_SEPARATOR;
  InsertMenuItemA(m, 0, TRUE, &mi);
}

static HMENU sub(HMENU parent, const char *text) {
  HMENU m = CreatePopupMenu();
  MENUITEMINFOA mi; memset(&mi, 0, sizeof mi);
  mi.cbSize = sizeof mi;
  mi.fMask = MIIM_SUBMENU | MIIM_STRING;
  mi.hSubMenu = m;
  mi.dwTypeData = (LPSTR)text;
  InsertMenuItemA(parent, 0, TRUE, &mi);
  return m;
}

static void check(HMENU m, UINT id, int on) {
  MENUITEMINFOA mi; memset(&mi, 0, sizeof mi);
  mi.cbSize = sizeof mi;
  mi.fMask = MIIM_STATE;
  mi.fState = on ? MFS_CHECKED : MFS_UNCHECKED;
  SetMenuItemInfoA(m, id, FALSE, &mi);
}

static void enable(HMENU m, UINT id, int on) {
  MENUITEMINFOA mi; memset(&mi, 0, sizeof mi);
  mi.cbSize = sizeof mi;
  mi.fMask = MIIM_STATE;
  mi.fState = on ? MFS_ENABLED : (MFS_DISABLED | MFS_GRAYED);
  SetMenuItemInfoA(m, id, FALSE, &mi);
}

HMENU host_menu_create(HWND hwnd, const host_menu_actions *actions, const host_config *cfg) {
  g_actions = actions;
  HMENU bar = CreateMenu();
  HMENU m;

  m = sub(bar, "File");
  add_item(m, MENU_FILE_EXIT, "E&xit\tAlt+F4", MFS_ENABLED);
  add_sep(m);

  m = sub(bar, "&Video");
  for (int i = 1; i <= 6; i++) {
    char buf[32]; snprintf(buf, sizeof buf, "%d00%%", i * 100 / 6);
    add_item(m, MENU_VIDEO_SCALE_BASE + i, buf, MFS_ENABLED);
  }
  add_sep(m);
  add_item(m, MENU_VIDEO_FULLSCREEN, "&Fullscreen\tF11", MFS_ENABLED);
  add_item(m, MENU_VIDEO_INTEGER, "&Integer scaling", MFS_ENABLED);
  add_item(m, MENU_VIDEO_ASPECT, "&Aspect-ratio preservation", MFS_ENABLED);

  m = sub(bar, "&Audio");
  for (int i = 0; i <= 10; i++) {
    char buf[32]; snprintf(buf, sizeof buf, "%d0%%", i * 10);
    add_item(m, MENU_AUDIO_VOLUME_BASE + i, buf, MFS_ENABLED);
  }
  add_sep(m);
  add_item(m, MENU_AUDIO_MUTE, "&Mute", MFS_ENABLED);

  m = sub(bar, "&Input");
  add_item(m, MENU_INPUT_BACKEND_BASE + 0, "&Automatic", MFS_ENABLED);
  add_item(m, MENU_INPUT_BACKEND_BASE + 1, "&XInput", MFS_ENABLED);
  add_item(m, MENU_INPUT_BACKEND_BASE + 2, "&DirectInput", MFS_ENABLED);
  add_item(m, MENU_INPUT_BACKEND_BASE + 3, "&Keyboard only", MFS_ENABLED);
  add_sep(m);
  add_item(m, MENU_INPUT_CONFIGURE, "&Configure controls...", MFS_ENABLED);
  add_item(m, MENU_INPUT_RESTORE, "&Restore default mappings", MFS_ENABLED);

  m = sub(bar, "&Link");
  add_item(m, MENU_LINK_HOST, "&Host session...", MFS_ENABLED);
  add_item(m, MENU_LINK_JOIN, "&Join session...", MFS_ENABLED);
  add_item(m, MENU_LINK_DISCONNECT, "&Disconnect", MFS_ENABLED);

  m = sub(bar, "&Help");
  add_item(m, MENU_HELP_CONTROLS, "&Controls", MFS_ENABLED);
  add_item(m, MENU_HELP_VERSION, "&Version and build information", MFS_ENABLED);
  add_item(m, MENU_HELP_ABOUT, "&About RecoPocket", MFS_ENABLED);

  SetMenu(hwnd, bar);
  host_menu_update(hwnd, cfg, LMENU_IDLE, 0);
  return bar;
}

void host_menu_update(HWND hwnd, const host_config *cfg, int link_state, int link_fault) {
  HMENU bar = GetMenu(hwnd);
  if (!bar) return;
  HMENU m;

  /* Video */
  m = GetSubMenu(bar, 1);
  for (int i = 1; i <= 6; i++) {
    int on = (cfg->scale_mode == SCALE_INTEGER && cfg->scale == i);
    check(m, MENU_VIDEO_SCALE_BASE + i, on);
  }
  check(m, MENU_VIDEO_INTEGER, cfg->scale_mode == SCALE_INTEGER);
  check(m, MENU_VIDEO_ASPECT, cfg->scale_mode == SCALE_FIT);

  /* Audio */
  m = GetSubMenu(bar, 2);
  for (int i = 0; i <= 10; i++) {
    int v = i * 10;
    int on = (cfg->volume >= v && (i == 10 || cfg->volume < v + 10));
    check(m, MENU_AUDIO_VOLUME_BASE + i, on && !cfg->muted);
  }
  check(m, MENU_AUDIO_MUTE, cfg->muted);

  /* Input */
  m = GetSubMenu(bar, 3);
  check(m, MENU_INPUT_BACKEND_BASE + 0, cfg->backend == HOST_SRC_AUTO);
  check(m, MENU_INPUT_BACKEND_BASE + 1, cfg->backend == HOST_SRC_XINPUT);
  check(m, MENU_INPUT_BACKEND_BASE + 2, cfg->backend == HOST_SRC_DIRECTINPUT);
  check(m, MENU_INPUT_BACKEND_BASE + 3, cfg->backend == HOST_SRC_KEYBOARD);

  /* Link */
  m = GetSubMenu(bar, 4);
  int connected = (link_state == LMENU_ACTIVE || link_state == LMENU_BACKPRESSURED);
  enable(m, MENU_LINK_DISCONNECT, connected);
  enable(m, MENU_LINK_HOST, !connected);
  enable(m, MENU_LINK_JOIN, !connected);
}

void host_menu_title(const host_config *cfg, int link_state, char *out, size_t n) {
  const char *s = "idle";
  switch (link_state) {
    case LMENU_ACTIVE:       s = "connected"; break;
    case LMENU_BACKPRESSURED:s = "connected (backpressured)"; break;
    case LMENU_CLOSED:       s = "closed"; break;
    case LMENU_FAILED:       s = "failed"; break;
    default: break;
  }
  snprintf(out, n, "RecoPocket - %s - Link: %s", cfg->muted ? "muted" : "sound on", s);
}

int host_menu_command(HWND hwnd, int id, const host_menu_actions *actions, host_config *cfg) {
  const host_menu_actions *a = actions ? actions : g_actions;
  if (!a) return 0;

  if (id >= MENU_VIDEO_SCALE_BASE && id < MENU_VIDEO_SCALE_BASE + 16) {
    int scale = id - MENU_VIDEO_SCALE_BASE;
    cfg->scale = scale; cfg->scale_mode = SCALE_INTEGER;
    if (a->set_scale) a->set_scale(a->user, scale);
    return 1;
  }
  if (id >= MENU_AUDIO_VOLUME_BASE && id < MENU_AUDIO_VOLUME_BASE + 16) {
    int vol = (id - MENU_AUDIO_VOLUME_BASE) * 10;
    cfg->volume = vol;
    if (a->set_volume) a->set_volume(a->user, vol);
    return 1;
  }
  if (id >= MENU_INPUT_BACKEND_BASE && id < MENU_INPUT_BACKEND_BASE + 16) {
    int b = id - MENU_INPUT_BACKEND_BASE;
    cfg->backend = b;
    if (a->set_backend) a->set_backend(a->user, b);
    return 1;
  }
  if (id >= MENU_INPUT_DEVICE_BASE && id < MENU_INPUT_DEVICE_BASE + 32) {
    int d = id - MENU_INPUT_DEVICE_BASE;
    cfg->device = d;
    if (a->set_device) a->set_device(a->user, d);
    return 1;
  }

  switch (id) {
    case MENU_FILE_EXIT:        if (a->exit) a->exit(a->user); return 1;
    case MENU_VIDEO_FULLSCREEN: if (a->toggle_fullscreen) a->toggle_fullscreen(a->user); return 1;
    case MENU_VIDEO_INTEGER:    cfg->scale_mode = SCALE_INTEGER;
                                if (a->set_scale_mode) a->set_scale_mode(a->user, SCALE_INTEGER); return 1;
    case MENU_VIDEO_ASPECT:     cfg->scale_mode = SCALE_FIT;
                                if (a->set_scale_mode) a->set_scale_mode(a->user, SCALE_FIT); return 1;
    case MENU_AUDIO_MUTE:       cfg->muted = !cfg->muted;
                                if (a->toggle_mute) a->toggle_mute(a->user); return 1;
    case MENU_INPUT_CONFIGURE:  if (a->configure_controls) a->configure_controls(a->user); return 1;
    case MENU_INPUT_RESTORE:    if (a->restore_default_input) a->restore_default_input(a->user); return 1;
    case MENU_LINK_HOST:        if (a->link_host) a->link_host(a->user); return 1;
    case MENU_LINK_JOIN:        if (a->link_join) a->link_join(a->user); return 1;
    case MENU_LINK_DISCONNECT:  if (a->link_disconnect) a->link_disconnect(a->user); return 1;
    case MENU_HELP_CONTROLS:    if (a->show_help) a->show_help(a->user, 0); return 1;
    case MENU_HELP_VERSION:     if (a->show_help) a->show_help(a->user, 1); return 1;
    case MENU_HELP_ABOUT:       if (a->show_help) a->show_help(a->user, 2); return 1;
    default: return 0;
  }
}
