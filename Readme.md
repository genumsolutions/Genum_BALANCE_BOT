Version 1.0.2

# Balance Bot — Genum_BALANCE_BOT

> **Balance Bot** is built on the `Genum_2WD1M_CAR_NEW` codebase and runs on the
> **old self-balance car hardware** (motors ENA 25 / IN1 16 / IN2 17 / IN3 18 /
> IN4 19 / ENB 26, MPU6050 SDA 21 / SCL 22, mode switch 33, **no steering servo**).
> Live modes: **2WD1M + AUTO** (AUTO ported from the old self-balance firmware).
> All other fleet modes are COMING SOON. See `HANDOFF.md` for build/flash
> workflow and the bench-test checklist.

`Config.h` is the single source of truth for the version.

## 1. Identity

| Item | Value |
|---|---|
| FW_NAME / FW_VERSION | `Balance Bot` / `1.0.2` — `Config.h` |
| Bluetooth SPP name | `Balance Bot` |
| Wi-Fi AP SSID | `BalanceBot_WiFi` (open, 192.168.245.1/24) |
| mDNS | `balance-bot.local` (http:80, ws:81) |
| Board MAC | `3c:e9:0e:41:d8:fc` |

## 2. Modes

Fleet token order: `4WD4M`, `PATH`, `OBS_US`, `OBS_IR`, `MAN`, `AUTO`, `2WD1M`.

| Token | Display | Avail |
|---|---|---|
| 4WD4M | 4WD4M | CS |
| PATH | PATH | CS |
| OBS_US | OBSTACLE(US) | CS |
| OBS_IR | OBSTACLE(IR) | CS |
| MAN | MANUAL (RF) | CS |
| AUTO | AUTONOMOUS | LIVE |
| 2WD1M | 2WD1M | LIVE |

The physical mode button cycles through **all** modes and reflects the change on
the OLED. AUTO never auto-boots at power-on; the bot always starts in `2WD1M`.

## 3. Pins and layout

ESP32 DevKit, L298N (2 brushed motors, differential), MPU6050 (I2C), 1.3"
SH1106 OLED (I2C), Li-ion pack. No steering servo (`SERVO_PIN = -1`).
Pins are in `Config.h`.

Modules: `Genum_BALANCE_BOT.ino` (entry, boot splash, watchdog) · `Config.h` ·
`ModeManager` (registry, gating, failsafe, STATE) · `BluetoothComm` (SPP) ·
`WebServerComm` (AP/STA + HTTP/WS + provisioning) · `L298NControl` /
`TwoWD1M` / `SteeringServo` (drive + steering) · `Oled_1_3` / `OledDisplay`
(UI) · `AutoControl` (balancing PID) · `ParamsStore` (NVS) · `TeleLog` /
`CrashLog` (telemetry/log).

## 4. Build metadata

| Item | Value |
|---|---|
| Board | ESP32 Dev Module |
| Partition | `huge_app` REQUIRED |
| Flash baud | 115200 |
| NVS namespace | `botcfg` |
| Build | `python .tmp/build_balance.py` (local toolchain recipe) |
| Contract check | `node tools/check-firmware-contract.mjs` |
| Web page JS | `node tools/check-webpage-js.mjs` |

## 5. Changelog

- **1.0.2 (2026-12-20)** — connection stability pass: removed the Bluetooth
  "waiting for new client" drop latch (it deadlocked reconnects when the car
  waited for data the app never sent); AUTO params load from NVS at boot so
  AUTO starts without a command; AUTO controller yields and feeds the watchdog
  so the connection layer stays responsive in all modes; non-blocking, faster
  mode button debounce; clean-slate mark bumped so NVS resets to defaults.
- **1.0.1** — mode toggle fix and Bluetooth reconnection fix.
- **1.0.0 (2026-09-28)** — baseline from `Genum_2WD1M_CAR_NEW`; Balance Bot
  identity and AUTO port.

Full development history: `TRACKS/CHANGELOG.md`.
