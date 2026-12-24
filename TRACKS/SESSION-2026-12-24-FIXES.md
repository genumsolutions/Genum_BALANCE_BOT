# Session 2026-12-24 — Balance Bot 1.0.14 fixes (fail-safe notes)

Full session notes (apps + firmware): `organize/docs/SESSION-2026-12-24.md` in
the workspace root.

## Firmware changes (1.0.13 -> 1.0.14, NOT flashed)

1. `Genum_BALANCE_BOT.ino`: removed the legacy one-shot clean-slate wipe
   (`CLEAN_SLATE_MARK 0x1013`). It cleared the `botcfg` NVS namespace on the
   first boot of a new mark, which erased saved routers, the stored pair and
   toggles. Invariant 19: firmware changes only record `fw_mark`;
   `FACTORY;RESET` is the only wipe.
2. `WebServerComm.cpp`:
   - New `announceChangeStatus(mm, text)`: sets OLED status + pushes one STATE.
   - Called on: `WIFICFG;AUTOJOIN;ON|OFF`, `WIFICFG;WIFI;PAGE;ON|OFF`,
     `WIFICFG;STORED`, `ROUTERS;ADD`, `ROUTERS;USE` (own AP, saved router, new
     router), `ROUTERS;DEL`, `ROUTERS;CLEAR` (check exact call sites in diff).
   - `ROUTERS;USE` new-router branch now persists `wifi_ssid` / `wifi_pass`
     (active pair), not only the `rnet*` slot.
3. `ModeManager.cpp`: `whitelistedStatus()` passes change notices through
   (Router switch/saved/deleted/cleared, Own hotspot, WiFi saved, Auto-join
   ON/OFF, Page ON/OFF) instead of mapping them to "Stopped".
4. `Oled_1_3.cpp`: header comment now says Balance Bot (no servo).
5. `Config.h`: `FW_VERSION` 1.0.13 -> 1.0.14.

## Checks seen

- `node tools/check-firmware-contract.mjs`: 0 gate failures.
- `node tools/check-webpage-js.mjs`: PASS.
- `arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app --libraries libraries .`
  with core 4.0.0: EXIT=0, 1,944,594 bytes (61%), globals 82,120 bytes (25%).
  Log: `organize/logs/bot-compile-2026-12-24.log`.

## Flashed 2026-12-24

- 1.0.14 app-only at 0x10000 on COM5, MAC `3c:e9:0e:41:d8:fc` confirmed, hash
  verified, 117.9 s. Image: `Genum_BALANCE_BOT/build_out_1014/Genum_BALANCE_BOT.ino.bin`
  (1,944,752 B, sha256 `fd4d647837b859971c73636b24724911c54d3ce2e2e6b971ca1df3a933ba9c10`).
- Boot log (`.tmp/bot-boot-1014.log`): `FW_VERSION=1.0.14`, `MPU6050 init: OK`,
  boot router join `nijandangal_2.4` -> 192.168.1.78 (note: `(no stored)` - the
  old 1.0.13 clean-slate had wiped the stored router; save a router once in the
  page now), BT advertised after join, heap ~23 KB, links up.
- Boot log also shows an older crash record: `boot=40 crash=15 reason=BROWNOUT`
  from before the flash.

## Still not verified (device tests)

- Save router once -> reboot -> confirms rejoin; then remember-router OFF ->
  stays on own AP after reboot.
- Status line changes on OLED/web/app after router/setting actions.
- No OLED residue in AUTO / 2WD1M; phone OLED mirror matches.
- BT reconnect after Wi-Fi drop without "already attempting".

## Rollback

- Revert this commit on `main` and reflash the 1.0.13 app-only bin if needed.
- After the 1.0.13 wipe, the owner must save the router once more; after that
  routers persist across flashes.
