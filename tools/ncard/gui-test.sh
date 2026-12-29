#!/usr/bin/env bash
# Test the integrated workers using only a disposable virtual cartridge.
set -eu
exe=$(realpath "${1:?Pass the melonDS executable}")
payload=$(realpath "${2:?Pass the N-Card payload directory}")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
cd "$work"
cp "$payload"/{xmenu.dat,XuluDisk.nds} .
tool() { "$exe" --ncard-tool "$@"; }
id=2514f1ec
echo "0x$id" >id.txt
tool image 128 128 32 fat fat.bin xmenu.dat
tool image 128 128 32 fat.bin nand.bin
tool install nand.bin "0x$id" changes.ncs XuluDisk.nds readback.nds
cmp XuluDisk.nds readback.nds
tool fault . decay 2 123
tool export nand.bin "0x$id" changes.ncs out.img
fsck.fat -n out.img
mcopy -i out.img ::xmenu.dat extracted.dat
cmp xmenu.dat extracted.dat
tool import "$id" nand.bin 'Imported cart'
if tool import "$id" nand.bin 'Imported cart'; then exit 1; fi
cmp nand.bin 'Imported cart/nand.bin'
python3 - <<'PY'
with open('nand.bin','rb') as src, open('main','wb') as main, open('spare','wb') as spare:
    while page := src.read(2112):
        main.write(page[:2048])
        spare.write(page[2048:])
PY
if tool import "$id" main split; then exit 1; fi
if tool import "$id" main split id.txt; then exit 1; fi
tool import "$id" main split spare
cmp nand.bin split/nand.bin
echo "N-Card worker tests passed"
