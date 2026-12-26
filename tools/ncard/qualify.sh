#!/bin/bash
# A release run requires every group. Do not average a failed save test
# into hundreds of passing low-level flash checks.
set -euo pipefail
if [[ $# != 4 ]]; then echo "Usage: $0 PROFILE_ZIPS XMENU.DAT XULUDISK.NDS NEW_OUTPUT" >&2; exit 2; fi
here=$(dirname "$(realpath "$0")")
profiles=$(realpath "$1")
menu=$(realpath "$2")
disk=$(realpath "$3")
out=$(realpath -m "$4")
mkdir -- "$out"
for key in ${!MELONDS_NCARD_@} ${!NC_@}; do unset "$key"; done
unset VOLATILE MIB PAGES CLUSTER
run_check() {
    local name=$1
    shift
    echo "Running $name"
    if "$@" >"$out/$name.log" 2>&1; then
        echo "PASS $name" | tee -a "$out/checks.txt"
    else
        echo "FAIL $name" | tee -a "$out/checks.txt"
        tail -20 "$out/$name.log" >&2
        exit 1
    fi
}
[[ -s "$here/boot/BootLab.nds" ]] || "$here/boot/build.sh"
run_check faults python3 "$here/scenario-tests.py" "$disk"
run_check interruptions "$here/powercuts.sh" "$disk"
run_check storage env COLD_BOOT=1 STRICT_FAT=1 "$here/regression.sh" "$out/storage" "$menu" "$disk"
run_check session "$here/session.sh" "$out/session" "$menu" "$disk"
run_check boots xvfb-run -a -s '-screen 0 680x620x24' python3 "$here/boot/matrix.py" "$profiles" "$menu" "$disk" "$out/boots"
