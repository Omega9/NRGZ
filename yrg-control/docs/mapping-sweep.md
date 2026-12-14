# Sweep of unknown fields (order is mandatory)

Capture: `sudo timeout 900 cat /sys/kernel/debug/usb/usbmon/1u > captures/archive/sweep2.bin`

Numeric fields — change one at a time, in this order, pause 2–3 seconds,
one step per field in the given direction (at the minimum — up).

| # | Panel field | Direction |
|---|---|---|
| 1 | HP — Hammer pre-delay | down |
| 2 | ES — Trigger sensitivity | down |
| 3 | Hd — Hammer On decay | down |
| 4 | Transpose | down |
| 5 | Velocity table · Guitar | down the list |
| 6 | Velocity table · Synth | down the list |
| 7 | Velocity table · MIDI | down the list |
| 8 | Bend · Sr | down |
| 9 | Bend · br | down |
| 10 | Patch PC | down |
| 11 | Custom Tuning — first string | down |

## Separate sweep: checkboxes

The state changes only by toggling. Order:

1. od — Open string damping
2. HE — Hammer Enable
3. CF — Crossfader Talk
4. LH — Left Handed Mode
5. RS — Auto Silence Open Strings
6. Tap Mode
7. Open Tuning

## Result (sweep2.bin, matching by time)

| # | Field | Address | Frame |
|---|---|---|---|
| 1 | HP | 0A:03 | `06 05` (per-string vector) |
| 2 | ES | 0A:00 | `05` |
| 3 | Hd | 0A:06 | `05` |
| 4 | Transpose | 01:03 | `0x3B` |
| 5 | Velocity · Guitar | 01:04 | `01` |
| 6 | Velocity · Synth | 02:04 | `02` |
| 7 | Velocity · MIDI | 03:04 | `02` |
| 8 | Bend · Sr | 07:01 | `01`, then `02` |
| 9 | Bend · br | 07:02 | `02`, then `01`; nearby `07:00` 01→00 |
| 10 | Patch | 03:01 | `0x60` |
| 11 | Custom Tuning | 05:20 | `28 2E 33 38 3C 40` |

Bend · br cannot be lowered from its current value — at that moment the panel wrote
`07:00` and `07:02`, and that is the stall.

After the sweep (3243–3263) the panel also wrote `0A:07..0A:09`, `00:12`,
`05:00`, `05:02`, `06:00` — these are flags/synchronization, not numeric fields.

## Sweep 3: checkboxes (od, HE, CF, LH, RS, Tap Mode, Open Tuning)

Capture: `sudo timeout 900 cat /sys/kernel/debug/usb/usbmon/1u > captures/archive/sweep3.bin`

Toggle each checkbox once, in this order, pause 2–3 seconds.
A checkbox changes only the 0/1 state — the frame will contain `page index 00` or
`page index 01`.

| # | Checkbox | Now | After |
|---|---|---|---|
| 1 | od — Open string damping | off | on |
| 2 | HE — Hammer Enable | on | off |
| 3 | CF — Crossfader Talk | on | off |
| 4 | LH — Left Handed Mode | off | on |
| 5 | RS — Auto Silence Open Strings | on | off |
| 6 | Tap Mode | off | on |
| 7 | Open Tuning | off | on |

Do not press `Save Preset`. After the sweep, turn the guitar off and on —
edits in memory will be lost, presets will remain as they were.

## Result (sweep3.bin)

Exactly seven frames, the order matched the toggles:

| # | Checkbox | Address | Frame |
|---|---|---|---|
| 1 | od — Open string damping | 0A:09 | `01` |
| 2 | HE — Hammer Enable | 0A:08 | `00` |
| 3 | CF — Crossfader Talk | 0A:07 | `00` |
| 4 | LH — Left Handed Mode | 00:12 | `01` |
| 5 | RS — Auto Silence Open Strings | 05:02 | `00` |
| 6 | Tap Mode | 06:00 | `01` |
| 7 | Open Tuning | 05:00 | `01` |

The values agree with the initial states: HE and CF were turned off, LH, Tap
Mode and Open Tuning were turned on. All seven addresses are 0/1 flags.

## Cross-check against a panel screenshot (preset 99)

| Field | Panel | On device | Address | Conclusion |
|---|---|---|---|---|
| Preset | 99 | 0x63 = 99 | 00:01 | matched |
| Volume Guitar | 11 | 0x0B = 11 | 01:02 | matched |
| Volume Synth | 6 | 0x06 | 02:02 | matched |
| Volume Track | 11 | 0x0B | 04:02 | matched |
| Track # | 75 | 0x4A = 74 | 04:01 | display = raw + 1 |
| Velocity | 100 | 0x64 | 06:02 | matched |
| Pd / PS | 64 / 32 | 0x40 / 0x20 | 09:00 / 09:01 | matched |
| Transpose | 0 | 0x40 = 64 | 01:03 | display = raw − 64 |
| Velocity table · Guitar | 2 Soft | 01 | 01:04 | display = raw + 1 |
| Velocity table · Synth | 3 Medium | 02 | 02:04 | display = raw + 1 |
| Velocity table · MIDI | 3 Medium | 02 | 03:04 | display = raw + 1 |
| HP | 5 | 05×6 | 0A:03 | matched |
| ES | 6 | 05 | 0A:00 | display = raw + 1 |
| Hd | 6 | 06 | 0A:06 | matched |
| String Gain | 10 10 10 10 9 8 | 0A 0A 0A 0A 09 08 | 0A:0A | matched |
| Patch PC | 99 | 0x62 = 98 | 03:01 | display = raw + 1 |
| HE / CF | off / off | 00 / 00 | 0A:08 / 0A:07 | matched |
| LH | on | 01 | 00:12 | matched |
| Tap Mode | on | 01 | 06:00 | matched |
| Open Tuning | on | 01 | 05:00 | matched |
| od | on | 01 | 0A:09 | matched |
| **RS — Auto Silence** | **on** | **00** | 05:02 | **mismatch** |

