#!/usr/bin/env bash
# Signs, notarizes and staples dist/MootStone.app, then makes a signed disk image.
# Needs MACOS_SIGNING_IDENTITY and the MACOS_NOTARIZATION_* values in the environment.
set -euo pipefail
cd "$(dirname "$0")/.."
source apps/mootstone/bundle/app.env
: "${MACOS_SIGNING_IDENTITY:?}" "${MACOS_NOTARIZATION_APPLE_ID:?}" "${MACOS_NOTARIZATION_PASSWORD:?}" "${MACOS_NOTARIZATION_TEAM_ID:?}"
BUNDLE="dist/$APP_NAME.app"
DMG="dist/$APP_NAME-$VERSION-macos-arm64.dmg"

# An "Invalid" result can still exit 0, so check the status itself.
notarize() {
  local out id
  out="$(xcrun notarytool submit "$1" --apple-id "$MACOS_NOTARIZATION_APPLE_ID" --password "$MACOS_NOTARIZATION_PASSWORD" \
    --team-id "$MACOS_NOTARIZATION_TEAM_ID" --wait --timeout 30m --output-format json)" || { echo "$out"; return 1; }
  echo "$out"
  [[ "$(plutil -extract status raw -o - - <<<"$out")" == Accepted ]] && return 0
  id="$(plutil -extract id raw -o - - <<<"$out")"
  xcrun notarytool log "$id" --apple-id "$MACOS_NOTARIZATION_APPLE_ID" --password "$MACOS_NOTARIZATION_PASSWORD" --team-id "$MACOS_NOTARIZATION_TEAM_ID"
  return 1
}

# Fae, when she was packaged too, is signed before what holds her.
if [[ -f "$BUNDLE/Contents/MacOS/fae" ]]; then
  codesign --force --options runtime --timestamp --sign "$MACOS_SIGNING_IDENTITY" "$BUNDLE/Contents/MacOS/fae"
fi
codesign --force --options runtime --timestamp --sign "$MACOS_SIGNING_IDENTITY" "$BUNDLE"
codesign --verify --deep --strict --verbose=2 "$BUNDLE"
ZIP="$(mktemp -d)/app.zip"
ditto -c -k --keepParent "$BUNDLE" "$ZIP"
notarize "$ZIP"
xcrun stapler staple "$BUNDLE"

STAGE="$(mktemp -d)"
ditto "$BUNDLE" "$STAGE/$APP_NAME.app"
ln -s /Applications "$STAGE/Applications"
rm -f "$DMG"
hdiutil create -volname "$APP_NAME" -srcfolder "$STAGE" -format UDZO -ov "$DMG"
codesign --force --timestamp --sign "$MACOS_SIGNING_IDENTITY" "$DMG"
notarize "$DMG"
xcrun stapler staple "$DMG"
spctl --assess --type execute --verbose=2 "$BUNDLE"
spctl --assess --type open --context context:primary-signature --verbose=2 "$DMG"
echo "signed $DMG"
