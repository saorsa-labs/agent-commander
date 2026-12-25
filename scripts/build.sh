#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BLOOD="${BLOOD:-$HOME/.blood/toolchains/v0.0.23/blood}"

if [[ ! -x "$BLOOD" ]]; then
    echo "error: Blood 0.0.23 not found at $BLOOD" >&2
    exit 1
fi

mkdir -p "$ROOT/build"
cd "$ROOT"
"$BLOOD" build apps/agent_commander -o build/agent-commander
ls -lh "$ROOT/build/agent-commander"
