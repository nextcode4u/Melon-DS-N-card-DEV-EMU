# SPDX-License-Identifier: GPL-3.0-or-later
"""Pseudo-terminal reader. Reject commands outside each test mode’s protocol."""
import os
from pathlib import Path
import pty
import select
import struct
import subprocess
import sys
import tempfile
import zlib


def u32(value):
    return struct.pack("<I", value)


def run(program, case):
    master, slave = pty.openpty()
    mode = {"ok": "ok", "disconnect": "disconnect"}.get(case, "reject")
    service = case.startswith("service")
    ram = bytearray(range(256))*1024
    writes = 0
    target = 0x4000 if service else 0x780
    drive = case.startswith("service-drive")
    small = case.endswith("-64")
    chip = 0x1514f1ec if small else 0x2514d3ec if case.endswith("-sunny") else 0x2555d5ec
    setup = 0x10430000 if small else 0x10830000
    if service:
        mode = case
    if case=="service-patch": case="service-ok"
    if (drive and case!="service-drive-protected") or case=="service-save-64":
        case="service-ok"
    scratch = case.startswith("scratch")
    options = ["--test-erased-block=3C0000"] if scratch else [mode]
    if case == "scratch-preview":
        options = []
    work = tempfile.TemporaryDirectory()
    cmd = [os.path.abspath(program), os.ttyname(slave), *options]
    capture = case.startswith("capture-")
    if capture:
        cmd = [cmd[0], "--ncard-tool", "capture", os.ttyname(slave), "copy"]
    log = Path(work.name) / "capture.log"
    if capture:
        with open(log, "wb") as stream:
            proc = subprocess.Popen(cmd, cwd=work.name, stderr=stream)
    else:
        proc = subprocess.Popen(cmd, cwd=work.name)
    staged = bytearray()
    stored = None
    status = False
    programmed = erased = False
    busy = 0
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
            assert seq == 0 and (size <= 15 or (service and op==1 and size==20) or ((scratch or service) and op == 21 and size == 527) or (service and op == 0x41 and size == 139))
            args = read(size)
            assert read(4) == u32(zlib.crc32(header+args))
            if op == 0:
                info = bytearray(77)
                info[51] = int(case != "empty")
                info[53] = 8 if mode in ("service-firmware","service-snapshot-new") else 7
                info[54] = int(mode=="service-patch")
                info[61:66] = b"ECR01"
                reply(0, info, case == "crc")
                injected = case in ("empty", "crc")
                continue
            if op == 1:
                assert service and args == bytes(16)+u32(8192) and not (writes or programmed or erased)
                pattern = bytearray((i//3)&255 for i in range(8192))
                if case=="service-pattern": pattern[-1]^=1
                reply(op,pattern)
                continue
            if op == 9:
                assert args == b"\0" and not injected
                reply(9, b"\1")
                continue
            if service and op in (0x31, 0x41):
                assert not drive
                addr, length = struct.unpack_from("<II", args)
                assert addr+length <= len(ram)
                if op == 0x31:
                    if case=="service-removed" and length==128:
                        reply(0x60, b"\0")
                        continue
                    if case=="service-stale" and length==128:
                        ram[1]^=1
                    reply(op,ram[addr:addr+length])
                else:
                    assert case in ("service-ok","service-bad-save","service-bad-page","service-bad-erase") and addr == 0 and length == 128
                    assert args[8:11]==bytes([3,128,0])
                    writes += 1
                    if case != "service-bad-save":
                        ram[:128]=args[11:]
                        assert ram[2]==170
                    reply(op,b"\x00")
                continue
            if op == 21:
                assert (scratch or service) and options and row == target
                assert args[0] == 0xd3 and args[8:15] == u32(512) + bytes([8, 0, 4])
                assert args[-1] == 255
                staged.extend(args[7:8]+args[15:-1])
                if case == "scratch-nack":
                    injected = True
                    reply(0x95, b"\x12")
                else:
                    reply(21, b"\x01")
                continue
            assert op == 16 and args[12:] == b"\1\4\0"
            cmd, sub, arg = args[:3]
            count = int.from_bytes(args[8:10], "little")
            data = bytearray(count)
            if service and cmd in (0xc1,0x66):
                assert not drive
                if cmd==0xc1 and sub==16:
                    assert arg==(setup>>16)&255
            elif service and cmd == 0 and sub == 8:
                start=int.from_bytes(args[1:5],"big")//2-0x4000000
                data[::2]=ram[start:start+256]
                if case=="service-unstable":
                    data[0]^=1
            elif cmd == 0:
                data[8:12]=u32(setup)
                data[12:16] = b"DSGB"
            elif cmd == 0xd1:
                if (scratch or service) and sub in (0x44, 0x53):
                    assert options
                    if sub == 0x44:
                        assert row == target and 2048 <= len(staged) < 2112
                        staged.extend(args[2:6])
                    else:
                        assert programmed and count == 3 and args[2:6] == u32(target)
                        row = int.from_bytes(args[2:6], "little")
                    reply(op, data)
                    continue
                assert sub in (0x61, 0x51, 0x52, 0x55)
                if sub == 0x61:
                    status = arg == 0x70
                    if status:
                        assert busy == 0
                    if (scratch or service) and arg in (0x80, 0x10, 0x70, 0x60, 0xd0):
                        assert options and case != "scratch-occupied"
                        if arg == 0x10:
                            assert row == target and len(staged) == 2112 and not programmed
                            programmed = True
                            busy = 3
                            stored = staged
                            if case in ("scratch-wrong","service-bad-page"):
                                stored[32] ^= 1
                                injected = True
                        elif arg in (0x60, 0xd0):
                            assert case in ("scratch-ok","service-ok","service-bad-erase") and stored
                            if arg == 0xd0:
                                assert row == target
                                stored = None
                                erased = True
                                busy = 5
                    else:
                        assert arg in (0x90, 0xff, 0, 0x30, 5, 0xe0)
                    identifying = arg == 0x90
                elif sub == 0x55:
                    assert count == 5 and args[10:12] == b"\0\0"
                    row = int.from_bytes(args[4:7], "little")
                    col = args[3]*256
                    if case == "alias":
                        row = 0
                        injected = True
                    if capture and row == 513:
                        with open(log, "rb") as stream:
                            assert b"Read 512 of 65536 pages" in stream.read()
                    if (case == "disconnect" and row == 0x4000) or (case=="capture-fail-64" and row==513):
                        reply(0x60, b"\0")
                        injected = True
                        continue
                elif sub == 0x52:
                    col = args[3]*256
            elif cmd == 0xc2:
                if busy:
                    busy -= 1
                    data = b"\x80\x80\x80\0"
                else:
                    data = b"\x80"*4
            elif cmd == 0xd0:
                page = bytearray(2112)
                page[:4] = u32(row)
                page[1032:1036]=u32(setup)
                page[1036:1040] = b"DSGB"
                page[-1] = 0xab
                if (scratch or service) and target <= row < target+128:
                    page = stored if row == target and stored else bytearray([255])*2112
                    if erased and case=="service-bad-erase" and row==target+127:
                        page[13] = 0
                    if case == "scratch-occupied" and row == 0x7ff:
                        page[-1] = 0
                        injected = True
                if status:
                    reply(op, u32(0xc0))
                    continue
                data = u32(chip) if identifying else page[col:col+count]
                col += count
            else:
                assert cmd in (0x90, 0x9f)
            reply(op, data)
        if capture:
            folder = os.path.join(work.name, "copy")
            if case == "capture-fail-64":
                assert injected and proc.returncode != 0 and not os.path.exists(folder)
                return
            assert proc.returncode == 0 and not (programmed or erased or writes), (proc.returncode, log.read_bytes()[-600:])
            with open(os.path.join(folder, "id.txt")) as f:
                assert int(f.read(), 0) == chip
            with open(os.path.join(folder, "nand.bin"), "rb") as f:
                for i in range(65536):
                    record = f.read(2112)
                    assert len(record)==2112 and record[:4]==u32(i) and record[-1]==0xab
                assert not f.read(1)
            assert os.path.exists(os.path.join(folder,"changes.ncs"))
            return
        if service:
            assert proc.returncode == 0
            assert writes == int(not drive and case in ("service-ok","service-bad-save","service-bad-page","service-bad-erase"))
            assert programmed == (case in ("service-ok","service-bad-page","service-bad-erase"))
            assert erased == (case in ("service-ok","service-bad-erase"))
            return
        if scratch:
            assert (proc.returncode == 0) == (case in ("scratch-preview","scratch-ok"))
            assert programmed == (case in ("scratch-ok", "scratch-wrong"))
            assert erased == (case == "scratch-ok")
        assert case in ("ok","scratch-ok","scratch-preview") or injected, case
        if not scratch:
            assert proc.returncode == 0, case
    finally:
        if proc.poll() is None:
            proc.kill()
        proc.wait()
        os.close(master)
        os.close(slave)
        work.cleanup()


if sys.argv[1]=="--capture":
    for scenario in ("capture-fail-64", "capture-ok-64"):
        run(sys.argv[2], scenario)
        print("EeviCart PASS", scenario)
    sys.exit(0)

for scenario in ("ok", "crc", "empty", "alias", "disconnect"):
    run(sys.argv[1], scenario)
    print("EeviCart PASS", scenario)


if len(sys.argv)>2:
    for scenario in ("scratch-preview","scratch-occupied","scratch-nack","scratch-wrong","scratch-ok"):
        run(sys.argv[2], scenario)
        print("EeviCart PASS", scenario)

if len(sys.argv)>3:
    for scenario in ("service-patch","service-pattern","service-snapshot-new","service-unstable","service-protected","service-snapshot","service-bad-save",
                     "service-removed","service-stale","service-firmware","service-bad-page",
                     "service-bad-erase","service-ok","service-save-64",
                     "service-drive-64","service-drive-sunny","service-drive-protected"):
        run(sys.argv[3], scenario)
        print("EeviCart PASS",scenario)
