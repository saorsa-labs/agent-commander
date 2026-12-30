#!/usr/bin/env bash
# Signs, notarizes and staples dist/MootStone.app, then makes a signed disk image and
# the archive that installed copies update themselves from.
# Needs MACOS_SIGNING_IDENTITY and the MACOS_NOTARIZATION_* values in the environment.
set -euo pipefail
cd "$(dirname "$0")/.."
source apps/mootstone/bundle/app.env
: "${MACOS_SIGNING_IDENTITY:?}" "${MACOS_NOTARIZATION_APPLE_ID:?}" "${MACOS_NOTARIZATION_PASSWORD:?}" "${MACOS_NOTARIZATION_TEAM_ID:?}"
BUNDLE="dist/$APP_NAME.app"
DMG="dist/$APP_NAME-$VERSION-macos-arm64.dmg"
TGZ="dist/$APP_NAME-$VERSION-macos-arm64.tar.gz"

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

# Programs that were packaged beside the app are signed before what holds them.
for BESIDE in fae x0x-lend llama-server mootstone-ear; do
  if [[ -f "$BUNDLE/Contents/MacOS/$BESIDE" ]]; then
    codesign --force --options runtime --timestamp --sign "$MACOS_SIGNING_IDENTITY" "$BUNDLE/Contents/MacOS/$BESIDE"
  fi
done
# Only the app itself may use the microphone and the camera, not the programs beside it.
codesign --force --options runtime --timestamp --entitlements apps/mootstone/bundle/entitlements.plist --sign "$MACOS_SIGNING_IDENTITY" "$BUNDLE"
codesign --verify --deep --strict --verbose=2 "$BUNDLE"
ZIP="$(mktemp -d)/app.zip"
ditto -c -k --keepParent "$BUNDLE" "$ZIP"
notarize "$ZIP"
xcrun stapler staple "$BUNDLE"

# Packed after stapling, so that an update can be checked without the network. Then the app's own check is made
# on what comes out of the archive.
COPYFILE_DISABLE=1 tar --format=ustar -C dist -czf "$TGZ" "$APP_NAME.app"
OUT="$(mktemp -d)"
tar -C "$OUT" -xzf "$TGZ"
WANTED="$(codesign -d -r- "$BUNDLE" 2>/dev/null | sed -n 's/^designated => //p')"
[[ "$WANTED" == "identifier \"$BUNDLE_ID\" and anchor apple generic and "*"certificate leaf[subject.OU] = "* ]] || { echo "error: installed copies would not follow this signature"; exit 1; }
codesign --verify --deep --strict -R="$WANTED and notarized" "$OUT/$APP_NAME.app"
[[ "$(plutil -extract MootStoneVersion raw "$OUT/$APP_NAME.app/Contents/Info.plist")" == "$VERSION" ]]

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
echo "signed $DMG and $TGZ"
