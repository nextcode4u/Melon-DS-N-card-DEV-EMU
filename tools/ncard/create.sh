#!/bin/bash
set -eu
# Create a brand-new disposable image directory; never change a dump.
out=$1; shift
mkdir -- "$out"
here=$(dirname "$(realpath "$0")")
src=${XULU_FORMAT:-$here/format}
cc -O2 -std=c11 -I"$src" "$here/image.c" "$src/runtime.c" "$src/payload.c" -o "$out/builder"
mib=${MIB:-256}; pages=${PAGES:-64}; cluster=${CLUSTER:-32}
detected_id=
if [[ -n ${NC_INFO:-} ]]; then
    "$out/builder" geometry "$NC_INFO" "${NC_MAIN:?Need NC_MAIN}" "${NC_SPARE:?Need NC_SPARE}" > "$out/geometry.txt"
    read -r mib pages detected_id < "$out/geometry.txt"
fi
export MTOOLS_SKIP_CHECK=1
"$out/builder" "$mib" "$pages" "$cluster" fat "$out/fat.bin"
mmd -i "$out/fat.bin" ::DSYSTEM ::Games
if [[ -n ${NC_MENU:-} ]]; then mcopy -i "$out/fat.bin" "$NC_MENU" ::xmenu.dat; fi
if [[ -n ${NC_CHEATS:-} ]]; then mcopy -i "$out/fat.bin" "$NC_CHEATS" ::DSYSTEM/usercheat.dat; fi
if [[ -n ${NC_BANKS:-} ]]; then
    mcopy -i "$out/fat.bin" "$NC_BANKS" ::DSYSTEM/XMENU.BAK
    python3 -c 'import struct,sys;sys.stdout.buffer.write(struct.pack("<4I",0xfeefab01,0x400000,0xfeefab02,0x440000))' > "$out/SAVETYPE.SDB"
    mcopy -i "$out/fat.bin" "$out/SAVETYPE.SDB" ::DSYSTEM/SAVETYPE.SDB
fi
for f; do mcopy -i "$out/fat.bin" "$f" ::Games/; done
mdir -i "$out/fat.bin" ::Games
"$out/builder" "$mib" "$pages" "$cluster" "$out/fat.bin" "$out/nand.bin"
case "$mib" in
    128) device=f1;; 256) device=da;; 512) device=dc;; 1024) device=d3;; 2048) device=d5;;
esac
if [[ $pages == 128 ]]; then high=25; else high=15; fi
printf '%s\n' "${detected_id:-0x${high}14${device}ec}" >"$out/id.txt"
printf 'Created %s/nand.bin and id.txt\n' "$out"
