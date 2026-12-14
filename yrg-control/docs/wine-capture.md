# Capturing official panel traffic

## First, important about "Wine with USB passthrough"

Wine does not work with USB devices directly: a Windows application inside Wine
sees MIDI ports via ALSA. Therefore "USB passthrough" is not needed for the panel under Wine
and usually means one of two things:

- **The panel goes through ALSA on the same machine.** The guitar stays on the host,
  `lsusb` sees it, usbmon on bus 1 captures everything the panel sends. This path is
  described below, and it works.
- **The guitar is passed through to a Windows VM.** Then the host loses the device,
  `lsusb` does not show it, and usbmon on the host will see nothing. Capture would
  have to be done inside the guest (USBPcap + Wireshark), and there is no pcap-to-profile
  converter in the toolkit. It is simpler to run the panel under Wine natively.

Check that you are in the first case: `lsusb` shows `21f3:1001`, and
`aconnect -l` (or `/proc/asound/seq/clients`) shows the `iii You Rock Guitar` client.

## Step 1. Enable usbmon

```sh
sudo modprobe usbmon
mount | grep debug        # debugfs must be mounted at /sys/kernel/debug
```

If debugfs is not mounted:

```sh
sudo mount -t debugfs none /sys/kernel/debug
```

## Step 2. Ensure the device is found

```sh
./tools/usbmon-capture.py --list
```

The list should contain the line `21f3:1001  bus 1 dev 4  iii You Rock Guitar V0.00`.

## Step 3. Start recording

In a separate terminal, leave it running:

```sh
sudo ./tools/usbmon-capture.py --vidpid 21f3:1001 -o capture.jsonl
```

The script prints parsed MIDI messages as they arrive: `->` from the panel
to the guitar, `<-` replies. The file `capture.jsonl` is written immediately, lines are not lost
on Ctrl+C.

Permissions: the file is owned by root.

```sh
sudo chown "$USER": capture.jsonl
```

## Step 4. Work with the panel one parameter at a time

Start the panel (Wine), change **one** parameter at a time and record the order
of actions in a notepad. Example:

```
1. guitar zone volume: 100 -> 80 -> 60
2. transpose: 0 -> +2
3. MIDI channel: 1 -> 5
4. velocity table: 2 -> 3
```

Without this legend the profile will come out as nameless `CC 7`, `CC 10` and SysEx.

Important: on startup the panel usually sends a "read everything" burst. This burst will get
into the start of the recording; it can be skipped with the `--skip` flag if it gets in the way.

## Step 5. Stop and assemble a profile

Ctrl+C in the recording terminal, then:

```sh
./tools/capture-to-profile.py capture.jsonl \
    --name "YRG panel" \
    --out profiles/yrg-panel.json
```

The utility:

- takes only the "host → device" direction;
- ignores notes (they are not settings);
- collects found CCs into parameters with a range and last value;
- puts SysEx, program change and service CCs (120/121/123–127) into actions;
- prints statistics: how many records, how many CC and SysEx were found.

## Step 6. Verify and rename

1. Open the profile, match `cc007_ch1` with the real control from the notepad,
   fix `label` and `min`/`max` if the real range is already 0–127.
2. Check sending:

```sh
./yrg-control set --profile profiles/yrg-panel.json --param cc007_ch1 --value 80 --dry-run
./yrg-control set --profile profiles/yrg-panel.json --param cc007_ch1 --value 80
```

3. Compare the guitar behaviour with what the panel did. If the parameter does not
   work — perhaps the panel sends not a single CC but a pair of CCs (MSB/LSB) or
   SysEx; look at the recording around that spot in `capture.jsonl`.

## If the panel does not start under Wine

Then Windows in a VM with USB passthrough remains — but capture would have to be done
inside the guest (USBPcap/Wireshark), and the resulting pcap would need to be
converted into a MIDI stream separately. This path is not implemented in the toolkit: it is simpler
to get the panel working under Wine, at least in the "panel sees the MIDI port" mode.

## What not to do

- Do not intercept and repeat firmware update commands: an error in
  the sequence can brick the instrument.
- Do not send unfamiliar SysEx "just in case": some commands change
  settings that you will then have to restore manually.
