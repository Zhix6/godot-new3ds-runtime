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
arena_applied=false
if git apply --reverse --check "$project/tools/godot-parser-arena.patch" 2>/dev/null; then
    arena_applied=true
fi
apply_patch_once() {
    local patch="$project/tools/godot-$1.patch"
    # The arena adds includes beside the lazy-type patch's include hunk.
    if $arena_applied && [[ "$1" == lazy-types ]]; then
        return
    fi
    if ! git apply --reverse --check "$patch" 2>/dev/null; then
        git apply "$patch"
    fi
}
apply_patch_once file-logger
# compact-boot changes context in both preceding patches. Accept clean
# engine trees, the previous release and already updated builds.
# lazy-types replaces the parser entry point modified by start-performance.
if ! $arena_applied && ! git apply --reverse --check "$project/tools/godot-lazy-types.patch" 2>/dev/null &&
   ! git apply --reverse --check "$project/tools/godot-start-performance.patch" 2>/dev/null; then
    if ! git apply --reverse --check "$project/tools/godot-compact-boot.patch" 2>/dev/null; then
        apply_patch_once tokenizer
        apply_patch_once pack-memory
        apply_patch_once compact-boot
    fi
    apply_patch_once start-performance
fi
apply_patch_once offline-boot
apply_patch_once slim-parser
apply_patch_once lazy-types
apply_patch_once overflow
apply_patch_once entropy
apply_patch_once defer-textures
apply_patch_once parser-arena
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
