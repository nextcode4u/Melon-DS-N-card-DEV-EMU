#!/bin/bash
# Use an isolated copy of the initial journal. The NAND base is read-only.
set -euo pipefail
if [[ $# != 4 ]]; then
    echo "Usage: $0 NRIO_SOURCE NEW_SYNTHETIC_CART SAVE_512K NEW_RESULTS_DIRECTORY" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
cart=$(realpath "$2")
save=$(realpath "$3")
work=$(realpath -m "$4")
[[ $(stat -c%s "$save") == 524288 && -s "$cart/changes.ncs" && -s "$cart/SAVETYPE.SDB" ]]
mkdir -- "$work"
"$here/build.sh" "$1" "$work/build"
mkdir -p "$work/sd:" "$work/cart:/DSYSTEM"
cp "$cart/SAVETYPE.SDB" "$work/cart:/DSYSTEM/savetype.sdb"
export MTOOLS_SKIP_CHECK=1
mcopy -i "$cart/fat.bin" ::DSYSTEM/XMENU.BAK "$work/cart:/DSYSTEM/XMENU.BAK"
id=$(cat "$cart/id.txt")
cd "$work"
cp "$cart/changes.ncs" seed.ncs
./build/banks "$cart/nand.bin" seed.ncs "$id" "$save" seed
# Keep each trial's registry, scratch files, SD backup and NAND overlay separate.
pages=$(( (id & 0x20000000) ? 128 : 64 ))
for fault in "BAD_BLOCK=$((0x480000 / 2048 / pages))" "WEAK_PAGE=2367" \
             "FAIL_PROGRAM=384" "FAIL_ERASE=2" "WEAR_LIMIT=1"; do
    (
        echo "Testing $fault"
        mkdir "$fault"
        cp -r cart: sd: seed.ncs "$fault/"
        cd "$fault"
        env "MELONDS_NCARD_$fault" ../build/banks "$cart/nand.bin" seed.ncs "$id" "$save" reject
        cmp "$cart/SAVETYPE.SDB" cart:/DSYSTEM/savetype.sdb
        cmp "$cart/SAVETYPE.SDB" sd:/BANK000/ORIGINAL.SDB
        tail -c 262144 "$save" | cmp - sd:/BANK000/RECOVER.BIN
    )
done
cp seed.ncs migration.ncs
./build/banks "$cart/nand.bin" migration.ncs "$id" "$save" move
cmp "$cart/SAVETYPE.SDB" sd:/BANK000/ORIGINAL.SDB
tail -c 262144 "$save" | cmp - sd:/BANK000/RECOVER.BIN
