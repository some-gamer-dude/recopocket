#define WIN32_LEAN_AND_MEAN
#define DIRECTINPUT_VERSION 0x0800
#define INITGUID
#define CINTERFACE          /* expose the DirectInput COM interfaces in C mode */
#include <windows.h>
#include <xinput.h>
#include <dinput.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "host_input.h"
#include "ngpc.h"          /* BTN_* bit values only; no guest behaviour is touched here */

/* The window handle is needed by DirectInput for its cooperative level. It is set by
 * the player through host_input_set_window(). */
static HWND g_hwnd;

/* ---- shared state ---- */
static host_config g_cfg;
static host_device g_dev[HOST_INPUT_MAX_PADS];
static int         g_ndev;
static int         g_keyheld[512];
static char        g_err[256];
static int         g_xinput_ok;      /* an XInput pad was seen */
static int         g_di_ok;          /* a DirectInput device was seen */
static int         g_di_enumerated;

/* DirectInput device state. */
static IDirectInput8        *g_di;
static IDirectInputDevice8  *g_didev;
static int                   g_di_axis_x, g_di_axis_y;
static int                   g_di_button_count;
static GUID                  g_di_guid;
static char                  g_di_guid_text[64];
static char                  g_di_name[128];

/* ---- error reporting ---- */
static void set_err(const char *fmt, ...) {
  va_list ap; va_start(ap, fmt);
  vsnprintf(g_err, sizeof g_err, fmt, ap);
  va_end(ap);
}
const char *host_input_last_error(void) { return g_err[0] ? g_err : NULL; }

/* ---- guest bit for a control index ---- */
static const uint8_t CFG_TO_BTN[CFG_COUNT] = {
  BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT, BTN_A, BTN_B, BTN_OPTION
};

/* ------------------------------------------------------------------ *
 * DirectInput
 * ------------------------------------------------------------------ */
static BOOL CALLBACK di_enum_cb(LPCDIDEVICEINSTANCEA inst, LPVOID ctx) {
  (void)ctx;
  if (g_di_enumerated) return DIENUM_STOP;           /* one device is enough */
  if (inst->dwDevType != DI8DEVTYPE_DEVICECTRL && inst->dwDevType != DI8DEVTYPE_JOYSTICK)
    return DIENUM_CONTINUE;
  g_di_guid = inst->guidInstance;
  g_di_enumerated = 1;
  /* A stable textual id derived from the instance and product names. */
  const char *inst_name = inst->tszInstanceName;
  snprintf(g_di_guid_text, sizeof g_di_guid_text, "dinput:%.48s", inst_name && inst_name[0] ? inst_name : "device");
  const char *nm = inst->tszProductName;
  snprintf(g_di_name, sizeof g_di_name, "%s", nm && nm[0] ? nm : "DirectInput controller");
  return DIENUM_STOP;
}

/* Acquires (or reacquires) the DirectInput device. Returns 1 on success.
 *
 * This toolchain's dinput.h exposes the COM interfaces only through the
 * IDirectInput*_xxx() macros when CINTERFACE is defined, so the calls go through
 * those rather than through C++-style member syntax. */
