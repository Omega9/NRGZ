# yrg1000-linux

An open toolkit for the You Rock Guitar YRG-1000 Gen 1 on Linux: USB
diagnostics, stable device names, an ALSA connection helper and a udev rule
template. Licensed under MIT; all code is original.

[Russian version](README.ru.md)

## Honest status

The author of this toolkit does not have the physical device, so **nothing has
been tested on a real YRG-1000**. What is known from public sources and the
USB MIDI specification:

- the guitar is advertised as a MIDI controller with a USB output and works
  with a DAW on macOS without installing a separate driver;
- USB MIDI Class (Audio Class 1, subclass 3) is handled by the stock kernel
  module `snd-usb-audio` (`sound/usb/midi.c`); a separate driver for a
  class-compliant device is not needed in principle.

The exact Gen 1 VID/PID, interface set and presence of a vendor interface are
not publicly confirmed. This repository contains **no** invented VID/PIDs,
port names or SysEx commands: everything is taken from a dump of your device.

## Quick start

```sh
make                 # builds build/yrg-inspect
./tools/yrg-probe    # collects dumps and prints a verdict
```

`yrg-probe` creates `dumps/<date-time>/` and stores `lsusb`, `lsusb -v`,
`/proc/asound`, `aconnect`, `amidi` and `dmesg` there, then runs
`yrg-inspect`. Full descriptors can only be read as root:

```sh
sudo ./tools/yrg-probe
```

Send the whole dump directory — it resolves all remaining unknowns.

## How to read the verdict

| Verdict | Code | What to do |
|---|---|---|
| `CLASS-COMPLIANT MIDI` | 0 | No driver is needed. The device already works through `snd-usb-audio`; only the udev rule and `aconnect` remain |
| `VENDOR-SPECIFIC INTERFACE PRESENT` | 2 | MIDI works, but a vendor interface exists. Only in this case is a userspace layer on libusb justified |
| `MIDIStreaming WITHOUT BULK ENDPOINTS` | 4 | A candidate for a `snd-usb-audio` quirk, not for a separate driver |
| `NO MIDI INTERFACE FOUND` | 3 | The device is not in MIDI mode, the cable is missing, or the dump was taken without privileges |

## Stable device name

```sh
./tools/yrg-make-udev <VID> <PID> YRG-1000
sudo install -m644 build/99-YRG-1000.rules /etc/udev/rules.d/
sudo udevadm control --reload && sudo udevadm trigger
```

After that `/dev/YRG-1000-midi` appears, and access to the node is granted to
the logged-in user via `TAG+="uaccess"` (systemd-logind ACL), without adding
the user to the `audio` group.

## Connecting to a synthesizer or DAW

```sh
./tools/yrg-connect --list          # list available ports
./tools/yrg-connect --to 128:0      # connect to the first port of client 128
./tools/yrg-connect -d --to 128:0   # disconnect
```

By default, the first writable client other than `Midi Through` is selected.

## Layout

```
src/yrg-inspect.c          parse a text descriptor dump and produce a verdict
tools/yrg-probe            collect diagnostics into one directory
tools/yrg-connect          find a port by name and run aconnect
tools/yrg-make-udev        substitute VID/PID into the rule template
udev/*.rules.in            rule template
tests/fixtures/            synthetic dumps (not from a real device)
tests/run.sh               offline inspector tests
```

`yrg-inspect` works without hardware: it reads `lsusb -v` output, or `-` for
stdin. The report format is covered by tests on synthetic fixtures.

## What is intentionally missing, and why

- **A kernel patch and DKMS module.** A quirk only makes sense once a class
  deviation is confirmed, and loading a module cannot be tested without the
  device; untested kernel-level code is worse than none.
- **A userspace libusb daemon.** It is only justified if the dump shows a
  vendor interface. Until then there is nothing to write: the protocol is
  unknown.
- **A ready-made `.deb`.** Building is trivial (`make`), while the package
  name and dependencies are distribution-specific.

## Legal notes

The code is written from scratch and relies on the public USB MIDI Class
specification and public Linux kernel sources. Proprietary drivers, firmware
and vendor utilities are not used or decompiled. The device firmware is not
modified: the toolkit only reads descriptors and works with the MIDI stream.
