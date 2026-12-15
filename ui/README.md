# Nobody Rocks Guitar Zero — Qt Widgets Panel

[Russian version](README.ru.md)

The `Nobody Rocks Guitar Zero` panel interface is written in **C++ Qt
Widgets** and talks to the guitar through a platform MIDI transport: the native
ALSA sequencer on Linux, and the bundled RtMidi 6.0.0 backend on Windows
(WinMM) and macOS (CoreMIDI).

## Directories

| Directory | Contents |
|---|---|
| `qt/` | Qt Widgets application: `src/`, `resources/`, `mainwindow.ui`, `CMakeLists.txt`, build in `qt/build/` |
| `qt/third_party/rtmidi/` | Vendored RtMidi 6.0.0 (`RtMidi.cpp`, `RtMidi.h`, `LICENSE`, `README.md`) for Windows/macOS and optional Linux builds |

## Build and run

On Linux, Qt 6 (Widgets), CMake, Ninja and libasound (ALSA) are required:

```bash
cmake -S ui/qt -B ui/qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

On Windows and macOS the bundled RtMidi backend is enabled automatically:
CMake compiles `third_party/rtmidi/RtMidi.cpp` with WinMM (`__WINDOWS_MM__`,
links `winmm`) on Windows or CoreMIDI (`__MACOSX_CORE__`, CoreMIDI /
CoreFoundation / CoreAudio / CoreServices) on macOS; only Qt 6 Widgets is
required in addition. On Linux, `-DNRGZ_USE_RTMIDI=ON` builds the RtMidi ALSA
backend instead of the native ALSA transport (useful for testing the
cross-platform path).

The application version is defined in one place — `project(nobody-rocks-guitar-zero VERSION
0.4.1 ...)` in `ui/qt/CMakeLists.txt` — and is shown in the window title as
`Nobody Rocks Guitar Zero v0.4.1`. Bump that single line when releasing a new
version.

On Linux the binary links dynamically against system Qt6 Widgets/Gui/Core and
libasound and is about 0.5 MB. To select a specific ALSA port (for example an
emulator when a real guitar is also connected), pass `--port CLIENT:PORT`:

```bash
./ui/qt/build/nobody-rocks-guitar-zero --port 129:0
```

On Windows/macOS (RtMidi), `--port` accepts a numeric port index or a
case-insensitive substring of the port name. Without `--port`, the first input
and output ports whose name contains `you rock` are used on every backend
(normally the real guitar). The **Show MIDI Config** dialog shows the active
backend, selected ports and connection.

## Headless tuning dump (`--dump-tuning`)

For scripts and the NRGZ-JSFX bridge the panel can read the current tuning
without opening a window or requiring a display (it uses `QCoreApplication` in
this mode):

```bash
./ui/qt/build/nobody-rocks-guitar-zero --dump-tuning [--port PORT]
```

It reads Open Tuning (`05:00`), Transpose (`01:03`, raw − 64) and Custom Tuning
(`05:20`, sub-index `0`, notes in bytes `data[3..8]`), then prints exactly one
UTF-8 JSON line to stdout and exits:

```json
{"ok":true,"base":[38,43,48,53,57,62],"custom":[40,45,50,55,59,64],"open_tuning":true,"transpose":-2}
```

- `base` — six effective low-E .. high-E notes: custom notes when
  `open_tuning` is true, otherwise Standard E `[40,45,50,55,59,64]`, plus
  transpose and clamped to `0..127`;
- `custom` — raw notes from `05:20`; falls back to Standard E if the reply is
  missing or shorter than 9 values (for example the NRGZ emulator returns a
  truncated `05:20` reply);
- `open_tuning` — boolean; `transpose` — integer (−64..+63).

Exit codes: `0` success, `2` device/port not found, `3` parameter read failed;
on errors stdout is `{"ok":false,"error":"..."}`. `--port` works as in the GUI
mode (`CLIENT:PORT` for ALSA, port index or name substring for RtMidi); without
it the usual `you rock` auto-detection is used.

## Bridge / script modes (`--print-config`, `--set`, `--once`, `--watch`)

The actions and command-line keys of `bridge/nrgz_bridge.py` from NRGZ-JSFX are
built into the panel, so on Windows and macOS neither Python nor the separate
console bridge is required. These modes use `QCoreApplication`, print to
stdout and exit without opening a window:

```bash
./ui/qt/build/nobody-rocks-guitar-zero --print-config
./ui/qt/build/nobody-rocks-guitar-zero --set "40 45 50 55 59 64"
./ui/qt/build/nobody-rocks-guitar-zero --once [--port PORT]
./ui/qt/build/nobody-rocks-guitar-zero --watch [--port PORT] [--interval SECONDS]
```

- `--print-config` — show resolved config file, state file, pointer file,
  device match, port and interval;
- `--set NOTES` — write six notes (low E .. high E, `0..127`) to the state file
  without touching the device;
- `--once` — read the current tuning from the guitar once, write the effective
  base notes to the state file and the pointer file, print the base line;
- `--watch` — poll the guitar and update the state file whenever the base
  changes (`Ctrl+C` stops it cleanly);
- `--state FILE`, `--config FILE`, `--match TEXT`, `--interval SECONDS`,
  `--quiet` — same meaning as in the Python bridge; `--port PORT` /
  `--nrgz-port PORT` select a MIDI port (`CLIENT:PORT` on ALSA, index or name
  substring for RtMidi); on ALSA any non-`CLIENT:PORT` value is treated as a
  port/client name substring;
- `--provider auto|qt` is accepted for compatibility (the built-in reader is
  always the `qt` provider; `yrgctl` and `mido` exist only in the Python
  bridge); `--nrgz DIR` and `--nrgz-binary FILE` are accepted and ignored.

Path resolution matches the Python bridge: config defaults to
`$NRGZ_CONFIG` / `$NRGZ_CONFIG_DIR` / platform config dir + `/omega9/nrgz/config`
(keys `state_file`, `reaper_data_dir`, `interval`, `device_match`,
`nrgz_port`); state file is `--state` → `$NRGZ_STATE` → config `state_file` →
temp dir (`$XDG_RUNTIME_DIR/nrgz-base.txt` on Linux when set, otherwise the
system temp dir); the pointer `nrgz-state-path.txt` is written into the REAPER
`Data` directory (`$REAPER_RESOURCE_PATH`, config `reaper_data_dir`, or the
platform REAPER resource dir). State format is unchanged: six note numbers and
a newline; both files are written atomically.

## Editing the interface with the mouse — Qt Designer

The entire panel layout lives in **`ui/qt/mainwindow.ui`**. `MainWindow` no
longer builds widgets by hand: the form is compiled with `uic` (CMake
`AUTOUIC`).

Open the form in Qt Designer:

```bash
designer6 ui/qt/mainwindow.ui
```

(or `designer ui/qt/mainwindow.ui`).

What you can do with the mouse:

- select and drag buttons, labels, spin boxes, check boxes and containers
  between layouts and containers;
- change sizes and spacing in the property editor (layout margins/spacing,
  `minimumSize`/`maximumSize` of spin boxes);
- edit texts, tooltips (`toolTip`) and styles in the property editor;
- reorder items in the Object Inspector.

After saving in Designer (`Ctrl+S`), rebuild the application:

```bash
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

