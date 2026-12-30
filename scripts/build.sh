#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOOD="${BLOOD:-$HOME/.blood/toolchains/v0.0.26/blood}"

if ! command -v "$BLOOD" > /dev/null; then
    echo "error: Blood 0.0.26 not found at $BLOOD" >&2
    exit 1
fi

EXE=""; if [[ "$(uname -s)" == MINGW* || "$(uname -s)" == MSYS* ]]; then EXE=.exe; fi
# Not every Windows has vcruntime140.dll, so that goes into the program. The rest of the C library is part of Windows.
if [[ -n "$EXE" ]]; then export LINK="-nodefaultlib:msvcrt -nodefaultlib:vcruntime -nodefaultlib:libucrt -defaultlib:libcmt -defaultlib:libvcruntime -defaultlib:ucrt"; fi
mkdir -p "$ROOT/build"
cd "$ROOT"
"$BLOOD" build apps/mootstone -o "build/mootstone$EXE"
if [[ -n "$EXE" ]]; then python "$ROOT/scripts/windows_gui.py" "$ROOT/build/mootstone.exe"; fi
ls -lh "$ROOT/build/mootstone$EXE"
