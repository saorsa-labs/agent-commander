#!/usr/bin/env bash
# Tries the real camera, for a person who is there. Run it in Terminal:
#   packages/picture_box/c/tests/try-real.sh --open-my-camera
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
FRAMEWORKS=()
for ONE in Accelerate ApplicationServices AVFoundation CoreFoundation CoreMedia CoreVideo Foundation IOKit VideoToolbox; do FRAMEWORKS+=(-framework "$ONE"); done
/usr/bin/clang -Wall -Wextra -Werror -O2 -fobjc-arc pattern.c parse.c convert.c encoder.c decoder.c camera.c camera_mac.m tests/try_real.c "${FRAMEWORKS[@]}" -o "$OUT/try"
"$OUT/try" "$@"
