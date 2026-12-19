# SESSION 2026-12-13 — 2WD1M device round: root cause is a stale 3.0.7 image

## Owner report (verbatim summary)
Testing the 2WD1M car over Bluetooth and Wi-Fi found:
1. Changing the speed to 200+ makes the car drive forward with no D-pad input.
2. `Reset car` did not restore defaults and the car did not restart; the app
   said the reset was not confirmed.
3. After disconnecting from the app, the phone could not join `2WD1MCar_WiFi`
   until the car was power-cycled.
4. After reconnecting, speed and steering were back at defaults instead of the
   values the owner set.
5. Moving the right (steering) D-pad restarted the car.
6. After that restart, the car would not reconnect over Wi-Fi a second time.
7. The car's own web page was off, had no full-screen control, and the layout
   was asymmetric on the phone.
8. Adding a new router and then switching to it restarted the car, and the car
   did not return to the last used network.

The owner says all of this is already resolved on the 4WD4M car.

## Root cause (the big one)
The car was running the **3.0.7** image, not this tree. Evidence:
- OLED showed `3.0.7`.
- `.build/Genum_2WD1M_CAR_NEW.ino.bin` was dated **Dec 5** and its hash was
  `d29f2ec47a1a2fd349ea185741bc32520d5ebfe878887199af05a11d844cc41d` — the
  exact CI-built 3.0.7 app image named in `DEVICE-TESTS.md`.
- `Config.h` has said `FW_VERSION "3.0.15"` since 2026-12-12, but that source
  had never been built into `.build`.

Most of the reported faults are already fixed in this source:

| Reported fault | Fix already in source | Version |
|---|---|---|
| Wi-Fi will not join a second time | `markClientDropped()` drops clients only; the :81 WS listener stays open | 3.0.14 |
| Wi-Fi will not rejoin after a Bluetooth session | `resumeAP()` restores `WIFI_AP_STA` and calls `startOwnAP()` | 3.0.13 |
| Speed/steering reset to defaults after a disconnect | `onLinkLost()` keeps `speed_`; pending speed write is flushed at once | 3.0.13 |
| Router switch starves a join and the car resets | Bluetooth is held for any join in progress (`staJoinInProgress()`) | 3.0.15 |
| Restart on steering / boot crash loop | no unqueued BT writes pre-SPP; first auto-join attempt before BT | 3.0.12 |
| Restart while steering with throttle | servo slew limiter armed by the bridge demand | 3.0.8 |
| Page off / missing layout / no full-screen | rewritten page with landscape + portrait media blocks | 3.0.13 |
| No proof reset commands reached the car | `[CMD]` serial trace for LINK/ROUTERS/WIFICFG/FACTORY/TIME/LOG | 3.0.15 |

## New fix in this session (not in 3.0.15 firmware)
The speed-change fault is an **app/firmware token clash**:
- 2WD1M D-pad and joystick drive by sending signed `SPD<n>` (`DriveControls`
  calls `onSignedDrive`, which is `handleStickDrive`).
- The speed strip commit (`commitSpeed`) also sent `SPD<n>`.
- The 2WD signed handler drives the motor on every `SPD` line, so committing a
  new speed made the car move.

Fix (app, `genumsolutions-app/mobile/src/components/tools/useControlHub.ts`):
`commitSpeed` now sends `#<n>`, the speed-SET token both firmwares treat as
"store this speed, do not drive". `SPD` stays reserved for the drive gesture.
`npx tsc --noEmit` passes.

## Build result (this session)
- Command: `arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app --build-path .build .`
- Sketch: 1843190 B (58%) of program storage.
- Artifact: `.build/Genum_2WD1M_CAR_NEW.ino.bin`, size 1843344 B,
  sha256 `9df2084565db7264ec442a4d2d51cceaa8c971bf4df0bd065fb0c161c2e25ff1`,
  contains the string `3.0.15`.
## Flash result (2026-12-13, tethered)
- Port found: **COM3** (`USB-SERIAL CH340`, `Status OK`). COM4/COM5 are stale
  entries with `Status Unknown`.
- MAC check before the write: `MAC: 08:f9:e0:e3:75:58` — correct car.
  Chip `ESP32-D0WDQ6 rev v1.1`, 4 MB flash, app-only image at `0x10000`.
- Write: 1843344 B compressed to 1201269 B, 109.3 s, **Hash of data verified**.
- `flash-2wd.sh` was NOT used: it has an interactive `read -p` prompt. The same
  two esptool calls were run step by step instead.
