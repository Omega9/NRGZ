# Project Status

Date: 2026-12-12. Everything that has been built is in this repository and committed.

## What already exists

- **YRG-1000 configuration protocol** (`yrg-control/docs/protocol-recovery.md`):
  SysEx `F0 00 01 67`, read `10 page index`, write `page index value`,
  response `7B ... + checksum`, preset recall and store.
- **Tool** `yrg-control`: `list`, `monitor`, `param get/set`, `dump`,
  `diff`, `watch`, `params`, `writes`, `preset-recall`, `preset-store`,
  `tap`, `panel`. Tests 64/64.
- **Diagnostics** `yrg1000-linux`: parsing `lsusb -v`, checking class-compliant
  MIDI, generating udev rules. Tests 5/5.
- **Parameter map** (`yrg-control/docs/mapping-sweep.md`,
  `yrg-control/yrgctl/config.py`), confirmed by panel values:
  `00:01` preset, `01:02` Volume Guitar, `02:02` Volume Synth, `04:01` Track,
  `04:02` Volume Track, `06:02` Velocity, `09:00` Pd, `09:01` PS,
  `01:03` Transpose, `01:04/02:04/03:04` velocity tables,
  `0A:00` ES, `0A:03` HP, `0A:06` Hd, `0A:0A` String Gain, `05:20` Custom Tuning.
- **Captures**: `captures/archive/raw-bus1.bin`, `raw-vol.bin`, `sweep2.bin`, snapshots
  `dump9.json`, `scan.json`.

## What remains

1. **Flag pass**: all seven confirmed — od (`0A:09`), HE (`0A:08`),
   CF (`0A:07`), LH (`00:12`), RS (`05:02`), Tap Mode (`06:00`),
   Open Tuning (`05:00`); see `yrg-control/docs/panel-live.md`.
2. **Unidentified addresses**: after session 5 the Preset block was resolved —
   `01:00`/`01:01` = Guitar (flag/value), `02:00`/`02:01` = Synth,
   `05:01` = Open Tuning number (0–64 from the manual; shown in the dropdown),
   `08:00`/`08:01` = You Rock
   (display = raw + 1); `03:05` — MIDI Channel, `07:00` — Slide mode.
   `0A:01`/`0A:02` — **vector fields (6 values per string) without UI output**:
   only written via sub-indices, scalar writes corrupt them.
   `0A:05` and `00:03` — do not accept writes (read-only/service).
3. **Preset storage**: Save Preset = writing changed fields + `00 10`
   (RAM only). Flash is committed by **panic** — All Notes Off (`7B`) +
   Reset All Controllers (`79`) on 16 channels; the original panel sends it on
   QUIT, and the Qt panel now sends it on Save Preset after `00 10`.
   Verified: `06:02 = 61` (97) survived power-off after panic
   (`yrg-control/docs/sweep5.md`). Frame `02 02` does not exist.
4. **Ranges and value encoding**: Transpose = raw − 64, accepts
   `00`…`7F`; Track #: raw `00`…`4A` (panel `1`…`75`), wraps;
   Slide Range `01`…`0C`, Whammy `02`…`0C`; the "Whammy ≤ Slide" constraint
   exists only in the UI, the device does not enforce it; Velocity and Patch
   accept `00`…`7F`.
   Panel "My You Rock Guitar": **Firmware 1.309, Library 8, Serial
   YRG_00005812** (matches the handshake). The 1.105 manual lists 35 tracks,
   so `1…75` is an extension of firmware 1.309, not a panel error.
5. **GUI editor instead of the panel** — the main goal; implemented as a
   Qt Widgets panel in `ui/qt/` (built with CMake, `.ui` form editable in Qt
   Designer). Linux uses the native ALSA sequencer; Windows (WinMM) and macOS
   (CoreMIDI) use bundled RtMidi, and `.github/workflows/build.yml` builds
   Windows `.zip`, macOS `.dmg`, updatable Linux AppImage + `.zsync`, Linux
   `.tar.gz` and an Arch package. The old FigCraft/GrapesJS/pywebview UI files
   were removed. The panel includes **Extended Custom Tuning** (opt-in out-of-range
   notes with warning) and **Tuning Library** (`tunings.ini`: `midi_notes`,
   `notes`, optional `open_tuning`, conflict prompt and Normalize; the same file
   is read by the NRGZ-JSFX bridge with `--tuning NAME`).
6. **Binary usbmon** (`1u`): implemented but not verified on a live kernel,
   the working path is text `1t`.
7. **Preset backup**: capture all 99 to a file and learn to upload them
   back (after verifying `preset-store`).
