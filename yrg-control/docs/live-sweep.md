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

The nine sub-indexes are the nine custom tuning slots (`Custom tuning 1..9`,
numbers -1..-9). The custom tuning bank is shared by all presets: switching
presets does not change `05:20 sub 00..08`, while each preset stores only its
`05:01` selection (`119..127` for custom slots -9..-1). Initially `sub 00`
held a custom tuning and the rest matched standard tuning.

## Custom Tuning limits (`05:20 sub 00`)

The YRG-1000 1.105 manual does not document Custom Tuning limits. The original
`YRG_APP_PCPanel.exe` (tested under Wine on the real guitar) restricts each
string to Standard E ±12 semitones:

| String (low → high) | Standard | Official panel range |
|---|---:|---:|
| E | 40 | 28–52 |
| A | 45 | 33–57 |
| D | 50 | 38–62 |
| G | 55 | 43–67 |
| B | 59 | 47–71 |
| E | 64 | 52–76 |

Boundary values are accepted by the panel; one step outside is rejected.
The restriction is in the panel UI only: direct SysEx writes
`05 20 00 <6 notes> 00 00 F7` accepted `[53,58,63,68,72,77]`,
`[64,69,74,79,83,88]`, `[127]*6` and `[0]*6`, and read back exactly as
written. Flash was not written during these checks.

## Open Tuning vs Custom Tuning (real guitar, RAM only)

Checked on the real YRG-1000 with the Qt panel running; no `00 10`, panic
or other flash commit was sent, and the original values were restored.

Baseline: preset `97`, `05:00 = 1` (Open Tuning enabled), `05:01 = 31`
(`0x1F`), `05:20 sub 00 = [40, 46, 51, 56, 60, 52]` (raw
`28 2E 33 38 3C 34`), `05:20 sub 01 = [40, 45, 50, 55, 59, 64]`.

| Action | Result |
|---|---|
| Write `05:01 = 39`, wait 1 s | `05:01` reads `39`; `05:20 sub 00` unchanged |
| Write `05:01 = 7`, wait 1 s | `05:01` reads `7`; `05:20 sub 00` unchanged |
| Restore `05:01 = 31` | `05:20 sub 00` unchanged |
| Write `05:00 = 0`, then `1` | `05:01` and `05:20` unchanged |
| Write `05:20 sub 00 = [40, 45, 50, 55, 59, 64]` | sub 00 reads back the new notes; `05:01` stays `31` |
| Restore `05:20 sub 00 = [40, 46, 51, 56, 60, 52]` and other fields | final state matches baseline exactly |

Conclusion: at the device protocol level `05:00` (enable alt tuning),
`05:01` (currently selected tuning number) and `05:20 sub 00` (custom tuning
notes) are independent. Toggling Open Tuning or changing `05:01` does **not**
update Custom Tuning, and writing Custom Tuning does **not** update `05:01`.
Any synchronization between them (for example loading a tuning from the
manual list into the six Custom Tuning notes) must be done by the panel or
another client explicitly, not expected from the device.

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
