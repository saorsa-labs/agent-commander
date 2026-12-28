#!/usr/bin/env bash
# Builds and runs the C tests on macOS, with sanitizers, in about a minute. No camera and no screen: all pictures are made up.
# FUZZ is how many pictures of real streams, a third of them damaged, are given to the decoder; the parser alone gets 100 times more.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

build() {
    local name="$1"
    shift
    /usr/bin/clang -std=c11 -Wall -Wextra -Werror -g -O1 "$@" pattern.c parse.c convert.c encoder.c decoder.c tests/engine_test.c \
        -framework Accelerate -framework CoreFoundation -framework CoreMedia -framework CoreVideo -framework VideoToolbox -o "$OUT/$name"
}
build plain &
build address -fsanitize=address,undefined -fno-sanitize-recover=all &
build thread -fsanitize=thread &
build large -DENCODED_MOST=3000 -fsanitize=address,undefined -fno-sanitize-recover=all &
wait

# Runs all its arguments at once, each a program with what it is to do, and fails if one of them does.
together() {
    local runs=() run
    for run in "$@"; do
        # shellcheck disable=SC2086
        "$OUT"/$run & runs+=($!)
    done
    for run in "${runs[@]}"; do wait "$run"; done
}

# Alone, because it measures.
"$OUT/plain" timing
"$OUT/plain" leaks 400
PART=$((${FUZZ:-60000} / 4))
together "address fuzz $PART 1" "address fuzz $PART 2" "address fuzz $PART 3" "address fuzz $PART 4" "address pictures" "plain rates"
together "thread crowd 8" "address crowd 8" "large large"
# The guard of malloc also watches what the system's own decoder does with what is damaged.
DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib "$OUT/plain" fuzz 400 5 2>&1 | grep -v GuardMalloc
echo "all passed"
