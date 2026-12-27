#!/usr/bin/env bash
# Tries the real microphone and speaker, for a person who is there. Run it in Terminal:
#   packages/voice_box/c/tests/try-real.sh --open-my-microphone
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
FRAMEWORKS=()
for ONE in ApplicationServices AudioToolbox AVFoundation CoreAudio CoreFoundation IOKit; do FRAMEWORKS+=(-framework "$ONE"); done
/usr/bin/clang -std=c11 -Wall -Wextra -Werror -O2 engine.c opus_mac.c device_mac.c tests/try_real.c "${FRAMEWORKS[@]}" -lobjc -o "$OUT/try"
"$OUT/try" "$@"
