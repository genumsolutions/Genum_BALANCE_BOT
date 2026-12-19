# Known issues (2WD1M_CAR_NEW) — parked, do not fix yet

Recorded 2026-12-11 while the 4WD4M was the active target. The 4WD4M fixes
listed here must be ported later; this file only records the evidence so the
2WD1M work is not lost.

## 1. Car resets when steering is used over Wi-Fi
Repro: connect the phone to the car's own hotspot, open the web page, then
press LFT/RGT. The car resets instead of steering. Bluetooth steering is fine.
Suspected area: the 2WD1M signed-speed / steering handler in
`TwoWD1M.cpp` when the command arrives from the web (`CmdSource::WIRE`), or a
power/supply dip when the steering motor and the Wi-Fi radio spike together.
Next step: capture the serial log during the reset and read the crash phase.

## 2. Last mode / speed / state is not restored after a restart
Observed on both cars. The 4WD4M root cause was `onLinkLost()` resetting
`speed_` to `MIN_SPEED`, plus the 1 s NVS debounce losing a speed set just
before power-off. 4WD4M 3.0.15 keeps `speed_` and commits the pending save on
STOP/link loss. Port those two changes to the 2WD1M (it still has the older
`onLinkLost()` -> `resetHeldDriveState()` path).

## 3. Web page layout on a phone (2WD1M)
The landscape page shows the vertical FWD/STOP/BWD pad overlapping the
horizontal LFT/STOP/RGT pad, the mode dropdown reads "— current mode —", and
the status values show "...". The 4WD4M 3.0.15 layout fix (tight rails, one
centred pad below 1000 px, compact header) is the intended model, but the
2WD1M page has a different two-pad control model and needs its own pass.

## Not changed
No 2WD1M firmware code was modified for these notes.

## 4. Wi-Fi hotspot does not come back after Bluetooth
`suspendAP()` runs `WiFi.softAPdisconnect(true)`, which stops the SoftAP; the
2WD1M `resumeAP()` only restarts the web server and relies on the `handle()`
retry. The 4WD4M 3.0.15 fix is to restore `WIFI_AP_STA` and call
`startOwnAP()` inside `resumeAP()` so the hotspot is back before the phone can
redial. Port this with the rest of the 3.0.15 changes.

## 5. OLED transport rotation
The 4WD4M 3.0.15 idle screen alternates the Bluetooth frame
(`Bluetooth : <name>` / `Type : SPP`) and the Wi-Fi frame
(`WiFi : <ssid>` / `IP : <ip>`) every 1 s, and holds the live link's frame so
the other method does not blink in. The 2WD1M source is deliberately parked on
the static 3.0.12 screen until this port is tested.

## Screenshots
`TRACKS/page-layout/before-2wd-mobile.jpeg` and
`before-2wd-fullscreen.jpeg` show the current page: the vertical pad overlaps
the horizontal pad and the mode/status values are unset. The 4WD4M
`TRACKS/page-layout/` folder holds the intended fixed layout for comparison.

## 6. Steering range and remembered telemetry (owner 2026-12-12)
- Maximum steering angle must be **60°**; the default must be **30°**.
  The current 2WD1M firmware/app does not enforce that pair.
- When "remember" / boot auto-join is ON, the car must restore the last used:
  - steering angle (and steering limit),
  - speed,
  - mode,
  - last used router.
  Today the car restores only mode/speed (and that path resets speed on link
  loss), while steering/limit live only in the phone's per-device prefs. Treat
  the car's own NVS as the source of truth so a new phone still resumes the
  same state.
- "Last used router" is the BOOT AUTOJOIN toggle: it is ON in the settings and
  the car should re-join that router on boot. The clean slate must not keep
  wiping it after the first boot.
