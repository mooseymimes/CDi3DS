#!/usr/bin/env bash
# run.sh DISC BIOS|- PICTURES "SCRIPT" FOLDER EVERY: builds the PC test and runs it (see run.c)
# for example, to the menu:  tests/run.sh faces.bin cdi.rom 3000 "300:s 306: 1150:s 1156: 2700:s 2706:" /tmp/pictures 100
set -euo pipefail
[ $# -eq 6 ] || { sed -n "2,3p" "$0"; exit 1; }
here=$(cd "$(dirname "$0")" && pwd); mkdir -p "$here/../build" "$5"
gcc -O2 -std=gnu11 -Wall -Wno-misleading-indentation -Wno-parentheses -Wno-unused -Wno-unused-function -fno-strict-aliasing -o "$here/../build/run" "$here/run.c" -lm
exec "$here/../build/run" "$@"
