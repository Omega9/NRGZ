# Recording native panel traffic under Wine (without usbmon and root)

usbmon requires root, and `connect_from` to the Wine port is rejected (`-EINVAL`),
so panel traffic is captured by intercepting ALSA calls inside the Wine process.

## Method

`captures/panel-spy.c` — an LD_PRELOAD wrapper over `snd_seq_event_output` /
`snd_seq_event_output_direct`: logs SysEx (and CC/notes) to a file, then
calls the original. Build and run:

```sh
clang -shared -fPIC -O2 -o /tmp/gigatool/spy.so captures/panel-spy.c -ldl -lasound
WINEPREFIX=~/.local/share/winegui/prefixes/Music LD_PRELOAD=/tmp/gigatool/spy.so \
  wine "C:\\Program Files (x86)\\YRG_App\\YRG_APP_PCPanel.exe"
```

Log: `/tmp/gigatool/preload.log`, copy — `captures/archive/panel-live.log`;
panel screenshot — `captures/archive/panel-live.png`.

## What the panel does

Startup (matches `start.bin`):

```
14 01 -> 16 11 00 -> 10 00 03 -> 1A -> 16 10 07 -> 43 reads (Get Preset)
```

`Get Preset` and `Refresh` send only reads `10 page index` (43 and 44).

The panel reads **37 unique addresses**:

```
00:03 00:12 01:03 0A:07 07:01 06:02 0A:09 0A:08 0A:03 05:02 0A:0A
05:20 05:00 07:00 08:00 06:00 01:00 02:00 05:01 08:01 01:01 02:01
04:01 03:05 03:01 01:04 02:04 03:04 01:02 02:02 04:02 09:00 09:01
0A:06 00:01 07:02 0A:00
```

It does not read `0A:01`, `0A:02`, `0A:05` — probably service ones, not exposed in the UI.
`05:20` is read by sub-indexes.

## Writing a field

Changing Patch in the panel produced exactly one frame:

```
F0 00 01 67 03 01 01 F7     (03:01 = 01), without 00 10
```

That is, the panel does not send `apply` for every field change — the device
applies the write itself. `00 10` in earlier captures came from Save Preset,
not from editing a field.

## usbmon capture with root and Xvfb

With a root capture (`captures/archive/panel-usb.bin`, 686 messages) and the panel
running in `Xvfb :99`, we managed to walk the fields. In Xvfb `xdotool` clicks
focus spinboxes (in Xwayland they do not), so the panel sends exactly the
write we are making.

Confirmed panel writes (response to each — `7E 00 66 F7`):

| Field | Address | Values |
|---|---|---|
| Transpose | `01:03` | `3F` → `40` |
| Slide Range | `07:01` | `03` → `02` |
| Whammy Range | `07:02` | not changed separately |
| Global Volume | `00:02` | `41` → `40` |
| Velocity | `06:02` | `65` → `64` |
| Velocity Table Guitar | `01:04` | `03` → `04` → `05` → `04` |
| Velocity Table Synth | `02:04` | `03` → `04` → `05` → `04` |
| Tap Mode | `06:00` | `01` → `00` |
| String Gain | `0A:0A` | `00 09` (sub 00 = 9) |
| Custom Tuning | `05:20` | `00 29 2E 33 38 3C 40 00 00` |
| MIDI Channel | `03:05` | `01` → `00` |
| Hammer Predelay | `0A:03` | `06 06` → `06 05` |
| Trigger Sensitivity | `0A:00` | `06` → `05` |

Important: vector fields are written with a sub-index —
`page index sub value` (`0A 0A 00 09` — String Gain of string 0 = 9;
`05 20 00 …` — Custom Tuning sub 00 and 6 tuning bytes). Scalar fields
are written as `page index value`. The panel does not send `00 10` apply here.

## Remaining fields and flags (Xvfb, second pass)

More toggles confirmed (response `7E 00 66 F7` to each):

