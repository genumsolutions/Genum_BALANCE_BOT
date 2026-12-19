# DEVICE-TESTS — Genum_2WD1M_CAR_NEW

> Owner-at-the-bench sheets. Test order per standing rule: physical remote first — EXCEPT this
> car, until O-3 (remote pairing update for `2WD1M Car`) lands → app-first for round 1.

## Failure habit (owner rule, 2026-12-15, for every next session)

If a step fails in between (build tool missing, wrong port, old file,
hash mismatch, gate failure, push failure), do these things in order:

1. Stop. Do not flash or push any file you are not sure about.
2. Say the failure plainly to the owner: what step, what error text.
3. Check only the facts: board MAC, COM port, file time and size,
   version string inside the file. Facts beat memory.
4. Fix the cause in the smallest way. Examples from 2026-12-15:
   arduino-cli was not on PATH (found at C:/project/.tools), the old
   .build app file was from Dec 14 before the fix (rebuilt fresh),
   the clean-flash script erases routers (used app-only flash instead).
5. Re-run only the failed step. Read the full result. Check exit code.
6. Write the failure and the fix in this log and in the car changelog.
7. Never hide a failure. Never say a test passed unless you saw it pass.
8. If the same step fails twice, stop and ask the owner. Do not loop.

## 2026-12-16 3.0.26 — control fixes on 3.0.23 base, FLASHED 14:24, FROZE ON CONNECT, REVERTED to 3.0.23

> Built 2026-12-16 with the same core 4.0.0 / huge_app as the verified 3.0.23
> image. Source = 3.0.23 + re-applied reviewed control fixes (page signed
> SPD/SERVO, 50 ms timers, latest-wins queue, per-client lock). Radio/BT code
> unchanged. Full analysis: `TRACKS/ANALYSIS-2026-12-16-2WD1M.md`.

- Build: webpage JS gate PASS; firmware contract gate 0 failures;
  `arduino-cli` compile exit 0 (core 4.0.0, `esp32:esp32:esp32:
  PartitionScheme=huge_app`); sketch 1,917,434 B (60%), global vars 81,504 B
  (24%); bin 1,917,584 B, sha256
  `e5fca71d09343e3c7ac4a92e7e84b4769e5479555c9b7ee2f556778fcbff78f8`,
  contains `3.0.26`. Image saved in `organize/builds/2wd-3026/`.
  Logs: `organize/logs/2wd-compile-3026.log`,
  `2wd-webpage-check-3026.log`, `2wd-contract-check-3026.log`.
- Rollback image 3.0.23 untouched: `organize/builds/2wd/`
  (sha256 `d4d134a4...`, 1,847,056 B).
- Flash attempt 2026-12-16 ~13:35 failed: COM3 gone, no COM port listed
  (car unplugged after the C: -> D: file move). Nothing was written then.
- **Flashed 2026-12-16 14:24 (COM3, owner connected the car):** MAC
  `08:f9:e0:e3:75:58` confirmed, app-only at 0x10000, wrote 1,917,584 bytes
  (1,254,819 compressed) in 112.1 s, `Hash of data verified`, exit 0. Log
  `organize/logs/2wd-flash-3026-2026-12-16.log`.
- **Boot after flash (clean):** `organize/logs/2wd-boot-2026-12-16.log` (3.0.23
  boot kept as `2wd-boot-3023-2026-12-16.log`): mode 2WD1M (kept, saved
  mode OBS_US not live), speed restored 230, own AP `2WD1MCar_WiFi` up,
  router joined at 192.168.1.230, BT up at 10.3 s, servo D27 ready, no
  panic/BOD in this boot. Boot record before it: crash #96 reason PANIC
  (lastphase '', heap 188084) - not from this boot, see below.
- Passive serial monitor started 14:26 (re-started 14:30 for 30 min) ->
  `organize/logs/2wd-serial-3026-2026-12-16.log`. Owner bench test can run
  with it (it does not reset or send).
- **RESULT 14:30 — FAIL: car froze when the owner tried to connect.** Log
  shows only four lines: `[MDNS] stopped`, `[LINK] own AP parked - Bluetooth
  owns the link (free=29548)`, `[LINK] Wi-Fi radio OFF - Bluetooth owns the
  link (free=65468)`, `[HEAPW] spp-connected free=65468`. Same second as the
  3.0.25 failure, no `timeout when WiFi un-init` line, then the log stayed
  silent (monitor kept recording until 14:48). The radio/BT code in 3.0.26
  was identical to 3.0.23; the freeze came with the control-layer changes
  in the build anyway. Not diagnosed further.
- **Rollback 2026-12-16 14:50:** owner asked to go back to the last stable
  version. Repo code files restored to tag `v3.0.23` (diff 0; commits kept,
  no history rewrite). Flashed `organize/builds/2wd/Genum_2WD1M_CAR_NEW.ino.bin`
  (sha256 `d4d134a4...`, 1,847,056 B) on COM3 after MAC check: 1,847,056 B
  written, `Hash of data verified`, exit 0. Log
  `organize/logs/2wd-flash-3023-r2-2026-12-16.log`. 3.0.26 image stays in
  `organize/builds/2wd-3026/` for reference only.
- **Boot after rollback (clean):** `organize/logs/2wd-boot-2026-12-16.log`
  (3.0.26 boot kept as `2wd-boot-3026-2026-12-16.log`): mode 2WD1M, speed
  restored 230, own AP `2WD1MCar_WiFi` up, router joined at 192.168.1.230,
  BT up at 10.3 s, servo ready, heap both-links 20,664. Prior record: crash
  #97 reason PANIC lastphase '' heap 188084 (this is the freeze from the
  3.0.26 connect test), so the freeze is a confirmed PANIC. No panic or BOD
  in this boot.
- [ ] **3.0.26-2 Connections.** FAIL 14:30 (freeze on BT connect). Other rows
  not reached.
- Bench plan: rows below. Flash app-only at 0x10000, MAC `08:f9:e0:e3:75:58`,
  wheels up, full pack, USB serial log on COM3. Connections FIRST.

- [ ] **3.0.26-1 Boot clean.** Mode 2WD1M, own AP up, router join, BT up,
  servo ready; no PANIC, no BOD.
- [ ] **3.0.26-2 Connections.** Own hotspot page opens; external router page
  works; Bluetooth app connects; switch between them 2-3 times. Serial: no
  `timeout when WiFi un-init` line; no freeze/restart.
- [ ] **3.0.26-3 Page drive + steer together.** Hold FWD, press and hold LFT
  or RHT: steering turns AND motor keeps running. Release steering: servo
  centres, motor keeps running. Release throttle: motor stops. Same for
  reverse.
- [ ] **3.0.26-4 One-control lock.** Page drives; app D-pad is ignored and
  OLED shows "Cmd Ignored (other control)". Stop the page; app then drives.
  Reverse order also works.
- [ ] **3.0.26-5 App drive/steer feel.** Hold app pad; release -> car stops
  promptly. Fast repeated taps -> no lag, no stuck running.
- [ ] **3.0.26-6 Steering-centre button.** Page steering centre pad sends
  SERVO90 only: car does not stop moving when steering centres.
- [ ] **3.0.26-7 Long app drive + steer (300 s) with serial.** No BROWNOUT =
  306-5 pass. Any `BROWNOUT` line = 306-5 still open (power fix needed).
- [ ] **3.0.26-8 Rollback ready.** If connections fail on 3.0.26, re-flash
  `organize/builds/2wd/Genum_2WD1M_CAR_NEW.ino.bin` (3.0.23) and revert the
  3.0.26 commit.

## 2026-12-16 live serial capture — BT connect crash (PANIC) + brownouts

> Serial monitor on COM3 (passive, no reset), log
> `organize/logs/2wd-serial-2026-12-16.log`. Owner connected by Bluetooth;
> the car froze. Re-flashed 3.0.25 earlier the same day (hash verified).
> ELF sha256 starts `cf001ff9d` and matches the flashed `.build` ELF.

- 11:21:31 BT attached: own AP parked, Wi-Fi radio OFF, `spp-connected`
  (heap 65436). Same second the Wi-Fi driver printed
  `E (86797) wifi:timeout when WiFi un-init, type=13`.
- 11:22:24 Core 0 PANIC `LoadProhibited` (EXCVADDR 0x2c). Backtrace
  (addr2line, same ELF): `ieee80211_hostap_attach` <- `wifi_softap_start`
  <- `_do_wifi_start` <- `wifi_start_process` <- `ieee80211_ioctl_process`
  <- `ppTask`. It is the Wi-Fi driver task starting the AP on a torn-down
  driver. Crash #85, reason PANIC, phase 'cmd'. Car rebooted at 11:22:26.
- Then two BROWNOUT resets: 11:23:15 crash #86 (phase 'web', uptime 49 s)
  and 11:23:53 crash #87 (phase 'oled', uptime 37 s), each with
  `E BOD: Brownout detector was triggered`. Both links were idle/up at
  ~25 kB free heap; the pack may be low. 306-5 stays OPEN.
- Earlier boot record this session: crash #84 reason INTERRUPT_WDT (the
  earlier freeze from a Wi-Fi connect).
- Brownout loop continued with no client connected: #88 at 11:27:16 (phase
  'cmd', 203 s uptime) and #89 at 11:28:07 (phase 'web', 50 s). Boots 193..198,
  about 40-50 s between BOD resets while both links idle at ~25 kB free
  heap. Owner also reports freeze/restart on Wi-Fi and Bluetooth connects.
  Charge the pack and treat this as 306-5 power until proven otherwise.
- Not fixed. Owner bench rows 3.0.25-1..5 stay unchecked. Next: fix the
  BT-link Wi-Fi-off/un-init path (radioOffForBt/radioOnAfterBt) and
  re-check 306-5 power.
- **2026-12-16 rollback to 3.0.23:** owner chose the previous working
  build. Flashed `organize/builds/2wd/Genum_2WD1M_CAR_NEW.ino.bin`
  (sha256 `d4d134a4...`) on COM3, MAC confirmed, hash verified, clean boot
  (BROWNOUT record, crash count 93 at the time). Repo main reverted the
  3.0.24 and 3.0.25 code commits back to the 3.0.23 code (backup branch
  `backup-3.0.25-pre-rollback` keeps the old commits). **Owner test on
  3.0.23 (report 2026-12-16): external router works, Bluetooth works,
  own hotspot works, everything as before -> PASS.** Motor/servo fix and
  306-5 rail fault remain open; work continues from 3.0.23.

## 2026-12-15 3.0.25 fixes — FLASHED, bench test pending

> Owner report on 3.0.24: car page forward stops when steering is pressed and
> vice versa; app D-pads are not locked while the page drives; app steering
> while driving is slow, all commands lag and keep running after release;
> long app drive+steer commands restart the car. Root causes found in code:
> page sent F/B/S instead of signed SPD/SERVO state; app and page over Wi-Fi
> shared one firmware source so the lock could not tell them apart; 8-slot
> web queue drained one line/loop and dropped the newest stop behind 66/s
> commands; servo slew limit at 60% duty (unchanged, safety).

- **Fixes in 3.0.25 (owner approved 2026-12-15):**
  - Page throttle sends `SPD<speed>` / `SPD-<speed>`; throttle release sends
    `SPD0`; steering release and steering centre button send `SERVO90`;
    throttle STOP sends `S`. Page keeps its 50 ms timers.
  - Firmware maps legacy `F`/`B` to the same signed 2WD1M handler; `S` is
    full stop (motor stop + servo centre). One drive state for both controls.
  - Web queue: latest-wins per client for `SPD` and `SERVO`; full stop purges
    queued drive/steer lines and is never dropped; drain up to 8 lines per
    loop; drive/steer/# WS acks skipped.
  - One-control lock is per transport + client (WS client id, HTTP sentinel,
    BT 0xFF). Stop always passes; trim/steer edits by the other control are
    ignored.
  - App (Pro 5.2.16/118, Remote 5.3.16/129): 2WD1M 100 ms hold per lane,
    500 ms keepalive, latest-value coalescing, stop cancels pending timers.
  - Connection method, motor ramp, servo slew and brownout detection are
    unchanged. 306-5 stays open.
- **Build facts (core 4.0.0, huge_app):** build exit 0; sketch 1,917,498 B
  (60%); bin 1,917,648 B sha256 `886110572be8d7feda34fd9730f6996cfdda2310ba3355319ff53b1090b05839`;
  contract 0 failures; webpage JS PASS; syntax 20/20.
- **Flashed 2026-12-15 (COM5):** first attempt found no COM port; the car
  then appeared on COM5. MAC `08:f9:e0:e3:75:58` confirmed, app-only at
  0x10000, 114.1 s, `Hash of data verified`, exit 0. Boot read: `boot=150
  crash=54` (unchanged); displayed BROWNOUT #54 is the old RTC record.
  Mode 2WD1M restored, speed 230, own AP and Bluetooth up. Logs:
  `organize/logs/2wd-flash-3025-2026-12-15.log`,
  `organize/logs/2wd-boot-3025-2026-12-15.log`. The rows below still need
  owner bench testing; do not mark them passed until seen.
- [ ] **3.0.25-1 — page forward + steering together.** Hold FWD and press
      LFT/RGT: forward keeps running while steering moves. Release steering:
      servo centres, motor keeps running. Release throttle: motor stops only.
      PASS/FAIL: pending.
- [ ] **3.0.25-2 — page steering centre button.** Hold FWD, tap steering STOP:
      servo centres, motor keeps running. PASS/FAIL: pending.
- [ ] **3.0.25-3 — lock between page and app.** Drive from app; press page
      forward/steer: ignored, OLED shows other control. Stop S / SPD0 frees
      it. Drive from page; app D-pads ignored. PASS/FAIL: pending.
- [ ] **3.0.25-4 — app drive + steer for 10 s.** Steering moves promptly,
      no command lag, release both: car stops at once and stays stopped.
      PASS/FAIL: pending.
- [ ] **3.0.25-5 — long app drive + steer restart check.** Tethered log: note
      boot/crash count before and after; if it restarts, record reset reason
      and crash record (BROWNOUT vs WDT). PASS/FAIL: pending.

## 2026-12-15 connected-car check — 3.0.24 confirmed, new BROWNOUT evidence (306-5 open)

- Owner connected the 2WD car on COM3 (USB-SERIAL CH340) on 2026-12-15.
- Board identity: esptool connected on COM3, ESP32 MAC `08:f9:e0:e3:75:58`
  (the 2WD1M board), boot banner `Restored mode=2WD1M`.
