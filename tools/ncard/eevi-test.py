# SPDX-License-Identifier: GPL-3.0-or-later
"""Pseudo-terminal reader. Reject any command outside the fixed read set."""
import os
import pty
import select
import struct
import subprocess
import sys
import zlib


def u32(value):
    return struct.pack("<I", value)


def run(program, case):
    master, slave = pty.openpty()
    mode = {"ok": "ok", "disconnect": "disconnect"}.get(case, "reject")
    proc = subprocess.Popen([program, os.ttyname(slave), mode])
    row = col = 0
    identifying = False
    injected = False

    def read(n):
        data = b""
        while len(data) < n:
            assert select.select([master], [], [], 2)[0]
            data += os.read(master, n-len(data))
        return data

    def reply(op, body, corrupt=False):
        data = bytes([op, 13 if op == 16 else 0]) + u32(len(body)) + body
        os.write(master, b"\xaa" + data + u32(zlib.crc32(data) ^ int(corrupt)))

    try:
        while proc.poll() is None:
            if not select.select([master], [], [], .1)[0]:
                continue
            assert read(1) == b"\xaa"
            header = read(6)
            op, seq, size = struct.unpack("<BBI", header)
            assert seq == 0 and size <= 15
            args = read(size)
            assert read(4) == u32(zlib.crc32(header+args))
            if op == 0:
                info = bytearray(77)
                info[51] = int(case != "empty")
                info[53] = 7
                info[61:66] = b"ECR01"
                reply(0, info, case == "crc")
                injected = case in ("empty", "crc")
                continue
            if op == 9:
                assert args == b"\0" and not injected
                reply(9, b"\1")
                continue
            assert op == 16 and args[12:] == b"\1\4\0"
            cmd, sub, arg = args[:3]
            count = int.from_bytes(args[8:10], "little")
            data = bytearray(count)
            if cmd == 0:
                data[12:16] = b"DSGB"
            elif cmd == 0xd1:
                assert sub in (0x61, 0x51, 0x52, 0x55)
                if sub == 0x61:
                    assert arg in (0x90, 0xff, 0, 0x30, 5, 0xe0)
                    identifying = arg == 0x90
                elif sub == 0x55:
                    assert count == 5 and args[10:12] == b"\0\0"
                    row = int.from_bytes(args[4:7], "little")
                    col = args[3]*256
                    if case == "alias":
                        row = 0
                        injected = True
                    if case == "disconnect" and row == 0x4000:
                        reply(0x60, b"\0")
                        injected = True
                        continue
                elif sub == 0x52:
                    col = args[3]*256
            elif cmd == 0xc2:
                data = b"\x80"*4
            elif cmd == 0xd0:
                page = bytearray(2112)
                page[:4] = u32(row)
                page[1036:1040] = b"DSGB"
                page[-1] = 0xab
                data = u32(0x2555d5ec) if identifying else page[col:col+count]
                col += count
            else:
                assert cmd in (0x90, 0x9f)
            reply(op, data)
        assert proc.returncode == 0 and (case == "ok" or injected), case
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        os.close(master)
        os.close(slave)


for scenario in ("ok", "crc", "empty", "alias", "disconnect"):
    run(sys.argv[1], scenario)
    print("EeviCart PASS", scenario)