| Field | Address | Writes |
|---|---|---|
| Hammer Decay | `0A:06` | `07` → `06` |
| Modulation Depth (Pd) | `09:00` | `09 00 01 41` → `09 00 01 40` |
| Hammer Enable (HE) | `0A:08` | `01` → `00` |
| Crossfader Filter (CF) | `0A:07` | `01` → `00` |
| Left Handed (LH) | `00:12` | `00` → `01` |
| Auto Silence (RS) | `05:02` | `01` → `00` |
| Open Tuning | `05:00` | `01` → `00` |

Writing `09:00` goes with an extra byte (`09 00 01 41`), not as a scalar
`page index value` — probably Pd/PS are sent as a pair.

PS (`09:01`) never appeared as a separate write: clicks on the arrow landed
in Pd, and no `09 01` write is present in the log — the PS format remains unclear.
## Session 3: od, Track #, Whammy and the "You Rock" field

The usbmon dump `captures/archive/panel-od.bin` (357,702 bytes) turned out unusable:
a foreign device (`Ii:1:003`) got into it, no protocol frames
(`grep -c "F0 00 01 67"` = 0). The reliable source of this session is the
`LD_PRELOAD` log; copy — `captures/archive/panel-od.log`.

Confirmed writes (response `7E 00 66 F7` to each):

| Field | Address | Writes |
|---|---|---|
| od — Open string damping (checkbox) | `0A:09` | `01` → `00` → `01` |
| Track # | `04:01` | `01` → … → `4A`, wrap `4A` → `00`; return `00` |
| Whammy Range | `07:02` | `03` (with Slide Range `03`) → `02` |
| Field under "You Rock" | `08:01` | `01` → `00` |

Observations:

- The `chkOpenStringDamping` checkbox — a circle at `(56,394)`. Clicking the word `od`
  next to the circle produces no frames: it hits the label.
- Track #: raw range `00`…`4A` (panel `1`…`75`). After `4A` the counter
  goes to `00` (wrap), so the "top" is fixed by the last value before zeroing;
  pressing down wraps `00` → `4A`.
- Whammy: with Slide Range `02` the up arrow is blocked; after raising
  Slide Range to `03`, Whammy rose to `03` — the "no more than
  Slide Range" constraint applies to the up arrow.
- The field under the "You Rock" radio button writes `08:01` (raw `00`, displayed `1`) —
  display = raw + 1, like Track #.

## Returning values

After the session: `04:01` = `00`, `0A:09` = `00`, `07:01` = `02`, `07:02` = `02`,
`08:01` = `00`. Dump `snapshot-before.json` vs the new one — **0 changes**.

Incidentally it turned out: writing `00:01` (preset_number) zeroes the service
`00:03` (`01 03 00 09 00 00 00`) and gets no acknowledgment; `preset-recall`
also stays unanswered. A program change to preset 1 restores
both `00:01` and `00:03` — that is what returned the baseline.

Reset and Reset All Presets were not pressed. The panel was stopped with `kill -TERM`,
then `-9`: no `7B`/`79` panic in the log (0 matches), flash untouched.

## Session 4: PS, Slide mode and limits (Xvfb, log `captures/archive/panel-ps.log`)

Confirmed by writing:

| Field | Address | Writes |
|---|---|---|
| PS — Modulation Speed | `09:01` | `09 01 01 21` (33) → `09 01 01 20` (32) |
| Slide mode (Slide radio button) | `07:00` | `01` → `00` |

PS is written in the same vector format as Pd: `page index 01 value`
(an extra byte `01` before the value). Clicking the field `(376,278)` + arrow
up/down is the working way; the spinbox arrow at `(398,278)` misses.

Device limits (RAM, checked by reading):

| Field | Accepted | Rejected |
|---|---|---|
| Slide Range `07:01` | `01` … `0C` | `00`, `0D` and above |
| Whammy Range `07:02` | `02` … `0C` | `0D` and above; `00` not tested |
| Transpose `01:03` | `00` … `7F` | — (display = raw − 64) |
| Velocity `06:02` | `00` … `7F` | — |
| Patch `03:01` | `00` … `7F` | — |

Important: the device does **not** link Whammy to Slide — with Slide Range `02`
writing Whammy `03` is accepted; the "Whammy ≤ Slide Range" constraint lives
only in the panel UI.

