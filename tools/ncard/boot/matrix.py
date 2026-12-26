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
from captures import captures, geometry
import struct
from itertools import groupby
import shutil

here = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
for field in ('directory', 'menu', 'disk', 'output'):
    parser.add_argument(field, type=lambda p: Path(p).resolve())
parser.add_argument('--strict', action='store_true', help='Disable legacy handoff compatibility')
parser.add_argument('--dsi', type=lambda p: Path(p).resolve(), help='Compare DSi launcher boots against a synthetic baseline')
parser.add_argument('--cluster', choices=['32','64'], default='32')
args = parser.parse_args()
archives = sorted(args.directory.glob('*.zip'))
if not archives:
    parser.error('No ZIP files in the profile directory')
args.output.mkdir()
env = dict(os.environ, MIB='256', PAGES='128', CLUSTER=args.cluster, NC_MENU=str(args.menu),
           MELONDS_NCARD_TRACE='1', SDL_AUDIODRIVER='dummy', QT_QPA_PLATFORM='xcb', LIBGL_ALWAYS_SOFTWARE='1')
for key in ('NC_INFO', 'NC_BANK_WINDOW', 'NC_BLOCK0', 'NC_MAIN', 'NC_SPARE', 'NC_REMAP', 'NC_BANKS', 'VOLATILE',
            'MELONDS_NCARD_FAIL_PROGRAM', 'MELONDS_NCARD_FAIL_ERASE', 'MELONDS_NCARD_STRICT'):
    env.pop(key, None)
for key in ('MELONDS_NCARD_USB','MELONDS_NCARD_USB_TEST','MELONDS_NCARD_FORK',
            'MELONDS_NCARD_BAD_BLOCK','MELONDS_NCARD_WEAK_PAGE','MELONDS_NCARD_DSI',
            'MELONDS_NCARD_CUT_PERCENT','MELONDS_NCARD_WEAR_LIMIT','MELONDS_NCARD_TIMING'):
    env.pop(key, None)
env['VOLATILE']='1'
if args.strict:
    env['MELONDS_NCARD_STRICT'] = '1'


def run(*cmd):
    subprocess.run(cmd, env=env, check=True, stdout=subprocess.DEVNULL)


def capture(cart, name, launcher):
    log = args.output / (name + '.log')
    png = args.output / (name + '.png')
    with log.open('w') as output:
        cmd = [here/'dsi.sh', cart, args.dsi] if args.dsi else [here/'run.sh', cart, launcher]
        proc = subprocess.Popen(cmd, stdout=output,
                                stderr=subprocess.STDOUT, env=env)
        try:
            deadline = time.monotonic() + 150
            while time.monotonic() < deadline and proc.poll() is None:
                if 'NCard: frame 240 ' in log.read_text(errors='replace'):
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


def populate(cart, build, pages):
    # Only the just-generated, verified installer journal is materialized.
    # The private captures are read-only. Each guest discards its changes.
    run(here/'firmware.sh', cart, args.disk, build)
    if (build/'readback.nds').read_bytes() != args.disk.read_bytes():
        raise RuntimeError('Firmware verification failed')
    with (cart/'nand.bin').open('r+b') as f, (build/'test.ncs').open('rb') as log:
        if log.read(16)[:4]!=b'NCD1':
            raise ValueError('Unexpected generated overlay')
        while hdr:=log.read(12):
            row,n,_=struct.unpack('<III',hdr)
            if not 128<=row<640 or n not in (0,2112) or (not n and row%pages):
                raise ValueError('Unexpected installer write')
            block=log.read(n) if n else b'\xff'*(2112*pages)
            if n and len(block)!=n:
                raise ValueError('Short installer write')
            f.seek(row*2112)
            f.write(block)
        f.seek(128*2112)
        return f.read(512*2112)


with tempfile.TemporaryDirectory() as work, (args.output/'results.csv').open('w') as report:
    root=Path(work)
    writer=csv.writer(report)
    writer.writerow(['sample','source','id','MiB','pages','primary','secondary selected',
                     'legacy reset','different pixels','result'])
    failed=passed=0
    cases=[]
    for path in archives:
        try:
            cases.extend(captures(path))
        except (ValueError,KeyError,zipfile.BadZipFile) as error:
            writer.writerow([path.stem]+['']*8+['invalid input: '+str(error)])
            failed+=1
    disk=args.disk.read_bytes()
    key=lambda c:geometry(c.chip)
    for (mib,pages), group in groupby(sorted(cases,key=key),key):
        cart=root/'cart'
        env.update(MIB=str(mib),PAGES=str(pages))
        run(here/'create.sh',cart,args.disk)
        firmware=populate(cart,root/f'build-{mib}-{pages}',pages)
        baseline, screen=capture(cart,f'baseline-{mib}-{pages}',args.disk)
        def reached(text):
            if 'NCard: frame 240 ' not in text or any(x in text for x in
                    ('early NAND', 'data abort', 'prefetch abort', 'NCard: unhandled')):
                return False
            if args.dsi:
                return 'native DSi direct boot' in text and 'c1 10cf0000' in text
            return text.count('c1 10cf0000') >= 2
        if not reached(baseline):
            raise RuntimeError('Direct launch did not reach browser')
        for case in group:
            chip=f'0x{case.chip:08x}'
            (cart/'id.txt').write_text(chip+'\n')
            def address(i):
                return struct.unpack_from('<I',case.raw,16*2112+i*4)[0]
            with (cart/'nand.bin').open('r+b') as f:
                f.write(case.raw)
                f.seek(128*2112)
                f.write(firmware)
                if case.source=='stripped':
                    # These captures contain only a direct map. Place an
                    # explicitly supplied test SRL at its recorded targets.
                    for pos in range(0,len(disk),2048):
                        addr=address(pos//16384)
                        if addr!=0x40000+(pos//16384)*16384:
                            raise ValueError('Unexpected stripped map')
                        f.seek((addr+pos%16384)//2048*2112)
                        f.write(disk[pos:pos+2048].ljust(2048,b'\xff')+b'\xff'*64)
            text,png=capture(cart,'cart-'+case.name,'@power')
            delta=compare(screen,png)
            ok=(reached(text) and (args.dsi is not None or 'active map 00008000' in text)
                and delta<=1000 and f'attached ID {case.chip:08x}' in text)
            passed+=int(ok)
            failed+=int(not ok)
            writer.writerow([case.name,case.source,chip,mib,pages,hex(address(0)),
                             'c1 08040000' in text,'legacy DTCM' in text,delta,'pass' if ok else 'incomplete'])
            report.flush()
            print(case.name,ok,delta,flush=True)
        shutil.rmtree(cart)
    print(f'{passed} passed, {failed} failed or incomplete')
    raise SystemExit(int(bool(failed or not passed)))
