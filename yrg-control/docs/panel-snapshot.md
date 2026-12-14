# Snapshot of the official panel (YRG_APP_PCPanel v1.099)

A summary of everything recorded about the panel under Wine: startup, buttons, all fields
that were managed, and what remains uncovered. Sources:
`captures/archive/start.bin`, `quit.bin`, `quit2.bin`, `sweep4.bin`, `sweep5.bin`,
`sweep6.bin`, `panel-usb.bin`, `panel-live.log`, `panel-xvfb.log`,
`panel-xvfb2.log`.

## How it was captured

- **usbmon** (`1u`, root) — full panel traffic and device responses;
- **LD_PRELOAD** `captures/panel-spy.c` — interception of `snd_seq_event_output`,
  full hex without truncation, works without root;
- **Xvfb :99** — panel in a virtual X, `xdotool` clicks focus
  spinboxes (in Xwayland focus was not given).

## Lifecycle

| Event | Frames |
|---|---|
| Startup / connection | `14 01` → `7B 14 77`; `16 11 00` → `7C 00 "YRG_00005812" 00 00 00 00`; `10 00 03`; `1A` → `7C 02 …`; `16 10 07` → `7C 03 …`; then 43 reads |
| `Get Preset` | 43 reads `10 page index` |
| `Refresh` | 44 reads (the same + `00:12` first) |
| `Save Preset` | write changed fields + `00 10` (sweep4/5) |
| `Reset` | `16 18` → `7E 00 66`, then 43 reads |
| `Reset All Presets` | `18` → `7E 00 66`, `00 01 01`, 43 reads |
| `QUIT` | panic `B0..BF 7B 00` and `B0..BF 79 00` on 16 channels |

## Fields (confirmed by panel writes)

| Element | Address | Frames |
|---|---|---|
| Transpose | `01:03` | `3F` → `40` |
| Slide Range | `07:01` | `03` → `02` |
| Global Volume | `00:02` | `41` → `40` |
| Velocity | `06:02` | `65` → `64` |
| Velocity Table Guitar | `01:04` | `03 → 04 → 05 → 04` |
| Velocity Table Synth | `02:04` | `03 → 04 → 05 → 04` |
| Volume Guitar | `01:02` | `0A` → `09` |
| Volume Synth | `02:02` | `05` → `04` |
| Volume Track | `04:02` | `0A` → `0B` |
| Velocity Table MIDI | `03:04` | `03 → 04 → 05 → 04` |
| Tap Mode | `06:00` | `01` → `00` |
| String Gain | `0A:0A` | `00 09` (sub 00) |
| Custom Tuning | `05:20` | `00 29 2E 33 38 3C 40 00 00` |
| MIDI Channel | `03:05` | `01` → `00` |
| Hammer Predelay | `0A:03` | `06 06` → `06 05` |
| Hammer Decay | `0A:06` | `07` → `06` |
| Trigger Sensitivity | `0A:00` | `06` → `05` |
| Pd (Depth) | `09:00` | `09 00 01 41` → `09 00 01 40` |
| Patch | `03:01` | `01` → `00` |
| Hammer Enable | `0A:08` | `01` → `00` |
| Crossfader Filter | `0A:07` | `01` → `00` |
| Left Handed | `00:12` | `00` → `01` |
| Auto Silence | `05:02` | `01` → `00` |
| Open Tuning | `05:00` | `01` → `00` |

The response to each write is `7E 00 66 F7`. The panel does not send `apply 00 10` when editing
a field: the device applies the write itself.

Vector fields are written with a sub-index: `page index sub value`
(`0A 0A 00 09` — String Gain of string 0 = 9; `05 20 00 …` — Custom Tuning).

## The panel reads 37 addresses

```
00:03 00:12 01:03 0A:07 07:01 06:02 0A:09 0A:08 0A:03 05:02 0A:0A
05:20 05:00 07:00 08:00 06:00 01:00 02:00 05:01 08:01 01:01 02:01
04:01 03:05 03:01 01:04 02:04 03:04 01:02 02:02 04:02 09:00 09:01
0A:06 00:01 07:02 0A:00
```

It does not read `0A:01`, `0A:02`, `0A:05` — probably service ones.

## panel-full.bin capture (root, 18:05–18:10)

This capture (800 messages) recorded: panel startup (`14 01`,
`16 11 00`, `1A`), editing **Pd** (`09 00 01 3F`, then return
`09 00 40` and correct `09 00 01 40`) and **Transpose** (`01 03 41` →
`01 03 40`). Response to each write — `7E 00 66 F7`.

The remaining fields (Volume Guitar/Synth/Track, Velocity Table MIDI, flags and
others) were captured before this recording — they are in `captures/archive/panel-usb.bin`,
`captures/archive/panel-xvfb2.log` and `captures/archive/panel-snapshot2.log`, but did not make it into
`panel-full.bin`: clicking small arrows took time, and the recording ended earlier.

## panel-full2.bin capture (root, 18:17–18:27): one pass over the fields

Under this capture the panel in Xvfb went through:

| Field | Address | Frames |
|---|---|---|
| Volume Guitar | `01:02` | `08` → `09` |
| Volume Synth | `02:02` | `03` → `04` |
| Volume Track | `04:02` | `0A` → `0B` |
| Velocity | `06:02` | `63` → `64` |
| Velocity Table Guitar | `01:04` | `03 → 02 → 03` |
| Velocity Table Synth | `02:04` | `03 → 02 → 03` |
| Velocity Table MIDI | `03:04` | `03 → 02 → 03` |
| Transpose | `01:03` | `3F → 3E → 3F` |
| Slide Range | `07:01` | `01` → `02` |
| Global Volume | `00:02` | `3F` → `40` |
| Hammer Predelay | `0A:03` | `06 04` → `06 05` |
| Trigger Sensitivity | `0A:00` | `04` → `05` |
| MIDI Channel | `03:05` | `13` → `00` |
| String Gain | `0A:0A` | `00 09` → `00 0A` |
| Custom Tuning | `05:20` | `00 27…` → `00 28…` |
| Hammer Enable (HE) | `0A:08` | `01` → `00` |
| Crossfader (CF) | `0A:07` | `01` → `00` |
| Left Handed (LH) | `00:12` | `00` → `01` |
| Auto Silence (RS) | `05:02` | `01` → `00` |
| Open Tuning | `05:00` | `01` → `00` |
| Tap Mode | `06:00` | `01` → `00` |

Value returns also got into the capture (`01 03 40`, `01 04 02`, `02 04 02`,
`03 04 02`, `07 02 02`) — they were sent by `yrg-control param set`, not the panel.
Panel startup in the capture: `14 01`, `16 11 00`, `1A`.

## What is missing from the snapshot

- **Track #** (`04:01`) — clicks on the field/arrow produced no writes.
- **Whammy Range** (`07:02`), **PS** (`09:01`), **od** (`0A:09`) — not
  confirmed by a write (in `panel-full2.bin` there is only `07 02 02` —
  that is a return via CLI, not the panel).
- **Guitar/Synth/You Rock switches** (top-left block) — not tested.
- **Show MIDI Config** — the click produced no frames; probably it is only a
  local diagnostic window.
- **Save Preset** in Xvfb produced no frames (the button seems active only when
  there are changes); its frames were confirmed earlier in `sweep4/sweep5`.
- Sub-indexes of String Gain (strings 1–5) and Custom Tuning (sub 01–08) were not
  walked.
