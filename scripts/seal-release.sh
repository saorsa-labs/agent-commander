#!/usr/bin/env bash
# Signs what a release holds: each package for Windows and Linux for installed copies, and the list of sums for people.
# Usage: scripts/seal-release.sh FINGERPRINT DIR
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
source "$ROOT/apps/mootstone/bundle/app.env"
KEY="$1"
cd "$2"
"$ROOT/scripts/sign-update.sh" "$KEY" "MootStone-$VERSION"-{linux-x64.tar.gz,linux-arm64.tar.gz,windows-x64.zip}
sha256sum -- *.dmg *.tar.gz *.zip > SHA256SUMS.txt
gpg --batch --yes --quiet --pinentry-mode loopback --passphrase-fd 0 --digest-algo SHA512 --local-user "$KEY!" --armor \
    --output SHA256SUMS.txt.asc --detach-sign SHA256SUMS.txt <<< "${GPG_PASSPHRASE:-}"
gpg --batch --quiet --verify SHA256SUMS.txt.asc SHA256SUMS.txt