static int di_acquire(void) {
  if (!g_di || !g_hwnd) return 0;
  if (!g_didev) {
    if (FAILED(IDirectInput8_CreateDevice(g_di, &g_di_guid, &g_didev, NULL))) { g_didev = NULL; return 0; }
    if (FAILED(IDirectInputDevice8_SetDataFormat(g_didev, &c_dfDIJoystick2))) {
      IDirectInputDevice8_Release(g_didev); g_didev = NULL; return 0;
    }
    if (FAILED(IDirectInputDevice8_SetCooperativeLevel(g_didev, g_hwnd, DISCL_BACKGROUND | DISCL_EXCLUSIVE))) {
      /* Fall back to non-exclusive, which most modern pads accept. */
      if (FAILED(IDirectInputDevice8_SetCooperativeLevel(g_didev, g_hwnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE))) {
        IDirectInputDevice8_Release(g_didev); g_didev = NULL; return 0;
      }
    }
    g_di_axis_x = 0; g_di_axis_y = 1;
    /* Normalise each axis to -1000..1000 so the deadzone arithmetic is uniform.
     * This SDK's DIPROPHEADER has no dwOffset member: the axis is selected with
     * dwHow = DIPH_BYOFFSET and the offset carried in the header's dwObj field. */
    DIPROPRANGE r; memset(&r, 0, sizeof r);
    r.diph.dwSize = sizeof r;
    r.diph.dwHeaderSize = sizeof(DIPROPHEADER);
    r.diph.dwHow = DIPH_BYOFFSET;
    r.lMin = -1000; r.lMax = 1000;
    for (int a = 0; a < 8; a++) {
      r.diph.dwObj = a * sizeof(DIPROPRANGE);
      IDirectInputDevice8_SetProperty(g_didev, DIPROP_RANGE, (LPCDIPROPHEADER)&r);
    }
    DIDEVCAPS caps; memset(&caps, 0, sizeof caps); caps.dwSize = sizeof caps;
    if (SUCCEEDED(IDirectInputDevice8_GetCapabilities(g_didev, &caps))) g_di_button_count = (int)caps.dwButtons;
  }
  if (FAILED(IDirectInputDevice8_Acquire(g_didev))) {
    if (FAILED(IDirectInputDevice8_Acquire(g_didev))) { set_err("DirectInput device is not responding (busy or disconnected)"); return 0; }
  }
  return 1;
}

static void di_release(void) {
  if (g_didev) { IDirectInputDevice8_Unacquire(g_didev); IDirectInputDevice8_Release(g_didev); g_didev = NULL; }
}


/* ------------------------------------------------------------------ *
 * Device enumeration
 * ------------------------------------------------------------------ */
static void refresh_devices(void) {
  g_ndev = 0;
  int want_x = (g_cfg.backend == HOST_SRC_AUTO || g_cfg.backend == HOST_SRC_XINPUT);
  int want_di = (g_cfg.backend == HOST_SRC_AUTO || g_cfg.backend == HOST_SRC_DIRECTINPUT);

  if (want_x) {
    for (int i = 0; i < HOST_INPUT_MAX_PADS; i++) {
      XINPUT_CAPABILITIES caps; memset(&caps, 0, sizeof caps);
      if (XInputGetCapabilities(i, 1 /* XINPUT_GAMEPAD */, &caps) != ERROR_SUCCESS) continue;
      if (g_ndev >= HOST_INPUT_MAX_PADS) break;
      host_device *d = &g_dev[g_ndev++];
      memset(d, 0, sizeof *d);
      d->is_xinput = 1;
      d->index = i;
      d->connected = 1;
      snprintf(d->name, sizeof d->name, "XInput Controller %d", i + 1);
      snprintf(d->guid, sizeof d->guid, "xinput:%d", i);
      g_xinput_ok = 1;
    }
  }
  if (want_di && g_di) {
    g_di_enumerated = 0;
    IDirectInput8_EnumDevices(g_di, DI8DEVCLASS_GAMECTRL, di_enum_cb, NULL, DIEDFL_ATTACHEDONLY);
    if (g_di_enumerated && g_ndev < HOST_INPUT_MAX_PADS) {
      host_device *d = &g_dev[g_ndev++];
      memset(d, 0, sizeof *d);
      d->is_xinput = 0;
      d->index = 0;
      d->connected = 1;
      snprintf(d->name, sizeof d->name, "%s", g_di_name);
      snprintf(d->guid, sizeof d->guid, "%s", g_di_guid_text);
      g_di_ok = 1;
    }
  }
}

const char *host_input_backend_name(void) {
  switch (g_cfg.backend) {
    case HOST_SRC_XINPUT:      return "XInput";
    case HOST_SRC_DIRECTINPUT: return "DirectInput";
    case HOST_SRC_KEYBOARD:    return "Keyboard";
    default: break;
  }
  if (g_xinput_ok) return "XInput";
  if (g_di_ok) return "DirectInput";
  return "Keyboard";
}

int host_input_device_count(void) { return g_ndev; }
const host_device *host_input_device(int i) { return (i >= 0 && i < g_ndev) ? &g_dev[i] : NULL; }

