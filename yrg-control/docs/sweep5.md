# Sweep 5: Save Preset with a real change

Goal: capture the preset save frame that was missing from sweep4 because
the data did not change then. `F0 00 01 67 02 02 01 F7` was expected.

Capture: `captures/archive/sweep5.bin` (34.8 s, text usbmon `1t`, 42 events,
23 MIDI frames, device `1:4`, EP `0x01` out / `0x02` in).

## Procedure

| # | Action | Time, s |
|---|---|---|
| 1 | Refresh (before capture, not in dump) | — |
| 2 | Velocity 100 → 99 | 5.9 |
| 3 | **Save Preset** | 8.4 |
| 4 | Velocity 99 → 100 | 19.5 |
| 5 | **Save Preset** | 21.2 |

## What arrived

| Time, s | Frame | Meaning |
|---|---|---|
| 5.903 | `F0 00 01 67 06 02 63 F7` | write Velocity = 99 (`06:02`) |
| 8.363 | `F0 00 01 67 00 10 F7` | apply after Save Preset |
| 19.464 | `F0 00 01 67 06 02 64 F7` | write Velocity = 100 |
| 21.161 | `F0 00 01 67 00 10 F7` | apply after Save Preset |

There are no reads in the capture: the panel writes only the changed field and confirms
the change with `00 10`. For each write the device replied `7E 00 66 F7`.

There are no `02 xx` frames in sweep5.bin. Moreover, they are absent from all six
captures (`raw-bus1`, `raw-vol`, `sweep2`…`sweep5`) — checked programmatically.

## Conclusion

**Save Preset = write changed fields + `00 10`. The Save button sends no separate
`02 02 <preset>` frame** — neither with unchanged data (sweep4)
nor with a real change (sweep5).

Consequences:

1. `Save Preset` in the panel does not address a preset at all: the device takes
   the current preset number from `00:01`, and the write goes to the working copy.
2. The line `F0 00 01 67 02 02 <preset>` in the early protocol revision is not
   confirmed by any capture. It probably came from a manual dump
   and describes something other than a panel command (or was parsed incorrectly).
   Until directly confirmed, treat it as unverified.
3. `yrg-control preset-store` is implemented from this unconfirmed command —
   use only deliberately and with a backup.

## State after the experiment

Read from the device right after the capture:

```
page 00 index 01: 01   current preset 1
page 06 index 02: 64   velocity = 100
```

That is, preset 1 returned to its original value, the file
`captures/preset1-backup.json` matches the current state (`06:02` = `64`).

## Power-off experiment (performed)

1. In the panel Velocity 100 → 99, Save Preset; reading confirmed `06:02 = 63`.
2. The guitar was turned off and on again.
3. Read `06:02 = 64` — **100**, so the change did not survive
   the reboot. Then `00:01 = 01`, the preset is the same.

Conclusion: **`00 10` (apply) does not write to flash** — only the working copy changes,
it is lost on power off. A separate flash write mechanism is needed.

## sweep6.bin — repeat capture from a clean state

After Refresh with the panel Velocity 100 → 99 → Save Preset:

| Time, s | Frame |
|---|---|
| 7.391 | `F0 00 01 67 06 02 63 F7` |
| 8.874 | `F0 00 01 67 00 10 F7` |

Neither `02 02` nor any other frames — the same as in sweep5.
Working copy after the experiment: `06:02 = 63` (99), preset 1.

Separately: on the panel screenshot before the capture Volume Guitar was shown as
`1`, while the device returned `01:02 = 09`; the other fields (Synth 4, Track 11,
Track # 1, Patch 1, Transpose 0, Velocity 100) matched. Probably the panel
was showing a state not read before Refresh.

## Cause found: panic commits the working copy to flash

After sweep6 the working copy had `06:02 = 63` (99). The panel was closed with the
QUIT button, the guitar was turned off and on — `06:02 = 63`, **99 survived power**.
So flash writing happens on panel exit, not on Save.

Both QUIT captures (`quit.bin`, `quit2.bin`) contain only the panic
`B0..BF 7B 00` (All Notes Off) and `B0..BF 79 00` (Reset All Controllers)
on all 16 channels — not a single SysEx. No `02 02` frame at all.

Check without the panel: wrote into the working copy `06:02 = 61` (97), sent
the same panic on channels 1–16 via `yrg-control cc`, turned the guitar
off and on. Read: `06:02 = 61` — **97 persisted in flash**.

Conclusion: **the device commits the working copy to the current preset when it
receives the All Notes Off / Reset All Controllers panic**. On QUIT the panel only sends
this panic; there is no separate save command, `02 02` does not exist.

Preset save order: change values → `00 10` (Save Preset or
`param set`) → panic on 16 channels.

After the experiment preset 1 was returned to Velocity 100 (`param set 0x06 0x02 0x64`)
and the panic sent again. Verified by turning the guitar off and on:
`06:02 = 64`, i.e. 100 is back in flash. Both operations — writing 97
and returning 100 — are confirmed by device reboot.

## What remains to find out

1. Whether one panic message is enough (only `7B` or only `79`,
   one channel or all 16) — currently "all 16 channels, both CCs" has been tested.
2. Write timing: after the panic the device may be busy with flash —
   the first read right after writing once returned `00`, the repeat — `64`.
3. Switching preset 1 → 2 → 1: whether it commits the working copy by itself.
