#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! -f "$1/version.py" || ! -f "$1/SConstruct" ]]; then
    echo "Uso: bash tools/build-uv.sh /caminho/para/godot-4.7.1" >&2
    exit 2
fi

project="$(cd "$(dirname "$0")/.." && pwd)"
engine="$(cd "$1" && pwd)"
python3 - "$engine/version.py" <<'PY'
import runpy
import sys

version = runpy.run_path(sys.argv[1])
if tuple(version[key] for key in ("major", "minor", "patch", "status")) != (4, 7, 1, "stable"):
    raise SystemExit("O código-base precisa ser o Godot 4.7.1-stable.")
PY

export DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}"
export PATH="$DEVKITPRO/tools/bin:$PATH"
cp -R "$project/overlay/." "$engine/"
cd "$engine"
for patch in "$project/tools/godot-file-logger.patch" "$project/tools/godot-tokenizer.patch" "$project/tools/godot-pack-memory.patch"; do
    if ! git apply --reverse --check "$patch" 2>/dev/null; then
        git apply "$patch"
    fi
done
mkdir -p platform/3ds/romfs
python3 platform/3ds/smoke/make_pack.py platform/3ds/romfs/Game.pck --format 4
scons platform=3ds target=template_release "devkitpro=$DEVKITPRO" -j"${JOBS:-8}"

dist="$project/dist/3ds/GodotUV47r4"
mkdir -p "$dist"
smdhtool --create "Godot 4.7.1 UV 3D r4" "Teste de texturas 3D" "Godot contributors" \
    platform/3ds/icon.png "$dist/GodotUV47r4.smdh"
3dsxtool --romfs=platform/3ds/romfs "--smdh=$dist/GodotUV47r4.smdh" \
    bin/godot.3ds.template_release.arm32.elf "$dist/GodotUV47r4.3dsx"
cp platform/3ds/romfs/Game.pck "$dist/"
if [[ "$(head -c 4 "$dist/GodotUV47r4.3dsx")" != "3DSX" ]]; then
    echo "Formato 3DSX inválido." >&2
    exit 1
fi
rm -- "$dist/GodotUV47r4.smdh"
printf 'Arquivos prontos em %s\n' "$dist"
bash "$project/tools/package-pue.sh" "$engine"
bash "$project/updater/build.sh"