- Serial monitor tool added: `tools/serial_capture.py <PORT> <seconds>`
  (holds EN low to reset, then prints the boot log at 115200).

## Boot log after the flash (first boot, 3.0.15)
```
[EV] BOOT boot=14 ms=117 heap=182384
[CRASH] boot=14 crash=3 reason=PANIC heap=182312 lastphase=''
[CRASH] rtc: marks=0 phase='' task='loopTask' heap=19672 minHeap=19672 atMs=233308
[BOOT] *** UNSOLICITED RESTART #3 - last was PANIC ... ***
[BOOT] Restored mode=2WD1M
[BOOT] Restored speed=220
[BOOT] radios wifi=1 bt=1 heap=178552
[V2] Web layer always-on: AP=2WD1MCar_WiFi ip=192.168.245.1 http=:80 ws=:81
[WIFICFG] boot: "nijandangal_2.4" not in range - staying on own hotspot
[HEAPW] boot free=182276 | wifi-ap free=123848 | bt-stack free=23768 | both-links free=22676
```
What this proves:
- **No new crash.** `crash=3` is the same historical record as before the flash
  (identical `atMs=233308`), left by the old 3.0.7 image. A clean upload reset
  does not increment the counter. The record is kept on purpose until the next
  fault or a `FACTORY;RESET`.
- **Speed persistence works** (fault 4): the car restored `speed=220`.
- **Mode restored** `2WD1M`, both radios up, page server up on the own AP.
- The stored router is out of range, so the car stays on `2WD1MCar_WiFi` —
  expected while the router is off or away.

## Live link monitoring (150 s, phone still paired over Bluetooth)
```
[LINK] BT live - HTTP/WS/mDNS parked, beacon kept (free=28552)
[WIFI] API resumed: free=29032 ... [LINK] serving restored - page/WS back up
[WIFI] API frozen: free=21896 < floor=29000 ... parked
```
- The flip repeats about once a minute: the `WIFI_API_PARK_MAX_MS` hold (60 s)
  always expires, serving is reopened, the heap is still under the floor, so it
  parks again. This is the **same code and the same numbers as the 4WD4M car**
  (`FLOOR 29000`, `RESUME 30000`, `MIN 5000`, `MAX 60000`), so it is parity
  behavior, not a 2WD-only fault. It causes log noise and an mDNS restart per
  minute, nothing worse: no reset, no crash.
- While a phone owns Bluetooth, the car's own page is **parked on purpose**.
  The page can only serve when the phone leaves Bluetooth and joins
  `2WD1MCar_WiFi` (then `[WIFI] AP station joined` and serving stays up).

## Round 2 (same day) — 3.0.16: OLED idle blink restored

Owner fault: "the initial screen is not blinking like it used to, to show the
Wi-Fi and the Bluetooth data in the last two lines, turn by turn".

Cause: `Oled_1_3::advanceRotationPhases()` had been narrowed to rotate only
when `!wifiOn && !btOn` - a state the U-105 clamp makes impossible - and the
idle branch drew both rows statically ("Idle / STA-only: show both methods at
once, no blinking"). The U-107 rule in `OledDisplay.h` (both ON alternates
Bluetooth frame <-> Wi-Fi frame every `ROTATE_INTERVAL_MS = 1000`) was in the
header but no longer in the code.

Fix (3.0.16):
- Rotation runs when no controller is linked and both transports are enabled;
  a live link still freezes the panel (S-01); one transport ON shows that frame.
- Idle rows now alternate `Bluetooth : <name>` / `Type : SPP` and
  `WiFi : <ssid>` / `IP : <ip>`.
- Removed a second, heap-unguarded copy of the station-edge log in
  `WebServerComm::handle()` (it called `WiFi.softAPgetStationNum()` every second
  below the API floor and printed every join/leave line twice).
- Repaired 11 CR-only line breaks left in `Oled_1_3.cpp` by the earlier edit.

Build + flash: sketch 1843138 B (58%), bin 1843280 B, sha256
`fc35284cf6307c2bf9e620f06427a85221c6db20d7d30a7c1417753af32591d4`, written at
`0x10000`, **hash verified**, MAC checked first. Boot log: `boot=17`, `crash=3`
(unchanged - still the old 3.0.7 record), mode kept `2WD1M`, speed restored
`220`, both radios up, own AP `2WD1MCar_WiFi` at `192.168.245.1`.

