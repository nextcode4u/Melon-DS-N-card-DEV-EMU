#!/bin/bash
set -eu
here=$(dirname "$(realpath "$0")")
rom=$(realpath "$1")
cd "$here"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
for part in updater payload; do cc -O2 -c format/$part.c -o "$out/$part.o"; done
g++ -std=c++17 -O2 powercuts.cpp ../../src/NCard.cpp "$out/"*.o -o "$out/check"
for pages in 64 128; do
    MIB=128 PAGES=$pages CLUSTER=32 ./create.sh "$out/cart$pages" >/dev/null
    if ! "$out/check" "$out/cart$pages/nand.bin" "$(cat "$out/cart$pages/id.txt")" "$rom" 2>"$out/log"; then
        tail -10 "$out/log" >&2
        exit 1
    fi
done
