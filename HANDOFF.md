# Balance Bot (`Genum_BALANCE_BOT`) — handoff for the next agent

Updated: 2026-12-24 (FW 1.0.14 flashed)

## Update 2026-12-24 (FW 1.0.14 FLASHED on COM5)
- 1.0.14 flashed app-only at 0x10000 on COM5 (MAC 3c:e9:0e:41:d8:fc, hash verified).
  Boot log `.tmp/bot-boot-1014.log`: `FW_VERSION=1.0.14`, MPU6050 OK, boot router
  join nijandangal_2.4 -> 192.168.1.78 (adopted last-good; stored router was wiped
  by the old 1.0.13 clean slate - save it once in the page), BT up after join.
  Build: `build_out_1014/Genum_BALANCE_BOT.ino.bin`, sha256 `fd4d6478...ba9c10`.
- Remaining: device tests (router save + reboot, status line changes, OLED,
  phone mirror, BT reconnect).
- Removed the one-shot clean-slate wipe in `Genum_BALANCE_BOT.ino` (invariant 19:
  firmware version changes never erase stored data; FACTORY;RESET is the only wipe).
  See `TRACKS/SESSION-2026-12-24-FIXES.md`.
- Router memory: `ROUTERS;USE` new-router branch now persists `wifi_ssid`/`wifi_pass`.
- Router/setting changes now set the OLED status line and push STATE
  (`announceChangeStatus()`); `whitelistedStatus()` passes them; app whitelist matches.
- FW_VERSION 1.0.13 -> 1.0.14. Contract 0 failures, web page JS PASS, compile exit 0
  (core 4.0.0). **Not flashed, not device-tested.** After the 1.0.13 wipe, save the
  router once more; after that routers persist across flashes.

## Snapshot

- New project built from `Genum_2WD1M_CAR_NEW` (4.0.4 source) for the **old
  self-balance car hardware**. Renamed everywhere to **Balance Bot**.
- **FW_VERSION = 1.0.13** (`Config.h`). 1.0.13 source is committed and pushed
  (`b4178d5`); **flashed app-only at 0x10000 on COM3 (MAC 3c:e9:0e:41:d8:fc,
  hash verified) on 2026-12-23.** Boot: FW_VERSION=1.0.13, MPU6050 OK, boot
  router join succeeded (nijandangal_2.4, 192.168.1.78), Bluetooth held during
  join then advertised, both links up (~17 KB heap), 0 crashes. Connection
  switching (LINK;DROP;WIFI, ROUTERS;USE own AP) verified over WebSocket.
- **Connection fixes 1.0.11-1.0.13** (see `TRACKS/SESSION-2026-12-23-LINK.md`):
  Bluetooth re-advertises immediately after any explicit link drop, faster BT
  retry (500 ms), BT un-parks at once when Wi-Fi drops, Wi-Fi radio holds 2 s
  (LINK_OWNER_HOLD_MS), pauses around Wi-Fi stop/start remove the ESP-IDF
  netstack 12308 error, and the boot router auto-join now runs even when
  Bluetooth is enabled (BT held during the join).
- **AUTO mode** ported from the old `Genum_SELF_BALANCE_CAR` v1.2.6.
- **Live modes:** `2WD1M` + `AUTO` (CAPS `AUTO:LIVE`, `2WD1M:LIVE`; all other
  modes stay `CS`). The physical button cycles through ALL modes.
- **Identity:** FW_NAME `Balance Bot`, FW_PROJECT `balancebot`, BT SPP
  `Balance Bot`, AP `BalanceBot_WiFi` (192.168.245.1), mDNS `balance-bot.local`.
- **No steering servo** on this hardware. `SERVO_PIN = -1`.
- Flashed on **COM4**, board MAC **3c:e9:0e:41:d8:fc** (not the 2WD1M car,
  which is 08:f9:e0:e3:75:58). App-only image at 0x10000.
