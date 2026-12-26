#!/bin/bash
set -eu
cd "$(dirname "$0")"
dkp=${DEVKITPRO:-/opt/devkitpro}
ports="$dkp/portlibs/3ds"
out=../dist/3ds/PUEUpdater
mkdir -p "$out"
temp=$(mktemp -d)
trap 'rm -f "$temp/trust.h" "$temp/updater.elf" "$temp/title.smdh"; rmdir "$temp"' EXIT
src=../overlay/platform/3ds/updater
python3 "$src/trust.py" > "$temp/trust.h"
"$dkp/devkitARM/bin/arm-none-eabi-gcc" -std=gnu11 -Wall -Wextra -Werror -O2 \
    -march=armv6k -mtune=mpcore -mfloat-abi=hard -mfpu=vfp -mtp=soft \
    -D__3DS__ -DCURL_STATICLIB -ffunction-sections -fdata-sections \
    -I"$temp" -I"$ports/include" -I"$dkp/libctru/include" "$src/main.c" \
    -specs=3dsx.specs -Wl,--gc-sections -L"$ports/lib" -L"$dkp/libctru/lib" \
    -lcurl -ljansson -lmbedtls -lmbedx509 -lmbedcrypto -lz -lctru -lm -o "$temp/updater.elf"
"$dkp/tools/bin/smdhtool" --create "PUE Updater" "Atualizar pacote do PUE via Wi-Fi" "PUE 3DS experimental" "$dkp/libctru/default_icon.png" "$temp/title.smdh"
"$dkp/tools/bin/3dsxtool" "$temp/updater.elf" "$out/PUEUpdater.3dsx" --smdh="$temp/title.smdh"
