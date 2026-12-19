# Plan — 2026-12-13 connection round

Firmware 3.0.17 was flashed and tested on the device. This file is the record for
this round: the owner's words, the evidence, the phase plan, the results.

## 1. The owner's request (as given)

1. "the both method will be open to connect only when the car is not connecting
   to any device. As soon as the Bluetooth connects the Wi-Fi should be totally
   turned off, and when Wi-Fi is connected the Bluetooth should be totally turned
   off, and again when no connection is made with the car the car should again
   show both methods for initial connecting."
2. "the connectivity tab of the remote screen … is not proper — re-session those
   things as you see fit and simplify everything and build from the start
   according to the above connection sequence, and for the Wi-Fi too while adding
   and switching between the Wi-Fi networks."
3. "the reconnecting screen should show the proper data about which method and
   networks to connect and then only confirm, not just show the same reconnect
   message for every connection break or off."
4. "when setting the car to start from the external router … the car is not
   connecting to that router the first time, but if Bluetooth is connected first
   then disconnected the car connects to that external router too."
5. "the car is responding too slow and lagging, and the motors and the servo are
   also not working in parallel in the app and the car, and the commands are not
   executed properly — resolve this at the last."

Other results the owner gave: "everything else seems to solve; the Bluetooth and
the Wi-Fi is switching and reconnecting properly."

## 2. What the car actually does now (serial evidence)

`organize/logs/2wd-device-test-2026-12-13-e.log`:

```
[WIFI] API frozen: free=27104 < floor=29000 (beacon only until heap returns)
[LINK] BT live - HTTP/WS/mDNS parked, beacon kept (free=27760)
[BT] stopped
[LINK] Wi-Fi owns the link - Bluetooth parked until disconnect (free=118676)
[WIFI] API resumed: free=110944
[LINK] serving restored - page/WS back up (free=110944)
```

- With Bluetooth advertising or connected, free heap is about 27 KB. The web
  floor is 29 KB, so the web layer freezes and unfreezes in a loop.
- `arbitrateLinkOwnership()` (`.ino`) already parks the other transport, but it
  parks the *serving layer*, not the **radio**. The radio and its heap stay up.
- So a first Wi-Fi connect on the router lands on a parked web layer and reports
  "the car did not answer at that address". After a Bluetooth visit the
  Bluetooth stack is stopped, heap rises to ~110 KB, and the same Wi-Fi connect
  works. Report 4 and report 5 have this one root cause.

## 3. Phases

Each phase is one build, one flash, one set of rows. Nothing else changes in the
same flash, so a failure names its own cause.

### Phase 1 — one radio on at a time (reports 1, 4, 5)

Firmware. `Genum_2WD1M_CAR_NEW.ino` `arbitrateLinkOwnership()`,
`WebServerComm.cpp` `suspendAP()/resumeAP()`, `BluetoothComm`.

- Bluetooth owns the link ⇒ Wi-Fi radio OFF (`WiFi.mode(WIFI_OFF)`), not parked.
  The beacon, the station join and the web layer all go down. ~110 KB free.
- Wi-Fi owns the link (page WebSocket client, or the station is serving) ⇒
  Bluetooth stopped (`btComm.stop()`), stack released.
- No link for `LINK_OWNER_HOLD_MS` ⇒ both radios back, both methods offered.
- Delete the heap-driven freeze/unfreeze branch in `WebServerComm::handle()`.
  It was the flapping above; with one radio at a time the heap no longer needs
  it. Keep the brownout detector untouched.
- Acceptance: one and only one radio on while a link is up; no `API frozen`
  lines in a 10-minute idle log; first Wi-Fi connect on a router answers.

### Phase 2 — the router joins on the first attempt (report 4)

Firmware. `WIFICFG` boot path (`WebServerComm::loadStoredWifi`, the boot
"is it in range" check).

- Today: a pre-scan runs while the softAP owns the radio, the scan sees nothing,
  the car stays on its own hotspot ("not in range").
- Change: join directly (`WiFi.begin`), with a bounded retry, and only fall back
  to the hotspot when the retries fail. Report the real status in `STATE`.
- Acceptance: cold boot with a saved router joins it with no Bluetooth visit.

### Phase 3 — the reconnect card tells the truth (report 3)

Both apps. `components/tools/linkPrompt.ts` + `screens/RemoteControlScreen.tsx`.

- Add the network to the card: the phone's SSID and the car's SSID, plus the
  method and the last address. Title stays one line; body one sentence.