- Firmware contract `node tools/check-firmware-contract.mjs`: **0 failures**.
  Web page JS harness `node tools/check-webpage-js.mjs`: PASS.
- Repository: `genumsolutions/Genum_BALANCE_BOT` (fresh git history).
- NOT touched: `Genum_2WD1M_CAR_NEW`, `Genum_SELF_BALANCE_CAR`, website, apps.

## Hardware / pins (same as old self-balance)

- Motors: ENA 25, IN1 16, IN2 17, IN3 18, IN4 19, ENB 26 (L298N).
- MPU6050: SDA 21, SCL 22. OLED 1.3" SH1106: same I2C bus.
- Mode button: GPIO 33, `INPUT_PULLUP`. Firmware now detects **any debounced
  level change** (works for active-low to GND or active-high to 3V3).
- No steering servo. No voltage divider defined.

## Build and flash (local toolchain, Windows)

`arduino-cli` is blocked by Smart App Control on this PC. Builds use the manual
recipe (same as the 2WD1M repo):

- `python .tmp/build_balance.py` from `E:/Project`:
  copies `Genum_BALANCE_BOT/*.cpp|*.h` + the `.ino` into `.build/sketch/`,
  recompiles 12 sketch translation units with the commands in
  `.build/compile_commands.json`, links with `node .build/link-4.0.0.mjs`
  (uses the prebuilt `.build/core/core.a` and `.build/libraries`), then
  `esptool elf2image` makes `.build/Genum_BALANCE_BOT.ino.bin`.
- `.build/` was cloned from the 2WD1M `.build` and renamed
  (`.tmp/setup_balance_build.py`). It is gitignored; recreate it from the
  2WD1M repo if it is lost.
- Flash (app-only, never merged bin):
  `esptool.exe --port COMx --baud 115200 write_flash 0x10000 .build/Genum_BALANCE_BOT.ino.bin`
  (`flash-balance-bot.sh` does the same but has an interactive read prompt).
- Serial monitor: `python .tmp/monitor_serial.py COMx 3600 .tmp/<log>.log`
  (does not toggle DTR/RTS). Stop any monitor that holds the port before
  flashing (`COMx` disappears while the port is open to esptool).

## What was changed vs the 2WD1M base

1. Rename of identity (headers, OLED, web page, workflow, flash script,
   firmware contract filenames, `Readme.md` header).
2. Ported AUTO code: `AutoControl.h/.cpp`, `TeleLog.h/.cpp` (ring buffer shrunk
   to 8 entries), `ParamsStore` persisted params, `MotorControl::autoDrive()`,
   AUTO branch in `ModeManager`, AUTO OLED dashboard in `Oled_1_3.cpp`,
   MPU6050 init in setup, AUTO tokens (`Kp/Ki/Kd/OUT/OFF/SPD`, `PID:`,
   `CAL:OFFSET`, `GET:PID`) and `TEL;...` telemetry to BT + Wi-Fi.
3. MPU pins in `Config.h` (21/22), AUTO defaults
   (`AUTO_FILTER_ALPHA 0.95`, `AUTO_TILT_LIMIT_DEG 60`, `INTEGRAL_LIMIT 100`,
   `AUTO_PERSIST_INTERVAL_MS 5000`, `TELEMETRY_INTERVAL_MS 250`,
   `MOTOR_BASE_FRAC 0.06`, `MAX_SOFT_DUTY_PERCENT 70`).
4. `cycleMode()` walks LIVE modes only, wraps both ways (keeps the contract
   gate pattern).
5. `CAL:OFFSET` collision fixed: the PID-token intercept requires `=`/`:`
   after Kp/Ki/Kd/OUT/OFF, so `CAL:OFFSET` reaches its handler.
6. **Servo fully off:** `SERVO_PIN = -1`; `SteeringServo::begin()` uses
   `if constexpr` (the old `#if` failed for a constexpr); `SERVO` commands are
   consumed and ignored with no serial log.
