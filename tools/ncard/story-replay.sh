#!/bin/bash
# Disposable DS gameplay test for the VDEE revision-zero lab fixture.
# Inputs: a seeded virtual cart with a fresh, warm-cached VDEE.nds selected,
# xmenu.dat, a new private output directory, and optionally a post-save overlay.
set -euo pipefail
here=$(dirname "$(realpath "$0")")
cart=$(realpath "$1")
app=$(realpath "$2")
out=$(realpath -m "$3")
mkdir -- "$out"
for k in ${!MELONDS_NCARD_@} ${!NC_@}; do unset "$k"; done
unset VOLATILE
export MELONDS_NCARD_ACTIVITY=1 MELONDS_NCARD_TRACE=1 LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb SDL_AUDIODRIVER=dummy
inputs=("$cart/nand.bin" "$cart/id.txt" "$cart/changes.ncs" "$app")
if [[ -n ${4:-} ]]; then inputs+=("$(realpath "$4")"); fi
sha256sum "${inputs[@]}" >"$out/base.sha"
g++ -std=c++17 -O2 "$here/export.cpp" "$here/../../src/NCard.cpp" -o "$out/export"
run_phase() {
    local dir="$out/$1"
    mkdir -p "$dir/profile/melonDS"
    ln -s "$cart/nand.bin" "$dir/nand.bin"
    cp "$cart/id.txt" "$dir/"
    cp "$2" "$dir/changes.ncs"
    sed 's/LimitFPS = true/LimitFPS = false/' "$here/controls.toml" >"$dir/profile/melonDS/melonDS.toml"
    export MELONDS_NCARD_KEYS=$3
    xvfb-run -a bash -eu -c '
        "$1/run.sh" "$2" "$3" >"$2/log" 2>&1 & pid=$!
        trap "kill -KILL $pid 2>/dev/null || true;wait $pid || true" EXIT
        for frame in $4; do
            deadline=$((SECONDS+900))
            until grep -aq "NCard: frame $frame " "$2/log"; do
                kill -0 "$pid"
                (( SECONDS < deadline )) || exit 1
                sleep .1
            done
            win=$(xdotool search --onlyvisible --name melonDS |head -1)
            import -window "$win" "$2/$frame.png"
        done
    ' _ "$here" "$dir" "$app" "$4"
    if grep -Eai 'data abort|prefetch abort|undefined (thumb|arm)' "$dir/log"; then exit 1; fi
}
if [[ -z ${4:-} ]]; then
    keys='600:001,1080:001,1800:001,2400:008,3000:001,3600:008,4140:001,4800:008,5400:001,6120:001,6780:001,7500:001,8220:001,8880:001,9540:001,10200:001,10800:001'
    for ((x=11100;x<51000;x+=90));do keys+=",$x:001";done
    keys+=',53700:008,54600:001,55200:001,56400:040,56700:001'
    run_phase story "$cart/changes.ncs" "$keys" '10500 33600 51000 54900 56100 57600'
    post="$out/story/changes.ncs"
    grep -a 'NCard: activity ' "$out/story/log" | awk '{split($7,a,"="); if($3==54120) before=a[2];if($3==57600)after=a[2]} END{exit !(before!="" && after+0>before+0)}'
else
    post=$(realpath "$4")
fi
run_phase writeback "$post" '9999:001' '1440'
extract_save() {
    "$out/export" "$cart/nand.bin" "$(cat "$cart/id.txt")" "$1" "$out/$2.fat"
    fsck.fat -n "$out/$2.fat"
    mcopy -i "$out/$2.fat" ::Games/VDEE.SAV "$out/$2.sav"
}
extract_save "$cart/changes.ncs" before
extract_save "$out/writeback/changes.ncs" after
[[ $(stat -c%s "$out/after.sav") == 524288 ]]
if cmp -s "$out/before.sav" "$out/after.sav";then echo 'Save unchanged';exit 1;fi
if mdir -i "$out/after.fat" ::DSYSTEM/LASTSAVE.SDB >/dev/null 2>&1;then echo 'Pending journal';exit 1;fi
run_phase load "$out/writeback/changes.ncs" '600:001,1080:001,1800:001,2400:008,3000:001,3600:001,4140:001,4800:001' '2700 3900 4500 5700'
grep -aq 'handoff=b11802fe' "$out/load/log"
sha256sum -c "$out/base.sha"
echo 'PASS changed 512 KiB save, clean FAT, cleared journal, cold handoff and unchanged inputs'
echo 'Inspect load/2700.png and load/4500.png for the player and location.'
