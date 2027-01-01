#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
truncate -s $((65536*2112)) "$tmp/base"
g++ -std=c++17 -Wall -Wextra -Werror -O2 retail-test.cpp ../../src/NCard.cpp -o "$tmp/test"
"$tmp/test" "$tmp/base" "$tmp/log"

# The first record of the disposable fixture follows its valid NCD1 header.
# Use a fresh journal so the transfer never overwrites a live game's save.
g++ -std=c++17 -Wall -Wextra -Werror -O2 retail-save.cpp ../../src/NCard.cpp -o "$tmp/save"
mkdir "$tmp/source" "$tmp/target"
for dir in source target; do
    ln -s "$tmp/base" "$tmp/$dir/nand.bin"
    echo 0x1514f1ec > "$tmp/$dir/id.txt"
done
head -c16 "$tmp/logUXBP" > "$tmp/source/changes.ncs"
truncate -s 8388608 "$tmp/input.sav"
printf 'Lab20' | dd of="$tmp/input.sav" conv=notrunc status=none
refuse() {
    if "$@"; then echo "Unexpected success" >&2; exit 1; fi
}
refuse "$tmp/save" import "$tmp/source" UORP "$tmp/input.sav" "$tmp/wrong.ncs"
"$tmp/save" import "$tmp/source" UXBP "$tmp/input.sav" "$tmp/target/changes.ncs"
refuse "$tmp/save" import "$tmp/source" UXBP "$tmp/input.sav" "$tmp/target/changes.ncs"
refuse "$tmp/save" import "$tmp/target" UXBP "$tmp/input.sav" "$tmp/duplicate.ncs"
"$tmp/save" export "$tmp/target" UXBP "$tmp/out.sav"
refuse "$tmp/save" export "$tmp/target" UXBP "$tmp/input.sav"
cmp -n $((8388608-131072)) "$tmp/input.sav" "$tmp/out.sav"
test "$(wc -c < "$tmp/source/changes.ncs")" = 16
test ! -e "$tmp/wrong.ncs" && test ! -e "$tmp/duplicate.ncs" || exit 1
echo 'PASS offline NAND transfer, protected tail exclusion, size checks and overwrite refusal'

# Refuse an existing staging file even if the requested output is absent.
printf 'keep' > "$tmp/incomplete.ncs.part"
refuse "$tmp/save" import "$tmp/source" UXBP "$tmp/input.sav" "$tmp/incomplete.ncs"
test ! -e "$tmp/incomplete.ncs"
test "$(cat "$tmp/incomplete.ncs.part")" = keep
# Simulate storage exhaustion after creation but before full verification.
(
    trap '' XFSZ
    ulimit -f 128
    refuse "$tmp/save" import "$tmp/source" UXBP "$tmp/input.sav" "$tmp/short.ncs"
    refuse "$tmp/save" export "$tmp/target" UXBP "$tmp/short.sav"
)
for name in short.ncs short.sav; do
    test ! -e "$tmp/$name" && test ! -e "$tmp/$name.part" || exit 1
done
echo 'PASS interrupted NAND transfer, stale staging preservation and no partial publication'
