#!/bin/bash
# Optional standalone Windows service build. Use the Windows core from windows.sh.
set -eu
cd "$(dirname "$0")/../.."
b=$(realpath "${1:-build-win}")
cxx=x86_64-w64-mingw32-g++-posix
"$cxx" -std=c++17 -O2 -DNDEBUG -DARCHITECTURE_x86_64=1 -DNCARD_EEVI_SERVICE \
    -Isrc -I"$b/src" tools/ncard/win.cpp src/NCard.cpp \
    "$b/src/libcore.a" "$b/src/teakra/src/libteakra.a" \
    -static -s -lole32 -lcomctl32 -lwsock32 -lws2_32 -lgdi32 -o "$b/NCard-Service.exe"
cp tools/ncard/SERVICE.md "$b/"
