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

## 1.0.15 (2026-12-24 late) — global router switch + BT stability

- `ROUTERS;USE/ADD/DEL/CLEAR` now always call `rejoinNetwork()`. While Bluetooth
  owns the link (`radioDown_`), the request is stored/armed only; `advanceRejoinStep()`
  refuses to touch Wi-Fi and `radioOnAfterBt()` runs the switch when BT leaves.
  Own-hotspot / active-delete / clear still settle to the own AP.
- `rejoinNetwork()` does not start the HTTP/WS servers while `radioDown_`.
- `advanceRejoinStep()` exits while `radioDown_` (no radio re-init under BT).
- `LINK;DROP;BT` holds Bluetooth after the BT->Wi-Fi handoff instead of
  re-advertising immediately (stable 2WD1M parity); `LINK;DROP;WIFI` still
  re-advertises promptly for the Wi-Fi->BT handoff.
- `LINK_OWNER_HOLD_MS` 2000 -> 250 ms; `BT_SPP_STALL_MS` 5000 -> 30000 ms
  (stable 2WD1M/4WD4M parity), reducing false BT "already attempting" drops on
  a router.
- `WiFi.setSleep(false)` re-asserted after STA connects and after `radioOnAfterBt()`.
- `FW_VERSION` 1.0.15. Compile EXIT=0 (core 4.0.0, huge_app), app bin
  `build_out_1015/Genum_BALANCE_BOT.ino.bin` (1,944,768 B, sha256
  `e20b991cf95dc61e665c5d0c230ec01ad4aac0785df566275294566a2e0f7ee6`).
- Gates: `node tools/check-firmware-contract.mjs` 0 failures;
  `node tools/check-webpage-js.mjs` PASS.
- FLASHED 2026-12-24 app-only at `0x10000` on COM5, MAC `3c:e9:0e:41:d8:fc`
  confirmed, hash verified, 113.2 s. Boot log `.tmp/bot-boot-1015.log`:
  `FW_VERSION=1.0.15`, own AP active (`BalanceBot_WiFi` / 192.168.245.1), router
  join `192.168.1.78`, Bluetooth up, heap ~23 KB, both links up.
- Open device check: Android still reports "Unable to connect" to `BalanceBot_WiFi`
  while the router is active. Code has AP health retry + no-sleep; try forgetting
  and re-adding the open AP in phone settings, then capture serial if it persists.

## 1.0.16 (2026-12-24 debug serial) — connection trace for field faults

- Added always-on serial lines (`FW_LOG_LEVEL` stays 1) to diagnose the report
  that the app connected by neither Bluetooth nor Wi-Fi when the bot used the
  external router:
  - `[WIFI] AP up ...` on every own-hotspot bring-up; `[WIFI] STA linked`,
    `STA got IP ...`, `STA disconnected reason=<n>`; `[WIFI] rejoin requested`
    and `[WIFI] STA begin / retry begin` (now visible at level 1).
  - `[WS] client #n connected from <ip>`, `disconnected`, `error`, and
    `[WS] RX #n: <redacted command>`; `[HTTP] GET /health` and `GET /` probes.
  - `[BT] advertising ...`, `SPP client attached/detached`, `SPP stalled`;
    `[BT] RX token=<token> len=<n>` (token only, passwords never logged).
  - `[STATE] btUp=… btClient=… ws=… sta=… park=…/… radioDown=… heap=…` on every
    link-state edge.
- `FW_VERSION` 1.0.16. Gates PASS (contract 0 failures, page JS PASS).
  Compile EXIT=0 (core 4.0.0, huge_app), app bin
  `build_out_1016/Genum_BALANCE_BOT.ino.bin` (1,948,048 B, sha256
  `e54ddb2c868b48daff8a4fe0ff1a745a931fc1dde1e0b735d95fa18c4ef4d0ed`).
- FLASHED 2026-12-24 app-only at `0x10000` on COM5, MAC `3c:e9:0e:41:d8:fc`
  confirmed, hash verified, 119.0 s. Boot log `.tmp/bot-boot-1016.log` confirms
  `FW_VERSION=1.0.16`, AP up, router `192.168.1.78`, BT advertising, and the new
  `[WIFI]` / `[BT]` / `[STATE]` lines (both links up, heap ~23 KB).
- Next: reproduce the failed app connect over BT and Wi-Fi while capturing COM5
  at 115200 baud; the trace shows whether the phone reaches AP/HTTP/WS/SPP.

## 1.0.17 (2026-12-24 stale SPP lockout fix)

- Live serial trace `.tmp/bot-live-1016.log` showed the fault: the phone opened
  an SPP RFCOMM socket (`[BT] SPP client attached heap=20224`) but sent NO app
  command (`[BT] RX token=...` absent). Firmware treated that half-open socket
  as connected, called `radioOffForBt()` / parked the own AP, dropped the
  router STA, and kept writing STATE into a socket the app was not reading.
  Because the app had abandoned the connect attempt (timed-out/pending native
  dial), the next dial hit `ALREADY_CONNECTING` ("already attempting") and Wi-Fi
  could not answer while the radio stayed off.
- Fix: `BluetoothComm::connected()` now requires the app's first byte
  (`rxSinceAttach_`) before reporting connected, so a half-open/stale attach
  never parks Wi-Fi or receives STATE writes. A stale attach with no app data
  is actively disconnected with `SerialBT.disconnect()` after 5 s; the normal
  RX/TX stall path also disconnects actively instead of only returning false.
- Restored `BT_SPP_STALL_MS` 30000 -> 5000 (bot's proven value). The app polls
  REQ_STATE every 2 s, so 5 s is safe; it releases Wi-Fi quickly after a dead
  attach.
- `FW_VERSION` 1.0.17. Gates PASS, compile EXIT=0 (core 4.0.0, huge_app), app
  bin `build_out_1017/Genum_BALANCE_BOT.ino.bin` (1,948,576 B, sha256
  `23b9b992997a52eafb757e68e2c9d8a029fe137414e6e16b5dc58777a50cad92`).
- NOT flashed: COM port was absent after the live test (bot USB unplugged/browned
  out). Flash app-only at `0x10000` when USB returns, then retry BT and Wi-Fi.
