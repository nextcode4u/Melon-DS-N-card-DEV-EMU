#!/bin/bash
# Create one disposable installation and launch the guest boot sequence.
set -euo pipefail
here=$(dirname "$(realpath "$0")")
if [[ $# -lt 3 ]]; then echo "Usage: $0 NEW_DIRECTORY xmenu.dat XuluDisk.nds [files...]"; exit 2; fi
out=$(realpath -m "$1")
menu=$(realpath "$2")
disk=$(realpath "$3")
shift 3
[[ -f "$here/boot/BootLab.nds" ]] || "$here/boot/build.sh"
export NC_MENU="$menu"
"$here/create.sh" "$out" "$@"
"$here/firmware.sh" "$out" "$disk" "$out/installation"
mv "$out/installation/test.ncs" "$out/changes.ncs"
if [[ ${PREPARE_ONLY:-0} != 1 ]]; then exec "$here/run.sh" "$out" @power; fi
