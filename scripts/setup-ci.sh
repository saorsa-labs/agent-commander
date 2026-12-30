#!/usr/bin/env bash
# Installs the version of Blood that this repository is written for on a GitHub runner, and on Linux what its windows need.
# Every download has a checksum here. A new version changes this file, workspace.blood and the scripts that name it.
set -euo pipefail

BLOOD_VERSION=0.0.26
WGPU_VERSION=29.0.1.1

cd "$(dirname "$0")/.."
grep -q "toolchain: \"$BLOOD_VERSION\"" workspace.blood || { echo "::error::workspace.blood names another version of Blood than $BLOOD_VERSION"; exit 1; }
WORK="$(mktemp -d)"

EXT=tar.gz
WGPU_SHA256=""
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64)
        PLATFORM=macos-arm64
        BLOOD_SHA256=d057a989731a975d68da322a5cee546b72dff5a0553ae9a7df0bf3cdbe2bf028 ;;
    Linux-aarch64)
        PLATFORM=linux-arm64
        BLOOD_SHA256=5dfb7513c951b806aa32caf6c2bfedefd07e509571634624f5f27062ad219870
        WGPU_SHA256=015fcdf1dbae82e614a783cc38017e5399ae0927a889fe9b69c9b664bc61b47a ;;
    Linux-x86_64)
        PLATFORM=linux-x86_64
        BLOOD_SHA256=48d8559540831112ae35d5699db990eec5176566eee8e3ac29505fd34e62c1e6
        WGPU_SHA256=95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a ;;
    MINGW*-x86_64 | MSYS*-x86_64)
        PLATFORM=windows-x86_64
        EXT=zip
        BLOOD_SHA256=99ce754484151e748bb0a02d67c5e2889c25ba56f1b1a805a28bc4d96d3f3cbb ;;
    *) echo "::error::no Blood for this runner"; exit 1 ;;
esac

fetch() { # URL SHA256 FILE
    curl -fsSL --proto '=https' --proto-redir '=https' --retry 3 -o "$3" "$1"
    local got
    got="$( (sha256sum "$3" 2>/dev/null || shasum -a 256 "$3") | cut -d' ' -f1 | tr -d '\134')"
    [[ "$got" == "$2" ]] || { echo "::error::$1 is not what was expected"; exit 1; }
}

mkdir "$WORK/blood"
fetch "https://github.com/anomalyco/blood/releases/download/v$BLOOD_VERSION/blood-$BLOOD_VERSION-$PLATFORM.$EXT" "$BLOOD_SHA256" "$WORK/blood.$EXT"
if [[ "$EXT" == zip ]]; then
    7z x -bso0 "-o$WORK/blood" "$WORK/blood.zip"
else
    tar -xzf "$WORK/blood.tar.gz" -C "$WORK/blood"
fi
BLOOD="$(find "$WORK/blood" -maxdepth 3 -type f \( -name blood -o -name blood.exe \) | head -1)"
[[ -n "$BLOOD" ]] || { echo "::error::no compiler in the archive"; exit 1; }
if [[ "$EXT" == zip ]]; then BLOOD="$(cygpath -m "$BLOOD")"; fi
echo "BLOOD=$BLOOD" >> "$GITHUB_ENV"

if [[ "$(uname -s)" == Linux ]]; then
    sudo apt-get update -q
    sudo apt-get install -qy --no-install-recommends clang-19 lld-19 bubblewrap libwayland-dev libfreetype-dev libharfbuzz-dev \
        libfontconfig-dev libxkbcommon-dev libxcb1-dev libxcb-randr0-dev mesa-vulkan-drivers fonts-dejavu-core
    fetch "https://github.com/gfx-rs/wgpu-native/releases/download/v$WGPU_VERSION/wgpu-linux-$(uname -m)-release.zip" "$WGPU_SHA256" "$WORK/wgpu.zip"
    unzip -q "$WORK/wgpu.zip" -d "$WORK/wgpu"
    sudo cp -R "$WORK/wgpu/include/." /usr/local/include/
    sudo cp "$WORK/wgpu/lib/libwgpu_native.so" /usr/local/lib/
    sudo ldconfig
    # Blood refuses inline assembly in C, and these files of its own window package use it to name what they link.
    cat > "$WORK/cc" <<'CC'
#!/bin/sh
case "$*" in
    */linux/*_linux.c*)
        for a in "$@"; do
            shift
            [ "$a" = -fno-gnu-inline-asm ] || set -- "$@" "$a"
        done ;;
esac
exec clang-19 -DUI_LINUX_HAS_WGPU=1 -Wno-unused-command-line-argument "$@"
CC
    chmod +x "$WORK/cc"
    echo "BLOOD_CC=$WORK/cc" >> "$GITHUB_ENV"
    # Ubuntu lets no program without a profile make the namespaces that the sandbox is made of.
    sudo tee /etc/apparmor.d/bwrap-ci > /dev/null <<'PROFILE'
abi <abi/4.0>,
include <tunables/global>
profile bwrap-ci /usr/bin/bwrap flags=(unconfined) {
  userns,
}
PROFILE
    sudo apparmor_parser -r /etc/apparmor.d/bwrap-ci
fi

"$BLOOD" pkg fetch
