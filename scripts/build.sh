#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOOD="${BLOOD:-$HOME/.blood/toolchains/v0.0.26/blood}"

if ! command -v "$BLOOD" > /dev/null; then
    echo "error: Blood 0.0.26 not found at $BLOOD" >&2
    exit 1
fi

EXE=""; if [[ "$(uname -s)" == MINGW* || "$(uname -s)" == MSYS* ]]; then EXE=.exe; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
if [[ -n "$EXE" && -z "${BLOOD_CC:-}" ]]; then
    clang -O1 -D_CRT_SECURE_NO_WARNINGS scripts/cc_windows.c -o build/cc_windows.exe
    BLOOD_CC="$(cygpath -m "$ROOT/build/cc_windows.exe")"
    CC_WINDOWS_LOG="$(cygpath -m "$ROOT/build/link.log")"
    export BLOOD_CC CC_WINDOWS_LOG
fi
"$BLOOD" build apps/mootstone -o "build/mootstone$EXE"
if [[ -n "$EXE" ]]; then cat build/link.log 2> /dev/null || echo "nothing was linked through cc_windows"; fi
if [[ -n "$EXE" ]]; then python "$ROOT/scripts/windows_gui.py" "$ROOT/build/mootstone.exe"; fi
ls -lh "$ROOT/build/mootstone$EXE"