New boot line seen once: `[BOOT] Restored mode=4WD4M is not LIVE in v2 -
keeping 2WD1M.` A stored mode token of `4WD4M` reached NVS (the app's
`canonicalCarToken("BT")` maps to `4WD4M`). The car rejects it correctly, so it
is harmless, but a 2WD app session should not be able to store a 4WD mode.

## Round 3 — 3.0.17: the car's page learns 2WD1M steering

Owner faults: the car's own page "doesnt know about the 2wd1m mode like the app
knows", the right pad "is moving the motors instead of turning the steering",
and steering must be 60 deg max / 30 deg default in the app too.

Cause: the page's `pressDir()` sent the first letter of the direction, so the
steering pad sent `L`/`R`. `ModeManager::handleCommand` (single-letter branch)
answers `L`/`R` with `motor_->drive(Action::LEFT/RIGHT)` - a skid, which this car
does not have. `S` on release stopped the motor, so steering also cut throttle.
The steer limit was already 60 max / 30 default in `Config.h` (S-11), but
`carProtocol.ts` in both apps still allowed 90, and the car never published the
limit, though the app already parsed a `STEER` key.

Changes:
- `WebPage.h`: steering pad sends `SERVO<90±limit>`, release sends `SERVO90`;
  the throttle pad keeps `F`/`B`/`S`; the page reads `;STEER=` from STATE and
  clamps its own limit to 10..60.
- `ModeManager.cpp`: `STATE;…;STEER=<limit>;…` on both STATE shapes.
- `TwoWD1M.h`: constructor default `steerLimit_` 90 -> 30.
- Both apps: `STEER_LIMIT_MAX` 90 -> 60, new `STEER_LIMIT_DEFAULT = 30`,
  `steerLimit` state and pref default 30, `maxSteerDeviation` 90 -> 60.
- Gates: `check-webpage-js.mjs` PASS, `check-firmware-contract.mjs` 0 failures,
  `npx tsc --noEmit` exits 0 in both app repos.
- Build: sketch 1844454 B (58%), bin 1844608 B, sha256
  `9e82344bda00aebeb6853f5217dc240af162f6d0c99cb3eda8ff589538c2a31a`.
- Flashed to the car on COM4, MAC `08:f9:e0:e3:75:58`, **hash verified**. Boot
  log after the write: `boot=22`, `crash=3` unchanged (the old 3.0.7 record),
  `Restored mode=2WD1M`, `Restored speed=255`, both radios up, own AP
  `2WD1MCar_WiFi` on `192.168.245.1`, servo ready on D27.

## Workspace cleanup (same day)
- Root `/e/Project` reduced to the live repos, `organize/`, `prompt/`, `Secret/`,
  `.tools/`, `.audit/`, `.tmp/`, `.freebuff/`, `Learning/`, `README.md`,
  `SESSION_LOG.md` and the two car folders.
- Moved (not deleted) 12 log files, 5 build/log folders (`2wd-build`,
  `4wd-build`, `4wd-build-fix`, `4wd-build-resume`, `logs-fix`) and 2 scratch
  scripts to `organize/archive/root-residue-2026-12-13/`.
- Moved the car's `.build-backup/` (empty), `build/` (old ESP32 output) and two
  one-off fixer scripts out of the car folder.
- The move is repeatable: `bash organize/scripts/clean-root-2026-12-13.sh`.

## App port (same day)
- `genumsolutions-app` (GENUM Solutions Pro) already had the `#<n>` commit fix.
- Ported the same change to `genumsolutions-remote` (GENUM Solutions Remote):
  `commitSpeed` now sends `#<n>` with the same comment; `npx tsc --noEmit` in
  `genumsolutions-remote/mobile` exits 0. Both apps still need a rebuild and a
  reinstall on the phone.

## Next steps (in order)
1. ~~Connect the car by USB; confirm MAC~~ done: COM3, MAC matches.
2. ~~Flash the 3.0.15 app-only image at 0x10000~~ done, hash verified.
3. Confirm the OLED reads `3.0.15` and `/status` `"fw":"3.0.15"`.
4. Rebuild/reinstall the app with the `#` speed-set change.
5. Re-run the 306 round in `DEVICE-TESTS.md`, starting at 307-2:
   - speed commit does not move the car; D-pad still drives;
   - reset returns defaults and restarts (watch `[CMD] FACTORY;RESET`,
     `[FACTORY] botcfg namespace cleared`);
   - Wi-Fi joins on the second and later connects without a power cycle;
   - steering at standstill and with throttle does not restart (if it still
     restarts, run 306-5 rails before any motion);
   - router switch keeps the car reachable and returns to the last network.
