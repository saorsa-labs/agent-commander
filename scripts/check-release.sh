#!/usr/bin/env bash
# Looks at a release before anybody else does: whether it is whole, and whether MootStone itself takes its packages.
# Usage: scripts/check-release.sh DIR PROBE [KEY]
# PROBE is a built fixtures/renewal-probe. KEY is the modulus of another key than MootStone's, to rehearse this by hand.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/apps/mootstone/bundle/app.env"
PROBE="$(realpath "$2")"
cd "$1"
P="MootStone-$VERSION"
PACKAGES=("$P-linux-x64.tar.gz" "$P-linux-arm64.tar.gz" "$P-windows-x64.zip")
WANT="$(printf '%s\n' SHA256SUMS.txt SHA256SUMS.txt.asc "$P-macos-arm64.dmg" "$P-macos-arm64.tar.gz" \
    "${PACKAGES[@]}" "${PACKAGES[@]/%/.sig}" | LC_ALL=C sort)"
diff <(echo "$WANT") <(find . -type f | sed 's|^\./||' | LC_ALL=C sort) >&2 || { echo "error: the release is not whole" >&2; exit 1; }
[[ "$(wc -l < SHA256SUMS.txt)" -eq 5 ]] || { echo "error: a sum is missing" >&2; exit 1; }
sha256sum --check --strict --quiet SHA256SUMS.txt
"$PROBE" check "${3:-}" "${PACKAGES[@]}"
echo "ok: $P is whole, and MootStone takes it"
