#!/bin/bash
set -eu
if [[ $# != 3 ]]; then echo 'Usage: firmware.sh SYNTHETIC_IMAGE XuluDisk.nds NEW_DIRECTORY'; exit 2; fi
here=$(dirname "$(realpath "$0")")
mkdir -- "$3"
cc -O2 -c "$here/format/updater.c" -o "$3/updater.o"
cc -O2 -c "$here/format/payload.c" -o "$3/payload.o"
g++ -O2 -std=c++17 "$here/firmware.cpp" "$here/../../src/NCard.cpp" "$3/updater.o" "$3/payload.o" -o "$3/install"
"$3/install" "$1/nand.bin" "$(cat "$1/id.txt")" "$3/test.ncs" "$2" "$3/readback.nds"
cmp "$2" "$3/readback.nds"
