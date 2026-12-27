#!/bin/bash
# Test the real DS launcher and DLDI through the emulated gamecard bus.
set -euo pipefail
here=$(dirname "$(realpath "$0")")
if [[ $# != 3 ]]; then echo "Usage: $0 NEW_DIRECTORY XMENU.DAT XULUDISK.NDS" >&2; exit 2; fi
dir=$(realpath -m "$1")
menu=$(realpath "$2")
disk=$(realpath "$3")
export MIB=${MIB:-128} PAGES=${PAGES:-64} CLUSTER=${CLUSTER:-32} NC_MENU=$menu
unset NC_BANKS VOLATILE MELONDS_NCARD_FAIL_ERASE MELONDS_NCARD_FAIL_PROGRAM
launcher=$disk
if [[ ${COLD_BOOT:-0} == 1 ]]; then
    PREPARE_ONLY=1 "$here/power.sh" "$dir" "$menu" "$disk" "$disk"
    launcher=@power
else
    "$here/create.sh" "$dir" "$disk"
fi
sha256sum "$dir/nand.bin" > "$dir/base.sha256"
export MELONDS_NCARD_TRACE=1 SDL_AUDIODRIVER=dummy QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1
g++ -std=c++17 -O2 "$here/export.cpp" "$here/../../src/NCard.cpp" -o "$dir/export"
for pass in first second; do
    xvfb-run -a -s '-screen 0 680x620x24' bash -eu -c '
        "$1/run.sh" "$2" "$3" >"$2/$4.log" 2>&1 &
        pid=$!
        # Reap the guest before the next process opens its locked cartridge journal.
        trap "kill $pid 2>/dev/null || true; wait $pid 2>/dev/null || true" EXIT
        # Both XuluDisk and XuluMenu send the browser setup on cold boot.
        for ((i=0;i<600;i++)); do
            if [[ $(grep -c "c1 10cf0000" "$2/$4.log" || :) -ge 2 ]] && grep -q "NCard: frame 300 " "$2/$4.log"; then break; fi
            kill -0 "$pid"
            sleep .25
        done
        [[ $i -lt 600 ]]
        sleep 1
        win=$(xdotool search --onlyvisible --name melonDS|head -1)
        xdotool windowfocus "$win"; sleep 1
        for key in Down a Down; do
            xdotool keydown "$key"; sleep .18; xdotool keyup "$key"; sleep 1
        done
        if [[ $4 == first ]]; then
            xdotool keydown y; sleep .18; xdotool keyup y; sleep 3
        fi
        import -window "$win" "$2/$4.png"
    ' _ "$here" "$dir" "$launcher" "$pass"
    if [[ $launcher == @power ]]; then grep -q "active map 00008000" "$dir/$pass.log"; fi
    "$dir/export" "$dir/nand.bin" "$(cat "$dir/id.txt")" "$dir/changes.ncs" "$dir/$pass.fat"
    mcopy -i "$dir/$pass.fat" ::DSYSTEM/XULU.LST - > "$dir/$pass.lst"
    grep -iFx "Favorite=fat:/Games/$(basename "$disk")" "$dir/$pass.lst"
done
sha256sum -c "$dir/base.sha256"
cmp "$dir/first.lst" "$dir/second.lst"
echo "PASS XuluDisk -> XuluMenu -> favorite -> cold reboot, original image unchanged"
