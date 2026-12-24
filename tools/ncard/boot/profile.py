#!/usr/bin/env python3
"""Interleave an existing private block 0 for disposable emulator tests."""
import argparse
import pathlib
import zipfile

def interleave(main, spare, pages):
    if len(main) != pages*2048 or len(spare) != pages*64:
        raise ValueError("Block 0 size disagrees with chosen page count")
    return b''.join(main[i*2048:i*2048+2048] + spare[i*64:i*64+64] for i in range(pages))

def read_zip(path, pages):
    with zipfile.ZipFile(path) as z:
        entries = [i for i in z.infolist() if i.filename.rsplit('/',1)[-1] == 'main.bin']
        if len(entries) != 1:
            raise ValueError("Expected exactly one main.bin")
        main = entries[0]
        spare = z.getinfo(main.filename[:-8]+'spare.bin')
        if main.file_size != pages*2048 or spare.file_size != pages*64:
            raise ValueError("Wrong block length")
        return interleave(z.read(main), z.read(spare), pages)

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=pathlib.Path)
    parser.add_argument('output', type=pathlib.Path)
    parser.add_argument('--pages', type=int, choices=[64,128], default=128)
    args = parser.parse_args()
    raw = read_zip(args.archive, args.pages)
    with args.output.open('xb') as f:
        f.write(raw)