void host_input_set_config(const host_config *cfg) {
  g_cfg = *cfg;
  host_input_clear();
  refresh_devices();
}

void host_input_set_deadzone(int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  g_cfg.deadzone = percent;
}

void host_input_clear(void) { memset(g_keyheld, 0, sizeof g_keyheld); }

/* ------------------------------------------------------------------ *
 * Keyboard
 * ------------------------------------------------------------------ */
void host_input_key(int vk, int down) {
  if (vk < 0 || vk >= 512) return;
  g_keyheld[vk] = down ? 1 : 0;
}

/* ------------------------------------------------------------------ *
 * Poll: resolve every active source into ONE guest button mask.
 * ------------------------------------------------------------------ */
host_input_state host_input_poll(void) {
  host_input_state st;
  st.buttons = 0;
  st.power = 0;

  /* --- keyboard --- */
  if (g_cfg.backend != HOST_SRC_XINPUT && g_cfg.backend != HOST_SRC_DIRECTINPUT) {
    for (int i = 0; i < CFG_COUNT; i++) {
      const host_binding *b = &g_cfg.keys[i];
      if (b->source != HOST_SRC_KEYBOARD || b->code < 0 || b->code >= 512) continue;
      if (g_keyheld[b->code]) st.buttons |= CFG_TO_BTN[i];
    }
  }

  /* --- XInput --- */
  if (g_cfg.backend == HOST_SRC_AUTO || g_cfg.backend == HOST_SRC_XINPUT) {
    for (int i = 0; i < HOST_INPUT_MAX_PADS; i++) {
      XINPUT_STATE xs; memset(&xs, 0, sizeof xs);
      DWORD r = XInputGetState(i, &xs);
      if (r == ERROR_DEVICE_NOT_CONNECTED) continue;      /* unplugged is not an error */
      if (r != ERROR_SUCCESS) { set_err("XInput device %d could not be read", i); continue; }
      if (g_cfg.device >= 0 && !g_xinput_ok) continue;
      if (g_cfg.device >= 0 && g_dev[0].is_xinput && i != g_cfg.device) continue;

      WORD btn = xs.Gamepad.wButtons;
      /* Digital d-pad (XInput bits 0-3) plus the analog stick with a deadzone. */
      int up = (btn & XINPUT_GAMEPAD_DPAD_UP) != 0;
      int down = (btn & XINPUT_GAMEPAD_DPAD_DOWN) != 0;
      int left = (btn & XINPUT_GAMEPAD_DPAD_LEFT) != 0;
      int right = (btn & XINPUT_GAMEPAD_DPAD_RIGHT) != 0;

      int dz = g_cfg.deadzone * 32767 / 100;
      int lx = xs.Gamepad.sThumbLX, ly = xs.Gamepad.sThumbLY;
      if (lx >  dz) right = 1;
      if (lx < -dz) left  = 1;
      if (ly >  dz) down  = 1;      /* stick down is +Y in XInput */
      if (ly < -dz) up    = 1;

      /* Bindings are by XInput button index (bit position). */
      for (int c = 0; c < CFG_COUNT; c++) {
        const host_binding *b = &g_cfg.pad[c];
        if (b->source != HOST_SRC_XINPUT || b->code < 0 || b->code > 15) continue;
        if (btn & (1u << b->code)) st.buttons |= CFG_TO_BTN[c];
      }
      /* The d-pad and stick directions are applied through the binding indices, so a
       * remap of "up" to another button moves the direction with it. */
      for (int c = 0; c < CFG_COUNT; c++) {
        const host_binding *b = &g_cfg.pad[c];
        if (b->source != HOST_SRC_XINPUT) continue;
        int active = 0;
        if (b->code == 0) active = up;
        else if (b->code == 1) active = down;
        else if (b->code == 2) active = left;
        else if (b->code == 3) active = right;
        if (active) st.buttons |= CFG_TO_BTN[c];
      }
    }
  }

  /* --- DirectInput --- */
  if ((g_cfg.backend == HOST_SRC_AUTO || g_cfg.backend == HOST_SRC_DIRECTINPUT) && g_di) {
    if (di_acquire()) {
      DIJOYSTATE2 js; memset(&js, 0, sizeof js);
      if (SUCCEEDED(IDirectInputDevice8_GetDeviceState(g_didev, sizeof js, &js))) {
        int dz = g_cfg.deadzone * 1000 / 100;
        int left = 0, right = 0, up = 0, down = 0;
        if (js.lX >  dz) right = 1;
        if (js.lX < -dz) left  = 1;
        if (js.lY < -dz) up    = 1;
        if (js.lY >  dz) down  = 1;
        /* POV hat: DIJOYSTATE2 carries it in rgdwPOV[]. 0 = centred, 1..8 around the
         * circle, 0xFFFF = centred. */
        DWORD pov = js.rgdwPOV[0];
        if (pov != 0xFFFF && pov <= 8) {
          switch (pov) {
            case 1: up = 1; break;
            case 2: right = 1; break;
            case 3: up = 1; right = 1; break;
            case 4: down = 1; break;
            case 5: down = 1; right = 1; break;
            case 6: left = 1; down = 1; break;
            case 7: left = 1; up = 1; break;
            case 8: left = 1; break;
          }
        }
        /* Bindings are by DirectInput button offset (0-based). */
        for (int c = 0; c < CFG_COUNT; c++) {
          const host_binding *b = &g_cfg.pad[c];
          if (b->source != HOST_SRC_DIRECTINPUT || b->code < 0 || b->code > 127) continue;
          if (js.rgbButtons[b->code] & 0x80) st.buttons |= CFG_TO_BTN[c];
        }
        /* Directions use the first four button offsets by default; a remap of a
         * direction to a different offset is honoured here as well. */
        for (int c = 0; c < CFG_COUNT; c++) {
          const host_binding *b = &g_cfg.pad[c];
          if (b->source != HOST_SRC_DIRECTINPUT) continue;
          int active = 0;
          if (b->code == 0) active = up;
          else if (b->code == 1) active = down;
          else if (b->code == 2) active = left;
          else if (b->code == 3) active = right;
          if (active) st.buttons |= CFG_TO_BTN[c];
        }
      } else {
        set_err("DirectInput device state could not be read");
      }
    }
    /* If the device could not be acquired the keyboard simply stays in charge. */
  }
  return st;
}



