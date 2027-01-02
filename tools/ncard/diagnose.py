"""Classify N-Card interpreter logs without including user file paths or save bytes."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

FRAME=re.compile(r'NCard: frame (\d+) ARM9=([0-9a-f]+) ARM7=([0-9a-f]+).*handoff=([0-9a-f]+)')
ACTIVITY=re.compile(r'NCard: activity (\d+) map=([0-9a-f]+) commands=(\d+) mapped=(\d+) writes=(\d+) unknown=(\d+) early=(\d+)')
FAULT=re.compile(r'undefined (?:THUMB|ARM)\d* instruction|(?:data|prefetch) abort',re.I)


class Trace:
    def __init__(self):
        self.last=self.first=self.handoff=self.repeated=self.longest=0
        self.pcs=self.activity=self.fault=None
        self.bios_wait=0
        self.guest_samples=0
        self.warnings=Counter()
        self.first_warning={}

    def line(self,line):
        f=FRAME.search(line)
        if f:
            self.last=int(f[1])
            # Some games spend each sampling instant in the ARM9 BIOS
            # while the screen is still animating. Report as ambiguous.
            if self.last>900 and f[4]=='b11802fe' and f[2]=='ffff0238':
                self.bios_wait+=1
            if self.last>900 and f[4]=='b11802fe' and 0x02000000<=int(f[2],16)<0x02400000:
                self.guest_samples+=1
                if not self.first: self.first=self.last
                if not self.handoff and self.last>=self.first+300: self.handoff=self.first
            else: self.first=0
            self.pcs=f[2],f[3]
        elif m:=ACTIVITY.search(line):
            sample=(self.pcs,m[2],int(m[3]),int(m[4]),int(m[5]),int(m[6]),int(m[7]))
            if self.activity==sample:
                self.repeated+=1
                self.longest=max(self.longest,self.repeated)
            else:
                self.repeated=0
            self.activity=sample
        elif 'NCard: unhandled ' in line:
            reason=re.search(r'reason=([a-z-]+)',line)
            key=reason[1] if reason else 'opcode'
            detail=dict(re.findall(r'(addr|map|chip|command)=([0-9a-f]+)',line))
            if key=='map-read' and int(detail.get('addr','0'),16)>=0x10000000:
                key='outside-b7-window'
            self.warnings[key]+=1
            self.first_warning.setdefault(key,detail)
        elif not self.fault and (bad:=FAULT.search(line)):
            self.fault={'frame_before':self.last,'reason':bad[0],'pcs':self.pcs}

    def status(self):
        if self.fault: return 'guest fault'
        if self.bios_wait>=5 and self.activity and self.activity[2] and not self.handoff:
            return 'BIOS wait after mapped reads; inspect display'
        if self.repeated>=10: return 'unchanged CPUs and bus; inspect prompt or stall'
        if self.handoff: return 'handoff with warnings' if self.warnings else 'handoff observed'
        if self.warnings: return 'card warning without handoff'
        if self.guest_samples and self.activity and self.activity[2]:
            return 'intermittent guest samples; inspect display'
        return 'review prompt or no handoff'

    def report(self):
        info=dict(status=self.status(),last_frame=self.last,first_handoff=self.handoff,
                  cpu_pcs=self.pcs,fault=self.fault,warning_samples=dict(self.warnings),
                  first_warning=self.first_warning,unchanged_samples=self.longest,bios_wait_samples=self.bios_wait)
        if self.activity:
            info.update(zip(('map','commands','mapped','save_writes','unknown','early'),self.activity[1:]))
        return info


def read(path):
    trace=Trace()
    with path.open(errors='replace') as f:
        for line in f:trace.line(line)
    return trace.report()


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('logs',nargs='+',type=Path)
    args=p.parse_args()
    print(json.dumps([read(path) for path in args.logs],indent=2))
