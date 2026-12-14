# Packaging and distribution

## Arch Linux

`packaging/arch/PKGBUILD` builds and installs the Qt panel as the
`nobody-rocks-guitar-zero` package (binary, `.desktop` entry and 256×256 icon).

Build and install from this checkout:

```bash
cd packaging/arch
makepkg -si
```

The PKGBUILD works in two modes:

- **In-tree checkout** — when run from `packaging/arch/` inside the repository,
  it builds the current working tree directly (no network source needed).
- **AUR / release mode** — when the PKGBUILD is used outside the checkout, it
  downloads the `v${pkgver}` tag archive from `_ghrepo` on GitHub.

The PKGBUILD uses `_ghrepo="Omega9/NRGZ"`. If the GitHub repository is renamed,
update `_ghrepo` before publishing. The package is licensed under MIT (see
`LICENSE`), and the PKGBUILD installs it to `/usr/share/licenses/nobody-rocks-guitar-zero/`.

`pkgver` automatically follows `project(... VERSION ...)` in
`ui/qt/CMakeLists.txt` when building in-tree, and `build()` fails if a remote
source archive's CMake version differs from `pkgver`.

## AppImage (updatable)

`packaging/appimage/build-appimage.sh` creates a self-contained AppImage with
its Qt runtime bundled, plus the `.zsync` file required for updates. Build the
Qt panel first, make sure Qt 6 `qmake6` (or `QMAKE` pointing to a Qt 6 qmake)
and `zsyncmake` are available, then run:

```bash
./packaging/appimage/build-appimage.sh
```

The output is written to `dist/`:

- `Nobody-Rocks-Guitar-Zero-<version>-x86_64.AppImage`
- `Nobody-Rocks-Guitar-Zero-<version>-x86_64.AppImage.zsync`

The script downloads the continuous `linuxdeploy`, `linuxdeploy-plugin-qt` and
`appimagetool` builds into
`${XDG_CACHE_HOME:-$HOME/.cache}/nobody-rocks-guitar-zero/appimage-tools`
(override with `TOOLS_DIR`; also supports `OUT_DIR`, `WORK_DIR` and `BINARY`).
It sets `APPIMAGE_EXTRACT_AND_RUN=1` only for linuxdeploy (no FUSE needed) and
`NO_STRIP=1` to avoid bundled-strip failures on rolling-release systems.

### Update information

The AppImage embeds AppImageUpdate update information:

```
gh-releases-zsync|<owner>|<repo>|latest|Nobody-Rocks-Guitar-Zero-*.AppImage.zsync
```

By default this is `Omega9` / `NRGZ`; override with `GITHUB_REPO_OWNER`,
`GITHUB_REPO_NAME` or `APPIMAGE_UPDATE_INFO`. Check the embedded value with:

```bash
./dist/Nobody-Rocks-Guitar-Zero-0.1.0-x86_64.AppImage --appimage-updateinformation
```

For updates to work, publish **both** the AppImage and the matching
`.AppImage.zsync` as assets of a GitHub Release. AppImageUpdate /
AppImageUpdater reads the embedded update information and downloads the delta
from the `latest` GitHub Release. The workflow automatically publishes both
files when a tag starting with `v` (for example `v0.1.0`) is pushed.

The AppImage is built on Ubuntu 22.04 in CI, so it requires glibc 2.35 or newer
(Ubuntu 22.04+, Debian 12+, Arch, Fedora 36+). The `linuxdeploy` /
`appimagetool` downloads are continuous builds from GitHub, so network access
is needed for the first build; subsequent builds use the cache.

## GitHub Actions

`.github/workflows/build.yml` builds and tests everything without a device
attached:

| Job | Runner | Output |
|---|---|---|
| `linux` | `ubuntu-22.04` | tests, `linux-x86_64.tar.gz`, updatable AppImage + `.zsync` (verified with `--appimage-updateinformation`), uploaded as artifact `linux` |
| `windows` | `windows-latest` | Qt 6.8.3 (`win64_msvc2022_64`) via `aqtinstall`, MSVC (`msvc-dev-cmd`) + Ninja/CMake, `windeployqt`, portable `.zip`, artifact `windows` |
| `macos` | `macos-latest` | Qt 6.12.1 (`clang_64`) via `aqtinstall`, CMake, `macdeployqt`, ad-hoc codesign, `.dmg` (arch suffix from `uname -m`), artifact `macos` |
| `arch` | `archlinux:latest` container | `makepkg` package `.pkg.tar.zst`, artifact `arch` |
| `release` | `ubuntu-22.04`, on `v*` tags | downloads all artifacts and publishes a GitHub Release with them |

Qt versions are pinned in the workflow: **6.8.3** on Windows (aqtinstall
supports its repository layout) and **6.12.1** on macOS (Qt 6.8 links the
removed `AGL` framework on macOS 26); Linux uses the distribution Qt 6
packages. Bump the versions together with the matching `aqt install-qt` /
`CMAKE_PREFIX_PATH` / `windeployqt` / `macdeployqt` lines when updating.

### MIDI backends

`ui/qt/src/device.cpp` uses the ALSA sequencer on Linux and the bundled RtMidi
6.0.0 (`ui/qt/third_party/rtmidi/`, MIT-style license) on Windows (WinMM) and
macOS (CoreMIDI). `-DNRGZ_USE_RTMIDI=ON` builds the RtMidi backend on Linux too
for testing; Linux archives still use the native ALSA transport by default.
The Windows and macOS jobs compile and package the app, but real-hardware MIDI
testing on those systems has not been done yet.

### macOS signing and notarization

The macOS job produces an ad-hoc signed, not notarized `.dmg`. On first launch
Gatekeeper will warn about an unidentified developer; users can open it with
right-click → **Open** or remove the quarantine attribute. Publishing without
warnings requires an Apple Developer ID certificate, `codesign` with
`--options runtime` and a hardened runtime plus `xcrun notarytool submit` /
stapling, with the certificate and Apple credentials stored as GitHub secrets.
