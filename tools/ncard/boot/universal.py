"""Compare stock and dual ARM7 wait loops on disposable uDisk 1.45 images."""
import argparse
import csv
import ctypes
import hashlib
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import time
from zipfile import ZipFile
import zlib

from captures import captures

HERE = Path(__file__).resolve().parent
LAB = HERE.parent
RECORD = 2112
SYNC = (0x1118027e, 0x1918027e)
ROM_SHA = "7a28baf0df1b363dff79c789ca8c330d06d6bc9908fc10f4f66cd5ca7c6343ab"
STUB = 0x14200 + 108


def run(*args):
    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)


def records(data, ecc):
    result = bytearray()
    for pos in range(0, len(data), 2048):
        page = data[pos:pos+2048].ljust(2048, b'\xff')
        spare = bytearray([255])*64
        for col in range(4):
            sector = bytes(page[col*512:col*512+512])
            if sector == bytes([255])*512:
                continue
            code = ctypes.create_string_buffer(3)
            ecc(sector, code)
            for i in (4, 8, 12):
                spare[col*16+i:col*16+i+3] = code.raw
        result.extend(page + spare)
    return result


def guest(cart, out, label, env):
    # Use a private X server and volatile writes. No real reader or SD access.
    log = out / (label + '.log')
    with log.open('w') as f:
        proc = subprocess.Popen([LAB/'run.sh', cart, cart/'probe.nds'],
                                env=env, stdout=f, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic()+75
            while time.monotonic()<deadline and proc.poll() is None:
                text = log.read_text(errors='replace')
                if 'NCard: frame 300 ' in text:
                    break
                time.sleep(.15)
            else:
                raise RuntimeError('Guest did not reach frame 300: '+label)
            run('import', '-window', 'root', out/(label+'.png'))
        finally:
            proc.kill()
            proc.wait()
    if any(x in text for x in ('early NAND', 'data abort', 'prefetch abort', 'NCard: unhandled')):
        return 'error'
    if 'active map 00040000' not in text:
        return 'no secondary'
    if 'ARM9 soft reset to 023fee00' in text and text.count('c1 10cf0000') >= 2:
        return 'menu'
    frames = [l for l in text.splitlines() if 'NCard: frame 300 ' in l]
    if frames and any('ARM7=038000%02x' % pc in frames[-1] for pc in range(24, 44, 4)):
        return 'waiting'
    return 'other'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('archive','menu','starter','safe','output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    env = {k:v for k,v in os.environ.items() if not k.startswith(('MELONDS_', 'NC_', 'XULU_'))}
    env.update(MIB='128', PAGES='128', CLUSTER='64', NC_MENU=str(args.menu.resolve()),
               VOLATILE='1', MELONDS_NCARD_BOOT='1', MELONDS_NCARD_TRACE='1',
               QT_QPA_PLATFORM='xcb', SDL_AUDIODRIVER='dummy', LIBGL_ALWAYS_SOFTWARE='1')
    safe = args.safe.read_bytes()
    with ZipFile(args.starter) as z:
        disk = z.read('udisk-1.45.bin')
    if hashlib.sha256(safe).hexdigest()!=ROM_SHA or len(disk)!=0xc0000 or zlib.crc32(disk)!=0x3dbef02e:
        parser.error('Expected the 1918027E conversion file and stock uDisk 1.45')
    boot = (HERE/'BootLab.nds').read_bytes()
    off, entry, dest, length = struct.unpack_from('<4I',boot,0x30)
    if entry!=dest or dest!=0x03800000 or length!=64:
        parser.error('Unexpected BootLab ARM7 layout')
    args.output.mkdir()
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        run('arm-none-eabi-as','-mcpu=arm7tdmi',HERE/'dual-wait.s','-o',root/'wait.o')
        run('arm-none-eabi-objcopy','-O','binary',root/'wait.o',root/'wait.bin')
        wait = (root/'wait.bin').read_bytes()
        if len(wait)!=56:
            raise ValueError('Expected 56 bytes')
        run('cc','-shared','-fPIC',LAB/'format/payload.c','-o',root/'ecc.so')
        ecc = ctypes.CDLL(str(root/'ecc.so')).udisk_payload_ecc
        ecc.argtypes = (ctypes.c_char_p, ctypes.c_void_p)
        ecc.restype = None
        dual = safe[:STUB]+wait+safe[STUB+56:]
        print('Candidate SHA256:', hashlib.sha256(dual).hexdigest(), flush=True)
        cart = root/'cart'
        subprocess.run([LAB/'create.sh',cart],env=env,check=True,stdout=subprocess.DEVNULL)
        table = b''.join(struct.pack('<I',0x80000+i*0x4000 if i<48 else
                          ((i%8)*0x4000-1)&0xffffffff) for i in range(16384))
        table = table.ljust(0x20000-8,b'\xff')+struct.pack('<I4s',3,b'gao\0')
        with (cart/'nand.bin').open('r+b') as f:
            f.seek(128*RECORD)
            f.write(records(table,ecc))
            f.seek(256*RECORD)
            f.write(records(disk,ecc))
        seen = set()
        failures = 0
        with (args.output/'results.csv').open('w') as out:
            report = csv.writer(out)
            report.writerow(['capture','handoff','variant','result'])
            for path in sorted(args.archive.glob('*.zip')):
                for cap in captures(path):
                    raw = cap.raw
                    if len(raw)!=128*RECORD or struct.unpack_from('<8I', raw, 16*RECORD)!=tuple(
                            0x20000+0x4000*i for i in range(8)):
                        continue
                    original = raw[RECORD+2048:RECORD+2048+56]
                    word, = struct.unpack_from('<I',original,52)
                    if word not in SYNC or original[:52]!=safe[STUB:STUB+52] or any(
                            raw[i*RECORD+2048:i*RECORD+2048+56]!=original for i in (4,5)):
                        raise ValueError('Unexpected ARM7 on '+cap.name)
                    # BootLab normally tolerates either word. Use the exact captured
                    # single-word wait loop in the first stage for these tests.
                    (cart/'probe.nds').write_bytes(boot[:off]+original+boot[off+56:])
                    cases = [('dual',dual)]
                    if word not in seen:
                        for name, value in [('match',word), ('wrong',word^0x08000000)]:
                            cases.insert(0,(name,safe[:STUB+52]+struct.pack('<I',value)+safe[STUB+56:]))
                    seen.add(word)
                    for name, rom in cases:
                        with (cart/'nand.bin').open('r+b') as f:
                            f.write(raw[:64*RECORD])
                            f.write(records(rom.ljust(0x20000,b'\xff'),ecc))
                        result = guest(cart,args.output,cap.name+'-'+name,env)
                        report.writerow([cap.name,hex(word),name,result])
                        print(cap.name, name, result, flush=True)
                        out.flush()
                        failures += result != ('waiting' if name=='wrong' else 'menu')
        if failures or seen!=set(SYNC):
            raise SystemExit(f'{failures} unexpected results, handoffs tested: {seen}')


if __name__=='__main__':
    main()
