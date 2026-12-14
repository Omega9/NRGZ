# Checking Reset on a virtual device

The instrument is disconnected, so the panel and REST are checked on the emulator.

## What is ready

- `yrg-control emulate` (`yrgctl/emulator.py`) — a virtual YRG-1000:
  ALSA sequencer client named `iii You Rock Guitar V0.00`, port 0
  `You Rock Guitar` (R/W/DUPLEX/SUBS). State: working copy `ram`,
  99 presets `flash`, current preset; `--preset-file` loads a dump
  (`captures/preset1-backup.json`).
- Protocol: read `10 page index` → reply `7B page index <7 bytes> <chk>`,
  write/apply/select/save → ack `7E 00 66 F7`, panic (`CC 7B/79`)
  commits the working copy to flash (with a 1 s pause so it does not write 32 times).
- Checked via `yrg-control` itself: `param get 0x06 0x02` → `64`,
  `param get 0x00 0x01` → `01`. Tests 61/61.

## Handshake found (captures/archive/start.bin)

Capturing panel startup with the real device gave exact replies:

| Panel request | Device reply |
|---|---|
| `14 01` | `F0 00 01 67 7B 14 77 F7` |
| `16 11 00` | `F0 00 01 67 7C 00 "YRG_00005812" 00 00 00 00 45 F7` |
| `1A` | `F0 00 01 67 7C 02 00 00 00 08 00 00 00 00 6E F7` |
| `16 10 07` | `F0 00 01 67 7C 03 06 16 02 19 32 4B 42 63 03 06 00…49 F7` |

After `14 01` the panel immediately sends `16 11 00`, `10 00 03`, `1A`, `16 10 07`
and 43 reads — i.e. it does not wait for data on `14 01`, but accepts only
exactly this frame `7B 14 77`. Command `16` is a service one, `7C` is a reply with ASCII
(serial number) and versions.

The emulator was extended with these replies; after that the panel under Wine comes up
in state `[Connected]` (verified: the window title became Connected).

## What did not work before: panel under Wine

The panel starts, Wine sees the virtual port as `MidiOut[0]`/`MidiIn[0]`
`You Rock Guitar`, opens it (`midi_in_open Input port :0 connected 128:0`),
subscription YRG → WINE is there.

But the panel stays `[Disconnected]` and closes after ~3 seconds, showing a
dialog:

> Error connecting to Guitar (Midi driver failed). Please restart the application.

The emulator log shows the only connection attempt:

```
<- F0 00 01 67 14 01 F7
-> F0 00 01 67 7B 14 01 00 00 00 00 00 00 00 78 F7
<- B0..BF 7B 00 / B0..BF 79 00   (panic, panel closes)
```

That is, the panel asks an unknown command **`14 01`**, and our reply does not
satisfy it. Tried: `7B 14 01` + zeros, `7B 14 01` + version `01 03 09`,
`7E 00 66 F7` (ack), echo of the request — in all cases `[Disconnected]`.
The panel does not read parameters at all, so command `14 01` is a handshake
before connecting.

## Reset checked on the emulator (panel Connected)

The emulator now handles both commands: `16 18` resets the working copy
to the default preset (compiled from panel values in the Disconnected state),
`18` resets all 99 presets and returns the current one to 1. Reply to both —
`7E 00 66 F7`. Checked by clicking buttons on the panel connected to
the emulator with preset 1 from `captures/preset1-backup.json`:

| Before Reset (panel) | After Reset (panel) |
|---|---|
| Guitar 9, Synth 4, Track 11 | Guitar 1, Synth 4, Track 11 |
| Track # 1, Velocity 100 | Track # 1, Velocity 100 |
| Patch 1, MIDI Channel 1 | Patch 1, MIDI Channel 1 |
| HP 5, ES 5, Hd 6 | HP 5, ES 5, Hd 6 |
| String Gain 10 10 10 10 9 8 | unchanged |
| Range 12, Whammy 2 | unchanged |

So the panel shows exactly what the emulator returned after reset —
the values really change, they are not stale re-reads.

Two observations worth clarifying separately:

- after reset Transpose is shown as **−4** at raw `0x3C`, i.e. the panel
  computes `raw − 64`, not `raw − 60`; this is marked in the map as needing
  re-verification;
- Custom Tuning remained the same (`28 33 38 43 47 52`) because the emulator
  does not provide `05:20` by sub-indexes — they need to be added to the default.

## Reset checked on the emulator (panel Connected)

Button clicks are delivered via `xdotool` to the panel's Xwayland window
(`xdotool mousemove --window <id> <x> <y> click 1`), `ydotool` does not get through.

| Button | What the panel sends | What it does |
|---|---|---|
| **Reset** | `F0 00 01 67 16 18 F7`, reply `7E 00 66 F7`, then 43 reads | reset current preset on the device, panel re-reads the fields |
| **Reset All Presets** | `F0 00 01 67 18 F7` | reset all presets, without reads and without a reply |

No field writes, `00 10` or panic are sent: the reset is performed by the
guitar itself in the working copy. So for the reset to persist in
flash, Save Preset + panic (or panel QUIT) is still needed afterwards.
After Reset the panel re-read 43 addresses — on the real device it will
show the already reset values.

## What is needed to continue

One short capture of panel startup with the real instrument (10–15 s):
enable usbmon, start the panel, wait for connection, stop.
The dump will contain request `14 01` and the **device reply** — the emulator is
extended from it, after which the panel should go to Connected, and Reset can
be pressed (click via `ydotool`, button coordinates from a window screenshot).

Without this reply, further guessing is pointless: the panel closes after
the very first exchange.
