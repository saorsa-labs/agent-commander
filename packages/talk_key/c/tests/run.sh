#!/usr/bin/env bash
# Builds and runs the C tests on macOS, with sanitizers, in about half a minute. No microphone is opened, nobody is asked
# for anything, and no window is shown: device_mac.m and keys_mac.c are only compiled.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

build() {
    local name="$1"
    shift
    /usr/bin/clang -std=c11 -Wall -Wextra -Werror -g -O1 "$@" tests/engine_test.c -o "$OUT/$name"
}
SAFE=(-fsanitize=address,undefined -fno-sanitize-recover=all)
build address "${SAFE[@]}" &
build thread -fsanitize=thread &
build short "${SAFE[@]}" -DLONGEST_MS=3000 &
build shorts -fsanitize=thread -DLONGEST_MS=3000 &
/usr/bin/clang -std=c11 -Wall -Wextra -Werror -g -O1 "${SAFE[@]}" tests/mix_test.c -o "$OUT/mix" &
/usr/bin/clang -std=c11 -fobjc-arc -Wall -Wextra -Werror -g -O1 "${SAFE[@]}" tests/mark_test.m sheet_mac.m \
    -framework AppKit -framework CoreText -framework ImageIO -framework QuartzCore -o "$OUT/mark" &
wait
for ONE in device_mac.m mark_mac.m sheet_mac.m; do /usr/bin/clang -std=c11 -fobjc-arc -Wall -Wextra -Werror -c "$ONE" -o "$OUT/$ONE.o"; done
for ONE in engine.c keys_mac.c stub.c mix.c mark_none.c notice_none.c; do /usr/bin/clang -std=c11 -Wall -Wextra -Werror -c "$ONE" -o "$OUT/$ONE.o"; done

# All that the app is made of shares one set of names, so whatever others can see has ours in front. What the compiler
# makes for blocks and protocols may be there twice.
SEEN="$(nm -gUj "$OUT"/*.o | grep -v -E '^$|:$|^___(block_descriptor|copy_helper|destroy_helper)_|^__OBJC_(LABEL_)?PROTOCOL_')"
[ -n "$SEEN" ]
if FOREIGN="$(grep -v -E '^_(talk_key_|OBJC_((META)?CLASS|IVAR)_\$_TalkKey)' <<<"$SEEN")"; then
    echo "names without talk_key_ or TalkKey in front:" $FOREIGN >&2
    exit 1
fi

"$OUT/mark"
"$OUT/mix"
RUNS=()
"$OUT/address" sound & RUNS+=($!)
"$OUT/thread" sound & RUNS+=($!)
"$OUT/short" troubles & RUNS+=($!)
"$OUT/shorts" troubles & RUNS+=($!)
"$OUT/address" crowd "${CROWD:-10}" & RUNS+=($!)
"$OUT/thread" crowd "${CROWD:-10}" & RUNS+=($!)
for RUN in "${RUNS[@]}"; do wait "$RUN"; done
echo "all passed"
