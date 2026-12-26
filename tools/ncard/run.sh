#!/bin/bash
# Keep Qt configuration and working files away from the user's regular emulator.
ulimit -c 0
set -eu
here=$(dirname "$(realpath "$0")")
if [[ $# != 2 ]]; then echo "Usage: $0 IMAGE_DIRECTORY LAUNCHER" >&2; exit 2; fi
cart=$(realpath "$1")
if [[ $2 == @power ]]; then
    app="$here/boot/BootLab.nds"
    export MELONDS_NCARD_BOOT=1
else
    app=$(realpath "$2")
fi
bin=$(realpath "${MELONDS_BIN:-$here/../../build/melonDS}")
export MELONDS_NCARD="$cart/nand.bin" MELONDS_NCARD_ID=$(cat "$cart/id.txt")
test -r "$MELONDS_NCARD" && test -s "$app" && test -x "$bin" || exit 1
export MELONDS_NCARD_STATE="$cart/changes.ncs"
if [[ -n ${MELONDS_NCARD_FORK:-} ]]; then
    [[ $MELONDS_NCARD_FORK =~ ^[0-9]+$ ]] || exit 2
    export MELONDS_NCARD_STATE="$MELONDS_NCARD_STATE.fork-$MELONDS_NCARD_FORK"
    test -f "$MELONDS_NCARD_STATE" || exit 2
fi
if [[ ${VOLATILE:-0} == 1 ]]; then unset MELONDS_NCARD_STATE; fi
profile="$cart/profile"
if [[ ${MELONDS_NCARD_DSI:-0} == 1 ]]; then profile="$cart/profile-dsi"; fi
export HOME="$profile" XDG_CONFIG_HOME="$profile" XDG_DATA_HOME="$profile"
mkdir -p "$HOME/melonDS"
# .dat and .dsi files need an .nds name in this frontend.
cp "$app" "$HOME/launcher.nds"
if [[ ! -e "$HOME/melonDS/melonDS.toml" ]]; then
    cp "$here/controls.toml" "$HOME/melonDS/melonDS.toml"
fi
cd "$HOME"
exec "$bin" "$HOME/launcher.nds"
