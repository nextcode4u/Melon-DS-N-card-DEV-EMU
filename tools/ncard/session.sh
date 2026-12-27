#!/bin/bash
# Real Linux guest integration tests against a disposable, synthetic volume.
set -euo pipefail
if [[ $# != 3 ]]; then
    echo "Usage: $0 NEW_DIRECTORY xmenu.dat XuluDisk.nds" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
dir=$(realpath -m "$1")
disk=$(realpath "$3")
export NC_MENU=$(realpath "$2") MIB=128 PAGES=64 CLUSTER=32
unset NC_INFO NC_MAIN NC_SPARE NC_BANKS NC_BANK_WINDOW NC_BLOCK0 NC_REMAP
unset MELONDS_NCARD_FORK MELONDS_NCARD_USB MELONDS_NCARD_USB_TEST VOLATILE
unset MELONDS_NCARD_WEAK_PAGE MELONDS_NCARD_BAD_BLOCK MELONDS_NCARD_CUT_PERCENT MELONDS_NCARD_WEAR_LIMIT
unset MELONDS_NCARD_FAIL_PROGRAM MELONDS_NCARD_FAIL_ERASE MELONDS_NCARD_TIMING
export MELONDS_NCARD_TRACE=1 SDL_AUDIODRIVER=dummy QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1
"$here/create.sh" "$dir" "$disk"
sha256sum "$dir/nand.bin" > "$dir/base.check"
xvfb-run -a bash -eu -c '
    "$1/run.sh" "$2" "$3" >"$2/snapshot.log" 2>&1 &
    pid=$!
    # Reap the guest before the next process opens its locked cartridge journal.
    trap "kill -KILL $pid 2>/dev/null || true; wait $pid 2>/dev/null || true" EXIT
    log="$2/snapshot.log"
    wait_for() {
        local end=$((SECONDS+150))
        until "$@"; do
            if (( SECONDS >= end )) || ! kill -0 "$pid" 2>/dev/null; then
                echo "Guest stopped or timed out waiting for $*" >&2
                tail -12 "$log" >&2
                return 1
            fi
            sleep .2
        done
    }
    progressed() {
        [[ $(grep -c "NCard: frame " "$log") -ge $1 ]]
    }
    wait_for grep -qs "NCard: frame 300 " "$log"
    win=$(xdotool search --onlyvisible --name melonDS|head -1)
    xdotool windowfocus "$win"
    # Snapshot serialization and NAND identification can pause the guest.
    # Wait for the file and two new heartbeat lines before sending inputs.
    xdotool key shift+F1
    wait_for test -s "$2/profile/launcher.ml1"
    wait_for progressed $(( $(grep -c "NCard: frame " "$log") + 2 ))
    for k in Down a Down y; do
        xdotool keydown "$k"; sleep .16; xdotool keyup "$k"
        wait_for progressed $(( $(grep -c "NCard: frame " "$log") + 2 ))
    done
    xdotool key F1
    wait_for grep -q "restored into" "$log"
    import -window "$win" "$2/restore.png"
' _ "$here" "$dir" "$disk"
g++ -std=c++17 -O2 "$here/export.cpp" "$here/../../src/NCard.cpp" -o "$dir/export"
for suffix in '' .fork-1; do
    "$dir/export" "$dir/nand.bin" "$(cat "$dir/id.txt")" "$dir/changes.ncs$suffix" "$dir/cart$suffix.img"
    fsck.fat -n "$dir/cart$suffix.img"
done
mcopy -i "$dir/cart.img" ::DSYSTEM/XULU.LST - | grep -ixF "Favorite=fat:/Games/$(basename "$disk")"
if mdir -i "$dir/cart.fork-1.img" ::DSYSTEM/XULU.LST >/dev/null 2>&1; then exit 1; fi
echo 'PASS Qt checkpoint: favorite present in original and absent in restored fork'
sha256sum "$dir"/changes.ncs* > "$dir/overlay.check"
for board in d12 d14; do
    : > "$dir/$board.log"
    VOLATILE=1 MELONDS_NCARD_USB="$board" MELONDS_NCARD_USB_TEST=1 \
        timeout 100 xvfb-run -a "$here/run.sh" "$dir" "$disk" > "$dir/$board.log" 2>&1 &
    child=$!
    for i in {1..450}; do
        grep -q "EJECT passed" "$dir/$board.log" && break
        kill -0 "$child" 2>/dev/null || break
        sleep .2
    done
    kill "$child" 2>/dev/null || true
    wait "$child" 2>/dev/null || true
    for bytes in 512 4096; do
        grep -Fq "READ(10) verification passed ($bytes bytes)" "$dir/$board.log"
    done
    grep -q "EJECT passed" "$dir/$board.log"
    echo "PASS $board: enumeration, inquiry, capacity, read, 512 and 4096 byte RAM writes, readback and eject"
done
sha256sum -c "$dir/base.check"
sha256sum -c "$dir/overlay.check"
