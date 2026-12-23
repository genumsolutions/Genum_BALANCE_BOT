# TRACKS — Genum_BALANCE_BOT (INDEX)

> Per-project tracking layer. Updated BEFORE and AFTER every session that touches this repo.
> **Read this file first, then `FAILSAFE.md`. Do not trust a dated paragraph over `Config.h`.**

**Current firmware: `1.0.13`** (`Config.h:FW_VERSION` is the single source of truth).
**State: source complete, gates green, NOT device-verified for 1.0.13** (F-61 — a green gate is never
evidence that a car behaves). 1.0.12 was flashed and device-tested; 1.0.13 is built and pushed but
not flashed yet.

## What is current (2026-12-23, the link round)

- **Free means both methods offered, one method while connected.** BT owner turns the Wi-Fi radio
  OFF; Wi-Fi owner stops Bluetooth. After an explicit drop, both reopen.
- `LINK_OWNER_HOLD_MS` is 2000 ms; when Wi-Fi drops, Bluetooth un-parks at once.
- Bluetooth re-advertises immediately after any explicit link drop (BT or Wi-Fi), retry 500 ms.
- The boot router auto-join runs even with Bluetooth enabled (BT is held while `bootJoinBusy()`
  resolves the join). Risk to verify: free state on a router is AP+STA+BT.
- **A flash no longer wipes anything.** `markFirmwareVersion()` only records `bootcfg/fw_mark`.
  `FACTORY;RESET` is the only wipe.
- Details, root causes and open device tests: `SESSION-2026-12-23-LINK.md` and `HANDOFF.md`.

Do-not-break invariants: `FAILSAFE.md`. Gates: `node tools/check-firmware-contract.mjs`,
`node tools/check-webpage-js.mjs`.

## Files

| File | Role |
|---|---|
| `FAILSAFE.md` | the invariants — read before changing behaviour |
| `TODO.md` | open rounds, newest first; `DONE` rows keep their evidence |
| `RUNSHEET.md` | the bench script for the build currently in `Config.h` |
| `DEVICE-TESTS.md` | every device row and its result (the evidence of record; never deleted) |
| `CHANGELOG.md` | the single history of every released build |
| `RECORDS-INVENTORY.md` | what is stored in car NVS, app storage and Supabase, and what a reset clears |
| `GUIDE.md` | this repo's role in the fleet, lineage, compatibility contract |
| `storyboard.md` | OLED screen design |

## History

`CHANGELOG.md` and `DEVICE-TESTS.md` are the log. Dated one-off snapshots and session notes
(`2026-11-27-bench-readiness.md`, `SESSION-2026-10-30-2WD1M-NEW-CAR.md`) were removed on
2026-12-01: their content is in the two files above, and their "current state" paragraphs had
become actively misleading (they claimed builds that this tree has not run for weeks).

Rule for future sessions: a snapshot file is allowed to live only until the next round ends. If a
fact matters, it belongs in `CHANGELOG.md` (history) or `TODO.md` (open work) — not in a snapshot.
