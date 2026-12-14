#!/usr/bin/env bash
# Build a self-contained, updatable AppImage of Nobody Rocks Guitar Zero.
#
# The AppImage embeds AppImageUpdate "update information" pointing at the
# GitHub Releases of this repository. For updates to work, a release tag must
# publish both <name>.AppImage and the matching <name>.AppImage.zsync asset.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd)"
ROOT="$(cd -- "$SCRIPT_DIR/../.." >/dev/null 2>&1 && pwd)"
VERSION="${VERSION:-$(sed -nE 's/^project\([^ ]+ VERSION ([0-9]+(\.[0-9]+)*).*/\1/p' "$ROOT/ui/qt/CMakeLists.txt" | head -n1)}"
BINARY="${BINARY:-$ROOT/ui/qt/build/nobody-rocks-guitar-zero}"
OUT_DIR="${OUT_DIR:-$ROOT/dist}"
WORK_DIR="${WORK_DIR:-$ROOT/ui/qt/build/appimage}"
TOOLS_DIR="${TOOLS_DIR:-${XDG_CACHE_HOME:-$HOME/.cache}/nobody-rocks-guitar-zero/appimage-tools}"
OWNER="${GITHUB_REPO_OWNER:-Omega9}"
REPO="${GITHUB_REPO_NAME:-NRGZ}"
UPDATE_INFO="${APPIMAGE_UPDATE_INFO:-gh-releases-zsync|${OWNER}|${REPO}|latest|Nobody-Rocks-Guitar-Zero-*.AppImage.zsync}"

if [[ -z "$VERSION" ]]; then
    echo "Cannot read VERSION from ui/qt/CMakeLists.txt" >&2
    exit 1
fi
if [[ ! -x "$BINARY" ]]; then
    echo "Binary not found: $BINARY" >&2
    echo "Build it first: cmake -S ui/qt -B ui/qt/build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build ui/qt/build -j 2" >&2
    exit 1
fi
if ! command -v zsyncmake >/dev/null 2>&1; then
    echo "zsyncmake is required to create the .zsync file (install the zsync package)" >&2
    exit 1
fi
if ! command -v curl >/dev/null 2>&1; then
    echo "curl is required to download linuxdeploy and appimagetool" >&2
    exit 1
fi

if [[ -z "${QMAKE:-}" ]]; then
    if command -v qmake6 >/dev/null 2>&1; then
        QMAKE="$(command -v qmake6)"
    elif [[ -x /usr/lib/qt6/bin/qmake ]]; then
        QMAKE=/usr/lib/qt6/bin/qmake
    elif command -v qmake6-bin >/dev/null 2>&1; then
        QMAKE="$(command -v qmake6-bin)"
    elif command -v qmake >/dev/null 2>&1; then
        QMAKE="$(command -v qmake)"
    else
        echo "qmake6/qmake not found; install Qt 6 development tools" >&2
        exit 1
    fi
    export QMAKE
fi
QT_VERSION="$("$QMAKE" -query QT_VERSION 2>/dev/null || true)"
if [[ "$QT_VERSION" != 6.* ]]; then
    echo "QMAKE must point to Qt 6 (got: ${QT_VERSION:-unknown}, $QMAKE)" >&2
    exit 1
fi

mkdir -p "$TOOLS_DIR" "$OUT_DIR" "$WORK_DIR"
fetch() {
    local name="$1"
    local url="$2"
    if [[ ! -x "$TOOLS_DIR/$name" ]]; then
        echo "Downloading $name"
        curl -fL --retry 2 -o "$TOOLS_DIR/$name.part" "$url"
        mv "$TOOLS_DIR/$name.part" "$TOOLS_DIR/$name"
        chmod +x "$TOOLS_DIR/$name"
    fi
}
fetch linuxdeploy-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch appimagetool-x86_64.AppImage \
    "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"

# linuxdeploy is an AppImage; extract-and-run works without FUSE.
# Bundled strip may not understand newest binutils RELR sections; skipping it
# avoids failures on rolling-release distributions.
rm -rf "$WORK_DIR/AppDir"
APPIMAGE_EXTRACT_AND_RUN=1 NO_STRIP=1 "$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
    --appdir "$WORK_DIR/AppDir" \
    --executable "$BINARY" \
    --desktop-file "$ROOT/packaging/nobody-rocks-guitar-zero.desktop" \
    --icon-file "$ROOT/packaging/nobody-rocks-guitar-zero.png" \
    --plugin qt

APPDIR="$(cd -- "$WORK_DIR/AppDir" >/dev/null 2>&1 && pwd)"
OUTPUT_NAME="Nobody-Rocks-Guitar-Zero-${VERSION}-x86_64.AppImage"
rm -f "$OUT_DIR/$OUTPUT_NAME" "$OUT_DIR/$OUTPUT_NAME.zsync"
cd "$OUT_DIR"
ARCH=x86_64 "$TOOLS_DIR/appimagetool-x86_64.AppImage" \
    --no-appstream \
    -u "$UPDATE_INFO" \
    "$APPDIR" \
    "$OUT_DIR/$OUTPUT_NAME"

if [[ ! -f "$OUT_DIR/$OUTPUT_NAME" || ! -f "$OUT_DIR/$OUTPUT_NAME.zsync" ]]; then
    echo "AppImage or zsync file was not created in $OUT_DIR" >&2
    exit 1
fi
echo "Built: $OUT_DIR/$OUTPUT_NAME"
echo "Update information: $UPDATE_INFO"
echo "Zsync: $OUT_DIR/$OUTPUT_NAME.zsync"
