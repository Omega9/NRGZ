# How to capture the official application protocol

## What is already known

- The YRG-1000 has no vendor USB interface: the dump contains only AudioControl
  (`1/1/0`) and MIDIStreaming (`1/3/0`), both on `snd-usb-audio`.
- Therefore the official control panel talks to the guitar using ordinary MIDI
  messages (SysEx or CC) over the same port that appears as
  `iii You Rock Guitar V0.00 MIDI`.
- Parameter numbers, SysEx structure and checksum are not publicly
  documented. They must not be invented: the panel in `yrg-control` sends only those
  messages that are in the profile, and the profile is assembled from captures.

## Method A: USB capture (primary)

Works regardless of how the application selects the port internally.

```sh
sudo modprobe usbmon
lsusb -t                                  # find the guitar address, e.g. 1.4
sudo tshark -i usbmon1 -Y 'usb.device_address == 4' \
     -T fields -e frame.time_relative -e usb.capdata -e usb.endpoint_address
```

Limit the filter by direction: data from host to device are panel commands,
the reverse direction are replies and notes.

Steps:

1. Start `tshark` and begin recording to a file.
2. Start the official panel (Windows, Wine, or a VM with USB passthrough).
3. Change **one** parameter at a time: zone volume, transpose, velocity
   table, MIDI channel number.
4. Stop recording, save.

The panel may send not one message but a burst: first a state query,
then the setting. That is normal — the profile can store a sequence.

## Method B: ALSA virtual port

If the application runs under Wine and sees ALSA ports:

```sh
sudo modprobe snd-virmidi
aconnect -l                       # find the Virtual Raw MIDI client
aseqdump -p <virtual>:1           # print everything written to the port
aconnect <virtual>:1 <yrg>:0      # forward it on to the guitar
```

Select the virtual port in the application's MIDI output list, `aseqdump`
shows the messages, `aconnect` delivers them to the guitar.

## How to turn a capture into a profile

1. Parse the recording into individual messages — `yrg-control monitor --jsonl`
   writes ready JSONL if traffic is captured via ALSA.
2. For each parameter determine whether it is CC (`B0 cc vv`) or SysEx
   (`F0 ... F7`).
3. Record the parameter in the profile:

```json
{"id": "synth_volume", "label": "Synth volume", "type": "cc",
 "channel": 1, "cc": 7, "min": 0, "max": 127, "default": 100}
```

or for SysEx, where the value is substituted into a template:

```json
{"id": "velocity_table", "label": "Velocity table", "type": "sysex",
 "channel": 1, "template": "F0 00 00 00 01 0C 00 {v} F7",
 "min": 0, "max": 5, "default": 0}
```

Slots: `{v}` — one 7-bit byte, `{v14}` — two, `{v21}` — three. Exactly one
slot per template.

4. Verify: `./yrg-control set --profile profiles/yours.json --param synth_volume --value 90`
   with the guitar connected and make sure the right parameter changes.

## Limitations

- The panel may fail to start under Wine (depends on .NET/drivers) — then
  Windows in a VM with USB passthrough or a separate PC with a
  hardware MIDI monitor remains.
- Firmware updates are not part of this toolkit: intercepting and repeating
  bootloader commands must not be done, it risks bricking the instrument.
- Check captured messages one by one: an unknown SysEx may change
  settings that you will have to restore manually.

## YRG configuration protocol (captured with usbmon, verified on the device)

Transport: the `YRG_App` panel under Wine holds an ALSA sequencer (client `WINE midi
driver`) subscribed to the guitar port `28:0`. Bytes are ordinary MIDI SysEx,
reaching the bulk endpoints `0x01` (out) and `0x82` (in).

Header of all messages: `F0 00 01 67`. The command is the next byte.

### Reading a parameter

```
F0 00 01 67 10 <page> <index> F7
```

Reply (8 data bytes, then a checksum):

```
F0 00 01 67 7B <page> <index> <b0 b1 b2 b3 b4 b5 b6 b7> <chk> F7
```

Checksum: `chk = sum(bytes after F0 up to chk) & 0x7F`. Verified on
all 48 replies from the dump and on the live device.

Reading confirmed: `yrg-control param get 0x00 0x01` returned
`01 63 00 00 00 00 00 00` — the same as given to the panel (0x63 = 99, preset number).

### Other panel commands

```
F0 00 01 67 00 01 <preset> F7   preset selection (in dump 0x63 = 99)
F0 00 01 67 00 10 F7            apply a change (arrives after a write and Save)
F0 00 01 67 7E 00 66 F7         device acknowledgment reply
F0 00 01 67 02 02 <preset> F7   preset save — DOES NOT EXIST:
                                not seen in any panel capture
```

### Observed parameters (page:index)

```
00:01  preset number (0x63 = 99)
01:00..01:04, 02:00..02:04, 03:01..03:05, 04:01..04:02   mode/sound blocks
05:00..05:02, 05:20[0..8]   strings: gain and custom tuning
                            (05:20 = 40 45 50 55 59 64 — tuning semitones)
06:00..06:02   volume/speed
07:00..07:02   volume/transpose
08:00..08:01, 09:00..09:01   other
0A:00..0A:0A   tables (incl. 06 06 06 06 06 06 and 09 09 09 09 09 09)
```

