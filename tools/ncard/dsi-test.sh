#!/bin/bash
# Exercise native DSi drivers on new images only. The SD and N-Card are separate.
set -euo pipefail
if [[ $# != 5 ]];then
    echo "Usage: $0 NEW_FOLDER xmenu.dat XuluDisk.nds xulumenu.dsi nrioTool.nds" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
cart=$(realpath -m "$1")
for key in ${!MELONDS_NCARD_@} ${!NC_@}; do unset "$key";done
unset VOLATILE
disk=$(realpath "$3")
export NC_MENU=$(realpath "$2") MIB=128 PAGES=64 CLUSTER=32 PREPARE_ONLY=1
"$here/power.sh" "$cart" "$NC_MENU" "$disk" "$disk"
sha256sum "$cart/nand.bin" > "$cart/base.sha256"
export SDL_AUDIODRIVER=dummy QT_QPA_PLATFORM=xcb MELONDS_NCARD_TRACE=1 LIBGL_ALWAYS_SOFTWARE=1
g++ -std=c++17 -O2 "$here/export.cpp" "$here/../../src/NCard.cpp" -o "$cart/export"
for stage in favorite restart report;do
    app=$4
    if [[ $stage == report ]];then
        app=$5
        sha256sum "$cart/changes.ncs" >"$cart/report.sha256"
    fi
    xvfb-run -a bash -eu -c '
        "$1/dsi.sh" "$2" "$3" >"$2/$4.log" 2>&1 &
        pid=$!
        # Reap the guest before the next process opens its locked cartridge journal.
        trap "kill -KILL $pid 2>/dev/null || true; wait $pid 2>/dev/null || true" EXIT
        wait_frame(){
            for i in {1..600}; do
                if grep -qs "NCard: frame $1 " "$2"; then return 0;fi
                kill -0 "$pid"
                sleep .2
            done
            return 1
        }
        wait_frame 300 "$2/$4.log"
        win=$(xdotool search --onlyvisible --name melonDS|head -1)
        xdotool windowfocus "$win"; sleep .5
        if [[ $4 == report ]];then keys="a"; else keys="Down a Down";fi
        if [[ $4 == favorite ]];then keys="$keys y";fi
        for key in $keys;do
            xdotool keydown "$key"; sleep .16; xdotool keyup "$key";sleep 1
        done
        wait_frame 780 "$2/$4.log"
        import -window "$win" "$2/$4.png"
    ' _ "$here" "$cart" "$(realpath "$app")" "$stage"
    log="$cart/$stage.log"
    grep -q 'native DSi direct boot' "$log"
    grep -q 'c1 10430000' "$log"
    if grep -Eq 'NCard: (early NAND|unhandled)|data abort|prefetch abort' "$log";then exit 1;fi
    if [[ $stage == report ]];then
        sha256sum -c "$cart/report.sha256"
        offset=$(python3 - "$cart/dsi-lab.img" <<'PY'
import sys
with open(sys.argv[1],'rb') as f:
    mbr=f.read(512)
assert mbr[510:]==b'\x55\xaa'
print(int.from_bytes(mbr[454:458],'little')*512)
PY
)
        mcopy -i "$cart/dsi-lab.img@@$offset" ::nrioFiles/CHECK-CART.TXT - >"$cart/check.txt"
        grep -i 'ID 1514F1EC' "$cart/check.txt"
        grep -i 'FAT mounted read only' "$cart/check.txt"
        grep -i 'Last ROM init: OK' "$cart/check.txt"
        echo 'PASS nrioTool wrote its report to SD with unchanged cart overlay'
    else
        "$cart/export" "$cart/nand.bin" "$(cat "$cart/id.txt")" "$cart/changes.ncs" "$cart/$stage.img"
        fsck.fat -n "$cart/$stage.img"
        mcopy -i "$cart/$stage.img" ::DSYSTEM/XULU.LST - >"$cart/$stage.lst"
        grep -ixF "Favorite=fat:/Games/$(basename "$disk")" "$cart/$stage.lst"
    fi
done
cmp "$cart/favorite.lst" "$cart/restart.lst"
sha256sum -c "$cart/base.sha256"
echo 'PASS DSi direct boot, cart writes, cold persistence, filesystem consistency and SD isolation'
