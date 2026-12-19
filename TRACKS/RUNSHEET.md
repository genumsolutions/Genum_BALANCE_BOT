# RUNSHEET — 2WD1M 3.0.6 bench acceptance

> Firmware **3.0.6** (`Config.h`), built on ESP32 core 4.0.0 / Huge APP at
> **1,902,658 B flash / 81,456 B RAM**. Flashed to 2WD1M COM5 with all written
> segments hash-verified. Check `fw` from `/status`; that and physical reconnect
> acceptance are still pending.
> The earlier 3.0.1 link-round notes below remain applicable history. F-61:
> source/build/flash gates do not prove car behavior.

## 0 · What this flash carries

The 2026-12-01 link round. The three faults it targets, in the owner's words: the app never learned
that Bluetooth was connected, a dead link was never noticed, and the car and app both stalled.

| Fix | What you should notice |
|---|---|
| Bluetooth liveness measured from attachment, both directions, 6 s window | An attached-but-dead socket stops claiming connected; `;LINKCAP=1` returns with the car's own hotspot |
| One final `STATE` on the loss edge | The app's link chip and the OLED go down in the same tick as the disconnect |
| `LINK_OWNER_HOLD_MS` 250 ms | Once the dead method is dropped the other one is offered again within a second, not after 4 s |
| `markFirmwareVersion()` instead of a router wipe | **The saved routers and toggles survive the flash** — the car returns to its last network by itself |
| Live-client admission (3.0.6) | An idle web server/radio does not block the other method from returning to standby after disconnect |

## 1 · Flash (USB, 115200)

ESP32 Dev Module, **Partition Scheme = Huge APP**. This CH340 fails at 921600:

    arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app .
    arduino-cli upload  --fqbn esp32:esp32:esp32:PartitionScheme=huge_app -p COM<port> \
        --upload-property upload.speed=115200 .

**Never flash the `*.merged.bin` at 0x0** — it includes the NVS region, so it wipes the saved
routers and credentials (see `DEVICE-TESTS.md`, "never flash merged").

The COM5 upload has already been completed without a full-chip erase. Do not reset
again only to collect a boot log while the brownout remains unresolved. At the next
safe, intentional boot, capture it:

    python tools/serial_capture.py COM<port> 15 boot-3.0.6.log

**Expect:** `/status` reports firmware `3.0.6`; `[FIRST-BOOT] firmware 3.0.6 first run - saved routers kept` (this is the fix — an
erasure line here is the 3.0.0 regression coming back), `Own AP active: 2WD1MCar_WiFi`,
`[V2] Web layer always-on: AP=2WD1MCar_WiFi ip=192.168.245.1 http=:80 ws=:81` with `AP=` non-empty,
and a join to the last used router if one is saved. No `[RELAY]` lines.

## 2 · The five acceptance rows

These are the ones that decide whether the round worked. Record results in
`DEVICE-TESTS.md`. Keep drive commands neutral; do not test steering or motors
until the brownout supply issue is diagnosed.

1. **Remembered network (R6).** With a saved router on the air, power the car: it joins that router
   and the OLED names it. No AP-only boot. *This would have failed on 3.0.0, where a version bump
   erased every router.*
2. **App learns a Bluetooth link (R1).** With the app closed, pair over Bluetooth, then open the
   app: the controls unlock within a few seconds (no "connected but locked").
3. **A dead link is noticed (R1).** Attach Bluetooth and do not answer, or switch the phone's
   Bluetooth off mid-session: within ~6 s the car's own hotspot is back and `;LINKCAP=` reads 1.
4. **Disconnect is honest and fast (R2/R3).** Press Disconnect in the app: the OLED shows
   disconnected in the same tick and the other method is offered again within a second.
5. **The app can no longer turn a transport off (R7).** The Wi-Fi/Bluetooth switches are gone from
   the remote settings menu. `WIFICFG;WIFI;OFF` over serial still works and is debug-only.

## 3 · If something looks wrong

- **Controls lock but the car is fine:** check `canControl` needs a live link *and* a non-silent
  car; a silent car is reported, not driven into.
- **The 6 s window feels eager on a loaded radio:** it is one constant, `BT_SPP_STALL_MS` in
  `Config.h`, and it must be changed in **both** car trees together (invariant 21).
- **A freeze or reset:** capture it before power-cycling —
  `python tools/serial_capture.py COM<port> 30 freeze.log` — and report the reset reason, phase and
  boot/crash counters. Guessing at a freeze has wasted rounds before.

## 4 · For a genuinely clean slate

The flash no longer clears config. To start from defaults:

    FACTORY;RESET        (app: Reset car data; or serial)

That clears the whole `botcfg` namespace (routers, toggles, mode, counters) and nothing else. What
is stored, and what a reset clears: `RECORDS-INVENTORY.md`.
