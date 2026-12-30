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

# Set EAR to a built `mootstone-ear` to put it beside MootStone. It writes down what you say to Fae, on macOS only.
EAR="${EAR:-}"
if [[ -n "$EAR" && ! -x "$EAR" ]]; then
    echo "error: $EAR is not a program" >&2
    exit 1
fi

OS="$(uname -s)"
if [[ "$OS" != "Darwin" ]]; then
    mkdir -p "$ROOT/dist"
    ARCH="$(uname -m)"
    PKG="$ROOT/dist/${APP_BIN}-${VERSION}-linux-${ARCH}.tar.gz"
    install -m 644 "$ROOT/LICENSE" "$ROOT/NOTICE" "$ROOT/build/"
    WITH=("$APP_BIN" LICENSE NOTICE)
    if [[ -n "$FAE" ]]; then
        install -m 755 "$FAE" "$ROOT/build/fae"
        WITH+=(fae)
    fi
    if [[ -n "$LEND" ]]; then
        install -m 755 "$LEND" "$ROOT/build/x0x-lend"
        WITH+=(x0x-lend)
    fi
    if [[ -n "$MIND" ]]; then
        install -m 755 "$MIND" "$ROOT/build/llama-server"
        WITH+=(llama-server)
    fi
    tar -czf "$PKG" -C "$ROOT/build" "${WITH[@]}"
    echo "packaged: $PKG"
    exit 0
fi

APP_DIR="$ROOT/dist/${APP_NAME}.app"
rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

cp "$ROOT/build/$APP_BIN" "$APP_DIR/Contents/MacOS/$APP_BIN"
chmod +x "$APP_DIR/Contents/MacOS/$APP_BIN"
if [[ -n "$FAE" ]]; then
    install -m 755 "$FAE" "$APP_DIR/Contents/MacOS/fae"
    codesign --force --sign - --timestamp=none "$APP_DIR/Contents/MacOS/fae"
fi
if [[ -n "$LEND" ]]; then
    install -m 755 "$LEND" "$APP_DIR/Contents/MacOS/x0x-lend"
    codesign --force --sign - --timestamp=none "$APP_DIR/Contents/MacOS/x0x-lend"
fi
if [[ -n "$MIND" ]]; then
    install -m 755 "$MIND" "$APP_DIR/Contents/MacOS/llama-server"
    codesign --force --sign - --timestamp=none "$APP_DIR/Contents/MacOS/llama-server"
fi
if [[ -n "$EAR" ]]; then
    install -m 755 "$EAR" "$APP_DIR/Contents/MacOS/mootstone-ear"
    codesign --force --sign - --timestamp=none "$APP_DIR/Contents/MacOS/mootstone-ear"
fi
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
