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

# An erased save still has an identity. A sparse import keeps the first
# page, the last writable byte and any earlier titles in the same journal.
for spec in UXBP:8 UORP:16 UORE:16 UORJ:16 AXBJ:8 USKV:64; do
    code=${spec%:*}
    bytes=$((${spec#*:}*1024*1024))
    dir="$tmp/$code"
    mkdir "$dir"
    ln -s "$tmp/base" "$dir/nand.bin"
    cp "$tmp/source/id.txt" "$dir/"
    python3 - "$tmp/blank.sav" "$bytes" "$code" <<'PY'
import sys
with open(sys.argv[1],'wb') as f:
    for _ in range(int(sys.argv[2])//1048576):
        f.write(b'\xff'*1048576)
    if sys.argv[3]!='UXBP':
        f.seek(-131073,2)
        f.write(b'K')
PY
    prev=${prev:-$tmp/source}
    old=$(wc -c < "$prev/changes.ncs")
    "$tmp/save" import "$prev" "$code" "$tmp/blank.sav" "$dir/changes.ncs"
    growth=$(( $(wc -c < "$dir/changes.ncs") - old ))
    test "$growth" -gt 0 && test "$growth" -le 4248 || exit 1
    "$tmp/save" export "$dir" "$code" "$dir/check.sav"
    cmp -n $((bytes-131072)) "$tmp/blank.sav" "$dir/check.sav"
    echo "PASS $code sparse import: $growth journal bytes"
    prev=$dir
done
"$tmp/save" export "$prev" UXBP "$tmp/again.sav"
cmp "$tmp/UXBP/check.sav" "$tmp/again.sav"
refuse "$tmp/save" import "$prev" UXBP "$tmp/again.sav" "$tmp/replaced.ncs"
echo 'PASS six saves coexist and an erased save survives reopening'
