#!/usr/bin/env bash
# Builds mootstone-ear, the program that writes down what you say to Fae, as one file that needs nothing else, and
# prints where it is. It stands on the one version of transcribe.cpp that it was tested with. For Macs with Apple
# silicon, Linux, and Windows from Git Bash. It needs git, cmake and a compiler: Xcode's command line tools, clang or
# gcc with C++, or Visual Studio's build tools.
set -euo pipefail

REV="7e3eca579c05792b37a693c322866ef3a4f097a3"
FROM="${EAR_FROM:-https://github.com/anomalyco/transcribe.cpp}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/build/transcribe.cpp"
OUT="$ROOT/build/mootstone-ear"

HOW=(-DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DTRANSCRIBE_BUILD_SHARED=OFF -DTRANSCRIBE_BUILD_TESTS=OFF
    -DTRANSCRIBE_BUILD_EXAMPLES=OFF -DTRANSCRIBE_BUILD_TOOLS=OFF -DTRANSCRIBE_USE_OPENMP=OFF -DTRANSCRIBE_USE_SYSTEM_BLAS=OFF
    -DGGML_NATIVE=OFF -DGGML_CCACHE=OFF -DCMAKE_INSTALL_LIBDIR=lib)
# Most PCs since about 2013 have these, and most ARM computers since about 2018 the ones below. ear.c looks before
# anything uses them.
PLAIN=(-DTRANSCRIBE_METAL=OFF -DTRANSCRIBE_VULKAN=OFF)
FAST=("${PLAIN[@]}" -DGGML_AVX2=ON -DGGML_FMA=ON -DGGML_F16C=ON -DGGML_BMI2=ON)
SYSTEM="$(uname -sm)"
case "$SYSTEM" in
    "Darwin arm64")
        export MACOSX_DEPLOYMENT_TARGET=15.0
        HOW+=(-DTRANSCRIBE_METAL=ON -DGGML_METAL_EMBED_LIBRARY=ON -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0) ;;
    "Linux x86_64") HOW+=("${FAST[@]}") ;;
    "Linux aarch64") HOW+=("${PLAIN[@]}" -DGGML_CPU_ARM_ARCH=armv8.2-a+dotprod+fp16) ;;
    MINGW*x86_64 | MSYS*x86_64)
        OUT="$OUT.exe"
        # With its own runtime inside, so that nothing has to be installed first.
        HOW+=(-A x64 "${FAST[@]}" -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
            -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded) ;;
    *) echo "error: not for $SYSTEM" >&2; exit 1 ;;
esac

mkdir -p "$DIR"
cd "$DIR"
[[ -d .git ]] || git init -q
if [[ "$(git rev-parse -q --verify HEAD 2>/dev/null)" != "$REV" ]]; then
    git fetch -q --depth 1 "$FROM" "$REV"
    git checkout -q --detach "$REV"
fi
{
    cmake -B out "${HOW[@]}" -DCMAKE_INSTALL_PREFIX="$DIR/out/all"
    cmake --build out --config Release --parallel "${JOBS:-8}"
    cmake --install out --config Release
    LIBS=()
    for NAME in transcribe ggml ggml-cpu ggml-metal ggml-base; do
        for FILE in "$DIR/out/all/lib/lib$NAME.a" "$DIR/out/all/lib/$NAME.lib"; do [[ ! -f "$FILE" ]] || LIBS+=("$FILE"); done
    done
    HERE=(-O2 -Wall -Wextra -Werror -std=c11 -I"$DIR/out/all/include" "$ROOT/ear/ear.c")
    case "$SYSTEM" in
        Darwin*)
            clang -arch arm64 "${HERE[@]}" "${LIBS[@]}" -o "$OUT" -lc++ -framework Accelerate -framework Foundation -framework Metal -framework MetalKit
            strip "$OUT" ;;
        Linux*)
            # Its C++ runtime is inside it, because not every Linux has the same one.
            "${CC:-cc}" -D_GNU_SOURCE "${HERE[@]}" -c -o out/ear.o
            "${CXX:-c++}" out/ear.o "${LIBS[@]}" -static-libstdc++ -static-libgcc -lm -lpthread -ldl -o "$OUT"
            strip "$OUT" ;;
        *) clang -DTRANSCRIBE_STATIC -D_CRT_SECURE_NO_WARNINGS -fms-runtime-lib=static "${HERE[@]}" "${LIBS[@]}" -ladvapi32 -o "$OUT"
            python "$ROOT/scripts/windows_gui.py" "$OUT" ;;
    esac
} >&2
echo "$OUT"
