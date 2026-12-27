#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/apps/mootstone/bundle/app.env"

"$ROOT/scripts/build.sh"

OS="$(uname -s)"
if [[ "$OS" != "Darwin" ]]; then
    mkdir -p "$ROOT/dist"
    ARCH="$(uname -m)"
    PKG="$ROOT/dist/${APP_BIN}-${VERSION}-linux-${ARCH}.tar.gz"
    tar -czf "$PKG" -C "$ROOT/build" "$APP_BIN"
    echo "packaged: $PKG"
    exit 0
fi

APP_DIR="$ROOT/dist/${APP_NAME}.app"
rm -rf "$APP_DIR"
mkdir -p "$APP_DIR/Contents/MacOS" "$APP_DIR/Contents/Resources"

cp "$ROOT/build/$APP_BIN" "$APP_DIR/Contents/MacOS/$APP_BIN"
chmod +x "$APP_DIR/Contents/MacOS/$APP_BIN"
# Made from bundle/icon.svg, which is the mark of mootstone.com on a plate.
cp "$ROOT/apps/mootstone/bundle/icon.icns" "$APP_DIR/Contents/Resources/icon.icns"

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
    <string>${VERSION}</string>
    <key>CFBundleVersion</key>
    <string>${VERSION}</string>
    <key>LSMinimumSystemVersion</key>
    <string>${MIN_MACOS}</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
PLIST

codesign --force --sign - --timestamp=none "$APP_DIR"
codesign --verify --strict --verbose=2 "$APP_DIR"
echo "packaged: $APP_DIR"
