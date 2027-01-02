"""Check that stalls, faults and out-of-range probes remain distinct."""
from diagnose import Trace

def sample(t,n,reads):
    t.line(f'NCard: frame {n} ARM9=02008000 ARM7=03800210 sync=0000/0000 handoff=b11802fe')
    t.line(f'NCard: activity {n} map=300000 commands=100 mapped={reads} writes=2 unknown=0 early=0')

t=Trace()
for i in range(12):
    sample(t,960+i*60,8)
assert 'unchanged' in t.status()
sample(t,1680,9)
assert t.status()=='handoff observed' and t.report()['unchanged_samples']==11
t.line('NCard: unhandled b7 sub=10 len=512 reason=map-read chip=2514dcec addr=10001000 map=300000')
assert t.status()=='handoff with warnings'
assert t.warnings['outside-b7-window']==1
t.line('ARM9: data abort (020042E2)')
assert t.status()=='guest fault'
assert t.report()['fault']['frame_before']==1680
print('PASS activity, stable wait, resumed guest, B7 overflow and CPU fault')

bios=Trace()
for frame in range(960,1500,60):
    bios.line(f'NCard: frame {frame} ARM9=ffff0238 ARM7=0000115c sync=0000/0000 handoff=b11802fe')
    bios.line(f'NCard: activity {frame} map=300000 commands=102 mapped=15 writes=0 unknown=0 early=0')
assert 'BIOS wait' in bios.status() and not bios.handoff
print('PASS BIOS wait distinguished from no launch')

partial=Trace()
for frame in range(960,1500,120):
    sample(partial,frame,20)
    partial.line(f'NCard: frame {frame+60} ARM9=01ff8100 ARM7=00001160 sync=0000/0000 handoff=b11802fe')
assert not partial.handoff and partial.status().startswith('intermittent')
print('PASS intermittent guest execution remains distinct from sustained handoff')