Values are read with `yrg-control dump`, and they are also saved to JSON.

### Writing a parameter (confirmed by panel capture)

```
F0 00 01 67 <page> <index> <value…> F7   write a value
F0 00 01 67 00 10 F7                     apply/confirm the change
```

Write addressing matches reading: `page`/`index` are the same. Earlier
it seemed that writing is addressed by one byte — that was the pair `page=00,
index=<param>` of global settings.

Verified: `00 02 41` made the guitar emit `B0 07 41` (CC7 = 65) and
acknowledgment `7E 00 66 F7`; writing `00 02 40` returned CC7 = 64. That is,
`param 0x02` is volume, and the device echoes it as a normal CC.

Saving and selecting a preset:

```
F0 00 01 67 00 01 <n> F7   select preset (confirmed)
F0 00 01 67 <page> <index> <value…> F7 + F0 00 01 67 00 10 F7   Save Preset (confirmed)
F0 00 01 67 02 02 <n> F7   save to flash — no such command
B<n> 7B 00 … B<n> 79 00    panic on 16 channels = commit working copy to flash
```

The **Save Preset** button sends only changed fields and `00 10`; frame
`02 02 <n>` has never been seen (see `sweep4.md`, `sweep5.md`).

What saves to flash is not Save but the **panic**: `B<n> 7B 00` (All Notes Off) and
`B<n> 79 00` (Reset All Controllers) on all 16 channels. Upon it the device
commits the working copy to the current preset (verified: value 97 survived
power off and remained after power on). The panel sends this panic on
QUIT — that is why after closing the panel edits are saved.

Final preset save order: edit fields + `00 10`, then panic.
`preset-store` is implemented from an unconfirmed command and should not be used.

### Values

The reply contains 7 data bytes (not 8): e.g. `00:01 -> 63 00 00 00 00 00 00`,
where `0x63` = 99 is the current preset number. Replies `7E 00 66 F7` are
acknowledgments without data.

## Parameter map (page:index)

A scan of all addresses `page 0..0A × index 0..12` yielded 39 responding parameters.
Status: **value** — matched the number on the panel; **hypothesis** — matches
in meaning but not unambiguously confirmed; **?** — the address responds, purpose
unknown.

| address | name | value | status |
|---|---|---|---|
| 00:01 | preset_number | 0x63 = 99 | value |
| 01:02 | volume_guitar | 11 | value |
| 02:02 | volume_synth | 5 → 6 | value, confirmed by panel diff |
| 04:01 | track_number | 0x4A = 74 (panel: 75) | value |
| 04:02 | volume_track | 11 | value |
| 06:02 | velocity | 0x64 = 100 | value |
| 09:00 | modulation_depth | 0x40 = 64 | value |
| 09:01 | modulation_speed | 0x20 = 32 | value |
| 0A:0A | string_gain | 09×6 | value |
| 05:20[n] | custom_tuning | 28 2D 32 37 3B 40 = 40,45,50,55,59,64 (standard tuning E2..E4) | hypothesis |
| 07:01 | bend_slide_range | 2 | hypothesis |
| 07:02 | bend_whammy_range | 2 | hypothesis |
| 03:01 | patch_number | 0x62 = 98 | hypothesis |
| 0A:00 | hammer_decay | 6 | hypothesis |
| 00:03, 00:12, 01:00, 01:01, 01:03, 01:04, 02:00, 02:01, 02:04, 03:04, 03:05, 05:00, 05:01, 05:02, 06:00, 07:00, 08:00, 08:01, 0A:01, 0A:02, 0A:03, 0A:05, 0A:06, 0A:07, 0A:08, 0A:09 | — | ? |

No addresses were found for: Global Settings volume (64), HP, HE, ES, CF, LH, RS,
velocity tables (2/3/3), od and transpose. Most likely they are among the
unknown addresses above or encoded as flags inside known blocks.

### How to pin down the unknown addresses

The `yrg-control diff` command compares two dumps:

```
./yrg-control dump -o before.json
# change exactly one field in the panel and click Get Preset
./yrg-control dump -o after.json
./yrg-control diff before.json after.json
```

One edit — one line with the address. This way all unknown fields are closed
in one pass without guessing.

### Write space (00 <param> <value> F7)

| param | meaning | confirmation |
|---|---|---|
| 01 | preset selection | in panel dump: `00 01 63` before reading |
| 02 | volume (Global Settings) | writing `00 02 41` → guitar emitted `B0 07 41` |
| 10 | apply | ack after each edit |

These addresses are not readable by `10 page index` commands: `00:02` responds `00`,
so volume is obtained only by writing and the CC7 echo.

### Live view

```
./yrg-control watch            # prints address changes as fields are edited
```

Change fields in the panel one at a time — `watch` will show which address changed.
That way the remaining unnamed addresses get labelled in one pass.

### Noise in the read stream

When the panel is polling the instrument at the same time, some replies arrive
truncated (one byte instead of seven). `watch` now discards replies of another
length and prints a value only after two matching polls in a row, so
real edits remain in the output.

Confirmed this way: `0A:0A` — String Gain per string (editing one
string 9 → 10 showed as `09 09 09 09 0A 09`); `07:02` changed 02 → 01
when editing Bend.
