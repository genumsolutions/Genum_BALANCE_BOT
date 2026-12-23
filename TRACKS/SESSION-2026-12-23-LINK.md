# SESSION 2026-12-23 — connection switching + boot router join (FW 1.0.11-1.0.13)

## Owner report
1. Bluetooth connect/disconnect repeated worked; own-hotspot connect/disconnect
   repeated worked.
2. After disconnecting Wi-Fi and connecting Bluetooth, the app showed
   "already attempting to connect to the device" and did not connect; the second
   try connected. Same after a Bluetooth disconnect -> Bluetooth again.
3. After disconnecting Bluetooth and connecting the hotspot, the phone said
   "unable to connect to BalanceBot_WiFi", then Wi-Fi did not connect.
4. Bot did not join the external router on power-up and fell back to its own
   hotspot; switching to the router in the same session worked.
5. Bluetooth sometimes needs 2 attempts ("already attempting" on the first).

## Root causes
- **Boot router join skipped with Bluetooth on** — `armBootAutoJoin()` returned
  early when `btEnabled_` (`boot auto-join skipped - Bluetooth enabled
  (AP+STA+BT starves the heap)`). Same-session switch worked because BT is
  parked during that join. (Fixed in 1.0.13: the skip is removed; the boot
  join runs while BT is held by `bootJoinBusy()`.)
- **Bluetooth left stopped after a Wi-Fi drop** — the LINK;DROP handler only
  re-advertised BT when dropping BT. After a Wi-Fi drop the app dialled while
  the car was off-air, the phone's native connect stayed in flight, and the
  next dial got ALREADY_CONNECTING. (1.0.11: re-advertise after any drop;
  retry 500 ms; un-park BT at once on Wi-Fi drop.)
- **Wi-Fi re-init race** — `WiFi.mode(WIFI_OFF)` -> `WiFi.mode(WIFI_AP_STA)`
  re-init logged `netstack cb reg failed with 12308` (ESP_ERR_WIFI_STOP_STATE).
  (1.0.11: 200 ms after OFF, 100 ms before AP_STA.)
- **App wait shorter than the native connect timeout** — `dialWaitingForNative`
  waited 8 x 900 ms (~7 s); Android's RFCOMM connect can stay in flight ~12 s,
  so the retries ran out before the native attempt settled. (Apps: 22 x 900 ms
  and `DISCONNECT_SETTLE_MS` 600 -> 1200 ms.)
- **App fix did not reach the phone** — the OTA publish failed at `expo-doctor`
  (patch version mismatches: expo-linking 58.0.18, expo-splash-screen 58.0.16,
  expo-updates 58.0.25, expo 58.1.5).

## Changes
- Bot `Genum_BALANCE_BOT.ino`: re-advertise BT on `droppingBt || droppingWifi`
  (200 ms), `BT_BEGIN_RETRY_MS` 2000 -> 500, clear `btParked` immediately when
  nothing is live (Wi-Fi radio still waits the hold).
- Bot `WebServerComm.h`: `LINK_OWNER_HOLD_MS` 250 -> 2000 ms.
- Bot `WebServerComm.cpp`: delays around Wi-Fi stop/start; removed the
  `btEnabled_` early return in `armBootAutoJoin()` (1.0.13).
- Bot `Config.h`: `FW_VERSION` 1.0.10 -> 1.0.11 -> 1.0.12 -> 1.0.13.
- Apps (Remote + Pro, `sppService.ts` byte-identical): ALREADY_CONNECTING wait
  22 x 900 ms; `DISCONNECT_SETTLE_MS` 1200.
- Apps `package.json`/lock: bumped Expo patch packages to satisfy expo-doctor
  1.21.9.
- Website: fallback identity test now checks distinct `packageId`/`apkUrl`
  (the original and remote apps are versioned in lockstep, both 6.0.26/156);
  db-contract walk timeout 30 s.

## Evidence
- Firmware contract: 0 failures; webpage JS: PASS.
- 1.0.12 flashed app-only at 0x10000 on COM5 (hash verified); boot
  `FW_VERSION=1.0.12`.
- Device test (1.0.12): repeated BT and own-hotspot reconnect cycles worked;
  first BT connect after a Wi-Fi drop still failed with "already attempting" on
  the phone (old JS bundle — OTA had not published yet).
- 1.0.13 compiled (59% flash, 24% RAM), committed and pushed (`b4178d5`);
  **NOT flashed** (no COM port at end of session).
- CI after fixes: website CI 270939b green; Pro CI 6354a79 green, Release APK
  + Android compile green; Remote Release APK 0dd3164 green; OTA Only green
  for both.

## Open device tests
1. Flash 1.0.13 (app-only at 0x10000, MAC 3c:e9:0e:41:d8:fc) and confirm the
   car joins the remembered router on power-up with BT enabled.
2. Confirm the free state on the router (AP+STA+BT) does not stall DHCP or SPP
   pairing; if it does, park the own AP while STA is joined.
3. Once the phone has the OTA bundle (6.0.26), confirm the first BT connect
   after a Wi-Fi drop succeeds without "already attempting".
