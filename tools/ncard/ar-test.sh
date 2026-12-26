#!/bin/bash
# Reproduce a reversible AR test on a fresh virtual Diamond cart. No network.
set -euo pipefail
if [[ $# != 6 ]]; then
    echo "Usage: $0 NEW_OUTPUT XMENU.DAT XULUMENU.DSI STOCK_XMENU DIAMOND_NDS SAVE_512K" >&2
    exit 2
fi
here=$(dirname "$(realpath "$0")")
out=$(realpath -m "$1")
app=$(realpath "$3")
[[ $(stat -c%s "$6") == 524288 && $(dd if="$5" bs=1 skip=12 count=4 status=none) == ADAE ]]
for key in ${!MELONDS_NCARD_@} ${!NC_@}; do unset "$key"; done
unset VOLATILE
mkdir -- "$out"
sha256sum "$5" "$6" > "$out/inputs.sha256"
cp "$5" "$out/ADAE.nds"
cp "$6" "$out/ADAE.SAV"
touch "$out/ADAE.4MB"
# Read a word into the AR data register, then store the same value back.
cat >"$out/ADAE.cht" <<'CODES'
[Lab A button readback]
94000130 FFFE0000
D9000000 02000FF0
D6000000 02000FF0
D2000000 00000000
CODES
export NC_MENU=$(realpath "$2") NC_BANKS=$(realpath "$4")
PAGES=128 MIB=256 CLUSTER=32 "$here/create.sh" "$out/cart" "$out"/ADAE.{nds,SAV,4MB,cht}
sha256sum "$out/cart/nand.bin" >> "$out/inputs.sha256"
export MELONDS_NCARD_TRACE=1 MELONDS_NCARD_AR_TRACE=1 SDL_AUDIODRIVER=dummy QT_QPA_PLATFORM=xcb LIBGL_ALWAYS_SOFTWARE=1
for phase in enabled disabled; do
    # Active-high DS masks. Cold restart returns to the previously selected game.
    if [[ $phase == enabled ]]; then
        export MELONDS_NCARD_KEYS=360:080,420:001,480:080,540:400,600:800,720:001,840:008,1080:001,1260:001
    else
        export MELONDS_NCARD_KEYS=540:400,600:800,720:004,840:008,1080:001,1260:001
    fi
    xvfb-run -a bash -eu -c '
        log="$2/$4.log"
        "$1/dsi.sh" "$2/cart" "$3" >"$log" 2>&1 &
        pid=$!
        trap "kill -KILL $pid 2>/dev/null || true" EXIT
        await_trace() {
            for i in {1..1200}; do
                grep -qE "$1" "$log" && return 0
                kill -0 "$pid"; sleep .2
            done
            return 1
        }
        key() {
            xdotool windowfocus "$win"; sleep .15; xdotool keydown "$1"; sleep .25; xdotool keyup "$1"; sleep 1.5
        }
        await_trace "frame 660 "
        win=$(xdotool search --onlyvisible --name melonDS | head -1)
        import -window "$win" "$2/$4-before.png"
        await_trace "frame 780 "
        import -window "$win" "$2/$4-picker.png"
        await_trace "B7 .* slot 3[0-9a-f]{5}"
        await_trace "handoff=b11802fe"
        sleep 3
        if grep -q "NCard AR:" "$log"; then exit 1; fi
        key a; sleep 3
        import -window "$win" "$2/$4-game.png"
        if grep -Eq "data abort|prefetch abort|unhandled|unchanged=0" "$log"; then exit 1; fi
        if [[ $4 == enabled ]]; then
            grep -q "NCard AR: .*keys=03fe unchanged=1" "$log"
            if grep "NCard AR:" "$log" | grep -v "keys=03fe unchanged=1"; then exit 1; fi
        else
            if grep -q "NCard AR:" "$log"; then exit 1; fi
        fi
    ' _ "$here" "$out" "$app" "$phase"
    echo "PASS AR $phase"
done
sha256sum -c "$out/inputs.sha256"
