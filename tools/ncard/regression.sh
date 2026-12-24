#!/bin/bash
# Disposable, no real NAND input. Supply the lab menu to require mirrored FAT.
set -euo pipefail
if [[ $# != 3 ]]; then echo "Usage: $0 NEW_DIRECTORY XMENU.DAT XuluDisk.nds"; exit 2; fi
here=$(dirname "$(realpath "$0")")
out=$(realpath -m "$1")
mkdir -- "$out"
"$here/test.sh"
for pages in 64 128; do
    export MIB=$((pages*2)) PAGES=$pages CLUSTER=32 NC_REMAP=$((pages==128))
    cart="$out/cart$pages"
    "$here/smoke.sh" "$cart" "$2" "$3"
    "$here/firmware.sh" "$cart" "$3" "$out/install$pages"
    MELONDS_NCARD_FAIL_PROGRAM=71 "$out/install$pages/install" "$cart/nand.bin" "$(cat "$cart/id.txt")" \
        "$out/retry$pages.ncs" "$3" "$out/retry$pages.nds"
    cmp "$3" "$out/retry$pages.nds"
    sha256sum -c "$cart/base.sha256"
    if [[ ${STRICT_FAT:-0} == 1 ]]; then
        fsck.fat -n "$cart/first.fat"
        fsck.fat -n "$cart/second.fat"
    fi
done
