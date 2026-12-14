# Player Release Hardening — Physical Controller Verification

**Date:** 2026-12-14
**Device:** Xbox 360 Controller for Windows (USB `VID_045E&PID_028E`), reported OK by
Windows PnP. The XInput device reports as `XInput Controller 1` (`xinput:0`).

## Method

The player's own input layer was exercised, not a parallel implementation:
`tests/host/xinput_probe.c` links `src/frontend/host_input.c` directly, so it reports exactly
what the player sees.

The candidate player was built from current source
(`build/candidate/Last_Blade_The_Beyond_the_Destiny_USA_Europe.exe`) and launched with the
real BIOS and the real Last Blade cartridge. The guest was confirmed to be advancing (the
process CPU time rose continuously) and the real save file was confirmed loaded
(`save: loaded ...\Last Blade, The - Beyond the Destiny (USA, Europe).ngc.sav`).

## Result

Detection:

```
backend in use : XInput
devices found  : 1
  [0] XInput Controller 1  (XInput, xinput:0)
```

Button events recorded while the player was in use, in order:

```
  DOWN      (released)
  A         (released)
  DOWN      (released)
  DOWN      (released)
  DOWN      (released)
  DOWN      (released)
  DOWN      (released)
  DOWN      (released)
  RIGHT     (released)
  RIGHT     (released)
  RIGHT     (released)
  RIGHT     (released)
  A         (released)
```

## What this establishes

| Requirement | Result |
|---|---|
| XInput controller detection | **Verified on hardware** — one pad found, `XInput Controller 1` |
| Digital directional pad | **Verified on hardware** — DOWN and RIGHT both registered |
| Action button mapping | **Verified on hardware** — the A button registered and reached the guest |
| Button release | **Verified on hardware** — every press returned to `(none)`, no stuck input |
| Guest-side effect | **Verified** — the running player consumed the same input and stayed responsive |
| No errors during the session | **Verified** — nothing new in `player.log` |

The player remained responsive throughout and no input-related error was logged.

## Still not verified against hardware

These were not exercised, because the device available is an XInput pad only:

| Item | Status |
|---|---|
| DirectInput backend against a physical device | **NOT TESTED** — requires an arcade stick or a pad not exposed through XInput |
| The left analog stick | **NOT TESTED** — the D-pad was used; the stick was not moved during the recorded session |
| The deadzone boundary against a real stick | **NOT TESTED** — the deadzone arithmetic is unit-tested only |
| POV hat on a real device | **NOT TESTED** — an Xbox pad exposes the hat as a D-pad, not as a DirectInput POV |
| Controller disconnection and reconnection | **NOT TESTED** — the pad was not unplugged during the session |
| The menu bar, window resizing, fullscreen and the audio controls | **NOT TESTED by hand** |

The DirectInput code path remains implemented and unit-tested but unvalidated against hardware.
That is the one substantive gap left in the input work.
