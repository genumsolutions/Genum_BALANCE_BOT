# Balance Bot 1.0.0 — Device Test Guide

Hardware: old self-balance car (ESP32 + L298N + MPU6050 + 1.3" OLED).
Pins: ENA 25, IN1 16, IN2 17, IN3 18, IN4 19, ENB 26, I2C SDA 21 / SCL 22,
mode button 33. **No steering servo.**
Radios: BT SPP name `Balance Bot`, Wi-Fi AP `BalanceBot_WiFi`, mDNS `balance-bot.local`.

## Before you start

1. Flash the image: `bash Genum_BALANCE_BOT/flash-balance-bot.sh COMx`
   (app-only at 0x10000). Expected MAC on this board: `3c:e9:0e:41:d8:fc`.
2. Start the serial monitor at 115200 baud (or ask the agent to start it).
3. Keep the USB cable plugged in during the test.
4. Put the bot on a stand or keep the wheels off the ground for motor tests.
5. If the bot restored AUTO mode from the last test, hold it upright or switch it
   to 2WD1M before power on. In AUTO it tries to balance at boot.

## 1. Boot checks (serial log + OLED)

| # | Check | Pass if |
|---|---|---|
| B1 | Boot log prints `FW_VERSION=1.0.0` | Yes |
| B2 | Boot log prints `MPU6050 init: OK` | Yes (if FAILED: check I2C 21/22 wiring) |
| B3 | Boot log prints `[BTN] switch pin=33 idle=HIGH` (or LOW) | Yes |
| B4 | No `[SERVO]` line at boot | Yes |
| B5 | No `LOW-HEAP` line in the first 60 s, free heap about 16 kB or more | Yes |
| B6 | OLED header shows `Balance Bot` and `v1.0.0`; mode starts in `2WD1M` | Yes |
| B7 | Wi-Fi AP `BalanceBot_WiFi` is visible and BT `Balance Bot` is visible | Yes |

## 2. Mode toggle button

1. Press the button once. Serial must print `[BTN] switch pin=33 HIGH->LOW` (or
   `LOW->HIGH`) and `[MODE] cycle button -> AUTO` / `AUTONOMOUS`.
2. OLED mode line changes `2WD1M` <-> `AUTONOMOUS`.
3. Press again: it returns to the other mode. Works from both modes.
4. If the serial has no `[BTN]` line when you press: the pin is not moving.
   Check the button wire to GPIO 33 and GND. Tell the agent the `idle=` value.

## 3. 2WD1M mode (manual drive)

| # | Check | Pass if |
|---|---|---|
| D1 | FWD / BWD from the app or web page | Wheels spin the right way |
| D2 | Speed slider changes speed | Speed follows the set value |
| D3 | STOP stops both wheels at once | Yes |
| D4 | OLED shows mode, speed, link status | Rows update |
| D5 | App disconnect (BT or Wi-Fi) | Motors stop within ~3 s (failsafe) |
| D6 | No `[STEER]` lines in serial (no servo) | Yes |

## 4. AUTO mode (self-balance)

1. Switch to AUTO with the button or the app. OLED shows the AUTO dashboard:
   `Kp / Ki`, `Kd / OFF`, `Angle: +xx.xx`, `Speed / OUT: xxx%`.
2. Hold the bot upright by hand. `Angle` must be near 0 at level, and change
   when you tilt the bot. Serial prints `[AUTO] ANG=... PID=... SPD=... OUT=...`.
3. Tilt past the fall limit (~60 deg): motor stops and serial prints
   `[AUTO][FALL] Immediate stop`. Put it upright; fall latch resets.
4. Motor direction: tilt forward -> wheels must drive in the direction that
   helps the bot stand up (check on the stand first).
5. Set PID from the app / remote (`Kp`, `Ki`, `Kd`) and offset (`CAL:OFFSET`).
   Check that values stick and serial prints `[PARAMS] Saved ...`.
6. Reboot (power cycle). AUTO mode, PID, and offset must come back.
7. Send `GET:PID` from the app / remote. The bot must reply with the saved PID.

## 5. Connection and reconnect

| # | Check | Pass if |
|---|---|---|
| C1 | Connect over Bluetooth, disconnect in app, connect BT again | Works without power cycle |
| C2 | Connect over Wi-Fi (`BalanceBot_WiFi`), open the page, disconnect, reconnect | Works without power cycle |
| C3 | After a BT session ends, wait ~5 s | Wi-Fi AP comes back; page opens |
| C4 | After a Wi-Fi session ends, wait ~5 s | Bluetooth is visible and can connect again |
| C5 | Both links never serve at the same time | When BT is live, Wi-Fi is off; the reverse is also true |
| C6 | No `[LINKCAP]` refusal and no `LOW-HEAP` during connects | Yes |

## 6. Stability

- Run AUTO on the real robot for 2 minutes. Serial must show no
  `BROWNOUT`, `PANIC`, `TASK_WDT`, or `rst:` reboot.
- Serial free heap must stay above ~14 kB during AUTO and link use.
- Report any unexpected serial line to the agent.

## Still pending (owner)

- Hardware M3 capacitor for motor brownout protection (if brownout appears).
- PID tuning on the real robot.
- `git init` + push as new repo `Genum_BALANCE_BOT` only when the owner says.
