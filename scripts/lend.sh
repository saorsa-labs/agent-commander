#!/usr/bin/env bash
# Builds x0x-lend, the program that lends and borrows models, from the one version of it that this app was tested
# with, and prints where it is. It needs git and Rust.
set -euo pipefail

REV="1704c5f3b70da271bb67aa3614ca50f04b91d654"
FROM="https://github.com/saorsa-labs/x0x-symphony"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/build/x0x-symphony"

mkdir -p "$DIR"
cd "$DIR"
[[ -d .git ]] || git init -q
if [[ "$(git rev-parse -q --verify HEAD 2>/dev/null)" != "$REV" ]]; then
    git fetch -q --depth 1 "$FROM" "$REV"
    git checkout -q --detach "$REV"
fi
cargo build --release --locked -p x0x-lend --target-dir "$DIR/target" >&2
echo "$DIR/target/release/x0x-lend"
