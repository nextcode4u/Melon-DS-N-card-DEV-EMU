#!/bin/bash
# Validate a known pending-save case on a generated image. Never open the
# source journal for writing. Keep all guest files in the requested new folder.
set -euo pipefail
runner=run.sh
if [[ ${1:-} == --dsi ]]; then runner=dsi.sh; shift; fi
if [[ $# != 7 ]]; then
    echo "Usage: $0 [--dsi] SYNTHETIC_CART PENDING_NCS LAUNCHER ::Games/NAME.SAV OLD_SAVE EXPECTED_SAVE NEW_OUTPUT" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
cart=$(realpath "$1")
pending=$(realpath "$2")
app=$(realpath "$3")
save=$4
old=$(realpath "$5")
expected=$(realpath "$6")
out=$(realpath -m "$7")
if cmp -s "$old" "$expected"; then echo 'Expected and old saves must differ.' >&2; exit 2; fi
mkdir -- "$out"
for key in ${!MELONDS_NCARD_@}; do unset "$key"; done
unset VOLATILE
ln -s "$cart/nand.bin" "$out/nand.bin"
cp "$cart/id.txt" "$out/id.txt"
cp "$pending" "$out/changes.ncs"
sha256sum "$cart/nand.bin" "$pending" > "$out/inputs.sha256"
for target in scenario export; do
    g++ -O2 -std=c++17 "$here/$target.cpp" "$here/../../src/NCard.cpp" -o "$out/$target"
done
"$out/scenario" "$out" dead
"$out/scenario" "$out" decay 64 12345
export SDL_AUDIODRIVER=dummy MELONDS_NCARD_TRACE=1 LIBGL_ALWAYS_SOFTWARE=1 QT_QPA_PLATFORM=xcb
# Establish the original bytes first. A nonempty but altered pending record
# is not a recovery success.
"$out/export" "$out/nand.bin" "$(cat "$out/id.txt")" "$out/changes.ncs" "$out/before.fat"
mcopy -i "$out/before.fat" "$save" - | cmp - "$old"
mcopy -i "$out/before.fat" ::DSYSTEM/LASTSAVE.SDB - > "$out/before.journal"
test -s "$out/before.journal"
for n in 1 2 0; do
    state="$out/changes.ncs"
    if (( n )); then
        export MELONDS_NCARD_FORK="$n"
        state="$state.fork-$n"
    else
        unset MELONDS_NCARD_FORK
    fi
    xvfb-run -a bash -eu -c '
        "$1" "$2" "$3" >"$2/$4.log" 2>&1 &
        pid=$!
        trap "kill -KILL $pid 2>/dev/null || true" EXIT
        for i in {1..900}; do
            if grep -q "NCard: frame 1200 " "$2/$4.log"; then break; fi
            kill -0 "$pid"
            sleep .2
        done
        grep -q "NCard: frame 1200 " "$2/$4.log"
        expected=2
        if [[ $1 == */dsi.sh ]]; then expected=1; fi
        [[ $(grep -c "c1 10cf0000" "$2/$4.log") -ge $expected ]]
        import -window root "$2/$4.png"
    ' _ "$here/$runner" "$out" "$app" "$n"
    if [[ $runner == dsi.sh ]]; then grep -q 'native DSi direct boot' "$out/$n.log"; fi
    img="$out/$n.fat"
    "$out/export" "$out/nand.bin" "$(cat "$out/id.txt")" "$state" "$img"
    mcopy -i "$img" "$save" - > "$out/$n.sav"
    mdir -i "$img" ::DSYSTEM > "$out/$n.directory"
    if (( n )); then
        cmp "$old" "$out/$n.sav"
        mcopy -i "$img" ::DSYSTEM/LASTSAVE.SDB - > "$out/$n.journal"
        cmp "$out/before.journal" "$out/$n.journal"
        echo "PASS battery case $n kept the original save and pending record"
    else
        cmp "$expected" "$out/$n.sav"
        if grep -qi LASTSAVE "$out/$n.directory"; then exit 1; fi
        echo "PASS healthy writeback matched expected save and cleared the record"
    fi
done
sha256sum -c "$out/inputs.sha256"