Methodological note: reading immediately after a write is unreliable (`param get`
returns `00`); a pause of ~0.7–1 s is needed between `param set` and `param get`.

Return: Slide `02`, Whammy `02`, Transpose `40`, Velocity `64`, Patch `00`;
`diff` with `snapshot-before.json` — **0 changes**. The panel was stopped without
QUIT, no panic.

## Session 5: UI mapping of "unidentified" addresses (11 addresses)

Method: write a value → click **Refresh** → snapshot the window → compare with
the reference snapshot (`magick compare -metric AE`), then roll back and re-check. Panel in Xvfb, log — `captures/archive/panel-ui-map.log`.

| Address | What in the UI | Write | UI reaction |
|---|---|---|---|
| `01:00` | **Guitar** radio button (circle, root `25,127`) | `0`/`1` | yes: `0` clears the dot |
| `01:01` | value field under Guitar (`48,150`) | `0`/`1` | yes: digit changes |
| `02:00` | **Synth** radio button (`101,127`) | `0`/`1` | yes |
| `02:01` | field under Synth (`124,150`) | `0`/`1` | yes |
| `05:01` | field under **Open Tuning** (`124,194`) | `0`/`1` | yes |
| `08:00` | **You Rock** radio button (`25,171`) | `0`/`1` | yes |
| `08:01` | field under You Rock (`48,194`) | `0`/`1` | yes (display = raw + 1) |
| `0A:01` | none (vector field: 6 per-string values) | only via sub-index | no (AE = 0) |
| `0A:02` | none (vector field: 6 per-string values) | only via sub-index | no (AE = 0) |
| `0A:05` | — | scalar not accepted (`04` does not change) | no (AE = 0) |
| `00:03` | — | accepted neither as scalar nor sub | no (AE = 0) |

Conclusion on the Preset block structure: (flag, value) = (`01:00`,`01:01`) —
Guitar, (`02:00`,`02:01`) — Synth, (`08:00`,`08:01`) — You Rock,
(`05:00`,`05:01`) — Open Tuning.

Technical gotchas:

- A scalar write to vector `0A:01` (`0A 01 05`) writes `77` into the last
  byte and destroys the vector: `0A 0A 0A 0A 0A 0A` → `0A 0A 0A 0A 0A 77`.
  It can be restored only via sub-indexes:
  `F0 00 01 67 0A 01 <sub> 0A F7`, sub = 0…5.
- Vector `0A:02` (`01`×6) is written the same way — via sub-indexes.
- `0A:05` and `00:03` do not accept writes (read-only/service).
- During the session `05:20` (Custom Tuning) quietly changed: the second byte
  `01` → `00` for sub 00…08. An attempt to write `05 20 00 <6 notes> 00 00`
  moved sub 00 to `01 01 77 00…`. Restored with **program change 1**:
  the preset was reloaded from flash, `diff` against the baseline — **0**.
  Conclusion: after experiments with vectors, send a PC and check `diff`.

Result: all values returned, `diff` with `snapshot-before.json` — 0
changes; the panel was stopped without QUIT, no panic.

## Session 6: firmware version, Track # limit and 08:01

The "My You Rock Guitar" block of the panel shows:

```
Serial Number:   [YRG_00005812]   — matches handshake 7C 00 "YRG_00005812"
Firmware Version: 1.309           — the device reports 1.309, not 1.132
Library Version:  8
```

**Track #**: the panel spinbox goes `1`…`75` (raw `00`…`4A`), after `4A`
it goes to `00` — exactly like the device. The 1.105 manual states 35 tracks,
i.e. the 75 range is an extension of firmware 1.309, not a panel bug.

**08:01 (You Rock Scale Type)**: the panel accepts `08 01 01` (type 2),
`08 00` — the You Rock mode itself. Officially there are two types (Type 1/2, errata 1.25).

Return: `04:01` = `00`, `08:01` = `00`; `diff` against the baseline — **0**; panel
stopped without QUIT, no panic. Log: `captures/archive/panel-track-range.log`.
