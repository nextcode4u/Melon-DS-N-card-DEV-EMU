#!/bin/bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export PATH="${DEVKITARM:-/opt/devkitpro/devkitARM}/bin:${DEVKITPRO:-/opt/devkitpro}/tools/bin:$PATH"
arm-none-eabi-gcc -marm -mcpu=arm946e-s -Os -ffreestanding -nostdlib -Wl,-Ttext=0x02320100,--section-start=.start=0x02320020,-e,start arm9.c -o "$tmp/nine"
arm-none-eabi-objcopy -O binary "$tmp/nine" "$tmp/nine.bin"
arm-none-eabi-as -mcpu=arm7tdmi arm7.s -o "$tmp/seven"
arm-none-eabi-objcopy -O binary "$tmp/seven" "$tmp/seven.bin"
ndstool -c BootLab.nds -9 "$tmp/nine.bin" -r9 0x02320020 -e9 0x02320020 -7 "$tmp/seven.bin" -r7 0x03800000 -e7 0x03800000 -h 0x200
