"""Profile the interpreter-side dual mapper. No game bytes are retained."""
import argparse
import json
import re
import statistics
import subprocess
from pathlib import Path


def addresses(elf, caller):
    output = subprocess.check_output(['arm-none-eabi-nm', elf], text=True)
    syms = {p[2]:int(p[0],16) for line in output.splitlines()
            if len(p:=line.split()) == 3 and p[1] in ('T','t')}
    return ','.join(f'{v:08x}' for v in (syms['issue'],syms['select_word'],caller))


def measure(path):
    groups = {0:[],4:[]}
    previous = mismatches = upper = retries = 0
    with path.open(errors='replace') as stream:
        for line in stream:
            if not line.startswith('BENCH '):
                continue
            match = re.fullmatch(r'BENCH ([0-9a-fA-F]{8}) (\d+) (\d+)', line.strip())
            if not match:
                raise ValueError('Incomplete benchmark sample')
            bank = int(match[1],16)>>28
            count,ticks = map(int,match.groups()[1:])
            if bank>1 or ticks<=0:
                raise ValueError('Invalid bank or tick count')
            upper += bank
            if count>4:
                retries+=1
            if count!=4*(bank!=previous):
                mismatches+=1
            previous=bank
            if count in groups:
                groups[count].append(ticks)
    if not all(groups.values()) or not upper:
        raise ValueError('Need both switched and same-bank observations')
    def stats(values):
        v=sorted(values)
        return dict(samples=len(v),minimum=v[0],median=statistics.median(v),
                    p95=v[(95*len(v)-1)//100],maximum=v[-1])
    same,switch=map(stats,groups.values())
    delta=switch['median']-same['median']
    return dict(same_bank=same,switched=switch,upper_reads=upper,
                discrepancies=mismatches,retries=retries,extra_ticks=delta,
                estimated_extra_us=round(delta/33.513982,3),
                estimated_total_extra_ms=round(delta*switch['samples']/33513.982,3))


if __name__=='__main__':
    ap=argparse.ArgumentParser()
    src=ap.add_mutually_exclusive_group(required=True)
    src.add_argument('log',type=Path,nargs='?')
    src.add_argument('--elf',type=Path)
    ap.add_argument('--caller',type=lambda s:int(s,0),default=0x0206f975)
    args=ap.parse_args()
    if args.elf:
        print(addresses(args.elf,args.caller))
    else:
        result=measure(args.log)
        print(json.dumps(result,indent=2))
        if result['discrepancies']: raise SystemExit(1)