RS was checked: writing `05:02 = 01` cleared the checkbox in the panel (before/after screenshot),
so `05:02` is RS with inverted logic: `0` = enabled, `1` = disabled.
The value was returned to `00`. The panel updates the checkbox only on "Get Preset";
it does not redraw itself after a write.

## Session 3 (panel in Xvfb, LD_PRELOAD log)

Confirmed writes on hardware, each with response `7E 00 66 F7`:

| Field | Address | Writes | Note |
|---|---|---|---|
| od — Open string damping | `0A:09` | `01` → `00` → `01` | checkbox `(56,394)`; clicking the label does not work |
| Track # | `04:01` | `01` … `4A`, wrap `4A` → `00` | raw `00`…`4A`, panel `1`…`75` |
| Whammy Range | `07:02` | `03` with Slide `03`; return `02` | up is blocked when equal to Slide Range |
| Field under "You Rock" | `08:01` | `01` → `00` | display = raw + 1 |

Misc: writing `00:01` (preset_number) zeroes `00:03`
(`01 03 00 09 00 00 00`) and is not acknowledged; `preset-recall` also gets no
response. A program change to preset 1 restores both fields.
The `snapshot-before.json` dump after returning the values — **0 changes**.

## Session 4 (panel in Xvfb: PS, Slide mode, limits)

| Field | Address | Writes | Conclusion |
|---|---|---|---|
| PS — Modulation Speed | `09:01` | `09 01 01 21` → `09 01 01 20` | vector format `page index 01 value`, like Pd |
| Slide mode | `07:00` | `01` → `00` | Slide radio button next to `Sr` |

Device limits (RAM, confirmed by reading):

| Field | Accepted | Rejected |
|---|---|---|
| Slide Range `07:01` | `01`…`0C` | `00`, `0D`+ |
| Whammy Range `07:02` | `02`…`0C` | `0D`+ (for `00` not tested) |
| Transpose `01:03` | `00`…`7F` | — |
| Velocity `06:02` | `00`…`7F` | — |
| Patch `03:01` | `00`…`7F` | — |

Whammy is not linked to Slide at the device level: with Slide `02`, writing
Whammy `03` is accepted; the "≤ Slide Range" constraint is only in the panel UI.
Reading immediately after writing is unreliable (`param get` returns `00`) — a pause of
0.7–1 s is needed.

Return: Slide `02`, Whammy `02`, Transpose `40`, Velocity `64`, Patch `00`;
`diff` against the baseline — **0 changes**.

## Session 5 (UI mapping of addresses, writes with Refresh and rollback, 11 addresses)

| Address | Interface | Coordinate (root) | Write | UI reaction |
|---|---|---|---|---|
| `01:00` | Guitar radio button | `25,127` | `0`/`1` | yes: `0` clears the dot |
| `01:01` | field under Guitar | `48,150` | `0`/`1` | yes: digit changes |
| `02:00` | Synth radio button | `101,127` | `0`/`1` | yes |
| `02:01` | field under Synth | `124,150` | `0`/`1` | yes |
| `05:01` | field under Open Tuning | `124,194` | `0`/`1` | yes |
| `08:00` | You Rock radio button | `25,171` | `0`/`1` | yes |
| `08:01` | field under You Rock | `48,194` | `0`/`1` | yes (display = raw + 1) |
| `0A:01` | none (vector field: 6 per-string values) | — | only via sub-index | no (AE = 0) |
| `0A:02` | none (vector field: 6 per-string values) | — | only via sub-index | no (AE = 0) |
| `0A:05` | none | — | not writable (`04` does not change) | no (AE = 0) |
| `00:03` | none | — | read-only | no (AE = 0) |

The Preset block = (flag, value) pairs: Guitar `01:00`/`01:01`,
Synth `02:00`/`02:01`, You Rock `08:00`/`08:01`, Open Tuning `05:00`/`05:01`.

Gotchas: a scalar write to vector `0A:01` writes `77` and breaks the vector —
restore only via `F0 00 01 67 0A 01 <sub> 0A F7`; `0A:05` and `00:03`
do not accept writes. Incidentally `05:20` (Custom Tuning) lost its second byte
(`01`→`00`), restored by **program change 1**; final `diff` — 0.

## Session 6 (firmware version and Track #)

The panel shows Firmware `1.309`, Library `8`, Serial `YRG_00005812`.
Track # in the panel is `1`…`75` (raw `00`…`4A`) with a wrap `4A` → `00`;
the 1.105 manual says 35 tracks, so 75 is an extension of firmware 1.309.
`08:01` — You Rock Scale Type: `1` = second type, `0` — first.
Returning values and `diff` — 0.