- Reason-specific copy: car reset (boot counter changed), link lost, car not
  answering — three cases, not one.
- Acceptance: the card names the method, the network and the cause; a reset and
  a plain drop read differently.

### Phase 4 — Connectivity tab, rebuilt and simplified (report 2)

Both apps. `components/tools/connection/ConnectionSection.tsx` and the screen's
tab shell.

- One list of networks. One action per row: connect, switch, or add.
- Both methods offered only while nothing is connected (matches Phase 1).
- Add or switch a Wi-Fi network from the same list; the car's own hotspot is a
  row like any other.
- Delete duplicated hint text and the parallel "Find my car" path.
- Acceptance: add a network, switch to it, and return to the hotspot using only
  this tab. One hint per row.

### Phase 5 — lag and parallel servo + motor (report 5)

Firmware, last. Measure first, then change:

- Log a timestamp on command receipt and on motor/servo apply. The gap is the
  lag number.
- The suspects: `ws.loop()`'s 5 s partial-frame timeout inside `loop()`, the
  freeze/unfreeze churn (gone after Phase 1), and drive state that is only
  re-applied when a command arrives.
- Target: command to motion under 100 ms, servo and motor in the same pass.
- Acceptance: numbers recorded here, plus the owner's feel test.

### Phase 6 — flash 3.0.18 and run the whole device table

Record every row in `TRACKS/DEVICE-TESTS.md` and in section 5 here.

## 4. Rules for this round

- One phase per flash. A flash gets a new `FW_VERSION`.
- The owner tests; this file holds the verdicts. No PASS without the owner.
- The brownout detector is never disabled.
- A row that restarts the car mid-test does not count.

## 5. Results

| Row | Test | Owner result | Date |
|-----|------|--------------|------|
| R1 | BT/Wi-Fi switch and reconnect | PASS | 2026-12-13 |
| R2 | one radio on at a time | 3.0.18 flashed and verified 2026-12-13 (USB back, `Hash of data verified`); device test with the owner waiting | 2026-12-13 |
| R3 | reconnect card names method and network | code done in both apps, needs a build | |
| R4 | Connectivity tab add/switch network | tab rebuilt in both apps (see 5.1); needs an app build on the phone | 2026-12-13 |
| R5 | first join of an external router | FAIL first try; PASS after a Bluetooth visit | 2026-12-13 |
| R6 | lag, servo and motor together | FAIL | 2026-12-13 |

### 5.1 Phase 1 flash (3.0.18) — evidence from the car

Flash 2026-12-13 16:5x, port COM4, `esptool write_flash 0x10000`:
`Wrote 1844144 bytes ... Hash of data verified.`

Passive log `organize/logs/2wd-3.0.18-phase1.log` (logger started after the
reset, so the first boot lines are missing):

```
WiFi connected, IP: 192.168.1.230      <- joined the saved router on boot
[LINK] no live client - both methods open again (free=115104)
[HEAPW] bt-stack free=22056 max=11252
[POWER] Bluetooth advertising (both transports on)
[EV] LINK-UP boot=10 ms=10199 heap=21664 phase='bt
[HEAPW] both-links free=20900 max=11252
[HEAP] status broadcast deferred (free=18780, floor=20000)
[HEAP] status broadcast resumed (free=21268)
```

- No `[WIFI] API frozen` line at all. The old loop (freeze < 29000, resume
  > 30000) is gone from the code, so it cannot come back.
- The car reached its router on this boot with no Bluetooth visit. One boot is
  not proof for R5; the owner's cold-boot test decides it.
- Idle state is correct: both radios open, ~21 KB free, status broadcast slowed
  for 22 s by its own heap guard and then resumed.

### 5.2 Phase 4 — Connectivity tab rebuilt (both apps)

Commit `feat(connectivity): one link at a time` in `genumsolutions-app` and
`genumsolutions-remote`.

- The tab has two states only. With no link: both method cards (Bluetooth and
  Wi-Fi) and the network manager, dimmed with one line that says it needs a
  link. With a link: one live card (method, network, address, "the other radio
  is off, disconnect to offer both again") and the manager, which stays the one
  place to switch, add, edit or forget a network.
- Deleted the read-only "Added networks" list: it showed the same routers the
  manager list shows.
- The paired-Bluetooth list renders only while nothing is connected.
- Checks: `tsc --noEmit` exit 0 in both apps; connection tests 224/224 (app)
  and 218/218 (remote) pass.
- Not checked: the rendered screen. There is no Android build on this laptop,
  so the owner must install a build to see it.
