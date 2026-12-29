#!/bin/bash
# Test MakeCart's own directory and link encoder, independently of mtools.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -std=c11 -O2 -Iformat image.c format/runtime.c format/payload.c -o "$tmp/build"
cd "$tmp"
unset NC_INFO NC_MAIN NC_SPARE NC_BANK_WINDOW NC_BLOCK0 NC_REMAP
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
