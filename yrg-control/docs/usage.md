# What to do with the instrument: working instructions

Scope: presets and settings of the YRG-1000 via SysEx — with the `yrg-control` command
or the `YRG_APP_PCPanel.exe` panel under Wine. Resets (**Reset**,
**Reset All Presets**) are not included: we do them virtually, we do not
press them on hardware.

All commands are run from `yrg-control`.

## How much to trust what

| What | Status |
|---|---|
| Reading any address from the map (`param get`, `dump`) | confirmed on the device |
| Writing a field + `00 10` changes the working copy | confirmed (sweep5) |
| Save Preset in the panel = write changed fields + `00 10` | confirmed (sweep4, sweep5) |
| Frame `02 02 <n>` (save to flash) | **not confirmed** by any capture |
| Whether a change survives power off | only after panic: `00 10` does not write to flash, panic does |
| Meaning of the Reset and Reset All Presets buttons | **not tested** |

Edits live in the working copy and are lost on power off until the
**panic** is sent — All Notes Off (`7B`) + Reset All Controllers (`79`)
on all 16 channels. Upon panic the device commits the working copy to the current
preset. The panel sends the panic on QUIT, so after closing the panel
edits are saved.

Save order: change values (`param set` or Save Preset) →
send the panic:

```bash
for ch in $(seq 1 16); do
  ./yrg-control cc $ch 123 0
  ./yrg-control cc $ch 121 0
done
```

## Daily minimum (read-only, safe)

```bash
./yrg-control list                  # find the device
./yrg-control param get 0x00 0x01   # current preset
./yrg-control dump -o ../captures/dump-$(date +%F-%H%M).json
./yrg-control params                # address map
./yrg-control diff a.json b.json    # compare two dumps
./yrg-control watch --interval 0.5 --duration 30
```

`watch` shows what changes on the device live; `monitor` — incoming
MIDI messages; `writes <file>` — parsing a usbmon panel dump. None of these write
to the instrument.

## How to change a parameter

Rule: first a snapshot, then the change, then verification.

```bash
./yrg-control dump -o ../captures/before.json
./yrg-control param set 0x06 0x02 0x61      # example: Velocity 100 -> 97
./yrg-control param get 0x06 0x02           # check that 61 arrived
./yrg-control dump -o ../captures/after.json
./yrg-control diff ../captures/before.json ../captures/after.json
```

`param set` sends the write and `00 10`, the device replies `7E 00 66 F7`.
`diff` must show exactly one changed address. If something else changed —
restore values from `before.json` with the same `param set`.

Addresses needed most often:

| Field | Address | Encoding |
|---|---|---|
| Preset | `00:01` | number as is |
| Volume Guitar | `01:02` | as on the panel |
| Volume Synth | `02:02` | as on the panel |
| Track # | `04:01` | `raw + 1` |
| Volume Track | `04:02` | as on the panel |
| Velocity | `06:02` | as on the panel |
| Transpose | `01:03` | `raw − 64` |
| MIDI Channel | `03:05` | `raw = channel − 1` |
| Pd / PS | `09:00` / `09:01` | as on the panel |

## Working with the panel under Wine

- **Get Preset** and **Refresh** — read only (43 and 44 reads). Use
  freely; Refresh is more complete: it also re-reads `00:12`.
- **Save Preset** — sends changed fields and `00 10`. This edits the working
  copy (RAM): without panic it does not reach flash (verified, sweep5/sweep6).
- **QUIT** — the panel sends the panic (All Notes Off + Reset All Controllers on 16
  channels), and the device commits the working copy to flash. That is, saving
  a preset = Save Preset plus exiting the panel.
- **Reset** and **Reset All Presets** — do not press. The values of these buttons are not
  verified, and rollback after them relies on an unconfirmed flash write.
- Before any action press Refresh, otherwise the panel may send a delta
  from a stale state.
- Reading via `yrg-control` works with the panel open too, but the panel does not
  learn about it — after CLI edits press Refresh.

## What not to do

1. **Reset / Reset All Presets** — until virtual verification.
2. **`preset-store`** and any manual `02 02 <n>` — the command is unconfirmed.
3. **`preset-recall`** and preset selection if the working copy has unsaved
   changes: the preset will reload from flash, edits will be lost.
4. Do not touch power during parameter writes.

## If something goes wrong

1. Do not turn off the guitar.
2. Take a dump: `./yrg-control dump -o ../captures/rescue-$(date +%H%M).json`.
3. Compare with the last known snapshot: `./yrg-control diff …`.
4. Restore changed addresses with `param set`, starting with those that
   differ from the backup.
5. If the device does not respond — restart the panel or reconnect USB;
   this does not affect flash.

## Where to store things

Snapshots and captures — in `captures/`, name with a date:
`dump-2026-12-14-1530.json`. Preset 1 baseline —
`captures/preset1-backup.json`.

## What is next on the plan

- Clarify whether one CC is enough for a flash write (only `7B` or
  only `79`, one channel), and whether switching preset commits by itself.
- Virtual verification of Reset and Reset All Presets on the device emulator.
- A GUI editor that replaces the panel under Wine and has no buttons
  touching flash without confirmation.
