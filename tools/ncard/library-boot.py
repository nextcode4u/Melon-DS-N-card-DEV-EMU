#!/usr/bin/env python3
"""Opt-in interpreter smoke test on fresh virtual media. No save import."""
import argparse
import csv
import hashlib
import json
import re
import os
import shutil
from pathlib import Path
from diagnose import Trace
import subprocess
import tempfile
import time

HERE=Path(__file__).resolve().parent


def capture(pid,path):
    windows=subprocess.check_output(['xdotool','search','--onlyvisible','--pid',str(pid),
                                 '--name','melonDS'],timeout=5).splitlines()
    if not windows:
        raise RuntimeError('No visible emulator window')
    # Keep earlier evidence intact, including on a retry after a host crash.
    png=subprocess.check_output(['import','-window',windows[0].decode(),'png:-'],timeout=5)
    if not png.startswith(b'\x89PNG\r\n\x1a\n'):
        raise RuntimeError('Invalid window capture')
    with path.open('xb') as out:
        out.write(png)


def launch(game,args,state,index):
    env={k:v for k,v in os.environ.items() if not k.startswith(('NC_','MELONDS_NCARD_')) and k!='VOLATILE'}
    size=game.stat().st_size
    if not 4096<=size<=512*1024**2:
        return 'size outside test range',0
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        cart=work/'cart'
        source=work/'GAME.NDS'
        # Stage a private local copy. Some hosts expose the library on a
        # different filesystem and mtools can fail on a remote symlink.
        shutil.copyfile(game,source)
        if source.stat().st_size!=size:
            return 'fixture short copy',0
        files=[source]
        marker=game.with_suffix('.4MB')
        if marker.is_file() and not marker.stat().st_size:
            files.append(work/'GAME.4MB')
            files[-1].touch()
        env.update(MIB=str(next(n for n in (128,256,512,1024) if size<(n-48)*1024**2)),
                   PAGES='128',CLUSTER='32',NC_MENU=str(args.menu.resolve()),
                   MELONDS_NCARD_ACTIVITY='1',MELONDS_NCARD_TRACE='1',MELONDS_NCARD_KEYS='480:080,600:001,720:080,900:001'+(','+args.keys if args.keys else ''),
                   SDL_AUDIODRIVER='dummy',QT_QPA_PLATFORM='xcb',LIBGL_ALWAYS_SOFTWARE='1')
        if args.stock:
            env['NC_BANKS']=str(args.stock.resolve())
        subprocess.run([HERE/'create.sh',cart,*files],check=True,env=env,
                       stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=args.timeout)
        cfg=cart/'profile/melonDS'
        cfg.mkdir(parents=True)
        (cfg/'melonDS.toml').write_text((HERE/'controls.toml').read_text().replace('LimitFPS = true','LimitFPS = false'))
        with (work/'trace').open('w+') as stream:
            proc=subprocess.Popen([HERE/'run.sh',cart,args.menu.resolve()],env=env,
                                  stdout=stream,stderr=subprocess.STDOUT)
            try:
                deadline=time.monotonic()+args.timeout
                last=0
                with (work/'trace').open(errors='replace') as trace:
                    while time.monotonic()<deadline:
                        while True:
                            pos=trace.tell()
                            line=trace.readline()
                            if not line.endswith('\n'):
                                trace.seek(pos)
                                break
                            state.line(line)
                            # Counters follow the CPU sample for the same frame.
                            if not state.fault and 'NCard: activity ' not in line:
                                continue
                            last=state.last
                            if state.fault or last>=args.frames or (state.handoff and last>=state.handoff+args.observe):
                                if args.screens:
                                    try:
                                        capture(proc.pid,args.screens/f'{index:05d}.png')
                                    except (RuntimeError,OSError,subprocess.SubprocessError):
                                        return 'capture error',last
                                return state.status(),last
                        if proc.poll() is not None:return 'process exited',last
                        time.sleep(.2)
                return 'timeout',last
            finally:
                proc.kill()
                proc.wait()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('menu',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('games',nargs='+',type=Path)
    p.add_argument('--stock',type=Path)
    p.add_argument('--timeout',type=int,default=600)
    p.add_argument('--observe',type=int,default=900,help='frames to watch after handoff')
    p.add_argument('--start',type=int,default=1,help='first sorted input number')
    p.add_argument('--count',type=int,help='maximum inputs to run')
    p.add_argument('--frames',type=int,default=15000)
    p.add_argument('--resume',action='store_true',help='Continue a matching interrupted CSV')
    p.add_argument('--screens',type=Path,help='Save a final window capture per input for visual review')
    p.add_argument('--keys',default='',help='Extra game inputs after the launcher, e.g. 1500:008,1800:001')
    args=p.parse_args()
    if args.keys and any(not re.fullmatch(r'[0-9]{1,9}:[0-9a-fA-F]{3}',k) or
                         int(k.split(':')[0])<=905 for k in args.keys.split(',')):
        p.error('Expected frame:mask after the launcher')
    if args.screens:
        if not all(shutil.which(cmd) for cmd in ('xdotool','import')):
            p.error('Screen captures require xdotool and ImageMagick import')
        args.screens.mkdir(parents=True,exist_ok=True)
    if not args.menu.is_file() or (args.stock and not args.stock.is_file()): p.error('Missing launcher or stock file')
    if not os.environ.get('DISPLAY'):p.error('Run under xvfb-run or an isolated X display')
    if args.frames<1200 or args.timeout<=0:p.error('Invalid frame or time budget')
    games=[]
    for arg in args.games:
        if arg.is_dir():
            games.extend(sorted(g for g in arg.rglob('*') if g.suffix.lower()=='.nds' and g.is_file()))
        else: games.append(arg)
    if args.start<1 or args.start>len(games) or args.observe<300 or (args.count is not None and args.count<1):
        p.error('Invalid input range or observation interval')
    start=args.start-1
    columns=('input','result','last_frame','first_handoff','mapped','save_writes','unknown','early',
             'unchanged_samples','code','revision','header_crc','run_id')
    selected=games[start:start+(args.count or len(games))]
    digest=hashlib.sha256()
    fmt=Path(os.environ.get('XULU_FORMAT', HERE/'format'))
    for file in [HERE/'image.c',*sorted(fmt.glob('*.c')),*sorted(fmt.glob('*.h')),
                 *sorted(fmt.glob('*.inc')),Path(os.getenv('MELONDS_BIN',HERE/'../../build/melonDS')),args.menu,args.stock,
                 HERE/'controls.toml',HERE/'create.sh',HERE/'run.sh',Path(__file__),HERE/'diagnose.py']:
        if file: digest.update(hashlib.sha256(file.read_bytes()).digest())
    digest.update(json.dumps([start,args.frames,args.timeout,args.observe,args.keys,str(args.screens.resolve()) if args.screens else None]).encode())
    for offset,game in enumerate(selected):
        try:
            st=game.stat()
        except OSError as err:
            p.error(f'Cannot stat input {start+1+offset} (error {err.errno})')
        marker=game.with_suffix('.4MB')
        digest.update(json.dumps([str(game.resolve()),st.st_size,st.st_mtime_ns,
                                  marker.is_file() and not marker.stat().st_size]).encode())
    run_id=digest.hexdigest()
    done=0
    failed=False
    errors=('host error','fixture','process exited','timeout','capture error')
    if args.resume:
        with args.output.open(newline='') as src:
            rows=csv.reader(src)
            if next(rows,None)!=list(columns): p.error('Unexpected CSV header')
            for row in rows:
                if (len(row)!=len(columns) or row[0]!=str(args.start+done) or
                    row[-1]!=run_id or done>=len(selected)):
                    p.error('Incomplete row or changed inputs, settings or builds. Choose a new CSV.')
                done+=1
                failed |= row[1].startswith(errors)
        with args.output.open('rb') as src:
            src.seek(-1,2)
            if src.read(1)!=b'\n': p.error('Truncated CSV')
    with args.output.open('a' if args.resume else 'x',newline='') as out:
        w=csv.writer(out)
        if not args.resume:
            w.writerow(columns)
            out.flush()
        for i,game in enumerate(selected[done:],args.start+done):
            state=Trace()
            info=['','','']
            try:
                with game.open('rb') as f: header=f.read(352)
                if len(header)==352 and re.fullmatch(b'[A-Z0-9]{4}',header[12:16]):
                    info=[header[12:16].decode(),header[30],header[350:352][::-1].hex().upper()]
                result,frame=launch(game,args,state,i)
            except subprocess.TimeoutExpired:
                result,frame='fixture timeout',state.last
            except subprocess.CalledProcessError as error:
                result,frame=f'fixture exit {error.returncode}',state.last
            except OSError as error:
                result,frame=f'host error {error.errno}',state.last
            r=state.report()
            w.writerow([i,result,frame]+[r.get(k,'') for k in ('first_handoff','mapped','save_writes','unknown','early','unchanged_samples')]+info+[run_id])
            out.flush()
            print(i,result,frame,flush=True)
            if result.startswith(errors):
                failed=True
    if failed: raise SystemExit(1)


if __name__=='__main__': main()
