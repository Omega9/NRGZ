# Sweep 4: panel buttons and MIDI channels

Baseline dump before the experiment: `captures/baseline-2026-12-14.json`
(preset 99, patch 98, all fields readable).

Capture:

```
sudo timeout 600 cat /sys/kernel/debug/usb/usbmon/1u > captures/archive/sweep4.bin
sudo chown $USER captures/archive/sweep4.bin
```

## Procedure

| # | Action in panel | What we check |
|---|---|---|
| 1 | Current Preset → **1** | which frames preset selection sends |
| 2 | **Get Preset** | sequence of reads `10 page index` |
| 3 | **Refresh** | whether it differs from Get Preset |
| 4 | **Save Preset** | frame `02 02 nn`; save preset 1 onto itself |
| 5 | MIDI Channel: 1 → 2 | mono-channel address, normal mode |
| 6 | MIDI Channel: 2 → 1 | return |
| 7 | MIDI Channel: 1 → 17 | MONO mode, strings on channels 1–6 |
| 8 | MIDI Channel: 17 → 18 | strings on channels 7–12 |
| 9 | MIDI Channel: 18 → 19 | strings on channels 6–1 |
| 10 | MIDI Channel: 19 → 20 | strings on channels 12–7 |
| 11 | MIDI Channel: 20 → 1 | return to normal mode |

There are no separate string channels in the panel: lines `E: Ch. 1 …` are only
a display, and the mode is set by a single MIDI Channel value (1–20).

Pause 2–3 seconds between actions. Order matters: I will use it to associate
frames with fields.

## About Save Preset

Before pressing, make sure **Current Preset = 1**. Then the panel will save
into preset 1 the same values it loaded from it — the flash write will be
without changes. Saving to 99 or another preset is not needed.

## MIDI Channel value table

| Value | String 1 (low E) | 2 (A) | 3 (D) | 4 (G) | 5 (B) | 6 (high E) |
|---|---|---|---|---|---|---|
| 1–16 | n | n | n | n | n | n |
| 17 | 1 | 2 | 3 | 4 | 5 | 6 |
| 18 | 7 | 8 | 9 | 10 | 11 | 12 |
| 19 | 6 | 5 | 4 | 3 | 2 | 1 |
| 20 | 12 | 11 | 10 | 9 | 8 | 7 |

For values 1–16 all six strings are transmitted on a single channel `n`.

## sweep4.bin result (112 frames)

| Phase | Time | Frames | Conclusion |
|---|---|---|---|
| 1 | 1666.5 | `write 00:01 = 01` | selecting preset 1 |
| 2 | 1668.3–1669.0 | 43 reads | **Get Preset**: reads `10 page index` |
| 3 | 1671.4–1672.1 | 44 reads | **Refresh**: same reads + `00:12` first |
| 4 | 1676.0 | `00 10` (apply) | **Save Preset** with unchanged data |
| 5–9 | 1683.9–1705.2 | 23 writes | **MIDI Channel** |

### Get Preset and Refresh

Both buttons re-read the parameters with the same list (43 addresses,
`01:03` … `0A:00`). Refresh additionally reads `00:12` as the first frame.
They send no separate "commit".

### Save Preset

There is no `02 02 nn` frame in the capture — only `F0 00 01 67 00 10 F7` (apply).
It seems the panel saves only changes: with unchanged data there is nothing to write.
To capture the save frame, change a value and press Save
(this is already a flash write, do it deliberately and with a backup).

### MIDI Channel

The address is **`03:05`**, value `raw = channel − 1` (`00` = channel 1,
`0x10` = 17, `0x13` = 20). The sequence of writes in the capture:
`01, 00, 01…0F, 10, 11, 12, 13, 00` — matches cycling channels
1 → 2 → 1 → 17 → 18 → 19 → 20 → 1.
