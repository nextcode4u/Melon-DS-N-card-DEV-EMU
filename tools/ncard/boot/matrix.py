#!/usr/bin/env python3
"""Replay private boot profiles with the same synthetic filesystem and firmware."""
import argparse
import csv
import os
from pathlib import Path
import subprocess
import tempfile
import time
import zipfile
from profile import read_zip

here = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
for field in ('directory', 'menu', 'disk', 'output'):
    parser.add_argument(field, type=lambda p: Path(p).resolve())
parser.add_argument('--strict', action='store_true', help='Disable legacy handoff compatibility')
args = parser.parse_args()
archives = sorted(args.directory.glob('*.zip'))
if not archives:
    parser.error('No ZIP files in the profile directory')
args.output.mkdir()
env = dict(os.environ, MIB='256', PAGES='128', CLUSTER='32', NC_MENU=str(args.menu),
           MELONDS_NCARD_TRACE='1', SDL_AUDIODRIVER='dummy', QT_QPA_PLATFORM='xcb', LIBGL_ALWAYS_SOFTWARE='1')
for key in ('NC_INFO', 'NC_BANK_WINDOW', 'NC_BLOCK0', 'NC_MAIN', 'NC_SPARE', 'NC_REMAP', 'NC_BANKS', 'VOLATILE',
            'MELONDS_NCARD_FAIL_PROGRAM', 'MELONDS_NCARD_FAIL_ERASE', 'MELONDS_NCARD_STRICT'):
    env.pop(key, None)
if args.strict:
    env['MELONDS_NCARD_STRICT'] = '1'


def run(*cmd):
    subprocess.run(cmd, env=env, check=True, stdout=subprocess.DEVNULL)


def capture(cart, name, launcher):
    log = args.output / (name + '.log')
    png = args.output / (name + '.png')
    with log.open('w') as output:
        proc = subprocess.Popen([here/'run.sh', cart, launcher], stdout=output,
                                stderr=subprocess.STDOUT, env=env)
        try:
            deadline = time.monotonic() + 60
            while time.monotonic() < deadline and proc.poll() is None:
                if 'NCard: frame 180 ' in log.read_text(errors='replace'):
                    break
                time.sleep(.12)
            run('import', '-window', 'root', png)
        finally:
            proc.kill()
            proc.wait(timeout=10)
    return log.read_text(errors='replace'), png


def compare(a, b):
    diff = subprocess.run(['compare', '-metric', 'AE', a, b, 'null:'], capture_output=True, text=True)
    if diff.returncode not in (0, 1):
        raise RuntimeError(diff.stderr)
    return int(float(diff.stderr.split()[0]))


with tempfile.TemporaryDirectory() as work, (args.output/'results.csv').open('w') as report:
    root = Path(work)
    cart = root/'cart'
    run(here/'create.sh', cart, args.disk)
    run(here/'firmware.sh', cart, args.disk, root/'build')
    baseline, screenshot = capture(cart, 'baseline', args.disk)
    if 'NCard: frame 180 ' not in baseline or baseline.count('c1 10cf0000') < 2:
        raise RuntimeError('Direct launch did not reach the browser')
    writer = csv.writer(report)
    writer.writerow(['sample', 'primary', 'setup', 'handoff', 'secondary selected',
                     'legacy reset', 'different pixels', 'result'])
    failed = passed = skipped = 0
    for path in archives:
        try:
            raw = read_zip(path, 128)
        except (ValueError, KeyError, zipfile.BadZipFile) as error:
            writer.writerow([path.stem, '', '', '', '', '', '', 'skipped: ' + str(error)])
            skipped += 1
            continue
        with (cart/'nand.bin').open('r+b') as f:
            f.write(raw)
        (cart/'changes.ncs').unlink(missing_ok=True)
        (root/'verify.nds').unlink(missing_ok=True)
        run(root/'build/install', cart/'nand.bin', '0x2514daec', cart/'changes.ncs', args.disk, root/'verify.nds')
        text, png = capture(cart, 'cart-' + path.stem, '@power')
        delta = compare(screenshot, png)
        # Allow clock text and the blinking cursor, but also require both
        # guest browser setup sequences and primary map selection.
        ok = (text.count('c1 10cf0000') >= 2 and 'NCard: frame 180 ' in text and
              'active map 00008000' in text and delta <= 1000)
        passed += int(ok)
        failed += int(not ok)
        def word(addr):
            return hex(int.from_bytes(raw[addr:addr+4], 'little'))
        writer.writerow([path.stem, word(16*2112), word(1032), word(2112+2048+52),
                         'c1 08040000' in text, 'legacy DTCM' in text, delta, 'pass' if ok else 'incomplete'])
        report.flush()
        print(path.stem, ok, delta, flush=True)
    print(f'{passed} passed, {failed} incomplete, {skipped} skipped')
    raise SystemExit(int(bool(failed or not passed)))