/* ------------------------------------------------------------------ *
 * Lifecycle
 * ------------------------------------------------------------------ */
void host_input_set_window(void *hwnd) { g_hwnd = (HWND)hwnd; }

int host_input_init(const host_config *cfg) {
  g_cfg = *cfg;
  g_err[0] = 0;
  g_xinput_ok = 0;
  g_di_ok = 0;

  /* XInput needs no explicit initialisation: XInputGetState on an absent pad simply
   * reports ERROR_DEVICE_NOT_CONNECTED. The DLL loads lazily on first use. */
  if (g_cfg.backend == HOST_SRC_XINPUT || g_cfg.backend == HOST_SRC_AUTO) {
    HMODULE h = LoadLibraryA("xinput1_4.dll");
    if (!h) h = LoadLibraryA("xinput1_3.dll");
    if (!h) h = LoadLibraryA("xinput9_1_0.dll");
    if (!h) set_err("XInput is not available on this system");
  }

  if (g_cfg.backend == HOST_SRC_DIRECTINPUT || g_cfg.backend == HOST_SRC_AUTO) {
    HRESULT hr = DirectInput8Create(GetModuleHandle(NULL), DIRECTINPUT_VERSION,
                                     &IID_IDirectInput8, (void **)&g_di, NULL);
    if (FAILED(hr) || !g_di) {
      g_di = NULL;
      set_err("DirectInput is not available on this system");
    }
  }

  refresh_devices();
  if (!g_ndev && g_cfg.backend == HOST_SRC_AUTO && g_err[0])
    set_err("no controller found; keyboard input remains available");
  return 0;                       /* never fatal: the keyboard always works */
}

void host_input_shutdown(void) {
  di_release();
  if (g_di) { IDirectInput8_Release(g_di); g_di = NULL; }
  memset(g_keyheld, 0, sizeof g_keyheld);
}
