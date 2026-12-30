#!/usr/bin/env bash
# Builds and runs the C tests on Linux, with sanitizers, in about two minutes. Each has a desktop and a sound system of its own,
# so nothing of the person who runs it is touched and no real microphone is opened. It needs no root. With a name it runs only
# that part: engine, x11, portal, notices, sound or pulse.
set -euo pipefail
cd "$(dirname "$0")/.."
CC="${CC:-cc}"

MISSING=()
needs() { command -v "$1" >/dev/null || [ -x "$1" ] || MISSING+=("$2"); }
needs Xvfb xvfb
needs setxkbmap x11-xkb-utils
needs xdotool xdotool
needs dbus-daemon dbus
needs pipewire pipewire
needs pipewire-pulse pipewire-pulse
needs wireplumber wireplumber
needs pactl pulseaudio-utils
needs gdbus libglib2.0-bin
python3 -c "import dbus" 2>/dev/null || MISSING+=(python3-dbus)
python3 -c "import gi" 2>/dev/null || MISSING+=(python3-gi)
if [ ${#MISSING[@]} != 0 ]; then
    echo "These tests need: ${MISSING[*]}" >&2
    exit 1
fi

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

ONES=(engine.c device_linux.c keys_linux.c keys_x11.c keys_portal.c portal_linux.c bus_linux.c away_linux.c entry_linux.c notice_linux.c layers_linux.c mark_none.c)
FLAGS=(-D_GNU_SOURCE -std=c11 -Wall -Wextra -Werror -g -O1)
# Shorter than for people, so that the tests need not wait as long.
SHORT=(-DTALK_MOST_MS=3000 -DPAUSE_MS=2000)
SAFE=(-fsanitize=address,undefined -fno-sanitize-recover=all)
build() {
    local name="$1"
    shift
    "$CC" "${FLAGS[@]}" "$@" -o "$OUT/$name" -lm
}
build address "${SAFE[@]}" tests/engine_test.c &
build thread -fsanitize=thread tests/engine_test.c &
build short "${SAFE[@]}" -DLONGEST_MS=3000 tests/engine_test.c &
build shorts -fsanitize=thread -DLONGEST_MS=3000 tests/engine_test.c &
build look "${SAFE[@]}" "${SHORT[@]}" tests/look_linux.c "${ONES[@]}" &
build look-counts "${SAFE[@]}" "${SHORT[@]}" -DXTEST_COUNTS tests/look_linux.c "${ONES[@]}" &
build look-thread -fsanitize=thread "${SHORT[@]}" -DXTEST_COUNTS tests/look_linux.c "${ONES[@]}" &
wait
[ "$(ls "$OUT" | wc -l)" = 7 ]
for ONE in "${ONES[@]}"; do "$CC" "${FLAGS[@]}" -c "$ONE" -o "$OUT/$ONE.o"; done
# The system's own headers say the same as ours, where they are installed.
if [ -e /usr/include/pulse/pulseaudio.h ] && pkg-config --exists dbus-1 xcb-xinput; then
    "$CC" "${FLAGS[@]}" $(pkg-config --cflags dbus-1) -Wno-enum-compare -fsyntax-only tests/headers_linux.c
fi

# All that the app is made of shares one set of names, so whatever others can see has ours in front.
SEEN="$(nm -g --defined-only -j "$OUT"/*.o | grep -v -E '^$|:$')"
[ -n "$SEEN" ]
if FOREIGN="$(grep -v '^talk_key_' <<<"$SEEN")"; then
    echo "names without talk_key_ in front:" $FOREIGN >&2
    exit 1
fi

# What is within libraries that were built without the sanitizer: libdbus takes its own two locks in either order, with one
# thread for each connection, and libpulse starts its thread with atomics that are not seen.
printf 'deadlock:libdbus-1.so\nrace:libpulsecommon\n' >"$OUT/known"
export TSAN_OPTIONS="suppressions=$OUT/known"
# Older thread sanitizers cannot start where the system scatters a program's memory widely.
STEADY=()
if setarch -R true 2>/dev/null; then STEADY=(setarch -R); fi
TEST=("${STEADY[@]}" python3 tests/linux_test.py)
one() { [ -z "${ONLY:-}" ] || [ "$ONLY" = "$1" ]; }
ONLY="${1:-}"
RUNS=()
if one engine; then
    "$OUT/address" sound & RUNS+=($!)
    "${STEADY[@]}" "$OUT/thread" sound & RUNS+=($!)
    "$OUT/short" troubles & RUNS+=($!)
    "${STEADY[@]}" "$OUT/shorts" troubles & RUNS+=($!)
    "$OUT/address" crowd "${CROWD:-10}" & RUNS+=($!)
    "${STEADY[@]}" "$OUT/thread" crowd "${CROWD:-10}" & RUNS+=($!)
fi
for WHAT in x11 portal notices sound; do
    one "$WHAT" || continue
    "${TEST[@]}" "$OUT/look" "$WHAT" & RUNS+=($!)
    "${TEST[@]}" "$OUT/look-thread" "$WHAT" & RUNS+=($!)
done
if one x11; then "${TEST[@]}" "$OUT/look-counts" x11 & RUNS+=($!); fi
# PulseAudio itself, where somebody has it beside PipeWire.
if one pulse && [ -n "${PULSEAUDIO:-}" ]; then "${TEST[@]}" "$OUT/look" pulse & RUNS+=($!); fi
BAD=0
for RUN in "${RUNS[@]}"; do wait "$RUN" || BAD=1; done
[ "$BAD" = 0 ] && echo "all passed"
