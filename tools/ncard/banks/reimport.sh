#!/bin/bash
# Reconstruct a separate synthetic test fixture from a completed host migration.
set -eu
here=$(dirname "$(realpath "$0")")
src=$(realpath "$1")
work=$(realpath "$2")
out=$(realpath -m "$3")
mkdir -- "$out"
cp "$src/id.txt" "$out/"
cp --reflink=auto "$src/fat.bin" "$out/"
export MTOOLS_SKIP_CHECK=1
mcopy -o -i "$out/fat.bin" "$work/cart:/DSYSTEM/savetype.sdb" ::DSYSTEM/SAVETYPE.SDB
mcopy -i "$out/fat.bin" ::DSYSTEM/SAVETYPE.SDB - | cmp - "$work/cart:/DSYSTEM/savetype.sdb"
cc -O2 -std=c11 -I"$here/../format" "$here/../image.c" "$here/../format/runtime.c" "$here/../format/payload.c" -o "$out/builder"
NC_BANK_WINDOW="$work/moved.raw" "$out/builder" "${MIB:-256}" "${PAGES:-128}" "${CLUSTER:-32}" "$out/fat.bin" "$out/nand.bin"
"$here/../firmware.sh" "$out" "$4" "$out/installation"
mv "$out/installation/test.ncs" "$out/changes.ncs"
