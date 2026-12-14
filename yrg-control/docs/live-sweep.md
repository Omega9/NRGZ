# Live sweep: Transpose, Range/Whammy, Volume, Custom Tuning, unknown addresses

Capture: `captures/archive/live.bin` (usbmon `1u`, ~5 min), action journal —
`captures/archive/live-journal.txt`, before/after dumps — `captures/archive/live-before.json` and
`captures/archive/live-after.json`. All experiments were done only in the working copy (RAM),
without Save and without panic; the final `diff` of the dumps — **0 differences**.

## `7F` error responses

Two kinds were seen for the first time:

```
F0 00 01 67 7F 08 6F F7   write of an out-of-range value (7F, code 08 6F)
F0 00 01 67 7F 00 67 F7   read of an unsupported address (7F, code 00 67)
```

After `7F 08` the device still sends `7E 00 66 F7` for `00 10`, but
the value does not change.

## Transpose `01:03`

Wrote `3C`, `3D`, `3E` and returned `40`; reading after each — the same
value. No errors.

At raw `0x3C` (60) the panel shows **−4** (screenshot after Reset), at
raw `0x40` (64) — 0. So the display is: **`panel = raw − 64`**, not
`raw − 60`. The formula in `mapping-sweep.md` and `usage.md` has been fixed.

## Range / Whammy `07:01`, `07:02`

| Address | Write | Response | Read |
|---|---|---|---|
| `07:01` | `00` | `7F 08` | remained `02` |
| `07:01` | `0C` (12) | `7E 00 66` | `0C` |
| `07:01` | `02` (return) | `7E 00 66` | `02` |
| `07:02` | `00` | `7F 08` | remained `02` |
| `07:02` | `02` | `7E 00 66` | `02` |

The minimum for both is 2; values below are rejected with `7F 08`.

## Global Volume `00:02`

Reading `10 00 02` gets `7F 00 67 F7` — the address is not readable (write-only).
Writing and the CC7 echo were checked earlier.

## Custom Tuning `05:20`

Read by sub-indexes; the response is long (not 7 bytes):

```
F0 00 01 67 7B 05 20 01 01 <sub> <6 bytes of tuning> 00 00 00 00 00 00 <chk> F7
```

| sub | Tuning (raw) | Semitones |
|---|---|---|
| `00` | `28 2E 33 38 3C 40` | 40 46 51 56 60 64 |
| `01`–`08` | `28 2D 32 37 3B 40` | 40 45 50 55 59 64 |

`sub 00` — current tuning; the rest match the standard one.

## Unknown addresses (read only)

| Address | Value |
|---|---|
| `00:03` | `01 03 00 09 00 00 00` |
| `01:00` | `01` |
| `01:01`, `02:00`, `02:01`, `05:01`, `07:00`, `08:00`, `08:01` | `00` |
| `0A:01` | `0A 0A 0A 0A 0A 0A` |
| `0A:02` | `01 01 01 01 01 01` |
| `0A:05` | `04` |

`0A:01` and `0A:02` are per-string vectors (like String Gain/HP); their purpose
has not yet been matched to panel fields.
