# yrg-control

A replacement control panel for the You Rock Guitar YRG-1000 Gen 1 on Linux:
MIDI send/receive, parameter profiles, a Tk control panel, and recording and
replay of messages. Standard library Python 3.10+ only, no pip dependencies.

[Russian version](README.ru.md)

## Honest status

- The guitar is accessed via the ALSA sequencer (client
  `iii You Rock Guitar V0.00`, port 28:0), so it works alongside PipeWire and
  a DAW. If the sequencer is unavailable, the tool falls back to the rawmidi
  node `/dev/snd/midiC3D0`; however, that node is usually already taken by
  PipeWire and can only be opened by one process at a time.
- Verified on a connected guitar: the device is found, messages are sent, and
  the universal identity request is sent (no response — the guitar appears
  not to support it).
- **The configuration protocol of the official application was unknown.** The
  USB descriptor dump (`21f3:1001`) contains only AudioControl and
  MIDIStreaming, so the panel sends regular MIDI messages, but their numbers
  and structure are not publicly documented.
- Therefore the package contains no invented "configuration commands": there
  are profiles populated from captured traffic. Currently one profile is
  included — standard GM controllers (`profiles/generic-midi.json`); the
  guitar's reaction to it has not been tested.
- How the protocol was captured: `docs/protocol-recovery.md`.

## Quick start

```sh
./yrg-control list                       # list MIDI nodes
./yrg-control monitor --duration 5       # what arrives from the guitar
./yrg-control cc 1 7 100                 # CC volume on channel 1
./yrg-control sysex "7E 7F 06 01"        # SysEx, F0/F7 are added automatically
./yrg-control probe                      # universal identity request
./yrg-control panel --profile profiles/generic-midi.json
```

The device is selected by a substring of its name; by default `you rock` is
searched for:

```sh
./yrg-control monitor --match "you rock"
./yrg-control monitor --device /dev/snd/midiC3D0
./yrg-control monitor --backend rawmidi
```

## Profiles

A profile is a JSON document with parameters and actions. A parameter of type
`cc` sends a controller; type `sysex` substitutes the value into a template:

```json
{
  "name": "My panel",
  "device": {"match": "you rock"},
  "channel": 1,
  "parameters": [
    {"id": "volume", "label": "Volume", "type": "cc", "cc": 7,
     "min": 0, "max": 127, "default": 100},
    {"id": "table", "label": "Velocity table", "type": "sysex",
     "template": "F0 00 00 00 01 0C 00 {v} F7", "min": 0, "max": 5}
  ],
  "actions": [
    {"label": "All notes off", "messages": ["B0 7B 00"]}
  ]
}
```

Template slots: `{v}` is one 7-bit byte, `{v14}` is two bytes, `{v21}` is
three bytes; exactly one slot per message.

```sh
./yrg-control set --profile profiles/my.json --param volume --value 90
./yrg-control play --profile profiles/my.json --action "All notes off"
./yrg-control replay capture.jsonl --delay 0.1
```

`--dry-run` prints the bytes and sends nothing.

## Recording and replay

`monitor --jsonl file.jsonl` writes the stream as JSONL: timestamp, raw bytes
and the decoded event. `replay` sends the recorded bytes back — this is how
sequences captured from the official application are verified before they
become a profile.

## Layout

```
yrg-control                CLI entry point
yrgctl/midi.py             rawmidi, MIDI encoding and decoding
yrgctl/profile.py          profiles and SysEx templates
yrgctl/cli.py              commands
yrgctl/gui.py              Tk panel
profiles/generic-midi.json standard GM controllers
docs/protocol-recovery.md  how the official panel protocol was captured
tests/                     offline MIDI encoding/decoding tests
```

## Tests

```sh
python3 -m unittest discover -s tests -v
```

The tests do not require the guitar: they cover message encoding, the stream
decoder, template parsing and profile validation.

## Limitations

- Firmware writing and bootloader/update mode are not supported: they are
  risky for the instrument and out of scope.
- The Tk panel only shows what is present in the profile; an empty profile
  gives an empty panel.
- Hot-plug reconnects are not tracked; after losing the device, reopen the
  panel.