7. **Mode button:** old code only fired on level LOW and logged nothing. New
   `checkSwitchPressed()` logs `[BTN] switch pin=33 idle=HIGH/LOW` once at
   boot and `[BTN] switch pin=33 A->B` on each debounced change, then returns
   a press. Still **not yet proven on hardware** (no press seen in any log).
8. **Heap / reconnect:** Balance Bot runs about 2-3 kB lower than the 2WD1M car.
   Free heap with both links offered is ~16.2 kB (was ~18.8 kB before the
   AUTO persist task fix; ~14.4 kB with the 4096 B persist task stack).
   - `STATUS_HEAP_FLOOR_BYTES` 20000 -> **12000** (was above the board's free
     heap, so every status send was deferred up to 4 s and the app reconnect
     failed; also stopped the 5 s `LOW-HEAP` log/crash-event spam).
   - `PERSIST_TASK_STACK` 4096 -> 2560, `PERSIST_QUEUE_LEN` 8 -> 4.
   - `TELE_BUF_LEN` 64 -> 8.
9. AUTO fall log (`[AUTO][FALL] Immediate stop`) rate-limited to 1/s (was
   every loop while lying over).
10. CI workflow artifact name `2WD1M-firmware-` -> `BalanceBot-firmware-`;
    `tools/*.mjs` and `tools/flash-clean.sh` refer to `Genum_BALANCE_BOT.ino`.
11. New files: `HANDOFF.md` (this), `DEVICE-TEST-GUIDE.md`.

## 1.0.2 changes (built 2026-12-20 01:39, NOT flashed yet)

- `BluetoothComm.h/.cpp`: removed the `waitingForNewClient_` drop latch. It
  deadlocked the link after a disconnect (the bot waited for data that the
  app never sent because the bot never sent STATE). Stall detection
  (`sppWedged`, 5 s) still handles dead links.
- `Genum_BALANCE_BOT.ino`: saved AUTO params (`botpid`) are loaded from NVS
  at boot (`[BOOT] AUTO params loaded from NVS` / `[BOOT] No saved AUTO
  params; using defaults`). Clean-slate mark 0x3012 -> 0x3013, so the board
  wipes old NVS config once on this flash.
- `Genum_BALANCE_BOT.ino` `checkSwitchPressed()`: non-blocking 5 ms debounce,
  100 ms cooldown, first 1.5 s ignored (GPIO0 boot strap pin), first sample
  sets the rest level (no false edge at power-on).
- `AutoControl.cpp`: `yield()` + `esp_task_wdt_reset()` each `run()` pass
  and after each IMU read, so BT/Wi-Fi/HTTP stay alive in AUTO and the task
  watchdog does not fire.
- `Readme.md`: rewritten for Balance Bot (inherited 2WD1M fleet text removed).
- Build: `.build/Genum_BALANCE_BOT.ino.bin` 1,865,328 B,
  sha256 `79a67e252fb9b8c7985489223ca3f82ebebf8a34da4f9a89deae2e7c4f858990`,
  contains `1.0.2`. Contract check 0 failures, webpage JS PASS.

## Verified on hardware so far (1.0.0 only; tethered, serial logs in `E:/Project/.tmp/serial-balance-100*.log`)

- First flash (4.0.4 base) booted, commands worked over BT and AUTO ran/telemetry
  printed; found the button never fired and the heap floor deferred status.
- 1.0.0 boot log: `FW_VERSION=1.0.0`, `MPU6050 init: OK`,
  `[BTN] switch pin=33 idle=HIGH`, no `[SERVO]` line, no `LOW-HEAP`/defer line,
  both-links free heap 16.1-16.2 kB.
- Board keeps persisted state in NVS: at last flash it restored
  `AUTONOMOUS`, speed 245, maxSpeedCap 250, ramp 1,
  `Kp=49.90 Ki=0.77 Kd=3.50 Off=0.05`. **Because AUTO is restored, the bot
  tries to balance at power-on** — hold it upright or switch to 2WD1M first.

