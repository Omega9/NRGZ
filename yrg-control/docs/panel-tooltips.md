# Panel interface tooltips

Source — strings from `YRG_APP_PCPanel.exe` itself: tooltips are stored there as plain
ASCII text, no decompilation needed. Extracted with `strings -t d`; the text matches
what is visible on hover (checked against a Whammy Bar screenshot).

## Top bar

| Element | Tooltip |
|---|---|
| Get Preset | Retrieve the selected preset from the guitar. |
| Refresh | Get the current settings from the guitar. |
| Show MIDI Config | Display the current MIDI in/out ports |
| Current Preset | Currently loaded preset |
| Volume (Global Settings) | Global volume |

## Preset

| Element | Tooltip |
|---|---|
| Volume Guitar / Synth / Track | Guitar Volume (0 - 11) / Synth Volume (0 - 11) / Backing-track Volume (0 - 11) |
| Track # | Currenly select backing track |
| Velocity | Midi velocity for notes sent in Tap Mode |
| Guitar / Synth / You Rock | Guitar on/off / Synth on/off / You Rock Mode enabled/disabled |
| Open Tuning | Custom/alt tuning enabled/disabled |
| Tap Mode | Tap Mode enabled/disabled |
| Patch | Sets the MIDI patch for the current preset |
| MIDI Channel | Midi channel.  (17-20 are multi-channel, mono modes) |
| Transpose | Transpose |
| od / Open string damping | When enabled, the sensitivity of open strings is decreased to help prevent false triggers |

## Bend

| Element | Tooltip |
|---|---|
| Slide | Slide mode enabled/disabled |
| Slide Range | Slide range in semitones (half-steps) |
| Whammy Bar Range | Whammy Bar range in semitones (half-steps).  Can not be greater than Slide Range. |

## Velocity Tables

| Element | Tooltip |
|---|---|
| Guitar / Synth / MIDI | Currently selected Guitar / Synth / MIDI Velocity Curve |

## Modulation

| Element | Tooltip |
|---|---|
| Pd (Depth) | Modulation Depth (0 - 127) |
| PS (Speed) | Modulation Speed (0 - 127) |

## Performance Parameters

| Element | Tooltip |
|---|---|
| HP (Hammer pre Delay) | Sets a short pre-delay time before recognizing hammers ons |
| ES (Trigger Sensitivity) | Sets the level at which vibration on a string triggers a note |
| Hd (Decay) | Controls how quickly hammer-ons decay. |
| HE (Hammer Enable) | Enable/disable hammer-ons |
| CF (Crosstalk Filter) | Enable/disable Crosstalk Filter. Reduces input from strings adjacent to the last plucked string. |
| LH (Left Handed Mode) | Enable/disable Left Handed mode |
| RS (Auto Silence Open Strings) | Automatically silence open strings. |

## String Gain / Custom Tuning

| Element | Tooltip |
|---|---|
| String Gain | Controls the gain of each string. |
| Gain of strings 1–6 | Input gain of the 1st … 6th string |
| Custom Tuning | Current custom tuning |
| Strings 1–6 | MIDI note value of the 1st … 6th string |

## Bottom buttons

| Element | Tooltip |
|---|---|
| Save Preset | Save the selected preset to the guitar |
| Reset All Presets | Return all presets to factory settings. |
| Reset (Performance Parameters) | Return performance parameters to factory settings |
| BACK TO STUDIO | no tooltip (only images `QuitBut*.png`) |
| QUIT | no tooltip |

## Notes on control behaviour

- **Whammy Bar Range**: confirmed by writing — with Slide Range `02`
  the up arrow is blocked; after raising Slide Range to `03`, Whammy
  rose to `03` (`07 02 03`). The "no more than Slide Range" constraint
  applies to the up arrow.
- **od / Open string damping**: you need to click the circle `(56,394)`; clicking
  the `od` label produces no frames. Writing `0A:09` is confirmed (`01`/`00`).
  Without the `chkOpenStringDamping` check, od itself is inactive in the UI.
- **Track #**: per the tooltip — backing track selection (`Currenly select backing
  track`); the field writes `04:01`, raw range `00`…`4A` (panel `1`…`75`),
  the counter wraps: after `4A` comes `00`.

## Related strings from the binary

- `spinBox_Track 1 - %d`, `spinBox_CurrentPreset 1 - %d`,
  `spinBox_TrackVolume 0 - %d` — ranges for the corresponding fields.
- `chkOpenStringDamping`, `spinBox_TapVelocity`, `spinBox_GuitarTranspose_2` —
  widget names used to match the tooltips.
