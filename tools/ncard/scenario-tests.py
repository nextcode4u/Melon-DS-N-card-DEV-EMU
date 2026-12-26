#!/usr/bin/env python3
"""Round-trip full captures, then verify isolated faults byte for byte."""
from pathlib import Path
import hashlib
import os
import struct
import subprocess
import sys
import tempfile
import zlib

here = Path(__file__).resolve().parent
env = dict(os.environ)
for name in list(env):
    if name.startswith(('NC_', 'MELONDS_NCARD_')):
        env.pop(name)
env.update(MIB='128', PAGES='64', CLUSTER='32')


def run(*args, fail=False):
    result = subprocess.run(args, capture_output=True, env=env)
    if bool(result.returncode) != fail:
        raise RuntimeError(f'{args}: {result.returncode}, {result.stderr[-500:]}')
    return result.stdout.strip()


def checksum(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        while data := f.read(1048576):
            h.update(data)
    return h.digest()


def fnv(data):
    h = 2166136261
    for byte in data:
        h = ((h ^ byte)*16777619) & 0xffffffff
    return h


def contents(path):
    sram = bytearray(b'\xff'*262144)
    pages = {}
    with path.open('rb') as f:
        assert f.read(16)[:4] == b'NCD1'
        while header := f.read(12):
            key, size, tag = struct.unpack('<III', header)
            value = f.read(size)
            assert fnv(header[:8]+value)==tag and len(value)==size
            if key & 0x80000000:
                start=key^0x80000000
                sram[start:start+size]=value
            else:
                pages[key]=value
    return sram,pages


with tempfile.TemporaryDirectory() as temp:
    root=Path(temp)
    cart=root/'sample'
    run(here/'create.sh',cart)
    raw=cart/'nand.bin'
    original=checksum(raw)
    tool=root/'FaultLab'
    run('g++','-std=c++17','-O2','-Wall','-Wextra','-Werror',here/'scenario.cpp',here/'../../src/NCard.cpp','-o',tool)
    info=root/'backup.info'
    main=root/'main.bin'
    oob=root/'spare.bin'
    with main.open('wb') as a,oob.open('wb') as b,raw.open('rb') as f:
        while chunk := f.read(2112*512):
            a.write(b''.join(chunk[i:i+2048] for i in range(0,len(chunk),2112)))
            b.write(b''.join(chunk[i+2048:i+2112] for i in range(0,len(chunk),2112)))
    def crc(p,n):
        with p.open('rb') as f: return zlib.crc32(f.read(n))^0xffffffff
    info.write_bytes(struct.pack('<8s4I',b'NRIOB01',0x1514f1ec,64,crc(main,131072),crc(oob,4096))+bytes(1024))
    def load(*args,**kw): return run(sys.executable,here/'import-cart.py',*args,**kw)
    load(raw,root/'raw','--info',info)
    load(main,root/'split','--spare',oob,'--info',info)
    for name in ('raw','split'):
        assert checksum(root/name/'nand.bin')==original
    load(main,root/'wrong','--info',info,fail=True)
    load(raw,root/'wrong','--id','2514daec',fail=True)
    load(raw,root/'wrong',fail=True)
    load(raw,cart,'--info',info,fail=True)
    with oob.open('r+b') as f: f.write(b'\x00')
    load(main,root/'wrong','--spare',oob,'--info',info,fail=True)
    assert not (root/'wrong').exists()
    print('PASS raw and split image round-trip; missing spare, wrong ID, unknown ID, overwrite and CRC rejection')
    # Set a known nonblank SRAM prefix in a new disposable session.
    run(here/'firmware.sh',cart,sys.argv[1],root/'install')
    journal=cart/'changes.ncs'
    (root/'install/test.ncs').rename(journal)
    payload=bytes(range(256))*8
    head=struct.pack('<II',0x80000000,len(payload))
    with journal.open('ab') as f: f.write(head+struct.pack('<I',fnv(head+payload))+payload)
    before=checksum(journal)
    sram,pages=contents(journal)
    def simulate(*cmd):
        result=run(tool,cart,*cmd)
        return contents(Path(os.fsdecode(result)))
    dead,nand=simulate('dead')
    assert nand==pages and dead==b'\xff'*len(sram)
    decayed,nand=simulate('decay','127','1')
    assert nand==pages and sum((a^b).bit_count() for a,b in zip(sram,decayed))==127
    assert simulate('decay','127','1')[0]==decayed
    for area,n in [('data',1),('data',17),('spare',3)]:
        memory,faulty=simulate(area,'256',str(n),'773')
        assert memory==sram
        source=pages[256]
        change=faulty.pop(256)
        assert faulty=={k:v for k,v in pages.items() if k!=256}
        diff=[(a^b).bit_count() for a,b in zip(source,change)]
        assert sum(diff)==n and sum(diff[:2048])==(n if area=='data' else 0)
    run(tool,cart,'spare','0','513','1',fail=True)
    run(tool,cart,'data','65536','1','3',fail=True)
    assert checksum(journal)==before and checksum(raw)==original
    print('PASS battery loss, seeded decay, repeatability, one/multiple data bits, spare faults and original preservation')