- Flashed image check: read-only app partition at 0x10000 (1,900,544 bytes),
  the image contains `3.0.24`; log `organize/logs/2wd-app-read-2026-12-15.log`.
  (First try at 460800 baud failed: "Unable to verify flash chip
  connection"; retry at 115200 succeeded, exit 0.)
- Two RTS resets: `boot=142 crash=54` and `boot=143 crash=54`; the crash
  counter did not rise on reset. **But the last fault record is
  `reason=BROWNOUT`, task `loopTask`, `rtc: marks=0 phase='' heap=109688
  minHeap=11968 atMs=533916`.** At the 3.0.24 flash earlier crash was 44;
  now it is 54 = **10 new fault resets since the flash**, so the brownout
  fault is still real. Rail test 306-5 stays OPEN. Do not disable brownout.
  Logs: `organize/logs/boot-com3-now.log`, `boot-com3-reset2.log`.
- The car was on its own AP (`2WD1MCar_WiFi`); PC was on the home router,
  so the telephone app/page lock bench test could not be driven from the
  PC. The bench rows for 3.0.24 stay unchecked until the owner does them
  on the phone: app drive first, page steer ignored while app drives, page
  S stops and frees the lock, then page drives again. Passive serial log:
  `organize/logs/2wd-bench-lock-2026-12-15.log`.
- 4WD flash still owed: COM3 is the 2WD board; no 4WD board connected.

- Tool failure 2026-12-15: `serial_tail.py COM3` failed with
  `PermissionError(13, Access is denied)` because the first logger's Python
  child still held COM3 after its wrapper shell stopped. Fix: stopped the
  two leftover Python processes, then started `serial_tail.py` again; the
  log file grows (`boot=146`, crash record read).

## 2026-12-15 owner report — drive + steering together (306-5 step 5 detail; row stays open)

- [ ] **Combined drive + steering fault (owner report 2026-12-15).**
  Forward or reverse together with steering: the motor or the steering can
  stop, or the motor moves while steering is very slow. Many fast button
  presses can also restart the car. This matches rail test 306-5 step 5.
  Slow steering under drive fits the 3.0.8 slew limit (at motor duty at or
  above 60 percent the servo moves at most 2 degrees per 10 ms); recorded as
  a candidate cause, not proven. The restart on fast presses needs the
  tethered log reset reason and crash count. Do not disable brownout
  detection. Owner has no voltage meter; use tethered log testing.
- **Fixes written 2026-12-15 (owner approved lock; NOT flashed, NOT bench
  verified).** Page: throttle and steering resend on separate 50 ms timers
  (was one shared 300 ms). Firmware one-control lock: first drive source
  (Bluetooth or Wi-Fi page/app) owns the car; the other source's drive,
  SERVO, SPD and `#` speed commands are ignored until the owner sends stop
  (S / SPD0) or is silent past the 2 s failsafe. Stop always works from
  either source. Setup and connection commands are unchanged. Motor ramp
  (250 ms) and servo slew limit are unchanged (owner chose safe). This does
  not close 306-5 step 5. Bench rows for the new build: drive from app only,
  then steer from page only must be ignored while app still sends; page
  stop S must stop the car; release by stop, then page must drive again.
- **Owner power wiring (2026-12-15, confirmed 2026-12-15 follow-up):** one 2S pack made from 2 x 3.7 V batteries total in one 2S battery
  holder only. The one pack feeds the L298N and also
  feeds an LM2596 buck set to 5.35 V; the buck feeds the ESP32 and the servo in
  parallel. OLED is fed from the ESP32 3.7 V side. Parts: 2WD chassis,
  ESP32, L298N, 1 BO motor, 1 servo, LM2596, 1.3 inch monochrome OLED,
  mode toggle push button, one 2S holder, ball bearings, jumper cables.
  See Readme section 5.

## 2026-12-14 drive test — PASS (owner report); rail test still open

- [x] **Drive test.** Owner drove the 2WD car. Drive works fine.
  PASS 2026-12-14 (owner report).
- [ ] **Rail test 306-5 — steps 1-4 PASS, step 5 open.** Owner report
  2026-12-14: car is OK till step 4 (cold boot, servo sweep alone, motor
  alone). Combined drive + steering (step 5) is the fault. Owner has no
  voltage meter; use tethered log testing (alternative method).
  Older rows that need extra readings stay open.

## 2026-12-14 landscape webpage check — PASS (owner report)

- [x] **Landscape webpage on phone.** Open the car webpage in landscape.
  Pads sit at the ends. Slider drag works. PASS 2026-12-14 (owner report).

## 2026-12-14 guide round — 2WD1M FW 3.0.23, links only (owner report: ALL PASS)

> Source: `organize/docs/GUIDE-ALL-TESTS-2026-12-14.md` Part 3. Owner said
> "everything passed properly" on 2026-12-14. Links only: no driving, no
> steering. Motion stays blocked by row 306-5 (rail measurement), which
> this round did not test and does not close. Older rows that need extra
> readings (serial, `/status` values) stay open until recorded.

- [x] **Guide Test 1 — Bluetooth link holds 30 s.** PASS 2026-12-14 (owner report).
- [x] **Guide Test 2 — Wi-Fi to Bluetooth in same session.** PASS 2026-12-14 (owner report).
- [x] **Guide Test 3 — Bluetooth to Wi-Fi in same session.** PASS 2026-12-14 (owner report).
- [x] **Guide Test 4 — reset confirm over Bluetooth.** PASS 2026-12-14 (owner report).
- [x] **Guide Test 5 — router add shows on OLED; delete over Bluetooth; stays gone after restart.** PASS 2026-12-14 (owner report).
- [x] **Guide Test 6 — bottom message no jump; Connectivity reaches bottom line.** PASS 2026-12-14 (owner report).


## 2026-12-13 round 3 — 3.0.17: page steering + 60/30 steer limits (DEVICE VERIFY PENDING)

> Flashed over COM4 (MAC `08:f9:e0:e3:75:58`), hash verified, boot `boot=22` with
> no new crash. Bin sha256 `9e82344b…`, sketch 1844454 B (58%). These are the
> owner's own three reports from round 2.

- [ ] **309-1 — ⭐ the page's right pad STEERS, it does not drive.** Open the
      car's page, hold RGT: the servo turns right, the wheels do NOT turn. Hold
      LFT: the servo turns left. Release: the servo returns to centre and the
      motor keeps running if the throttle pad is held.
- [ ] **309-2 — steering is limited to 60 deg, default 30 deg.** On a wiped car
      `/status` and the app show a 30 deg limit. Set the limit to 60 in the app
      (it sends `STEER60`; the USB serial is OUTPUT ONLY, so a serial console
      cannot send it): the servo stops at 30/150 (90 ± 60) and never further.
- [ ] **309-3 — STATE carries the limit.** The serial log shows
      `STATE;MODE=2WD1M;SPD=…;STEER=30;TRIM=…`; change the limit and the next
      STATE reports the new number.
- [ ] **309-4 — the app's steer slider stops at 60 and starts at 30.** No value
      above 60 can be selected. (Needs the rebuilt app; the installed build still
      shows 90.)
- [ ] **309-5 — BLOCKER: the car restarted twice on BROWNOUT while serving.**
      Watch the log during rows 309-1..309-3. Three unsolicited restarts in the
      first 40 min after the flash:
      `[CRASH] boot=24 crash=4 reason=BROWNOUT ... lastphase='web'`
      (`atMs=474145`), `boot=25 crash=5 reason=BROWNOUT ... lastphase='web'`
      (`atMs=203268`) and `boot=26 crash=6 reason=BROWNOUT ... lastphase='web'`
      (`atMs=198943`). Nothing was commanded over the page at that time (no
      `[WIFI] AP station joined` line). A restart invalidates the row in
      progress. Root cause is the supply, not the sketch: see
      `organize/todo/2026-12-04-2wd-brownout-and-motion.md` H1/H2, and row
      306-5 (rails) is still owed. Do not disable the brownout detector.

## 2026-12-13 round 2 — 3.0.16 tethered: OLED idle blink restored (VERIFIED 308-1)

> Flashed over COM3 (MAC `08:f9:e0:e3:75:58`), hash verified, boot clean
> (`boot=17`, `crash=3` unchanged - the record is the old 3.0.7 one). Bin
> sha256 `fc35284cf6307c2bf9e620f06427a85221c6db20d7d30a7c1417753af32591d4`.
> Run these four rows first; they take about two minutes.

- [x] **308-1 — ⭐ the idle screen blinks again (owner fault). PASS 2026-12-13.**
      Owner confirmed on the bench after the 3.0.16 flash: the last two rows
      alternate the Bluetooth data and the Wi-Fi data every ~1 s with no phone
      connected. (Code: `Oled_1_3::advanceRotationPhases()` + the idle branch of
      `redrawNow()`.)
- [ ] **308-2 — a live link freezes the panel.** Connect over Bluetooth: the two
      rows must hold the Bluetooth frame with no blinking. Disconnect: the
      blink starts again within ~1 s.
- [ ] **308-3 — one station line, not two.** Join `2WD1MCar_WiFi` and watch the
      serial log: exactly ONE `[WIFI] AP station joined (free=...)` line per
      join. A duplicate pair means the removed second poll is back.
- [ ] **308-4 — the running image is 3.0.16.** OLED header and `/status` `"fw"`
      both read `3.0.16`.

## 2026-12-13 round — the bench car was still on 3.0.7; flash 3.0.15 (DEVICE VERIFY PENDING)

> Owner testing on Bluetooth and Wi-Fi found the speed strip moving the car, a
> reset that did not stick, Wi-Fi that would not join a second time, settings
> back at defaults after reconnect, a restart while steering, a page with no
> full-screen control, and a router switch that restarted the car. Root cause:
> the car was running the **3.0.7** image (OLED `3.0.7`; `.build` bin dated Dec 5,
> sha256 `d29f2ec4…`, the CI 3.0.7 app). This tree is **3.0.15** and already
> carries the fixes (see `TRACKS/SESSION-2026-12-13-device-round.md`). Rebuild
> and flash `flash-2wd.sh <PORT>`, then run the rows below. The speed-commit
> token is also fixed app-side (`commitSpeed` now sends `#<n>`, not `SPD<n>`).

- [ ] **307-4 — the flashed image is really 3.0.15.** OLED header and
      `/status` `"fw"` both read `3.0.15`. If they read `3.0.7`, the flash did
      not take and no row below tests this build.
- [ ] **307-5 — ⭐ a speed commit does not drive the car.** With the car idle,
      commit `#200` (app speed strip) and watch: the wheels must NOT move. Then
      press the left D-pad F: the car drives at 200. Release (or `S`): it stops.
      This is the owner's "changing speed to 200 made it move" fault.
- [ ] **307-6 — ⭐ reset returns defaults and restarts.** Send `FACTORY;RESET`
      (app or serial). Serial shows `[CMD] FACTORY;RESET`, then
      `[FACTORY] botcfg namespace cleared - fresh start`, the app receives
      `FACTORY;CLEARED`, and the car restarts within ~1.5 s. After the restart
      `/status` shows the virgin defaults and a zero crash counter.
- [ ] **307-7 — ⭐ Wi-Fi joins the second time, no power cycle.** Connect Wi-Fi,
      disconnect from the app, then join `2WD1MCar_WiFi` again. The join must
      complete. Repeat after a Bluetooth session (BT then Wi-Fi). Watch for
      `[LINK] no live client - both methods open again`.
- [ ] **307-8 — speed and steering survive a link drop.** Set a speed and a
      `STEER` value, disconnect, reconnect: `/status` STATE echoes the same
      `SPD` and `;STEER=`; the app does not fall back to defaults.
- [ ] **307-9 — steering does not restart the car.** With the wheels raised,
      hold a speed and sweep the right D-pad. No reset, `crash_count` unchanged.
      If it resets, stop and run 306-5 rails before any ground motion.
- [ ] **307-10 — a router switch keeps the car reachable.** Add a router, switch
      to it, then back. The car joins without a restart and returns to the last
      used network on the next boot (invariant 19 keeps it across a re-flash).
- [ ] **307-11 — the page matches the phone.** With the page ON, the landscape
      layout has both D-pad crosses, a full-screen control, and no asymmetric
      empty column. Harvest the same screenshot the 4WD4M round uses.

## 2026-12-05 round — 3.0.7 flashed (version only; rail gate still owed)

> Owner uploaded the 3.0.7 tree on 2026-12-05 and reports the OLED showing 3.0.7.
> That confirms the image version and nothing else: no `/status` capture, reset
> reason or crash count was recorded. The uploaded file was built on the
> workstation rather than from the published CI artifact, so the flashed image has
> no recorded hash; the CI-built 3.0.7 image is
> `d29f2ec47a1a2fd349ea185741bc32520d5ebfe878887199af05a11d844cc41d` (app). The
> earlier `BROWNOUT` with crash count 4 is still unexplained — run 306-5, the rail
> measurement with the wheels raised, before any motion row.

- [x] **307-1 — flashed version (owner report, 2026-12-05).** OLED reads `3.0.7`.
      No serial/`/status` confirmation was captured alongside it.
- [ ] **307-2 — `/status` agrees with the OLED.** Connect by one method, read
      `"fw"`, and record link owner, link capacity, reset reason, crash count.
- [ ] **307-3 — boot sequencing holds on the car.** Cold boot: the servo stays
      limp through radio bring-up, centres once afterwards, and neither the servo
      nor the AP+STA bring-up resets the board. Scope the 3.3 V/5 V rails (306-5)
      across that window; do not steer or drive before it passes.

## 2026-12-02 round — 3.0.6 reconnect admission (COM5 flash verified; device tests pending)

> The 3.0.6 image was uploaded to the known ESP32-D0WDQ6 on COM5 at 115200 baud.
> esptool verified the application hash. NVS was not intentionally erased. The
> post-flash `/status`, OLED version, and BT/Wi-Fi behavior have not been verified.
> A prior serial record showed `BROWNOUT` with crash count 4; do not steer or drive
> until ESP32/servo/motor power is checked under load. Keep drive commands neutral.
> The mobile app now treats `LINKCAP=0` as live capacity telemetry, not a method
> ban, and closes the incumbent transport before dialing the alternate method.

- [ ] **306-1 — verify flashed version without moving the car.** Connect by phone
      using one method and confirm `/status` reports `"fw":"3.0.6"`; record the
      link owner, link capacity, reset reason, and crash count if available.
- [ ] **306-2 — in-app Wi-Fi → Bluetooth handoff.** Join `2WD1MCar_WiFi`,
      confirm the page/status responds, then select Bluetooth in the same app
      session. Confirm Wi-Fi closes, SPP connects, and the car does not restart.
- [ ] **306-3 — in-app Bluetooth → Wi-Fi handoff.** Connect over Bluetooth,
      select Wi-Fi in the same app session, and confirm Bluetooth closes, the
      AP/WebSocket returns, and the car answers without restarting.
- [ ] **306-4 — repeat both directions once.** Use Wi-Fi → BT → Wi-Fi and then
      BT → Wi-Fi → BT with drive commands neutral. Record `link_owner`,
      `link_cap`, reset reason, and crash count; do not power-cycle before
      recording a failed handoff.
- [ ] **306-5 — power fault cleared before motion.** Measure ESP32, servo, and
      motor supply under load; only after the rails are stable test steering,
      then motors with the wheels raised. Record reset reason/crash count after
      each stage. Never disable brownout detection.
- [ ] **306-6 — cold boot holds the servo at centre without a reset.** Power on with
      `SERVO90` stored; the horn centres and rests quietly (no buzz), the boot
      `reset reason` is not `BROWNOUT`, and `crash_count` does not climb. Record the
      3.3 V/5 V rails during the first 2 s (see 306-5).
- [ ] **306-7 — signed speed drives both directions and ramps.** `SPD120` forward,
      `SPD-120` reverse, `SPD0` stop. The echoed magnitude matches the sent value,
      direction follows the sign, the 250 ms soft-start is visible, and no reset
      occurs. Record `crash_count` after each command.
- [ ] **306-8 — full duty is sustainable.** `SPD255` forward and reverse for 10 s
      each with the wheels raised. No reset, no brownout, and the L298N is not
      excessively hot. Record rails under load.
- [ ] **306-9 — the servo sweeps its full allowed range at standstill.** Step
      `SERVO0` → `SERVO180` in 10° steps (clamped by the steer limit); both ends are
      reachable, the horn does not bind, and no reset occurs.
- [ ] **306-10 — ⭐ combined steering + throttle is the reported failure.** With the
      wheels raised, hold `SPD150` and alternate `SERVO<centre−limit>` /
      `SERVO<centre+limit>` five times. No reset; rails stay in band. Repeat on the
      ground only after this passes raised. This reproduces "restart when steering
      was used and the motor moved once".
- [ ] **306-11 — trim moves the horn and survives a power cycle.** `TRIM5`, confirm
      `;TRIM=5` and a visible off-centre rest, power-cycle, reconnect; still 5, no
      reset. `TRIPRESET` clears counters and leaves trim alone.
- [ ] **306-12 — the steer limit clamps and persists.** `STEER30`, power-cycle,
      `SERVO170` travels only to centre+30; `STEER200`/`STEER0` clamp to 10..60 with
      no NACK, and no reset occurs.
- [ ] **306-13 — failsafe stops the motors; record the servo.** Drive with steering
      held, send nothing for >2 s: motors stop, OLED reads `Failsafe Stop`,
      `crash_count` unchanged. Record whether the servo recentres or holds
      (U-128-5); either is the finding.
- [ ] **306-14 — reversal dead-time holds under load.** Alternate `SPD200` forward /
      reverse repeatedly; the 60 ms zero-duty pause is visible, no thump, no
      brownout/restart. Record `crash_count`.

> 306-6..306-14 are executable only after the 306-5 rail gate passes. The full
> diagnosis, measurement points, pass bands and hardware remediation are in
> `../../organize/todo/2026-12-04-2wd-brownout-and-motion.md`.

## 2026-11-27 round — U-143: reset restores the webpage setting; boot row respects AUTOJOIN (flash **2.0.6** — DEVICE VERIFY PENDING)

> Written 2026-11-27 from the owner's rule *"reset everything to the default ones"*
> and *"show the last saved router only if remember-last-router is on"*. Source-traced
> against this repo's `main`; nothing below is device-verified (F-61). Run these
> BEFORE the U-142 rows so the reset row leaves the car clean for them.

- [ ] **U-143-1 — ⭐ reset returns the webpage to ON, without a power cycle.**
      Turn the page off (`WIFICFG;WIFI;PAGE;OFF`, page answers the ghost page), then
      send `FACTORY;RESET`. Within the same session `/status` reads `"page_on":1`
      and `http://192.168.245.1/` serves the real page again. Under the fault the
      page stayed muted until the next boot.
- [ ] **U-143-2 — ⭐ the boot panel names the saved router ONLY when auto-join is on.**
      Save a router and `WIFICFG;AUTOJOIN;OFF`, then cold-boot: the OLED must show
      `WiFi : 2WD1MCar_WiFi` (the own hotspot) from the first frame, never
      `WiFi : <saved router>` / `IP : joining Ns`. Switch `AUTOJOIN;ON` and cold-boot
      again: this time it must name the saved router while joining, then settle on
      the joined SSID. A healthy router is required for the second half.

## 2026-11-27 round — U-142: both links connect, and a stalled socket recovers (written for **2.0.4**; run on **2.0.6** — DEVICE VERIFY PENDING)

> Written 2026-11-27 from the owner's bench report *"bluetooth pairs but doesn't
> connect, the wi-fi shows the network but doesn't connect"*. Source-traced
> against this repo's `main`; nothing below is device-verified (F-61). A version
> change no longer wipes the saved router (3.0.1, invariant 19): the first boot after
> this flash returns to the last used network. Use `FACTORY;RESET` if a clean slate is
> wanted.

- [ ] **U-142-1 — ⭐ Bluetooth pairs AND connects, then drives.** Pair the phone,
      open the app, connect over Bluetooth and drive. The old failure was a pair
      with no SPP session, so the connect itself is the assertion, not the pairing.
- [ ] **U-142-2 — ⭐ the car's own hotspot JOINS after Bluetooth disconnects.**
      With Bluetooth connected, use the app's disconnect control, wait ~5 s, then
      join `2WD1MCar_WiFi` and load the page. Under the fault this was the case
      that showed the network and never completed the join (the AP stayed parked).
- [ ] **U-142-3 — ⭐ a dead socket is noticed, and the hotspot returns WITHOUT a
      power cycle.** Connect over Bluetooth, then walk the phone out of range (or
      force-stop the app) so the socket dies without a clean SPP close. Within
      ~35 s the serial should print `[LINK] no live client - both methods open
      again`, the own hotspot becomes joinable, and `/status` reads
      `"link_owner":"both"` and `"link_cap":1`. Do NOT power-cycle to make this
      pass — the point is that it heals by itself.
- [ ] **U-142-4 — the link comes back after the recovery.** Without re-flashing or
      power-cycling, reconnect over Bluetooth and drive again.
- [ ] **U-142-5 — ⚠ an IDLE live link must NOT be declared stalled.** Connect over
      Bluetooth and leave everything alone for 90 s (no driving, no commands, phone
      awake). The link must stay up: no `[LINK] … open again`, no `[BT-WD] Hard
      restart`. This is the guard that the 30 s window never fires on an
      idle-but-healthy link — if this row fails, the window is too short.
- [ ] **U-142-6 — the car names the live owner and the capacity.** With Bluetooth
      connected `/status` reads `"link_owner":"bt"` and `"link_cap":0` (the other
      method is paused, not broken). After U-142-3 it reads `"both"` / `1`.
- [ ] **U-142-7 — the flash is identifiable.** `/status` `"fw"` reads `2.0.6` (and
      the OLED header agrees). If it reads anything else the flash did not take and
      U-142-1..6 are not testing this build.

## 2026-11-23 round — U-128: remembered steering, trim and servo (flash **2.0.0** — DEVICE VERIFY PENDING)

> 2WD1M-only coverage, written 2026-11-23 and source-traced against this repo's
> `main`. It exercises the steering servo and the NVS keys this firmware really
> persists (`trim`, `steerlimit` — `ModeManager.cpp` loads both at boot), plus the
> router switch. Nothing below is device-verified (F-61). Remember the version
> change wipes the saved router first.

- [ ] **U-128-1 — ⭐ trim survives a power cycle AND visibly moves the wheels.**
      Send `TRIM5`, confirm `STATE;…;TRIM=5` and the reply text, then power-cycle
      the car and reconnect: `;TRIM=` still reads 5 and the steering rests visibly
      off-centre by that offset. `TRIPRESET` clears the trip counters and leaves
      the trim alone.
- [ ] **U-128-2 — the steer limit survives a power cycle and clamps.**
      Send `STEER30`, power-cycle, confirm it persists, then send `SERVO170`: the
      servo travels only to centre+30, not to 170. Send `STEER200` and `STEER0`
      and confirm they clamp to `STEER_LIMIT_MIN..MAX` (10..60, S-11) instead of
      erroring.
- [ ] **U-128-3 — the servo is real, centred, and trimmed the documented way.**
      `SERVO90` centres the wheels; `SERVO0` and `SERVO180` reach both ends as far
      as the limit allows. With a positive trim the centre shifts toward the
      smaller angle (the protocol's "trim + = pulls left"). Confirm the horn
      actually moves on D27 — this is the 2WD1M's distinguishing hardware.
- [ ] **U-128-4 — `S` centres the servo as well as cutting throttle.** Turn fully,
      send `S`: throttle zero, wheels snap back to centre, OLED `Stopped`, and no
      `NACK` for the bare `S`.
- [ ] **U-128-5 — ⚠ failsafe stops the motors but does NOT re-centre (expected
      from the code).** Drive with the wheels turned, then send nothing for 2 s:
      the motors stop and the OLED reads `Failsafe Stop` with `crash_count`
      unchanged, but the servo holds its last angle. `SteeringServo.h` says
      `center()` runs "on failsafe" while `ModeManager::run()` only calls
      `motor_->drive(Action::STOP)` — record whether the wheels re-centre; either
      answer is the finding.
- [ ] **U-128-6 — signed speed drives both directions.** `SPD120` forward,
      `SPD-120` reverse, `SPD0` stop; the echoed magnitude matches and the
      direction follows the sign.
- [ ] **U-128-7 — a Bluetooth-provisioned car actually joins the router.**
      Wi-Fi ON with Bluetooth linked (page may be OFF) → save or pick a router:
      the car leaves its own hotspot and joins it (`;SSID=` updates, `joined`),
      rather than merely storing the name. Save two routers and switch twice —
      each switch lands on the requested network.

## 2026-11-23 round 2 — U-130: the bench-report fixes (flash **2.0.0** — DEVICE VERIFY PENDING)

> Written 2026-11-23 against this repo's `main` after the S-01/S-02/S-04/S-08/
> S-11/S-12/S-14/S-15 fixes. Each row names the snag it proves. Nothing here is
> device-verified (F-61); record the observed values beside the tick.

- [ ] **U-130-1 — ⭐ the app switches methods without closing or rebooting.**
      Open the car's page over Wi-Fi, then select Bluetooth in the same app.
      The incumbent Wi-Fi socket closes before the SPP dial; the car accepts BT
      and the OLED switches to the BT link. `LINKCAP=0` while Wi-Fi owns the car
      must not disable the Bluetooth choice. Repeat BT → Wi-Fi on the same boot.
- [ ] **U-130-2 — ⭐ Bluetooth advertising survives a fresh boot (S-08).**
      Fresh boot with no phone associated to the car's own hotspot: pair and
      connect over Bluetooth. If it refuses, capture the serial `[BT] controller
      mode=… ble-mem-released=…` line — that distinguishes a refused classic start
      from a stale bond against the old name (delete the bond and retry before
      reporting a fault).
- [ ] **U-130-3 — the last two OLED rows follow the live link (S-01).**
      Idle: rows 3–4 keep alternating Wi-Fi / Bluetooth. Connect BT only: row 3
      reads `Bluetooth : 2WD1M Car`, row 4 `Type : SPP`, and it stops blinking.
      Wi-Fi only: `WiFi : <ssid>` / `IP : <ip>`. The exclusive owner is shown
      steadily; do not expect both links to display as connected at once.
      Disconnect: the idle rotation returns.
- [ ] **U-130-4 — boot names the saved router, not the own hotspot (S-02).**
      With a router saved and autojoin on, power-cycle: during the join the OLED
      shows `WiFi : <saved ssid>` / `IP : joining...`, and only shows the own
      hotspot if the join actually fails (after ~15 s). It must not flash the own
      hotspot first and then flip on a normal join.
- [ ] **U-130-5 — the page reports off while Bluetooth owns the link (S-12).**
      BT linked: the app's Webpage switch reads OFF and says Bluetooth owns the
      link; `http://<car-ip>/` does not answer. Disconnect BT and the page comes
      back by itself, with the owner's stored toggle respected.
- [ ] **U-130-6 — steering starts at 30 and stops at 60 (S-11).**
      `FACTORY;RESET`, reboot: `;STEER=` reads 30 with nothing saved. `STEER90`
      clamps to 60 and the servo stops there. A car upgrading with 90 stored comes
      up at 60 rather than keeping an unreachable ceiling.
- [ ] **U-130-7 — the car's page is landscape-only with two pads (S-14/S-15).**
      Portrait: one rotate-to-landscape notice, no stacked controls. Landscape:
      left pad is throttle (FWD/STOP/BWD), right pad is steering (LFT/STOP/RGT);
      each centre stops the car. The page still shows the car's own IP, and on a
      desktop window it centres instead of leaving a narrow column.

- [ ] **U-130-8 — drive ramps up, and reverses through a dead-time (U-132).**
      Throttle from rest climbs over ~250 ms instead of snapping to full duty; the
      steering servo still answers immediately (the ramp is the motor bridge, not
      the servo). Forward → reverse: a brief pause (~60 ms), then the opposite
      direction ramps up. `SPD0` / the 2 s failsafe still cut power at once. Run
      ≥10 reversals and watch `crash_count`.
- [ ] **U-130-9 — the car reports its project id (U-132).** `/status` carries
      `"project":"2wd1mcar"` beside `"fw":"2.0.0"`, and every STATE line
      carries `;PROJ=2wd1mcar` — including over Bluetooth with Wi-Fi OFF. In the
      app the car lands under the 2WD1M project card rather than by free-text name.

## Not implemented — do NOT test these yet

> Re-checked 2026-11-23: the project identity and the motor soft-start shipped
> (U-132); see U-130-8/U-130-9 above. One item genuinely remains:

- **Per-car telemetry memory.** The car sends live values only; remembering the
  last telemetry per device is app-side persistence, so it cannot be verified
  from this firmware.

## Unreleased boot-policy check (based on **2.0.0** — DEVICE VERIFY PENDING)

> Source-level fix only: setup now honors the persisted transport toggles before
> starting either radio, gates Bluetooth when it would be the second link, and
> does not pump the stopped web layer in Bluetooth-only mode. Protocol and
> fail-safe behavior are unchanged. `Config.h` is at **2.0.0**, so the first boot
> after flashing is a version change and wipes the saved routers + transport
> toggles — expected; re-add them per RUNSHEET Step 5.

- [ ] **U-126-1 — Bluetooth-only boot stays Bluetooth-only.** Set Wi-Fi OFF and
      Bluetooth ON, power-cycle, and verify Bluetooth advertises and carries
      commands/STATE while the car's AP is absent. STATE must include `WIFI=OFF`,
      `BT=ON`, and the saved `PAGE=ON|OFF` value; toggling the page through
      Bluetooth must return the same value in the reply and following STATE.
      Turn Wi-Fi ON and verify the remembered page choice is honored by HTTP.
- [ ] **U-126-2 — both methods are offered while idle, one owns at a time.**
      With both toggles ON, verify both methods are available before a client
      connects. Connect one method and confirm the sibling is parked; disconnect
      and confirm both are offered again without a reset. `LINKCAP=0` is
      diagnostic while parked and must not strand the app's method switch.

## 2026-10-25 round — U-125: the second-link verdict follows live heap (flash **1.3.19** — DEVICE VERIFY PENDING)

> **Historical source-level round (F-61).** The 1.3.19 firmware reports `LINKCAP=0`
> when both transports are enabled and free heap is below the existing
> 32,000-byte admission floor, even if both transport services started. This
> addresses the measured ~21.7 kB remaining with the Bluetooth stack running.
> U-129's exclusive-ownership policy supersedes the former UI rule that disabled
> the alternate method. `LINKCAP` remains diagnostic; the app attempts an
> explicit handoff and reports an honest connection failure if the target radio
> cannot start.

- [ ] **U-125-1 — a parked radio is available after handoff.** Connect one
      method and record `link_cap`; use the app to select the alternate method.
      Confirm the incumbent closes first and the alternate is attempted even
      when the live report was `0`. No reset; record any honest target-start
      failure and verify the app does not claim success.
- [ ] **U-125-2 — low heap remains a firmware safety condition.** If capacity is
      genuinely below the admission floor, confirm a rejected radio start does
      not reset the car or mark a dead link connected. After resources recover,
      reconnect without a power cycle.

## 2026-10-25 round — U-124 ⑫: the off-page response stops being a white screen (flash **1.3.18** — DEVICE VERIFY PENDING)

> Owner report (2026-10-24/25): *"webpage shows white screen in browser and the
> ip is not hidden anywhere … fix these when webpage is off and make things
> sensible."* The car half is ONE line: `serveGhostPage()` declared
> `Content-Length: 0` (the empty body string) and then wrote the ghost HTML
> past it, so the browser honoured the 0 and rendered nothing. **1.3.18 rides
> on top of 1.3.11 → 1.3.17 in the same upload**, and the bench car is still
> on **1.3.11**. **Nothing below is device-verified (F-61).** Car gates at
> 1.3.18: syntax 9/9 · contract 0 failures (`page-state` extended with the
> ordering assert) · webpage-js PASS · mutate **138/138** (M144 new).

- [ ] **U-124-⑫ — ⭐ the turned-off page SAYS SO instead of showing a white
      screen.** Flash 1.3.18, join `2WD1MCar_WiFi`, turn the **Webpage toggle
      OFF** from the app, then open the car's IP (`192.168.245.1`) in a phone
      browser: the dark page must show **"The car's web page is turned off.
      The car is still here — Bluetooth and its own hotspot keep working."**
      — **never a white / blank screen**. Toggle it back ON → the real control
      page returns. The app's own surfaces must agree in the same state: the
      broadcast-IP chip right of Back AND the Connectivity **Control address**
      row are BOTH absent while the page is off, and BOTH return when it is on
      (app rows U-124-5 / U-124-6 in `mobile/TESTING.md`).

## 2026-10-23 round — U-121 E/E2: the whole connect path is heap-gated (flash **1.3.17** — DEVICE VERIFY PENDING)

> Owner reports (2026-10-23): *"the heap drops from 109 KB to 15 KB if the
> Bluetooth is turned on and the WiFi drop after that and the car freezes"* and
> *"the car resets again and again whenever i try to connect the wifi from the
> app."* Two heap gates, ONE flash — 1.3.16's retry gate rides this flash too,
> and the bench car is still on **1.3.11**, so flash 1.3.17 and expect every
> row below from that single install. **Nothing below is device-verified
> (F-61).** Car gates at 1.3.17: syntax 9/9 · contract 0 failures (new rule
> `switch-heap`) · webpage-js 0 failures · mutate **137/137** (M137–M143 new).

- [ ] **U-121-E2 — ⭐ connecting the Wi-Fi FROM THE APP never resets the car.**
      Flash 1.3.17, join `2WD1MCar_WiFi`, turn **Bluetooth ON** (this is the
      starved-heap case: free heap drops to the 13–20 kB floor). From the app,
      switch the car to a reachable router. Either the heap allows it and the
      switch completes normally (`[RADIO] rejoin/mode-AP` → … →
      `rejoin/begin`, STATE `;SSID=`/`;IP=` update), or the serial prints
      `[RADIO] step deferred: low heap (free=… floor=…)` and — if the heap
      stays low for 4 s — `[RADIO] switch abandoned: low heap (free=… floor=…)`.
      **The car must NOT reset in either case**: `/status` `crash_count` is
      unchanged, the incumbent link keeps working, and with Bluetooth OFF the
      same switch runs clean.
- [ ] **U-121-E — the BT-on + Wi-Fi-drop retry no longer churns (1.3.16's
      gate, untested until now).** Car up with Bluetooth ON, then make the STA
      drop (switch to a router that is out of range or has the wrong password):
      serial shows `[REJOIN] retry deferred: low heap (free=%u floor=%u)` and
      **no** repeating `[RADIO] retry/disconnect` churn; Bluetooth keeps
      driving; the car does not reset. Turn Bluetooth OFF → the retry resumes
      (joins, or settles AP-only once the budget spends), and `/status`
      reports `"link_cap":0` while deferred with `crash_count` unchanged.

## 2026-10-22 round — Q1–Q3 close-out (flash **1.3.15** — DEVICE VERIFY PENDING)

> Owner confirmed the Q1–Q3 defaults (2026-10-22): Q1 = remove the toggle (done
> in P3) **and stop the firmware boot-hop** — this flash. Q2/Q3 are app-side pins
> (`remoteChrome.test.ts` / `bothLinksDrive.test.ts`) with no bench row of their
> own; Q3's device half stays **U-113-14** (both links, no double-apply).
> **Nothing below is device-verified (F-61).**

**Car rows (this file):**

- [ ] **Q1-1 — ⭐ the boot-hop is gone.** After the flash, re-add your router
      (the version wipe cleared it) and power-cycle: `WIFICFG;AUTOJOIN` answers
      `OFF`, serial logs `[WIFICFG] boot auto-join disabled - staying on own
      hotspot`, STATE carries `;AUTOJOIN=OFF`, and the car does NOT rejoin the
      router — it stays reachable on `2WD1MCar_WiFi`.
- [ ] **Q1-2 — the opt-in still hops honestly.** Send `WIFICFG;AUTOJOIN;ON`,
      power-cycle: the probe runs (serial `[WIFICFG] boot: checking whether …`)
      and the car rejoins the saved router when it is present; `;AUTOJOIN=ON` on
      STATE and `boot_autojoin:1` in `/status`.
- [ ] **U-120-B — ⭐ the Webpage switch ACTUALLY turns the page off (and does
      not snap back).** Car + app on THIS flash: tap Webpage OFF in the Remote
      settings → serial `[WIFICFG] web page OFF`, the browser gets the GHOST
      page, `/status` `page_on:0`, and the app switch STAYS off — before this
      flash every `WIFICFG;WIFI;PAGE;…` answered `ERROR;Syntax` (the switch
      flipped back to ON by itself). The link-up query answers
      `WIFICFG;WIFI;PAGE;OFF` too (U-117-2's acceptance, finally reachable).

## 2026-10-20 round — U-117/U-119: the page-server state is on the wire (flash **1.3.14** — DEVICE VERIFY PENDING)

> Owner: *"the webpage toggle off button is not working."* The car already had
> the toggle + NVS `page_off` + the serve gate; this flash **publishes the
> truth** so the app can stop guessing. **Nothing below is device-verified**
> (F-61). Car gates at these commits: contract **0 failures** (new rule
> `page-state`) · webpage-js PASS · syntax **9/9** · mutate-gates **120/120**
> (M123-M126). App twin: `pageToggle.test.ts` (commits `14bf5c0` + `c26b9cf`),
> vitest **843/843**. This flash rides ON TOP of 1.3.12 + 1.3.13 (same upload).

**Car rows (this file):**

- [ ] **U-117-1 — ⭐ `;PAGE=` tells ONE story on every surface.** With the
  page serving: STATE line carries `;PAGE=ON`, `/status` carries `page_on:1`,
  OLED/page behave as serving. Turn it OFF (`WIFICFG;WIFI;PAGE;OFF` from the
  app or console): `;PAGE=OFF` + `page_on:0` + the browser gets the GHOST
  page; `Wi-Fi`/`BT` toggles and their NVS keys do NOT move.
- [ ] **U-117-2 — the OFF choice survives a power cycle.** Page OFF → power
  the car down/up → STATE answers `;PAGE=OFF` immediately at boot (NVS
  `page_off` load), and the page still refuses (ghost).
- [ ] **U-119-1 — cleansing changed nothing observable.** After the flash,
  re-run U-117-1 plus one drive + one router switch: the deleted write-only
  members (`pageOffAtBoot_`/`pageOffHeld_`) were never read, so behaviour must
  be byte-identical to before the cleanup.

**App rows live in `genumsolutions-app/mobile/TESTING.md`:** U-117-1..4,
U-118-1..4, U-119-1 (webpage truth, the deck's reset-record removal, the
"This phone" row, the cleansing regression pass).

## 2026-10-17 round — the six-item round (U-116 series, flash **1.3.13** — DEVICE VERIFY PENDING)

> Historical dual-link acceptance. U-129 later set the car to one live owner at
> a time; do not run U-116-10..12 as current acceptance. Use U-144 / 306-2..4
> for current app switching.

> **Nothing below is device-verified** (F-61). Car gates at the commits named in
> `TRACKS/PLAN-2026-10-17-multiconnect-logs-connectivity.md`: syntax **9/9** ·
> firmware-contract **0 failures** (rules `link-admission` + `event-log`) ·
> mutate-gates **116/116**. App: vitest **821** (53 files) · `tsc --noEmit` clean ·
> prettier clean. App is JS-only (**3.2.7 / versionCode 60** unchanged — OTA
> channel); **1.3.13 is UNFLASHED, the owner's flash is the last step.**

**Car rows (this file):**

- [ ] **U-116-10 — ⭐ both links fit → both come up, `LINKCAP=1`.** Connect BT
  first, then Wi-Fi (and the reverse): both links live, `;LINKCAP=1` on the
  STATE line, `"link_cap":1` in `/status`, zero resets across the connect.
- [ ] **U-116-11 — the budget absent → the SECOND link is refused, the
  incumbent survives.** Reproduce the old freeze window (memory pressure while
  the second transport rises): the car must NOT reset; the incumbent link keeps
  working; `LINKCAP=0` on both surfaces with the `[LINKCAP]` serial line; the
  refusal event appears in the log (`LOG;GET;0`).
- [ ] **U-116-12 — 10-min both-links soak.** Serial capture across the soak:
  zero resets, `free`/`max` from the `[HEAPW]` waterfall hold, no PANIC.
- [ ] **U-116-14 — ⭐ the event log records real history.** After a forced
  reset (power cycle + a fault if safely reproducible): `LOG?` answers
  `LOG;COUNT=…`, `LOG;GET;0` shows BOOT/FAULT rows newest-first with kind,
  boot, ms, heap, reason, phase; `/status` `event_log_count` agrees with the
  count.
- [ ] **U-116-15 — `LOG;CLEAR` empties, and stays empty across a boot.** Send
  `LOG;CLEAR` → `LOG;CLEARED`; `LOG?` then answers `COUNT=0`; reboot; `LOG?`
  shows only the new boot's events. `FACTORY;RESET` also clears the ring.

**App rows live in `genumsolutions-app/mobile/TESTING.md`:** U-116-1..9, 13,
16..20 (dialog, reset strip, dual-link ordering, LINKCAP surfacing, the
per-car log viewer, the Car-network control).

**Still owed besides the rows:** P0 evidence captures (multi-connect soak,
reconnect timing, reset-strip screenshot) and the prior-round device debt
(U-113-*, U-115-1..3, E3/E4/E5/E11, Q1–Q3) — order and capture commands in
`TRACKS/RUNSHEET.md`.

## P8 close-out — the 14-issue round is SOURCE-COMPLETE; the bench is the owner's (2026-10-16)

> **Nothing below is device-verified.** Every gate is green (firmware-contract **0
> failures** · webpage-js **PASS** · syntax **9/9** · mutate-gates **103/103**) and the
> app **P8 build ships JS-only** (**3.2.7 / versionCode 60**, OTA notes `OTA · Short update (2476b2ef4df17f9376cc1cd3f5f34aa6fd0aaba6)`, published 2026-10-17). The earlier P6+P7 JS-only OTA (`e02db5c2b4c…`, published 2026-10-16 19:06 UTC) is the build the 2026-10-16 close-out record describes. Either way: per F-61 a green pipeline is not evidence the car works. The 14
> issues are **code-complete**; the rows in both sheets are the owner's bench pass.

**Row accounting across the two sheets (all DEVICE VERIFY PENDING):**

- **Car (this file):** U-115-1..3 (flash **1.3.12**) · U-113-8..15 (issues 6, 1, 7, 9, 7b, 8).
- **App (`mobile/TESTING.md`):** U-113-1..7, U-113-16 (issues 11, 2, 3, 4+10, 5, 12a, 12b, 14).

**Still owed besides the rows:** the **E1** waterfall is closed (6/6) but the re-tune
re-read, the **E3/E4** captures, **E5/E11**, the P3 audit log, and **Q1–Q3** remain the
owner's — the order and capture commands are in `TRACKS/RUNSHEET.md`.

## U-115 round — the boot auto-join probes the air first (2026-10-16, firmware 1.3.12 — DEVICE VERIFY PENDING)

> Owner field report on the 1.3.11 flash: the car's own hotspot was **detected but
> would not connect**, and it "only connects once bluetooth is off". Root cause: the
> boot auto-join held the own hotspot on a **moving channel** while it retried an
> absent router. Flash **1.3.12**; watch the serial for the boot reachability probe.

- [ ] **U-115-1 — ⭐ the own hotspot is joinable the second it appears (saved router ABSENT).**
      Switch the saved router OFF (or move the car out of its range), then cold-boot the
      car. The phone's Wi-Fi scan sees `2WD1MCar_WiFi` and a **join completes within
      seconds** — no "detected but won't connect", no waiting for a Bluetooth-off moment.
      Serial shows the boot reachability probe and then **no rejoin churn** (the car stays
      AP-only because the router was absent).
- [ ] **U-115-2 — a present router still rejoins as before.** Power the saved router back
      on and cold-boot the car: the probe finds it and the car rejoins normally (the fix
      must not cost the auto-join). Serial names the probe result and the rejoin.
- [ ] **U-115-3 — a probe that cannot run never strands the car.** Confirm the fallback:
      an inconclusive/refused probe (low boot heap, or the radio never answers) degrades to
      the plain rejoin — the car still returns to its router. An explicit switch
      (`ROUTERS;USE` / `WIFICFG`) or `WIFICFG;WIFI;OFF` clears a stale armed probe (no
      second rejoin after a manual pick). Serial evidence per case.

## U-113 round — the 2026-10-15 rectification round, car-side rows (issues 6, 7, 9 — firmware 1.3.11 — DEVICE VERIFY PENDING)

> The 14-issue list lives in `TRACKS/PLAN-2026-10-15-dual-link-and-remote-ux.md`.
> The **app-side** rows (U-113-1..7, U-113-16) are in the app's
> `mobile/TESTING.md`; the **car-side** rows that the app cannot answer are here.
> Flash **1.3.11** — it carries the P4 heap diet (classic-BT-only), the P4 `[HEAPW]`
> waterfall and the P5 Wi-Fi-switch fix. Watch the serial for the six
> `[HEAPW] <stage> free=… max=…` lines: they are what this flash exists to produce.

### Bench log — 1.3.11 flashed + first-boot verified (2026-10-15, COM8)

> Source-agent pass (car on `COM8`, CH340 `USB-SERIAL CH340 (COM8)`, huge_app,
> 115200). This is the **flash itself**, not the row evidence below — nothing
> here closes a row (F-61: source gates and a boot log are not device proof of
> the app-side behaviour).

- **Flash clean:** `arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app .`
  → 1820766 B (57%) of program storage; upload hash verified, 1820912 B written
  (1190833 compressed) in 110.9 s. Post-flash reset reason `POWERON_RESET`.
- **No new crash:** `[CRASH] boot=29 crash=7 reason=PANIC … phase='' task='loopTask' heap=11924 minHeap=11924 atMs=104819`
  is the **same historical RTC record** as before the flash (`boot=27 crash=7`,
  identical `atMs`) — the record is from an older firmware and 1.3.11 does not
  reproduce it. The unsolicited-restart counter stayed at 7 (a clean upload
  reset, not a crash).
- **Version-change wipe happened (RUNSHEET step 0):** this boot has **no**
  `Stored router available - join via ROUTERS;USE / WIFICFG` line and **no**
  `[WIFICFG] boot: returning to last-switched router "Esp" (full budget)` —
  both were present on the pre-flash boot (1.3.10). The router store was cleared
  by the fresh-`FW_VERSION` install, exactly as documented.
- **U-109 holds on the device:** `[V2] Web layer always-on: AP=2WD1MCar_WiFi ip=192.168.245.1 http=:80 ws=:81`
  — `AP=` is **not** empty.
- **E1 partial — 4 of the 6 `[HEAPW]` stages, one cold boot, no phone attached:**

      [HEAPW] boot        free=181884 max=110580
      [HEAPW] wifi-ap     free=123568 max=110580
      [HEAPW] bt-stack    free=  23216 max= 12276
      [HEAPW] both-links  free=  21716 max= 10228

  **The hole is named, not filled:** `spp-connected` and `page-served` are absent
  because nothing was paired and no browser loaded the page in this window
  (source-agent pass, phone-side actions are the owner's). Deltas that are
  already readable: `boot → bt-stack` **free −158668 B (−155 KB), max −98304 B
  (−96 KB)** — the classic-only diet leaves a real but much smaller BT cost than
  the BTDM ~100 KB `free` collapse, and `max` (largest contiguous block) drops to
  12276 B. `wifi-ap → both-links`: free −101852 B, max 110580 → 10228 (−100352 B).
- **U-112 symptom is LIVE on the bench, not theoretical:**
  `[HEAP] status broadcast deferred (free=21716, floor=49152)` fires at
  both-links and the broadcast thrashes deferred → resumed → deferred as free
  hovers ~22 KB — the 49152 B floor is unreachable after BT starts, so the
  status broadcast is permanently deferred. Same for the 65536 B scan floor
  (fully above the observed `max`). The re-tune needs the full 6/6 run; this
  partial already shows the floors are ordered wrong.
- **Order discrepancy (doc vs device):** the stages fired
  `boot → wifi-ap → bt-stack → both-links`, i.e. **the own AP comes up BEFORE
  the BT stack** (`btComm.begin()` runs after the always-on web layer in
  `setup()`). `Config.h:143` and RUNSHEET step 6b both list
  `boot → bt-stack → … → wifi-ap → …`. No gate pins the order
  (`check-firmware-contract.mjs` `heap-waterfall` checks presence, format and
  call site only), so this is a **comment/expectation** correction, not a code
  bug — but E1 must be read in the order the car actually prints.
- **Tooling note (cost this pass ~10 min):** on this machine `arduino-cli` (1.5.2-rc.1
  at `C:\Users\caspe\arduino-cli\arduino-cli.exe`) resolves `directories.data`
  to `%TEMP%\opencode\tools\data` and reports
  `Platform 'esp32:esp32' not found`, while the real install lives in
  `%LOCALAPPDATA%\Arduino15` (esp32 core **3.3.12**). Fix: pass
  `--config-file` to a file whose `directories.data` is
  `C:\Users\caspe\AppData\Local\Arduino15`.

> Historical 1.3.12 dual-link rows below are retained as test history only.
> U-129's exclusive-ownership behavior is the current requirement; use U-144 /
> 306-2..4 for method-switch acceptance.

- [ ] **U-113-8 — ⭐ P4 acceptance: both links live, the heap holds (issue 6).**
      Pair BT, join `2WD1MCar_WiFi`, open the page, drive over both links —
      10 min soak. The car does not reset; the U-112 guards may still defer under
      load but telemetry returns within 4 s. **Capture the six `[HEAPW]` lines**
      from one cold boot spanning pair → page → both links (RUNSHEET step 6b):
      they give the post-diet `free`/`max` per stage. **DONE 2026-10-15:** E1 came
      back **6/6** and `STATUS_HEAP_FLOOR_BYTES` was re-tuned **49152 → 20000** (P4
      closed; the scan floor stays 65536 B). See the bench log above.
- [ ] **U-113-9 — ⭐ issue 7: Wi-Fi OFF hides everything.** With BT ON, send
      `WIFICFG;WIFI;OFF` (app Connectivity panel or the page console). Within
      ~3 s the phone's Wi-Fi scan no longer lists `2WD1MCar_WiFi`, an already-open
      page stops serving (`http://192.168.245.1` unreachable), and the serial shows
      the web layer stopping. **Leave it OFF for >= 1 min and re-scan**: the SSID
      must NOT come back (before this fix `handle()`'s retry re-created the
      hotspot ~2 s after the switch). `WIFICFG;WIFI;ON` brings it all back.
- [ ] **U-113-10 — issue 9: the page is up with NO app attached.** Wi-Fi ON, BT
      ON, and the app either closed or disconnected. From the phone's browser,
      `http://192.168.245.1` renders the page fully — no blank, no hang, no wait
      for the app to connect first. The own hotspot must be visible the whole
      time (never parked).
- [ ] **U-113-11 — issue 7b: both ON ⇒ both offered.** With both toggles ON and
      no client attached: the phone's scan sees `2WD1MCar_WiFi`, that page is
      browsable, AND Android's Bluetooth device list shows `2WD1M Car`
      advertising — all three simultaneously, for >= 1 min.
- [ ] **U-113-12 — ⭐ issue 1: BOTH links up at the same time, in both orders.** On the
      **P6 build** (car **1.3.12** + app **3.2.7/60**, JS-only OTA), with the car on its
      own hotspot: **(a)** connect Bluetooth first, then switch the app to Wi-Fi and
      press Connect — the BT link must stay up; **(b)** disconnect both, then connect
      Wi-Fi first and raise Bluetooth second. **(b) is the direction this round
      fixed**: before P6 the Bluetooth "Find my car" button vanished the moment Wi-Fi
      was live, so a second link was impossible in that order. Both times the app shows
      both links live and the OLED reads `BT+WiFi`.
- [ ] **U-113-13 — issue 1: each link disconnects independently.** With both up, use the
      per-method disconnect chips: dropping BT must leave the Wi-Fi link up (no
      reconnect, no lost state), and dropping Wi-Fi must leave BT up. Repeat in the
      other order. Neither may tear the other transport down.
- [ ] **U-113-14 — issue 1: commands work over each link, no double-apply.** With both
      live, drive over Bluetooth, then drop BT and confirm Wi-Fi still drives. `WIFICFG;…`
      system commands fan out over whatever is live and must be answered exactly once.
      Watch the serial for >= 1 min: no resets, and the heap must hold with both links
      + the page live (this is also P4's soak).
- [ ] **U-113-15 — ⭐ issue 8: a setting changed on ONE surface survives every restart.**
      With the car and app linked (car **1.3.12** + app **3.2.7/60**, JS-only OTA), change each
      setting in turn and confirm it stores in BOTH places and stays in sync: **(a)** the three
      transport toggles (`WIFICFG;WIFI|BT|AUTOJOIN`) — flip one, **kill the app**, reopen it: the
      panel shows the value you set (the reply path now honours the same grace as the broadcast,
      so a stale reply can no longer flip it back); **(b)** power-cycle the **car** and reconnect:
      each toggle reads back exactly as set (NVS `t_wifi`/`t_bt`/`boot_autojoin`); **(c)** change
      the **mode on the car's own button** (or from a second phone), then kill + reopen the app: it
      comes back on that mode — a change to speed made the same way survives too; **(d)** add or
      delete a saved router from a second phone, then restart this app: the registry matches the
      car; **(e)** flip the D-pad/Joystick pill and the "auto-join saved router" switch, kill +
      reopen: both remember; **(f)** park the app on another screen, change a toggle **on the car**,
      then return to Remote: the panel re-reads within a beat (focus-gain `REQ_STATE`), without
      touching either link. Also confirm the clamp: with one transport OFF, flipping the other OFF
      is refused and the reply re-states the live state (both can never be off).

## U-112 round — reset while pairing BT + own hotspot · freeze using the page with the app connected (2026-10-14, firmware 1.3.11 — DEVICE VERIFY PENDING)

> Flash **1.3.11** (supersedes 1.3.9, which IS on the owner's car). Root-cause
> round for the post-1.3.9 report; the field record showed free_heap 13-18 kB.
> Run sheet: `TRACKS/RUNSHEET.md`. Watch the serial for the new `[HEAP]` /
> `[SCAN] refused` lines — they are this round's evidence.

- [ ] **U-112-1 — ⭐ Bluetooth + own hotspot together, no reset.** Power the
      car (1.3.11), pair BT, and join `2WD1MCar_WiFi` on the same phone.
      Both links live for >= 5 min: the car does NOT reset, the app stays
      connected on BT, and the crash counters in `/status` do not move
      (previously: reset at crash 757 during this exact sequence).
- [ ] **U-112-2 — ⭐ the page + the app, no freeze.** App connected over Wi-Fi
      (live telemetry updating); open `http://<car-ip>/` in the phone
      browser and load the page repeatedly. The app's telemetry keeps moving
      WHILE the page loads (no multi-second freeze), the page renders
      completely, and the car does not reset.
- [ ] **U-112-3 — an undrained reader cannot own the loop.** With the app
      connected, open the page and switch away mid-load (browser stops
      reading): the serial shows `[HTTP] root page paused (no client
      progress after 2 attempts)` within ~a second and the app keeps
      receiving STATE. Reloading the page still delivers it in full.
- [ ] **U-112-4 — the scan answers honestly on a low heap.** Tap Search for
      networks while the app is connected: either the list appears, or the
      app shows BUSY within a moment (`ROUTERS;SCAN;BUSY`) — never an 8 s
      wait ending in an EMPTY list with no reason. Serial shows
      `[SCAN] refused: low heap` when refused.
- [ ] **U-112-5 — telemetry degrades under pressure, never black-holes.**
      Serial under load (page + app + scan): `[HEAP] status broadcast
      deferred (free=…)` may appear, and is always followed by
      `resumed (free=…)` within <= 4 s while the load continues. The app's
      telemetry never goes silent for longer than a few seconds.
- [ ] **U-112-6 — if it STILL resets or freezes: capture the serial.**
      `python tools/serial_capture.py COM<port> 60 u112.log` across the
      event, and report the `[CRASH] rtc: …` line (phase + task + heap) from
      the next boot. That line names the operation; without it the freeze
      cannot be pinned (every historical capture predates the breadcrumb).
- [ ] **U-114-1 — `/status` reports the truth (the U-114 fix).** Open
      `http://<car-ip>/status` and read `tele_params` — it must be
      `freq=1600, vyse=0` (not `freq=0`/empty). Then toggle Wi-Fi / Bluetooth /
      boot-auto-join in the app and reload `/status`: `wifi_enabled`,
      `bt_enabled` and `boot_autojoin` must match what you toggled. Before this
      fix they reported a neighbour's value (`1600`/`0`), which the app then
      ADOPTED — so also confirm the app's Connectivity panel still shows the
      toggles you set, not flipped ones.

## U-111 round — real Bluetooth pairing + a hotspot that joins + car↔app state round-trip (2026-10-14, firmware 1.3.9 — DEVICE VERIFY PENDING)

> Flash **1.3.9** (supersedes 1.3.8 / 1.3.7 / 1.3.6 — none flashed; 1.3.9 also
> deletes the Internet/relay method, U-111b). Third pass on the
> owner's report: Bluetooth "appears but won't pair", the car's own hotspot
>
> Step-by-step run sheet for this pass: `TRACKS/RUNSHEET.md`.
> sometimes won't connect, flaky Wi-Fi with an occasional freeze — plus the
> app↔car settings round-trip the owner asked for.
>
> **Before testing, forget the old `4WD CAR` bond AND any stale `2WD1MCar_WiFi`
> profile** (Android caches both). Flashing 1.3.8 is a version change, so the car
> wipes its saved routers + transport toggles on first boot (clean start, both
> transports ON, auto-join ON).

- [ ] **U-111-1 — ⭐ Bluetooth actually PAIRS now.** Forget `4WD CAR` in Android
      Settings → Bluetooth. Power the car (1.3.8) and pair to `2WD1M Car`:
      **no PIN is asked** (SSP "Just Works"); if a PIN is ever requested it is
      `1234`. The bond completes and the app's Bluetooth link opens. The old build
      answered Android's PIN request with an EMPTY PIN, so this never worked.
- [ ] **U-111-2 — ⭐ the phone joins `2WD1MCar_WiFi` first try.** Forget/re-add the
      network once (Android caches a stale profile against an open AP). The car's
      hotspot appears within ~5 s of boot and the phone gets `192.168.245.x`;
      `http://192.168.245.1/status` answers.
- [ ] **U-111-3 — no AP retry storm in the log.** With no router saved (STA down),
      the boot log shows the own AP come up once (`Own AP active: …`) and does NOT
      repeat the softAP bring-up every pass.
- [ ] **U-111-4 — ⭐ the app shows the car's settings on connect (the round-trip).**
      Connect (BT or Wi-Fi) with a FRESH app profile: the Wi-Fi / Bluetooth /
      Boot-auto-join toggles show the car's real values immediately (both ON by
      default after the 1.3.8 flash) — the app no longer shows "don't know".
- [ ] **U-111-5 — ⭐ a change round-trips and survives a power cycle.** Toggle
      Boot-auto-join OFF in the app; the car confirms and the app shows OFF.
      **Power-cycle the car** — it returns with auto-join OFF (persisted). Turn it
      back ON. (Wi-Fi/Bluetooth likewise; both-off is clamped to Wi-Fi ON so the
      car can never vanish.)
- [ ] **U-111-6 — freeze: capture the reset reason + phase (STILL OPEN).** If the
      car still freezes, reconnect and read the app/OLED restart reason, reset count
      and **crash phase** (U-106 breadcrumb). This is the evidence that names the
      cause; U-111 removes one plausible cause (the AP retry churn) but does NOT
      claim the freeze fixed.

- [ ] **U-111-7 — the Internet method is GONE (U-111b, 1.3.9).** The OLED's
      link rows only ever read `Bluetooth : …` / `WiFi : …` (never `Internet`
      / `WSS`), the boot log has no `[RELAY]` lines, `grep -ri relay` over the
      sources is empty, and the app offers exactly TWO methods (Bluetooth,
      WiFi (LAN)) with no Internet pill anywhere. Nothing dials a cloud relay.
## U-110 round — OLED format + Bluetooth pairing + honest BT state (2026-10-14, firmware 1.3.7 — DEVICE VERIFY PENDING)

> Flash **1.3.7** (supersedes 1.3.6 — never flashed). From the owner's post-flash
> report: OLED last-two-lines layout, Bluetooth "appears but won't pair", flaky
> Wi-Fi with an occasional manual-restart freeze, and a stale app reconnect
> prompt.

- [ ] **U-110-1 — ⭐ the OLED last-two-rows read exactly this.** With both
      transports ON the two frames alternate ~1 s:
      `Bluetooth : 2WD1M Car` / `Type : SPP`, then `WiFi : <ssid>` /
      `IP : <car IP>`. With a single transport enabled only that frame shows.
- [ ] **U-110-2 — ⭐ the phone pairs to `2WD1M Car`.** **FORGET the old `4WD CAR`
      pairing first** (the name changed). The car appears in the BT list as
      `2WD1M Car`; pairing succeeds (PIN 1234 if asked) and the app's Bluetooth
      link opens.
- [ ] **U-110-3 — the BT stack is up, or the log says so.** At boot, either
      `[POWER] Bluetooth advertising…` prints, or `[BT] begin refused` followed
      by a retry (the stack is genuinely up — not a masked failure).
- [ ] **U-110-4 — Wi-Fi freeze: capture the reset reason + phase.** If the car
      still freezes/restarts on Wi-Fi, reconnect and read the app/OLED restart
      reason, reset count and **crash phase** (U-106 breadcrumb). This is the
      evidence that names the cause — it is NOT claimed fixed in 1.3.7.
- [ ] **U-110-5 — the app no longer nags while connected.** With the car live on
      its Wi-Fi link, the "Connection lost / Reconnect to your car?" prompt does
      NOT appear; if the link really drops it appears as a CENTERED modal
      (dimmed backdrop in the middle of the screen), not a bottom banner.
- [ ] **U-110-6 — the car-restart prompt is also centered.** After a real restart
      the "Car restarted" prompt shows as a centered modal with
      Reconnect / Leave / Cancel.

## U-109 round — the car's own hotspot comes up at boot (2026-10-14, firmware 1.3.6 — DEVICE VERIFY PENDING)

> Flash **1.3.6** (supersedes 1.3.5 — never flashed). Benchtop capture with
> `python tools/serial_capture.py COM7 20 <out.log>`. The bug: the boot softAP was
> skipped (`[RADIO] skip-softAP/sta-busy`) and `/status` `ap` read `""`, so the phone
> could neither join the hotspot nor be found by the app's discovery sweep.

- [ ] **U-109-1 — ⭐ the own hotspot is actually up after boot.** Power-on 1.3.6, wait ~5 s:
      in the phone's Wi-Fi list `2WD1MCar_WiFi` appears **without** the car ever having
      joined a router. (No `[RADIO] skip-softAP/sta-busy` line at boot; the bring-up line
      `Own AP active: 2WD1MCar_WiFi` prints.)
- [ ] **U-109-2 — `/status` `ap` is non-empty.** GET `http://192.168.245.1/status` (phone on
      the car's hotspot): `"ap":"2WD1MCar_WiFi"` — not `""`.
- [ ] **U-109-3 — the app finds the car with no router involved.** Open the app's
      Connect/Link screen with the phone on `2WD1MCar_WiFi`: the discovery sweep matches the
      car by own-AP name.
- [ ] **U-109-4 — boot log no longer prints the LEDC errors.** The `E ledc: LEDC is not
      initialized` lines that followed `[BOOT] Restored mode=…` are gone (the motor guard).
- [ ] **U-109-5 — a retired stored mode cannot boot the car into COMING SOON.** (Refit/testbed
      only) with a donor-era `mode` in NVS, the boot log says
      `[BOOT] Restored mode=… is not LIVE in v2 - keeping 4WD4M` and the OLED/panel shows 4WD4M.

## U-106 round — crash-TIME evidence survives a PANIC (2026-10-13, firmware 1.3.6 — DEVICE VERIFY PENDING)

> Flash **1.3.6** (supersedes 1.3.5 — never flashed). The bench car is TETHERED on **COM7**;
> capture with `python tools/serial_capture.py COM7 20 <out.log>` (a reset shows the banner).
> Goal: a PANIC reports the **operation + task + heap-at-crash** instead of `lastphase=''`.
> This is the fix for the field crash table (board `1FB608`: ~754 `PANIC`, every phase empty).

- [ ] **U-106-1 — the boot banner names the last crash's operation.** Power-on 1.3.6, capture 20 s:
      the `[CRASH]` line still prints, and when the record carries RTC data a second line
      `[CRASH] rtc: marks=… phase='…' task='…' heap=… minHeap=… atMs=…` follows it.
- [ ] **U-106-2 — ⭐ reproduce the reset; the phase is no longer empty.** Drive over Bluetooth, then
      connect a second phone over BT (the reported restart trigger). After the reset the banner's
      `rtc:` line names a real phase (`bt-read` / `bt-begin` / `ws-evt`) and the task that died —
      NOT `phase=''` — plus the heap at that instant.
- [ ] **U-106-3 — the Wi-Fi connect path is named too.** Trigger the Wi-Fi freeze (switch/select a
      saved router, open the page): the reset names `wifi-rejoin` / `wifi-connect` / `web` and the
      crash heap.
- [ ] **U-106-4 — `/status` carries the crash-TIME fields.** GET `http://192.168.245.1/status`:
      `last_crash_phase` matches the serial `rtc:` phase, and `last_crash_heap_at_crash`,
      `last_crash_heap_min`, `last_crash_task`, `last_crash_millis`, `live_min_heap` are present
      (non-zero on a crashed car).
- [ ] **U-106-5 — the heap low-water is believable.** On a car that has run a while,
      `live_min_heap` / `last_crash_heap_min` fall well below the ~176 KB boot heap — the ~12 KB
      the DB reported is the suspicion this round exists to confirm.

## U-107 round — OLED last-two-lines rule (2026-10-13, firmware 1.3.6 — DEVICE VERIFY PENDING)

> Same 1.3.6 flash as U-106. The last two OLED rows follow the **U-105 Wi-Fi / Bluetooth
> toggles** (set them from the app's Connectivity panel or `WIFICFG;WIFI;ON|OFF` /
> `WIFICFG;BT;ON|OFF`). Watch the panel; each frame (~1 s).

- [ ] **U-107-1 — both ON → BT ⇄ Wi-Fi alternate.** With both toggles ON, the last two rows
      alternate "Bluetooth / <advertised name>" ⇄ "Wifi / SSID:<name>" / "IP:<ip>" about once a
      second.
- [ ] **U-107-2 — the Wi-Fi frame's last line alternates name ⇄ IP.** In the Wi-Fi frame the
      bottom line flips "SSID : <name>" ⇄ "IP : <ip>" ~1 s.
- [ ] **U-107-3 — one ON → that frame only.** Turn Bluetooth OFF: the rows stay on the Wi-Fi frame
      with no alternation. Turn Wi-Fi OFF instead: the rows stay on the Bluetooth frame.
- [ ] **U-107-4 — the advertised BT name is real.** The Bluetooth frame shows the name the radio
      actually advertises (`Config.h` `BT_SPP_NAME`, "4WD CAR") — one source, not a second literal.
- [ ] **U-107-5 — a relay (Internet) link keeps its own frame.** With a relay configured and
      connected, the rows show "Internet : WSS" + IP (no BT/Wi-Fi alternation).

## U-108 round — fresh start + timestamps + auto-join labels + Reset car data (2026-10-13, firmware 1.3.6 — DEVICE VERIFY PENDING)

> Same 1.3.6 flash as U-106/U-107. The car has `FACTORY;RESET` (wipes NVS + counters),
> `TIME;<epoch>` (app clock sync), `TIME?` (reads epoch + config_epoch), and
> `botcfg/config_epoch` stamped on config writes. The app has `resetCarData()` (sends
> FACTORY;RESET + wipes local storage) and a red "Reset car data" button in the
> Remote settings panel. The two auto-join toggles are now clearly labelled:
> "Boot auto-join (car)" vs "Auto-join saved router (app)".

- [ ] **U-108-1 — FACTORY;RESET wipes the car clean.** Send `FACTORY;RESET` (app button or
      raw line): reply `FACTORY;CLEARED`. After a power-cycle: the car boots on its own
      hotspot `2WD1MCar_WiFi`; STATE shows `SSID=2WD1MCar_WiFi` (no router); STATE `;WIFI=ON`,
      `;BT=ON`, `;AUTOJOIN=ON`; OLED shows the AP IP `192.168.245.1`; saved router list
      (`NETW;`) contains only `2WD1MCar_WiFi`; the boot/crash counters are `boot=1`,
      `crash=0`; the crash record is dropped (`reset_reason` gone).
- [ ] **U-108-2 — TIME;<epoch> + TIME? work.** With the car connected, the app sends
      `TIME;<unixEpoch>` on every connect. Send `TIME?` (raw): reply `TIME;<now>;<configEpoch>`
      where `now` = epoch + elapsed, and `configEpoch` = last config-write stamp. After a
      `WIFICFG;<ssid>;<pass>` store, send `TIME?` again: `configEpoch` has advanced (non-zero,
      greater than before).
- [ ] **U-108-3 — config_epoch stamped on config writes.** Do each: toggle Wi-Fi OFF→ON,
      toggle BT OFF→ON, toggle AUTOJOIN OFF→ON, `ROUTERS;ADD;X;pass`, `ROUTERS;USE;X`,
      `ROUTERS;DEL;Y`, `ROUTERS;CLEAR`. After each, `TIME?` shows a new `configEpoch` (each
      write advances the stamp). `WIFICFG;RESET` also stamps it.
- [ ] **U-108-4 — app Reset car data button works.** In Remote screen → Settings (⚙) panel,
      scroll to the bottom "Reset car data" red button. Tap → destructive confirm dialog
      (`testID: reset-car-data`). Confirm: the car receives `FACTORY;RESET` (serial shows
      `[FACTORY] botcfg namespace cleared`), the app clears all car AsyncStorage keys, and
      shows "Car data reset — power cycle the car for a fresh start" success toast. The
      Remote panel resets to defaults (both toggles ON, no router list, auto-join ON).
- [ ] **U-108-5 — auto-join labels are clear.** In Remote settings panel: the CAR toggle
      reads "Boot auto-join (car)" with `power` icon and caption "On power-up the CAR
      rejoins its last router — off keeps it on its own hotspot." The APP toggle reads
      "Auto-join saved router (app)" with `refresh-cw` icon and caption "When you open
      the car, the APP switches it to the strongest saved router it hears." Distinct
      accessibility labels present. CarProfileCard shows "Auto-join saved router (app)"
      and cross-references the car setting.
- [ ] **U-108-6 — on-connect epoch sync.** On every connect (SPP / BLE / WiFi), the app
      sends `TIME;<epoch>` alongside `REQ_STATE` (capture serial: `TIME;1760000000`
      followed by `REQ_STATE`). The car's `TIME?` reply reflects the adopted epoch.

## U-105 round — transport toggles ride, beacon never parked, one own-hotspot name (2026-10-13, firmware 1.3.5 — DEVICE VERIFY PENDING)

> App half of this round (the Remote "Connectivity" panel: Wi-Fi / Bluetooth / auto-join toggles)
> is the `genumsolutions-app` rebuild (3.2.7, same-version JS-only OTA — force-close the app twice
> to load it). These are the CAR-side rows. Flash 1.3.5 first. The toggle rows can also be driven
> unattended: `python tools/bench_u90_u92.py <car-ip>` runs P4-1..P4-5 (query-only + a BT round
> trip; the Wi-Fi-off half is here because it kills the bench's own web link).
>
> **The old parallel + power-save settings are GONE (`WIFICFG;PARALLEL` / `WIFICFG;APSAVE` are
> not recognised — the app no longer shows the buttons either).** The three toggles are
> `WIFICFG;WIFI;ON|OFF` / `WIFICFG;BT;ON|OFF` / `WIFICFG;AUTOJOIN;ON|OFF; all default ON; Wi-Fi
> and Bluetooth can never BOTH be off.**

- [ ] **U-105-1 — first flash: both transports open at once.** Fresh 1.3.5 boot: serial `[FIRST-BOOT]`
      wipes clean; the own hotspot `2WD1MCar_WiFi` and Bluetooth `4WD CAR` are BOTH up simultaneously
      — a second phone's scan sees the AP while the first drives over BT, and STATE frames arrive on
      both (this is the "parallel" default — always-on, no teardown).
- [ ] **U-105-2 — `WIFICFG;WIFI;OFF` stops the web layer; `;ON` brings it back.** Send
      `WIFICFG;WIFI;OFF` (app toggle or raw) → reply `WIFICFG;WIFI;OFF`. The AP disappears from a
      phone scan and :80/:81 stop answering; Bluetooth keeps working (drive over BT). Send
      `WIFICFG;WIFI;ON` → the AP `2WD1MCar_WiFi` returns. Power-cycle: the setting persists.
- [ ] **U-105-3 — `WIFICFG;BT;OFF` stops Bluetooth; `;ON` brings it back.** Send `WIFICFG;BT;OFF` →
      reply `WIFICFG;BT;OFF`; `4WD CAR` is gone from a phone's BT scan while the web/AP link (and its
      STATE) keeps working. `WIFICFG;BT;ON` restores it. Power-cycle: persists.
- [ ] **U-105-4 — never both OFF.** With Wi-Fi OFF, send `WIFICFG;BT;OFF`: it is REFUSED (reply stays
      `WIFICFG;BT;ON`, serial shows the both-off clamp) so the car can never be left with no
      transport. Power-cycle with both off is impossible by construction.
- [ ] **U-105-5 — toggles survive a drive session + power cycle.** Toggle Wi-Fi OFF mid-session while
      driving over Bluetooth; the car does not drop the BT link and does not reboot (no watchdog
      feed change). Power-cycle: toggle states are exactly as set (STATE `;WIFI=`/`;BT=`/`;AUTOJOIN=`
      and /status `wifi_enabled`/`bt_enabled`/`boot_autojoin` agree).
- [ ] **U-105-6 — boot auto-join toggle.** `WIFICFG;AUTOJOIN;OFF` then power-cycle with a reachable
      saved router: the car boots on its own hotspot and does NOT join the router. `;ON` restores
      the boot hop to the last-switched router.
- [ ] **U-105-7 — ⭐ the own hotspot name is `2WD1MCar_WiFi` EVERYWHERE.** One phone scanning sees
      exactly ONE own network: `2WD1MCar_WiFi` (open, 192.168.245.1). No `2WD1MCar_WiFi`, no
      `WirelessCar_Wifi` on the wire, in the app's registry, in the page dropdown, or on the OLED
      fallback (car with no STA: OLED shows `Wifi : 2WD1MCar_WiFi` / `IP : 192.168.245.1`, never a
      bare name or `192.168.4.1`).
- [ ] **U-105-8 — ⭐ an existing saved router survives the flash-and-settle.** This flash wipes the
      router surface ONCE (fresh install). Add a router + switch to it, power-cycle: the car returns
      to it (auto-join ON) and the router is listed again. Then **delete it with a DIFFERENT CASE**
      (`ROUTERS;DEL;<Name>` vs the case it was saved with) and power-cycle: it stays deleted — the
      case-insensitive delete removed the row AND the active pair (pre-fix it answered "Not saved"
      and the router survived the reboot).

## U-98 round — a flash starts clean, a boot returns to the last-switched router (2026-10-11, firmware 1.3.0 — DEVICE VERIFY PENDING)

> Owner: *"clear all the other saved router datas and only have its own data each time i flash the
> car … the car is clean and fresh always"* · *"the car should always go to the last switched router
> network always; if it is not available it should show its own router …"* · *"i deleted the saved
> router but the car restarted with the old router that i was previously connected"* · *"the car is
> stuck on one of the outside router and not even showing its own webpage"*. **Flash 1.3.0 first** —
> the FIRST boot after this flash must come up with an EMPTY router registry (the `[FIRST-BOOT]` line).

> **SUPERSEDED 2026-12-01 (invariant 19):** a flash no longer erases the router registry, so the
> `[FIRST-BOOT] ... erased` line below is gone. Keep U-98-3 (boot returns to the last-switched
> router) as the live row; for a clean slate now, run `FACTORY;RESET` and re-add the router.

- [ ] **U-98-1 — the first boot after a flash is clean.** Right after flashing 1.3.0 the serial shows
      `[FIRST-BOOT] firmware 1.3.0 is a fresh install - saved router/config NVS erased`. The saved
      router list (`NETW;` / the page dropdown) contains only `2WD1MCar_WiFi`; no pre-flash router
      survives. This runs ONCE — a later power-cycle of the same 1.3.0 wipes nothing.
- [ ] **U-98-2 — same-firmware power cycles KEEP the routers (U-84).** Add a router, power-cycle the
      car (NO re-flash): the router is still saved, no `[FIRST-BOOT]` line, and the boot log shows the
      return-to-router attempt. The wipe must never fire on a plain power cycle.
- [ ] **U-98-3 — boot returns to the last-SWITCHED router.** With a reachable router saved,
      power-cycle: serial shows `[WIFICFG] boot: returning to last-switched router "<ssid>" (full
      budget)` and the car associates (STATE `SSID=` = the router, a real DHCP IP). The own hotspot is
      up the whole time (a phone scan can see `2WD1MCar_WiFi` during the attempt).
- [ ] **U-98-4 — ⭐ the deleted router does NOT come back (the owner's report).** Save router A and
      switch to it, then **delete A** (`ROUTERS;DEL;A`, page or app). Power-cycle. The car must NOT
      return to A — it comes up on its own hotspot (`2WD1MCar_WiFi`, `192.168.245.1`). Pre-fix it
      re-joined A from the surviving last-good pair. Confirm `NETW;` no longer lists A.
- [ ] **U-98-5 — an unreachable last-switched router still ends on the own hotspot.** Save router B,
      switch to it, then turn B OFF. Power-cycle: the car spends the full budget on B, then
      `WiFi STA gave up (router unreachable) - AP-only mode`; `2WD1MCar_WiFi` is joinable and the page
      loads at `192.168.245.1`. It must never sit on B with no reachable page.
- [ ] **U-98-6 — "back to my own hotspot" then power-cycle stays on the own hotspot.** From a router,
      pick `2WD1MCar_WiFi` (page dropdown / app), let it return, then power-cycle: the car comes up on
      its own hotspot and does NOT hop back to the router (the last-good pair was cleared with the
      stored pair). STATE `SSID=` shows the AP / no router association.
- [ ] **U-98-7 — WIFICFG;RESET and ROUTERS;CLEAR wipe the last-good pair too.** With a router set, send
      `WIFICFG;?;RESET` (or `ROUTERS;CLEAR`), then power-cycle: the car stays on its own hotspot;
      nothing re-joins.
- [ ] **U-98-8 — the OLED network row is "pronto" (P2).** With the car on a router, watch the OLED's
      network row as the signal changes (walk away/back): the RSSI %/IP line refreshes within about
      half a second, and it still snaps immediately when the network actually switches (U-72). In the
      page's DevTools, the WebSocket status frame must still arrive about **once** a second — the
      extra-row cadence is 500 ms but the broadcast stays 1 Hz.

## U-95 round — evidence gathering + the reset loop itself (2026-10-06/07, firmware 1.2.3 — DEVICE VERIFY PENDING)

> Owner report was `_the car resets again and again_` with no cause attached. Nothing could name a
> cause: the only reset diagnostic was a Serial line, the bench car has no serial cable, and
> `.trigger_panic = true` meant a hung `loop()` reported `PANIC` instead of `TASK_WDT` — so the one
> label that would have identified it was unreachable. **This round makes the resets legible; it does
> not claim to have cured them.** Commits `883626b` (record), `29b8eaf` (page-send budget + watchdog
> feed), `83ecf15` (idle attribution), `d78c27d` (relay guards).

- [ ] **U-95-1 — flash 1.2.3 and read the record BEFORE anything else.** (Covers 1.2.0's record,
      1.2.1's WebSocket watchdog feeds, 1.2.2's router-switch + scan work, 1.2.3's page/status Phase 3
      — one flash, whole round.)
      After the first boot, open
      the car's page: the header carries a restart row and `/status` carries `reset_reason`,
      `boot_count`, `crash_count`, `last_crash_phase`, `last_crash_heap`, `phase`. Record
      `boot_count` and `crash_count`. A `boot_count` climbing with `crash_count` tracking it means the
      loop is still happening and the record will now say which phase.
- [ ] **U-95-2 — the reset reason is honest.** Force a reset (power-cycle is a *clean* reset and must
      NOT be counted as a crash — that distinction is the point of U-95-4). To see a fault, force a
      real hang and let the watchdog fire; expect `TASK_WDT`, **not** `PANIC`. If the banner still says
      `PANIC`, `trigger_panic` has not been reconfigured — stop and report, do not continue the sheet.
- [ ] **U-95-3 — the page no longer resets the car on a slow client (U-95/F-77).** This was the
      confirmed reset cause: the send budget was 6000 ms against a 5000 ms watchdog, and a client that
      stopped reading reset the car *every time*. Test: connect a phone to the car's own hotspot, load
      the page, and while it loads put the phone in aeroplane mode so the socket stops draining. The
      car must serve a truncated page and **stay up**. Confirm `boot_count` and `crash_count` are
      unchanged afterwards. If the car resets here, F-77 is not fixed — report immediately.
- [ ] **U-95-4 — a clean power cycle must not inflate the crash count.** Power-cycle the car five
      times deliberately while trying something. `boot_count` rises by 5; **`crash_count` must not
      move**, and the restart row must keep showing the *last real fault*, not disappear. If
      `crash_count` rises on clean power-ons, the reason classification is wrong.
- [ ] **U-95-5 — an idle crash is not blamed on the last operation.** Serve the page once (so the
      record is written as `http-root`), then leave the car completely idle and cause a fault. The
      recorded phase must be empty/idle, **not** `http-root`. This is the `83ecf15` fix: the idle
      transition used to be rate-limited away, so a parked-car crash inherited the last operation.
- [ ] **U-95-6 — the relay sheet still CANNOT be run on 1.2.4, by design.** `RELAY_HOST` ships `""` and
      the `armed-handshake` gate refuses any config that arms it while the TLS handshake runs on the
      loop task with a 120 s timeout against a 5 s watchdog (F-84). **The fix is DRAFTED on branch
      `feat/relay-phase2-own-task` (2026-10-10):** the dial moves to its own FreeRTOS task, after which
      arming passes the gate. But that branch is UNCOMPILED and unflashed, so T-REL-1..4 stay blocked on
      `main` until it builds, ships, and `RELAY_HOST` is set. Do not work around the gate on `main`.
- [ ] **U-95-7 — the switch teardown walks all the way to `WiFi.begin()` (1.2.2, Phase 2a).** Car on
      router X, phone on X: pick router Y → `REPLY=ROUTERS;USED;Y`, then serial `[RADIO]` steps in
      order — `rejoin/mode-AP` → (confirmed by `getMode()`, no `rejoin/mode-AP-not-taken` breadcrumb)
      → `rejoin/softAP` → raise → `WiFi.begin` — and the car actually arrives on Y (phone on Y can
      reach `192.168.245.1`). The own hotspot may blink once at the softAP step (beacon restart) but
      returns; it must never stay down. `ROUTERS;USED;Y` alone proves nothing — verify association.
- [ ] **U-95-8 — the retry's disconnect and begin never share a pass (1.2.2, Phase 2b).** Configure a
      router with a WRONG password and switch to it: serial shows `retry/disconnect` on one pass and
      `retry/begin` on a LATER pass (distinct `[RADIO]` breadcrumbs, never back-to-back), the car
      never resets mid-retry, and after a successful session the 10 s backoff has restarted (the
      retry does not fire the instant the step machine starts walking).
- [ ] **U-95-9 — the scan answers honestly (1.2.2, Phase 2c).** Tap scan twice quickly: first tap →
      `Scanning for networks...` (green), second tap → `The car is busy - try the scan again in a
      moment.` shown in the REFUSAL colour. If the second tap also says `Scanning...`, the handler
      is claiming STARTED for a scan it never started — report immediately.
- [ ] **U-95-10 — the scan list is ranked and one-row-per-radio (1.2.2, Phase 2c).** In range of two
      routers broadcasting the SAME name: the list shows BOTH (one row per radio/BSSID), strongest
      first overall, the same radio never appears twice, and at most 12 rows arrive. Name-dedupe
      would show one row; radio-order would shuffle the strengths — both are the failure.
- [ ] **U-95-11 — no scan during a switch (1.2.2, Phase 2c).** Tap a router switch, then immediately
      tap scan: `The car is busy` (a scan kicked mid-join races the driver and returns garbage), never
      `Scanning...` + a junk list. After the switch resolves, scan works again normally.
- [ ] **U-95-12 — MODECYCLE walks both ways (1.2.3, Phase 3a).** From the page's note area (or app /
      relay), send `MODECYCLE` → the mode advances one registry row; `MODEPREV` steps back; `MODECYCLE`
      on the last row wraps to the first, `MODEPREV` on the first wraps to the last — the `#mode`
      readout and the dropdown both track (F-57), no NACK for the three tokens.
- [ ] **U-95-13 — the status data carries the network facts (1.2.3, Phase 3b).** `/status` (or the
      page's WS frame) now shows `station_ip`/`ap_ip`/`broadcast_ip`/`subnet` all populated while the
      AP is up (broadcast must be `192.168.245.255`, NOT empty — `WiFi.softAPBroadcastIP()` is called
      for the first time anywhere in this repo), and after a scan every entry of `scan` has
      `channel`/`own`/`saved`/`current`. A row naming the car's own hotspot must have `own:true`; a
      saved router `saved:true`; the network the STA is associated to `current:true`. Old app rows
      must still parse (`ip`/`ssid`/`networks` unchanged).
- [ ] **U-95-14 — the page's network table (1.2.3, Phase 3c).** On the car's page: tap **Scan** →
      `Scanning for networks...`, then a table with the headings Network/Signal/Ch/Flags appears with
      >=44px rows inside its own scroll region (the page itself never scrolls). The car's own hotspot
      appears as a labelled row with the OWN flag even when the scan did not list it; tapping it
      answers `ROUTERS;USED;2WD1MCar_WiFi` and the phone ends up back on the car's hotspot. Tapping an
      UNSAVED network shows a refusal-coloured note and sends nothing. The status rail shows the
      Hotspot (`j.ap`) and Bcast (`broadcast_ip`) lines, not `--`.
- [ ] **U-95-15 — the reconnect backs off and respects a hidden tab (1.2.3, Phase 3c).** Kill the
      car's AP while the page is open: the Conn line goes Disconnected and reconnection attempts
      visibly slow down (1s, 2s, 4s, 8s, then every 15s — Serial shows one dial per attempt, no
      faster than the schedule). Put the phone in another app for a minute, return: the page
      reconnects IMMEDIATELY (no 3s limbo) and the Conn line returns to Connected. During the hidden
      minute the car must NOT see a reconnect attempt every 3s (the old fixed timer).
## U-92 round — own-hotspot: double entry gone, the return actually returns (2026-10-04, firmware 1.0.5 — DEVICE VERIFY PENDING)

> Owner: _"webpage has double entry of esps own hotspot please remove that too"_ · _"through
> the webpage the router is not switching to the esp own hotspot"_ · _"says, car switched to
> 4wdcar_wifi but doent switch that one, but switches to other router fine"_ · _"webpage doesnt
> show the router name but shows select router"_. **Flash 1.0.5 first** — the poisoned registry
> row heals itself at the first boot (watch for the `[ROUTERS] removed the car's own hotspot`
> line).

- [ ] **U-92-1 — the double entry is gone.** After flashing 1.0.5, the router dropdown (webpage)
      and the app list show the car's hotspot EXACTLY ONCE. If the registry was poisoned, the
      serial prints `[ROUTERS] removed the car's own hotspot from the saved list (U-92)` at
      boot.
- [ ] **U-92-1b — switching away still works (U-90 regression re-check).** After the guard
      rewrite (ADD/USE with a password now refuse the own name; every ordinary router name still
      adds/switches normally).
- [ ] **U-92-2 — "back to my own hotspot" actually returns.** Car on router X (phone on X):
      pick 2WD1MCar_WiFi from the dropdown → one `REPLY=ROUTERS;USED;2WD1MCar_WiFi`, then serial
      `[RADIO] rejoin/...` steps ending in **`WiFi STA left the router - back on the car's own
      hotspot`** — the car is genuinely AP-only and the phone must rejoin 2WD1MCar_WiFi to follow.
- [ ] **U-92-3 — the placeholder shows the truth.** The dropdown's first row reads
      `Now on: <network>` and follows every switch (own hotspot ↔ router); it is never a stale
      static "Select router".
- [ ] **U-92-4 — refusals hold.** `ROUTERS;ADD;2WD1MCar_WiFi;x` → one `ROUTERS;ERROR;Reserved`;
      `WIFICFG;2WD1MCar_WiFi;x` → one `WIFICFG;ERROR;Reserved`; a save via "Add router…" now
      shows `Saved on the car: <ssid>` (the STORED reply is parsed at last).

## U-90 round — stuck-router fix + selectable coming-soon modes (2026-10-04, firmware 1.0.4 — DEVICE VERIFY PENDING)

> Owner: _"the car seems stuck on one router and doesnt connect even if on same network"_ ·
> _"allow those comming soon too that changes the modes on the car too"_ · _"menu for router
> change is also not working"_. **Flash 1.0.4 (huge_app, upload.speed=115200) FIRST** — the fix
> is inside the rejoin step machine, so old firmware keeps the old behavior no matter what the
> page does.

- [ ] **U-90-1 — switching to the router the car is ALREADY on works.** Car associated to
      router X (or "stuck" on it): send `ROUTERS;USE;X` (webpage console or app). The driver
      must restart and re-associate with a FRESH lease — serial shows `[RADIO]
      rejoin/mode-AP_STA` → `rejoin/softAP` → `rejoin/begin`, and STATE's `IP=` reflects the
      new lease. (Pre-fix this "succeeded" instantly on the stale link and nothing changed.)
- [ ] **U-90-2 — switching AWAY actually leaves.** Car on router X: `ROUTERS;USE;Y` → the car
      associates to Y (NOT X) within the switch budget; STATE `SSID=` shows Y. Then switch
      back to X. Every switch must behave like the first one — the old bug made every later
      switch resolve on whatever network the car already held.
- [ ] **U-90-3 — the router menu drives the car.** From the phone: select a saved router in
      the page dropdown → exactly one `REPLY=ROUTERS;USED;<ssid>`; the "＋ Add router…"
      entry still stores + switches via WIFICFG; the dropdown NEVER auto-highlights a router
      on load (it must sit on "— Select router —" until the user acts).
- [ ] **U-90-4 — coming-soon modes are selectable and change the car.** The mode dropdown
      offers 4WD4M + PATH/OBS-US/OBS-IR/MANUAL/AUTO/2WD1M, the coming-soon ones labelled,
      ALL selectable. Pick OBS-US: the car's mode actually changes (OLED + `#mode` readout +
      app agree). Drive controls pause in a stub mode (expected, known to the owner); picking
      4WD4M restores drive.
- [ ] **U-90-5 — an unknown mode still refuses.** Send `MODE_ESP_SER`: exactly one
      `NACK;E=UNKNOWN_MODE`, the note area shows the refusal, the car stays put.

> ⚠ **SUPERSEDED by U-105 (1.3.5):** beacon PARKING is REMOVED (the beacon is never parked — only
> `WIFICFG;WIFI;OFF` stops it) and the "one transport powers the other down" arbitration rows below
> no longer describe 1.3.5 (both transports stay up when enabled). Rows kept as history.

## U-87 / U-88 round — beacon parks only while in use, one answer per command (2026-10-03, `5dddd5a` + `5e04df7` — DEVICE VERIFY PENDING)

> Owner: _"the esp's own router seems to be active for the connection even when the car is working
> with another external route … save power and energy as much as you can"_ · _"switching between
> the router is not working and the addition and editing and deleting of the router is not
> properly built in the app"_. Flash `5e04df7` (huge_app, upload.speed=115200) unless the bench
> flash from the U-88 verification is still installed. Backfilled 2026-10-04 from the commit
> bodies.

- [ ] **U-88-1 — one command, one answer (the headline).** From the webpage console: add a
      router → exactly ONE `ROUTERS;ADDED;<ssid>`; delete it → exactly ONE
      `ROUTERS;DELETED;<ssid>`; delete it again → exactly ONE `ROUTERS;ERROR;Not saved:<ssid>`.
      Before U-88 every Wi-Fi command ran twice — a delete that WORKED reported a failure. (The
      U-88 bench measured all of these at one answer each; re-confirm on your flash.)
- [ ] **U-88-2 — one switch, one rejoin.** `ROUTERS;USE` on a saved router drives the radio
      through exactly ONE rejoin sequence and reports `ROUTERS;USED;<ssid>` once (it used to
      drive two full rejoins — and USE also drove the app's router-switch prompt from U-80).
- [ ] **U-87-1 — idle: the beacon is up.** Car joined to a router, NO client anywhere:
      serial `Own AP active: 2WD1MCar_WiFi`, no `[POWER] … parked` line, and 2WD1MCar_WiFi visible in
      a phone scan. (Bench-proven after the U-87 correction; here for the owner's eyes.)
- [ ] **U-87-2 — in use: the beacon parks.** A client connected over WiFi for >20 s:
      serial `[POWER] router up - car hotspot beacon parked`, and the page KEEPS serving on the
      router's address (it is a beacon, not the web server). **STILL UNVERIFIED ON HARDWARE** —
      the bench could never reach the network the car's router was on.
- [ ] **U-87-3 — drop: the beacon comes straight back.** Disconnect the last client (or lose the
      router association entirely): 2WD1MCar_WiFi returns on its own. There must be NO state where
      the car believes the beacon is down while it is up, and no state with no way in.
- [ ] **U-87-4 — the first U-87 stays dead.** Boot the car onto a router the phone is NOT on,
      with no client: the beacon must STAY UP (idle = reachable, always). The pre-correction
      U-87 parked it here and the car became unreachable — this row is the regression net.

## U-79 round — webserver mode gone, transport power policy, page fixes (2026-10-03, `abb7297`, CI ✓)

> Flash `abb7297` (huge_app) FIRST. The app side needs the U-80 OTA (d97d6f1): force-close +
> reopen the app ×2. Full plan: genumsolutions-app `guide/PLAN-2026-10-03-U79-U80-ONE-WIFI-SETUP.md`.

- [ ] **U-79-1 — the trap is gone.** Open the car's web page → the mode dropdown has NO
      "ESP32 (WS)" / "ESP32 (CLIENT)" options; the remaining coming-soon modes are DISABLED and
      say "(coming soon)". Driving after opening the dropdown can no longer park the car in a
      dead mode (the `[MODE] set 4WD4M -> ESP32(WEBSERVER)` serial line from the owner log must
      never appear again).
- [ ] **U-79-2 — one Wi-Fi setup.** Sending `ESP_SER` / `ESP_CLI` (webpage console or BT) gets a
      `NACK;E=UNKNOWN_MODE` and the car STAYS in 4WD4M.
- [ ] **U-79-3 — power policy, idle.** Car with no client: Bluetooth advertising AND 2WD1MCar_WiFi
      up simultaneously (BT visible on the phone; hotspot visible in WiFi scan).
- [ ] **U-79-4 — power policy, one client.** Connect the app over WiFi → serial
      `[POWER] Bluetooth off - web client active` and BT disappears from the phone's scan.
      Then connect a BT-only client instead → `[POWER] Wi-Fi off - Bluetooth client active`.
- [ ] **U-79-5 — power policy, drop.** Disconnect everything → within ~3 s
      `[POWER] Bluetooth advertising` + `[POWER] Wi-Fi up`, both reachable again.
- [ ] **U-79-6 — boot prefers last-used transport.** Last session on Wi-Fi + power-cycle →
      `[WIFICFG] boot: will try last-good router "…"` and it rejoins. Last session on BT +
      power-cycle → `[BOOT] Last used: Bluetooth - staying on hotspot + BT` and NO router hop.
- [ ] **U-79-7 — router fallback of last resort.** Router OFF + power-cycle → back on
      2WD1MCar_WiFi within seconds (one 6 s window, U-71 semantics unchanged).
- [ ] **U-79-8 — page: speed slider drag-safe.** Drag the slider SLOWLY for >1 s — the thumb
      never jumps back mid-drag; on release the value sticks (the 1 s status sync must not
      fight the finger).
- [ ] **U-79-9 — page: one place for networks.** The router dropdown lists the saved routers +
      "＋ Add router…"; adding sends WIFICFG (stores AND switches); on switch the page shows
      "Switching… reconnects when this phone joins <ssid>" and the WS link drop is expected,
      then reconnects once the phone follows.
- [ ] **U-79-10 — no regression of the U-77 watchdog class.** Repeat the original repro
      (switch router, open webpage immediately): NO reboot; reset reason stays power-on.


## ⭐ MASTER RUN — one bench session, everything outstanding (2026-09-30, RC-PENDING)

> **Owner instruction 2026-09-30: finish all the code first, run the device tests at the end, as
> one round.** So this is the consolidated sheet. Rounds E, H, N and 1 below are the detail; this
> is the running order. **Do the SAFETY rows first (A, then B).**
>
> Everything in the "CI-proved instead" column no longer needs the car — that is the point of
> moving the F-41 gate into a unit test.

| # | Row | What it proves | Needs the car? |
|---|-----|----------------|----------------|
| **A** | **T1 + T19 (e-stop)** | Bluetooth drives; **EMERGENCY STOP raises no error and keeps its label** (F-52) | **YES — do first** |
| **B** | **T2 + T16 (speed/stop)** | Speed is real, `SPD0` **stops** and never becomes speed 100, `S`/`ESTOP` agree across methods (F-51 safety) | **YES — do first** |
| C | T3–T6 | Reconnect, link loss → safe stop, mode + speed persistence, STATUS text | YES |
| D | T4 + T17 | WebSocket row: drives, mode tokens, clean STATE JSON | YES |
| E | T7–T10 | Round-1 regression (verdicts still untranscribed — please record them) | YES |
| F | **T15** | **HTTP/REST: direction commands actually MOVE the car** (the 404 defect) | YES |
| G | T18a | `/status` in a browser first, then the JSON agrees with the app | YES |
| H | T20 | Trim / steering-limit edits raise no error; no stray mode row; car still drives | YES |
| I | T11–T14 | Phase B envelope wiring — **gate still OFF**, use a scratch build | YES (scratch) |
| J | T18b | HTTP row is NOT selectable (F-41 still holds) | **NO — CI-proved** (`transportGate.test.ts`) |
| K | T19b | A genuinely unsupported MODE token still says "not supported by this car" | YES |
| L | T20b | 2WD1M / self-balance: `SERVO90` centring + `TRIM<n>` still work | YES (other car) |
| M | — | Donors untouched: clean `git status` in the four other car repos | NO — desk check |
| N2 | **T21–T23 (Round 2)** | OLED link rows are real (no fake SSID/IP), `ROUTERS;USE` adds+switches without resetting, web page no longer flips the car's mode | **YES — flash v1.0.1+ first** |

**Record the verdict for every row you run** (PASS / FAIL / NOT RUN). The standing release rule
holds: no FIN-36 release tag and no sign-off until these are PASS on hardware.

## Round E — Connection-Manager Phase B acceptance (T11–T14, 2026-09-30, READY — gate still OFF)

> **This car is the ONLY test target for the envelope work** (owner scope ruling 2026-09-30:
> donor cars wireless/2WD/balance/remote are not test targets and must not change). Plan:
> `guide/PLAN-2026-09-30-CONNECTION-MANAGER-ROADMAP.md` §4.
>
> **No firmware change ships with this round.** Phase B is app-side only: the JSON envelope is
> translated to the wire lines this firmware ALREADY understands (`F`/`SPD<n>`/`SERVO<n>`/
> `STEER<n>`/`TRIM<n>`/`4WD4M`/`REQ_STATE`/`ROUTERS;*`/`WIFICFG;*`). So the car stays v1.0.1
> and this round is an ACCEPTANCE round, not a firmware round — if a row fails, the fix is in the
> app's translation layer, never in a new token on the car (F-21/F-23/FIN-23/24).
>
> **HOW TO RUN IT:** the intake ships OFF (F-41 — nothing is user-selectable until it is proven
> here). To exercise it, flip `setEnvelopeIntakeEnabled(true)` in a scratch build
> (`mobile/src/transports/envelopeWiring.ts`) — NOT in a shipped build — and drive it from the
> dev console / a temporary hook. Then T11–T14. Record PASS/FAIL/NA per row with a note; no
> "all fine" summaries.

### T11 — every envelope type drives the car over BT

- [ ] Flip the gate, pair to `4WD CAR` over BT, then send each of: `{type:"drive",dir:"F"}`,
      `{type:"speed",value:140}`, `{type:"servo",value:90}`, `{type:"steerLimit",value:30}`,
      `{type:"trim",value:5}`, `{type:"mode",token:"4WD4M"}`, `{type:"requestState"}` — the car
      responds to every one exactly as it does to the hand-written line (wheels move, `STATE;`
      echoes `SPD`/`TRIM`, `CAPS;` still lists `4WD4M:LIVE`).
- [ ] Wheels stop moving at `SPD0`/`S` the instant the command is sent — no lag introduced by the
      extra translation hop.

### T12 — the SAME envelopes over the car's WebSocket (AP `2WD1MCar_WiFi`, ws :81)

- [ ] Repeat T11's full list over WS. Every row behaves identically to BT — **the envelope must not
      care which link carries it** (that is the whole premise of the additive form).
- [ ] Repeat T11's rows once more with the phone on the **home-router** WS if a `ROUTERS;USE`
      entry exists, so the STA path is covered too.

### T13 — malformed envelopes FAIL CLOSED with a readable reason

- [ ] Each of these emits **nothing at all** on the wire and returns its error (no wheel twitch,
      no partial command, no timeout on the car): `{v:99,...}` (bad version) · `{type:"mode",
      token:"obstacle_avoid"}` (free-text name — the FIN-23 registry is the only vocab) ·
      `{type:"speed",value:42}` (below `SPEED_MIN`) · `{type:"speed",value:300}` (above
      `SPEED_MAX`) · `{type:"trim",value:91}` · malformed JSON text.
- [ ] With the gate still ON, a valid command immediately afterwards still works (the failed
      attempt left no stuck state).

### T14 — byte parity + no behaviour change (the regression guard)

- [ ] With a serial logger attached, compare the bytes for the SAME action sent both ways: a
      hand-written `SPD150` from the existing UI vs `{type:"speed",value:150}` through the intake.
      **The serial log must be indistinguishable.** Any difference is a Phase B defect.
- [ ] With the gate OFF (the shipped default), the entire Control Panel behaves exactly as before
      this round: driving, mode switching, speed/servo/trim, the router panel, the deck layouts.
      No screen changed, so nothing here should feel different.
- [ ] Donors untouched: wireless/2WD/balance/remote firmware NOT reflashed and NOT retested
      (they are not test targets). Prove it by `git status` staying clean in those four repos.

Verdict: **RC-PENDING** — awaiting the owner's bench round.

## Round H — HTTP/REST method on the app (T15–T18, 2026-09-30, READY — app fix shipped, method still F-41-gated)

> Phase C item 2 of `guide/PLAN-2026-09-30-CONNECTION-MANAGER-ROADMAP.md`: the roadmap called
> HTTP "already implemented end-to-end; cheapest win; do first". **It was not** — auditing it
> against this firmware found two defects, both fixed app-side in `adapters.ts` and recorded as
> **FAILSAFES F-51**. No firmware change: the car's routes were always correct; the app was
> calling the wrong ones.
>
> - **F-50/F-51 defect 1:** the app sent `/f` `/b` `/l` `/r`; this car registers `/forward`
>   `/backward` `/left` `/right` → every direction command 404'd while `/status` kept the link
>   looking healthy.
> - **F-51 defect 2 (SAFETY):** `SPD0` (a stop line) mapped to `/speed?val=0`, but
>   `handleSpeed()` clamps to `MIN_SPEED` = 100 → a **stop became speed 100 and the car drove**.
>
> ⚠ The HTTP row is still **F-41-gated** (not user-selectable). To test: flip the transport's
> `isSupported()` for `http` in a scratch build, or call `linkManager.activate("http")` from a
> dev path. Do NOT ship the flip before these rows pass.

### T15 — direction commands actually move the car (the defect that was hiding)

- [ ] HTTP link connected, car on **wheels up** (stand it on a stand first — this row makes
      the car drive for the first time over this method). Send `F`, `B`, `L`, `R`, `S` one at
      a time. **Every one must move the car the right way.**
- [ ] Then confirm the negative: with the app sending nothing, the car is still. If a command
      appears to "work" while the car never moved, that is the old 404 behaviour — re-check the
      route names.

### T16 — speed behaves, and the floor is a floor (SAFETY row — do this one first)

- [ ] `SPD100`, `SPD180`, `SPD255` each set that speed. `SPD255` must not exceed the ceiling.
- [ ] **`SPD0` STOPS the car — it must NOT set speed 100.** Watch the wheels. If the car
      accelerates on `SPD0`, the `/speed?val=n` floor bug is back; stop the round.
- [ ] A speed below the floor (`SPD50`) also stops rather than driving at 100.
- [ ] `S` and `ESTOP` still stop. All four stop paths behave the SAME over HTTP as over BT/WS.

### T17 — mode tokens over HTTP

- [ ] `4WD4M` switches mode; the app reflects the new mode from the next `/status`.
- [ ] An invalid token is refused by the car and the app surfaces a readable error — it does not
      report a false success.

### T18 — link honesty + regression (the F-41 gate)

- [ ] `/status` in a browser first (`http://192.168.245.1/status`): JSON confirms the car is
      healthy before blaming the app (F-30's browser-first rule).
- [ ] With the HTTP row **gated off** (the shipped default), the Control Panel is unchanged and
      HTTP is not selectable — confirming the F-41 gate still holds after the fix.
- [ ] BT (T1) and WS (T4) still pass: the fix must not have touched the other transports.
- [ ] Donors untouched: wireless/2WD/balance/remote NOT reflashed. Prove with clean `git status`
      in those four repos.

Verdict: **RC-PENDING** — awaiting the owner's bench round.

## Round N — LIVE-transport command-rejection audit (T19–T20, 2026-09-30, READY — app fix shipped)

> Applying F-51's rule to the transports people actually drive (Bluetooth SPP + WebSocket), not
> just the gated ones. **F-52**: the car answers *any* line it does not handle with
> `NACK;E=UNKNOWN_MODE` (ModeManager.cpp:436 falls through to `setModeFromString`), so the error
> code covers "no such command" as well as "unknown mode". The app believed it, so **every
> EMERGENCY STOP press** raised a red *"ESTOP is not supported by this car"* toast, overwrote the
> EMERGENCY STOP status, and parked a phantom stub — this car implements none of `ESTOP`,
> `TRIM<n>`, `STEER<n>`. The car did stop (`SPD0` is the real stop, sent second in the batch),
> which is why the round read as PASS. App-side fix: classify before reacting.

### T19 — EMERGENCY STOP must be silent and must stay labelled EMERGENCY STOP

- [ ] Wheels up, car driving, then press **EMERGENCY STOP** over **Bluetooth**.
- [ ] The car stops. **No red error toast appears** — specifically nothing saying "not supported
      by this car", and nothing naming `ESTOP`.
- [ ] The drive status still reads **EMERGENCY STOP** (it must not flip to "Not supported by car").
- [ ] Repeat over **WebSocket** (`wifi-ap-ws`). Same three results.
- [ ] Sanity check that the fix did not silence real problems: connect to a car that genuinely
      lacks the mode and select it — the "not supported by this car" message MUST still appear
      for a real MODE token.

### T20 — trim / steering-limit edits raise no error on this car

- [ ] Adjust **TRIM** and the **steering limit** on the 4WD4M. No error toast; the value still
      updates and persists.
- [ ] Nothing in the mode list gains a stray row, and the car keeps driving normally afterwards
      (a wrongly-parked stub must not block a later legit mode).
- [ ] Cross-car regression: on a 2WD1M / self-balance car, `SERVO90` centring and `TRIM<n>` must
      STILL work — the fix moved the interpretation, it did not delete the commands.

Verdict: **RC-PENDING** — awaiting the owner's bench round.

## Round 3 — U-67 router-switch reset + one-go switch (T24–T26, 2026-10-02, READY — NOT YET FLASHED) ⭐ RUN FIRST

> Owner bench 2026-10-02: *"the 4wd4m car is resetting when the wifi router is switched from the
> app and the car is not always switching properly… the car doesnt go switch the router in one go
> propely."* Source on `main` through `26d41d5`, **Arduino CI ✓ `37001533166`** (1,746,294 B /
> 55% of `huge_app`). **These are the rows for the reported bug — run them BEFORE T21–T23.**
> They are the SAME flash: flash `main` once for Round 3 + Round 2 + Round 1's pending OLED row.
>
> ⚠ **T22 is NOT this bug.** `cd3158f` fixed `ROUTERS;USE` on an *unknown* router rebooting the
> car. The reset reported here was a different path (the BT watchdog) and was still live on the
> board. If T24 reproduces after the flash, the flash did not take.

### T24 — ⭐ the car does NOT reset when switching to the home router (`26d41d5`, F-60)

- [ ] Connect over the car's AP **or** BT, then switch the car to the home router
      (`ROUTERS;USE;<ssid>` from the app, or the car's web page).
- [ ] **The critical row:** leave the car completely alone for **3+ minutes** (past
      `BT_HARD_RESTART_MS` = 120 s) with **no** Bluetooth client attached. The car must stay UP on
      the router — OLED keeps the router SSID + its real IP, and it still answers on the router.
- [ ] An **unattended** car parked on the router for ~10 minutes must **not** reboot on a ~60 s
      loop. (Old binary: reboots repeatedly here — `restart()`'s `ESP.restart()` escalation.)
- [ ] A genuine mid-session BT drop **still** recovers: connect a phone over BT, walk out of
      range / kill BT, come back within ~2 min → the BT stack re-inits (`[BT-WD] Hard restart` on
      the serial log) and advertises again. The watchdog is now armed only on a link that was
      connected and then dropped.

### T25 — ⭐ the switch completes in ONE go (`26d41d5`)

- [ ] From the car's own AP, send `ROUTERS;USE;<home-router>` and then **do nothing** — no app
      interaction at all. The car must end up ON the router by itself.
- [ ] Serial log shows at most one `WiFi STA: first attempt timed out - retrying` per attempt
      (the retry budget), and then `WiFi connected, IP: <router ip>` — the switch must NOT stop
      after a single failed association (the old code gave up at 8 s and never retried).
- [ ] A router that is genuinely unreachable still **settles AP-only** after the capped budget
      (`WiFi STA gave up (router unreachable) - AP-only mode`) and the car's own hotspot stays
      joinable throughout (FIN-40/D2: the beacon must never blank long enough to lose the phone).
- [ ] After a successful retry the car pushes STATE promptly — the app must not sit on
      "getting an address" for a car that is already on the router (this needed the
      `connectingPending_` re-arm; without it a successful retry was invisible).

### T26 — no regression in the rest of the network behaviour

- [ ] With nothing stored, `ROUTERS;USE;<own ap>` still returns to the own network and the
      settle path is immediate (no retry loop when there is no target).
- [ ] Router reachable → the car still joins and reports its DHCP address in the STATUS JSON
      (`"connected":true`, a non-gateway `ip`) — the retry path must not delay or suppress it.
- [ ] Drive commands, failsafe safe-stop and the OLED are untouched by this round (no
      protocol/drive/failsafe change was made).

Verdict: **RC-PENDING** — not flashed.

## Round 2 — OLED names + ROUTERS;USE + web-mode fixes (T21–T23, 2026-10-01→02, READY — NOT YET FLASHED)

> Source on `main` through `dfda326`, CI ✓ `36909403120`. **A bench flash is required** —
> none of this is on the board yet. The flash for Round 1's "flash v1.0.1 + confirm the OLED
> line" row and this round are THE SAME FLASH: flash `main` once, then run T21–T23 followed by
> the still-untranscribed T1–T10 verdicts.

### T21 — OLED shows real link truth (v1.0.1 directive, fixes through `dfda326`)

- [ ] Bluetooth link: OLED prints the plain BT label + `Type: SPP`; the APP banner carries the
      controller name (the firmware has no peer-name channel — owner ruling Q2=B).
- [ ] Wi-Fi: row 3 shows the REAL joined SSID / AP id (parsed from extraInfo), never the link
      type string; the IP row shows the car's live `ipBuf` — never the hardcoded `192.0.0.0`.
- [ ] No garbage glyphs anywhere (UTF-8 em-dashes were removed from literals); a long SSID
      cannot run into the right-edge bar zone (40-byte rows + width trim).
- [ ] WiFi type blinks ~2.5 s per entry on the link line, per the directive.

### T22 — `ROUTERS;USE` adds-and-switches instead of resetting (`cd3158f`)

- [ ] Send `ROUTERS;USE;<new-ssid>;…` for a router the car has never stored → the car ADDS it
      on the fly, joins it, and STAYS UP — no reset/reboot, no crash on unknown router.
- [ ] Switching back to a stored router still works (`ROUTERS;LIST` → `USE`).

### T23 — web page never changes the car's mode (`64c2781` + F-57 `2478735`)

- [ ] Note the car's mode (app or `STATUS`), open the car web page in a browser → the mode is
      UNCHANGED (the page only pre-selects the dropdown for display; v1 used to force
      `MODE_ESP_SERVER` on load, which also PERSISTED it — F-31).
- [ ] Picking a mode in the dropdown still sends it and the car acts on it; the dropdown
      re-syncs to the car's real mode (no empty option can be sent).

Verdict: **RC-PENDING** — not flashed.

## Round 1 — v1.0.1 (R1 fix round — T0 PASS, T1–T10 verdicts NOT YET TRANSCRIBED)

> The v1.0.1 source is on `main` (`93817b2` OLED link-context, `Config.h` version bump) and the
> v1.0.0 bench flash below is real. **The T1–T10 rows are still unchecked on purpose.** The owner
> ran a round in the session that produced the app-side R1 fixes, but the per-row verdicts were
> never written into this file. They are NOT inferred here. Fill them in at the bench, then change
> the verdict line to RC-PASS / RC-FAIL.

### Verified in-session (do not re-run)

- [x] T0 — bench flash + first boot, v1.0.0, 2026-09-28. Details in the v1.0.0 round below.
- [x] v1.0.1 compiles in CI (`.github/workflows/arduino-ci.yml`,
      `esp32:esp32:esp32:PartitionScheme=huge_app`).
- [x] App-side R1 fixes shipped in `genumsolutions-app` (`d77c35d`, `0a86f64`), OTA-published:
      flicker, Wi-Fi connect hard-timeout (8 s), control-hub state plumbing.
- [x] App-side R1 (this session): Wi-Fi link **verification** is now a separate truth from
      "socket open" — `linkVerified` only flips true when the car actually answers
      (`wifiService.waitForCarAnswer`, 9 new tests in `mobile/src/services/wifiService.test.ts`).

### Needs the owner at the bench

- [ ] T1 — BT pair to `4WD CAR` (PIN 1234) from the app; drive F/B/L/R/S
- [ ] T2 — median command round-trip over BT (10 × `SPD150` → STATE echo), recorded ms
- [ ] T3 — phone joins AP `2WD1MCar_WiFi`; HTTP :80 page loads; WS drive works (4WD4M, no mode switch)
      — **app half UNBLOCKED 2026-09-28:** the manifest fix shipped in **app 3.2.7/60**
      (`5c99357`, release run `36436791172`) and was verified with `aapt` **in the published APK**
      (all four Wi-Fi permissions, `NEARBY_WIFI_DEVICES` + `neverForLocation`,
      `usesCleartextTraffic=true`), so the app can now legally open the socket. Install **3.2.7** —
      a **new APK, not an OTA**; an OTA cannot deliver a manifest change — and this row can pass.
      Do the browser half first: load `http://192.168.245.1` on the car AP; page loads ⇒ the car is
      healthy, so any later failure is the app's and not the firmware's. (`guide/FAILSAFES.md`
      **F-30**.)
- [ ] T4 — median command round-trip over WS (10 commands), recorded ms
- [ ] T5 — provisioning E2E: send `WIFICFG;<home>;…` over BT → car joins home LAN → `REQ_NETW` confirms
- [ ] T6 — provisioning over AP WS: `ROUTERS;LIST` returns list (v2 path, after Phase 1)
- [ ] T7 — ~~ESTOP over BT AND over WS~~ → **STALE ROW, rewritten 2026-09-28:** this firmware has
      **no ESTOP handler at all** (and the app's e-stop UI was removed by owner directive), so
      there is nothing to test. Test instead: **`S` and `SPD0` over BT AND over WS**, plus
      **link-loss safe-stop on both** (kill the app / close the socket) within
      `FAILSAFE_TIMEOUT_MS` = 2000 ms. Do not re-add an ESTOP control without a firmware ruling.
- [ ] T8 — 100-command burst over WS; packet loss % recorded
- [ ] T9 — old-car regression: donor WIRELESS car still pairs/drives as before (untouched repo proof)
- [ ] T10 — ~~CAPS shows `4WD4M:LIVE`, `ESP_SER:CS`, `ESP_CLI:CS`; app marks the CS ones Coming
      Soon~~ → **STALE — superseded by the rewritten row further below (U-81 correction,
      2026-10-03):** U-79 deleted `ESP_SER`/`ESP_CLI` from the registry, so expect their
      **ABSENCE** from the CAPS line — never `CS`
- [ ] Flash v1.0.1 to the board and confirm the new OLED line renders
      (BT paired vs Wi-Fi mode + RSSI) and the splash reports 1.0.1

Verdict: **RC-PENDING** — T0 PASS only; T1–T10 unrecorded.

## Round 0 — v1.0.0 baseline (flash + boot PASS 2026-09-28)

Pre-flight:
- [x] Bench flash via USB, 115200, **PartitionScheme=huge_app** — **DONE 2026-09-28 by the AI
      session**: COM7 (CH340), build `build/v2`, upload at 115200 (default 921600 failed twice —
      flaky CH340 link, known workaround), **"Hash of data verified"**, hard reset OK. Board MAC
      `08:b6:1f:98:2f:f4`. Sketch 1,742,162 B (55%).
- [x] First boot: **T0 PASS** — serial capture (DTR/RTS reset + PowerShell reader):
      ```
      [BOOT] Restored mode=ESP_SER is retired (CS) in v2 - keeping 4WD4M.
      [BOOT] Restored speed=255
      Own AP active: 2WD1MCar_WiFi
      Stored router available - join via ROUTERS;USE / WIFICFG (own AP stays default)
      [V2] Web layer always-on: AP=2WD1MCar_WiFi ip=192.168.245.1 http=:80 ws=:81
      ```
      The retired-mode guard fired exactly as designed (donor NVS held mode=SERVER from the
      WIRELESS firmware; v2 kept 4WD4M). Splash itself renders on the OLED (owner eyeballs it).

Rows (rows 1–10 carried into the v1.0.1 round above; this v1.0.0 round is closed at T0):
- [ ] T1 — BT pair to `4WD CAR` (PIN 1234) from the app; drive F/B/L/R/S
- [ ] T2 — median command round-trip over BT (10 × `SPD150` → STATE echo), recorded ms
- [ ] T3 — phone joins AP `2WD1MCar_WiFi`; HTTP :80 page loads; WS drive works (4WD4M, no mode switch)
      — **app half UNBLOCKED 2026-09-28:** the manifest fix shipped in **app 3.2.7/60**
      (`5c99357`, release run `36436791172`) and was verified with `aapt` **in the published APK**
      (all four Wi-Fi permissions, `NEARBY_WIFI_DEVICES` + `neverForLocation`,
      `usesCleartextTraffic=true`), so the app can now legally open the socket. Install **3.2.7** —
      a **new APK, not an OTA**; an OTA cannot deliver a manifest change — and this row can pass.
      Do the browser half first: load `http://192.168.245.1` on the car AP; page loads ⇒ the car is
      healthy, so any later failure is the app's and not the firmware's. (`guide/FAILSAFES.md`
      **F-30**.)
- [ ] T4 — median command round-trip over WS (10 commands), recorded ms
- [ ] T5 — provisioning E2E: send `WIFICFG;<home>;…` over BT → car joins home LAN → `REQ_NETW` confirms
- [ ] T6 — provisioning over AP WS: `ROUTERS;LIST` returns list (v2 path, after Phase 1)
- [ ] T7 — ~~ESTOP over BT AND over WS~~ → **STALE ROW, rewritten 2026-09-28:** this firmware has
      **no ESTOP handler at all** (and the app's e-stop UI was removed by owner directive), so
      there is nothing to test. Test instead: **`S` and `SPD0` over BT AND over WS**, plus
      **link-loss safe-stop on both** (kill the app / close the socket) within
      `FAILSAFE_TIMEOUT_MS` = 2000 ms. Do not re-add an ESTOP control without a firmware ruling.
- [ ] T8 — 100-command burst over WS; packet loss % recorded
- [ ] T9 — old-car regression: donor WIRELESS car still pairs/drives as before (untouched repo proof)
- [ ] T10 — ~~CAPS shows `4WD4M:LIVE`, `ESP_SER:CS`, `ESP_CLI:CS`~~ → **STALE ROW, rewritten
      2026-10-03 (U-81):** U-79 REMOVED `ESP_SER`/`ESP_CLI` from `MODE_REGISTRY` outright, so the
      car no longer emits them **in any state** — not `CS`, not `WIP`. The correct expectation is
      now **absence**: `CAPS;4WD4M:LIVE;PATH:CS;OBS_US:CS;OBS_IR:CS;MAN:CS;AUTO:CS;2WD1M:CS`,
      with no `ESP_SER` key at all. The app half of U-81 reads that absence as `GONE` and must
      show the two website modes as "Not on this car" and refuse to send them. **Test:**
      (a) the `CAPS;` frame the car broadcasts carries exactly the 7 keys above — it rides
      `REQ_STATE` (`sendState()` writes STATE + CAPS + NETW, ModeManager.cpp:542). **`REQ_CAPS`
      IS NOT A COMMAND** — the firmware has no such verb and will NACK it; (b) the app greys out
      EspWebServer /
      EspWebClient and cannot select them; (c) an OLD car still announcing `ESP_SER:LIVE` /
      `ESP_CLI:WIP` keeps both modes selectable — that is the fleet-parity half and is the row
      most likely to regress.

Verdict: RC-PASS / RC-FAIL → snag round numbering per fleet convention.

---

## U-81 (2026-10-03) — the WiFi text protocol was a sink

**F-61 applies to every row here: CI compiles, it does not prove behaviour.** U-81's entire
finding is that a green Arduino build shipped a `write()` that threw every byte away, and no
test in any repo could see it. Flash before believing any of this.

- [ ] U81-1 — **the root cause, directly.** Open the page on the car AP (Wi-Fi), DevTools →
      WebSocket frames → Messages. Send `REQ_STATE` from the console. **A `CAPS;…` text frame must
      appear** (it rides the same `sendState()`). ⚠ Do **NOT** send `REQ_CAPS`: it is not a firmware
      command, so the car NACKs it and this row would report a failure on a perfectly healthy car.
      Before U-81 the frame never existed: `WebServerComm::write()` returned `len`
      without sending. This is THE row; the rest are consequences of it.
- [ ] U81-2 — **router add over Wi-Fi, end to end.** App → add a home router → the page/car show
      it immediately (`ROUTERS;ADDED;<ssid>`), then the car joins it and the socket drops. Join
      the same network and reopen: **the router is in the list.** Before U-81 the ack was
      discarded, the socket died, and the router appeared nowhere.
- [ ] U81-3 — **no phantom `STARTED` router.** After any scan, the saved list contains only real
      SSIDs. `ROUTERS;SCAN;STARTED` must never be persisted as a router named `STARTED`.
- [ ] U81-4 — router **switch** over Wi-Fi: `ROUTERS;USED;<ssid>` arrives, the U-80
      "join <ssid> on this phone" notice appears, and the saved list gains the router.
- [ ] U81-5 — **refusals are reported as refusals.** Force each one and confirm the page and the
      app both show the car's own reason, never a success: `ROUTERS;FULL`, `Reserved`
      (the car's own AP name), `Password too long`, `SSID length`, `Not saved:<ssid>`.
- [ ] U81-6 — **a refused mode is visible.** Tap EspWebServer (or any mode this car lacks): the
      car answers `NACK;E=UNKNOWN_MODE;ARG=…`, the app says "not supported by this car" and the
      mode display **rolls back** instead of lying until the next `MODE=` frame.
- [ ] U81-7 — **Bluetooth unaffected.** Repeat U81-5/6 over BT: `auxComm_` already really wrote to
      `SerialBT`, so this must still work. A regression here means the NACK fan-out
      (`ModeManager.cpp:841`) double-sent or leaked.
- [ ] U81-8 — **the root page loads completely.** Load `http://192.168.245.1` on a phone. The page
      must render fully and quickly, never a blank/hanging document. This row covers both halves
      of the fix: the budget is now 6 s, and a short body now CLOSES the socket instead of leaving
      the browser waiting on a `Content-Length` the car will never honour. Repeat ~10× on a phone
      that has just joined the AP (worst case for a cold TCP window).
- [ ] U81-9 — **watchdog.** While loading the page repeatedly, confirm no reboot and no
      `Brownout`/`Task WDT` in the serial log. The per-write cap (500 ms) + `yield()` is what
      protects loop(), not the total budget.
- [ ] U81-10 — **old-car regression (do not skip).** A pre-U-79 car must still show all 9 modes
      selectable, still pair over BT, and still drive. U-81 changed the app's availability
      resolver; a car that sends no `CAPS` line must keep the fleet fallback.
- [ ] U81-11 — 100-command burst over WS again (T8) with the text protocol live, to confirm
      `broadcastTXT` in `loop()` cannot stall under load.

Verdict: **RC-PENDING** — needs a flash.

## U-82 — CORRECTION. The website mode dropdown was never broken

This section first recorded a defect that does not exist. Keeping the correction
here so the next session does not "re-fix" it.

**The false claim.** An audit read `setMode()` as sending each option's internal
id (`MODE_AUTO`, `MODE_PATH`, …) while `setModeFromString()` matches only
`MODE_REGISTRY[].token` (`4WD4M PATH OBS_US OBS_IR MAN AUTO 2WD1M`) plus the
aliases `BT`/`MANUAL`. Conclusion drawn: all seven options NACK and the dropdown
was 100% dead.

**Why it was wrong.** The grep missed the handler. `ModeManager::handleCommand`
(ModeManager.cpp:302) matches the five characters `"MODE_"` and passes the
*remainder* to `setModeFromString`:

```cpp
if (strncmp(cmdBuf, "MODE_", 5) == 0) { setModeFromString(cmdBuf + 5); return; }
```

So `MODE_MANUAL` → `MANUAL` (alias) → `Mode::MANUAL`, `MODE_PATH` → `PATH` →
`Mode::PATH`. A prefix-length skip, which is why no literal `MODE_MANUAL` string
exists in the firmware to grep for. The markup comment claiming the mapping lives
in the firmware was accurate after all.

**Measured on the car** (fresh socket per token, mode recorded before and after,
no-op control stable, car restored to 4WD4M after every trial):

| sent | mode after | verdict |
|---|---|---|
| *(nothing)* | 4WD4M | control stable — harness reliable |
| `MODE_MANUAL` | MAN | accepted |
| `MODE_PATH` | PATH | accepted |
| `MODE_AUTO` | AUTO | accepted |
| `MODE_2WD1M` | 2WD1M | accepted |
| `MAN` / `AUTO` / `2WD1M` | same | accepted (bare form works too) |
| `ESP_SER` | 4WD4M | refused, `NACK;E=UNKNOWN_MODE` (U-79, correct) |

**Correction applied.** The one-line `setMode()` change is reverted. The page
gate keeps only the invariant that is real — every `data-canon` is a genuine
`MODE_REGISTRY` token, in both directions — and stage 6 now accepts either wire
form.

- [x] U82-1 — website mode dropdown switches the car: **PASS** (measured above).
- [x] U82-2 — bare canonical tokens also work: **PASS**.
- [x] U82-3 — a genuinely removed mode is still refused: **PASS** (`ESP_SER`).
- [ ] U82-4 — owner eyeballs the dropdown in a browser and confirms each entry
      switches the mode. Not automatable; the tokens are proven above.

**Lesson.** The static "the two halves must agree" instinct was right, but I
asserted a contract from one side of a handshake and only read the half I
already had open. The device answered in one probe. Verify the mechanism exists
before reporting the defect — and when a grep for a literal comes back empty,
that is evidence the encoding is indirect, not evidence the code is missing.

---

## Bench run 2026-10-03 � car flashed, U-81 root cause verified on the device

Hardware: ESP32-D0WDQ6 rev 1.1, MAC `08:b6:1f:98:2f:f4`, CH340 on **COM8**, 4 MB flash.
Built `esp32:esp32:esp32:PartitionScheme=huge_app` with core **3.3.11** (the CI pin).
Firmware `4d5d6bc`, **1,797,518 bytes (57% of huge_app)**, hash verified on write.

**The flash was confirmed against the build, not assumed.** The app partition was read back off
the car and hashed:

    built   FB3D3B46391524BA5DA799916B7F810A95672EFC75AB2F954CDF98665B366200
    on-car  FB3D3B46391524BA5DA799916B7F810A95672EFC75AB2F954CDF98665B366200

**NVS survived the partition change.** `nvs@0x9000` is byte-identical between the old
app0+app1 OTA table and the huge_app table, so nothing was lost:
`[BOOT] Restored mode=4WD4M`, `[BOOT] Restored speed=230`,
`will try last-good router "nijandangal_2.4"`. A backup was taken before flashing.

Automated over `ws://192.168.1.100:81/` � **12/12 passed**:

| row | check | result |
|---|---|---|
| U81-1 | `CAPS;` frame arrives over WiFi | PASS � `CAPS;4WD4M:LIVE;PATH:CS;OBS_US:CS;OBS_IR:CS;MAN:CS;AUTO:CS;2WD1M:CS` |
| U81-2 | `STATE;` frame arrives over WiFi | PASS � `STATE;MODE=4WD4M;SPD=230;TRIM=0;STATUS=Stopped;SSID=nijandangal_2.4;�` |
| U81-3 | saved routers listed | PASS � `NETW;2WD1MCar_WiFi;Esp;nijandangal_2.4` |
| U81-4 | telemetry JSON complete | PASS � `mode=4WD4M spd=230 rssi=-57 ip=192.168.1.100` |
| F-62 | refuses a mode this car dropped | PASS � `NACK;E=UNKNOWN_MODE;ARG=ESP_SER` |
| F-62 | refuses an unknown command | PASS � `NACK;E=UNKNOWN_MODE;ARG=NOT_A_COMMAND` |
| U82-1 | `MODE_PATH` switches the car | PASS � mode became `PATH` |
| U82-1 | bare `PATH` switches the car | PASS � mode became `PATH` |
| U82-1 | `4WD4M` switches the car | PASS |
| U82-2 | speed command honoured | PASS � `speed=150` |
| U81-8 | drive commands accepted, no wedge | PASS � 15 frames still flowing after F/S/B/S |
| � | car restored to `4WD4M`, speed 230 | PASS |

U81-1 is the one that mattered: it is the root cause. Before the fix the car returned **nothing**
over WiFi. These frames are the proof the sink is gone.

Root page over HTTP: **25,116 bytes, HTTP 200**, containing `handleTextLine`, `ROUTERS;USED;`, and
all four U-83 markers (`lastCapsSig`, both conditional writes, the open-guard). So the page served
by the car is the page in this repo.

### Still NOT verified � needs a human

Do not read the table above as U-81 being closed. These need eyes or hardware this bench lacks:

- [ ] U81-5 / U81-6 � **Bluetooth SPP.** Needs a paired phone. The `auxComm_` NACK fan-out is the
      untested half of the U-81 change.
- [ ] U81-7 � a refused mode must be *visible* in the page, in the error colour.
- [ ] U81-9 � **watchdog**: load the page repeatedly, confirm no reboot.
- [ ] U81-10 � **old-car regression.** Needs a second, pre-U-79 car.
- [ ] U81-11 � 100-command burst over WS (T8).
- [ ] U82-4 � the mode dropdown **visually**: no flicker, rows usable. The tokens are proven; the
      feel is not. This is the row that matters most for the original complaint.
- [ ] OLED rendering and the physical buttons/joystick.

### Toolchain gotchas, so nobody loses an hour to them

- `arduino-cli upload` **fails at the default 921600 baud** on this CH340 with
  `Unable to verify flash chip connection`. Use `--upload-property "upload.speed=115200"`.
- The Arduino IDE on this machine has core **3.3.12**; CI pins **3.3.11**. Built with 3.3.11 here.
- The car's WiFi join takes **60�90 s** after boot. The log stops at `[RADIO] defer-mdns/sta-busy`
  and prints nothing further � the car is simply not on the network yet. Ports 80/81 refuse
  connections until it is. Do not reset in a loop waiting for it.
- Never flash `*.merged.bin` at 0x0: it includes the NVS region and would wipe the saved routers
  and credentials. Use `arduino-cli upload`, or `write_flash` of bootloader/partitions/app only.
---

## Bench run 2026-10-03 (second pass) � U-87 parking proven on hardware

Car flashed with `5dddd5a` and confirmed by reading the app partition back off the
hardware and hashing it (`1CD8F39B...5214` both sides). Joined `nijandangal_2.4`.

**The U-87 power cycle, captured live on the serial console:**

    10:48:10  [POWER] Bluetooth off - web client active
    10:48:27  [POWER] in use on router - hotspot beacon parked
    10:49:10  [POWER] car idle - hotspot beacon restored (stay reachable)
    10:49:14  [POWER] Bluetooth advertising (no client)

That is the whole property: 20 s after a client connects the beacon goes down,
and the moment the last client leaves it comes back. **U-87-1 through U87-4 PASS.**

The page kept working throughout the park � HTTP 200, 25,116 bytes, with
`handleTextLine` and all three U-83 markers present. Parking is a beacon, not the
web server.

**U-81 device suite: 12/12.** Two rows first failed and BOTH were harness faults,
not car faults � re-checked one variable at a time and the car was correct:

| row | first run | re-check |
|---|---|---|
| F-62 refuses unknown command | FAIL | 2x `NACK;E=UNKNOWN_MODE;ARG=NOT_A_COMMAND`, both attempts � the 2.5 s capture window was too short |
| U82-1 `MODE_PATH` -> PATH | FAIL | mode became `PATH`, 0 NACKs, stable across 3 reads � the read caught the pre-change broadcast |

The suite now double-reads after every switch and gives refusals a 4.5 s window.

### Still needs the owner (cannot be automated here)

- [ ] **U87-5** � confirm `2WD1MCar_WiFi` actually disappears from a PHONE's Wi-Fi
      list while parked and reappears after. The car says it did; only a radio can
      confirm the beacon is really gone from the air.
- [ ] **U81-5/6** � Bluetooth SPP: a refused mode must be visible on the phone.
      This is the untested half of U-81 (the `auxComm_` fan-out).
- [ ] **U81-7** � a refused mode visible on the WEB page in the error colour.
- [ ] **U81-9** � watchdog: reload the page repeatedly, confirm no reboot.
- [ ] **U81-10** � old-car regression (needs a pre-U-79 car).
- [ ] **U81-11** � 100-command burst over WS.
- [ ] **U82-4** � the mode dropdown **visually**: no flicker, rows usable.
- [ ] **U86 rows** � the app's one-list Wi-Fi panel, the hotspot row being
      tappable, the fixed page header. Gates and CI are green; no human has seen it.
- [ ] OLED rendering, physical buttons/joystick.

## U-94 Phase 2 (2026-10-05) - T-REL: the Internet method, on the car

**State: NOT RUN. Nothing in this section has been observed.** No car has been
flashed with `1.1.0`; the relay has not been deployed; the migration has not
been applied. F-61 stands: the relay-contract gate and the Arduino compile are
source-level evidence and nothing more. Read that sentence again before quoting
any row below as a result.

**(2026-10-10) The F-84 blocker now has a DRAFT fix on branch
`feat/relay-phase2-own-task`** — the relay dial (and every `client_.loop()`) runs
on its own FreeRTOS task, so arming `RELAY_HOST` passes `armed-handshake`. That
branch is UNCOMPILED and unflashed, so nothing here changes yet.

**(2026-10-10) A review pass found the relay could never pair, on `main` as well
as the branch, and it is now fixed on the branch.** `controlEventIs()`/
`controlNumber()` searched the whole frame with `strstr`/`strchr` even though a
control frame's first byte is the prefix's NUL — so the T-REL-2 `paired` line
below was unreachable: every control event matched nothing and `enrolled_` never
went true. Parsing now starts at `frame + kControlPrefixLen`, guarded by the new
`control-parse` gate rule + M64. So the T-REL rows are still NOT RUN, but a car
flashed from the branch (or a merged `main`) can now actually reach `paired`.

**Owner actions required first, in this order.** `RELAY_HOST` in `Config.h`
must name the Supabase project (it ships empty, so the transport is inert until
someone fills it in deliberately). The migration
`20261005130000_relay_token_digest.sql` must be applied. `RELAY_TOKEN_PEPPER`
must be set as an edge-function secret. Only then can a car be enrolled, and
only then is a token available to paste.

### T-REL-1 - the handshake

- [ ] `RELAYCFG;<32 lowercase hex>` over Bluetooth -> `RELAYCFG;STORED` in
      `REPLY=`, and **nothing else**. Read the whole `REPLY=` aloud: if the
      token appears anywhere in it, the car is compromised and the token is
      burned. This is the single most important check in the section.
- [ ] `RELAYCFG;SHOW` -> `RELAYCFG;SET`. Then power-cycle and `SHOW` again
      -> still `SET`. (Proves NVS survived the reboot.)
- [ ] `RELAYCFG;RESET` -> `RELAYCFG;CLEARED`, then `SHOW` -> `NOT_SET`,
      and the log shows `[RELAY] no token stored` at the next boot.
- [ ] **The negative row:** `RELAYCFG;ABC` (too short) and
      `RELAYCFG;<32 UPPERCASE hex>` -> both `ERROR`, and neither is stored.
      Uppercase is rejected on purpose: the relay's regex is lowercase-only, and
      silently accepting a different spelling of the same token would produce a
      baffling 4401 later.

### T-REL-2 - the link, and what the panel says

- [ ] Serial shows `[RELAY] dialling ...`, then `socket up, saying hello`,
      then **`paired - link is live`**. `paired` is the only line that means
      connected; the socket being up does not.
- [ ] OLED reads `Internet|WSS` while paired. Then pull the router's antenna
      (or rename the SSID): within a heartbeat interval the OLED must fall back
      and the car must **stop within 2 s**. A car that keeps driving because a
      dead link still claims to be connected is the F-74 failure mode.
- [ ] `[RELAY] refused by relay` appears when the token is wrong. Confirm the
      car is NOT connected and the safe-stop is armed.
- [ ] Recovery: restore the router, confirm the client reconnects **by itself**
      with no reboot, and re-confirms `paired`.

### T-REL-3 - driving over it, from a phone not on this network

- [ ] Phone on mobile data, car on the router. `F`/`B`/`L`/`R`/`S` and
      `SPD<n>` all work, and the car's panel shows `Internet|WSS`.
- [ ] The speed on the phone's STATE track matches the car, and the periodic
      STATE keeps arriving. **This is the row that would have failed in Phase 1:**
      a STATE line is ~110 bytes before any `REPLY=`, and the old cap was 128
      in both directions.
- [ ] Kill the phone's network mid-drive: the car must stop within 2 s, not
      continue. (Failsafe, not the relay.)
- [ ] **Latency is honest now.** The phone's ping measures the phone, not the
      relay. Confirm the relay's log shows the forwarded `ping` and the car's
      `ping-echo`. A latency number that does not include the phone is worse
      than no number, because it hides the phone's own network.
- [ ] `REQ_STATE` and a `REPLY=` line over the relay - the 448-byte
      direction, with a multi-router list.

### T-REL-4 - regressions that are not optional

- [ ] Bluetooth driving still works with the relay live, and the power policy
      does **not** switch Wi-Fi off under an active BT client (that was the bug
      the `wiredClient` line in the sketch exists to prevent).
- [ ] Wi-Fi page + WS still works with the relay live.
- [ ] Boot with no token: no dialling, no log noise beyond one line, and every
      existing behaviour unchanged. This is the donor-car case.
- [ ] Flash/SRAM deltas from the compile job are inside the Huge APP budget.

### T-REL-5 - what this section may not be used to claim

Green gates do not make T-REL-1..4 true. Until these rows have a verdict from a
human on a car, "the Internet method works" is not a sentence anyone in this
project is entitled to write.
### Monitor

`monitor_car.py <port> [seconds]` decodes the serial console and tags the lines
that matter. Use it in one terminal while doing something to the car in another �
it is how the table above was captured.

## Phase 7 — Fresh-Start Debug Aids

| Aid | Location | Purpose |
|-----|----------|---------|
| **`FACTORY;RESET`** | `WebServerComm.cpp:handleFactoryCommand()` | Wipes entire `botcfg` NVS namespace; replies `FACTORY;CLEARED` |
| **`TIME;<epoch>`** | `WebServerComm.cpp:handleFactoryCommand()` | Adopts app-provided Unix epoch; stamps `configEpoch_` on all subsequent writes |
| **`page_off` NVS key** | `WebServerComm.cpp:setPageOff()` / `loadStoredWifi()` | Persists webpage toggle across power cycles — critical for U-124 white-screen fix |
| **`fw_mark` NVS key** | `WebServerComm::wipeRoutersOnFreshFirmware()` | Marks firmware version that last migrated NVS; erases router keys on first boot after flash |
| **`config_epoch`** | `WebServerComm::stampConfigWrite()` | Epoch stamp per config write; used for retention cleanup and fresh-start validation |
| **`botcfg` namespace clear** | `Preferences::clear()` in `handleFactoryCommand()` | Only way to virginize board without re-flash (Arduino does NOT erase NVS) |
| **CarLog `CLEAR` verb** | `CrashLog.cpp:handleLogCommand()` | Clears the in-memory event ring + flash-backed crash records |
| **`LOG;GET;<n>`** | `CrashLog.cpp:handleLogCommand()` | Returns last N events (newest-first) with count and details — bench debugging |

_**How to use after fresh start:**  
1. Run `FACTORY;RESET` on car serial → wipes all botcfg keys  
2. Connect app → `TIME;<epoch>` adopts app clock  
3. Toggle webpage on/off → `page_off` persists in NVS  
4. Flash new firmware → `wipeRoutersOnFreshFirmware()` erodes old router config  
5. Check `/status` → `link_cap`, `crash_count`, `free_heap` for immediate diagnostics_
