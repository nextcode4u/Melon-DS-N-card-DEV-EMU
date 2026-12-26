#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
for part in runtime updater payload; do cc -O2 -c "format/$part.c" -o "$work/$part.o"; done
cc -x c -O2 -c format/format-native.inc -o "$work/native.o"
g++ -std=c++17 -O2 format-test.cpp ../../src/NCard.cpp "$work"/*.o -o "$work/format"
for n in 64 128; do
    MIB=128 PAGES=$n CLUSTER=32 ./create.sh "$work/cart$n" >/dev/null
    "$work/format" "$work/cart$n/nand.bin" "$(cat "$work/cart$n/id.txt")"
done
