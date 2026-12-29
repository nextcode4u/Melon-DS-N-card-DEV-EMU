#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
out=$(realpath -m "${1:-build-win}")
cxx=x86_64-w64-mingw32-g++-posix
cmake -S . -B "$out" -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 \
 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc-posix -DCMAKE_CXX_COMPILER="$cxx" \
 -DBUILD_QT_SDL=OFF -DENABLE_JIT=OFF -DENABLE_OGLRENDERER=OFF \
 -DENABLE_GDBSTUB=OFF -DENABLE_LTO_RELEASE=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build "$out" -j6
"$cxx" -O2 -DNDEBUG -DARCHITECTURE_x86_64=1 -std=c++17 -Isrc -I"$out/src" tools/ncard/win.cpp \
 "$out/src/libcore.a" "$out/src/teakra/src/libteakra.a" -static -s -lole32 -lcomctl32 -lwsock32 -lws2_32 -lgdi32 -o "$out/NCard.exe"
"$cxx" -std=c++17 -O2 -static -s tools/ncard/eevi-probe.cpp -o "$out/EeviProbe.exe"
cp tools/ncard/EEVICART.md "$out/"
for part in updater payload; do
    x86_64-w64-mingw32-gcc-posix -O2 -c "tools/ncard/format/$part.c" -o "$out/$part.o"
done
"$cxx" -std=c++17 -O2 -static -s tools/ncard/firmware.cpp src/NCard.cpp "$out/updater.o" "$out/payload.o" -o "$out/InstallLab.exe"
x86_64-w64-mingw32-gcc-posix -std=c11 -O2 -static -s -Itools/ncard/format tools/ncard/image.c tools/ncard/format/{runtime,payload}.c -o "$out/MakeCart.exe"

"$cxx" -std=c++17 -O2 -static -s tools/ncard/scenario.cpp src/NCard.cpp -o "$out/FaultLab.exe"
"$cxx" -std=c++17 -O2 -static -s tools/ncard/retail-save.cpp src/NCard.cpp -o "$out/RetailSave.exe"
"$cxx" -std=c++17 -O2 -static -s tools/ncard/map-check.cpp src/NCard.cpp -o "$out/MapCheck.exe"
tools/ncard/boot/build.sh
cp tools/ncard/boot/BootLab.nds "$out/"
sed 's/$/\r/' tools/ncard/Run-NCard.cmd > "$out/Run-NCard.cmd"
for script in Export-Dumps Run-EeviCart Direct-XuluDisk Trace-Boot Test-USB Run-DSi Run-1GiB Run-2GiB; do
    sed 's/$/\r/' "tools/ncard/$script.cmd" > "$out/$script.cmd"
done
