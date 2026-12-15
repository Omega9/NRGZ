# Nobody Rocks Guitar Zero

[Russian version](README.ru.md)

The official application is unstable, and I also wanted a native Linux
application, so I made this. It seems to have worked out. Thanks to GigaChat
Reason for this, because I'm not a coder. Use it at your own risk — please keep
that in mind.

> A working repository for the You Rock Guitar YRG-1000 Gen 1: USB/MIDI
> diagnostics, the recovered configuration protocol, and tools that replace the
> vendor `YRG_App` panel (under Wine). Unlike the original application, it
> removes the note limit and provides more convenient tuning management, GTDB
> link support, and a preset list.

![Nobody Rocks Guitar Zero panel](screenshot.webp)

## Repository layout

| Directory | Contents |
|---|---|
| `yrg-control/` | Main tool: a CLI and library in pure Python (no third-party packages), using ALSA rawmidi and ALSA sequencer |
| `yrg1000-linux/` | USB descriptor diagnostics: parses `lsusb -v`, checks class-compliant MIDI, generates udev rules |
| `ui/` | Qt Widgets panel: reads and writes device parameters; native ALSA sequencer on Linux, WinMM on Windows and CoreMIDI on macOS via bundled RtMidi; layout is editable in Qt Designer (`ui/qt/mainwindow.ui`) |
| `captures/` | Raw usbmon captures and parameter snapshots used to recover the protocol |
| `packaging/` | Arch Linux `PKGBUILD`, updatable AppImage build script, `.desktop` entry, application icon, and packaging/CI notes |

## What works

```bash
cd yrg-control

./yrg-control list                      # rawmidi devices
./yrg-control monitor -m "you rock" -b aseq --duration 10
./yrg-control param get 0x06 0x02       # read a parameter (page, index)
./yrg-control param set 0x02 0x40       # write a parameter (volume)
./yrg-control dump -o dump.json         # dump all known parameters
./yrg-control diff before.json after.json
./yrg-control params                    # parameter map
./yrg-control preset-recall 99
./yrg-control preset-store 99
```

The Qt panel is built separately:

```bash
cmake -S ui/qt -B ui/qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build ui/qt/build -j 2
./ui/qt/build/nobody-rocks-guitar-zero
```

On Linux the panel uses the native ALSA sequencer; Windows (WinMM) and macOS
(CoreMIDI) builds automatically enable the bundled RtMidi backend. The Linux
build can also use RtMidi for testing: `-DNRGZ_USE_RTMIDI=ON`.

GitHub Actions (`.github/workflows/build.yml`) builds and tests the project and
produces a Windows `.zip`, macOS `.dmg`, Linux `.tar.gz`, updatable
`.AppImage` + `.zsync`, and an Arch `.pkg.tar.zst`. Pushing a `v*` tag
publishes these files in a GitHub Release. The AppImage embeds AppImageUpdate
information pointing at the repository releases, so AppImageUpdate /
AppImageUpdater can update it in place. Details are in `packaging/README.md`.

## Protocol (recovered and verified on the device)

Every message starts with `F0 00 01 67`.

| Action | Message |
|---|---|
| read | `F0 00 01 67 10 <page> <index> F7` |
| response | `F0 00 01 67 7B <page> <index> <7 bytes> <chk> F7` |
| write | `F0 00 01 67 00 <param> <value> F7` |
| apply | `F0 00 01 67 00 10 F7` |
| select preset | `F0 00 01 67 00 01 <n> F7` |
| save preset | `00 10` (apply) + panic: All Notes Off (`7B`) and Reset All Controllers (`79`) on all 16 channels |

Response checksum: `sum(bytes after F0 through the byte before chk) & 0x7F`.

Details, the address table and confirmation status are in
`yrg-control/docs/protocol-recovery.md`.

## Transport

The `YRG_App` panel under Wine holds an ALSA sequencer client (`WINE midi driver`)
and writes to the guitar port `28:0`; the bytes then travel over the bulk
endpoints `0x01`/`0x82` of the class-compliant MIDI device. Subscribing to the
panel port passively is not possible (it lacks read capability), so traffic was
captured via usbmon.

The Qt panel uses the native ALSA sequencer on Linux, WinMM on Windows and
CoreMIDI on macOS (bundled RtMidi 6.0.0). `yrg-control` itself remains
Linux-only and uses ALSA rawmidi/sequencer.

## Verification

```bash
cd yrg-control && python3 -m unittest discover -s tests
cd ../yrg1000-linux && make test
```

## Limitations

- `preset-store` writes to the instrument flash and was intentionally not tested.
- Not every parameter address is mapped to a panel field; the way to close gaps
  is `dump` + changing one field in the panel + `diff`.
- Firmware update commands were not captured and are not reproduced.
- Windows and macOS builds are produced by GitHub Actions, but have not yet been
  tested with a real guitar on those systems.
- The macOS `.dmg` is ad-hoc signed and not notarized, so Gatekeeper warns on
  first launch. The updatable AppImage is built on Ubuntu 22.04 and requires
  glibc 2.35 or newer.

## License

MIT — see [LICENSE](LICENSE). The bundled RtMidi library has its own MIT-style
license in `ui/qt/third_party/rtmidi/LICENSE`.
