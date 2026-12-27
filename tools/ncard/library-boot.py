#!/usr/bin/env python3
"""Opt-in interpreter smoke test on fresh virtual media. No save import."""
import argparse
import csv
import os
import shutil
from pathlib import Path
from diagnose import Trace
import subprocess
import tempfile
import time

HERE=Path(__file__).resolve().parent


def launch(game,args,state):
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
                   MELONDS_NCARD_ACTIVITY='1',MELONDS_NCARD_TRACE='1',MELONDS_NCARD_KEYS='480:080,600:001,720:080,900:001',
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
                        for line in trace:
                            state.line(line)
                            last=state.last
                            if state.fault or last>=args.frames or (state.handoff and last>=state.handoff+args.observe):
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
    args=p.parse_args()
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
    failed=False
    with args.output.open('x',newline='') as out:
        w=csv.writer(out)
        w.writerow(('input','result','last_frame','first_handoff','mapped','save_writes','unknown','early','unchanged_samples'))
        for i,game in enumerate(games[start:start+(args.count or len(games))],args.start):
            state=Trace()
            try: result,frame=launch(game,args,state)
            except subprocess.TimeoutExpired:
                result,frame='fixture timeout',state.last
            except subprocess.CalledProcessError as error:
                result,frame=f'fixture exit {error.returncode}',state.last
            except OSError as error:
                result,frame=f'host error {error.errno}',state.last
            r=state.report()
            w.writerow([i,result,frame]+[r.get(k,'') for k in ('first_handoff','mapped','save_writes','unknown','early','unchanged_samples')])
            out.flush()
            print(i,result,frame,flush=True)
            if result.startswith(('host error','fixture','process exited','timeout')):
                failed=True
    if failed: raise SystemExit(1)


if __name__=='__main__': main()
