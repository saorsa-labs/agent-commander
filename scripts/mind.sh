#!/usr/bin/env bash
# Builds llama-server, the program that runs Fae's language model, as one file that needs nothing else, from the one
# version of it that Fae was tested with, and prints where it is. It needs git, cmake and Rust.
set -euo pipefail

REV="962e7fd9a5a23501c02f6e3f36b02622f70566a3"
FROM="${LLAMA_FROM:-https://github.com/ggml-org/llama.cpp}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/build/llama.cpp"

mkdir -p "$DIR"
cd "$DIR"
[[ -d .git ]] || git init -q
if [[ "$(git rev-parse -q --verify HEAD 2>/dev/null)" != "$REV" ]]; then
    git fetch -q --depth 1 "$FROM" "$REV"
    git checkout -q --detach "$REV"
fi
# Fae holds the model to a grammar, which needs llguidance. llama.cpp fixes its version, which refuses to build
# over a warning that newer versions of Rust have added.
export RUSTFLAGS="--cap-lints warn"
# macOS 27 does not load build plugins that Rust has stripped itself.
export CARGO_PROFILE_RELEASE_STRIP=none CARGO_PROFILE_RELEASE_BUILD_OVERRIDE_STRIP=none
export CARGO_TARGET_DIR="$DIR/out/llguidance/source/target"
export MACOSX_DEPLOYMENT_TARGET=14.0
{
    cmake -B out -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF \
        -DLLAMA_LLGUIDANCE=ON -DLLAMA_OPENSSL=OFF -DLLAMA_USE_PREBUILT_UI=OFF -DLLAMA_BUILD_TESTS=OFF \
        -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_APP=OFF -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0
    cmake --build out --target llama-server --parallel "${JOBS:-8}"
} >&2
strip "$DIR/out/bin/llama-server"
echo "$DIR/out/bin/llama-server"
