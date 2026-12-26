#!/bin/bash
set -eu
here=$(dirname "$(realpath "$0")")
root=$(realpath "$1")
out=$(realpath -m "$2")
mkdir -p "$out"
cd "$root"
for src in "$here/replay.c" arm9/source/diagnostics/{bank-files,bank-setup}.c XuluMenu/arm9/source/native/{banked,bank-patch}.c arm9/source/udisk/payload.c; do
    cc -std=gnu11 -O2 -Iarm9/source -Itests -DNRIO_BANK_REPLACE -DNRIO_BANK_SETUP -DXULU_BANK_ROOT='"cart:/DSYSTEM/"' \
        -ffunction-sections -c "$src" -o "$out/$(basename "$src").o"
done
g++ -std=c++17 -O2 "$here/slot.cpp" "$here/../../../src/NCard.cpp" "$out/"{replay,bank-files,bank-setup,banked,bank-patch,payload}.c.o -Wl,--gc-sections,--wrap=rename -lz -o "$out/banks"
