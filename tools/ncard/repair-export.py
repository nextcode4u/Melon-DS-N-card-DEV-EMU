#!/usr/bin/env python3
"""Repair only a new copy of a lab FAT12/16 export with a provably stale mirror."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

def tables(path):
    with path.open('rb') as f:
        boot=f.read(512)
        def word(i, size=2):
            return int.from_bytes(boot[i:i+size],'little')
        total=word(19) or word(32,4)
        size=word(22)
        data=word(14)+2*size+(word(17)+15)//16
        if (boot[3:11]!=b'DSGBAFLS' or boot[510:]!=b'\x55\xaa' or word(11)!=512 or
            word(16,1)!=2 or not word(14) or not size or not word(17) or
            word(13,1) not in (64,128) or not (data<total and total*512==path.stat().st_size)):
            raise SystemExit('Expected an unpartitioned lab volume with two FATs')
        clusters=(total-data)//word(13,1)
        if not 0<clusters<65525 or (clusters+2)*(12 if clusters<4085 else 16)>size*4096:
            raise SystemExit('Inconsistent FAT geometry')
        f.seek(word(14)*512)
        return boot,f.read(size*512),f.read(size*512), (word(14)+size)*512

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('original_staging_fat','export','new_file'):
        parser.add_argument(name,type=Path)
    args=parser.parse_args()
    old,primary,secondary,_=tables(args.original_staging_fat)
    boot,live,mirror,offset=tables(args.export)
    if old!=boot or primary!=secondary or mirror!=secondary:
        raise SystemExit('No matching unchanged secondary FAT. Both inputs kept.')
    if live==mirror:
        raise SystemExit('FAT copies already match.')
    # Work exclusively on a temporary file and publish only after fsck.
    with tempfile.TemporaryDirectory(dir=args.new_file.parent) as tmp:
        out=Path(tmp)/'trial.img'
        shutil.copyfile(args.export,out)
        with out.open('r+b') as f:
            f.seek(offset)
            f.write(live)
        subprocess.run(['fsck.fat','-n',str(out)],check=True)
        args.new_file.hardlink_to(out)
    print('Verified mirrored copy:',args.new_file)

if __name__=='__main__':
    main()
