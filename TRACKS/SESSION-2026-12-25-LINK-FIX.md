# SESSION 2026-12-25 — FW 2.0.0 connection switching fixes + open backlog

## Owner reports this session
1. BT connects/disconnects fine. Own hotspot cannot connect after BT disconnect until power restart.
2. BT reconnect is slow after a BT/Wi-Fi switch.
3. After disconnecting Bluetooth, phone says "unable to connect to BalanceBot_WiFi"; the AP
   briefly associates then drops even when no BT hard-restart happens.
4. Broad directive: the base/reference project is the last stable `Genum_2WD1M_CAR`.
   Keep its connection switching complete. Add phone hotspot support end-to-end.
   App must dim/limit/highlight methods when Wi-Fi is in use, with no duplicate connect
   attempts or residue. Restore the balance bot AUTO-mode display. Keep the OLED mirror and
   ESP remote. Update RESUME/SESSION/prompt and root ecosystem/CI-CD. Clean the bot project.

## Root cause found from serial log
- `build_out_2000` (FW 2.0.0) was a merge of the 2WD1M donor code but it LOST the balance-bot
  1.0.11–1.0.15 connection fixes. Log showed the re-init race:
  `E wifi_init_default: netstack cb reg failed with 12308` on every `WiFi.mode(WIFI_OFF)`,
  then `[WIFI] AP station joined` immediately followed by `[WIFI] AP station left`.
- `SESSION-2026-12-23-LINK.md` already implemented the fix: 200 ms after `WIFI_OFF`,
  100 ms before `WIFI_AP_STA`, one driver bring-up only (no second `resumeAP()`), `WiFi.setSleep(false)`.

## Source changes in this session (uncommitted, not pushed)
- `Genum_BALANCE_BOT.ino`
  - BT watchdog: reset `btEverConnected`/`btLastConnectedOkMs` on deliberate BT stop
    (Wi-Fi owns link, or BT transport OFF).
  - BT watchdog: do not hard-restart BT while Wi-Fi is in use
    (`hasWsClients() || apStationCount() > 0`).
  - `BT_BEGIN_RETRY_MS` 2000 -> 500 ms (faster BT re-advertise).
- `WebServerComm.cpp`
  - `radioOffForBt()`: `delay(200)` after `WiFi.mode(WIFI_OFF)`.
  - `radioOnAfterBt()`: `delay(100)`, `WiFi.setSleep(false)`, single `WiFi.mode(WIFI_AP_STA)`
    + `startOwnAP()`, clear `apSuspended_`, open server/ws directly (no second `resumeAP()`),
    clear `pendingRejoin_` when nothing owed.
- Flash scripts updated to D drive paths:
  - `flash-balance-bot.sh`: `build_out_2000` binary, MAC default `3c:e9:0e:41:d8:fc`.
  - `tools/flash-clean.sh`: D `arduino-cli`, D `esptool`, `ARDUINO_DATA_DIR=/d/DevCache/Arduino15`.

## Build / flash state
- Incremental build on `build_out_2000`: exit 0, 1,925,088 bytes, 17:24.
- Contract gate: 0 failures. Webpage JS gate: PASS.
- Flash of the 17:24 binary is PENDING: COM5 disappeared when the owner disconnected the bot.
- Do NOT push the bot repo until the owner says everything is stable.

## Open backlog (from owner's P-07 directive)
1. **Phone hotspot** — grep/compare the apps' Phone Hotspot mode; the car must accept the phone
   hotspot as a STA like a router (stored/one-shot credentials), and the app must finish the
   connect/verify path cleanly.
2. **App Wi-Fi-use state** — when Wi-Fi is the active link, disable/dim/highlight the other
   method in Remote + Pro (ConnectivityTab is byte-identical); no duplicate connect attempts,
   no stale "connecting" residue; single source of truth from car state.
3. **AUTO display** — compare the previous balance-bot AUTO UI/OLED with the merged 2.0.0;
   restore the missing AUTO readout in app + OLED mirror.
4. **OLED mirror + ESP remote** — verify they still work after 2.0.0 merge.
5. **Docs** — this file, `RESUME.md`, `prompt/2026-12-25.md`; root ecosystem + CI/CD docs.
6. **Cleanup** — remove stale build/donor leftovers in `Genum_BALANCE_BOT` only after owner confirms.

## Next move when the bot reconnects
- Confirm COM port, MAC `3c:e9:0e:41:d8:fc`, flash `build_out_2000/Genum_BALANCE_BOT.ino.bin`
  app-only at `0x10000`, verify hash, restart passive serial monitor, test BT -> Wi-Fi switching.

---

## 2026-12-25 evening — FW 2.0.1 device result + FW 2.0.2 different approach

### Owner report on 2.0.1
- After Bluetooth disconnects, the phone still cannot connect to
  `BalanceBot_WiFi` ("unable to connect to BalanceBot_WiFi").
- Owner: the same switching works properly on `Genum_2WD1M_CAR` (reference)
  and `Genum_4WD4M_CAR`. Previous patching did not fix the bot. Owner asked
  for a **different approach**, a brief for another AI, and full docs/TODO.

### Observed in the 2.0.1 serial log (`organize/logs/bot-serial-201b-2026-12-25.log`)
- BT connect -> `own AP parked` -> `Wi-Fi radio OFF` -> `spp-connected`
  (expected).
