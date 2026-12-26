#!/usr/bin/env python3
"""Import a trusted raw capture into a new lab directory without modifying inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile

from boot.captures import geometry, manifest, pair

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('image', type=Path, help='Interleaved 2112-byte records or main data with --spare')
parser.add_argument('directory', type=Path, help='New directory only')
parser.add_argument('--spare', type=Path, help='64 bytes per page, in the same order as main data')
parser.add_argument('--info', type=Path, help='Matching block-0 NRIOB01 backup.info')
parser.add_argument('--id', type=lambda v: int(v, 16), help='NAND ID in console display order')
args = parser.parse_args()


def load():
    if args.directory.exists() or args.directory.is_symlink():
        raise ValueError('Choose a new directory. No existing cart will be replaced.')
    if not args.info and not args.id:
        raise ValueError('Supply --info or --id. Capacity alone cannot identify erase geometry.')
    info = None
    if args.info:
        if not args.info.is_file() or args.info.stat().st_size != 1048:
            raise ValueError('Expected a 1048-byte backup.info')
        info = args.info.read_bytes()
        chip = int.from_bytes(info[8:12], 'little')
        if args.id is not None and args.id != chip:
            raise ValueError('NAND ID disagrees with the manifest')
    else:
        chip = args.id
    mib, pages = geometry(chip)
    records = mib * 512
    if not args.image.is_file() or args.image.stat().st_size != records * (2048 if args.spare else 2112):
        raise ValueError('Size mismatch. Main-only dumps need matching full spare data. Do not pad.')
    if args.spare and (not args.spare.is_file() or args.spare.stat().st_size != records * 64):
        raise ValueError('Expected one 64-byte spare record per NAND page')
    digest = hashlib.sha256()
    with tempfile.TemporaryDirectory(dir=args.directory.parent) as temp:
        work = Path(temp)
        with args.image.open('rb') as main, (work/'nand.bin').open('xb') as out:
            if args.spare:
                with args.spare.open('rb') as spare:
                    for _ in range(records//512):
                        data = pair(main.read(512*2048), spare.read(512*64), 512)
                        out.write(data)
                        digest.update(data)
                    if spare.read(1):
                        raise ValueError('Spare file changed during import')
            else:
                while data := main.read(1024*1024):
                    out.write(data)
                    digest.update(data)
            if main.read(1) or out.tell() != records*2112:
                raise ValueError('Capture changed during import')
        # Validate the identity of block zero before publishing the copy.
        with (work/'nand.bin').open('rb') as check:
            if info:
                data, spare = bytearray(), bytearray()
                for _ in range(pages):
                    data.extend(check.read(2048))
                    spare.extend(check.read(64))
                manifest(info, data, spare)
            check.seek(0)
            verify = hashlib.sha256()
            while data := check.read(1024*1024):
                verify.update(data)
            if verify.digest() != digest.digest():
                raise ValueError('Readback mismatch')
        receipt = dict(nand_id=f'0x{chip:08x}', capacity_mib=mib, pages_per_block=pages,
                       block0_verified=bool(info), sha256=digest.hexdigest())
        (work/'id.txt').write_text(receipt['nand_id']+'\n')
        (work/'import.json').write_text(json.dumps(receipt, indent=2)+'\n')
        (work/'boot.txt').write_text('Cold\n')
        (work/'ready.txt').write_text('Imported\n')
        args.directory.mkdir()
        for name in ('nand.bin','id.txt','import.json','boot.txt','ready.txt'):
            (work/name).rename(args.directory/name)
        print(json.dumps(receipt))


try:
    load()
except (OSError, ValueError) as exc:
    parser.error(str(exc))
