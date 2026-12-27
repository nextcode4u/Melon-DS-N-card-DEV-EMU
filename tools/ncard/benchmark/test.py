from pathlib import Path
from tempfile import TemporaryDirectory
import runpy

measure=runpy.run_path(str(Path(__file__).with_name('measure-switch.py')))['measure']
with TemporaryDirectory() as tmp:
    log=Path(tmp)/'trace'
    log.write_text('BENCH 00008000 0 100\nBENCH 10008000 4 820\nBENCH 10008200 0 102\n')
    d=measure(log)
    assert d['extra_ticks']==719 and d['discrepancies']==0
    log.write_text(log.read_text()+'BENCH 00008000 8 1600\n')
    d=measure(log)
    assert d['retries']==1 and d['discrepancies']==1
    for invalid in ('', 'BENCH incomplete\n', 'BENCH 20000000 4 42\n'):
        log.write_text(invalid)
        try: measure(log)
        except ValueError: pass
        else: raise AssertionError(invalid)
print('PASS normal, retried, incomplete and invalid switch traces')