- BT drop -> AP + DHCP come back cleanly: `[DHCPS] ap-up dhcps=STARTED
  err=0 ip=192.168.245.1`, `Own AP active: BalanceBot_WiFi`,
  `[LINK] Wi-Fi radio ON`.
- Then BT attaches again right away (`[MDNS] stopped` -> `own AP parked` ->
  `Wi-Fi radio OFF` -> `spp-connected`). The cycle repeated 3x at ~17 s
  intervals: `WIFICFG;…?` queries + `TIME` x2 -> both disconnect acks -> AP
  back -> BT re-attached -> radio OFF.
- No `[WIFI] AP station joined` / `[DHCPS] client got IP` line appeared: the
  phone never associated during the capture. AP is only up a short time
  before BT takes the link back.
- mDNS task fails while BT owns the link (`create_task_with_caps(302)`), and
  `[RADIO] step deferred: low heap (free=26052 floor=32000)`; both-links heap
  23772. These are known heap limits; mDNS is not required for the AP.

### Different approach in FW 2.0.2 (local, not pushed)
- `radioOffForBt()` / `radioOnAfterBt()` in `WebServerComm.cpp` now match
  `Genum_2WD1M_CAR` line for line. Removed the bot-only edits that the
  reference does not have: `delay(200)` after `WIFI_OFF`, `delay(100)` before
  `WIFI_AP_STA`, `WiFi.setSleep(false)` in the restore, manual server/WS
  reopen instead of `resumeAP()`, early `pendingRejoin_ = false`, and the
  `WiFi.disconnect(false,false)` replacement of `WiFi.begin()`.
- Removed the explicit `esp_netif_dhcps_start()` block from `startOwnAP()`.
- Kept trace only: `[DHCPS]` AP/DHCP/station state, `[AP] station left
  reason=…`, `[DHCPS] client got IP …` (`BOT_DHCP_TRACE 1`).
- `Config.h`: `FW_VERSION "2.0.2"`.
- Still bot-only from earlier today (left as-is): BT watchdog reset on
  deliberate BT stop; no BT restart while `hasWsClients() ||
  apStationCount() > 0`; `BT_BEGIN_RETRY_MS` 500 ms.

### Device test on 2.0.2 — PASSED (2026-12-25 ~20:49–20:52, COM5 live log)
Log: `organize/logs/bot-serial-202-live-2026-12-25.log`.
- 20:49:28 BT app connected (`[HEAPW] spp-connected`), app queried WIFICFG ×4 + TIME.
- 20:49:36 app disconnect acknowledged (Wi-Fi + BT); own AP re-opened; switch
  deferred on low heap (free=24864 floor 32000).
- 20:49:41 `[BT] stopped`; Wi-Fi owns the link; BT stayed parked (no spp
  re-attach). Rejoin mode-AP, `[DHCPS] ap-up dhcps=STARTED ip=192.168.245.1`.
- 20:49:49–20:50:38 STA retried the saved router (out of range), gave up,
  AP-only mode.
- **20:52:11 `[DHCPS] station-join` + `[WIFI] AP station joined` (free=121908);
  20:52:12 `[DHCPS] client got IP 192.168.245.2 heap=120400`.** First own-
  hotspot join captured on 2.0.2. The phone joined the AP.
- 20:52:19 app page loaded (`page-served`, WIFICFG/TIME commands).
- 20:52:29 `FACTORY;RESET` sent from the app; bot cleared `botcfg`, restarted
  (SW_CPU_RESET, boot=2), back on FW 2.0.2, own AP active 192.168.245.1, no
  saved router, both-links heap 27192. Expected: FACTORY;RESET is the wipe
  (invariant 19). Saved routers are now cleared.
- Result: the BT -> own hotspot switch works on 2.0.2. One capture only; repeat
  the test on the router/phone-hotspot paths later (P-07).

### Earlier hypothesis (not needed for the own-AP join; still open for later)
- The app can re-attach Bluetooth before the phone finishes joining the AP
  (BT handoff retry), and the firmware turns the whole Wi-Fi radio off on any
  SPP attach. On 2.0.2 this did not happen in the captured test. Candidate
  hardening for later: short BT ownership hold-out after an app
  `LINK;DROP;BT`, or keeping the driver up while BT serves.

### Build / flash state (2.0.2)
- Build: `build_out_2000`, EXIT=0, sketch 1,925,666 B, bin 1,925,824 B (20:19),
  log `organize/logs/bot-compile-202-2026-12-25.log`.
- Gates: contract 0 failures, webpage JS PASS.
- Flashed app-only at `0x10000` on COM5, MAC `3c:e9:0e:41:d8:fc` confirmed,
  115.5 s, `Hash of data verified` (`organize/logs/bot-flash-202-2026-12-25.log`).
- Boot capture `organize/logs/bot-boot-202-2026-12-25.log`: `FW_VERSION=2.0.2`,
  own AP `BalanceBot_WiFi` / 192.168.245.1, DHCP STARTED, BT up, router not in
  range, both-links heap 27680. Previous boot: reset reason BROWNOUT (boot #33,
  before this flash), heap min 21020.
- Live capture `organize/logs/bot-serial-202-live-2026-12-25.log` (monitor
  restarted 20:49, PID 17908, 7200 s): shows the 2.0.2 device test — own AP
  join + DHCP lease OK at 20:52:11–12, then FACTORY;RESET at 20:52:29.
