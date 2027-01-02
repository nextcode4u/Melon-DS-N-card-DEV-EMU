"""Exercise the library CSV and resume checks without commercial fixtures."""
import csv
import os
from pathlib import Path
import subprocess
import sys
import tempfile

runner = Path(__file__).with_name('library-boot.py').resolve()
with tempfile.TemporaryDirectory() as tmp:
    d = Path(tmp)
    app = d/'app'
    app.write_bytes(b'test')
    games = [d/'a.nds', d/'b.nds']
    for code, game in zip((b'ABCD', b'ABCE'), games):
        header = bytearray(352)
        header[12:16] = code
        header[30] = 3
        header[350:] = b'\x12\x34'
        game.write_bytes(header)
    out = d/'test.csv'
    def run(*options, ok=True):
        result = subprocess.run([sys.executable,'-B',runner,app,out,*games,*options],
                                env=dict(os.environ, DISPLAY=':0', MELONDS_BIN=str(app)),
                                capture_output=True)
        assert result.returncode == (0 if ok else 2),result.stderr

    run()
    original = out.read_bytes()
    with out.open(newline='') as f:
        rows = list(csv.DictReader(f))
    assert [r['code'] for r in rows]==['ABCD','ABCE']
    assert rows[0]['header_crc']=='3412' and rows[0]['revision']=='3'
    assert all(r['result']=='size outside test range' for r in rows)
    out.write_bytes(b''.join(original.splitlines(keepends=True)[:2]))
    run('--resume')
    assert out.read_bytes()==original
    run('--resume','--keys','1500:001',ok=False)
    run('--resume','--keys','900:001',ok=False)
    run('--resume','--observe','450',ok=False)
    games[0].with_suffix('.4MB').touch()
    run('--resume',ok=False)
    games[0].with_suffix('.4MB').unlink()
    assert out.read_bytes()==original
    out.write_bytes(original[:-2])
    run('--resume',ok=False)
    assert out.read_bytes()==original[:-2]
    out.write_bytes(original)
    app.write_bytes(b'changed')
    run('--resume',ok=False)
    assert out.read_bytes()==original
print('PASS library resume, input metadata, settings, marker, build and truncated CSV checks')
