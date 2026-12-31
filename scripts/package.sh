#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/apps/mootstone/bundle/app.env"

"$ROOT/scripts/build.sh"

# Set FAE to a built `fae` to put her beside MootStone, which looks there first.
FAE="${FAE:-}"
if [[ -n "$FAE" ]] && ! LC_ALL=C grep -aqF -- "--confirm-notes" "$FAE"; then
    echo "error: $FAE is not a Fae that MootStone can talk with" >&2
    exit 1
fi

# Set LEND to a built `x0x-lend` to put it beside MootStone. Without it nothing is said of models.
LEND="${LEND:-}"
if [[ -n "$LEND" && ! -x "$LEND" ]]; then
    echo "error: $LEND is not a program" >&2
    exit 1
fi

# Set MIND to a built `llama-server` to put it beside MootStone. It runs Fae's language model, once there is one.
MIND="${MIND:-}"
if [[ -n "$MIND" && ! -x "$MIND" ]]; then
    echo "error: $MIND is not a program" >&2
    exit 1
fi

# Set EAR to a built `mootstone-ear` to put it beside MootStone. It writes down what you say to Fae.
EAR="${EAR:-}"
if [[ -n "$EAR" && ! -x "$EAR" ]]; then
    echo "error: $EAR is not a program" >&2
    exit 1
fi

# Puts the programs that go with this app into a folder.
helpers() { # FOLDER EXE
    local pair name file
    for pair in "fae=$FAE" "x0x-lend=$LEND" "llama-server=$MIND" "mootstone-ear=$EAR"; do
        name="${pair%%=*}" file="${pair#*=}"
        [[ -n "$file" ]] || continue
        install -m 755 "$file" "$1/$name$2"
        if [[ "$(uname -s)" == Darwin ]]; then codesign --force --sign - --timestamp=none "$1/$name"; fi
    done
}

# On Windows and Linux it is one folder: the program, and in `parts-VERSION` all that goes with that version, so that
# a new version can be laid beside the old one. See packages/upkeep/folder.blood.
DIR="$ROOT/dist/$APP_NAME"
PARTS="$DIR/parts-$VERSION"
folder() { # EXE
    rm -rf "$DIR"
    mkdir -p "$PARTS"
    install -m 755 "$ROOT/build/$APP_BIN$1" "$DIR/$APP_BIN$1"
    install -m 644 "$ROOT/LICENSE" "$ROOT/NOTICE" "$PARTS/"
    helpers "$PARTS" "$1"
}

case "$(uname -s)-$(uname -m)" in
    Linux-x86_64 | Linux-aarch64)
        TARGET=linux-x64; if [[ "$(uname -m)" == aarch64 ]]; then TARGET=linux-arm64; fi
        PKG="$ROOT/dist/$APP_NAME-$VERSION-$TARGET.tar.gz"
        folder ""
        # The one library that no Linux has. Each version finds its own.
        install -m 644 "${WGPU:-/usr/local/lib/libwgpu_native.so}" "$PARTS/libwgpu_native.so"
        patchelf --set-rpath "\$ORIGIN/parts-$VERSION" "$DIR/$APP_BIN"
        # Plain ustar is what the app itself can unpack.
        tar --format=ustar --owner=0 --group=0 --numeric-owner -C "$ROOT/dist" -czf "$PKG" "$APP_NAME"
        echo "packaged: $PKG"
        exit 0 ;;
    MINGW*-x86_64 | MSYS*-x86_64)
        # What starts it is made for macOS and Linux only.
        [[ -z "$MIND" ]] || { echo "error: MootStone does not run a llama-server on Windows yet" >&2; exit 1; }
        PKG="$ROOT/dist/$APP_NAME-$VERSION-windows-x64.zip"
        folder .exe
        rm -f "$PKG"
        (cd "$ROOT/dist" && 7z a -tzip -bso0 "$PKG" "$APP_NAME")
        echo "packaged: $PKG"
        exit 0 ;;
    Darwin-*) ;;
    *) echo "error: not for $(uname -sm)" >&2; exit 1 ;;
esac

APP_DIR="$ROOT/dist/${APP_NAME}.app"
rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

cp "$ROOT/build/$APP_BIN" "$APP_DIR/Contents/MacOS/$APP_BIN"
chmod +x "$APP_DIR/Contents/MacOS/$APP_BIN"
helpers "$APP_DIR/Contents/MacOS" ""
# Made from bundle/icon.svg, which is the mark of mootstone.com on a plate.
cp "$ROOT/apps/mootstone/bundle/icon.icns" "$APP_DIR/Contents/Resources/icon.icns"
cp "$ROOT/LICENSE" "$ROOT/NOTICE" "$APP_DIR/Contents/Resources/"

cat > "$APP_DIR/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key>
    <string>${APP_BIN}</string>
    <key>CFBundleIdentifier</key>
    <string>${BUNDLE_ID}</string>
    <key>CFBundleName</key>
    <string>${APP_NAME}</string>
    <key>CFBundleDisplayName</key>
    <string>${APP_NAME}</string>
    <key>CFBundleIconFile</key>
    <string>icon</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>${VERSION%%-*}</string>
    <key>CFBundleVersion</key>
    <string>${VERSION%%-*}</string>
    <key>MootStoneVersion</key>
    <string>${VERSION}</string>
    <key>LSMinimumSystemVersion</key>
    <string>${MIN_MACOS}</string>
    <key>NSHighResolutionCapable</key>
    <true/>
    <key>NSMicrophoneUsageDescription</key>
    <string>${APP_NAME} uses the microphone only in a call, and while you hold Command and Option to talk to Fae.</string>
    <key>NSCameraUsageDescription</key>
    <string>${APP_NAME} uses the camera only in a call, after you turn it on there.</string>
</dict>
</plist>
PLIST

codesign --force --sign - --timestamp=none "$APP_DIR"
codesign --verify --strict --verbose=2 "$APP_DIR"
echo "packaged: $APP_DIR"
