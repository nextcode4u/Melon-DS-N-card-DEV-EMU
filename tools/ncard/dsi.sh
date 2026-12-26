#!/bin/bash
# Start a DSi homebrew launcher separately from the emulated Slot-1 medium.
set -euo pipefail
if [[ $# != 2 ]]; then echo "Usage: $0 CART LAUNCHER.dsi" >&2; exit 2; fi
here=$(dirname "$(realpath "$0")")
cart=$(realpath "$1")
launcher=$(realpath "$2")
export MELONDS_NCARD_DSI=1
unset MELONDS_NCARD_USB MELONDS_NCARD_USB_TEST MELONDS_NCARD_BOOT
python3 - "$here" "$cart" "$launcher" <<'PY'
import json
from pathlib import Path
import sys
here, cart, launcher=map(Path, sys.argv[1:])
with launcher.open("rb") as app:
    header=app.read(512)
if len(header)!=512 or not header[18]&2:
    raise SystemExit("Native DSi mode requires a TWL-capable homebrew executable")
if not (cart/'nand.bin').is_file() or not (cart/'id.txt').is_file():
    raise SystemExit("Missing virtual cartridge")
cfg=cart/'profile-dsi/melonDS/melonDS.toml'
cfg.parent.mkdir(exist_ok=True,parents=True)
if not cfg.exists():
    settings=(here/'controls.toml').read_text().replace("ConsoleType = 0","ConsoleType = 1")
    settings=settings.replace("[DSi]","[DSi]\nExternalBIOSEnable = false")
    with cfg.open('x') as f:
        f.write(settings+'\n[DSi.SD]\nEnable = true\nImageSize = 1\nReadOnly = false\nFolderSync = false\n')
        f.write("ImagePath = "+json.dumps(str(cart/'dsi-lab.img'))+"\n")
PY
exec "$here/run.sh" "$cart" "$launcher"
