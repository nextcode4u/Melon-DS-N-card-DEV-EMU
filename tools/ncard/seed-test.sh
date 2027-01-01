#!/bin/bash
# Test MakeCart's own directory and link encoder, independently of mtools.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -O2 -Iformat image.c format/runtime.c format/payload.c -o "$tmp/build"
cd "$tmp"
unset NC_INFO NC_MAIN NC_SPARE NC_BANK_PAIR NC_BANK_WINDOW NC_BLOCK0 NC_REMAP
export NC_BANKS=stock.bin NC_CHEATS=codes.dat
python3 - <<'PY'
from pathlib import Path
for i,name in enumerate(('menu.bin','stock.bin','codes.dat','ODD.NDS','EVEN.NDS')):
    Path(name).write_bytes(bytes(range(256))*(129+128*i)+b'end')
Path('ODD.4MB').touch()
PY
for spec in '128 64' '256 128';do
    read -r mib pages <<<"$spec"
    img="$mib.img"
    ./build "$mib" "$pages" 64 fat "$mib-large.img"
    fsck.fat -n "$mib-large.img"
    ./build "$mib" "$pages" 32 fat "$img" menu.bin ODD.NDS EVEN.NDS ODD.4MB
    fsck.fat -n "$img"
    for pair in 'menu.bin XMENU.DAT' 'stock.bin DSYSTEM/XMENU.BAK' 'codes.dat DSYSTEM/USRCHEAT.DAT' 'ODD.NDS ODD.NDS' 'EVEN.NDS EVEN.NDS' 'ODD.4MB ODD.4MB';do
        read -r original entry <<<"$pair"
        mcopy -i "$img" "::$entry" - | cmp "$original" -
    done
    python3 - "$img" "$mib" <<'PY'
import sys
with open(sys.argv[1],'rb') as f:
    b=f.read(512)
    assert b[54:59]==(b'FAT12' if sys.argv[2]=='128' else b'FAT16')
    f.seek(int.from_bytes(b[14:16],'little')*512)
    size=int.from_bytes(b[22:24],'little')*512
    assert size and f.read(size)==f.read(size)
PY
done
echo 'PASS FAT12 and FAT16 mirrors, odd/even chains, optional inputs and empty marker'

for pair in "0,1" "3,5" "7,0"; do
    export NC_BANK_PAIR=$pair
    ./build bank-records "$pair.sdb"
    for pages in 64 128; do
        ./build 128 "$pages" 32 fat "$pair-$pages.img" menu.bin
        mcopy -i "$pair-$pages.img" ::DSYSTEM/SAVETYPE.SDB - | cmp "$pair.sdb" -
        ./build 128 "$pages" 32 "$pair-$pages.img" "$pair-$pages.bin"
        python3 - "$pair" "$pages" <<'PY'
from pathlib import Path
import struct,sys
pair,pages=sys.argv[1:]
a,b=map(int,pair.split(','))
assert struct.unpack('<4I',Path(pair+'.sdb').read_bytes())==(0xfeefab01,0x400000+(a<<18),0xfeefab02,0x400000+(b<<18))
with open(pair+'-'+pages+'.bin','rb') as f:
    f.seek(2048*2112)
    for i in range(8):
        for _ in range(128):
            page=f.read(2112)
            assert len(page)==2112
            assert (page[2048:2052]==b'\x55\xaa\x55\xaa')==(i in (a,b))
            if i not in (a,b):assert page==b'\xff'*2112
PY
        rm -- "$pair-$pages.img" "$pair-$pages.bin"
    done
done
for pair in "0,0" "8,3" "1,2x" "3" ""; do
    if NC_BANK_PAIR="$pair" ./build bank-records invalid.sdb; then exit 1; fi
    test ! -e invalid.sdb
done
echo 'PASS default, separated, reversed and invalid bank registrations on both geometries'