## Not verified yet (needs owner hands; see DEVICE-TEST-GUIDE.md)

1. **Mode button press**: must show `[BTN] switch pin=33 HIGH->LOW` (or
   `LOW->HIGH`) and `[MODE] cycle button -> 2WD1M` / `AUTONOMOUS`, and the
   OLED mode line must change. If the pin never moves, check the wire to GPIO
   33 and GND; `idle=` tells the resting level. Pins were compared with the
   old self-balance project and are identical.
2. **Reconnect** over BT and Wi-Fi after a disconnect, without power cycle.
   Expected serial: `[LINK] no live client - both methods open again`.
3. 2WD1M drive/steer/trim/speed/STOP/failsafe on the phone app.
4. AUTO on the real robot: tilt sign, motor direction, fall latch reset,
   PID/offset set from app/remote, persistence after reboot, `GET:PID` reply.
5. ESP remote + phone app end-to-end on this bot.
6. PID tuning on the real robot.
7. CI run of the new GitHub repo (Arduino CI — Genum_BALANCE_BOT).

## Known issues / notes for the next agent

- Heap is tight (~16 kB with both links, lower with a WS client). Keep static
  buffers small. `STATUS_HEAP_FLOOR_BYTES` is 12000 on this board; do not raise
  it above ~14000 or the defer loop comes back. `SCAN_HEAP_FLOOR_BYTES` is
  65536 and `LINK_ADMISSION_FLOOR_BYTES` is 32000 (gates require
  scan >= 2*status when status < 30000 and link > status).
- `TeleLog` ring is only 8 entries and its boot dump is not called; AUTO
  `tele_push` still writes into it.
- The AUTO `run()` loop prints `[AUTO] ANG=...` every 200 ms and fall lines
  1/s. Remove or lower those prints for long tests if serial noise matters.
- At boot in AUTO the bot drives immediately if upright. If a future test needs
  a safe boot, clear the boot state (NVS `botcfg` boot mode/speed) or switch
  mode before power-off.
- `Readme.md` was rewritten for Balance Bot in 1.0.2; the inherited 2WD1M
  fleet text is gone.
- Tools `check-firmware-contract.mjs` / `check-webpage-js.mjs` / `mutate-gates.mjs`
  were renamed to this sketch; they are the authoritative source gates.
- Keys pasted in earlier chat still need rotation (GitHub PAT, Supabase
  service-role, Expo token, Google client secret).

## 1.0.11-1.0.13 changes (2026-12-23)

- `.ino` LINK;DROP handler: re-advertise Bluetooth after ANY explicit drop
  (`droppingBt || droppingWifi`), not only after a BT drop. A Wi-Fi drop left
  BT stopped, so the app's dial hung and later showed "already attempting".
- `ensureBtAdvertising()` retry 2000 ms -> 500 ms.
- `arbitrateLinkOwnership()`: clear `btParked` immediately when Wi-Fi drops
  instead of waiting the hold; Wi-Fi radio still waits `LINK_OWNER_HOLD_MS`.
- `WebServerComm.h`: `LINK_OWNER_HOLD_MS` 250 ms -> 2000 ms.
- `WebServerComm.cpp`: 200 ms pause after `WiFi.mode(WIFI_OFF)` and 100 ms
  before `WiFi.mode(WIFI_AP_STA)` (removes the netstack 12308 re-init error).
- `armBootAutoJoin()`: removed the `btEnabled_` early return (1.0.13). The boot
  join runs while classic BT is held by `bootJoinBusy()`; BT starts after the
  join resolves. Device risk to watch: free state on a router is AP+STA+BT
  (~15-22 kB heap). If DHCP/SPP stalls there, reconsider parking the own AP
  while STA is joined.
