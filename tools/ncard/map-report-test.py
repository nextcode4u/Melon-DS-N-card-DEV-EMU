"""Synthetic input only. No calibration values are learned from tests."""
from pathlib import Path
import runpy
from tempfile import TemporaryDirectory
tools=runpy.run_path(str(Path(__file__).with_name('map-report.py')))
parse,compare=tools['parse'],tools['compare']
with TemporaryDirectory() as d:
    path=Path(d)/'test'
    base='ID 2555D5EC\n300000/040000 +00008000\nB7 1 2 3\nC1 4 5 6\nB7+ 7 8 9\n'
    text=base+''.join(f'{a} FF BD7BC39F\n' for a in tools['ADDRESSES'])
    path.write_text(text)
    first=parse(path)
    path.write_text(text.replace('4 5 6','4 6 7').replace('FF','diff',1))
    diff=compare(parse(path),first)
    assert diff['different_or_unstable']==['10001000']
    assert diff['hardware_minus_emulator_mid_ticks']['C1']==1
    for bad in (base,text.replace('BD7B','0000'),text.replace('1 2 3','3 1 2'),text.replace('2555','2514')):
        path.write_text(bad)
        try:
            compare(parse(path),first)
        except ValueError:
            continue
        raise AssertionError('Invalid comparison accepted')
print('PASS timing report, unstable boundary, reference mismatch and truncated captures')
