#!/usr/bin/env bash
# Builds mootstone-ear, the program that writes down what you say to Fae, as one file that needs nothing else, and
# prints where it is. It stands on the one version of transcribe.cpp that it was tested with. Only for Macs with Apple
# silicon. It needs git, cmake and Xcode's command line tools.
set -euo pipefail

REV="7e3eca579c05792b37a693c322866ef3a4f097a3"
FROM="${EAR_FROM:-https://github.com/anomalyco/transcribe.cpp}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/build/transcribe.cpp"
OUT="$ROOT/build/mootstone-ear"

[[ "$(uname -sm)" == "Darwin arm64" ]] || { echo "error: only for Macs with Apple silicon" >&2; exit 1; }
mkdir -p "$DIR"
cd "$DIR"
[[ -d .git ]] || git init -q
if [[ "$(git rev-parse -q --verify HEAD 2>/dev/null)" != "$REV" ]]; then
    git fetch -q --depth 1 "$FROM" "$REV"
    git checkout -q --detach "$REV"
fi
export MACOSX_DEPLOYMENT_TARGET=15.0
{
    cmake -B out -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DTRANSCRIBE_BUILD_SHARED=OFF \
        -DTRANSCRIBE_BUILD_TESTS=OFF -DTRANSCRIBE_BUILD_EXAMPLES=OFF -DTRANSCRIBE_BUILD_TOOLS=OFF \
        -DTRANSCRIBE_USE_OPENMP=OFF -DTRANSCRIBE_USE_SYSTEM_BLAS=OFF -DTRANSCRIBE_METAL=ON \
        -DGGML_METAL_EMBED_LIBRARY=ON -DGGML_NATIVE=OFF -DGGML_CCACHE=OFF \
        -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 -DCMAKE_INSTALL_PREFIX="$DIR/out/all"
    cmake --build out --parallel "${JOBS:-8}"
    cmake --install out
    L="$DIR/out/all/lib"
    clang -O2 -Wall -Wextra -Werror -std=c11 -arch arm64 -I"$DIR/out/all/include" "$ROOT/ear/ear.c" \
        "$L/libtranscribe.a" "$L/libggml.a" "$L/libggml-cpu.a" "$L/libggml-metal.a" "$L/libggml-base.a" \
        -lc++ -framework Accelerate -framework Foundation -framework Metal -framework MetalKit -o "$OUT"
    strip "$OUT"
} >&2
echo "$OUT"
