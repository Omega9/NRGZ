# Facts Status

Three confidence levels, without mixing:

- **[spec]** confirmed by the public USB MIDI Class specification / public
  Linux kernel code.
- **[dump]** confirmed by a dump from a specific device. Empty for now: the
  author has no device.
- **[assumption]** hypothesis requiring verification.

| Question | Status | How it is closed |
|---|---|---|
| USB MIDI Class is handled by `snd-usb-audio` without a separate driver | [spec] `sound/usb/midi.c`, class 1 / subclass 3 | — |
| YRG-1000 Gen 1 exposes a class-compliant MIDI interface | [assumption] | `sudo ./tools/yrg-probe`, verdict `CLASS-COMPLIANT MIDI` |
| VID/PID Gen 1 | publicly unknown, not invented | `ID xxxx:yyyy` line in `lsusb` |
| Is there a second, vendor-specific interface | unknown | `Interface Descriptor` with `bInterfaceClass 255` in the dump |
| Is a quirk needed (non-standard endpoints, packet size) | unknown | verdict `MIDIStreaming WITHOUT BULK ENDPOINTS` |
| The device is USB-powered and works without an external PSU | [assumption] per the manufacturer's description | playing with batteries removed |
| Stable midi node name across reconnections | not verified | udev rule + `ls -l /dev/YRG-1000-midi` |
| Vendor SysEx mode-switching commands | unknown | traffic dump `amidi --dump` while switching modes |
| Firmware is updated by a separate utility and is not touched by this kit | [assumption] | not checked, the kit does not write to the device |

## What to do in order

1. `sudo ./tools/yrg-probe` — get the dump and verdict.
2. Verdict 0 → generate a udev rule, verify the node name, connect
   `yrg-connect`. Work is done, no driver needed.
3. Verdict 2 → the dump has a vendor interface: capture `usbmon` traffic when
   switching modes, only then discuss the userspace layer.
4. Verdict 4 → a quirk stub for `sound/usb/quirks.c`; without a real
   device it is neither built nor shipped.
5. Verdict 3 → check the device mode and cable, repeat the dump.

## Kit limitations

- The code has not been tested on YRG-1000 Gen 1 or on any real device at all.
- `yrg-inspect` is tested only on synthetic fixtures in `tests/fixtures`.
- The kit writes nothing to the device and does not modify firmware.
