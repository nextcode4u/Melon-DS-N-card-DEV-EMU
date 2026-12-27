#!/usr/bin/env python3
"""Opt-in interpreter smoke test on fresh virtual media. No save import."""
import argparse
import csv
import os
from pathlib import Path
import re
import subprocess
import tempfile
import time

HERE=Path(__file__).resolve().parent
FRAME=re.compile(r'NCard: frame (\d+) ARM9=([0-9a-f]+).*handoff=([0-9a-f]+)')


def launch(game,args):
    env={k:v for k,v in os.environ.items() if not k.startswith(('NC_','MELONDS_NCARD_')) and k!='VOLATILE'}
    size=game.stat().st_size
    if not 4096<=size<=512*1024**2:
        return 'size outside test range',0
    with tempfile.TemporaryDirectory() as tmp:
        work=Path(tmp)
        cart=work/'cart'
        source=work/'GAME.NDS'
        source.symlink_to(game.resolve())
        files=[source]
        marker=game.with_suffix('.4MB')
        if marker.is_file() and not marker.stat().st_size:
            files.append(work/'GAME.4MB')
            files[-1].touch()
        env.update(MIB=str(next(n for n in (128,256,512,1024) if size<(n-48)*1024**2)),
                   PAGES='128',CLUSTER='32',NC_MENU=str(args.menu.resolve()),
                   MELONDS_NCARD_TRACE='1',MELONDS_NCARD_KEYS='480:080,600:001,720:080,900:001',
                   SDL_AUDIODRIVER='dummy',QT_QPA_PLATFORM='xcb',LIBGL_ALWAYS_SOFTWARE='1')
        if args.stock:
            env['NC_BANKS']=str(args.stock.resolve())
        subprocess.run([HERE/'create.sh',cart,*files],check=True,env=env,
                       stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=args.timeout)
        with (work/'trace').open('w+') as stream:
            proc=subprocess.Popen([HERE/'run.sh',cart,args.menu.resolve()],env=env,
                                  stdout=stream,stderr=subprocess.STDOUT)
            try:
                deadline=time.monotonic()+args.timeout
                first=last=0
                with (work/'trace').open(errors='replace') as trace:
                    while time.monotonic()<deadline:
                        for line in trace:
                            if any(t in line.lower() for t in ('data abort','prefetch abort','undefined thumb','ncard: unhandled')):
                                return 'guest fault',last
                            m=FRAME.search(line)
                            if m:
                                last=int(m[1])
                                if last>900 and m[3]=='b11802fe' and 0x02000000<=int(m[2],16)<0x02400000:
                                    if not first: first=last
                                    if last>=first+300:return 'handoff observed',last
                                else:
                                    first=0
                                if last>=args.frames:return 'review prompt or no handoff',last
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
    p.add_argument('--frames',type=int,default=15000)
    args=p.parse_args()
    if not os.environ.get('DISPLAY'):p.error('Run under xvfb-run or an isolated X display')
    if args.frames<1200 or args.timeout<=0:p.error('Invalid frame or time budget')
    with args.output.open('x',newline='') as out:
        w=csv.writer(out)
        w.writerow(('input','result','last_frame'))
        for i,game in enumerate(args.games,1):
            try: result,frame=launch(game,args)
            except (OSError,subprocess.SubprocessError):result,frame='fixture error',0
            w.writerow((i,result,frame))
            out.flush()
            print(i,result,frame,flush=True)


if __name__=='__main__': main()
