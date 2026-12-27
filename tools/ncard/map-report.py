#!/usr/bin/env python3
"""Validate a MapTiming 21 transcription and optionally compare a matched pair."""
import argparse
import json
import re
from pathlib import Path
from zlib import crc32

ADDRESSES = ('10001000','20001000','20001200','20001400','20001600','2000A000','2000D000')


def parse(path):
    lines = [s.strip() for s in path.read_text().splitlines() if s.strip()]
    if len(lines) != 12:
        raise ValueError('Expected ID, slot pair, three timing rows and seven sector rows')
    chip = re.fullmatch(r'ID ([0-9A-F]{8})', lines[0].upper())
    pair = re.fullmatch(r'([0-9A-F]{6})/([0-9A-F]{6}) \+([0-9A-F]{8})', lines[1].upper())
    if not chip or not pair:
        raise ValueError('Malformed chip or map identification')
    a,b,off = (int(x,16) for x in pair.groups())
    game = range(0x300000,0x400000,0x20000)
    if a not in game or (b not in game and b != 0x40000) or a == b or off not in range(32768,48*16384,16384):
        raise ValueError('Invalid slot or reference offset')
    ticks, sectors = {}, {}
    for key,line in zip(('B7','C1','B7+'),lines[2:5]):
        label,*values = line.split()
        values = list(map(int,values))
        if label != key or len(values)!=3 or not 0 < values[0] <= values[1] <= values[2] < 65536:
            raise ValueError('Invalid tick triple for '+key)
        ticks[key] = values
    for addr,line in zip(ADDRESSES,lines[5:]):
        label,kind,checksum = line.split()
        if label.upper()!=addr or kind not in ('FF','zero','data','diff','flat') or not re.fullmatch('[0-9a-fA-F]{8}',checksum):
            raise ValueError('Invalid sector row for '+addr)
        if kind in ('FF','zero') and int(checksum,16)!=crc32(bytes([255 if kind=='FF' else 0])*512):
            raise ValueError('Incorrect uniform-sector CRC for '+addr)
        sectors[addr] = [kind,checksum.upper()]
    return dict(chip=chip[1],slots=pair.groups(),ticks=ticks,sectors=sectors)


def compare(hardware,emulator):
    if any(hardware[k]!=emulator[k] for k in ('chip','slots')):
        raise ValueError('Capture the same chip, maps and reference offset')
    return dict(hardware_minus_emulator_mid_ticks={k:hardware['ticks'][k][1]-v[1]
                for k,v in emulator['ticks'].items()},
                different_or_unstable=[k for k,v in emulator['sectors'].items()
                                       if v!=hardware['sectors'][k] or v[0]=='diff'])


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('emulator',type=Path)
    cli.add_argument('--hardware',type=Path)
    args=cli.parse_args()
    try:
        result={'emulator':parse(args.emulator)}
        if args.hardware:
            result['hardware']=parse(args.hardware)
            result.update(compare(result['hardware'],result['emulator']))
        print(json.dumps(result,indent=2))
    except (OSError, ValueError) as exc:
        cli.error(str(exc))
