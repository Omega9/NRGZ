# Work Plan

State as of 2026-12-12: protocol recovered and verified, parameter map complete
(all panel fields have addresses), the `yrg-control` tool works.

## Stage 0. After reboot

- Values in memory will reset, stored presets will remain as they were.
- Take a baseline dump: `./yrg-control dump -o baseline.json`.
- Verify that all map addresses respond and values match preset 99.
- Panel under Wine: "Show MIDI Config" → header `[Connected]`.
- The device will get a new number (`dev 004/005/006`), this is normal: lookup
  is by VID:PID `21f3:1001`, write captures straight to `captures/`.

## Stage 1. Configuration library

- `yrgctl/config.py`: address map, types `value`, `flag`, `flag_inverted`,
  `raw`; display offsets (Track/Patch/velocity tables/ES: `+1`,
  Transpose: `−60`).
- Add raw ↔ display conversions and min/max bounds per field.
- Tests for conversions and for read/write frames.

## Stage 2. GUI editor (main goal)

- Tk, no external packages; blocks as in the panel: Preset, Volume, Bend,
  Velocity Tables, Modulation, Hammer, Global Settings, Performance,
  String Gain, Custom Tuning, MIDI, od/Transpose.
- Read on start, write on field change (`page/index/value`),
  Refresh button, connection and error indicator.
- `Save Preset` — as a separate button with confirmation, off by default.
- Flags with `flag_inverted` (RS) are shown with inversion in mind.

*(Note: the current UI is the Qt Widgets panel in `ui/qt/`.)*

## Stage 3. Presets

- Capture the current preset to JSON (all map fields).
- Verify `preset-store` on one experimental preset: first back-up, then
  write, then restore back.
- Produce a bulk dump of 99 presets to a file.

## Stage 4. Protocol leftovers

- 13 unidentified addresses: `00:03`, `01:00`, `01:01`, `02:00`, `02:01`,
  `03:05`, `05:01`, `07:00`, `08:00`, `08:01`, `0A:01`, `0A:02`, `0A:05`.
  Some of them are service fields (counters/versions), verify by behavior.
- Refine value ranges and step for each field.
- Binary usbmon `1u`: implemented, not tested on a live kernel.

## Stage 5. Packaging

- README with quick start, udev rules, check on a clean system.
- Run tests `yrg-control` (48) and `yrg1000-linux` (5).

## Editor readiness criterion

Reads all map fields, changes any numeric field and flag, changes are visible in
the panel after "Get Preset", `Save Preset` is not touched without explicit confirmation.