6. Record `/status` (`fw`, `link_owner`, `link_cap`, `crash_count`, `page_on`,
   `wifi_enabled`, `bt_enabled`, `boot_autojoin`) and any `[CRASH]` / `[BROWNOUT]`
   lines after each row.

## Open risk
The steering restart may also be a real power fault. 3.0.8 rate-limits the
servo, but `306-5` (3.3 V / 5 V rails with wheels raised) is still owed before
any ground motion. Do not disable brownout detection.

## Round 4 — 3.0.17 on the car, brownout restarts (2026-12-13, later)

Flash: COM4, MAC `08:f9:e0:e3:75:58`, `Hash of data verified`. Capture:
`organize/logs/2wd-device-test-2026-12-13-c.log` (2400 s, started after the write).

Boot after the write: `[EV] BOOT boot=23`, `Restored mode=2WD1M`,
`Restored speed=255`, both radios up, servo ready on D27, `crash=3` (the old
3.0.7 PANIC record).

### Three unsolicited restarts in this capture (crash 4, 5, 6)

```
[CRASH] boot=24 crash=4 reason=BROWNOUT heap=182320 lastphase='web'
[CRASH] rtc: marks=8068979 phase='web' task='loopTask' heap=29044 minHeap=21888 atMs=474145
[CRASH] boot=25 crash=5 reason=BROWNOUT heap=182320 lastphase='web'
[CRASH] rtc: marks=3401597 phase='web' task='loopTask' heap=29052 minHeap=21348 atMs=203268
[CRASH] boot=26 crash=6 reason=BROWNOUT heap=182320 lastphase='web'
[CRASH] rtc: marks=3326333 phase='web' task='loopTask' heap=29020 minHeap=21336 atMs=198943
```

Uptime at the three resets: 7.9 min, 3.4 min, 3.3 min. The crash count is
climbing about every 3-8 min while the page listeners are up.

At 15:35 the same day the counter read `boot=33 crash=12`: **nine** brownout
restarts since the flash, about one every 3-4 minutes. The counter climbs while
the car sits idle, so this is not a command the owner sends.

**Power advice for the next round:** run the car from its battery pack and keep
the USB cable for the log only. A laptop USB port delivers 500 mA; the servo
holding centre, the Wi-Fi AP and the BT stack together can exceed that, and the
3.3 V rail then dips below the detector. If the car is already on the pack and
the restarts continue, measure the rails (row 306-5) before any other test.

- Both are `rst:0x3 (SW_RESET)` with `reset reason: BROWNOUT` — a supply-rail
  event, not a panic and not a watchdog. Uptime at the reset was ~7.9 min and
  ~3.4 min, so it is not a fixed timer.
- Both happened in phase `'web'`, in the resumed-serving state (`free` ~29 kB,
  the moment the page/WS listeners are up). No
  `[WIFI] AP station joined` line appears in the capture, so no phone was on
  the hotspot: the reset is not caused by a page request.
- Cause ranking is unchanged from `organize/todo/2026-12-04-2wd-brownout-and-motion.md`
  (H1 servo and H2 pack/wiring are the leaders). Row 306-5 (rails, wheels
  raised) is still the gate. A firmware change cannot make this pass, and
  disabling brownout detection is not allowed.
- Consequence for testing: any row in progress when the car restarts is void.
  Read `crash` at the start and the end of every row.

### Freeze/resume churn continues

The `WIFI_API_HEAP_FLOOR` / `PARK_MAX` pair still flips the listeners about
once a minute while both transports are on (`[WIFI] API frozen` ->
`[LINK] BT live - HTTP/WS/mDNS parked` -> `[WIFI] API resumed` -> `[LINK]
serving restored`). Same numbers as the 4WD4M car (`FLOOR 29000`, `RESUME
30000`, `MIN 5000`, `MAX 60000`), so parity, not a 2WD-only fault. It costs one
mDNS restart and one listener restart per cycle.

### Not done

- Rows 309-1..309-4 not run; the owner has the car and the app today.
- No APK could be built on this laptop: there is no Android SDK here
  (`ANDROID_HOME` empty, no `platform-tools` on C: or D:, only the JDK 17 at
  `D:/Tools/Java/temurin-17`). Rows 307-5 and 309-4 need a build on a machine
  with the SDK, or the CI release workflow.
