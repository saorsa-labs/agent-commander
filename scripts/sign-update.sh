#!/usr/bin/env bash
# Signs a package for Windows or Linux, so that a MootStone that is installed takes it as a new version of itself.
# Usage: scripts/sign-update.sh KEY.pem PACKAGE...   writes PACKAGE.sig beside each
# KEY.pem is an ed25519 key. Its public half is in packages/upkeep/folder.blood; this prints it:
#   openssl pkey -in KEY.pem -pubout -outform DER | tail -c 32 | od -An -v -tx1 | tr -d ' \n'
set -euo pipefail
KEY="$1"
shift
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
for FILE in "$@"; do
    SUM="$(openssl dgst -sha256 -r < "$FILE" | cut -d' ' -f1)"
    printf 'MootStone release 1\n%s\n%s\n' "$(basename "$FILE")" "$SUM" > "$WORK/said"
    openssl pkeyutl -sign -rawin -inkey "$KEY" -in "$WORK/said" -out "$FILE.sig"
    [[ "$(wc -c < "$FILE.sig" | tr -d ' ')" == 64 ]] || { echo "error: not an ed25519 key" >&2; exit 1; }
done
