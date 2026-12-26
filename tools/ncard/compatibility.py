#!/usr/bin/env python3
"""Run the N-Card release and launcher tests with private, local fixtures."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent


def run(config, output, groups):
    settings = json.loads(config.read_text())
    if not groups:
        groups = ['release', 'software', 'action-replay', 'writeback']
        if 'safe' in settings:
            groups.append('recovery')
    def path(name):
        result = (config.parent / settings[name]).resolve(strict=True)
        return result

    menu, disk, stock = path('xulu'), path('disk'), path('stock')
    nds, dsi = menu/'xmenu.dat', menu/'xulumenu.dsi'
    here = HERE
    if not all(p.is_file() for p in (nds, dsi, stock, disk)):
        raise ValueError('Missing launcher or firmware')
    env = {k:v for k,v in os.environ.items()
           if not k.startswith(('NC_', 'MELONDS_NCARD_')) and k not in ('VOLATILE', 'PYTHONOPTIMIZE')}
    jobs = []
    def add(name, cwd, *cmd):
        jobs.append((name, cwd, cmd))

    if 'software' in groups:
        py = sys.executable
        nrio = path('nrio')
        add('homebrew-and-storage', menu, 'sh', 'tests/run-host-tests.sh')
        add('parser', menu, 'sh', 'tests/cheats.sh', path('diamond'))
        for name in ('cheat-stage','cheat-boot','cheat-runtime','rom-map-audit'):
            add(name, menu, py, 'tests/'+name+'.py')
        add('native-cheat-runtime', menu, py, 'tests/cheat-runtime.py', '--dsi')
        add('trim-and-split', menu, py, 'tests/physical-split.py',
            path('diamond'), path('full'), path('trimmed'))
        add('native-banks', menu, py, 'tests/twl-banked.py', stock, path('enhanced'))
        for name in ('bank-setup','bank-replace'):
            add(name, nrio, 'sh', 'tests/'+name+'.sh')
    if 'recovery' in groups:
        nrio = path('nrio')
        for script in ('bank-setup-controls', 'format-readback', 'fat-image-replay',
                       'confirmation-keys', 'menu-navigation', 'themed-reports'):
            add(script, nrio, sys.executable, 'tests/'+script+'.py')
        for script in ('file-menu', 'journal-status', 'disk-save-view', 'report-view'):
            add(script, nrio, 'sh', 'tests/'+script+'.sh')
        prior = [path('previous_disk')] if 'previous_disk' in settings else []
        for mode, label in enumerate(('ds', 'dsi')):
            add('restore-'+label, nrio, 'env', 'NRIO_TEST_DSI='+str(mode), 'sh',
                'tests/xuludisk-recovery.sh', path('safe'), disk, path('tool'), *prior)
    if 'action-replay' in groups:
        add('action-replay', here, here/'ar-test.sh', output/'ar', nds, dsi,
            stock, path('diamond'), path('save'))
    if 'writeback' in groups:
        add('writeback', here, here/'save-replay.sh', '--dsi', path('save_cart'),
            path('pending'), dsi, '::Games/ADAE.SAV', path('save'), path('expected'), output/'save')
    if 'release' in groups:
        add('release', here, here/'qualify.sh', path('profiles'), nds, disk,
            output/'lab', dsi, path('tool'), path('nrio'), path('banks'), path('save'))
    output.mkdir()
    report = {}
    for name, cwd, cmd in jobs:
        start = time.monotonic()
        print('Running', name, flush=True)
        with (output/(name+'.log')).open('x') as log:
            try:
                status = subprocess.run(cmd, cwd=cwd, env=env, stdout=log,
                                        stderr=subprocess.STDOUT).returncode
            except OSError as error:
                print(error, file=log)
                status = 1
        report[name] = {'passed': status == 0, 'exit': status,
                        'seconds': round(time.monotonic()-start, 2)}
        (output/'results.json').write_text(json.dumps(report, indent=2)+'\n')
        print('PASS' if not status else 'FAIL', name, flush=True)
    return int(any(not row['passed'] for row in report.values()))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('config', type=Path)
    parser.add_argument('output', type=Path)
    parser.add_argument('--group', choices=['software','action-replay','writeback','release','recovery'],
                        action='append', help='Only run this group. Repeatable.')
    args = parser.parse_args()
    sys.exit(run(args.config.resolve(), args.output.resolve(), args.group))