Form notes:

- spin boxes use the promoted class **`SpinBox`** from
  `ui/qt/src/widgets.h` (a `QSpinBox` wrapper with wrap support for Current
  Preset, Track # and MIDI Channel). Designer shows it as a normal `QSpinBox`;
- do not rename `objectName` of wired controls without updating
  `ui/qt/src/mainwindow.cpp`: the logic locates them by name (`presetSpin`,
  `trackSpin`, `channelSpin`, `velocitySpin`, `slideRangeSpin`, `whammySpin`,
  `gainSpin0..5`, `tuningSpin0..5`, buttons, etc.);
- label colour roles are set with the dynamic property `role` (`title`,
  `subtitle`, `cardTitle`, `caption`, `subhead`, `status`, `footerNote`), and
  cards use `card=true`; styles and tooltips are stored in the `.ui` file;
- column widths of `col1Widget`, `col2Widget`, `col3Widget` are set via
  `minimumSize`/`maximumSize`; change them in Designer if needed.

## Panel capabilities

- Reads state from the device at startup and on **Refresh**: preset, volumes,
  Track # / Patch / MIDI Channel, Velocity, Velocity Tables, Bend
  (Slide/Sr/Whammy), Pd/PS, HP/ES/Hd, String Gain, Custom Tuning, flags,
  Transpose, Global Volume.
- Writes scalar fields and flags immediately on change:
  `F0 00 01 67 page index value F7`; special formats are Pd/PS
  (`page index 01 value`), String Gain (`0A 0A sub value`) and Custom Tuning
  (`05 20 00 <6 notes> 00 00`).
- **Get Preset** selects a preset on the device; **Show MIDI Config** shows
  the active MIDI backend and ports; **Save Preset** applies the current edits
  (`00 10`) and commits the working copy to the current preset's flash memory
  by sending All Notes Off (`7B`) + Reset All Controllers (`79`) on all 16
  channels after confirmation; **Quit** closes the window after confirmation
  without committing unsaved edits.
- **Channel (mono)** wraps over 1–20 and updates the string list using the
  MIDI MONO layouts for channels 17–20.
- **Whammy Bar** is limited by **Slide Range** (as in the original panel);
  when Slide Range is lowered, Whammy is clamped and written back.
- **Custom Tuning**: notes are shown as letter names derived from their MIDI
  values; the last spin box shifts all six notes by a delta and sends the new
  vector. The real guitar returns the full `05:20` response; the emulator
  returns a truncated response, so values there remain at their defaults.
  The official panel limits each string to Standard E ±12 semitones
  (E 28–52, A 33–57, D 38–62, G 43–67, B 47–71, E 52–76), while the device
  itself accepts 0–127 via SysEx. Notes outside the official range are
  highlighted amber and a warning is shown. Without the **Extended Custom
  Tuning** checkbox enabled, out-of-range edits and shifts are rejected;
  enabling it allows editing and sending values up to 0–127.
- **Tuning Library** (under Custom Tuning): named tunings from `tunings.ini`
  (path: `$NRGZ_TUNINGS` → `$NRGZ_CONFIG_DIR/tunings.ini` → platform config
  dir `omega9/nrgz/tunings.ini`). Format: `[Name]` sections, `midi_notes = 0..127`
  (six values), `notes = note names` (`C4 = 60`, sharps/flats and MIDI
  numbers accepted), optional `open_tuning = 0..64`. If only one line is
  present, the other is completed in memory; missing/invalid lines are
  written only by **Save current…** or **Normalize**. If both lines are valid
  but differ, **Reload** and **Normalize** ask `Use notes` / `Use midi_notes`
  / `Skip`; `Skip` leaves the conflict in the file. Comments, unknown keys
  and section order are preserved. **Apply** sends the six notes (`05 20`)
  and enables **Open Tuning**: if the section has `open_tuning` (0..64), that
  built-in tuning number is selected; if `open_tuning` is omitted, one of the
  nine custom slots -1…-9 (`Custom tuning 1…9`) is used. The device keeps the
  nine custom-tuning slots (`05:20 sub 00..08`) globally, shared by all 99
  presets, so the panel reuses a slot with identical notes or picks a
  free/default slot instead of always overwriting slot -1. If all nine slots
  are occupied, the currently selected custom slot (or slot -1) is
  overwritten. Manual Custom Tuning edits keep the currently selected custom
  slot, or allocate a free slot, and enable Open Tuning so the change is
  audible. An
  extended tuning automatically enables **Extended Custom Tuning**. See
  `ui/tunings.example.ini`. The NRGZ-JSFX bridge reads the same file
  (`--tuning NAME`).
- **GTDB links** (`Paste GTDB link` field and **Read link** button under
  Tuning Library): paste a link such as `https://gtdb.org/dadgad` (also
  `https://www.gtdb.org/...` or `/guitar-tuner/<code>`) and press Enter or
  **Read link**. The link code is parsed locally without contacting the
  site: letters `a`–`g` are the notes from the low string to the high
  string, and `s` after a letter means sharp (`#`), e.g. `egsbfsbds` =
  E G# B F# B D#. When the link has more than six strings, a dialog lets
  you choose which six strings to use on the YRG-1000 (the last six are
  preselected; any six in ascending low-to-high order are accepted). Links
  with fewer than six strings are rejected. URL codes do not contain
  octaves, so the panel picks octaves around the standard guitar registers
  (E2 A2 D3 G3 B3 E4); adjust the Custom Tuning fields manually if needed.
  A `?variation=` query parameter is ignored (noted in the status line).
  The loaded tuning is sent to the device, and **Save current…** suggests
  the name `GTDB <code>`.
- **Preset list** (full-height left sidebar): shows all 99 presets. Unread
  rows are gray; clicking a row sets **Current Preset** and reads that preset
  from the guitar (same as **Get Preset**). A read row shows its tuning and
  notes (for a custom tuning, the matching `tunings.ini` name if the notes
  match, otherwise `Custom tuning N`) plus `Patch` and `Ch`; the tooltip has
  all available parameters. **Get All Presets…** warns that this is a
  long operation, reads all 99 presets one by one, updates the list rows and
  saves them automatically to `presets.json` in the settings directory
  (`~/.config/omega9/nrgz/presets.json` on Linux,
  `%APPDATA%\omega9\nrgz\presets.json` on Windows,
  `~/Library/Application Support/omega9/nrgz/presets.json` on macOS;
  `$NRGZ_CONFIG_DIR` overrides the directory). There is no file dialog. On the
  next launch the panel loads this cache and shows the saved preset rows until
  **Get All Presets…** is run again. Nothing is written to the guitar, and the
  previously selected preset is restored at the end.
- **String Gain** is written per sub-index, one string at a time.
- **ES (Trigger Sensitivity)** is displayed as `raw + 1` (as in the original
  panel); **Track # / Patch / MIDI Channel / Velocity Tables** are also `+1`,
  and **Transpose** is `raw − 64`.
- Preset block: Guitar (`01:00`/`01:01`), Synth (`02:00`/`02:01`), You Rock
  (`08:00`/`08:01`) and Open Tuning (`05:00`/`05:01`) flags/values are read
  and written; **Global Volume** (`00:02`) is wired as well. Under the Open
  Tuning number there is a drop-down list of built-in tunings from the YRG-1000
  manual (0–64, including #39 Robert Fripp / New Standard Tuning) and custom
  slots -1…-9 (`Custom tuning 1…9`); choosing an item sets the `05:01` number
  and changing the number selects the matching item. Negative values
  (`-1`…`-9`, raw SysEx 119…127) denote custom tunings; values outside the list
  are shown as “(not in manual)”.
- **Reset** resets the currently loaded preset (1 of 99) to factory defaults
  via `F0 00 01 67 16 18 F7`; **Reset All Presets** resets all 99 presets via
  `F0 00 01 67 18 F7`. Both ask for confirmation and were verified on the
  emulator; use them on real hardware at your own risk.
- **Save State** and **Load State** write and read a
  JSON snapshot of only the currently loaded preset (the parameters shown in
  the panel). They are not a full device backup and never include the other
  98 presets; this is stated in the button labels, the footer note and the
  dialogs. Loading refuses files saved from a different preset and requires
  confirmation. The file records a format marker and
  `"scope": "single-preset"`; after loading, use **Save Preset** to save the
  preset.
- Tooltips are taken from the original panel
  (`yrg-control/docs/panel-tooltips.md`).

## Verification

- Build: `nobody-rocks-guitar-zero` builds without warnings (about 0.5 MB on
  Linux). The Linux RtMidi variant (`-DNRGZ_USE_RTMIDI=ON`) also builds and
  connects to the emulator, showing `[RtMidi ALSA]` in the status line.
- Reading: the app connects to a real YRG-1000 (kernel client
  `iii You Rock Guitar V0.00`) and to the emulator (`--port 129:0`) and shows
  live values.
- Writing: via Xvfb + `xdotool`, clicking the Velocity up arrow sent
  `F0 00 01 67 06 02 65 F7` (100 → 101) and then `... 06 02 64 F7`
  (back to 100); the emulator replied with an ACK.
- The **Show MIDI Config**, **Save Preset** and **Quit** dialogs open and
  close; confirmations do not write anything unless the OK button is pressed.
- Reset frames and the Save/Load State flow were verified on the emulator:
  Reset sent `16 18`, Reset All sent `18`, a state JSON saved the current
  preset only, loading a file for another preset was refused, and loading the
  matching file wrote the saved parameters back.
- Tuning Library was verified on the emulator under Xvfb: notes-only and
  midi_notes-only sections load; **Apply** sent `05 20 ...` and `05 01 27`
  for `open_tuning = 39`; an extended tuning checked **Extended Custom
  Tuning**; **Save current…** filled missing lines; conflict resolution with
  `Use notes` and **Normalize** synchronized `[Conflict]` to
  `40 45 50 55 59 63` while preserving comments and `description`.

## Limitations

- Linux uses the native ALSA sequencer; Windows/macOS use RtMidi (WinMM /
  CoreMIDI). The Windows and macOS builds are produced by GitHub Actions, but
  real-hardware testing on those platforms has not been performed yet.
- macOS builds are ad-hoc signed and not notarized; Gatekeeper shows the
  unidentified-developer warning until signing and notarization are added.
- The updatable AppImage is built on Ubuntu 22.04 and requires glibc 2.35+.
- RtMidi is distributed under its own MIT-style license in
  `qt/third_party/rtmidi/LICENSE`; the project itself is MIT (`LICENSE`).
