#!/bin/bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra -Werror -o "$tmp/test" test.cpp ../../src/NCard.cpp
for p in 64 128; do
    MIB=128 PAGES=$p CLUSTER=$((p/2)) ./create.sh "$tmp/cart$p"
    id=$((p==128?0x2514f1ec:0x1514f1ec))
    "$tmp/test" "$tmp/cart$p/nand.bin" "$id" "$tmp/changes$p"
done
# Use sparse files to test the actual capacity checks without filling a disk.
truncate -s $((1048576*2112)) "$tmp/large.bin"
truncate -s $((524288*2112)) "$tmp/sunny.bin"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -o "$tmp/profiles" profiles.cpp ../../src/NCard.cpp
"$tmp/profiles" "$tmp/large.bin" "$tmp/sunny.bin"
bash "$PWD/retail-test.sh"
python3 trace-test.py
python3 map-report-test.py
bash map-check-test.sh
g++ -std=c++17 -O2 -Wall -Wextra -Werror -o "$tmp/eevi-test" eevi-test.cpp ../../src/NCard.cpp
g++ -std=c++17 -O2 -Wall -Wextra -Werror -o "$tmp/eevi-scratch" -DNCARD_EEVI_SCRATCH eevi-scratch.cpp ../../src/NCard.cpp
g++ -std=c++17 -O2 -Wall -Wextra -Werror -DNCARD_EEVI_SERVICE eevi-service-test.cpp ../../src/NCard.cpp -o "$tmp/eevi-service"
python3 eevi-test.py "$tmp/eevi-test" "$tmp/eevi-scratch" "$tmp/eevi-service"
g++ -std=c++17 -O2 -Wall -Wextra -Werror -DNCARD_EEVI_SERVICE -I../../src eevi-battery-test.cpp -o "$tmp/battery"
(cd "$tmp"; ./battery)
cc -O2 -c ../../src/sha1/sha1.c -o "$tmp/sha1.o"
g++ -std=c++17 -O2 -Wall -Wextra -Werror twl-hash.cpp "$tmp/sha1.o" -o "$tmp/twl-hash"
"$tmp/twl-hash"

python3 -B test-library-boot.py
python3 -B test-diagnose.py
