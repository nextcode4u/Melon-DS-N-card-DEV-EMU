"""Execute the DSi relocation and its ARM7 wait loop in Unicorn."""
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_PC

from universal import HERE, ROM_SHA, SYNC, STUB
import hashlib


def check(label, section, allowed):
    start, dest, shared = 0x02380000, 0x037f8000, 0x027ffe60
    cpu = Uc(UC_ARCH_ARM, UC_MODE_ARM)
    for addr in (start, dest, 0x03800000, 0x027ff000, 0x04000000):
        cpu.mem_map(addr, 4096)
    cpu.mem_write(shared - 44, struct.pack('<I', dest))
    cases = {0, 0xffffffff, 0xb11802fe, *SYNC}
    cases.update(x ^ (1 << bit) for x in SYNC for bit in range(32))
    for word in cases:
        cpu.mem_write(start, section)
        cpu.mem_write(shared, struct.pack('<I', word))
        cpu.emu_start(start, dest, count=180)
        pc = cpu.reg_read(UC_ARM_REG_PC)
        if word not in allowed:
            if not 0x03800018 <= pc <= 0x03800028:
                raise AssertionError((label, 'unexpected exit', hex(word), hex(pc)))
            cpu.mem_write(shared, struct.pack('<I', min(allowed)))
            cpu.emu_start(pc, dest, count=24)
        if cpu.reg_read(UC_ARM_REG_PC) != dest:
            raise AssertionError((label, 'failed to resume', hex(word)))
    print(label, len(cases), 'cases passed')


def main(path):
    safe = path.read_bytes()
    if hashlib.sha256(safe).hexdigest() != ROM_SHA:
        raise ValueError('Expected the 1918027E conversion image')
    with tempfile.TemporaryDirectory() as tmp:
        obj = Path(tmp) / 'arm7.o'
        raw = Path(tmp) / 'arm7.bin'
        subprocess.run(['arm-none-eabi-as', '-mcpu=arm7tdmi', HERE/'dual-wait.s', '-o', obj], check=True)
        subprocess.run(['arm-none-eabi-objcopy', '-O', 'binary', obj, raw], check=True)
        body = raw.read_bytes()
    section = bytearray(safe[STUB-108:STUB-108+512])
    for word in SYNC:
        struct.pack_into('<I', section, 108+52, word)
        check(hex(word), bytes(section), {word})
    if len(body) != 56:
        raise ValueError('Unexpected wait loop length')
    section[108:164] = body
    check('dual', bytes(section), set(SYNC))


if __name__ == '__main__':
    main(Path(sys.argv[1]))
