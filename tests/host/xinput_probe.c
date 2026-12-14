/* Diagnostic probe: reports what the player's own input layer sees.
 *
 * It links the real src/frontend/host_input.c, so what it prints is what the player
 * would see. Used to confirm controller detection and the live button state without
 * having to judge it from gameplay.
 *
 * Usage:  xinput_probe.exe [seconds]
 *         xinput_probe.exe --watch     keep printing until Ctrl-C
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "host_config.h"
#include "host_input.h"

static const char *BITS[7] = { "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "OPTION" };
static const uint8_t MASKS[7] = { 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40 };

int main(int argc, char **argv) {
  int seconds = 10;
  int watch = 0;
  if (argc > 1) {
    if (!strcmp(argv[1], "--watch")) { watch = 1; seconds = 3600; }
    else seconds = atoi(argv[1]);
  }

  host_config cfg;
  host_config_defaults(&cfg);
  /* The default backend is "auto": XInput if a pad is present, else DirectInput. */
  host_input_init(&cfg);

  printf("backend in use : %s\n", host_input_backend_name());
  int n = host_input_device_count();
  printf("devices found  : %d\n", n);
  for (int i = 0; i < n; i++) {
    const host_device *d = host_input_device(i);
    printf("  [%d] %s  (%s, %s)\n", i, d->name, d->is_xinput ? "XInput" : "DirectInput", d->guid);
  }
  {
    const char *e = host_input_last_error();
    if (e) printf("note           : %s\n", e);
  }
  if (!n) {
    printf("\nNo controller detected. The keyboard remains fully functional.\n");
    host_input_shutdown();
    return 0;
  }
  printf("\nPolling for %d second(s). Press buttons and move the stick.\n", seconds);
  printf("Press any key in this window to stop early.\n\n");

  DWORD start = GetTickCount();
  uint8_t last = 0;
  int reported = 0;
  while ((GetTickCount() - start) / 1000 < (DWORD)seconds) {
    host_input_state st = host_input_poll();
    if (st.buttons != last) {
      char line[256]; int p = 0;
      line[0] = 0;
      for (int i = 0; i < 7; i++)
        if (st.buttons & MASKS[i]) p += snprintf(line + p, sizeof line - p, "%s ", BITS[i]);
      if (!p) snprintf(line, sizeof line, "(none)");
      printf("  %s\n", line);
      last = st.buttons;
      reported = 1;
    }
    Sleep(10);
  }
  if (!reported) printf("  (no button press observed in that time)\n");
  host_input_shutdown();
  return 0;
}
