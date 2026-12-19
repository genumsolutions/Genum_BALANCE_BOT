# TRACKS — Genum_2WD1M_CAR_NEW (INDEX)

> Per-project tracking layer. Updated BEFORE and AFTER every session that touches this repo.
> **Read this file first, then `FAILSAFE.md`. Do not trust a dated paragraph over `Config.h`.**

**Current firmware: `3.0.4`** (`Config.h:FW_VERSION` is the single source of truth).
**State: source complete, gates green, NOT device-verified** (F-61 — a green gate is never
evidence that a car behaves).

## What is current (2026-12-01, the link round)

- Liveness is real for Bluetooth: the socket counts as alive from **attachment**, fed by a byte in
  either direction, with `BT_SPP_STALL_MS` (6 s) as the window. A dead-but-attached socket can no
  longer report connected forever.
- One final `STATE` goes out on the loss edge, so both surfaces show the drop in the same tick.
- `LINK_OWNER_HOLD_MS` is 250 ms: the car offers the other method again almost immediately.
- **A flash no longer wipes anything.** `markFirmwareVersion()` only records `bootcfg/fw_mark`.
  `FACTORY;RESET` is the only wipe. The car returns to its last used network after an upload.
- The app's settings menu no longer carries the Wi-Fi/Bluetooth off switches, and its drive deck
  locks when the car goes silent.

Open work, rulings and the five acceptance rows for the next bench session:
`../../organize/todo/2026-12-01-link-round.md`. Do-not-break invariants 16–21: `FAILSAFE.md`.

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
