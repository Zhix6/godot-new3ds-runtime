#!/usr/bin/env bash
set -eu
project="$(cd "$(dirname "$0")/.." && pwd)"
export PATH="${DEVKITPRO:-/opt/devkitpro}/tools/bin:$PATH"
dest="$project/dist/3ds/GodotPUE47"
mkdir -p "$dest"
cd "$1"
smdhtool --create "PUE 3DS" "Atualizar e iniciar PUE" "PUE 3DS experimental" \
    platform/3ds/icon.png "$dest/title.smdh"
3dsxtool --romfs=platform/3ds/romfs "--smdh=$dest/title.smdh" \
    bin/godot.3ds.template_release.arm32.elf "$dest/GodotPUE47.3dsx"
rm -- "$dest/title.smdh"
test "$(head -c 4 "$dest/GodotPUE47.3dsx")" = 3DSX
