#!/bin/bash
# Only new, generated carts and host shims for the cart/SD directory trees.
set -euo pipefail
if [[ $# != 1 ]]; then echo "Usage: $0 NRIO_SOURCE" >&2; exit 2; fi
here=$(dirname "$(realpath "$0")")
root=$(realpath "$1")
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for key in ${!NC_@} ${!MELONDS_NCARD_@}; do unset "$key"; done
"$here/build.sh" "$root" "$out/build"
cd "$out"
unzip -p "$root/assets/starter.zip" DSYSTEM/SAVETYPE.SDB > starter
unzip -p "$root/assets/starter.zip" xmenu.dat > menu
for pages in 64 128; do
    PAGES=$pages MIB=128 "$here/../create.sh" "$pages" >/dev/null
    (
        cd "$pages"
        sha256sum nand.bin > base.sum
        mkdir -p cart:/DSYSTEM sd:
        cp ../menu cart:/DSYSTEM/XMENU.BAK
        ../build/banks nand.bin provision.ncs "$(cat id.txt)" ../starter provision
        sha256sum -c base.sum
    )
done