- Device evidence (1.0.12, COM5): BT reconnect cycles and own-hotspot reconnect
  cycles worked; first BT connect after a Wi-Fi drop still showed "already
  attempting" on the phone app (old JS bundle - the OTA publish had failed at
  expo-doctor; fixed and OTA published 2026-12-23).

## Milestones

- [x] M1: New project copy, identity rename, AUTO code + hardware config ported,
      protocol parity preserved, builds clean.
- [x] M1.5: First hardware boot + fixes: version 1.0.0, servo off, button edge
      detection + logs, heap floor/persist-task fix, fall-log rate limit.
- [ ] M2: Flash + bench-verify 2WD1M + AUTO, OLED, MPU, button. (Flashing done;
      button + app tests still pending — see DEVICE-TEST-GUIDE.md.)
- [ ] M3: Verify ESP remote + phone app end-to-end.
- [ ] M4: Tune PID / defaults on real hardware.
- [x] M5: Repo created and pushed as `Genum_BALANCE_BOT`.

## 2026-12-24 late — 1.0.15 compiled, not flashed

- Global router switch: `ROUTERS;USE/ADD/DEL/CLEAR` arm the switch even over
  Bluetooth (`radioDown_`); it runs when BT leaves. No Wi-Fi step while BT owns
  the radio.
- BT stability on a router: `LINK_OWNER_HOLD_MS` 250 ms, `BT_SPP_STALL_MS`
  30000 ms, `LINK;DROP;BT` no longer re-advertises BT during the Wi-Fi handoff,
  `WiFi.setSleep(false)` re-asserted after STA join.
- `FW_VERSION` 1.0.15. App bin compiled at `build_out_1015/` (sha256
  `e20b991c…f7ee6`, 1,944,768 B). NOT flashed: COM port absent.
- Flash app-only at `0x10000`, MAC `3c:e9:0e:41:d8:fc`. Do not use the merged bin.
- Details + device checks: `TRACKS/SESSION-2026-12-24-FIXES.md`.

## 2026-12-26 — clean flash FW 2.0.4 on COM5 (owner: flash + clear all data + defaults)

- Full flash on COM5, MAC `3c:e9:0e:41:d8:fc`: `erase_flash`, then write
  bootloader `0x1000`, partitions `0x8000`, boot_app0 `0xe000`, app `0x10000`
  (`dio`, `80m`, 4MB). All four verified (`Hash of data verified`).
  App bin `build_out_2000/Genum_BALANCE_BOT.ino.bin` 1,872,288 B,
  sha256 `a50ef14be947acd367f51c8967b5ae8d2f0198f3c6ae63a732f441eaefd397da`.
- Source fix before the flash: the 2.0.4 sync had set `SERVO_PIN = 27` and
  dropped the no-servo guard. Restored `SERVO_PIN = -1` in `Config.h` and
  `if constexpr (SERVO_PIN < 0) return false;` in `SteeringServo::begin()`
  (this hardware has no steering servo). Both files are modified in the
  working tree, NOT committed.
- Gates: firmware contract 0 failures, web page JS 13 PASS.
- Boot log `organize/logs/bot-boot-204-clean-2026-12-26.log`:
  `FW_VERSION=2.0.4`, `MPU6050 init: OK`, no `[SERVO]` line,
  `No boot state found; keeping defaults (2WD1M / MIN_SPEED)`,
  `no saved router found - staying on own hotspot`,
  `No saved AUTO params; using defaults`, own AP `BalanceBot_WiFi`
  (192.168.245.1), Bluetooth `Balance Bot` up, crash=0.
  One boot line `E (533) task_wdt: esp_task_wdt_reset(707): task not found`
  (an early watchdog feed before the task is subscribed; pre-existing in 2.0.4
  source, no effect seen after boot).
- Device data now fresh: no saved Wi-Fi/router, no saved mode/speed, no saved
  AUTO PID, counters restarted.
