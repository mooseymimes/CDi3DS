#!/usr/bin/env bash
# Builds cdi3ds.3dsx. Needs devkitARM, libctru, citro3d and the 3DS tools of devkitPro (the group 3ds-dev).
#   DEVKITPRO  where devkitPro is (/opt/devkitpro)      BUILD  folder for what is made on the way (./build)
#   OUT        the finished file (./cdi3ds.3dsx)        EXTRA  more options for the compiler; -DLOG writes a log to the SD card
set -euo pipefail
cd "$(dirname "$0")"
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
export PATH=$DEVKITPRO/tools/bin:$DEVKITPRO/devkitARM/bin:$PATH
for t in arm-none-eabi-gcc picasso bin2s smdhtool 3dsxtool; do command -v $t > /dev/null || { echo "$t is missing: is devkitPro in $DEVKITPRO, with the group 3ds-dev?" >&2; exit 1; }; done
O=${BUILD:-build}; OUT=${OUT:-cdi3ds.3dsx}; mkdir -p "$O"; O=$(cd "$O" && pwd)
arch="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
flags="$arch -O2 -ffast-math -ffunction-sections -std=gnu11 -Wall -Wno-misleading-indentation -D__3DS__ ${EXTRA:-}"

picasso -o "$O/picture.shbin" shaders/picture.v.pica
(cd "$O" && bin2s -a 4 -H picture_shbin.h picture.shbin > picture.s)
arm-none-eabi-gcc $arch -c "$O/picture.s" -o "$O/picture.shbin.o"
objs=("$O/picture.shbin.o"); jobs_=()
for c in main ui cover pipe machine; do
	more=; [ $c = machine ] && more="-fno-strict-aliasing -Wno-parentheses -Wno-unused"
	arm-none-eabi-gcc $flags $more -I"$O" -I"$DEVKITPRO/libctru/include" -c source/$c.c -o "$O/$c.o" & jobs_+=($!); objs+=("$O/$c.o")
done
for j in "${jobs_[@]}"; do wait "$j"; done
# --wrap: see source/pipe.c
arm-none-eabi-gcc $arch -specs=3dsx.specs -Wl,--gc-sections,--wrap=gxCmdQueueWait,--wrap=gxCmdQueueStop,--wrap=gxCmdQueueRun "${objs[@]}" -L"$DEVKITPRO/libctru/lib" -lcitro3d -lctru -lm -o "$O/cdi3ds.elf"
smdhtool --create "CDi3DS" "Two CD-i games, from your own discs" "cdi3ds" icon.png "$O/cdi3ds.smdh"
3dsxtool "$O/cdi3ds.elf" "$OUT" --smdh="$O/cdi3ds.smdh"
ls -l "$OUT"
