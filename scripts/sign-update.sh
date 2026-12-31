#!/usr/bin/env bash
# Signs packages for Windows or Linux, so that a MootStone that is installed takes them as a new version of itself.
# Usage: scripts/sign-update.sh FINGERPRINT PACKAGE...   writes PACKAGE.sig beside each
# The key is one of gpg's, RSA with 4096 bits. Its public half is in packages/upkeep/folder.blood. GPG_PASSPHRASE opens
# it, if it needs that.
set -euo pipefail
KEY="$1"
shift
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
for FILE in "$@"; do
    SUM="$(openssl dgst -sha256 -r < "$FILE" | cut -d' ' -f1)"
    # As `sworn` in packages/upkeep/folder.blood says it: the name says the version and for which machines it is.
    printf 'MootStone release 1\n%s\n%s\n' "$(basename "$FILE")" "$SUM" > "$WORK/said"
    gpg --batch --yes --quiet --pinentry-mode loopback --passphrase-fd 0 --digest-algo SHA512 --local-user "$KEY!" \
        --output "$FILE.sig" --detach-sign "$WORK/said" <<< "${GPG_PASSPHRASE:-}"
    gpg --batch --quiet --verify "$FILE.sig" "$WORK/said" 2> /dev/null || { echo "error: $FILE.sig is not good" >&2; exit 1; }
done
