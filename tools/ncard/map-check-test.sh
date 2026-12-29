#!/bin/bash
# Check both relocated upper entries with a sparse, synthetic virtual cart.
set -euo pipefail
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/open.cpp" <<'CPP'
#include "NCard.h"
#include <cstdlib>
int main(int argc,char** argv) {
    return !(argc==4 && melonDS::NDSCart::NCard::Open(argv[1],std::strtoul(argv[3],nullptr,0),argv[2]));
}
CPP
g++ -std=c++17 -Wall -Wextra -Werror -O2 -I../../src -c ../../src/NCard.cpp -o "$tmp/cart.o"
g++ -std=c++17 -I../../src "$tmp/open.cpp" "$tmp/cart.o" -o "$tmp/open"
g++ -std=c++17 -Wall -Wextra -Werror map-check.cpp "$tmp/cart.o" -o "$tmp/check"
cd "$tmp"
echo 0x1514f1ec >id.txt
python3 - <<'PY'
from struct import pack_into
from zlib import crc32
index=bytearray(16384)
payload=bytearray()
chunks=[2,16383,16384,16385,16386]
pack_into('<4sIII',index,0,b'XOV1',0x20000000,len(chunks),crc32(bytes(512)))
with open('nand.bin','wb') as f:
    f.truncate(65536*2112)
    def write(at,data):
        f.seek(at//2048*2112+at%2048)
        f.write(data)
    for i,key in enumerate(chunks):
        bank,local=divmod(key,16384)
        if bank and local<2: local+=16382
        pos=0x800000+16384*i
        write(0x300000+0x40000*bank+4*local,pos.to_bytes(4,'little'))
        page=bytes([i+1])*2048
        for j in range(8):write(pos+j*2048,page)
        payload.extend(page*8)
        pack_into('<III',index,16+12*i,key,crc32(bytes(16384)),crc32(page*8))
pack_into('<I',index,16380,crc32(index[:-4]))
with open('fixture.XOV','wb') as f:f.write(index+payload)
PY
./open nand.bin changes.ncs "$(cat id.txt)"
cp changes.ncs before
./check . fixture.XOV 300000 340000
if ./check . fixture.XOV 300000 300000; then exit 1; fi
if ./check . fixture.XOV 300000 380000; then exit 1; fi
printf 'x' | dd of=fixture.XOV conv=notrunc seek=98303 bs=1 status=none
if ./check . fixture.XOV 300000 340000; then exit 1; fi
cmp before changes.ncs
echo 'PASS rejected slot collision, wrong upper map and damaged last sector without changing the journal'

# Both address zero and the final chunk read as zeros on this sparse image.
mkdir linker
cd linker
echo 0x2555d5ec >id.txt
truncate -s $((1048576*2112)) nand.bin
python3 - <<'PY'
from struct import pack_into
from zlib import crc32
index=bytearray(16384)
pack_into('<4sIII',index,0,b'XOV1',0x10000,1,crc32(bytes(512)))
pack_into('<III',index,16,2,0,crc32(bytes(16384)))
pack_into('<I',index,16380,crc32(index[:-4]))
with open('blank.XOV','wb') as f:f.write(index+bytes(16384))
PY
../open nand.bin changes.ncs "$(cat id.txt)"
if ../check . blank.XOV 300000; then exit 1; fi
printf '\xff\xff\xff\xff' | dd of=nand.bin conv=notrunc seek=$((0x300000/2048*2112+8)) bs=1 status=none
if ../check . blank.XOV 300000; then exit 1; fi
echo 'PASS rejected zero and erased entries even when data matches'
