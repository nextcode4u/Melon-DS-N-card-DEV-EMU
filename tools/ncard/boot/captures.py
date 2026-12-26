"""Bounded, read-only input handling for local nrioTool archives."""
import hashlib
import json
import re
import struct
import zipfile
import zlib
from dataclasses import dataclass

SIZES = {0x74:128, 0x79:128, 0xc1:128, 0xf1:128, 0x71:256, 0xca:256,
         0xda:256, 0xcc:512, 0xdc:512, 0xc3:1024, 0xd3:1024, 0xc5:2048, 0xd5:2048}


def geometry(chip):
    size = SIZES.get((chip >> 8) & 255)
    if not size or not 0 < chip <= 0xffffffff or chip & 255 not in (0xec, 0xad, 0x2c, 0x98):
        raise ValueError('Unknown NAND ID')
    return size, 128 if chip & 0x20000000 else 64


def pair(main, spare, pages):
    if len(main) != pages * 2048 or len(spare) != pages * 64:
        raise ValueError('Wrong NAND data or spare size')
    return b''.join(main[i*2048:i*2048+2048] + spare[i*64:i*64+64] for i in range(pages))


def bounded(z, name, limit):
    if z.getinfo(name).file_size > limit:
        raise ValueError('Oversize archive entry')
    return z.read(name)


def manifest(data, main, spare):
    if len(data) != 1048 or data[:8] != b'NRIOB01\0':
        raise ValueError('Invalid backup.info')
    chip, pages, crc, ecc = struct.unpack_from('<4I', data, 8)
    if geometry(chip)[1] != pages or len(main)!=pages*2048 or len(spare)!=pages*64:
        raise ValueError('Backup geometry mismatch')
    if zlib.crc32(main)^0xffffffff != crc or zlib.crc32(spare)^0xffffffff != ecc:
        raise ValueError('Block 0 checksum mismatch')
    return chip


@dataclass
class Capture:
    name: str
    chip: int
    raw: bytes
    source: str


def captures(path):
    with zipfile.ZipFile(path) as z:
        names = z.namelist()
        if len(names)!=len(set(names)):
            raise ValueError('Duplicate archive members')
        mains = [n for n in names if n.rsplit('/',1)[-1]=='main.bin']
        if not mains and 'shared.spare.bin' in names:
            spare=bounded(z,'shared.spare.bin',4096)
            notes=bounded(z,'README.md',65536).decode()
            ids=dict(re.findall(r'\|\s*`([^\x60]+)`\s*\|\s*`([0-9A-Fa-f]{8})`',notes))
            result=[]
            for name in sorted(names):
                if not name.endswith('.main.banner-stripped.bin'):
                    continue
                stem=name.split('.main.')[0]
                if not re.fullmatch('[a-zA-Z0-9_-]+',stem):
                    raise ValueError('Unexpected profile name')
                chip=int(ids[stem],16)
                main=bounded(z,name,131072)
                result.append(Capture(path.stem+'-'+stem,chip,pair(main,spare,geometry(chip)[1]),'stripped'))
            if not result:
                raise ValueError('Missing capture')
            return result
        if len(mains)!=1:
            raise ValueError('Expected one main.bin')
        prefix=mains[0][:-8]
        main=bounded(z,mains[0],262144)
        spare=bounded(z,prefix+'spare.bin',8192)
        if prefix+'backup.info' in names:
            chip=manifest(bounded(z,prefix+'backup.info',1048),main,spare)
            source='NRIOB01'
        elif prefix+'manifest.json' in names:
            m=json.loads(bounded(z,prefix+'manifest.json',65536))
            chip=int(m['nand_id'],0)
            if geometry(chip)[1]!=m['pages_per_erase_block']:
                raise ValueError('Reference geometry mismatch')
            for key,b in [('main.bin',main),('spare.bin',spare)]:
                if hashlib.sha256(b).hexdigest()!=m['files'][key]['sha256']:
                    raise ValueError('Reference checksum mismatch')
            source='reference'
        else:
            if len(main) not in (131072,262144):
                raise ValueError('Unknown geometry')
            chip=0x2514daec if len(main)==262144 else 0x1514daec
            source='assumed'
        return [Capture(path.stem,chip,pair(main,spare,geometry(chip)[1]),source)]
