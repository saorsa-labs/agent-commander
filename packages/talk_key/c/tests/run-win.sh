#!/usr/bin/env bash
# Builds and runs the C tests on Windows, in Git Bash with clang, in about a minute. No microphone is opened or looked for:
# device_win.c is only compiled. keys_win_test.c sends keys and clicks to a window of its own, so run this only on a machine
# that nobody is using.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
clang --version | head -2

FLAGS=(-std=c11 -Wall -Wextra -Werror -g -O1)
# Without a library of its own to look for: it stops the program where something is undefined.
SAFE=(-fsanitize=undefined -fsanitize-trap=undefined)
for ONE in engine device_win keys_win mix mark_none notice_none; do clang "${FLAGS[@]}" -O2 -c "$ONE.c" -o "$OUT/$ONE.o"; done

# As in the package. Git Bash has a link of its own that is no linker, so it is lld here.
build() {
    local name="$1" source="$2"
    shift 2
    clang "${FLAGS[@]}" "${SAFE[@]}" "$@" "tests/$source.c" -o "$OUT/$name.exe" -fuse-ld=lld -luser32
}
build engine engine_test
build short engine_test -DLONGEST_MS=3000
build mix mix_test
build keys keys_win_test
# That all parts fit together, with the libraries that the package names. It is not run.
echo 'int main(void) { return 0; }' > "$OUT/whole.c"
clang "$OUT"/{whole.c,engine.o,device_win.o,keys_win.o,mix.o,mark_none.o,notice_none.o} -o "$OUT/whole.exe" -fuse-ld=lld -luser32 -lole32 -ladvapi32 -lwtsapi32

"$OUT/mix.exe"
RUNS=()
"$OUT/engine.exe" sound & RUNS+=($!)
"$OUT/short.exe" troubles & RUNS+=($!)
"$OUT/engine.exe" crowd "${CROWD:-10}" & RUNS+=($!)
for RUN in "${RUNS[@]}"; do wait "$RUN"; done
# By itself, because it looks at the time.
"$OUT/keys.exe"

# All that the app is made of shares one set of names. What the compiler makes for constants may be there twice.
if command -v llvm-nm > /dev/null; then
    SEEN="$(llvm-nm --extern-only --defined-only --format=just-symbols "$OUT"/{engine,device_win,keys_win,mix,mark_none,notice_none}.o | tr -d '\r' | grep -v -E '^$|:$|^\?\?_C@|^__(real|xmm|ymm)@')"
    [ -n "$SEEN" ]
    if FOREIGN="$(grep -v '^talk_key_' <<<"$SEEN")"; then
        echo "names without talk_key_ in front:" $FOREIGN >&2
        exit 1
    fi
else
    echo "no llvm-nm here, so the names were not looked over"
fi
echo "all passed"
